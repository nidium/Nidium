/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSModuleLoader.h"

#include <algorithm>
#include <vector>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <json/json.h>

#include <ape_netlib.h>
#include <ape_timers_next.h>

#include "Binding/JSModules.h"
#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"
#include "Core/Messages.h"
#include "Core/Path.h"
#include "IO/Stream.h"

using Nidium::Core::Path;
using Nidium::Core::SharedMessages;
using Nidium::IO::Stream;

namespace Nidium {
namespace Binding {

// {{{ Files
enum
{
    kProbe_None,
    kProbe_File,
    kProbe_Dir
};

static bool EndsWith(const std::string &str, const char *suffix)
{
    size_t len = strlen(suffix);

    return str.size() >= len
           && str.compare(str.size() - len, len, suffix) == 0;
}

/*
    What is at |location|, and its full location. Only for what can be read
    at once : nothing is known of the rest before it's fetched.
*/
static int Probe(const std::string &location, std::string *resolved)
{
    Path path(location.c_str(), true);

    if (!path.path() || !path.GetScheme()->AllowSyncStream()) {
        return kProbe_None;
    }

    std::unique_ptr<Stream> stream(path.CreateStream());

    if (!stream || !stream->exists()) {
        return kProbe_None;
    }

    *resolved = path.path();

    return stream->isDir() ? kProbe_Dir : kProbe_File;
}

/* A file, as it's named or with an extension */
static bool ProbeFile(const std::string &base, std::string *out)
{
    static const char *extensions[] = { "", ".js", ".mjs", ".cjs", ".json" };

    for (const char *extension : extensions) {
        std::string found;

        if (Probe(base + extension, &found) == kProbe_File) {
            *out = found;
            return true;
        }
    }

    return false;
}

static bool ReadFile(const std::string &location, std::string *content)
{
    Path path(location.c_str(), true);

    if (!path.path() || !path.GetScheme()->AllowSyncStream()) {
        return false;
    }

    std::unique_ptr<Stream> stream(path.CreateStream());
    char *data = nullptr;
    size_t len = 0;

    if (!stream || !stream->getContentSync(&data, &len)) {
        free(data);
        return false;
    }

    content->assign(data ? data : "", data ? len : 0);
    free(data);

    return true;
}

static std::string WorkingDir()
{
    if (Path::GetCwd()) {
        return Path::GetCwd();
    }

    char cwd[MAXPATHLEN];

    if (!getcwd(cwd, sizeof(cwd))) {
        return "/";
    }

    return std::string(cwd) + "/";
}

/* Directory of the file that imports, with its last slash */
static std::string DirOf(const std::string &referrer)
{
    if (referrer.empty()) {
        return WorkingDir();
    }

    Path path(referrer.c_str(), true);

    if (!path.path() || !path.dir()) {
        return WorkingDir();
    }

    return path.dir();
}
// }}}

// {{{ Packages
/*
    The file a value of "exports" stands for : a string, or conditions.
    |forRequire| : for require(), which takes CommonJS files
*/
static bool PickCondition(const Json::Value &value, std::string *out,
                          bool forRequire)
{
    /* The order of the keys is lost by the parser : ours is fixed */
    static const char *importConditions[]
        = { "nidium", "browser", "import", "module", "default" };
    static const char *requireConditions[]
        = { "nidium", "browser", "require", "default", nullptr };
    const char **conditions = forRequire ? requireConditions : importConditions;
    size_t count            = forRequire ? 4 : 5;

    if (value.isString()) {
        *out = value.asString();
        return true;
    }

    if (value.isArray()) {
        for (const Json::Value &item : value) {
            if (PickCondition(item, out, forRequire)) {
                return true;
            }
        }
    } else if (value.isObject()) {
        for (size_t i = 0; i < count; i++) {
            if (value.isMember(conditions[i])
                && PickCondition(value[conditions[i]], out, forRequire)) {
                return true;
            }
        }
    }

    return false;
}

/*
    What "exports" gives for |key| ("." or "./sub/path"), relative to the
    directory of the package.
*/
static bool ExportsTarget(const Json::Value &exports,
                          const std::string &key,
                          std::string *out,
                          bool forRequire)
{
    std::string target;
    bool isMap = false;

    if (exports.isObject()) {
        for (const std::string &name : exports.getMemberNames()) {
            if (!name.empty() && name[0] == '.') {
                isMap = true;
                break;
            }
        }
    }

    if (!isMap) {
        if (key != "." || !PickCondition(exports, &target, forRequire)) {
            return false;
        }
    } else if (exports.isMember(key)) {
        if (!PickCondition(exports[key], &target, forRequire)) {
            return false;
        }
    } else {
        // "./dir/*" : the longest prefix wins
        size_t best = 0;

        for (const std::string &name : exports.getMemberNames()) {
            size_t star = name.find('*');

            if (star == std::string::npos) {
                continue;
            }

            std::string prefix = name.substr(0, star);
            std::string suffix = name.substr(star + 1);
            std::string found;

            if (prefix.size() <= best
                || key.size() < prefix.size() + suffix.size()
                || key.compare(0, prefix.size(), prefix) != 0
                || !EndsWith(key, suffix.c_str())
                || !PickCondition(exports[name], &found, forRequire)) {
                continue;
            }

            size_t targetStar = found.find('*');

            if (targetStar != std::string::npos) {
                found.replace(targetStar, 1,
                              key.substr(prefix.size(), key.size() - prefix.size()
                                                            - suffix.size()));
            }

            target = found;
            best   = prefix.size();
        }

        if (best == 0) {
            return false;
        }
    }

    /* Inside the package only */
    if (target.compare(0, 2, "./") != 0
        || target.find("/../") != std::string::npos
        || EndsWith(target, "/..")) {
        return false;
    }

    *out = target.substr(2);

    return true;
}

/* The file of |sub| in the package of |dir|, its entry if |sub| is empty */
static bool ResolveInPackage(const std::string &dir,
                             const std::string &sub,
                             std::string *out,
                             bool forRequire = false)
{
    Json::Value package;
    std::string content;

    std::string found;

    if (Probe(dir + "/package.json", &found) == kProbe_File
        && ReadFile(found, &content)) {
        Json::CharReaderBuilder builder;
        std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
        std::string errors;

        if (!reader->parse(content.data(), content.data() + content.size(),
                           &package, &errors)) {
            ndm_logf(NDM_LOG_ERROR, "Modules", "Failed to parse %s/package.json\n  %s",
                     dir.c_str(), errors.c_str());
            package = Json::Value();
        }
    }

    if (package.isObject() && package.isMember("exports")) {
        std::string target;

        if (ExportsTarget(package["exports"], sub.empty() ? "." : "./" + sub,
                          &target, forRequire)
            && ProbeFile(dir + "/" + target, out)) {
            return true;
        }
    }

    if (!sub.empty()) {
        return ProbeFile(dir + "/" + sub, out)
               || ProbeFile(dir + "/" + sub + "/index", out);
    }

    if (package.isObject()) {
        for (const char *field : { "module", "main" }) {
            /* "module" is the ES build of a package */
            if (!package[field].isString()
                || (forRequire && strcmp(field, "module") == 0)) {
                continue;
            }

            std::string entry = dir + "/" + package[field].asString();

            if (ProbeFile(entry, out) || ProbeFile(entry + "/index", out)) {
                return true;
            }
        }
    }

    return ProbeFile(dir + "/index", out);
}

/* A file, or the entry of a directory */
static bool ProbeModule(const std::string &base, std::string *out)
{
    std::string dir;

    if (ProbeFile(base, out)) {
        return true;
    }

    return Probe(base, &dir) == kProbe_Dir && ResolveInPackage(dir, "", out);
}

bool JSModuleLoader::ResolveForRequire(const std::string &dir,
                                       const std::string &sub,
                                       std::string *out)
{
    return ResolveInPackage(dir, sub, out, true);
}

/* {{{ CommonJS files */
/*
    "module" or "commonjs" : the "type" of the closest package.json above
    the file, empty when it has none
*/
static std::string PackageTypeOf(const std::string &file)
{
    static std::unordered_map<std::string, std::string> cache;
    std::string dir = file;
    std::vector<std::string> visited;
    std::string type;

    while (true) {
        size_t slash = dir.find_last_of('/');

        if (slash == std::string::npos || slash == 0) {
            break;
        }

        dir.erase(slash);

        auto known = cache.find(dir);

        if (known != cache.end()) {
            type = known->second;
            break;
        }

        visited.push_back(dir);

        std::string found, content;

        if (Probe(dir + "/package.json", &found) == kProbe_File
            && ReadFile(found, &content)) {
            Json::CharReaderBuilder builder;
            std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
            Json::Value package;
            std::string errors;

            if (reader->parse(content.data(), content.data() + content.size(),
                              &package, &errors)
                && package.isObject() && package["type"].isString()) {
                type = package["type"].asString();
            }

            break;
        }
    }

    for (const std::string &name : visited) {
        cache[name] = type;
    }

    return type;
}

/* True when a line of |source| starts with an import or an export */
static bool HasModuleSyntax(const char *source, size_t len)
{
    bool lineStart = true;

    for (size_t i = 0; i < len; i++) {
        char c = source[i];

        if (c == '\n') {
            lineStart = true;
            continue;
        }

        if (!lineStart || c == ' ' || c == '\t' || c == '\r' || c == ';') {
            continue;
        }

        lineStart = false;

        for (const char *word : { "import", "export" }) {
            size_t wlen = strlen(word);

            if (len - i > wlen && strncmp(source + i, word, wlen) == 0) {
                char next = source[i + wlen];

                /* Not import() nor import.meta, that scripts have too */
                if (next == ' ' || next == '{' || next == '*' || next == '"'
                    || next == '\'' || next == '\t' || next == '\n') {
                    return true;
                }
            }
        }
    }

    return false;
}

static bool Contains(const char *source, size_t len, const char *what)
{
    size_t wlen = strlen(what);

    return std::search(source, source + len, what, what + wlen) != source + len;
}

/*
    Packages still ship CommonJS files (React does), that import has to take
    like the bundlers and Node do. A file of a package is one when its name
    or its package.json says so, or, when they say nothing, when it reads
    like one.
*/
static bool IsCommonJS(const std::string &file, const char *source, size_t len)
{
    if (EndsWith(file, ".cjs")) {
        return true;
    }

    if (EndsWith(file, ".mjs")
        || (file.find("/node_modules/") == std::string::npos
            && file.find("/modules/") == std::string::npos)) {
        return false;
    }

    std::string type = PackageTypeOf(file);

    if (type == "module") {
        return false;
    }

    if (HasModuleSyntax(source, len)) {
        return false;
    }

    return type == "commonjs" || Contains(source, len, "module.exports")
           || Contains(source, len, "exports.") || Contains(source, len, "require(");
}

/* A name that "export const { name }" accepts */
static bool IsExportableName(const std::string &name)
{
    static const char *reserved[] = {
        "default", "break", "case", "catch", "class", "const", "continue",
        "debugger", "delete", "do", "else", "enum", "export", "extends",
        "false", "finally", "for", "function", "if", "import", "in",
        "instanceof", "new", "null", "return", "super", "switch", "this",
        "throw", "true", "try", "typeof", "var", "void", "while", "with",
        "yield", "let", "static", "await", "implements", "interface",
        "package", "private", "protected", "public", "arguments", "eval"
    };

    if (name.empty() || (name[0] >= '0' && name[0] <= '9')) {
        return false;
    }

    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
              || (c >= '0' && c <= '9') || c == '_' || c == '$')) {
            return false;
        }
    }

    for (const char *word : reserved) {
        if (name == word) {
            return false;
        }
    }

    return true;
}

/*
    The module of a CommonJS file : the file is run by require(), what it
    exports is the default export, and each of its properties is an export
    too (import { useState } from "react").
*/
JSObject *JSModuleLoader::loadCommonJS(JSContext *cx, const Location &location)
{
    char *name = strdup(location.url.c_str());
    JS::RootedValue exports(cx, m_Modules->m_Main->require(name));

    free(name);

    if (exports.isUndefined() && JS_IsExceptionPending(cx)) {
        return nullptr;
    }

    std::string names;

    if (exports.isObject()) {
        JS::RootedObject obj(cx, &exports.toObject());
        JS::Rooted<JS::IdVector> ids(cx, JS::IdVector(cx));

        if (!JS_Enumerate(cx, obj, &ids)) {
            return nullptr;
        }

        for (size_t i = 0; i < ids.length(); i++) {
            if (!ids[i].isString()) {
                continue;
            }

            JS::RootedString key(cx, ids[i].toString());
            JSAutoByteString ckey(cx, key);

            if (ckey.ptr() && IsExportableName(ckey.ptr())) {
                names += (names.empty() ? "" : ", ") + std::string(ckey.ptr());
            }
        }
    }

    std::string source = "const __commonjs = import.meta.commonjs;\n"
                         "export default __commonjs;\n";

    if (!names.empty()) {
        source += "export const { " + names + " } = __commonjs;\n";
    }

    /* Given to the module by MetadataHook() */
    m_CommonJS[location.url]
        = std::make_unique<JS::PersistentRootedValue>(cx, exports);

    return this->compile(cx, source.data(), source.size(), location);
}
/* }}} */

bool JSModuleLoader::resolvePackage(const std::string &name,
                                    const std::string &fromDir,
                                    std::string *out)
{
    /* "@scope/package/sub/path" : the package, then a path inside it */
    size_t slash = name.find('/');

    if (name[0] == '@' && slash != std::string::npos) {
        slash = name.find('/', slash + 1);
    }

    std::string package = name.substr(0, slash);
    std::string sub = slash == std::string::npos ? "" : name.substr(slash + 1);

    auto tryIn = [&](const std::string &base) {
        std::string dir;

        if (Probe(base + package, &dir) == kProbe_Dir) {
            return ResolveInPackage(dir, sub, out);
        }

        /* A single file : modules/name.js */
        return sub.empty() && ProbeFile(base + package, out);
    };

    if (!fromDir.empty() && fromDir[0] == '/') {
        std::string dir = fromDir;

        while (true) {
            if (tryIn(dir + "modules/") || tryIn(dir + "node_modules/")) {
                return true;
            }

            size_t pos = dir.size() > 1 ? dir.find_last_of('/', dir.size() - 2)
                                        : std::string::npos;

            if (pos == std::string::npos) {
                break;
            }

            dir.erase(pos + 1);
        }
    }

    const char *env = getenv("NIDIUM_REQUIRE_PATH");
    std::string paths = env ? env : "";

    for (size_t start = 0; start < paths.size();) {
        size_t end = paths.find(':', start);

        if (end == std::string::npos) {
            end = paths.size();
        }

        if (end > start && tryIn(paths.substr(start, end - start) + "/")) {
            return true;
        }

        start = end + 1;
    }

    return false;
}
// }}}

// {{{ Resolution
/* What require() finds without looking around the file that asks */
static bool IsRequireName(const std::string &name)
{
    std::string found;

    return JSModules::FindEmbedded(name.c_str()) != nullptr
           || ProbeFile("embed://lib/" + name, &found);
}

bool JSModuleLoader::resolve(JSContext *cx,
                             const std::string &specifier,
                             const std::string &referrer,
                             bool json,
                             Location *out)
{
    const char *from = referrer.empty() ? "the application" : referrer.c_str();
    std::string dir  = DirOf(referrer);
    std::string target;

    if (specifier.compare(0, 2, "./") == 0 || specifier.compare(0, 3, "../") == 0
        || specifier == "." || specifier == "..") {
        target = dir + specifier;
    } else if (!specifier.empty()
               && (specifier[0] == '/'
                   || specifier.find("://") != std::string::npos)) {
        target = specifier;
    } else if (!specifier.empty() && IsRequireName(specifier)) {
        out->url  = "nidium:" + specifier;
        out->kind = kKind_CommonJS;

        return true;
    } else if (specifier.empty() || !this->resolvePackage(specifier, dir, &target)) {
        JS_ReportErrorUTF8(cx, "Cannot find the module \"%s\" imported from %s",
                           specifier.c_str(), from);
        return false;
    }

    Path path(target.c_str(), true);

    if (!path.path()) {
        JS_ReportErrorUTF8(cx, "Cannot import \"%s\" from %s : invalid location",
                           specifier.c_str(), from);
        return false;
    }

    out->url = path.path();

    /* A file that is read at once is looked for now : the error names who asks */
    if (path.GetScheme()->AllowSyncStream()
        && !ProbeModule(path.path(), &out->url)) {
        JS_ReportErrorUTF8(cx, "Cannot find the module \"%s\" imported from %s",
                           specifier.c_str(), from);
        return false;
    }

    out->kind = (json || EndsWith(out->url, ".json")) ? kKind_JSON
                                                      : kKind_JavaScript;

    return true;
}

static std::string KeyOf(const JSModuleLoader::Location &location)
{
    return (location.kind == JSModuleLoader::kKind_JSON ? "json " : "")
           + location.url;
}
// }}}

// {{{ Requests
/* A call of the load hook waiting for its module */
struct JSModuleLoader::Request
{
    Request(JSContext *cx,
            JSScript *referrer,
            JSObject *moduleRequest,
            const JS::Value &payload)
        : m_Referrer(cx, referrer), m_ModuleRequest(cx, moduleRequest),
          m_Payload(cx, payload)
    {
    }

    JS::PersistentRooted<JSScript *> m_Referrer;
    JS::PersistentRootedObject m_ModuleRequest;
    JS::PersistentRootedValue m_Payload;
};

/* A file being read through messages, and who waits for it */
class JSModuleLoader::Fetch : public Core::Messages
{
public:
    Fetch(JSModuleLoader *loader,
          const std::string &key,
          const Location &location,
          std::unique_ptr<Stream> stream)
        : m_Location(location), m_Loader(loader), m_Key(key),
          m_Stream(std::move(stream))
    {
    }

    ~Fetch() override
    {
        m_Stream->setListener(nullptr);
    }

    void start()
    {
        m_Stream->setListener(this);
        m_Stream->getContent();
    }

    void onMessage(const SharedMessages::Message &msg) override
    {
        if (m_Done) {
            return;
        }

        switch (msg.event()) {
            case Stream::kEvents_ReadBuffer: {
                buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());

                /* The page of an error is not a module */
                if (m_Stream->getStatusCode() >= 400) {
                    m_Failed = true;
                    m_Code   = m_Stream->getStatusCode();
                    break;
                }

                m_Content.assign(reinterpret_cast<const char *>(buf->data),
                                 buf->used);
                break;
            }
            case Stream::kEvents_Error:
                m_Failed = true;
                m_Code   = msg.m_Args[1].toInt();
                break;
            default:
                return;
        }

        m_Done = true;

        /*
            The stream is calling : it can't be deleted now. The timer is
            not protected, so it doesn't outlive the JS context.
        */
        ape_global *ape = static_cast<ape_global *>(
            NidiumJS::GetContextPrivate(m_Loader->m_Cx));

        timer_dispatch_async_unprotected(Fetch::Ready, this);
    }

    static int Ready(void *arg)
    {
        Fetch *fetch = static_cast<Fetch *>(arg);

        /* Deletes |fetch| */
        fetch->m_Loader->fetched(fetch->m_Key);

        return 0;
    }

    Location m_Location;
    std::string m_Content;
    std::vector<std::unique_ptr<Request>> m_Waiting;
    bool m_Failed = false;
    int m_Code    = 0;

private:
    JSModuleLoader *m_Loader;
    std::string m_Key;
    std::unique_ptr<Stream> m_Stream;
    bool m_Done = false;
};

void JSModuleLoader::fetched(const std::string &key)
{
    auto it = m_Fetches.find(key);

    if (it == m_Fetches.end()) {
        return;
    }

    /* What the engine does next can ask for other files */
    std::unique_ptr<Fetch> fetch = std::move(it->second);
    m_Fetches.erase(it);

    JSContext *cx = m_Cx;
    JSAutoEntry entry(cx);
    JS::RootedObject module(cx);

    if (fetch->m_Failed) {
        if (fetch->m_Code > 0) {
            JS_ReportErrorUTF8(cx, "Failed to fetch the module %s (HTTP %d)",
                               fetch->m_Location.url.c_str(), fetch->m_Code);
        } else {
            JS_ReportErrorUTF8(cx, "Failed to fetch the module %s",
                               fetch->m_Location.url.c_str());
        }
    } else {
        module = this->compile(cx, fetch->m_Content.data(),
                               fetch->m_Content.size(), fetch->m_Location);

        if (module && !this->remember(cx, key, module)) {
            module = nullptr;
        }
    }

    JS::RootedValue error(cx);

    if (!module) {
        if (!JS_GetPendingException(cx, &error)) {
            error.setUndefined();
        }
        JS_ClearPendingException(cx);
    }

    for (auto &request : fetch->m_Waiting) {
        if (!module) {
            JS::FinishLoadingImportedModuleFailed(cx, request->m_Payload,
                                                  error);
        } else if (!this->finish(cx, request->m_Referrer,
                                 request->m_ModuleRequest, request->m_Payload,
                                 module)
                   && JS_IsExceptionPending(cx)) {
            JS::FinishLoadingImportedModuleFailedWithPendingException(
                cx, request->m_Payload);
        }

        /* Nothing of one request is left for the next */
        JSUtils::ReportPendingException(cx);
    }
}
// }}}

// {{{ Registry
JSObject *JSModuleLoader::lookup(JSContext *cx, const std::string &key)
{
    JS::RootedString keyStr(cx, JSUtils::NewString(cx, key.c_str()));
    JS::RootedValue keyVal(cx);
    JS::RootedValue module(cx);

    if (!keyStr) {
        return nullptr;
    }

    keyVal.setString(keyStr);

    if (!JS::MapGet(cx, m_Registry, keyVal, &module) || !module.isObject()) {
        return nullptr;
    }

    return &module.toObject();
}

bool JSModuleLoader::remember(JSContext *cx,
                              const std::string &key,
                              JS::Handle<JSObject *> module)
{
    JS::RootedString keyStr(cx, JSUtils::NewString(cx, key.c_str()));
    JS::RootedValue keyVal(cx);
    JS::RootedValue moduleVal(cx, JS::ObjectValue(*module));

    if (!keyStr) {
        return false;
    }

    keyVal.setString(keyStr);

    return JS::MapSet(cx, m_Registry, keyVal, moduleVal);
}

JSObject *JSModuleLoader::compile(JSContext *cx,
                                  const char *data,
                                  size_t len,
                                  const Location &location)
{
    JS::CompileOptions options(cx);
    options.setFileAndLine(location.url.c_str(), 1);

    JS::SourceText<mozilla::Utf8Unit> source;
    if (!source.init(cx, data ? data : "", data ? len : 0,
                     JS::SourceOwnership::Borrowed)) {
        return nullptr;
    }

    if (location.kind == kKind_JSON) {
        return JS::CompileJsonModule(cx, options, source);
    }

    JS::RootedObject module(cx, JS::CompileModule(cx, options, source));
    JS::RootedString url(cx, JSUtils::NewString(cx, location.url.c_str()));

    if (!module || !url) {
        return nullptr;
    }

    /* For import.meta */
    JS::SetModulePrivate(module, JS::StringValue(url));

    return module;
}
// }}}

// {{{ Hooks
static JSModuleLoader *LoaderOf(JSContext *cx)
{
    NidiumJS *njs = NidiumJS::GetObject(cx);

    return njs ? njs->getModuleLoader() : nullptr;
}

bool JSModuleLoader::LoadHook(JSContext *cx,
                              JS::Handle<JSScript *> referrer,
                              JS::Handle<JSObject *> moduleRequest,
                              JS::Handle<JS::Value> hostDefined,
                              JS::Handle<JS::Value> payload,
                              uint32_t lineNumber,
                              JS::ColumnNumberOneOrigin columnNumber)
{
    JSModuleLoader *loader = LoaderOf(cx);

    if (!loader || loader->m_Cx != cx) {
        JS_ReportErrorUTF8(cx, "Modules can't be imported from a thread");
        return false;
    }

    return loader->load(cx, referrer, moduleRequest, payload);
}

bool JSModuleLoader::load(JSContext *cx,
                          JS::Handle<JSScript *> referrer,
                          JS::Handle<JSObject *> moduleRequest,
                          JS::Handle<JS::Value> payload)
{
    JS::RootedString specifierStr(
        cx, JS::GetModuleRequestSpecifier(cx, moduleRequest));
    if (!specifierStr) {
        return false;
    }

    JSAutoByteString specifier(cx, specifierStr);
    if (!specifier.ptr()) {
        return false;
    }

    JS::ModuleType type = JS::GetModuleRequestType(cx, moduleRequest);

    if (type != JS::ModuleType::JavaScript && type != JS::ModuleType::JSON) {
        JS_ReportErrorUTF8(cx, "Unsupported type of module for \"%s\"",
                           specifier.ptr());
        return false;
    }

    std::string from;

    if (referrer) {
        const char *filename = JS_GetScriptFilename(referrer);
        from                 = filename ? filename : "";
    } else {
        JS::AutoFilename filename;

        if (JS::DescribeScriptedCaller(&filename, cx) && filename.get()) {
            from = filename.get();
        }
    }

    Location location;

    if (!this->resolve(cx, specifier.ptr(), from,
                       type == JS::ModuleType::JSON, &location)) {
        return false;
    }

    std::string key = KeyOf(location);
    JS::RootedObject module(cx, this->lookup(cx, key));

    if (!module) {
        if (JS_IsExceptionPending(cx)) {
            return false;
        }

        auto pending = m_Fetches.find(key);

        if (pending != m_Fetches.end()) {
            pending->second->m_Waiting.push_back(std::make_unique<Request>(
                cx, referrer, moduleRequest, payload));
            return true;
        }

        if (location.kind == kKind_CommonJS) {
            char *name = strdup(location.url.c_str() + strlen("nidium:"));
            JS::RootedValue exports(cx, m_Modules->m_Main->require(name));

            free(name);

            if (exports.isUndefined() && JS_IsExceptionPending(cx)) {
                return false;
            }

            module = JS::CreateDefaultExportSyntheticModule(cx, exports);
        } else {
            Path path(location.url.c_str(), true);
            std::unique_ptr<Stream> stream(path.path() ? path.CreateStream()
                                                       : nullptr);

            if (!stream) {
                JS_ReportErrorUTF8(cx, "Cannot read the module %s",
                                   location.url.c_str());
                return false;
            }

            if (!path.GetScheme()->AllowSyncStream()) {
                Fetch *fetch
                    = new Fetch(this, key, location, std::move(stream));

                fetch->m_Waiting.push_back(std::make_unique<Request>(
                    cx, referrer, moduleRequest, payload));
                m_Fetches[key].reset(fetch);
                fetch->start();

                return true;
            }

            char *data = nullptr;
            size_t len = 0;

            if (!stream->getContentSync(&data, &len)) {
                free(data);
                JS_ReportErrorUTF8(cx, "Failed to read the module %s",
                                   location.url.c_str());
                return false;
            }

            if (location.kind == kKind_JavaScript
                && IsCommonJS(location.url, data ? data : "", data ? len : 0)) {
                free(data);
                module = this->loadCommonJS(cx, location);
            } else {
                module = this->compile(cx, data, len, location);
                free(data);
            }
        }

        if (!module || !this->remember(cx, key, module)) {
            return false;
        }
    }

    return this->finish(cx, referrer, moduleRequest, payload, module);
}

bool JSModuleLoader::finish(JSContext *cx,
                            JS::Handle<JSScript *> referrer,
                            JS::Handle<JSObject *> moduleRequest,
                            JS::Handle<JS::Value> payload,
                            JS::Handle<JSObject *> module)
{
    JS::RootedObject payloadObj(cx, &payload.toObject());

    if (!JS::IsPromiseObject(payloadObj)) {
        /* A static import : the engine goes on with the graph */
        return JS::FinishLoadingImportedModule(cx, referrer, moduleRequest,
                                               payload, module, false);
    }

    /*
        import() : the promise is settled once the imports of the module are
        there too
    */
    JS::RootedObject state(cx, JS_NewPlainObject(cx));
    JS::RootedValue moduleVal(cx, JS::ObjectValue(*module));
    JS::RootedValue requestVal(cx, JS::ObjectValue(*moduleRequest));

    if (!state || !JS_DefineProperty(cx, state, "module", moduleVal, 0)
        || !JS_DefineProperty(cx, state, "request", requestVal, 0)
        || !JS_DefineProperty(cx, state, "payload", payload, 0)) {
        return false;
    }

    JS::RootedValue hostDefined(cx, JS::ObjectValue(*state));

    return JS::LoadRequestedModules(cx, module, hostDefined, OnDynamicLoaded,
                                    OnDynamicRejected);
}

bool JSModuleLoader::OnDynamicLoaded(JSContext *cx,
                                     JS::Handle<JS::Value> hostDefined)
{
    JS::RootedObject state(cx, &hostDefined.toObject());
    JS::RootedValue moduleVal(cx);
    JS::RootedValue requestVal(cx);
    JS::RootedValue payload(cx);

    if (!JS_GetProperty(cx, state, "module", &moduleVal)
        || !JS_GetProperty(cx, state, "request", &requestVal)
        || !JS_GetProperty(cx, state, "payload", &payload)) {
        return false;
    }

    JS::RootedObject module(cx, &moduleVal.toObject());
    JS::RootedObject request(cx, &requestVal.toObject());

    /* Linked and evaluated by a job : never during the import() call */
    return JS::FinishLoadingImportedModule(cx, nullptr, request, payload,
                                           module, true);
}

bool JSModuleLoader::OnDynamicRejected(JSContext *cx,
                                       JS::Handle<JS::Value> hostDefined,
                                       JS::Handle<JS::Value> error)
{
    JS::RootedObject state(cx, &hostDefined.toObject());
    JS::RootedValue payload(cx);

    if (!JS_GetProperty(cx, state, "payload", &payload)) {
        return false;
    }

    return JS::FinishLoadingImportedModuleFailed(cx, payload, error);
}

bool JSModuleLoader::MetadataHook(JSContext *cx,
                                  JS::Handle<JSObject *> module,
                                  JS::Handle<JSObject *> meta)
{
    JS::RootedValue location(cx, JS::GetModulePrivate(module));

    if (!location.isString()) {
        return true;
    }

    JS::RootedString locationStr(cx, location.toString());
    JSAutoByteString filename(cx, locationStr);

    if (!filename.ptr()) {
        return false;
    }

    /* A file of the disk has no scheme */
    std::string url = filename.ptr();

    if (url[0] == '/') {
        url = "file://" + url;
    }

    std::string dir = filename.ptr();
    size_t slash    = dir.find_last_of('/');

    if (slash != std::string::npos && slash > 0) {
        dir.erase(slash);
    }

    JS::RootedString urlStr(cx, JSUtils::NewString(cx, url.c_str()));
    JS::RootedString dirStr(cx, JSUtils::NewString(cx, dir.c_str()));

    /* The module made for a CommonJS file reads what the file exports */
    JSModuleLoader *loader = LoaderOf(cx);

    if (loader) {
        auto commonjs = loader->m_CommonJS.find(filename.ptr());

        if (commonjs != loader->m_CommonJS.end()) {
            JS::RootedValue exports(cx, *commonjs->second);

            if (!JS_DefineProperty(cx, meta, "commonjs", exports, 0)) {
                return false;
            }
        }
    }

    return urlStr && dirStr
           && JS_DefineProperty(cx, meta, "url", urlStr, JSPROP_ENUMERATE)
           && JS_DefineProperty(cx, meta, "filename", locationStr,
                                JSPROP_ENUMERATE)
           && JS_DefineProperty(cx, meta, "dirname", dirStr, JSPROP_ENUMERATE);
}
// }}}

// {{{ Main modules
bool JSModuleLoader::OnMainLoaded(JSContext *cx,
                                  JS::Handle<JS::Value> hostDefined)
{
    JS::RootedObject module(cx, &hostDefined.toObject());
    JS::RootedValue promise(cx);

    /*
        What a module throws rejects its promise, which nobody handles : it's
        reported with the other unhandled rejections.
    */
    if (!JS::ModuleLink(cx, module)
        || !JS::ModuleEvaluate(cx, module, &promise)) {
        JSUtils::ReportPendingException(cx);
    }

    return true;
}

bool JSModuleLoader::OnMainRejected(JSContext *cx,
                                    JS::Handle<JS::Value> hostDefined,
                                    JS::Handle<JS::Value> error)
{
    JS_SetPendingException(cx, error);
    JSUtils::ReportPendingException(cx);

    return true;
}

bool JSModuleLoader::evaluate(const char *data,
                              size_t len,
                              const char *location,
                              bool isInline)
{
    JSContext *cx = m_Cx;
    JSAutoEntry entry(cx);
    Path path(location, true);
    Location where;

    where.url = path.path() ? path.path() : location;

    std::string key = KeyOf(where);
    JS::RootedObject module(cx, isInline ? nullptr : this->lookup(cx, key));

    if (!module) {
        module = this->compile(cx, data, len, where);

        if (!module || (!isInline && !this->remember(cx, key, module))) {
            JSUtils::ReportPendingException(cx);
            return false;
        }
    }

    JS::RootedValue hostDefined(cx, JS::ObjectValue(*module));

    if (!JS::LoadRequestedModules(cx, module, hostDefined, OnMainLoaded,
                                  OnMainRejected)) {
        JSUtils::ReportPendingException(cx);
        return false;
    }

    return true;
}

bool JSModuleLoader::evaluateFile(const char *location)
{
    std::string content;

    if (!ReadFile(location, &content)) {
        return false;
    }

    return this->evaluate(content.data(), content.size(), location);
}

bool JSModuleLoader::IsModuleFile(const char *location)
{
    return location && EndsWith(location, ".mjs");
}
// }}}

void JSModuleLoader::InstallHooks(JSContext *cx)
{
    JSRuntime *rt = JS_GetRuntime(cx);

    JS::SetModuleLoadHook(rt, JSModuleLoader::LoadHook);
    JS::SetModuleMetadataHook(rt, JSModuleLoader::MetadataHook);
}

JSModuleLoader::JSModuleLoader(JSContext *cx, JSModules *modules)
    : m_Cx(cx), m_Modules(modules), m_Registry(cx, JS::NewMapObject(cx))
{
}

JSModuleLoader::~JSModuleLoader()
{
    /* With what they keep alive, before the context goes */
    m_Fetches.clear();
    m_CommonJS.clear();
    m_Registry.reset();
}

} // namespace Binding
} // namespace Nidium
