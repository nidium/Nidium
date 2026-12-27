/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsnode_h__
#define binding_jsnode_h__

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Binding/JSApi.h"
#include "Core/ChildProcess.h"
#include "Core/FileWatcher.h"
#include "Core/Messages.h"

namespace Nidium {
namespace Binding {

/*
    The modules of Node.js nidium has : path, events, buffer, os, process, fs, child_process and what
    they need (notes/node.md). They are JS (src/Binding/node, embedded by cmake), over the natives
    here, which are over Core/Files.h, ChildProcess.h, FileWatcher.h and System.h.

    There is one JSNode, of the main context. A module is evaluated when it's first imported, but
    "process", which is a global.
*/
class JSNode : public Core::Messages
{
public:
    /* Makes them importable, as "fs" and "node:fs" */
    static void RegisterModules();
    /* The global |process| gets what the one of Node has */
    static bool SetupProcess(v8::Isolate *cx, v8::Local<v8::Object> process, int argc, char **argv);
    /* The application ends without process.exit() : the listeners of "exit" */
    static void Exiting();
    /* Before the context goes : its processes, watchers and files */
    static void Destroy();

    /* "node:fs", if |name| is one of them : what an import of it means. Otherwise empty */
    static std::string Resolve(const std::string &name);

    /* The jobs of the promises, with the ones of process.nextTick() before them */
    static void RunJobs(v8::Isolate *cx);
    /* The listeners of "uncaughtException" and "unhandledRejection". true if there was one */
    static bool Uncaught(v8::Isolate *cx, v8::Local<v8::Value> error, v8::Local<v8::Object> promise);

    /* Something for JS, from another thread */
    struct Event
    {
        int kind;
        uint32_t id;
        int64_t a = 0;
        int64_t b = 0;
        std::string data;
    };

    void onMessage(const Core::SharedMessages::Message &msg) override;
    void onMessageLost(const Core::SharedMessages::Message &msg) override;

    class FileTask;

private:
    friend struct JSNodeNatives;

    explicit JSNode(v8::Isolate *cx);
    ~JSNode() override;

    static JSNode *Get(v8::Isolate *cx);
    static v8::Local<v8::Object> LoadModule(v8::Isolate *cx, const char *name);

    bool init();
    /* What is started, by the number JS has for it */
    uint32_t next()
    {
        return ++m_Next;
    }

    v8::Isolate *m_Cx;
    JSPersistent<v8::Object> m_Native;
    JSPersistent<v8::Function> m_Require;
    JSPersistent<v8::Function> m_OnTick;
    JSPersistent<v8::Function> m_OnUncaught;
    JSPersistent<v8::Function> m_OnEvent;
    /* One byte JS writes : something waits for the next tick */
    std::shared_ptr<v8::BackingStore> m_Ticks;

    uint32_t m_Next = 0;
    std::unordered_map<uint32_t, std::unique_ptr<Core::ChildProcess>> m_Processes;
    std::unordered_map<uint32_t, std::unique_ptr<Core::PipeReader>> m_Readers;
    std::unordered_map<uint32_t, std::unique_ptr<Core::PipeWriter>> m_Writers;
    std::unordered_map<uint32_t, std::unique_ptr<Core::FileWatcher>> m_Watchers;
    std::unordered_set<int> m_Signals;
    std::unordered_set<FileTask *> m_Tasks;
};

} // namespace Binding
} // namespace Nidium

#endif
