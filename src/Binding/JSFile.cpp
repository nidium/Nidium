/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSFile.h"

// sync API should have a different constructor (new FileSync)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <ape_netlib.h>
#include "Binding/JSApi.h"

#include "Binding/JSUtils.h"
#include "IO/Stream.h"
#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"


using Nidium::Core::Path;
using Nidium::Core::SharedMessages;
using Nidium::IO::Stream;
using Nidium::IO::File;

namespace Nidium {
namespace Binding {

JSFile::~JSFile()
{
    if (m_Encoding) {
        free(m_Encoding);
    }

    File *file = this->getFile();
    if (file) {
        delete file;
    }
}

class JSFileAsyncReader : public Core::Messages
{
public:
    static int DeleteStream(void *arg)
    {
        Stream *stream = static_cast<Stream *>(arg);

        delete stream;

        return 0;
    }

    void onMessage(const SharedMessages::Message &msg)
    {

        v8::Isolate *cx   = static_cast<v8::Isolate *>(m_Args[0].toPtr());
        ape_global *ape = (ape_global *)NidiumJS::GetContextPrivate(cx);
        v8::Local<v8::Value> params[2];
        params[0] = v8::Null(cx);
        params[1] = v8::Undefined(cx);
        v8::Local<v8::Value> rval;

        Stream *stream = static_cast<Stream *>(m_Args[2].toPtr());

        nidiumRootedThingRef *ref = (nidiumRootedThingRef *)m_Args[7].toPtr();

        if (!ref) {
            return;
        }

        v8::Local<v8::Object> callback = ref->get();

        char *encoding = static_cast<char *>(m_Args[1].toPtr());

        switch (msg.event()) {
            case Stream::kEvents_Error: {
                Stream::Errors err
                    = static_cast<Stream::Errors>(msg.m_Args[0].toInt());
                ndm_logf(NDM_LOG_ERROR, "JSFile", "Got an error : %d", err);
                params[0] = JSUtils::NewString(cx, "Stream error");
            } break;
            case Stream::kEvents_ReadBuffer: {
                v8::Local<v8::Value> ret;
                buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());
                if (JSUtils::StrToJsval(
                        cx, reinterpret_cast<const char *>(buf->data),
                        buf->used, &ret, encoding)) {

                    params[1] = ret;
                }
                break;
            }
            default:
                return;
        }

        if (JSUtils::IsCallable(callback)) {

            v8::Local<v8::Value> cb = callback;
            JSUtils::CallFunctionValue(cx, {}, cb, params, &rval);
        }

        NidiumLocalContext::UnrootObject(ref);

        stream->setListener(NULL);

        free(encoding);

        delete this;

        APE_timer_create(ape, 0, JSFileAsyncReader::DeleteStream, stream);
    }

    Core::Args m_Args;
};

bool JSFile::HandleError(v8::Isolate *cx,
                         const SharedMessages::Message &msg,
                         v8::Local<v8::Value> *vals)
{
    switch (msg.event()) {
        case File::kEvents_OpenError:
            // todo : replace by error object
            *vals = JSUtils::NewString(cx, "Open error");
            break;
        case File::kEvents_SeekError:
            *vals = JSUtils::NewString(cx, "Seek error");
            break;
        case File::kEvents_ReadError:
            *vals = JSUtils::NewString(cx, "read error");
            break;
        case File::kEvents_WriteError:
            *vals = JSUtils::NewString(cx, "write error");
            break;
        default:
            *vals = v8::Null(cx); // no error
            return false;
    }

    return true;
}

static const char *JSFile_dirtype_to_str(const dirent *entry)
{
    switch (entry->d_type) {
        case DT_DIR:
            return "dir";
        case DT_REG:
            return "file";
        case DT_LNK:
            return "link";
        case DT_SOCK:
            return "socket";
        default:
            return "unknown";
    }
}

void JSFile::onMessage(const SharedMessages::Message &msg)
{
    v8::Isolate *cx = m_Cx;

    v8::Local<v8::Value> params[2];
    v8::Local<v8::Value> rval;

    params[1] = v8::Undefined(cx);

    if (!JSFile::HandleError(cx, msg, &params[0])) {
        switch (msg.event()) {
            case File::kEvents_ReadSuccess: {
                buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());
                JSUtils::StrToJsval(cx,
                                    reinterpret_cast<const char *>(buf->data),
                                    buf->used, &params[1], m_Encoding);
                break;
            }
            case File::kEvents_WriteSuccess:
                params[1] = v8::Number::New(cx, msg.m_Args[0].toInt64());
                break;
            case File::kEvents_ListFiles: {
                File::DirEntries *entries
                    = (File::DirEntries *)msg.m_Args[0].toPtr();
                v8::Local<v8::Object> arr = JSUtils::NewArray(cx, entries->size);

                for (int i = 0; i < entries->size; i++) {
                    v8::Local<v8::Object> entry = JSUtils::NewObject(cx);

                    v8::Local<v8::Value> val = entry;
                    JSUtils::SetElement(cx, arr, i, val);

                    v8::Local<v8::String> name = JSUtils::NewString(cx, entries->lst[i].d_name);
                    NIDIUM_JSOBJ_SET_PROP_STR(entry, "name", name);

                    NIDIUM_JSOBJ_SET_PROP_CSTR(
                        entry, "type", JSFile_dirtype_to_str(&entries->lst[i]));
                }

                params[1] = arr;
            }
        }
    }

    nidiumRootedThingRef *ref = (nidiumRootedThingRef *)msg.m_Args[7].toPtr();

    if (!ref) {
        return;
    }

    v8::Local<v8::Object> callback = ref->get();

    if (JSUtils::IsCallable(callback)) {

        v8::Local<v8::Value> cb = callback;
        v8::Local<v8::Object> jsthis = getJSObject();

        JSUtils::CallFunctionValue(cx, jsthis, cb, params, &rval);
    }

    if (!this->getFile()->hasTaskOrMessagePending()) {
        this->unroot();
    }

    NidiumLocalContext::UnrootObject(ref);

}

v8::Local<v8::Object> JSFile::GenerateJSObject(v8::Isolate *cx, const char *path)
{
    File *file;
    JSFile *jsfile;

    jsfile = new JSFile(path);
    file = new File(path);
    file->setListener(jsfile);
    file->setAutoClose(false);

    jsfile->setFile(file);

    v8::Local<v8::Object> ret = JSFile::CreateObject(cx, jsfile);

    return ret;
}

File *JSFile::GetFileFromJSObject(v8::Isolate *cx, v8::Local<v8::Object> jsobj)
{
    JSFile *nfio = JSFile::GetInstance(jsobj);

    return nfio ? nfio->getFile() : NULL;
}


bool JSFile::JSGetter_filesize(v8::Isolate *cx, JSRval vp)
{
    File *file = this->getFile();

    vp.set(v8::Number::New(cx, file->getFileSize()));

    return true;
}

bool JSFile::JSGetter_filename(v8::Isolate *cx, JSRval vp)
{
    File *file = this->getFile();

    vp.setString(JSUtils::NewString(cx, file->getFullPath()));

    return true;
}

bool JSFile::JS_isDir(v8::Isolate *cx, JSCallArgs &args)
{
    File *file = this->getFile();

    if (!file->isOpen()) {
        JSUtils::ReportError(cx, "File has not been opened");
        return false;
    }

    args.rval().setBoolean(file->isDir());

    return true;
}

bool JSFile::JS_rm(v8::Isolate *cx, JSCallArgs &args)
{
    this->getFile()->rm();

    return true;
}

bool JSFile::JS_rmrf(v8::Isolate *cx, JSCallArgs &args)
{
    this->getFile()->rmrf();

    return true;
}

bool JSFile::JS_listFiles(v8::Isolate *cx, JSCallArgs &args)
{
    File *file = this->getFile();

    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {
        return false;
    }

    v8::Local<v8::Object> cb = JSUtils::ToObjectOrNull(args[0]);

    nidiumRootedThingRef *ref =
        NidiumLocalContext::RootNonHeapObjectUntilShutdown(cb);

    /*
        If the directory is not open, open it anyway
    */
    if (!file->isOpen()) {
        file->open("r");
    }

    ndm_logf(NDM_LOG_DEBUG, "JSFile", "List file to %p", ref);
    file->listFiles(ref);

    this->root();

    return true;
}

bool JSFile::JS_seek(v8::Isolate *cx, JSCallArgs &args)
{
    double seek_pos;

    if (!ConvertArgs(cx, args, 1, &seek_pos)) {
        return false;
    }

    if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
        return false;
    }

    nidiumRootedThingRef *ref =
        NidiumLocalContext::RootNonHeapObjectUntilShutdown(JSUtils::ToObjectOrNull(args[1]));

    this->getFile()->seek(seek_pos, ref);

    this->root();

    return true;
}

bool JSFile::JS_write(v8::Isolate *cx, JSCallArgs &args)
{
    File *file = this->getFile();

    if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
        return false;
    }

    if (args[0]->IsString()) {
        v8::Local<v8::String> str = args[0].As<v8::String>();
        JSAutoByteString cstr;

        if (m_Encoding && strcmp(m_Encoding, "utf8") == 0) {
            cstr.encodeUtf8(cx, str);
        } else {
            cstr.encodeLatin1(cx, str);
        }

        nidiumRootedThingRef *ref =
            NidiumLocalContext::RootNonHeapObjectUntilShutdown(JSUtils::ToObjectOrNull(args[1]));

        file->write(cstr.ptr(), cstr.length(), ref);
    } else if (args[0]->IsObject()) {
        v8::Local<v8::Object> jsobj = JSUtils::ToObjectOrNull(args[0]);

        if (jsobj.IsEmpty() || !jsobj->IsArrayBuffer()) {
            JSUtils::ReportError(cx,
                           "INVALID_VALUE : only accept string or ArrayBuffer");
            return false;
        }
        uint32_t len  = jsobj.As<v8::ArrayBuffer>()->ByteLength();

        uint8_t *data = JSUtils::BufferData(jsobj);

        nidiumRootedThingRef *ref =
            NidiumLocalContext::RootNonHeapObjectUntilShutdown(JSUtils::ToObjectOrNull(args[1]));

        file->write(reinterpret_cast<char *>(data), len, ref);
    } else {
        JSUtils::ReportError(cx, "INVALID_VALUE : only accept string or ArrayBuffer");
        return false;
    }

    this->root();

    return true;
}

bool JSFile::JS_read(v8::Isolate *cx, JSCallArgs &args)
{
    double read_size;

    if (!ConvertArgs(cx, args, 1, &read_size)) {
        return false;
    }

    if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
        return false;
    }

    nidiumRootedThingRef *ref =
        NidiumLocalContext::RootNonHeapObjectUntilShutdown(JSUtils::ToObjectOrNull(args[1]));

    this->getFile()->read(static_cast<uint64_t>(read_size), ref);

    this->root();

    return true;
}

bool JSFile::JS_close(v8::Isolate *cx, JSCallArgs &args)
{
    this->getFile()->close();

    this->root();

    return true;
}

bool JSFile::JS_open(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> modes;

    if (!ConvertArgs(cx, args, 1, &modes)) {
        return false;
    }

    ndm_logf(NDM_LOG_DEBUG, "JSFile", "Argc is %d", args.length());

    if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
        return false;
    }

    JSAutoByteString cmodes(cx, modes);

    nidiumRootedThingRef *ref =
        NidiumLocalContext::RootNonHeapObjectUntilShutdown(JSUtils::ToObjectOrNull(args[1]));

    this->getFile()->open(cmodes.ptr(), ref);

    this->root();

    return true;
}

bool JSFile::JSStatic_read(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Object> opt;
    v8::Local<v8::Object> secondarg;
    v8::Local<v8::String> filename;

    NIDIUM_JS_INIT_OPT();

    v8::Local<v8::Value> argcallback;

    char *cencoding   = NULL;

    if (!ConvertArgs(cx, args, 2, &filename, &secondarg)) {
        return false;
    }

    if (!args[1]->IsFunction()) {

        if (!args.requireAtLeast(cx, "read", 3)) {
            return false;
        }

        opt         = JSUtils::ToObjectOrNull(args[1]);
        argcallback = args[2];
    } else {
        argcallback = args[1];
    }

    if (!JSUtils::ReportIfNotFunction(cx, argcallback)) {
        return false;
    }

    JSAutoByteString cfilename(cx, filename);

    nidiumRootedThingRef *ref =
        NidiumLocalContext::RootNonHeapObjectUntilShutdown(argcallback.As<v8::Object>());

    Stream *stream = Stream::Create(Path(cfilename.ptr()));

    if (!stream) {
        JSUtils::ReportError(cx, "Couldn't open stream");
        return false;
    }

    NIDIUM_JS_GET_OPT_TYPE(opt, "encoding", String)
    {
        JSAutoByteString encoding(cx, __curopt.As<v8::String>());
        cencoding = strdup(encoding.ptr());
    }

    JSFileAsyncReader *async = new JSFileAsyncReader();
    async->m_Args[0].set(cx);
    async->m_Args[1].set(cencoding);
    async->m_Args[2].set(stream);

    /* XXX RootedObject */
    async->m_Args[7].set(ref);

    stream->setListener(async);
    stream->getContent();

    return true;
}


bool JSFile::JSStatic_readSync(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> filename;
    v8::Local<v8::Object> opt;

    char *buf;
    size_t len;

    NIDIUM_JS_INIT_OPT();

    if (!ConvertArgs(cx, args, 1, &filename, &opt)) {
        return false;
    }

    JSAutoByteString cfilename(cx, filename);
    Path path(cfilename.ptr());

    if (!path.GetScheme()->AllowSyncStream()) {
        JSUtils::ReportError(cx, "Can't open this file for sync read");
        return false;
    }

    Core::PtrAutoDelete<Stream *> stream(path.CreateStream());

    if (!stream.ptr() || !stream.ptr()->getContentSync(&buf, &len)) {
        args.rval().setNull();
        ndm_log(NDM_LOG_ERROR, "JSFile", "Couldn't read the file");
        return true;
    }

    Core::PtrAutoDelete<char *> cbuf(buf, free);
    char *cencoding = NULL;
    JSAutoByteString encoding;

    NIDIUM_JS_GET_OPT_TYPE(opt, "encoding", String)
    {
        encoding.encodeLatin1(cx, __curopt.As<v8::String>());
        cencoding = encoding.ptr();
    }

    v8::Local<v8::Value> ret;

    if (!JSUtils::StrToJsval(cx, buf, len, &ret, cencoding)) {
        return false;
    }

    args.rval().set(ret);

    return true;
}


// }}}
// {{{ Sync implementation
bool JSFile::JS_openSync(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "First argument must be a string");
        return false;
    }

    if (!this->allowSyncStream()) {
        JSUtils::ReportError(cx, "Can't open this file for sync read");
        return false;
    }

    JSAutoByteString mode(cx, args[0].As<v8::String>());
    int err = 0;

    File *file = this->getFile();

    if (!file->openSync(mode.ptr(), &err) || err != 0) {
        JSUtils::ReportError(cx, "Failed to open file : %s (errno %d)\n",
                       strerror(err), err);
        return false;
    }

    return true;
}

bool JSFile::JS_readSync(v8::Isolate *cx, JSCallArgs &args)
{
    int err;
    char *bufferPtr;
    v8::Local<v8::Value> ret;

    File *file = this->getFile();

    if (!this->allowSyncStream()) {
        JSUtils::ReportError(cx, "Can't read this file synchronously");
        return false;
    }

    if (!file->isOpen()) {
        int openError = 0;
        if (!file->openSync("r", &openError)) {
            JSUtils::ReportError(cx, "Failed to open file : %s (errno %d)",
                           strerror(openError), openError);
            return false;
        }
    }

    uint64_t len = file->getFileSize();
    if (args.length() > 0 && args[0]->IsNumber()) {
        double asked = args[0].As<v8::Number>()->Value();

        len = asked > 0 ? static_cast<uint64_t>(asked) : 0;
    }

    ssize_t readSize = file->readSync(len, &bufferPtr, &err);
    Core::PtrAutoDelete<char *> buffer(bufferPtr, free);

    if (readSize < 0) {
        if (err == 0) {
            JSUtils::ReportError(cx, "Unable to read file : %s",
                           !file->isOpen() ? "not opened"
                                           : "is it a directory?");
        } else {
            JSUtils::ReportError(cx, "Failed to read file : %s (errno %d)",
                           strerror(err), err);
        }
        return false;
    }

    if (!JSUtils::StrToJsval(cx, buffer, readSize, &ret, m_Encoding)) {
        return false;
    }

    args.rval().set(ret);

    return true;
}

bool JSFile::JS_seekSync(v8::Isolate *cx, JSCallArgs &args)
{
    File *file = this->getFile();

    size_t seekPos;
    int err;
    int ret;

    if (!args[0]->IsNumber()) {
        JSUtils::ReportError(cx, "First argument must be a number");
        return false;
    }

    seekPos = static_cast<size_t>(args[0].As<v8::Number>()->Value());
    ret     = file->seekSync(seekPos, &err);

    if (ret != 0) {
        char errStr[2048];
        if (err == 0) {
            snprintf(errStr, 2047, "Unable to seek to %zd : %s", seekPos,
                     "Not opened or file is a directory");
        } else {
            snprintf(errStr, 2047, "Failed to seek to %zd : %s (errno %d)",
                     seekPos, strerror(err), err);
        }

        JSUtils::ReportError(cx, errStr);
        return false;
    }

    return true;
}

bool JSFile::JS_writeSync(v8::Isolate *cx, JSCallArgs &args)
{
    File *file = this->getFile();
    int err, ret;

    if (args[0]->IsString()) {
        v8::Local<v8::String> str = args[0].As<v8::String>();
        JSAutoByteString cstr;

        if (m_Encoding && strcmp(m_Encoding, "utf8") == 0) {
            cstr.encodeUtf8(cx, str);
        } else {
            cstr.encodeLatin1(cx, str);
        }

        ret =file->writeSync(cstr.ptr(), cstr.length(), &err);
    } else if (args[0]->IsObject()) {
        v8::Local<v8::Object> jsobj = JSUtils::ToObjectOrNull(args[0]);

        if (jsobj.IsEmpty() || !jsobj->IsArrayBuffer()) {
            JSUtils::ReportError(cx,
                           "INVALID_VALUE : only accept string or ArrayBuffer");
            return false;
        }

        uint32_t len  = jsobj.As<v8::ArrayBuffer>()->ByteLength();

        uint8_t *data = JSUtils::BufferData(jsobj);

        ret = file->writeSync(reinterpret_cast<char *>(data), len, &err);
    } else {
        JSUtils::ReportError(cx, "INVALID_VALUE : only accept string or ArrayBuffer");
        return false;
    }

    if (err != 0 || ret < 0) {
        JSUtils::ReportError(cx, "Failed to write : %s",
                       (ret < 0 ? "Not opened or file is a directory" : strerror(err)));
        return false;
    }

    return true;
}

bool JSFile::JS_closeSync(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->allowSyncStream()) {
        JSUtils::ReportError(cx, "Can't close this file synchronously");
        return false;
    }

    this->getFile()->closeSync();

    return true;
}

JSFile *JSFile::Constructor(v8::Isolate *cx,
    JSCallArgs &args, v8::Local<v8::Object> obj)
{
    File *file;
    JSFile *jsfile;

    v8::Local<v8::String> url;
    v8::Local<v8::Object> opt;

    if (!ConvertArgs(cx, args, 1, &url, &opt)) {
        return nullptr;
    }

    JSAutoByteString curl(cx, url);

    jsfile = new JSFile(curl.ptr());

    if (!jsfile->getPath() || !jsfile->allowSyncStream()) {
        JSUtils::ReportError(cx, "FileIO : Invalid file path");
        return nullptr;
    }

    file = new File(jsfile->getPath());
    file->setListener(jsfile);
    file->setAutoClose(false);

    NIDIUM_JS_INIT_OPT();

    NIDIUM_JS_GET_OPT_TYPE(opt, "encoding", String)
    {
        JSAutoByteString encoding(cx, __curopt.As<v8::String>());
        jsfile->m_Encoding = strdup(encoding.ptr());
    }

    jsfile->setFile(file);

    return jsfile;
}

JSPropertySpec *JSFile::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSFile, filesize),
        CLASSMAPPER_PROP_G(JSFile, filename),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSFile::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSFile, open, 2),
        CLASSMAPPER_FN(JSFile, openSync, 1),
        CLASSMAPPER_FN(JSFile, read, 2),
        CLASSMAPPER_FN(JSFile, readSync, 0),
        CLASSMAPPER_FN(JSFile, seek, 2),
        CLASSMAPPER_FN(JSFile, seekSync, 1),
        CLASSMAPPER_FN(JSFile, close, 0),
        CLASSMAPPER_FN(JSFile, closeSync, 0),
        CLASSMAPPER_FN(JSFile, write, 2),
        CLASSMAPPER_FN(JSFile, writeSync, 1),

        CLASSMAPPER_FN(JSFile, isDir, 0),
        CLASSMAPPER_FN(JSFile, listFiles, 1),

        CLASSMAPPER_FN(JSFile, rm, 0),
        CLASSMAPPER_FN(JSFile, rmrf, 0),
        JS_FS_END
    };

    return funcs;
}

JSFunctionSpec *JSFile::ListStaticMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_STATIC(JSFile, read, 2),
        CLASSMAPPER_FN_STATIC(JSFile, readSync, 1),
        JS_FS_END
    };

    return funcs;
}

void JSFile::RegisterObject(v8::Isolate *cx)
{
    JSFile::ExposeClass<1>(cx, "File");
}



} // namespace Binding
} // namespace Nidium
