/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSModuleLoader.h"
#include "Binding/JSAudioContext.h"
#include "Binding/JSAudioInput.h"
#include "Binding/JSAudioNode.h"
#ifdef NIDIUM_CTYPES
#include "Binding/JSCTypes.h"
#endif
#include "Binding/JSConsole.h"

#include "Core/Utils.h"
#include "AV/Audio.h"
#include "Frontend/Context.h"

using namespace Nidium::AV;
using namespace Nidium::Core;

namespace Nidium {
namespace Binding {

JSAudioContext *JSAudioContext::m_Ctx = nullptr;
std::string JSAudioContext::m_SinkId;

JSAudioContext::JSAudioContext(v8::Isolate *cx, Audio *audio)
    : m_Audio(audio)
{
    JSAudioContext::m_Ctx = this;

    JSAudioContext::CreateObject(cx, this);

    this->root();

    NIDIUM_PTHREAD_VAR_INIT(&m_ShutdownWait)

    m_Audio->postMessage(JSAudioContext::CtxCallback, static_cast<void *>(this),
                         true);
}

JSAudioContext *JSAudioContext::GetContext()
{
    return JSAudioContext::m_Ctx;
}

JSAudioContext *JSAudioContext::GetContext(v8::Isolate *cx,
                                           unsigned int bufferSize,
                                           unsigned int channels,
                                           unsigned int sampleRate)
{
    ape_global *net = static_cast<ape_global *>(NidiumJS::GetContextPrivate(cx));
    Audio *audio;

    try {
        audio = new Audio(net, bufferSize, channels, sampleRate);
    } catch (...) {
        return NULL;
    }

    if (!m_SinkId.empty()) {
        audio->setOutputDevice(m_SinkId);
    }

    return new JSAudioContext(cx, audio);
}

void JSAudioContext::RunCallback(void *custom)
{
    JSAudioContext *audio = JSAudioContext::GetContext();
    if (!audio) return;

    JSTransferableFunction *fun = static_cast<JSTransferableFunction *>(custom);

    audio->run(fun);

    /* By the thread it was read in */
    delete fun;
}

bool JSAudioContext::JS_run(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args.get(0)->IsFunction() || !m_JsTcx) {
        JSUtils::ReportError(cx, "Failed to read callback function\n");
        return false;
    }

    /* Given as its source, and compiled again by the audio thread */
    JSTransferableFunction *fun = new JSTransferableFunction(m_JsTcx);

    if (!fun->set(cx, args[0])) {
        delete fun;
        return false;
    }

    // Released by RunCallback()
    m_Audio->postMessage(JSAudioContext::RunCallback,
                         static_cast<void *>(fun));

    return true;
}

/* As the one of the Web Audio API : "" is the default output. The device is opened here, as the target node does */
bool JSAudioContext::JS_setSinkId(v8::Isolate *cx, JSCallArgs &args)
{
    /* What it throws rejects the promise */
    JSAutoCatch thrown(cx);

    JSAutoByteString id;

    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "setSinkId() : the id of one of Audio.getOutputs() is expected");
        return JSAudio_ReturnRejected(cx, args, thrown);
    }

    v8::Local<v8::String> string = args[0].As<v8::String>();

    if (!id.encodeUtf8(cx, string)) {
        return false;
    }

    AudioError error = m_Audio->setOutputDevice(id.ptr());

    if (error != AudioError::kNone) {
        JSAudio_Throw(cx, error, false);
        return JSAudio_ReturnRejected(cx, args, thrown);
    }

    m_SinkId = id.ptr();

    v8::Local<v8::Object> promise = JSUtils::NewPromise(cx);

    if (promise.IsEmpty() || !JSUtils::ResolvePromise(cx, promise, v8::Undefined(cx))) {
        return false;
    }

    args.rval().setObject(promise);

    return true;
}

bool JSAudioContext::JSGetter_sinkId(v8::Isolate *cx, JSRval vp)
{
    const std::string &id = m_Audio->getOutputDevice();

    vp.setString(JSUtils::NewStringWithEncoding(cx, id.c_str(), id.size(), "utf8"));

    return true;
}

bool JSAudioContext::JS_load(v8::Isolate *cx, JSCallArgs &args)
{
    JSUtils::ReportError(cx, "Not implemented");
    return false;
}

bool JSAudioContext::JS_createNode(v8::Isolate *cx, JSCallArgs &args)
{
    int in, out;
    v8::Local<v8::String> name;
    JSAudioNode *node = nullptr;
    v8::Local<v8::Object> nodeObj;

    if (!ConvertArgs(cx, args, 3, &name, &in, &out)) {
        return false;
    }

    if (in == 0 && out == 0) {
        JSUtils::ReportError(cx, "Node must have at least one input or output");
        return false;
    } else if (in < 0 || out < 0) {
        JSUtils::ReportError(cx,
                       "Wrong channel count (Must be greater or equal to 0)");
        return false;
    } else if (in > 32 || out > 32) {
        JSUtils::ReportError(cx,
                       "Wrong channel count (Must be lower or equal to 32)");
        return false;
    }

    JSAutoByteString cname(cx, name);

    try {
        if (strcmp("source", cname.ptr()) == 0) {
            JSAudioNodeSource *tmp = new JSAudioNodeSource(cx, out);
            node                   = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("custom-source", cname.ptr()) == 0) {
            JSAudioNodeCustomSource *tmp = new JSAudioNodeCustomSource(cx, out);
            node                         = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("custom", cname.ptr()) == 0) {
            JSAudioNodeCustom *tmp = new JSAudioNodeCustom(cx, in, out);
            node                   = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("reverb", cname.ptr()) == 0) {
            JSAudioNodeReverb *tmp = new JSAudioNodeReverb(cx, in, out);
            node                   = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("delay", cname.ptr()) == 0) {
            JSAudioNodeDelay *tmp = new JSAudioNodeDelay(cx, in, out);
            node                  = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("gain", cname.ptr()) == 0) {
            JSAudioNodeGain *tmp = new JSAudioNodeGain(cx, in, out);
            node                 = tmp;
            nodeObj = tmp->getJSObject();
        } else if (strcmp("target", cname.ptr()) == 0) {
            if (m_Target != nullptr) {
                node    = m_Target;
                nodeObj = m_Target->getJSObject();
            } else {
                JSAudioNodeTarget *tmp = new JSAudioNodeTarget(cx, in);
                node                   = tmp;
                nodeObj                = tmp->getJSObject();
                m_Target               = tmp;
            }
        } else if (strcmp("analyser", cname.ptr()) == 0) {
            if (in < 1 || out != in) {
                JSUtils::ReportError(
                    cx,
                    "An analyser has as many outputs as inputs, one at least");
                return false;
            }
            JSAudioNodeAnalyser *tmp = new JSAudioNodeAnalyser(cx, in, out);
            node                     = tmp;
            nodeObj                  = tmp->getJSObject();
        } else if (strcmp("stereo-enhancer", cname.ptr()) == 0) {
            JSAudioNodeStereoEnhancer *tmp
                = new JSAudioNodeStereoEnhancer(cx, in, out);
            node    = tmp;
            nodeObj = tmp->getJSObject();
        } else {
            JSUtils::ReportError(cx, "Unknown node : %s\n", cname.ptr());
            return false;
        }
    } catch (AudioNodeException *e) {
        delete node;
        JSUtils::ReportError(cx, "Error while creating node : %s\n", e->what());
        return false;
    }

    args.rval().setObjectOrNull(nodeObj);

    return true;
}

bool JSAudioContext::JS_connect(v8::Isolate *cx, JSCallArgs &args)
{
    JSAudioNodeLink *jlink1 = nullptr;
    JSAudioNodeLink *jlink2 = nullptr;

    NodeLink *link1 = nullptr;
    NodeLink *link2 = nullptr;

    Audio *audio = this->m_Audio;

    v8::Local<v8::Object> arg0 = JSUtils::ToObjectOrNull(args.get(0));
    v8::Local<v8::Object> arg1 = JSUtils::ToObjectOrNull(args.get(1));

    if (arg0.IsEmpty() || !(jlink1 = JSAudioNodeLink::GetInstance(arg0))) {
        JSUtils::ReportError(cx, "First argument must be an AudioNodeLink");
        return false;
    }

    if (arg1.IsEmpty() || !(jlink2 = JSAudioNodeLink::GetInstance(arg1))) {
        JSUtils::ReportError(cx, "Second argument must be an AudioNodeLink");
        return false;
    }

    link1 = jlink1->get();
    link2 = jlink2->get();

    if (!link1 || !link2) {
        JSUtils::ReportError(cx, "Invalid AudioNodeLink");
        return false;
    }

    if (link1->isInput() && link2->isOutput()) {
        if (!audio->connect(link2, link1)) {
            JSUtils::ReportError(cx, "connect() failed (max connection reached)\n");
            return false;
        }
    } else if (link1->isOutput() && link2->isInput()) {
        if (!audio->connect(link1, link2)) {
            JSUtils::ReportError(cx, "connect() failed (max connection reached)\n");
            return false;
        }
    } else {
        JSUtils::ReportError(cx, "connect() expect one input and one output.\n");
        return false;
    }

    return true;
}

bool JSAudioContext::JS_disconnect(v8::Isolate *cx, JSCallArgs &args)
{
    JSAudioNodeLink *jlink1 = nullptr;
    JSAudioNodeLink *jlink2 = nullptr;

    NodeLink *link1;
    NodeLink *link2;

    Audio *audio = this->m_Audio;

    v8::Local<v8::Object> arg0 = JSUtils::ToObjectOrNull(args.get(0));
    v8::Local<v8::Object> arg1 = JSUtils::ToObjectOrNull(args.get(1));

    if (arg0.IsEmpty() || !(jlink1 = JSAudioNodeLink::GetInstance(arg0))) {
        JSUtils::ReportError(cx, "First argument must be an AudioNodeLink");
        return false;
    }

    if (arg1.IsEmpty() || !(jlink2 = JSAudioNodeLink::GetInstance(arg1))) {
        JSUtils::ReportError(cx, "Second argument must be an AudioNodeLink");
        return false;
    }

    link1 = jlink1->get();
    link2 = jlink2->get();

    if (!link1 || !link2) {
        JSUtils::ReportError(cx, "Invalid AudioNodeLink");
        return false;
    }

    if (link1->isInput() && link2->isOutput()) {
        audio->disconnect(link2, link1);
    } else if (link1->isOutput() && link2->isInput()) {
        audio->disconnect(link1, link2);
    } else {
        JSUtils::ReportError(cx, "disconnect() expect one input and one output\n");
        return false;
    }

    return true;
}

bool JSAudioContext::JS_pFFT(v8::Isolate *cx, JSCallArgs &args)
{
    int dir, n;
    double *dx, *dy;
    size_t dlenx, dleny;

    v8::Local<v8::Object> x;
    v8::Local<v8::Object> y;
    if (!ConvertArgs(cx, args, 4, &x, &y, &n, &dir)) {
        return false;
    }

    if (!x->IsTypedArray() || !y->IsTypedArray()) {
        JSUtils::ReportError(cx, "Bad argument");
        return false;
    }

    if (!x->IsFloat64Array() || !y->IsFloat64Array()) {
        JSUtils::ReportError(cx, "Can't convert typed array (expected Float64Array)");
        return false;
    }

    dx    = static_cast<double *>(JSUtils::ViewData(x));
    dy    = static_cast<double *>(JSUtils::ViewData(y));
    dlenx = x.As<v8::TypedArray>()->Length();
    dleny = y.As<v8::TypedArray>()->Length();

    if (dlenx != dleny) {
        JSUtils::ReportError(cx, "Buffers size must match");
        return false;
    }

    if ((n & (n - 1)) != 0 || n < 32 || n > 4096) {
        JSUtils::ReportError(cx, "Invalid frame size");
        return false;
    }

    if (n > dlenx) {
        JSUtils::ReportError(cx, "Buffer is too small");
        return false;
    }

    Utils::FFT(dir, n, dx, dy);

    return true;
}

bool JSAudioContext::JSGetter_bufferSize(v8::Isolate *cx,
                                         JSRval vp)
{
    vp.setInt32(m_Audio->m_OutputParameters->m_FramesPerBuffer);
    return true;
}

bool JSAudioContext::JSGetter_channels(v8::Isolate *cx, JSRval vp)
{
    AudioParameters *params = m_Audio->m_OutputParameters;
    vp.setInt32(params->m_Channels);

    return true;
}

bool JSAudioContext::JSGetter_sampleRate(v8::Isolate *cx,
                                         JSRval vp)
{
    AudioParameters *params = m_Audio->m_OutputParameters;
    vp.setInt32(params->m_SampleRate);

    return true;
}

bool JSAudioContext::JSGetter_latency(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(m_Audio->getLatency());

    return true;
}

bool JSAudioContext::JSGetter_underruns(v8::Isolate *cx,
                                        JSRval vp)
{
    vp.setNumber(static_cast<double>(m_Audio->getUnderruns()));

    return true;
}

bool JSAudioContext::JSGetter_backend(v8::Isolate *cx, JSRval vp)
{
    v8::Local<v8::String> name = JSUtils::NewString(cx, m_Audio->getBackend());

    if (name.IsEmpty()) {
        return false;
    }

    vp.setString(name);

    return true;
}

bool JSAudioContext::JSGetter_volume(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(m_Audio->getVolume());

    return true;
}

bool JSAudioContext::JSSetter_volume(v8::Isolate *cx, v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        m_Audio->setVolume((float)vp.As<v8::Number>()->Value());
    }

    return true;
}

bool JSAudioContext::createContext()
{
    if (m_JsTcx != NULL) return false;

    v8::Isolate *cx = NidiumJS::CreateJSContext(NidiumJS::GetObject(), nullptr);
    if (cx == NULL) {
        fprintf(stderr, "Failed to init JS context");
        return false;
    }

    v8::HandleScope scope(cx);
    v8::Local<v8::Context> context = v8::Context::New(cx);

    if (context.IsEmpty()) {
        fprintf(stderr, "Failed to init JS context");
        NidiumJS::DestroyJSContext(cx);
        return false;
    }

    NidiumLocalContext::Get()->setMainContext(context);

    /* For good, as the isolate : whatever this thread runs, runs in it */
    context->Enter();

    m_JsTcx = cx;

    /*
        The standard classes, console, and ctypes as the main context has : a node that
        plays what a library gives (a decoder, a synthesizer) asks it for each block from
        here, without going through the main thread
    */
    JSConsole::RegisterObject(cx);
#ifdef NIDIUM_CTYPES
    JSCTypes::RegisterObject(cx);
#endif
    /* What plays may come from a native module linked into the application (a decoder) */
    JSModuleLoader::DefineNativeModule(cx, context->Global());
    JSAudioNodeThreaded::RegisterObject(cx);
    /* An object is made from the template of its class, which each isolate has */
    JSAudioNodeBuffers::RegisterObject(cx);

    return true;
}

bool JSAudioContext::run(JSTransferableFunction *fun)
{
    if (!m_JsTcx) {
        fprintf(stderr, "No JS context for audio thread");
        return false;
    }

    v8::HandleScope scope(m_JsTcx);
    v8::Local<v8::Object> globalObj = m_JsTcx->GetCurrentContext()->Global();
    v8::Local<v8::Value> rval;

    /* What it throws is reported when the call ends : nothing called it */
    return fun->call(globalObj, JSCallValues(), &rval);
}

void JSAudioContext::addNode(JSAudioNode *node)
{
    JSAudioContext::NodeListItem *item
        = new JSAudioContext::NodeListItem(node, nullptr, m_Nodes);

    if (m_Nodes != nullptr) {
        m_Nodes->prev = item;
    }

    m_Nodes = item;
}

void JSAudioContext::removeNode(JSAudioNode *node)
{
    JSAudioContext::NodeListItem *item = m_Nodes;
    while (item != NULL) {
        if (item->curr == node) {
            if (item->prev != NULL) {
                item->prev->next = item->next;
            } else {
                m_Nodes = item->next;
            }

            if (item->next != NULL) {
                item->next->prev = item->prev;
            }

            delete item;

            break;
        }
        item = item->next;
    }
}

void JSAudioContext::ShutdownCallback(void *custom)
{
    JSAudioContext *audio              = static_cast<JSAudioContext *>(custom);

#ifdef DEBUG
    JSAudioContext::NodeListItem *node = audio->m_Nodes;
    while (node != NULL) {
        ndm_log(NDM_LOG_DEBUG, "JSAudioContext", "All nodes should have been destroyed");
        assert(false);
    }
#endif

    if (audio->m_JsTcx != NULL) {
        {
            v8::HandleScope scope(audio->m_JsTcx);
            v8::Local<v8::Context> context
                = NidiumLocalContext::Get()->getMainContext();

            if (!context.IsEmpty()) {
                context->Exit();
            }
        }

        NidiumJS::DestroyJSContext(audio->m_JsTcx);

        audio->m_JsTcx = NULL;
    }

    NIDIUM_PTHREAD_SIGNAL(&audio->m_ShutdownWait)
}

JSAudioContext::~JSAudioContext()
{
    m_Audio->lockSources();
    m_Audio->lockQueue();

    // Delete all nodes
    JSAudioContext::NodeListItem *node = m_Nodes;
    JSAudioContext::NodeListItem *next = nullptr;
    while (node != nullptr) {
        next = node->next;
        // Node destructor will remove the node
        // from the nodes linked list
        delete node->curr;
        node = next;
    }

    // Clear threaded js context
    m_Audio->postMessage(JSAudioContext::ShutdownCallback, this, true);

    NIDIUM_PTHREAD_WAIT(&m_ShutdownWait)

    // Unlock the sources thread, so the decode thread can exit
    // when we call Audio::shutdown()
    m_Audio->unlockSources();

    // Shutdown the audio
    m_Audio->shutdown();

    m_Audio->unlockQueue();

    // And delete the audio
    delete m_Audio;

    JSAudioContext::m_Ctx = NULL;
}

void JSAudioContext::CtxCallback(void *custom)
{
    JSAudioContext *audio = static_cast<JSAudioContext *>(custom);

    if (!audio->createContext()) {
        fprintf(stderr, "Failed to create audio thread context");
        // JSUtils::ReportError(jsNode->audio->cx, "Failed to create audio thread
        // context\n");
        // XXX : Can't report error from another thread?
    }
}


JSFunctionSpec *JSAudioContext::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioContext, run, 1),
            CLASSMAPPER_FN(JSAudioContext, load, 1),
            CLASSMAPPER_FN(JSAudioContext, createNode, 3),
            CLASSMAPPER_FN(JSAudioContext, connect, 2),
            CLASSMAPPER_FN(JSAudioContext, disconnect, 2),
            CLASSMAPPER_FN(JSAudioContext, pFFT, 2),
            CLASSMAPPER_FN(JSAudioContext, setSinkId, 1),

            JS_FS_END };

    return funcs;
}
JSPropertySpec *JSAudioContext::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_GS(JSAudioContext, volume),

            CLASSMAPPER_PROP_G(JSAudioContext, bufferSize),
            CLASSMAPPER_PROP_G(JSAudioContext, channels),
            CLASSMAPPER_PROP_G(JSAudioContext, sampleRate),
            CLASSMAPPER_PROP_G(JSAudioContext, latency),
            CLASSMAPPER_PROP_G(JSAudioContext, underruns),
            CLASSMAPPER_PROP_G(JSAudioContext, backend),
            CLASSMAPPER_PROP_G(JSAudioContext, sinkId),

            JS_PS_END };

    return props;
}

void JSAudioContext::RegisterObject(v8::Isolate *cx)
{
    JSAudioContext::ExposeClass<0>(cx, "AudioContext");
}

} // namespace Binding
} // namespace Nidium
