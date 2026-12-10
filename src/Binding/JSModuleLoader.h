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

class JSModules;

/*
    ES modules : static imports, import() and import.meta, for the main
    context (the threads have no loader).

    A module is known by its location, the one Core::Path gives :
     - "./x.js" and "../x.js" are relative to the importing file, "/x.js" and
       locations with a scheme are what Core::Path makes of them. A file
       that doesn't exist is also tried with ".js" and ".mjs", a directory
       with its package.json or its index.js.
     - a plain name is first what require() knows without a path (native
       embedded modules, embed://lib/) : its exports are the default export
       of the module. Then a package of the "modules" and "node_modules"
       directories, from the directory of the importing file up to the
       root, then of NIDIUM_REQUIRE_PATH. The entry of a package is the
       "exports", "module" or "main" of its package.json : an ES module
       (CommonJS packages are for require()).
     - a ".json" file, or an import with { type: "json" }, is a JSON module.

    Files are read at once when their scheme allows it (the import is then
    done when the call returns, unless a module awaits), through messages
    otherwise (http) : the engine asks for the imports of a module once it
    has it, each file is fetched once.
*/
class JSModuleLoader
{
public:
    JSModuleLoader(JSContext *cx, JSModules *modules);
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

    /* True for the files that are modules by their name (.mjs) */
    static bool IsModuleFile(const char *location);

    /* Called when a file read through messages is there (or failed) */
    void fetched(const std::string &key);

    enum Kind
    {
        kKind_JavaScript,
        kKind_JSON,
        /* What require() returns, as default export */
        kKind_CommonJS
    };

    struct Location
    {
        std::string url;
        Kind kind = kKind_JavaScript;
    };

    /*
        The file require() gets for |sub| in the package of the directory
        |dir| (its entry when |sub| is empty) : "exports" with the "require"
        condition, then "main", then index.js
    */
    static bool ResolveForRequire(const std::string &dir,
                                  const std::string &sub,
                                  std::string *out);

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

    JSObject *loadCommonJS(JSContext *cx, const Location &location);

    JSObject *lookup(JSContext *cx, const std::string &key);
    bool remember(JSContext *cx,
                  const std::string &key,
                  JS::Handle<JSObject *> module);

    JSContext *m_Cx;
    JSModules *m_Modules;
    /* A Map : location -> module */
    JS::PersistentRootedObject m_Registry;
    std::unordered_map<std::string, std::unique_ptr<Fetch>> m_Fetches;
    /* What the CommonJS files that were imported export, by location */
    std::unordered_map<std::string, std::unique_ptr<JS::PersistentRootedValue>>
        m_CommonJS;
};

} // namespace Binding
} // namespace Nidium

#endif
