/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSProcess.h"

#include <string>
#include <string.h>
#include <stdio.h>

#include <ape_netlib.h>

#ifndef _WIN32
#include <pwd.h>
#include <grp.h>
#endif

#include "Core/Path.h"
#include "Core/Port.h"
#include "Core/Utils.h"
#include "Binding/JSUtils.h"
#include "Binding/NidiumJS.h"

using Nidium::Core::Path;
using Nidium::Binding::JSUtils;

#ifndef _WIN32
extern char **environ;
#endif

namespace Nidium {
namespace Binding {

// {{{ Preamble


static int ape_kill_handler(int code, ape_global *ape)
{
    NidiumJS *njs = NidiumJS::GetObject();
    v8::Isolate *cx = njs->m_Cx;
    /* What a handler that threw returns : not handled */
    v8::Local<v8::Value> rval = v8::Undefined(cx);

    JSProcess *jProcess = JSProcess::GetInstanceSingleton();

    v8::Local<v8::Value> func = JSUtils::GetSlot(jProcess->getJSObject(), 0);

    if (func->IsObject() && JSUtils::IsCallable(JSUtils::ToObjectOrNull(func))) {
        JSUtils::CallFunctionValue(cx, {}, func,
                             JSCallValues(), &rval);

        return rval->IsBoolean() ? !rval->IsTrue() : false;
    }

    return false;
}

// }}}

// {{{ Implementation
#ifdef _WIN32
/* The users of Windows have no number, and a process keeps the one that started it */
bool JSProcess::JS_getOwner(v8::Isolate *cx, JSCallArgs &args)
{
    return JSUtils::ReportError(cx, "getOwner() isn't available on Windows");
}

bool JSProcess::JS_setOwner(v8::Isolate *cx, JSCallArgs &args)
{
    return JSUtils::ReportError(cx, "setOwner() isn't available on Windows");
}
#else
bool JSProcess::JS_getOwner(v8::Isolate *cx, JSCallArgs &args)
{
    int uid                 = getuid();
    int gid                 = getgid();
    struct passwd *userInfo = getpwuid(uid);
    struct group *groupInfo = getgrgid(gid);

    if (!userInfo || !groupInfo) {
        JSUtils::ReportError(cx, "Failed to retrieve process owner");
        return false;
    }

    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);

    v8::Local<v8::String> userStr = JSUtils::NewString(cx, userInfo->pw_name);
    v8::Local<v8::String> groupStr = JSUtils::NewString(cx, groupInfo->gr_name);

    JSUtils::DefineProperty(cx, obj, "uid", uid,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);
    JSUtils::DefineProperty(cx, obj, "gid", gid,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);
    JSUtils::DefineProperty(cx, obj, "user", userStr,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);
    JSUtils::DefineProperty(cx, obj, "group", groupStr,
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE);

    v8::Local<v8::Value> val;
    val = JSUtils::ObjectOrNullValue(cx, obj);

    args.rval().set(val);

    return true;
}

bool JSProcess::JS_setOwner(v8::Isolate *cx, JSCallArgs &args)
{
    struct passwd *userInfo = nullptr;
    struct group *groupInfo = nullptr;
    int argc = args.length();

    if (args[0]->IsNumber()) {
        int uid = args[0].As<v8::Int32>()->Value();

        userInfo = getpwuid(uid);

        if (userInfo == nullptr) {
            if (errno == 0) {
                JSUtils::ReportError(cx, "User ID \"%d\" not found", uid);
            } else {
                JSUtils::ReportError(cx, "Error retrieving user ID \"%d\" error : %s",
                               uid, strerror(errno));
            }
            return false;
        }
    } else if (args[0]->IsString()) {
        v8::Local<v8::String> user = args[0].As<v8::String>();
        JSAutoByteString cuser;
        cuser.encodeUtf8(cx, user);

        userInfo = getpwnam(cuser.ptr());

        if (userInfo == nullptr) {
            if (errno == 0) {
                JSUtils::ReportError(cx, "User name \"%s\" not found", cuser.ptr());
            } else {
                JSUtils::ReportError(cx,
                               "Error retrieving user name \"%s\" error : %s",
                               cuser.ptr(), strerror(errno));
            }
            return false;
        }
    } else {
        JSUtils::ReportError(cx,
                       "Invalid first argument (Number or String expected)");
        return false;
    }

    if (argc > 1 && args[1]->IsNumber()) {
        int gid = args[1].As<v8::Int32>()->Value();

        groupInfo = getgrgid(gid);

        if (groupInfo == nullptr) {
            if (errno == 0) {
                JSUtils::ReportError(cx, "Group ID \"%d\" not found", gid);
            } else {
                JSUtils::ReportError(cx,
                               "Error retrieving group ID \"%d\" error : %s",
                               gid, strerror(errno));
            }
            return false;
        }
    } else if (argc > 1) {
        v8::Local<v8::String> group = args[1].As<v8::String>();
        JSAutoByteString cgroup;

        cgroup.encodeUtf8(cx, group);
        groupInfo = getgrnam(cgroup.ptr());

        if (groupInfo == nullptr) {
            if (errno == 0) {
                JSUtils::ReportError(cx, "Group name \"%s\" not found", cgroup.ptr());
            } else {
                JSUtils::ReportError(cx,
                               "Error retrieving group name \"%s\" error : %s",
                               cgroup.ptr(), strerror(errno));
            }
            return false;
        }
    }

    /*
        When dropping privileges from root, the setgroups call will
        remove any extraneous groups. If we don't call this, then
        even though our uid has dropped, we may still have groups
        that enable us to do super-user things. This will fail if we
        aren't root, so don't bother checking the return value, this
        is just done as an optimistic privilege dropping function.
    */
    setgroups(0, NULL);

    /*
        The groups of the user, while the process still can : only root sets
        them (another caller only "changes" to itself, and keeps its own)
    */
    if (groupInfo != nullptr && geteuid() == 0
        && initgroups(userInfo->pw_name, groupInfo->gr_gid) != 0) {
        JSUtils::ReportError(cx,
                       "Failed to initialize supplementary group access "
                       "list. Error : %s",
                       strerror(errno));
        return false;
    }

    if (groupInfo != nullptr && setgid(groupInfo->gr_gid) != 0) {
        JSUtils::ReportError(cx, "Failed to set group ID to \"%d\" error : %s",
                       groupInfo->gr_gid, strerror(errno));
        return false;
    }

    if (setuid(userInfo->pw_uid) != 0) {
        JSUtils::ReportError(cx, "Failed to set user ID to \"%d\", error : %s",
                       userInfo->pw_uid, strerror(errno));
        return false;
    }

    return true;
}
#endif

bool JSProcess::JS_setSignalHandler(v8::Isolate *cx, JSCallArgs &args)
{

    if (!JSUtils::ReportIfNotFunction(cx, args[0])) {
        return false;
    }

    JSUtils::SetSlot(m_Instance, 0, args[0]);

    return true;
}

bool JSProcess::JS_exit(v8::Isolate *cx, JSCallArgs &args)
{
    int code = 0;

    if (args.length() > 0 && args[0]->IsInt32()) {
        code = args[0].As<v8::Int32>()->Value();
    }

    Core::Utils::Exit(code);

    return true;
}

bool JSProcess::JS_shutdown(v8::Isolate *cx, JSCallArgs &args)
{
    APE_loop_stop();
    
    return true;
}

bool JSProcess::JS_cwd(v8::Isolate *cx, JSCallArgs &args)
{
    Path cur(Path::GetCwd());

    if (cur.dir() == NULL) {
        args.rval().setUndefined();
        return true;
    }

    v8::Local<v8::String> res = JSUtils::NewString(cx, cur.dir());

    args.rval().setString(res);

    return true;
}

// }}}

// {{{ Registration

JSFunctionSpec *JSProcess::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSProcess, getOwner, 0),
        CLASSMAPPER_FN(JSProcess, setOwner, 1),
        CLASSMAPPER_FN(JSProcess, setSignalHandler, 1),
        CLASSMAPPER_FN(JSProcess, exit, 0),
        CLASSMAPPER_FN(JSProcess, shutdown, 0),
        CLASSMAPPER_FN(JSProcess, cwd, 0),
        JS_FS_END
    };

    return funcs;
}

void JSProcess::RegisterObject(v8::Isolate *cx,
                               char **argv,
                               int argc,
                               int workerId)
{
    JSProcess::ExposeClass(cx, "NidiumProcess", NIDIUM_JSCLASS_HAS_SLOTS(1));
    v8::Local<v8::Object> ProcessObj = JSProcess::CreateUniqueInstance(cx, new JSProcess(), "process");

    v8::Local<v8::Object> jsargv = JSUtils::NewArray(cx, argc);

    for (int i = 0; i < argc; i++) {
        v8::Local<v8::String> jelem = JSUtils::NewString(cx, argv[i]);
        JSUtils::SetElement(cx, jsargv, i, jelem);
    }

    v8::Local<v8::Value> jsargv_v = jsargv;
    JSUtils::SetProperty(cx, ProcessObj, "argv", jsargv_v);

    v8::Local<v8::Value> workerid_v = v8::Integer::New(cx, workerId);
    JSUtils::SetProperty(cx, ProcessObj, "workerId", workerid_v);

    /* The environment, as it was when the process started */
    v8::Local<v8::Object> jsenv = JSUtils::NewObject(cx);

    for (char **var = environ; !jsenv.IsEmpty() && var && *var; var++) {
        const char *sep = strchr(*var, '=');

        if (!sep || sep == *var) {
            continue;
        }

        std::string name(*var, sep - *var);
        v8::Local<v8::String> jvalue = JSUtils::NewString(cx, sep + 1);

        if (!jvalue.IsEmpty()) {
            JSUtils::DefineProperty(cx, jsenv, name.c_str(), jvalue, JSPROP_ENUMERATE);
#ifdef _WIN32
            /* The case of a name means nothing there ("Path") : in capitals too, not listed */
            std::string upper(name);

            for (char &c : upper) {
                c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            }

            if (upper != name) {
                JSUtils::DefineProperty(cx, jsenv, upper.c_str(), jvalue, 0);
            }
#endif
        }
    }

    if (!jsenv.IsEmpty()) {
        v8::Local<v8::Value> jsenv_v = jsenv;
        JSUtils::SetProperty(cx, ProcessObj, "env", jsenv_v);
    }

    NidiumJS::GetNet()->kill_handler = ape_kill_handler;
    //jProcess->m_SignalFunction.set(v8::Null(cx));
}

// }}}

} // namespace Binding
} // namespace Nidium
