/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSNode.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>
#ifdef _WIN32
#include <process.h>
#else
#include <grp.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <vector>

#include "Binding/JSModuleLoader.h"
#include "Binding/JSUtils.h"
#include "Core/Compressor.h"
#include "Core/FileSystem.h"
#include "Core/Files.h"
#include "Core/Path.h"
#include "Core/Port.h"
#include "Core/System.h"
#include "Core/TaskManager.h"
#include "Core/Utils.h"

/* The sources of src/Binding/node and of readable-stream (tools/embed_js.py) */
#include "NodeModules.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

using Nidium::Core::ChildProcess;
using Nidium::Core::Compressor;
using Nidium::Core::FileWatcher;
using Nidium::Core::PipeReader;
using Nidium::Core::PipeWriter;
using Nidium::Core::SharedMessages;
using Nidium::Core::Task;
namespace Files  = Nidium::Core::Files;
namespace System = Nidium::Core::System;

namespace Nidium {
namespace Binding {

static thread_local JSNode *g_Node = nullptr;

enum MessageType
{
    kMessage_Event,
    kMessage_FileDone
};

/* The numbers of |kinds| in bootstrap.js */
enum EventKind
{
    kEvent_File,
    kEvent_Exit,
    kEvent_Data,
    kEvent_Written,
    kEvent_Watch,
    kEvent_Signal
};

static void Post(const Core::Messages::Handle &handle, JSNode::Event *event)
{
    if (!handle.postMessage(event, kMessage_Event)) {
        delete event;
    }
}

// {{{ Values
static std::string ToStdString(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    if (value.IsEmpty() || !value->IsString()) {
        return "";
    }

    v8::String::Utf8Value utf8(cx, value);

    return *utf8 ? std::string(*utf8, static_cast<size_t>(utf8.length())) : "";
}

static v8::Local<v8::String> ToJSString(v8::Isolate *cx, const std::string &str)
{
    return JSUtils::NewStringWithEncoding(cx, str.data(), str.size(), "utf8");
}

static int64_t ToInt(v8::Isolate *cx, v8::Local<v8::Value> value, int64_t otherwise = 0)
{
    if (value->IsBigInt()) {
        return value.As<v8::BigInt>()->Int64Value();
    }

    return value->IsNumber() ? value->IntegerValue(cx->GetCurrentContext()).FromMaybe(otherwise) : otherwise;
}

static double ToDouble(v8::Local<v8::Value> value)
{
    return value->IsNumber() ? value.As<v8::Number>()->Value() : 0;
}

static v8::Local<v8::Value> Get(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name)
{
    v8::Local<v8::Value> value;

    return JSUtils::GetProperty(cx, obj, name, &value) ? value : v8::Undefined(cx).As<v8::Value>();
}

static void Set(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name, v8::Local<v8::Value> value)
{
    (void)obj->CreateDataProperty(cx->GetCurrentContext(), JSUtils::Name(cx, name), value);
}

static void Set(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name, double value)
{
    Set(cx, obj, name, v8::Number::New(cx, value));
}

static void Set(v8::Isolate *cx, v8::Local<v8::Object> obj, const char *name, const std::string &value)
{
    Set(cx, obj, name, ToJSString(cx, value));
}

static std::vector<std::string> ToStrings(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    std::vector<std::string> strings;

    if (value->IsArray()) {
        v8::Local<v8::Array> array = value.As<v8::Array>();

        for (uint32_t i = 0; i < array->Length(); i++) {
            v8::Local<v8::Value> item;

            if (array->Get(cx->GetCurrentContext(), i).ToLocal(&item)) {
                strings.push_back(ToStdString(cx, item));
            }
        }
    }

    return strings;
}

/* Bytes of JS, that stay while a thread has them */
struct Bytes
{
    std::shared_ptr<v8::BackingStore> store;
    uint8_t *data = nullptr;
    size_t size   = 0;

    static Bytes Of(v8::Local<v8::Value> value)
    {
        Bytes bytes;

        if (value->IsArrayBufferView()) {
            v8::Local<v8::ArrayBufferView> view = value.As<v8::ArrayBufferView>();
            /* (a small array has no buffer until it's asked for) */
            v8::Local<v8::ArrayBuffer> buffer = view->Buffer();

            bytes.store = buffer->GetBackingStore();
            bytes.data  = static_cast<uint8_t *>(bytes.store->Data()) + view->ByteOffset();
            bytes.size  = view->ByteLength();
        }

        return bytes;
    }
};

/* The bytes without a copy : an ArrayBuffer that owns them */
static v8::Local<v8::Value> ToUint8Array(v8::Isolate *cx, std::vector<uint8_t> &&data)
{
    if (data.empty()) {
        return v8::Uint8Array::New(v8::ArrayBuffer::New(cx, 0), 0, 0);
    }

    std::vector<uint8_t> *owned = new std::vector<uint8_t>(std::move(data));
    const size_t size           = owned->size();
    std::unique_ptr<v8::BackingStore> store = v8::ArrayBuffer::NewBackingStore(
        owned->data(), size, [](void *, size_t, void *arg) { delete static_cast<std::vector<uint8_t> *>(arg); }, owned);

    return v8::Uint8Array::New(v8::ArrayBuffer::New(cx, std::move(store)), 0, size);
}

static v8::Local<v8::Value> CopyToUint8Array(v8::Isolate *cx, const void *data, size_t size)
{
    v8::Local<v8::ArrayBuffer> buffer = JSUtils::NewArrayBufferWithCopiedContents(cx, size, data);

    if (buffer.IsEmpty()) {
        return v8::Undefined(cx);
    }

    return v8::Uint8Array::New(buffer, 0, size);
}
// }}}

/* What a thread does for JS : run() there, then result() in the thread of JS */
struct Work
{
    virtual ~Work() = default;

    virtual void run()                                  = 0;
    virtual v8::Local<v8::Value> result(v8::Isolate *cx) = 0;
};

// {{{ Files
/* The operations of |native.files|, in this order */
enum FileOp
{
    kFile_Open,
    kFile_Close,
    kFile_Read,
    kFile_Write,
    kFile_Stat,
    kFile_Lstat,
    kFile_Fstat,
    kFile_Statfs,
    kFile_Ftruncate,
    kFile_Fsync,
    kFile_Rename,
    kFile_CopyFile,
    kFile_Link,
    kFile_Symlink,
    kFile_Readlink,
    kFile_Realpath,
    kFile_Unlink,
    kFile_Rmdir,
    kFile_Mkdir,
    kFile_Mkdirs,
    kFile_Mkdtemp,
    kFile_List,
    kFile_RmTree,
    kFile_Access,
    kFile_Chmod,
    kFile_Fchmod,
    kFile_Chown,
    kFile_Lchown,
    kFile_Fchown,
    kFile_Utimes,
    kFile_Lutimes,
    kFile_Futimes,
    kFile_ReadFile,
    kFile_WriteFile,
    kFile_Count
};

static const char *const kFileOps[kFile_Count] = {
    "open", "close", "read", "write", "stat", "lstat", "fstat", "statfs", "ftruncate", "fsync", "rename",
    "copyFile", "link", "symlink", "readlink", "realpath", "unlink", "rmdir", "mkdir", "mkdirs", "mkdtemp",
    "list", "rmTree", "access", "chmod", "fchmod", "chown", "lchown", "fchown", "utimes", "lutimes", "futimes",
    "readFile", "writeFile"
};

struct FileWork : Work
{
    int op     = 0;
    /* A descriptor instead of a path, for the ones that take both */
    int fd     = -1;
    double n[3] = { 0, 0, 0 };
    std::string path, path2;
    std::vector<Bytes> buffers;

    int64_t ret = 0;
    bool hasStat = false;
    Files::Stat stat;
    int64_t numbers[8];
    std::string text;
    std::vector<Files::Entry> entries;
    std::vector<uint8_t> data;

    void run() override;
    v8::Local<v8::Value> result(v8::Isolate *cx) override;
};

void FileWork::run()
{
    const char *p = path.c_str(), *p2 = path2.c_str();
    const int64_t i0 = static_cast<int64_t>(n[0]), i1 = static_cast<int64_t>(n[1]);
    const int mode   = static_cast<int>(i0);

    switch (op) {
        case kFile_Open: ret = Files::Open(p, mode, static_cast<int>(i1)); break;
        case kFile_Close: ret = Files::Close(fd); break;
        case kFile_Read:
        case kFile_Write: {
            /* n[0] : the position. Several buffers are one after the other */
            int64_t position = i0;

            ret = 0;

            for (const Bytes &bytes : buffers) {
                const int64_t done = op == kFile_Read ? Files::Read(fd, bytes.data, bytes.size, position)
                                                      : Files::Write(fd, bytes.data, bytes.size, position);

                if (done < 0) {
                    ret = ret ? ret : done;
                    break;
                }

                ret += done;

                if (position >= 0) {
                    position += done;
                }
                if (static_cast<size_t>(done) < bytes.size) {
                    break;
                }
            }
            break;
        }
        case kFile_Stat:
        case kFile_Lstat:
            ret     = Files::GetStat(p, op == kFile_Stat, &stat);
            hasStat = ret == 0;
            break;
        case kFile_Fstat:
            ret     = Files::GetStat(fd, &stat);
            hasStat = ret == 0;
            break;
        case kFile_Statfs: ret = Files::GetStatFs(p, numbers); break;
        case kFile_Ftruncate: ret = Files::Truncate(fd, i0); break;
        case kFile_Fsync: ret = Files::Sync(fd, i0 != 0); break;
        case kFile_Rename: ret = Files::Rename(p, p2); break;
        case kFile_CopyFile: ret = Files::Copy(p, p2, mode); break;
        case kFile_Link: ret = Files::Link(p, p2); break;
        case kFile_Symlink: ret = Files::Symlink(p, p2, mode); break;
        case kFile_Readlink: ret = Files::ReadLink(p, &text); break;
        case kFile_Realpath: ret = Files::RealPath(p, &text); break;
        case kFile_Unlink: ret = Files::Unlink(p); break;
        case kFile_Rmdir: ret = Files::RemoveDir(p); break;
        case kFile_Mkdir: ret = Files::MakeDir(p, mode); break;
        case kFile_Mkdirs: ret = Files::MakeDirs(p, mode, &text); break;
        case kFile_Mkdtemp:
            text = path;
            ret  = Files::MakeTempDir(&text);
            break;
        case kFile_List: ret = Files::List(p, &entries); break;
        case kFile_RmTree: ret = Files::RemoveTree(p); break;
        case kFile_Access: ret = Files::Access(p, mode); break;
        case kFile_Chmod: ret = Files::Chmod(p, mode); break;
        case kFile_Fchmod: ret = Files::Chmod(fd, mode); break;
        case kFile_Chown:
        case kFile_Lchown: ret = Files::Chown(p, i0, i1, op == kFile_Chown); break;
        case kFile_Fchown: ret = Files::Chown(fd, i0, i1); break;
        case kFile_Utimes:
        case kFile_Lutimes: ret = Files::SetTimes(p, n[0], n[1], op == kFile_Utimes); break;
        case kFile_Futimes: ret = Files::SetTimes(fd, n[0], n[1]); break;
        case kFile_ReadFile: {
            /* n[0] : the flags */
            const int64_t opened = fd >= 0 ? fd : Files::Open(p, mode, 0666);

            if (opened < 0) {
                ret = opened;
                text = "open";
                break;
            }

            /* What a typed array can have */
            ret = Files::ReadAll(static_cast<int>(opened), &data, v8::TypedArray::kMaxByteLength);
            text = "read";

            if (fd < 0) {
                Files::Close(static_cast<int>(opened));
            }
            break;
        }
        case kFile_WriteFile: {
            /* n : the flags, the mode, whether it's on the disk when it returns */
            const int64_t opened = fd >= 0 ? fd : Files::Open(p, mode, static_cast<int>(i1));

            if (opened < 0) {
                ret = opened;
                text = "open";
                break;
            }

            text = "write";
            ret  = buffers.empty() ? 0 : Files::WriteAll(static_cast<int>(opened), buffers[0].data, buffers[0].size, -1);

            if (ret >= 0 && n[2] != 0) {
                ret = Files::Sync(static_cast<int>(opened), false);
            }
            if (fd < 0) {
                const int64_t closed = Files::Close(static_cast<int>(opened));

                ret = ret < 0 ? ret : closed;
            }
            break;
        }
        default: ret = -EINVAL; break;
    }

    /* Not kept longer than the work */
    buffers.clear();
}

/* A negative number for an error, what the operation gives otherwise */
v8::Local<v8::Value> FileWork::result(v8::Isolate *cx)
{
    if (ret < 0) {
        if (op == kFile_ReadFile || op == kFile_WriteFile) {
            /* Which call it was */
            v8::Local<v8::Value> values[2] = { v8::Number::New(cx, static_cast<double>(ret)), ToJSString(cx, text) };

            return v8::Array::New(cx, values, 2);
        }

        return v8::Number::New(cx, static_cast<double>(ret));
    }

    switch (op) {
        case kFile_Stat:
        case kFile_Lstat:
        case kFile_Fstat: {
            /* n[2] : bigints */
            if (n[2] != 0) {
                return v8::BigInt64Array::New(
                    CopyToUint8Array(cx, stat.values, sizeof(stat.values)).As<v8::Uint8Array>()->Buffer(), 0,
                    Files::kStat_Count);
            }

            double values[Files::kStat_Count];

            /* (as in libuv, the numbers aren't signed) */
            for (int i = 0; i < Files::kStat_Count; i++) {
                values[i] = i < Files::kStat_Atime ? static_cast<double>(static_cast<uint64_t>(stat.values[i]))
                                                   : static_cast<double>(stat.values[i]);
            }

            return v8::Float64Array::New(CopyToUint8Array(cx, values, sizeof(values)).As<v8::Uint8Array>()->Buffer(),
                                         0, Files::kStat_Count);
        }
        case kFile_Statfs:
            return v8::BigInt64Array::New(
                CopyToUint8Array(cx, numbers, sizeof(numbers)).As<v8::Uint8Array>()->Buffer(), 0, 8);
        case kFile_Mkdirs:
            return text.empty() ? v8::Undefined(cx).As<v8::Value>() : ToJSString(cx, text).As<v8::Value>();
        case kFile_Readlink:
        case kFile_Realpath:
        case kFile_Mkdtemp: return ToJSString(cx, text);
        case kFile_List: {
            std::vector<v8::Local<v8::Value>> names, types;

            names.reserve(entries.size());
            types.reserve(entries.size());

            for (const Files::Entry &entry : entries) {
                names.push_back(ToJSString(cx, entry.name));
                types.push_back(v8::Integer::New(cx, entry.type));
            }

            v8::Local<v8::Value> values[2] = { v8::Array::New(cx, names.data(), names.size()),
                                               v8::Array::New(cx, types.data(), types.size()) };

            return v8::Array::New(cx, values, 2);
        }
        case kFile_ReadFile: return ToUint8Array(cx, std::move(data));
        default: return v8::Number::New(cx, static_cast<double>(ret));
    }
}

/* One by operation : the ones of an object run one after the other, these don't wait for each other */
class JSNode::NodeTask : public Core::Managed
{
public:
    NodeTask(JSNode *node, uint32_t id, std::unique_ptr<Work> &&work) : m_Node(node), m_Id(id), m_Work(std::move(work))
    {
    }

    ~NodeTask() override
    {
        this->cancelTasks();
        this->cleanupMessages();
    }

    void start()
    {
        Task *task = new Task();

        task->setFunction([](Task *t) {
            NodeTask *self = static_cast<NodeTask *>(t->getObject());

            self->m_Work->run();
            self->postMessage(static_cast<void *>(nullptr), kMessage_FileDone);
        });
        this->addTask(task);
    }

    void onMessage(const SharedMessages::Message &) override
    {
        JSNode *node    = m_Node;
        v8::Isolate *cx = node->m_Cx;
        v8::HandleScope scope(cx);
        v8::Local<v8::Value> args[3] = { v8::Integer::New(cx, kEvent_File), v8::Integer::NewFromUnsigned(cx, m_Id),
                                         m_Work->result(cx) };

        node->m_Tasks.erase(this);
        delete this;

        JSUtils::CallFunctionValue(cx, v8::Local<v8::Object>(), node->m_OnEvent, args, nullptr);
    }

private:
    JSNode *m_Node;
    uint32_t m_Id;
    std::unique_ptr<Work> m_Work;
};
// }}}

// {{{ Compression
/* A step of a Compressor (zlib.js) */
struct CompressWork : Work
{
    /* The memory of |owner| is the Compressor */
    std::shared_ptr<v8::BackingStore> owner;
    Bytes input;
    int flush    = 0;
    size_t limit = 0;

    bool done   = false;
    size_t left = 0;
    std::vector<uint8_t> output;

    Compressor *compressor() const
    {
        return static_cast<Compressor *>(owner->Data());
    }

    void run() override
    {
        left = input.size;
        done = this->compressor()->run(input.data, &left, flush, limit, &output);

        /* Its room was a guess */
        if (output.capacity() > output.size() + output.size() / 4 + 64) {
            output.shrink_to_fit();
        }
    }

    /* [bytes, what is left to read, true at the end of the data], or [error, code, message] */
    v8::Local<v8::Value> result(v8::Isolate *cx) override
    {
        Compressor *c = this->compressor();
        v8::Local<v8::Value> values[3];

        if (done) {
            values[0] = ToUint8Array(cx, std::move(output));
            values[1] = v8::Number::New(cx, static_cast<double>(left));
            values[2] = v8::Boolean::New(cx, c->ended());
        } else {
            values[0] = v8::Integer::New(cx, c->error());
            values[1] = ToJSString(cx, c->errorCode());
            values[2] = ToJSString(cx, c->errorMessage());
        }

        return v8::Array::New(cx, values, 3);
    }
};
// }}}

// {{{ Processes
/* What native.spawn() and native.spawnSync() are given (child_process.js) */
static void ReadSpawnOptions(v8::Isolate *cx, v8::Local<v8::Object> obj, ChildProcess::Options *options)
{
    v8::Local<v8::Value> env = Get(cx, obj, "env"), stdio = Get(cx, obj, "stdio");

    options->file       = ToStdString(cx, Get(cx, obj, "file"));
    options->args       = ToStrings(cx, Get(cx, obj, "args"));
    options->cwd        = ToStdString(cx, Get(cx, obj, "cwd"));
    options->detached   = Get(cx, obj, "detached")->IsTrue();
    options->hideWindow = Get(cx, obj, "windowsHide")->IsTrue();
    options->verbatim   = Get(cx, obj, "windowsVerbatimArguments")->IsTrue();
    options->uid        = ToInt(cx, Get(cx, obj, "uid"), -1);
    options->gid        = ToInt(cx, Get(cx, obj, "gid"), -1);
    options->hasEnv     = env->IsArray();
    options->env        = ToStrings(cx, env);

    if (!stdio->IsArray()) {
        return;
    }

    /* "pipe", "ignore", or a descriptor */
    for (uint32_t i = 0; i < stdio.As<v8::Array>()->Length(); i++) {
        ChildProcess::Stdio io;
        v8::Local<v8::Value> item;

        if (stdio.As<v8::Array>()->Get(cx->GetCurrentContext(), i).ToLocal(&item)) {
            if (item->IsNumber()) {
                io.kind = ChildProcess::kStdio_Inherit;
                io.fd   = static_cast<int>(ToInt(cx, item));
            } else if (item->IsString() && ToStdString(cx, item) == "pipe") {
                io.kind = ChildProcess::kStdio_Pipe;
            }
        }

        options->stdio.push_back(io);
    }
}

/* What a process that is waited for writes, and how it ends. Shared with the threads that read it */
struct SyncRun
{
    std::mutex lock;
    std::condition_variable cond;
    std::vector<std::string> output;
    int reading    = 0;
    bool ended     = false;
    bool overflow  = false;
    int64_t code   = 0;
    int signal     = 0;
    int64_t error  = 0;
};
// }}}

// {{{ Natives
struct JSNodeNatives
{
    static bool files(v8::Isolate *cx, JSCallArgs &args);
    static bool errorText(v8::Isolate *cx, JSCallArgs &args);
    static bool location(v8::Isolate *cx, JSCallArgs &args);
    static bool encode(v8::Isolate *cx, JSCallArgs &args);
    static bool decode(v8::Isolate *cx, JSCallArgs &args);
    static bool source(v8::Isolate *cx, JSCallArgs &args);
    static bool hooks(v8::Isolate *cx, JSCallArgs &args);
    static bool spawn(v8::Isolate *cx, JSCallArgs &args);
    static bool spawnSync(v8::Isolate *cx, JSCallArgs &args);
    static bool kill(v8::Isolate *cx, JSCallArgs &args);
    static bool forget(v8::Isolate *cx, JSCallArgs &args);
    static bool openReader(v8::Isolate *cx, JSCallArgs &args);
    static bool read(v8::Isolate *cx, JSCallArgs &args);
    static bool write(v8::Isolate *cx, JSCallArgs &args);
    static bool end(v8::Isolate *cx, JSCallArgs &args);
    static bool closePipe(v8::Isolate *cx, JSCallArgs &args);
    static bool watch(v8::Isolate *cx, JSCallArgs &args);
    static bool unwatch(v8::Isolate *cx, JSCallArgs &args);
    static bool signal(v8::Isolate *cx, JSCallArgs &args);
    static bool system(v8::Isolate *cx, JSCallArgs &args);
    static bool priority(v8::Isolate *cx, JSCallArgs &args);
    static bool process(v8::Isolate *cx, JSCallArgs &args);
    static bool ids(v8::Isolate *cx, JSCallArgs &args);
    static bool terminal(v8::Isolate *cx, JSCallArgs &args);
    static bool hrtime(v8::Isolate *cx, JSCallArgs &args);
    static bool exit(v8::Isolate *cx, JSCallArgs &args);
    static bool flush(v8::Isolate *cx, JSCallArgs &args);
    static bool compressor(v8::Isolate *cx, JSCallArgs &args);
    static bool compress(v8::Isolate *cx, JSCallArgs &args);
    static bool setCompressor(v8::Isolate *cx, JSCallArgs &args);
    static bool crc32(v8::Isolate *cx, JSCallArgs &args);

    static v8::Local<v8::Object> constants(v8::Isolate *cx);

private:
    /* |id| : the event that has the result */
    static void Start(JSNode *node, uint32_t id, std::unique_ptr<Work> &&work);
    static uint32_t addReader(JSNode *node, Core::PipeHandle handle, bool owned);
};

/*
    files(op, id, path or descriptor, path2, buffers, n0, n1, n2). |id| : the event that has the
    result, 0 for the result itself
*/
bool JSNodeNatives::files(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node      = JSNode::Get(cx);
    const uint32_t id = static_cast<uint32_t>(ToInt(cx, args[1]));
    FileWork work;

    work.op = static_cast<int>(ToInt(cx, args[0]));

    if (args[2]->IsNumber()) {
        work.fd = static_cast<int>(ToInt(cx, args[2]));
    } else {
        work.path = ToStdString(cx, args[2]);
    }

    work.path2 = ToStdString(cx, args[3]);

    if (args[4]->IsArray()) {
        v8::Local<v8::Array> list = args[4].As<v8::Array>();

        for (uint32_t i = 0; i < list->Length(); i++) {
            v8::Local<v8::Value> item;

            if (list->Get(cx->GetCurrentContext(), i).ToLocal(&item)) {
                work.buffers.push_back(Bytes::Of(item));
            }
        }
    } else if (args[4]->IsArrayBufferView()) {
        work.buffers.push_back(Bytes::Of(args[4]));
    }

    for (unsigned i = 0; i < 3; i++) {
        work.n[i] = args[5 + i]->IsBoolean() ? args[5 + i]->IsTrue() : ToDouble(args[5 + i]);
    }

    if (id == 0) {
        work.run();
        args.rval().set(work.result(cx));
    } else {
        Start(node, id, std::make_unique<FileWork>(std::move(work)));
    }

    return true;
}

void JSNodeNatives::Start(JSNode *node, uint32_t id, std::unique_ptr<Work> &&work)
{
    JSNode::NodeTask *task = new JSNode::NodeTask(node, id, std::move(work));

    node->m_Tasks.insert(task);
    task->start();
}

/*
    compressor(mode, windowBits, level, memLevel, strategy, dictionary, [param, value...], several). What it gives
    is an ArrayBuffer whose memory is the Compressor : it goes with it, or with the thread that uses it, whichever is last.
    An application never sees it (zlib.js)
*/
bool JSNodeNatives::compressor(v8::Isolate *cx, JSCallArgs &args)
{
    const Bytes dictionary = Bytes::Of(args[5]);
    Compressor::Options options;

    options.mode       = static_cast<Compressor::Mode>(ToInt(cx, args[0]));
    options.windowBits = static_cast<int>(ToInt(cx, args[1]));
    options.level      = static_cast<int>(ToInt(cx, args[2]));
    options.memLevel   = static_cast<int>(ToInt(cx, args[3]));
    options.strategy   = static_cast<int>(ToInt(cx, args[4]));
    options.dictionary.assign(dictionary.data, dictionary.data + dictionary.size);

    options.several    = args[7]->IsTrue();

    if (args[6]->IsArray()) {
        v8::Local<v8::Array> list = args[6].As<v8::Array>();

        for (uint32_t i = 0; i + 1 < list->Length(); i += 2) {
            v8::Local<v8::Value> param, value;

            if (list->Get(cx->GetCurrentContext(), i).ToLocal(&param)
                && list->Get(cx->GetCurrentContext(), i + 1).ToLocal(&value)) {
                options.params.emplace_back(static_cast<int>(ToInt(cx, param)), static_cast<uint32_t>(ToInt(cx, value)));
            }
        }
    }

    Compressor *compressor = new Compressor(std::move(options));

    args.rval().set(v8::ArrayBuffer::New(
        cx, v8::ArrayBuffer::NewBackingStore(
                compressor, sizeof(Compressor),
                [](void *data, size_t, void *) { delete static_cast<Compressor *>(data); }, nullptr)));

    return true;
}

/* compress(id, compressor, bytes, flush, limit). |id| as for files() */
bool JSNodeNatives::compress(v8::Isolate *cx, JSCallArgs &args)
{
    const uint32_t id                   = static_cast<uint32_t>(ToInt(cx, args[0]));
    std::unique_ptr<CompressWork> work = std::make_unique<CompressWork>();

    work->owner = args[1].As<v8::ArrayBuffer>()->GetBackingStore();
    work->input = Bytes::Of(args[2]);
    work->flush = static_cast<int>(ToInt(cx, args[3]));
    work->limit = static_cast<size_t>(ToInt(cx, args[4]));

    if (id == 0) {
        work->run();
        args.rval().set(work->result(cx));
    } else {
        Start(JSNode::Get(cx), id, std::move(work));
    }

    return true;
}

/* setCompressor(compressor[, level, strategy]) : other parameters, or as if nothing was given yet */
bool JSNodeNatives::setCompressor(v8::Isolate *cx, JSCallArgs &args)
{
    Compressor *compressor = static_cast<Compressor *>(args[0].As<v8::ArrayBuffer>()->Data());

    if (!args[1]->IsNumber()) {
        compressor->reset();
        return true;
    }

    args.rval().set(v8::Boolean::New(cx, compressor->setParams(static_cast<int>(ToInt(cx, args[1])),
                                                               static_cast<int>(ToInt(cx, args[2])))));

    return true;
}

bool JSNodeNatives::crc32(v8::Isolate *cx, JSCallArgs &args)
{
    const Bytes bytes = Bytes::Of(args[0]);

    args.rval().set(v8::Integer::NewFromUnsigned(
        cx, static_cast<uint32_t>(::crc32_z(static_cast<uLong>(ToInt(cx, args[1])), bytes.data, bytes.size))));

    return true;
}

/* errorText(errno) : ["ENOENT", "no such file or directory"] */
bool JSNodeNatives::errorText(v8::Isolate *cx, JSCallArgs &args)
{
    const int error                = static_cast<int>(std::abs(ToInt(cx, args[0])));
    v8::Local<v8::Value> values[2] = { ToJSString(cx, Files::ErrorName(error)),
                                       ToJSString(cx, Files::ErrorMessage(error)) };

    args.rval().set(v8::Array::New(cx, values, 2));

    return true;
}

/* location("private://file") : the path of the file, undefined for what isn't on the disk */
bool JSNodeNatives::location(v8::Isolate *cx, JSCallArgs &args)
{
    Core::Path path(ToStdString(cx, args[0]).c_str(), true);

    if (path.path() && Core::FileSystem::IsAbsolute(path.path())) {
        args.rval().set(ToJSString(cx, path.path()));
    }

    return true;
}

bool JSNodeNatives::encode(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> str = args[0].As<v8::String>();
    const size_t size         = str->Utf8LengthV2(cx);
    v8::Local<v8::ArrayBuffer> buffer = JSUtils::NewArrayBuffer(cx, size);

    if (buffer.IsEmpty()) {
        return false;
    }

    str->WriteUtf8V2(cx, static_cast<char *>(buffer->Data()), size, v8::String::WriteFlags::kReplaceInvalidUtf8);
    args.rval().set(v8::Uint8Array::New(buffer, 0, size));

    return true;
}

/* decode(view, latin1) */
bool JSNodeNatives::decode(v8::Isolate *cx, JSCallArgs &args)
{
    uint8_t *data;
    size_t size;
    v8::Local<v8::String> str;

    if (!JSUtils::GetBufferData(args[0], &data, &size)) {
        return JSUtils::ThrowTypeError(cx, "Not a buffer");
    }

    if (size > static_cast<size_t>(v8::String::kMaxLength)) {
        return JSUtils::ThrowRangeError(cx, "Cannot create a string longer than what the engine has");
    }

    const char *chars = reinterpret_cast<const char *>(data);

    if (args[1]->IsTrue()) {
        str = JSUtils::NewStringLatin1(cx, chars, size);
    } else if (!v8::String::NewFromUtf8(cx, chars, v8::NewStringType::kNormal, static_cast<int>(size)).ToLocal(&str)) {
        return JSUtils::ThrowRangeError(cx, "Cannot create a string longer than what the engine has");
    }

    args.rval().set(str);

    return true;
}

/* source("fs") : the function of a module, undefined when there is none */
bool JSNodeNatives::source(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string name = ToStdString(cx, args[0]);

    for (const NodeModule &module : g_NodeModules) {
        if (name != module.name) {
            continue;
        }

        std::string text(module.length, '\0');
        uLongf length = static_cast<uLongf>(module.length);

        if (uncompress(reinterpret_cast<Bytef *>(&text[0]), &length, module.data, static_cast<uLong>(module.size)) != Z_OK) {
            return JSUtils::ReportError(cx, "Failed to read the module %s", name.c_str());
        }

        const std::string body  = "return function(exports, require, module, native) {" + text + "\n}";
        const std::string url  = "node:" + name;
        v8::Local<v8::Function> factory = JSUtils::CompileFunction(cx, url.c_str(), body.c_str(), body.size());
        v8::Local<v8::Value> function;

        if (factory.IsEmpty()
            || !JSUtils::CallFunctionValue(cx, v8::Local<v8::Object>(), factory, JSCallValues(), &function)) {
            return false;
        }

        args.rval().set(function);
        break;
    }

    return true;
}

/* hooks(onEvent, onTick, onUncaught) : gives the byte that says there are ticks */
bool JSNodeNatives::hooks(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node                    = JSNode::Get(cx);
    v8::Local<v8::ArrayBuffer> flag = v8::ArrayBuffer::New(cx, 1);

    node->m_OnEvent    = args[0].As<v8::Function>();
    node->m_OnTick     = args[1].As<v8::Function>();
    node->m_OnUncaught = args[2].As<v8::Function>();
    node->m_Ticks      = flag->GetBackingStore();
    args.rval().set(v8::Uint8Array::New(flag, 0, 1));

    return true;
}

uint32_t JSNodeNatives::addReader(JSNode *node, Core::PipeHandle handle, bool owned)
{
    const uint32_t id             = node->next();
    Core::Messages::Handle target = node->messagesHandle();

    node->m_Readers[id].reset(new PipeReader(handle, owned, [id, target](const uint8_t *data, int64_t size) {
        JSNode::Event *event = new JSNode::Event{ kEvent_Data, id, size };

        if (size > 0) {
            event->data.assign(reinterpret_cast<const char *>(data), static_cast<size_t>(size));
        }

        Post(target, event);
    }));

    return id;
}

/* spawn(options) : -errno, or [id, pid, [reader or 0, writer or 0]...] */
bool JSNodeNatives::spawn(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node = JSNode::Get(cx);
    ChildProcess::Options options;
    int64_t error = 0;

    ReadSpawnOptions(cx, args[0].As<v8::Object>(), &options);

    const uint32_t id             = node->next();
    Core::Messages::Handle target = node->messagesHandle();
    auto process                  = ChildProcess::Spawn(
        options,
        [id, target](int64_t code, int signal) { Post(target, new JSNode::Event{ kEvent_Exit, id, code, signal }); },
        &error);

    if (!process) {
        args.rval().set(v8::Number::New(cx, static_cast<double>(error)));
        return true;
    }

    std::vector<v8::Local<v8::Value>> values;

    values.push_back(v8::Integer::NewFromUnsigned(cx, id));
    values.push_back(v8::Number::New(cx, static_cast<double>(process->pid())));

    for (const ChildProcess::Stdio &io : options.stdio) {
        uint32_t reader = 0, writer = 0;

        if (io.reads != Core::kNoPipe) {
            reader = addReader(node, io.reads, true);
        }
        if (io.writes != Core::kNoPipe) {
            writer = node->next();
            node->m_Writers[writer].reset(new PipeWriter(io.writes, true));
        }

        v8::Local<v8::Value> ends[2] = { v8::Integer::NewFromUnsigned(cx, reader),
                                         v8::Integer::NewFromUnsigned(cx, writer) };

        values.push_back(v8::Array::New(cx, ends, 2));
    }

    node->m_Processes[id] = std::move(process);
    args.rval().set(v8::Array::New(cx, values.data(), values.size()));

    return true;
}

/*
    spawnSync(options) : { error, pid, status, signal, output }. The options have besides |input| (the bytes
    for each descriptor), |timeout|, |maxBuffer| and |killSignal|
*/
bool JSNodeNatives::spawnSync(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> given  = args[0].As<v8::Object>();
    v8::Local<v8::Object> result = JSUtils::NewObject(cx);
    v8::Local<v8::Value> inputs  = Get(cx, given, "input");
    const double timeout = ToDouble(Get(cx, given, "timeout")), max = ToDouble(Get(cx, given, "maxBuffer"));
    const int killSignal = static_cast<int>(ToInt(cx, Get(cx, given, "killSignal"), SIGTERM));
    ChildProcess::Options options;
    int64_t error = 0;
    auto run      = std::make_shared<SyncRun>();

    ReadSpawnOptions(cx, given, &options);

    auto process = ChildProcess::Spawn(
        options,
        [run](int64_t code, int signal) {
            std::lock_guard<std::mutex> lock(run->lock);

            run->code   = code;
            run->signal = signal;
            run->ended  = true;
            run->cond.notify_all();
        },
        &error);

    if (!process) {
        Set(cx, result, "error", static_cast<double>(error));
        Set(cx, result, "pid", 0);
        args.rval().set(result);

        return true;
    }

    std::vector<std::unique_ptr<PipeReader>> readers(options.stdio.size());
    std::vector<std::unique_ptr<PipeWriter>> writers;

    run->output.resize(options.stdio.size());

    for (size_t i = 0; i < options.stdio.size(); i++) {
        const ChildProcess::Stdio &io = options.stdio[i];

        if (io.writes != Core::kNoPipe) {
            v8::Local<v8::Value> input;

            writers.emplace_back(new PipeWriter(io.writes, true));

            if (inputs->IsArray()
                && inputs.As<v8::Array>()->Get(cx->GetCurrentContext(), static_cast<uint32_t>(i)).ToLocal(&input)
                && input->IsArrayBufferView()) {
                Bytes bytes = Bytes::Of(input);

                writers.back()->write(bytes.store, bytes.data, bytes.size, [](int64_t) {});
            }

            writers.back()->end([](int64_t) {});
        }

        if (io.reads != Core::kNoPipe) {
            PipeReader **self = new PipeReader *(nullptr);
            std::shared_ptr<PipeReader *> reader(self);

            {
                std::lock_guard<std::mutex> lock(run->lock);

                run->reading++;
            }

            readers[i].reset(new PipeReader(io.reads, true, [run, i, max, reader](const uint8_t *data, int64_t size) {
                {
                    std::lock_guard<std::mutex> lock(run->lock);
                    std::string &output = run->output[i];

                    if (size > 0) {
                        size_t take = static_cast<size_t>(size);

                        if (max > 0 && static_cast<double>(output.size() + take) > max) {
                            take          = static_cast<size_t>(max) - output.size();
                            run->overflow = true;
                        }

                        output.append(reinterpret_cast<const char *>(data), take);
                    } else {
                        run->reading--;
                    }

                    run->cond.notify_all();

                    if (size <= 0 || run->overflow) {
                        return;
                    }
                }

                (*reader)->read();
            }));
            *self = readers[i].get();
        }
    }

    for (auto &reader : readers) {
        if (reader) {
            reader->read();
        }
    }

    {
        std::unique_lock<std::mutex> lock(run->lock);
        auto done = [&] { return run->overflow || (run->ended && run->reading == 0); };

        if (timeout > 0) {
            const auto limit = std::chrono::duration<double, std::milli>(timeout);

            if (!run->cond.wait_for(lock, limit, done)) {
                run->error = -ETIMEDOUT;
            }
        } else {
            run->cond.wait(lock, done);
        }

        if (run->overflow) {
            run->error = -ENOBUFS;
        }

        if (run->error) {
            lock.unlock();
            process->kill(killSignal);
            lock.lock();
            run->cond.wait(lock, [&] { return run->ended; });
        }
    }

    readers.clear();
    writers.clear();

    std::vector<v8::Local<v8::Value>> output;

    for (size_t i = 0; i < options.stdio.size(); i++) {
        const bool piped = i > 0 && options.stdio[i].kind == ChildProcess::kStdio_Pipe;

        output.push_back(piped ? CopyToUint8Array(cx, run->output[i].data(), run->output[i].size())
                               : v8::Null(cx).As<v8::Value>());
    }

    Set(cx, result, "error", static_cast<double>(run->error));
    Set(cx, result, "pid", static_cast<double>(process->pid()));
    Set(cx, result, "status", static_cast<double>(run->code));
    Set(cx, result, "signal", static_cast<double>(run->signal));
    Set(cx, result, "output", v8::Array::New(cx, output.data(), output.size()));
    args.rval().set(result);

    return true;
}

/* kill(id, signal), or kill(0, signal, pid) for any process */
bool JSNodeNatives::kill(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node      = JSNode::Get(cx);
    const uint32_t id = static_cast<uint32_t>(ToInt(cx, args[0]));
    const int number  = static_cast<int>(ToInt(cx, args[1]));
    int64_t ret       = -ESRCH;

    if (id == 0) {
        ret = ChildProcess::Kill(ToInt(cx, args[2]), number);
    } else {
        auto process = node->m_Processes.find(id);

        if (process != node->m_Processes.end()) {
            ret = process->second->kill(number);
        }
    }

    args.rval().set(v8::Number::New(cx, static_cast<double>(ret)));

    return true;
}

bool JSNodeNatives::forget(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode::Get(cx)->m_Processes.erase(static_cast<uint32_t>(ToInt(cx, args[0])));

    return true;
}

/* openReader(fd) : 0, 1 or 2, which stays open */
bool JSNodeNatives::openReader(v8::Isolate *cx, JSCallArgs &args)
{
    const int fd = static_cast<int>(ToInt(cx, args[0]));
#ifdef _WIN32
    HANDLE handle = GetStdHandle(fd == 0 ? STD_INPUT_HANDLE : fd == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);

    if (!handle || handle == INVALID_HANDLE_VALUE) {
        args.rval().set(v8::Integer::New(cx, 0));
        return true;
    }

    const Core::PipeHandle pipe = reinterpret_cast<Core::PipeHandle>(handle);
#else
    const Core::PipeHandle pipe = fd;
#endif

    args.rval().set(v8::Integer::NewFromUnsigned(cx, addReader(JSNode::Get(cx), pipe, false)));

    return true;
}

bool JSNodeNatives::read(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node = JSNode::Get(cx);
    auto reader  = node->m_Readers.find(static_cast<uint32_t>(ToInt(cx, args[0])));

    if (reader != node->m_Readers.end()) {
        reader->second->read();
    }

    return true;
}

static PipeWriter::Callback WrittenTo(const Core::Messages::Handle &target, uint32_t id)
{
    return [target, id](int64_t error) { Post(target, new JSNode::Event{ kEvent_Written, id, error }); };
}

/* write(writer, view, id) */
bool JSNodeNatives::write(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node = JSNode::Get(cx);
    auto writer  = node->m_Writers.find(static_cast<uint32_t>(ToInt(cx, args[0])));
    Bytes bytes  = Bytes::Of(args[1]);

    if (writer != node->m_Writers.end()) {
        writer->second->write(bytes.store, bytes.data, bytes.size,
                              WrittenTo(node->messagesHandle(), static_cast<uint32_t>(ToInt(cx, args[2]))));
    }

    return true;
}

/* end(writer, id) */
bool JSNodeNatives::end(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node = JSNode::Get(cx);
    auto writer  = node->m_Writers.find(static_cast<uint32_t>(ToInt(cx, args[0])));

    if (writer != node->m_Writers.end()) {
        writer->second->end(WrittenTo(node->messagesHandle(), static_cast<uint32_t>(ToInt(cx, args[1]))));
    }

    return true;
}

bool JSNodeNatives::closePipe(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node      = JSNode::Get(cx);
    const uint32_t id = static_cast<uint32_t>(ToInt(cx, args[0]));

    node->m_Readers.erase(id);
    node->m_Writers.erase(id);

    return true;
}

/* watch(path, recursive) : its number, or -errno */
bool JSNodeNatives::watch(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node                  = JSNode::Get(cx);
    const uint32_t id             = node->next();
    Core::Messages::Handle target = node->messagesHandle();
    int64_t error                 = 0;
    auto watcher                  = FileWatcher::Create(
        ToStdString(cx, args[0]).c_str(), args[1]->IsTrue(),
        [id, target](bool renamed, const std::string &name, int64_t failed) {
            Post(target, new JSNode::Event{ kEvent_Watch, id, failed, renamed, name });
        },
        &error);

    if (watcher) {
        node->m_Watchers[id] = std::move(watcher);
    }

    args.rval().set(v8::Number::New(cx, watcher || error == 0 ? id : static_cast<double>(error)));

    return true;
}

bool JSNodeNatives::unwatch(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode::Get(cx)->m_Watchers.erase(static_cast<uint32_t>(ToInt(cx, args[0])));

    return true;
}

/* signal(number, whether it's listened to) */
bool JSNodeNatives::signal(v8::Isolate *cx, JSCallArgs &args)
{
    JSNode *node     = JSNode::Get(cx);
    const int number = static_cast<int>(ToInt(cx, args[0]));
    int64_t ret      = 0;

    if (args[1]->IsTrue()) {
        Core::Messages::Handle target = node->messagesHandle();

        ret = System::WatchSignal(number, [target](int signal) {
            Post(target, new JSNode::Event{ kEvent_Signal, static_cast<uint32_t>(signal) });
        });

        if (ret == 0) {
            node->m_Signals.insert(number);
        }
    } else {
        System::StopSignal(number);
        node->m_Signals.erase(number);
    }

    args.rval().set(v8::Number::New(cx, static_cast<double>(ret)));

    return true;
}

/* system(what), for "os" */
bool JSNodeNatives::system(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string what = ToStdString(cx, args[0]);
    v8::Local<v8::Value> value = v8::Undefined(cx);

    if (what == "cpus") {
        std::vector<v8::Local<v8::Value>> list;

        for (const System::CPU &cpu : System::GetCPUs()) {
            static const char *const names[] = { "user", "nice", "sys", "idle", "irq" };
            v8::Local<v8::Object> obj = JSUtils::NewObject(cx), times = JSUtils::NewObject(cx);

            for (int i = 0; i < 5; i++) {
                Set(cx, times, names[i], cpu.times[i]);
            }
            Set(cx, obj, "model", cpu.model);
            Set(cx, obj, "speed", static_cast<double>(cpu.speed));
            Set(cx, obj, "times", times);
            list.push_back(obj);
        }
        value = v8::Array::New(cx, list.data(), list.size());
    } else if (what == "addresses") {
        std::vector<v8::Local<v8::Value>> list;

        for (const System::Address &address : System::GetAddresses()) {
            v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

            Set(cx, obj, "name", address.name);
            Set(cx, obj, "address", address.address);
            Set(cx, obj, "netmask", address.netmask);
            Set(cx, obj, "family", address.isIPv6 ? std::string("IPv6") : std::string("IPv4"));
            Set(cx, obj, "mac", address.mac);
            Set(cx, obj, "internal", v8::Boolean::New(cx, address.isInternal));
            Set(cx, obj, "scopeid", address.scope);
            list.push_back(obj);
        }
        value = v8::Array::New(cx, list.data(), list.size());
    } else if (what == "user") {
        System::User user;
        int64_t error = 0;

        if (System::GetUser(&user, &error)) {
            v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

            Set(cx, obj, "uid", static_cast<double>(user.uid));
            Set(cx, obj, "gid", static_cast<double>(user.gid));
            Set(cx, obj, "username", user.name);
            Set(cx, obj, "homedir", user.home);
            Set(cx, obj, "shell", user.shell);
            value = obj;
        } else {
            value = v8::Number::New(cx, static_cast<double>(error));
        }
    } else if (what == "name") {
        std::string names[4];

        System::GetName(&names[0], &names[1], &names[2], &names[3]);

        v8::Local<v8::Value> values[4];

        for (int i = 0; i < 4; i++) {
            values[i] = ToJSString(cx, names[i]);
        }
        value = v8::Array::New(cx, values, 4);
    } else if (what == "load") {
        double load[3];
        v8::Local<v8::Value> values[3];

        System::GetLoad(load);

        for (int i = 0; i < 3; i++) {
            values[i] = v8::Number::New(cx, load[i]);
        }
        value = v8::Array::New(cx, values, 3);
    } else if (what == "hostname") {
        value = ToJSString(cx, System::GetHostname());
    } else if (what == "home") {
        value = ToJSString(cx, System::GetHome());
    } else if (what == "parallelism") {
        value = v8::Integer::New(cx, System::GetParallelism());
    } else if (what == "uptime") {
        value = v8::Number::New(cx, System::GetUptime());
    } else if (what == "free") {
        value = v8::Number::New(cx, static_cast<double>(System::GetFreeMemory()));
    } else if (what == "total") {
        value = v8::Number::New(cx, static_cast<double>(System::GetTotalMemory()));
    } else if (what == "limit") {
        value = v8::Number::New(cx, static_cast<double>(System::GetMemoryLimit()));
    }

    args.rval().set(value);

    return true;
}

/* priority(pid) : [0, priority] or [-errno], priority(pid, value) : -errno or 0 */
bool JSNodeNatives::priority(v8::Isolate *cx, JSCallArgs &args)
{
    const int64_t pid = ToInt(cx, args[0]);

    if (args[1]->IsNumber()) {
        const int64_t ret = System::SetPriority(pid, static_cast<int>(ToInt(cx, args[1])));

        args.rval().set(v8::Number::New(cx, static_cast<double>(ret)));
        return true;
    }

    int priority      = 0;
    const int64_t ret = System::GetPriority(pid, &priority);

    v8::Local<v8::Value> values[2] = { v8::Number::New(cx, static_cast<double>(ret)), v8::Integer::New(cx, priority) };

    args.rval().set(v8::Array::New(cx, values, 2));

    return true;
}

/* process(what), for "process" */
bool JSNodeNatives::process(v8::Isolate *cx, JSCallArgs &args)
{
    const std::string what     = ToStdString(cx, args[0]);
    v8::Local<v8::Value> value = v8::Undefined(cx);

    if (what == "memory") {
        v8::HeapStatistics heap;
        v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

        cx->GetHeapStatistics(&heap);
        Set(cx, obj, "rss", static_cast<double>(System::GetRSS()));
        Set(cx, obj, "heapTotal", static_cast<double>(heap.total_heap_size()));
        Set(cx, obj, "heapUsed", static_cast<double>(heap.used_heap_size()));
        Set(cx, obj, "external", static_cast<double>(heap.external_memory()));
        /* Not counted apart */
        Set(cx, obj, "arrayBuffers", 0);
        value = obj;
    } else if (what == "rss") {
        value = v8::Number::New(cx, static_cast<double>(System::GetRSS()));
    } else if (what == "usage") {
        const System::Usage usage = System::GetUsage();
        v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

        Set(cx, obj, "userCPUTime", static_cast<double>(usage.user));
        Set(cx, obj, "systemCPUTime", static_cast<double>(usage.system));
        Set(cx, obj, "maxRSS", static_cast<double>(usage.maxRSS));
        Set(cx, obj, "sharedMemorySize", 0);
        Set(cx, obj, "unsharedDataSize", 0);
        Set(cx, obj, "unsharedStackSize", 0);
        Set(cx, obj, "minorPageFault", static_cast<double>(usage.faultsMinor));
        Set(cx, obj, "majorPageFault", static_cast<double>(usage.faultsMajor));
        Set(cx, obj, "swappedOut", 0);
        Set(cx, obj, "fsRead", static_cast<double>(usage.blocksIn));
        Set(cx, obj, "fsWrite", static_cast<double>(usage.blocksOut));
        Set(cx, obj, "ipcSent", 0);
        Set(cx, obj, "ipcReceived", 0);
        Set(cx, obj, "signalsCount", 0);
        Set(cx, obj, "voluntaryContextSwitches", static_cast<double>(usage.switchesVoluntary));
        Set(cx, obj, "involuntaryContextSwitches", static_cast<double>(usage.switchesInvoluntary));
        value = obj;
    } else if (what == "executable") {
        value = ToJSString(cx, System::GetExecutable());
    } else if (what == "parent") {
        value = v8::Number::New(cx, static_cast<double>(System::GetParent()));
    } else if (what == "location") {
        /* Where the application is, which may be on a server */
        value = ToJSString(cx, Core::Path::GetCwd() ? Core::Path::GetCwd() : "");
    } else if (what == "cwd") {
        /* The directory of the application, or the one the server was started in */
        std::string dir = Core::Path::GetCwd() ? Core::Path::GetCwd() : "";

        if (!Core::FileSystem::IsAbsolute(dir.c_str())) {
            dir = Core::FileSystem::WorkingDir();
        }

        value = ToJSString(cx, dir);
    }

    args.rval().set(value);

    return true;
}

/* ids(what [, value]) : getuid()..., undefined on Windows */
bool JSNodeNatives::ids(v8::Isolate *cx, JSCallArgs &args)
{
#ifndef _WIN32
    const std::string what = ToStdString(cx, args[0]);
    const bool sets        = args[1]->IsNumber();
    const uint32_t value   = static_cast<uint32_t>(ToInt(cx, args[1]));
    double ret             = 0;

    if (what == "umask") {
        const mode_t before = umask(sets ? static_cast<mode_t>(value) : 0);

        if (!sets) {
            umask(before);
        }
        ret = before;
    } else if (what == "groups") {
        std::vector<gid_t> groups(static_cast<size_t>(std::max(0, getgroups(0, nullptr))));
        std::vector<v8::Local<v8::Value>> values;
        const int count = getgroups(static_cast<int>(groups.size()), groups.data());

        for (int i = 0; i < count; i++) {
            values.push_back(v8::Number::New(cx, groups[static_cast<size_t>(i)]));
        }
        if (std::find(groups.begin(), groups.end(), getegid()) == groups.end()) {
            values.push_back(v8::Number::New(cx, getegid()));
        }

        args.rval().set(v8::Array::New(cx, values.data(), values.size()));
        return true;
    } else if (sets) {
        const int failed = what == "uid" ? setuid(value) : what == "gid" ? setgid(value)
                           : what == "euid" ? seteuid(value) : setegid(value);

        ret = failed ? -errno : 0;
    } else {
        ret = what == "uid" ? getuid() : what == "gid" ? getgid() : what == "euid" ? geteuid() : getegid();
    }

    args.rval().set(v8::Number::New(cx, ret));
#else
    (void)cx;
    (void)args;
#endif

    return true;
}

/* terminal(fd) : undefined or [columns, rows], terminal(fd, raw) : -errno or 0 */
bool JSNodeNatives::terminal(v8::Isolate *cx, JSCallArgs &args)
{
    const int fd = static_cast<int>(ToInt(cx, args[0]));
    int columns = 0, rows = 0;

    if (args[1]->IsBoolean()) {
        args.rval().set(v8::Number::New(cx, static_cast<double>(System::SetTerminalRaw(fd, args[1]->IsTrue()))));
        return true;
    }

    if (System::IsTerminal(fd)) {
        System::GetTerminalSize(fd, &columns, &rows);

        v8::Local<v8::Value> values[2] = { v8::Integer::New(cx, columns), v8::Integer::New(cx, rows) };

        args.rval().set(v8::Array::New(cx, values, 2));
    }

    return true;
}

bool JSNodeNatives::hrtime(v8::Isolate *cx, JSCallArgs &args)
{
    args.rval().set(v8::BigInt::NewFromUnsigned(cx, Core::Utils::GetTick(false)));

    return true;
}

bool JSNodeNatives::exit(v8::Isolate *cx, JSCallArgs &args)
{
    if (args[1]->IsTrue()) {
        abort();
    }

    Core::Utils::Exit(static_cast<int>(ToInt(cx, args[0])));

    return true;
}

/* What console.log() wrote comes before what process.stdout does */
bool JSNodeNatives::flush(v8::Isolate *cx, JSCallArgs &args)
{
    fflush(nullptr);

    return true;
}

v8::Local<v8::Object> JSNodeNatives::constants(v8::Isolate *cx)
{
    v8::Local<v8::Object> all = JSUtils::NewObject(cx), files = JSUtils::NewObject(cx),
                          signals = JSUtils::NewObject(cx), errors = JSUtils::NewObject(cx);

#define NIDIUM_CONSTANT(obj, name) Set(cx, obj, #name, static_cast<double>(name));
#define NIDIUM_FLAG(name) Set(cx, files, "O_" #name, static_cast<double>(NIDIUM_O(name)));
#ifdef _WIN32
#define NIDIUM_O(name) _O_##name
#else
#define NIDIUM_O(name) O_##name
#endif
    NIDIUM_FLAG(RDONLY)
    NIDIUM_FLAG(WRONLY)
    NIDIUM_FLAG(RDWR)
    NIDIUM_FLAG(CREAT)
    NIDIUM_FLAG(EXCL)
    NIDIUM_FLAG(TRUNC)
    NIDIUM_FLAG(APPEND)
#ifndef _WIN32
    NIDIUM_FLAG(NOCTTY)
    NIDIUM_FLAG(DIRECTORY)
    NIDIUM_FLAG(NOFOLLOW)
    NIDIUM_FLAG(SYNC)
    NIDIUM_FLAG(DSYNC)
    NIDIUM_FLAG(NONBLOCK)
    NIDIUM_CONSTANT(files, S_IFIFO)
    NIDIUM_CONSTANT(files, S_IFBLK)
    NIDIUM_CONSTANT(files, S_IFLNK)
    NIDIUM_CONSTANT(files, S_IFSOCK)
    NIDIUM_CONSTANT(files, S_IRWXU)
    NIDIUM_CONSTANT(files, S_IRUSR)
    NIDIUM_CONSTANT(files, S_IWUSR)
    NIDIUM_CONSTANT(files, S_IXUSR)
    NIDIUM_CONSTANT(files, S_IRWXG)
    NIDIUM_CONSTANT(files, S_IRGRP)
    NIDIUM_CONSTANT(files, S_IWGRP)
    NIDIUM_CONSTANT(files, S_IXGRP)
    NIDIUM_CONSTANT(files, S_IRWXO)
    NIDIUM_CONSTANT(files, S_IROTH)
    NIDIUM_CONSTANT(files, S_IWOTH)
    NIDIUM_CONSTANT(files, S_IXOTH)
#else
    Set(cx, files, "S_IFIFO", _S_IFIFO);
    Set(cx, files, "S_IFLNK", 0120000);
    Set(cx, files, "S_IRUSR", _S_IREAD);
    Set(cx, files, "S_IWUSR", _S_IWRITE);
#endif
#ifdef __APPLE__
    NIDIUM_CONSTANT(files, O_SYMLINK)
#endif
#ifdef __linux__
    NIDIUM_CONSTANT(files, O_DIRECT)
    NIDIUM_CONSTANT(files, O_NOATIME)
#endif
    NIDIUM_CONSTANT(files, S_IFMT)
    NIDIUM_CONSTANT(files, S_IFREG)
    NIDIUM_CONSTANT(files, S_IFDIR)
    NIDIUM_CONSTANT(files, S_IFCHR)
    Set(cx, files, "F_OK", 0);
    Set(cx, files, "R_OK", 4);
    Set(cx, files, "W_OK", 2);
    Set(cx, files, "X_OK", 1);
    Set(cx, files, "COPYFILE_EXCL", Files::kCopy_Exclusive);
    Set(cx, files, "COPYFILE_FICLONE", Files::kCopy_Clone);
    Set(cx, files, "COPYFILE_FICLONE_FORCE", Files::kCopy_ForceClone);
    Set(cx, files, "UV_FS_SYMLINK_DIR", Files::kSymlink_Dir);
    Set(cx, files, "UV_FS_SYMLINK_JUNCTION", Files::kSymlink_Junction);
    Set(cx, files, "UV_DIRENT_UNKNOWN", Files::kEntry_Unknown);
    Set(cx, files, "UV_DIRENT_FILE", Files::kEntry_File);
    Set(cx, files, "UV_DIRENT_DIR", Files::kEntry_Dir);
    Set(cx, files, "UV_DIRENT_LINK", Files::kEntry_Link);
    Set(cx, files, "UV_DIRENT_FIFO", Files::kEntry_Fifo);
    Set(cx, files, "UV_DIRENT_SOCKET", Files::kEntry_Socket);
    Set(cx, files, "UV_DIRENT_CHAR", Files::kEntry_Char);
    Set(cx, files, "UV_DIRENT_BLOCK", Files::kEntry_Block);

#ifdef _WIN32
    /* The ones Node has there */
    Set(cx, signals, "SIGHUP", 1);
    Set(cx, signals, "SIGINT", 2);
    Set(cx, signals, "SIGQUIT", 3);
    Set(cx, signals, "SIGILL", 4);
    Set(cx, signals, "SIGABRT", 22);
    Set(cx, signals, "SIGFPE", 8);
    Set(cx, signals, "SIGKILL", 9);
    Set(cx, signals, "SIGSEGV", 11);
    Set(cx, signals, "SIGTERM", 15);
    Set(cx, signals, "SIGBREAK", 21);
    Set(cx, signals, "SIGWINCH", 28);
#else
    NIDIUM_CONSTANT(signals, SIGHUP)
    NIDIUM_CONSTANT(signals, SIGINT)
    NIDIUM_CONSTANT(signals, SIGQUIT)
    NIDIUM_CONSTANT(signals, SIGILL)
    NIDIUM_CONSTANT(signals, SIGTRAP)
    NIDIUM_CONSTANT(signals, SIGABRT)
    NIDIUM_CONSTANT(signals, SIGIOT)
    NIDIUM_CONSTANT(signals, SIGBUS)
    NIDIUM_CONSTANT(signals, SIGFPE)
    NIDIUM_CONSTANT(signals, SIGKILL)
    NIDIUM_CONSTANT(signals, SIGUSR1)
    NIDIUM_CONSTANT(signals, SIGSEGV)
    NIDIUM_CONSTANT(signals, SIGUSR2)
    NIDIUM_CONSTANT(signals, SIGPIPE)
    NIDIUM_CONSTANT(signals, SIGALRM)
    NIDIUM_CONSTANT(signals, SIGTERM)
    NIDIUM_CONSTANT(signals, SIGCHLD)
    NIDIUM_CONSTANT(signals, SIGCONT)
    NIDIUM_CONSTANT(signals, SIGSTOP)
    NIDIUM_CONSTANT(signals, SIGTSTP)
    NIDIUM_CONSTANT(signals, SIGTTIN)
    NIDIUM_CONSTANT(signals, SIGTTOU)
    NIDIUM_CONSTANT(signals, SIGURG)
    NIDIUM_CONSTANT(signals, SIGXCPU)
    NIDIUM_CONSTANT(signals, SIGXFSZ)
    NIDIUM_CONSTANT(signals, SIGVTALRM)
    NIDIUM_CONSTANT(signals, SIGPROF)
    NIDIUM_CONSTANT(signals, SIGWINCH)
    NIDIUM_CONSTANT(signals, SIGIO)
    NIDIUM_CONSTANT(signals, SIGSYS)
#ifdef __APPLE__
    NIDIUM_CONSTANT(signals, SIGINFO)
#else
    NIDIUM_CONSTANT(signals, SIGPOLL)
    NIDIUM_CONSTANT(signals, SIGPWR)
    NIDIUM_CONSTANT(signals, SIGSTKFLT)
#endif
#endif

    for (int i = 1; i < 256; i++) {
        const char *name = Files::ErrorName(i);

        if (strcmp(name, "UNKNOWN") != 0) {
            Set(cx, errors, name, i);
        }
    }
    Set(cx, errors, "ENOBUFS", ENOBUFS);
#undef NIDIUM_CONSTANT
#undef NIDIUM_FLAG
#undef NIDIUM_O

    Set(cx, all, "fs", files);
    Set(cx, all, "signals", signals);
    Set(cx, all, "errno", errors);

    return all;
}
// }}}

// {{{ JSNode
JSNode::JSNode(v8::Isolate *cx) : m_Cx(cx)
{
}

JSNode::~JSNode()
{
    /* Nothing calls JS anymore : their threads end here, what they posted is dropped */
    m_Watchers.clear();
    m_Readers.clear();
    m_Writers.clear();
    m_Processes.clear();

    for (int signal : m_Signals) {
        System::StopSignal(signal);
    }
    for (NodeTask *task : m_Tasks) {
        delete task;
    }

    this->cleanupMessages();
}

void JSNode::Destroy()
{
    JSNode *node = g_Node;

    g_Node = nullptr;
    delete node;
}

void JSNode::Exiting()
{
    if (!g_Node) {
        return;
    }

    v8::HandleScope scope(g_Node->m_Cx);
    v8::Local<v8::Value> ret;

    JSUtils::CallFunctionName(g_Node->m_Cx, g_Node->m_Native, "exiting", JSCallValues(), &ret);
}

JSNode *JSNode::Get(v8::Isolate *cx)
{
    if (!g_Node) {
        g_Node = new JSNode(cx);

        if (!g_Node->init()) {
            JSNode::Destroy();
        }
    }

    return g_Node;
}

bool JSNode::init()
{
#define NIDIUM_NATIVE(name) JS_FN(#name, JSNativeCall<JSNodeNatives::name>, 0, 0)
    static const JSFunctionSpec natives[] = {
        NIDIUM_NATIVE(files), NIDIUM_NATIVE(errorText), NIDIUM_NATIVE(location), NIDIUM_NATIVE(encode),
        NIDIUM_NATIVE(decode), NIDIUM_NATIVE(source), NIDIUM_NATIVE(hooks), NIDIUM_NATIVE(spawn),
        NIDIUM_NATIVE(spawnSync), NIDIUM_NATIVE(kill), NIDIUM_NATIVE(forget), NIDIUM_NATIVE(openReader),
        NIDIUM_NATIVE(read), NIDIUM_NATIVE(write), NIDIUM_NATIVE(end), NIDIUM_NATIVE(closePipe),
        NIDIUM_NATIVE(watch), NIDIUM_NATIVE(unwatch), NIDIUM_NATIVE(signal), NIDIUM_NATIVE(system),
        NIDIUM_NATIVE(priority), NIDIUM_NATIVE(process), NIDIUM_NATIVE(ids), NIDIUM_NATIVE(terminal),
        NIDIUM_NATIVE(hrtime), NIDIUM_NATIVE(exit), NIDIUM_NATIVE(flush),
        NIDIUM_NATIVE(compressor), NIDIUM_NATIVE(compress), NIDIUM_NATIVE(setCompressor), NIDIUM_NATIVE(crc32),
        JS_FS_END
    };
#undef NIDIUM_NATIVE
    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Object> native = JSUtils::NewObject(m_Cx), ops = JSUtils::NewObject(m_Cx);

    if (!JSUtils::DefineFunctions(m_Cx, native, natives)) {
        return false;
    }

    for (int i = 0; i < kFile_Count; i++) {
        Set(m_Cx, ops, kFileOps[i], i);
    }

#ifdef _WIN32
    const char *platform = "win32";
#elif defined(__APPLE__) && TARGET_OS_IPHONE
    const char *platform = "ios";
#elif defined(__APPLE__)
    const char *platform = "darwin";
#else
    const char *platform = "linux";
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    const char *arch = "arm64";
#else
    const char *arch = "x64";
#endif

    Set(m_Cx, native, "ops", ops);
    Set(m_Cx, native, "constants", JSNodeNatives::constants(m_Cx));
    Set(m_Cx, native, "pid", static_cast<double>(getpid()));
    Set(m_Cx, native, "platform", std::string(platform));
    Set(m_Cx, native, "arch", std::string(arch));
    Set(m_Cx, native, "version", std::string(NIDIUM_VERSION_STR));
    Set(m_Cx, native, "v8", std::string(v8::V8::GetVersion()));

    m_Native = native;

    /* bootstrap.js gives the function that loads the others */
    v8::Local<v8::Value> name = JSUtils::NewString(m_Cx, "bootstrap");
    v8::Local<v8::Value> function, require;

    if (!JSUtils::CallFunctionName(m_Cx, native, "source", JSCallValues(&name, 1), &function)) {
        return false;
    }

    v8::Local<v8::Value> args[4] = { v8::Undefined(m_Cx), v8::Undefined(m_Cx), v8::Undefined(m_Cx), native };

    if (!JSUtils::CallFunctionValue(m_Cx, v8::Local<v8::Object>(), function, args, &require)
        || !require->IsFunction()) {
        return false;
    }

    m_Require = require.As<v8::Function>();

    return true;
}

v8::Local<v8::Object> JSNode::LoadModule(v8::Isolate *cx, const char *name)
{
    JSNode *node                = JSNode::Get(cx);
    v8::Local<v8::Value> arg    = JSUtils::NewString(cx, name);
    v8::Local<v8::Value> module;

    if (!node || !JSUtils::CallFunctionValue(cx, v8::Local<v8::Object>(), node->m_Require, JSCallValues(&arg, 1), &module)
        || !module->IsObject()) {
        return v8::Local<v8::Object>();
    }

    return module.As<v8::Object>();
}

/* The ones that can be imported. The others are for them */
#define NIDIUM_NODE_MODULES(V)                                                                                         \
    V("buffer")                                                                                                        \
    V("child_process")                                                                                                 \
    V("events")                                                                                                        \
    V("fs")                                                                                                            \
    V("fs/promises")                                                                                                   \
    V("os")                                                                                                            \
    V("path")                                                                                                          \
    V("path/posix")                                                                                                    \
    V("path/win32")                                                                                                    \
    V("process")                                                                                                       \
    V("stream")                                                                                                        \
    V("stream/promises")                                                                                               \
    V("string_decoder")                                                                                                \
    V("zlib")

void JSNode::RegisterModules()
{
#define NIDIUM_REGISTER(name)                                                                                          \
    JSModuleLoader::RegisterNative("node:" name, [](v8::Isolate *cx) { return JSNode::LoadModule(cx, name); });
    NIDIUM_NODE_MODULES(NIDIUM_REGISTER)
#undef NIDIUM_REGISTER
}

std::string JSNode::Resolve(const std::string &name)
{
    const std::string bare = name.compare(0, 5, "node:") == 0 ? name.substr(5) : name;

#define NIDIUM_FIND(known)                                                                                             \
    if (bare == known) {                                                                                               \
        return "node:" known;                                                                                          \
    }
    NIDIUM_NODE_MODULES(NIDIUM_FIND)
#undef NIDIUM_FIND

    return "";
}

bool JSNode::SetupProcess(v8::Isolate *cx, v8::Local<v8::Object> process, int argc, char **argv)
{
    JSNode *node = JSNode::Get(cx);
    std::vector<v8::Local<v8::Value>> list;

    if (!node) {
        return false;
    }

    for (int i = 0; i < argc; i++) {
        list.push_back(JSUtils::NewString(cx, argv[i]));
    }

    v8::Local<v8::Object> native = node->m_Native;

    Set(cx, native, "global", process);
    Set(cx, native, "argv", v8::Array::New(cx, list.data(), list.size()));

    return !JSNode::LoadModule(cx, "process").IsEmpty();
}

void JSNode::RunJobs(v8::Isolate *cx)
{
    JSNode *node = g_Node && g_Node->m_Cx == cx && g_Node->m_Ticks ? g_Node : nullptr;
    const uint8_t *waiting = node ? static_cast<const uint8_t *>(node->m_Ticks->Data()) : nullptr;

    do {
        if (waiting && *waiting) {
            v8::HandleScope scope(cx);
            /* What one throws is reported, the next ones run */
            JSAutoReport report(cx);

            JSUtils::CallFunctionValue(cx, v8::Local<v8::Object>(), node->m_OnTick, JSCallValues(), nullptr);
        }

        cx->PerformMicrotaskCheckpoint();
        /* (the context may be going) */
    } while (waiting && g_Node == node && *waiting && !cx->IsExecutionTerminating());
}

bool JSNode::Uncaught(v8::Isolate *cx, v8::Local<v8::Value> error, v8::Local<v8::Object> promise)
{
    static thread_local bool running = false;

    if (!g_Node || g_Node->m_Cx != cx || !g_Node->m_Ticks || running) {
        return false;
    }

    v8::HandleScope scope(cx);
    v8::TryCatch tc(cx);
    v8::Local<v8::Value> args[2] = { error, JSUtils::ObjectOrNullValue(cx, promise) };
    v8::Local<v8::Value> handled;
    v8::Local<v8::Function> hook = g_Node->m_OnUncaught;

    /* Not JSUtils::CallFunctionValue() : this is what its end calls */
    running       = true;
    const bool ok = hook->Call(cx->GetCurrentContext(), v8::Undefined(cx), 2, args).ToLocal(&handled);
    running       = false;

    return ok && handled->IsTrue();
}

void JSNode::onMessage(const SharedMessages::Message &msg)
{
    std::unique_ptr<Event> event(static_cast<Event *>(msg.dataPtr()));
    v8::HandleScope scope(m_Cx);
    v8::Local<v8::Value> args[5]
        = { v8::Integer::New(m_Cx, event->kind), v8::Integer::NewFromUnsigned(m_Cx, event->id),
            v8::Number::New(m_Cx, static_cast<double>(event->a)), v8::Number::New(m_Cx, static_cast<double>(event->b)),
            v8::Undefined(m_Cx) };

    if (event->kind == kEvent_Data && event->a > 0) {
        args[4] = CopyToUint8Array(m_Cx, event->data.data(), event->data.size());
    } else if (event->kind == kEvent_Watch) {
        args[4] = ToJSString(m_Cx, event->data);
    }

    JSUtils::CallFunctionValue(m_Cx, v8::Local<v8::Object>(), m_OnEvent, args, nullptr);
}

void JSNode::onMessageLost(const SharedMessages::Message &msg)
{
    delete static_cast<Event *>(msg.dataPtr());
}
// }}}

} // namespace Binding
} // namespace Nidium
