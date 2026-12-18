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
    otherwise (http) : the engine asks for the imports of a module once it
    has it, each file is fetched once.
*/
class JSModuleLoader
{
public:
    explicit JSModuleLoader(JSContext *cx);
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
    static void InstallHooks(JSContext *cx);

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
    typedef JSObject *(*NativeCallback)(JSContext *cx);
    static void RegisterNative(const char *name, NativeCallback callback);
    static NativeCallback FindNative(const std::string &name);

    /*
        A native module linked into the application (NIDIUM_JS_MODULE(), Binding/NativeModule.h) :
        imported by its name as the ones of nidium are, its |constructor| fills the object it exports
        once per context. Registered before main() : the registry is made when it's first asked for.
    */
    typedef bool (*ModuleConstructor)(JSContext *cx, JS::HandleObject exports);
    static bool RegisterLinked(const char *name, ModuleConstructor constructor);
    static ModuleConstructor FindLinked(const std::string &name);
    /* The object a linked module exports, made in |cx| (null, with an exception, when it can't be) */
    static JSObject *MakeLinked(JSContext *cx, const std::string &name);
    /*
        nativeModule(name), a function of |global| : what a module linked into the application exports,
        where nothing can be imported (a Thread, the thread of the audio)
    */
    static bool DefineNativeModule(JSContext *cx, JS::HandleObject global);

private:
    class Fetch;
    struct Request;

    static bool LoadHook(JSContext *cx,
                         JS::Handle<JSScript *> referrer,
                         JS::Handle<JSObject *> moduleRequest,
                         JS::Handle<JS::Value> hostDefined,
                         JS::Handle<JS::Value> payload,
                         uint32_t lineNumber,
                         JS::ColumnNumberOneOrigin columnNumber);
    static bool MetadataHook(JSContext *cx,
                             JS::Handle<JSObject *> module,
                             JS::Handle<JSObject *> meta);
    static bool OnMainLoaded(JSContext *cx, JS::Handle<JS::Value> hostDefined);
    static bool OnMainRejected(JSContext *cx,
                               JS::Handle<JS::Value> hostDefined,
                               JS::Handle<JS::Value> error);
    static bool OnDynamicLoaded(JSContext *cx,
                                JS::Handle<JS::Value> hostDefined);
    static bool OnDynamicRejected(JSContext *cx,
                                  JS::Handle<JS::Value> hostDefined,
                                  JS::Handle<JS::Value> error);

    bool load(JSContext *cx,
              JS::Handle<JSScript *> referrer,
              JS::Handle<JSObject *> moduleRequest,
              JS::Handle<JS::Value> payload);

    /* Gives the module to the engine, for one request */
    bool finish(JSContext *cx,
                JS::Handle<JSScript *> referrer,
                JS::Handle<JSObject *> moduleRequest,
                JS::Handle<JS::Value> payload,
                JS::Handle<JSObject *> module);

    bool resolve(JSContext *cx,
                 const std::string &specifier,
                 const std::string &referrer,
                 bool json,
                 Location *out);
    bool resolvePackage(const std::string &name,
                        const std::string &fromDir,
                        std::string *out);

    JSObject *compile(JSContext *cx,
                      const char *data,
                      size_t len,
                      const Location &location);

    bool nativeExports(JSContext *cx,
                       const Location &location,
                       JS::MutableHandleValue exports);
    JSObject *loadNative(JSContext *cx, const Location &location);

    JSObject *lookup(JSContext *cx, const std::string &key);
    bool remember(JSContext *cx,
                  const std::string &key,
                  JS::Handle<JSObject *> module);

    JSContext *m_Cx;
    /* A Map : location -> module */
    JS::PersistentRootedObject m_Registry;
    std::unordered_map<std::string, std::unique_ptr<Fetch>> m_Fetches;
    /* What the native modules that were imported export, by location */
    std::unordered_map<std::string, std::unique_ptr<JS::PersistentRootedValue>>
        m_Natives;
    /* The shared libraries that were opened, closed with the loader */
    std::vector<void *> m_Libraries;
};

} // namespace Binding
} // namespace Nidium

#endif
