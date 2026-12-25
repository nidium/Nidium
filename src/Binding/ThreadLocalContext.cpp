/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "ThreadLocalContext.h"

#include <memory>

namespace Nidium {
namespace Binding {

/* Deleted at the end of its thread, after the isolate of the thread */
static thread_local std::unique_ptr<NidiumLocalContext> g_LocalContext;

NidiumLocalContext *NidiumLocalContext::Get()
{
    return g_LocalContext.get();
}

void NidiumLocalContext::InitJSThread(v8::Isolate *cx)
{
    g_LocalContext.reset(new NidiumLocalContext(cx));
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
