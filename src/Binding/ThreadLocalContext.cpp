/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "ThreadLocalContext.h"
#include <pthread.h>

namespace Nidium {
namespace Binding {

static pthread_key_t g_NidiumThreadContextKey;

NidiumLocalContext *NidiumLocalContext::Get()
{
    return static_cast<NidiumLocalContext *>(pthread_getspecific(g_NidiumThreadContextKey));
}

void NidiumLocalContext::Init()
{
    static pthread_once_t once = PTHREAD_ONCE_INIT;

    pthread_once(&once, []() {
        pthread_key_create(&g_NidiumThreadContextKey, NidiumLocalContext::_destroy);
    });
}

void NidiumLocalContext::InitJSThread(v8::Isolate *cx)
{
    NidiumLocalContext::Init();

    NidiumLocalContext *nlc = new NidiumLocalContext(cx);
    pthread_setspecific(g_NidiumThreadContextKey, nlc);
}

void NidiumLocalContext::_destroy(void *data)
{
    NidiumLocalContext *nlc = static_cast<NidiumLocalContext *>(data);

    delete nlc;
}

nidiumRootedThingRef *
NidiumLocalContext::RootNonHeapObjectUntilShutdown(v8::Local<v8::Object> obj)
{
    NidiumLocalContext *nlc = Get();
    uint64_t uid = nlc->getUniqueId();

    nidiumRootedThingRef &thing = nlc->m_RootedThingsRef[uid];
    thing.m_Ref.Reset(nlc->cx, obj);
    thing.m_Id  = uid;

    return &thing;
}

}
}
