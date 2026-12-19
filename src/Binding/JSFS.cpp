/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSFS.h"

#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

using Nidium::Core::SharedMessages;
using Nidium::Core::Task;

namespace Nidium {
namespace Binding {

// {{{ JSFSAsyncHandler
class JSFSAsyncHandler : public JSAsyncHandler
{
public:
    JSFSAsyncHandler(v8::Isolate *ctx) : JSAsyncHandler(ctx)
    {
    }
    enum Message
    {
        kMessage_ReadDir = 1,
        kMessage_ReadDirDone
    };

    ~JSFSAsyncHandler()
    {
        /* Calls onMessageLost(), which ~Messages() can't do anymore */
        this->cleanupMessages();
    }

    void onMessage(const SharedMessages::Message &msg)
    {
        switch (msg.event()) {
            case kMessage_ReadDir: {
                dirent *cur = static_cast<dirent *>(msg.dataPtr());
                v8::Isolate *cx, *m_Cx = this->getJSContext();

                cx = m_Cx;
                v8::Local<v8::Object> callback = this->getCallback(0);
                v8::Local<v8::Value> rval;
                v8::Local<v8::Value> params[1];

                v8::Local<v8::Object> param = JSUtils::NewObject(cx);
                v8::Local<v8::String> str = JSUtils::NewString(cx, cur->d_name);

                free(cur);

                if (callback.IsEmpty()) {
                    break;
                }

                NIDIUM_JSOBJ_SET_PROP_STR(param, "name", str);

                params[0] = param;

                v8::Local<v8::Value> cb = callback;

                JSUtils::CallFunctionValue(cx, {}, cb, params, &rval);

                break;
            }
            case kMessage_ReadDirDone:
                /* Last message of the task */
                delete this;
                break;
            default:
                break;
        }
    }

    static void readDirTask(Task *task)
    {
        JSFSAsyncHandler *handler
            = static_cast<JSFSAsyncHandler *>(task->getObject());
        char *path = static_cast<char *>(task->m_Args[0].toPtr());

        DIR *dir = opendir(path);

        free(path);

        if (dir) {
            dirent *cur;

            while ((cur = readdir(dir)) != NULL) {
                if (strcmp(cur->d_name, ".") == 0
                    || strcmp(cur->d_name, "..") == 0) {
                    continue;
                }
                dirent *curcpy = static_cast<dirent *>(malloc(sizeof(dirent)));
                memcpy(curcpy, cur, sizeof(dirent));
                handler->postMessage(curcpy, kMessage_ReadDir);
            }

            closedir(dir);
        }

        handler->postMessage(static_cast<void *>(nullptr), kMessage_ReadDirDone);
    }

    void onMessageLost(const SharedMessages::Message &msg)
    {
        switch (msg.event()) {
            case kMessage_ReadDir:
                free(msg.dataPtr());
                break;
            default:
                break;
        }
    }
};
// }}}

// {{{ Implementation
bool JSFS::JS_readDir(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::String> path;

    if (!ConvertArgs(cx, args, 1, &path)) {
        return false;
    }

    if (!JSUtils::ReportIfNotFunction(cx, args[1])) {
        return false;
    }

    JSAutoByteString cpath(cx, path);

    JSFSAsyncHandler *handler = new JSFSAsyncHandler(cx);

    Task *task = new Task();
    task->setFunction(JSFSAsyncHandler::readDirTask);
    task->setDisposer([](Task *dropped) { free(dropped->m_Args[0].toPtr()); });
    task->m_Args[0].set(strdup(cpath.ptr()));

    handler->setCallback(0, JSUtils::ToObjectOrNull(args[1]));
    handler->addTask(task);

    return true;
}

JSFunctionSpec *JSFS::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSFS, readDir, 2),

        JS_FS_END
    };

    return funcs;
}

void JSFS::RegisterObject(v8::Isolate *cx)
{
    JSFS::ExposeClass(cx, "NidiumFS");
    v8::Local<v8::Object> FSObject = JSFS::CreateUniqueInstance(cx, new JSFS(), "fs");


}
// }}}

} // namespace Binding
} // namespace Nidium

