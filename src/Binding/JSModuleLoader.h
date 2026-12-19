/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsmoduleloader_h__
#define binding_jsmoduleloader_h__

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Binding/JSApi.h"

namespace Nidium {
namespace Binding {

/*
    ES modules : static imports, import() and import.meta, for the main
    context (the threads have no loader).

    A module is known by its location, the one Core::Path gives :
     - "./x.js" and "../x.js" are relative to the importing file, "/x.js" and
       locations with a scheme are what Core::Path makes of them. A file
       that doesn't exist is also tried with ".js" and ".mjs", a directory
       with its package.json or its index.js.
     - a plain name is first a native module of nidium ("OS",
       RegisterNative()) : what it exports is the default export, and each
       of its properties a named export. Then a package of the "modules" and
       "node_modules" directories, from the directory of the importing file
       up to the root, then of NIDIUM_MODULE_PATH. The entry of a package is
       the "exports", "module" or "main" of its package.json : an ES module,
       there is no CommonJS.
     - a ".json" file, or an import with { type: "json" }, is a JSON module.
     - a shared library (".dylib", ".so") is a native module, made by
       NIDIUM_JS_REGISTER_MODULE().

    Files are read at once when their scheme allows it (the import is then
    done when the call returns, unless a module awaits), through messages
    otherwise (http), each file once.

    V8 links a module with everything it imports in one call, which can't
    wait : the loader reads what a module imports as soon as it has it, and
    only gives the engine a graph (a main module, an import()) once every
    file of it is there.
*/
class JSModuleLoader
{
public:
    explicit JSModuleLoader(v8::Isolate *cx);
    ~JSModuleLoader();

    /*
        Runs |data| as a module located at |location|. An inline module has
        no file : it can't be imported, and is not kept.
        False if it failed at once, the error is then reported.
    */
    bool evaluate(const char *data,
                  size_t len,
                  const char *location,
                  bool isInline = false);

    /* Runs a file as a module */
    bool evaluateFile(const char *location);

    /*
        For every context : the ones without loader (the threads) then
        report a clear error
    */
    static void InstallHooks(v8::Isolate *cx);

    /* Called when a file read through messages is there (or failed) */
    void fetched(const std::string &key);

    enum Kind
    {
        kKind_JavaScript,
        kKind_JSON,
        /* A native module : what it exports, see loadNative() */
        kKind_Native
    };

    struct Location
    {
        std::string url;
        Kind kind = kKind_JavaScript;
    };

    /*
        A module of nidium that is imported by its name (import OS from "OS") :
        |callback| makes the object it exports, once per context
    */
    typedef v8::Local<v8::Object> (*NativeCallback)(v8::Isolate *cx);
    static void RegisterNative(const char *name, NativeCallback callback);
    static NativeCallback FindNative(const std::string &name);

    /* An error of the loader, or what the engine threw */
    struct Failure
    {
        v8::Local<v8::Value> error;
        v8::Local<v8::Message> message;
    };
    /*
        A native module linked into the application (NIDIUM_JS_MODULE(), Binding/NativeModule.h) :
        imported by its name as the ones of nidium are, its |constructor| fills the object it exports
        once per context. Registered before main() : the registry is made when it's first asked for.
    */
    typedef bool (*ModuleConstructor)(v8::Isolate *cx, v8::Local<v8::Object> exports);
    static bool RegisterLinked(const char *name, ModuleConstructor constructor);
    static ModuleConstructor FindLinked(const std::string &name);
    /* The object a linked module exports, made in |cx| (null, with an exception, when it can't be) */
    static v8::Local<v8::Object> MakeLinked(v8::Isolate *cx, const std::string &name);
    /*
        nativeModule(name), a function of |global| : what a module linked into the application exports,
        where nothing can be imported (a Thread, the thread of the audio)
    */
    static bool DefineNativeModule(v8::Isolate *cx, v8::Local<v8::Object> global);

private:
    class Fetch;
    /* A module the engine has */
    struct Module;
    /* What is loaded for one main module or one import() */
    struct Graph;

    static v8::MaybeLocal<v8::Promise>
    ImportHook(v8::Local<v8::Context> context,
               v8::Local<v8::Data> hostDefined,
               v8::Local<v8::Value> referrer,
               v8::Local<v8::String> specifier,
               v8::Local<v8::FixedArray> attributes);
    static void MetaHook(v8::Local<v8::Context> context,
                         v8::Local<v8::Module> module,
                         v8::Local<v8::Object> meta);
    static v8::MaybeLocal<v8::Module>
    ResolveHook(v8::Local<v8::Context> context,
                size_t index,
                v8::Local<v8::Module> referrer);
    static v8::MaybeLocal<v8::Promise>
    SyntheticSteps(v8::Local<v8::Context> context,
                   v8::Local<v8::Module> module);
    static void FinishDynamic(void *data);
    static void OnDynamicFulfilled(const v8::FunctionCallbackInfo<v8::Value> &info);
    static void OnDynamicRejected(const v8::FunctionCallbackInfo<v8::Value> &info);

    /* The module of |location| for |graph|, now or when its file is there */
    void require(const std::shared_ptr<Graph> &graph, const Location &location);
    /* What |module| imports, for |graph| */
    void walk(const std::shared_ptr<Graph> &graph, Module *module);
    /* Links and runs the graph once nothing of it is missing */
    void settle(const std::shared_ptr<Graph> &graph);
    void fail(const std::shared_ptr<Graph> &graph, const Failure &failure);
    bool link(Module *module, Failure *failure, v8::Local<v8::Promise> *promise);

    bool resolve(const std::string &specifier,
                 const std::string &referrer,
                 bool json,
                 Location *out,
                 std::string *error);
    bool resolvePackage(const std::string &name,
                        const std::string &fromDir,
                        std::string *out);

    Module *compile(const char *data,
                    size_t len,
                    const Location &location,
                    bool keep,
                    Failure *failure);

    bool nativeExports(const Location &location,
                       v8::Local<v8::Object> *exports,
                       Failure *failure);
    Module *loadNative(const Location &location, Failure *failure);

    Module *add(v8::Local<v8::Module> module, const Location &location, bool keep);
    Module *lookup(const std::string &key);
    Module *find(v8::Local<v8::Module> module);

    v8::Isolate *m_Cx;
    /* By location */
    std::unordered_map<std::string, std::unique_ptr<Module>> m_Registry;
    /* The inline ones, which have no location to be imported by */
    std::vector<std::unique_ptr<Module>> m_Inline;
    /* All of them, by the hash the engine gives a module */
    std::unordered_multimap<int, Module *> m_ByHash;
    std::unordered_map<std::string, std::unique_ptr<Fetch>> m_Fetches;
    /* The shared libraries that were opened, closed with the loader */
    std::vector<void *> m_Libraries;
};

} // namespace Binding
} // namespace Nidium

#endif
