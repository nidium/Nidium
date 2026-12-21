/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSAudioNode.h"
#include "AV/AudioNodeAnalyser.h"

#include "Binding/JSEvents.h"
#include "Binding/JSVideo.h"
#include "Binding/JSUtils.h"

using namespace Nidium::AV;

namespace Nidium {
namespace Binding {

// {{{ Utilities
v8::Local<v8::Value> setArgsToObject(v8::Isolate *cx, JSCallArgs &args)
{
    if (args.length() == 1) {
        // Object with key/value pairs to set
        if (args[0]->IsObject()) {
            return args[0];
        } else {
            JSUtils::ReportError(cx, "Invalid argument");
            return v8::Null(cx);
        }
    } else {
        // Key & value as argument
        if (!args[0]->IsString()) {
            JSUtils::ReportError(cx, "First argument must be a string");
            return v8::Null(cx);
        }

        JSObjectBuilder o(cx);
        JSAutoByteString name(cx, args[0].As<v8::String>());

        o.set(name.ptr(), args[1]);

        return o.jsval();
    }
}
// }}}

// {{{ JSAudioNode
void JSAudioNode::releaseNode()
{
    JSAudioContext *jaudio = JSAudioContext::GetContext();
    AV::Audio *audio       = jaudio->m_Audio;

    m_IsReleased = true;

    // Block Audio threads execution.
    // While the node is destructed we don't want any thread
    // to call some method on a node that is being destroyed
    audio->lockQueue();
    audio->lockSources();

    // Wakeup audio thread. This will flush all pending messages.
    // That way, we are sure nothing will need to be processed
    // later for this node.
    audio->wakeup();

    // Delete (invalidate) all JSAudioNodeLink
    for (auto const& link: m_Links) {
        delete link;
    }

    // Remove JS node from nodes linked list
    jaudio->removeNode(this);

    delete m_Node;

    m_Node = nullptr;

    audio->unlockQueue();
    audio->unlockSources();
}

bool JSAudioNode::JS__set(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> val = setArgsToObject(cx, args);
    if (!val->IsObject()) {
        return false;
    }

    ArgType type;
    void *value;
    int intVal       = 0;
    double doubleVal = 0;
    unsigned long size;

    v8::Local<v8::Object> props = JSUtils::ToObjectOrNull(val);

    v8::Local<v8::Array> ida;

    if (!JSUtils::OwnKeys(cx, props, &ida)) {
        return false;
    }

    for (uint32_t i = 0; i < ida->Length(); i++) {
        // Retrieve the current key & value
        v8::Local<v8::Value> idVal;
        v8::Local<v8::String> idStr;
        if (!JSUtils::GetElement(cx, ida, i, &idVal)
            || (idStr = JSUtils::ToString(cx, idVal)).IsEmpty()) {
            return false;
        }
        JSAutoByteString key(cx, idStr);
        v8::Local<v8::Value> val;
        if (!JSUtils::GetProperty(cx, props, key.ptr(), &val)) {
            break;
        }

        // Convert the value to the appropriate native type
        if (val->IsInt32()) {
            type   = AV::INT;
            size   = sizeof(int);
            intVal = (int)val.As<v8::Int32>()->Value();
            value = &intVal;
        } else if (val->IsNumber()) {
            type      = AV::DOUBLE;
            size      = sizeof(double);
            doubleVal = val.As<v8::Number>()->Value();
            value     = &doubleVal;
        } else {
            JSUtils::ReportError(cx, "Unsupported value for property %s\n", key.ptr());
            return false;
        }

        // And set the value on the node
        if (!m_Node->set(key.ptr(), type, value, size)) {
            JSUtils::ReportError(cx, "Unknown argument name %s\n", key.ptr());
            return false;
        }
    }

    return true;
}
// }}}

// {{{ JSAudioNodeSource
JSPropertySpec *JSAudioNodeSource::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_GS(JSAudioNodeSource, position),
            CLASSMAPPER_PROP_G(JSAudioNodeSource, duration),
            CLASSMAPPER_PROP_G(JSAudioNodeSource, metadata),
            CLASSMAPPER_PROP_G(JSAudioNodeSource, bitrate), JS_PS_END };

    return props;
}

JSFunctionSpec *JSAudioNodeSource::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioNodeSource, open, 1),
            CLASSMAPPER_FN(JSAudioNodeSource, play, 0),
            CLASSMAPPER_FN(JSAudioNodeSource, pause, 0),
            CLASSMAPPER_FN(JSAudioNodeSource, stop, 0),
            CLASSMAPPER_FN(JSAudioNodeSource, close, 0),
            JS_FS_END };

    return funcs;
}
// }}}

// {{{ JSAudioNodeCustomBase
JSAudioNodeCustomBase::JSAudioNodeCustomBase()
{
    NIDIUM_PTHREAD_VAR_INIT(&m_ShutdownWait);
    JSAudioContext *audioContext = JSAudioContext::GetContext();

    for (int i = 0; i < END_FN; i++) {
        m_TransferableFuncs[i]
            = new JSTransferableFunction(audioContext->m_JsTcx);
        m_TransferableFuncs[i]->setPrivate(this);
    }
}

void JSAudioNodeCustomBase::onMessage(const Core::SharedMessages::Message &msg)
{
    if (this->isReleased()) return;

    if (msg.event() == JSAudioNodeThreaded::THREADED_MESSAGE) {
        JSTransferable *t = static_cast<JSTransferable *>(msg.dataPtr());
        v8::Isolate *cx = t->getJSContext();
        v8::Local<v8::Value> val = t->get();
        v8::Local<v8::Value> ev;

        v8::Local<v8::Object> evObj = JSEvents::CreateEventObject(cx);
        JSObjectBuilder evBuilder(cx, evObj);

        evBuilder.set("data", val);

        ev = evBuilder.jsval();

        this->fireJSEvent("message", ev);

        delete t;
    }
}

bool JSAudioNodeCustomBase::JS__set(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> val = setArgsToObject(cx, args);
    if (!val->IsObject()) {
        return false;
    }

    JSTransferable *transferable
        = new JSTransferable(cx, this->getAudioContext()->m_JsTcx, val);

    transferable->setPrivate(this);

    m_Node->callback(JSAudioNodeCustomBase::OnSet, transferable);

    return true;
}

bool JSAudioNodeCustomBase::JS__assignProcessor(v8::Isolate *cx,
                                                JSCallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::PROCESS_FN);

    if (!fun->set(cx, args[0])) {
        JSUtils::ReportError(cx, "First argument must be a function or null");
        return false;
    }

    AudioNodeCustom *node = this->getNode<AudioNodeCustom>();

    if (args[0]->IsNull()) {
        node->setProcessor(nullptr, nullptr);
    } else {
        node->setProcessor(JSAudioNodeCustomBase::Processor,
                           static_cast<void *>(this));
    }

    return true;
}

bool JSAudioNodeCustomBase::JS__assignInit(v8::Isolate *cx, JSCallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::INIT_FN);

    if (!fun->set(cx, args[0])) {
        JSUtils::ReportError(cx, "First argument must be a function or null");
        return false;
    }

    m_Node->callback(JSAudioNodeCustomBase::OnAssignInit, this);

    return true;
}

bool JSAudioNodeCustomBase::JS__assignSetter(v8::Isolate *cx, JSCallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::SETTER_FN);

    if (!fun->set(cx, args[0])) {
        JSUtils::ReportError(cx, "First argument must be a function or null");
        return false;
    }

    return true;
}

void JSAudioNodeCustomBase::Processor(const struct NodeEvent *ev)
{
    JS_AUDIO_THREAD_PROLOGUE()

    JSAudioNodeCustomBase *jsNode
        = static_cast<JSAudioNodeCustomBase *>(ev->custom);
    JSTransferableFunction *fn
        = jsNode->getFunction(JSAudioNodeCustomBase::PROCESS_FN);

    jsNode->initThreadedNode();

    /*
        The object and its arrays are made once, and each block is copied in
        them. Until 2026-12-20 an object, an array and an ArrayBuffer per
        channel were made at each block : a call took 41 us, 29 since (4
        custom-source and 4 custom nodes, 2 channels, JS included, Mac)
    */
    if (!jsNode->m_Buffers) {
        jsNode->m_Buffers = new JSAudioNodeBuffers(
            audioContext, jsNode, audioContext->m_Audio->m_OutputParameters);
    }

    JSAudioNodeBuffers *buffers = jsNode->m_Buffers;

    buffers->load(ev->data);

    v8::Local<v8::Object> obj = buffers->getJSObject();
    v8::Local<v8::Object> threadedNodeObj = jsNode->m_ThreadedNode->getJSObject();
    v8::Local<v8::Value> rval;
    v8::Local<v8::Value> params[2];
    params[0] = JSUtils::ObjectOrNullValue(cx, obj);
    params[1] = global;

    fn->call(threadedNodeObj, params, &rval);

    for (unsigned int i = 0; i < buffers->getCount(); i++) {
        v8::Local<v8::Value> val;
        float *data = buffers->getBuffer(i);

        if (!data) {
            continue;
        }

        memcpy(ev->data[i], data, buffers->getSize());
    }
}

void JSAudioNodeCustomBase::OnAssignInit(AudioNode *n, void *custom)
{
    JS_AUDIO_THREAD_PROLOGUE()

    JSAudioNodeCustomBase *node
        = reinterpret_cast<JSAudioNodeCustomBase *>(custom);

    node->initThreadedNode();
}

void JSAudioNodeCustomBase::OnSet(AudioNode *n, void *custom)
{
    JS_AUDIO_THREAD_PROLOGUE()

    JSTransferable *t           = reinterpret_cast<JSTransferable *>(custom);
    JSAudioNodeCustomBase *node = t->getPrivate<JSAudioNodeCustomBase>();

    node->initThreadedNode();

    v8::Local<v8::Value> val = t->get();
    node->m_ThreadedNode->set(val);

    delete t;
}

void JSAudioNodeCustomBase::releaseFunction(TransferableFunction funID)
{
    delete m_TransferableFuncs[funID];
    m_TransferableFuncs[funID] = nullptr;
}

void JSAudioNodeCustomBase::ShutdownCallback(AudioNode *nnode, void *custom)
{
    JS_AUDIO_THREAD_PROLOGUE()

    JSAudioNodeCustomBase *node = static_cast<JSAudioNodeCustomBase *>(custom);

    delete node->m_ThreadedNode;
    delete node->m_Buffers;
    node->m_Buffers = nullptr;

    for (int i = 0; i < END_FN; i++) {
        delete node->m_TransferableFuncs[i];
        node->m_TransferableFuncs[i] = nullptr;
    }

    NIDIUM_PTHREAD_SIGNAL(&node->m_ShutdownWait)
}

void JSAudioNodeCustomBase::initThreadedNode()
{
    if (m_ThreadedNode) {
        return;
    }

    m_ThreadedNode = new JSAudioNodeThreaded(this);
}


v8::Local<v8::Object> JSAudioNodeCustomBase::getThreadedObject()
{
    return m_ThreadedNode->getJSObject();
}
// }}}

// {{{ JSAudioNodeBuffers
JSAudioNodeBuffers::JSAudioNodeBuffers(JSAudioContext *audioCtx,
                                       JSAudioNodeCustomBase *jsNode,
                                       AudioParameters *params)
{
    v8::Isolate *cx   = audioCtx->m_JsTcx;
    AudioNode *node = jsNode->getNode();
    v8::Local<v8::Object> obj = JSAudioNodeBuffers::CreateObject(cx, this);

    // Maximum number of buffers (max channels)
    m_Count = node->m_InCount > node->m_OutCount ? node->m_InCount
                                                 : node->m_OutCount;

    // Size of one buffer in bytes
    m_Size = params->m_BufferSize;

    v8::Local<v8::Object> frames = JSUtils::NewArray(cx, 0);

    m_DataArray.set(cx, frames);

    v8::Local<v8::Object> own = JSUtils::NewArray(cx, 0);

    m_OwnArrays.set(cx, own);

    for (unsigned int i = 0; i < m_Count; i++) {
        v8::Local<v8::ArrayBuffer> arrBuff;

        if (!v8::ArrayBuffer::MaybeNew(
                 cx, m_Size,
                 v8::BackingStoreInitializationMode::kZeroInitialized)
                 .ToLocal(&arrBuff)) {
            JSUtils::ReportOutOfMemory(cx);
            m_Stores.clear();
            m_Count = 0;
            break;
        }

        m_Stores.push_back(arrBuff->GetBackingStore());

        v8::Local<v8::Object> arr
            = v8::Float32Array::New(arrBuff, 0, m_Size / sizeof(float));

        JSUtils::DefineElement(cx, frames, i, arr);
        JSUtils::DefineElement(cx, own, i, arr);
    }

    v8::Local<v8::Value> vFrames = frames;
    v8::Local<v8::Value> vSize = v8::Number::New(cx, params->m_FramesPerBuffer);

    JSUtils::DefineProperty(cx, obj, "data", vFrames,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE);
    JSUtils::DefineProperty(cx, obj, "size", vSize,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE);

    /* Until the node shuts down (ShutdownCallback()) */
    this->root();
}

void JSAudioNodeBuffers::load(float **framesData)
{
    for (unsigned int i = 0; i < m_Count; i++) {
        memcpy(m_Stores[i]->Data(), framesData[i], m_Size);
    }

    /*
        A processor that replaced an array of |data|, or changed its length,
        gets the arrays of the node again : the block is in them
    */
    v8::Isolate *cx            = this->getJSContext();
    v8::Local<v8::Context> ctx = cx->GetCurrentContext();
    v8::Local<v8::Object> data = m_DataArray.get(cx);
    v8::Local<v8::Object> own  = m_OwnArrays.get(cx);

    if (data.IsEmpty() || own.IsEmpty()) {
        return;
    }

    if (data->IsArray() && data.As<v8::Array>()->Length() != m_Count) {
        NIDIUM_JS_QUIET(cx, JSUtils::SetProperty(cx, data, "length",
                                                 v8::Number::New(cx, m_Count)));
    }

    for (unsigned int i = 0; i < m_Count; i++) {
        v8::Local<v8::Value> mine, current;

        if (!own->Get(ctx, i).ToLocal(&mine)) {
            continue;
        }

        if (!data->Get(ctx, i).ToLocal(&current)
            || !current->StrictEquals(mine)) {
            JSUtils::DefineElement(cx, data, i, mine);
        }
    }
}

/*
    Returned value could be modified by the GC.
    Make sure we're not calling any GC'able JSAPI function before using the
    returned value
*/
float *JSAudioNodeBuffers::getBuffer(unsigned int idx)
{
    v8::Isolate *cx = this->getJSContext();
    v8::Local<v8::Object> obj = m_DataArray.get(cx);
    v8::Local<v8::Value> val;

    if (obj.IsEmpty() || !NIDIUM_JS_QUIET(cx, JSUtils::GetElement(cx, obj, idx, &val))) {
        return nullptr;
    }
    if (!val->IsObject()) {
        return nullptr;
    }

    v8::Local<v8::Object> arr = JSUtils::ToObjectOrNull(val);
    if (arr.IsEmpty() || !arr->IsFloat32Array()) {
        return nullptr;
    }

    // The array may have been replaced by the user
    if (arr.As<v8::TypedArray>()->Length() * sizeof(float) < m_Size) {
        return nullptr;
    }


    return static_cast<float *>(JSUtils::ViewData(arr));
}
// }}}

// {{{ JSAudioNodeCustomSource
JSPropertySpec *JSAudioNodeCustomSource::ListProperties()
{
    static JSPropertySpec props[]
        = { CLASSMAPPER_PROP_GS(JSAudioNodeCustomSource, position), JS_PS_END };

    return props;
}
JSFunctionSpec *JSAudioNodeCustomSource::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioNodeCustomSource, play, 0),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, pause, 0),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, stop, 0),

            CLASSMAPPER_FN(JSAudioNodeCustomSource, set, 1),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, assignProcessor, 1),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, assignInit, 1),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, assignSetter, 1),
            CLASSMAPPER_FN(JSAudioNodeCustomSource, assignSeek, 1),
            JS_FS_END };

    return funcs;
}

void JSAudioNodeCustomSource::onMessage(
    const Core::SharedMessages::Message &msg)
{
    if (msg.event() == JSAudioNodeThreaded::THREADED_MESSAGE) {
        JSAudioNodeCustomBase::onMessage(msg);
    } else {
        JSAVSourceEventInterface::onMessage(msg);
    }
}

bool JSAudioNodeCustomSource::JSGetter_position(v8::Isolate *cx,
                                                JSRval vp)
{
    vp.setDouble(0);
    return true;
}

bool JSAudioNodeCustomSource::JSSetter_position(v8::Isolate *cx,
                                                v8::Local<v8::Value> vp)
{
    if (vp->IsNumber()) {
        this->getNode<AudioSourceCustom>()->seek(vp.As<v8::Number>()->Value());
    }

    return true;
}

bool JSAudioNodeCustomSource::JS_play(v8::Isolate *cx, JSCallArgs &args)
{
    this->getNode<AudioSourceCustom>()->play();
    return true;
}

bool JSAudioNodeCustomSource::JS_pause(v8::Isolate *cx, JSCallArgs &args)
{
    this->getNode<AudioSourceCustom>()->pause();
    return true;
}

bool JSAudioNodeCustomSource::JS_stop(v8::Isolate *cx, JSCallArgs &args)
{
    this->getNode<AudioSourceCustom>()->stop();
    return true;
}

bool JSAudioNodeCustomSource::JS_assignSeek(v8::Isolate *cx, JSCallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::SEEK_FN);

    if (!fun->set(cx, args[0])) {
        JSUtils::ReportError(cx, "First argument must be a function or null");
        return false;
    }

    AudioSourceCustom *node = this->getNode<AudioSourceCustom>();

    if (args[0]->IsNull()) {
        node->setSeek(nullptr, nullptr);
    } else {
        node->setSeek(JSAudioNodeCustomSource::OnSeek,
                      static_cast<void *>(this));
    }

    return true;
}

void JSAudioNodeCustomSource::OnSeek(AudioSourceCustom *node,
                                     double seekTime,
                                     void *custom)
{
    JS_AUDIO_THREAD_PROLOGUE()

    JSAudioNodeCustomSource *jnode
        = static_cast<JSAudioNodeCustomSource *>(custom);

    jnode->initThreadedNode();

    JSTransferableFunction *t
        = jnode->getFunction(JSAudioNodeCustomBase::SEEK_FN);

    v8::Local<v8::Object> obj = jnode->getThreadedObject();
    v8::Local<v8::Value> rval;

    v8::Local<v8::Value> params[2];
    params[0] = v8::Number::New(cx, seekTime);
    params[1] = global;

    t->call(obj, params, &rval);
}
// }}}

// {{{ JSAudioNodeSource
JSFunctionSpec *JSAudioNodeCustom::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioNodeCustom, set, 1),
            CLASSMAPPER_FN(JSAudioNodeCustom, assignProcessor, 1),
            CLASSMAPPER_FN(JSAudioNodeCustom, assignInit, 1),
            CLASSMAPPER_FN(JSAudioNodeCustom, assignSetter, 1), JS_FS_END };

    return funcs;
}
// }}}

// {{{ JSAudioNodeThreaded
JSFunctionSpec *JSAudioNodeThreaded::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioNodeThreaded, set, 1),
            CLASSMAPPER_FN(JSAudioNodeThreaded, get, 0),
            CLASSMAPPER_FN(JSAudioNodeThreaded, send, 1), JS_FS_END };

    return funcs;
}

JSAudioNodeThreaded::JSAudioNodeThreaded(JSAudioNodeCustomBase *node)
    : m_Node(node)
{
    JS_AUDIO_THREAD_PROLOGUE()

    m_Cx = cx;

    JSAudioNodeThreaded::CreateObject(m_Cx, this);

    v8::Local<v8::Object> hashObj = JSUtils::NewObject(m_Cx);

    /* Traced by this object */
    m_HashObj.set(m_Cx, hashObj);

    // Released by the destructor
    this->root();

    JSTransferableFunction *initFn
        = m_Node->getFunction(JSAudioNodeCustomBase::INIT_FN);

    if (initFn && initFn->isSet()) {
        v8::Local<v8::Value> params[1];
        v8::Local<v8::Object> thisObj = this->getJSObject();

        params[0] = global;

        v8::Local<v8::Value> rval;

        initFn->call(thisObj, params, &rval);

        m_Node->releaseFunction(JSAudioNodeCustomBase::INIT_FN);
    }
}

void JSAudioNodeThreaded::set(v8::Local<v8::Value> val)
{
    if (!val->IsObject()) return;

    v8::Local<v8::Object> global  = m_Cx->GetCurrentContext()->Global();
    v8::Local<v8::Object> thisObj = this->getJSObject();
    v8::Local<v8::Object> props = JSUtils::ToObjectOrNull(val);

    v8::Local<v8::Array> ida;

    if (!JSUtils::OwnKeys(m_Cx, props, &ida)) {
        return;
    }

    for (uint32_t i = 0; i < ida->Length(); i++) {
        // Retrieve the current key & value
        v8::Local<v8::Value> idVal;
        v8::Local<v8::String> idStr;
        if (!JSUtils::GetElement(m_Cx, ida, i, &idVal)
            || (idStr = JSUtils::ToString(m_Cx, idVal)).IsEmpty()) {
            return;
        }
        JSAutoByteString key(m_Cx, idStr);
        v8::Local<v8::Value> val;
        if (!JSUtils::GetProperty(m_Cx, props, key.ptr(), &val)) {
            break;
        }

        // Set the property
        v8::Local<v8::Object> hashObj = m_HashObj.get(m_Cx);
        JSUtils::SetProperty(m_Cx, hashObj, key.ptr(), val);

        // Call the setter callback
        JSTransferableFunction *fun
            = m_Node->getFunction(JSAudioNodeCustomBase::SETTER_FN);
        if (fun->isSet()) {
            v8::Local<v8::Value> rval;
            v8::Local<v8::String> jskey = JSUtils::NewString(m_Cx, key.ptr());
            v8::Local<v8::Value> params[3];

            params[0] = jskey;
            params[1] = val;
            params[2] = global;

            fun->call(thisObj, params, &rval);
        }
    }
}

bool JSAudioNodeThreaded::JS_get(v8::Isolate *cx, JSCallArgs &args)
{
    if (!args[0]->IsString()) {
        JSUtils::ReportError(cx, "First argument must be a string");
        return false;
    }

    v8::Local<v8::Object> obj = m_HashObj.get(cx);
    JSAutoByteString str(cx, args[0].As<v8::String>());
    v8::Local<v8::Value> val;

    if (!JSUtils::GetProperty(cx, obj, str.ptr(), &val)) {
        return false;
    }

    args.rval().set(val);

    return true;
}

bool JSAudioNodeThreaded::JS_set(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> val = setArgsToObject(cx, args);
    if (!val->IsObject()) {
        return false;
    }

    this->set(val);

    return true;
}

bool JSAudioNodeThreaded::JS_send(v8::Isolate *cx, JSCallArgs &args)
{
    JSAudioContext *audioContext = JSAudioContext::GetContext();

    JSTransferable *t
        = new JSTransferable(cx, audioContext->getJSContext(), args[0]);

    m_Node->postMessage(t, JSAudioNodeThreaded::THREADED_MESSAGE);

    return true;
}
// }}}

// {{{ JSAudioNodeAnalyser
float *JSAudioNodeAnalyser::output(v8::Isolate *cx,
                                   JSCallArgs &args,
                                   int *count)
{
    v8::Local<v8::Object> array;

    if (args.get(0)->IsObject()) {
        array = args[0].As<v8::Object>();
    }

    if (array.IsEmpty() || !array->IsFloat32Array()) {
        JSUtils::ReportError(cx, "The first argument must be a Float32Array");
        return nullptr;
    }

    size_t length = array.As<v8::TypedArray>()->Length();

    if (length < 1 || length > AudioNodeAnalyser::kMaxFrames) {
        JSUtils::ReportError(cx, "The array must have from 1 to %d elements",
                           AudioNodeAnalyser::kMaxFrames);
        return nullptr;
    }


    *count = static_cast<int>(length);

    return static_cast<float *>(JSUtils::ViewData(array));
}

bool JSAudioNodeAnalyser::channel(v8::Isolate *cx,
                                  v8::Local<v8::Value> value,
                                  int *channel)
{
    int32_t c = -1;

    if (m_Node == nullptr) {
        JSUtils::ReportError(cx, "The node was released");
        return false;
    }

    if (!value.IsEmpty() && !value->IsUndefined() && !JSUtils::ToInt32(cx, value, &c)) {
        return false;
    }

    if (c < -1 || c >= m_Node->m_InCount) {
        JSUtils::ReportError(cx, "No input %d (the node has %d)", c,
                           m_Node->m_InCount);
        return false;
    }

    *channel = c;

    return true;
}

/* getSamples(out, channel = -1) : the samples heard now, see AudioNodeAnalyser::samples() */
bool JSAudioNodeAnalyser::JS_getSamples(v8::Isolate *cx, JSCallArgs &args)
{
    int count, c;

    if (!this->channel(cx, args.get(1), &c)) {
        return false;
    }

    float *out = this->output(cx, args, &count);

    if (out == nullptr) {
        return false;
    }

    args.rval().setBoolean(
        this->getNode<AudioNodeAnalyser>()->samples(out, count, c));

    return true;
}

/*
    getSpectrum(out, { channel = -1, window = "hann" }) : the magnitudes of the
    bins of the transform of 2 x out.length samples, see
    AudioNodeAnalyser::spectrum()
*/
bool JSAudioNodeAnalyser::JS_getSpectrum(v8::Isolate *cx, JSCallArgs &args)
{
    v8::Local<v8::Value> channel = v8::Undefined(cx);
    bool hann = true;
    int count, c;

    if (args.get(1)->IsObject()) {
        v8::Local<v8::Object> options = args[1].As<v8::Object>();
        v8::Local<v8::Value> window;

        if (!JSUtils::GetProperty(cx, options, "channel", &channel)
            || !JSUtils::GetProperty(cx, options, "window", &window)) {
            return false;
        }

        if (!window->IsUndefined()) {
            v8::Local<v8::String> name = JSUtils::ToString(cx, window);

            if (name.IsEmpty()) {
                return false;
            }

            JSAutoByteString text(cx, name);
            const bool none   = text.ptr() && strcmp(text.ptr(), "none") == 0;
            const bool isHann = text.ptr() && strcmp(text.ptr(), "hann") == 0;

            if (!none && !isHann) {
                JSUtils::ReportError(cx, "The window is \"hann\" or \"none\"");
                return false;
            }

            hann = isHann;
        }
    }

    if (!this->channel(cx, channel, &c)) {
        return false;
    }

    float *out = this->output(cx, args, &count);

    if (out == nullptr) {
        return false;
    }

    if ((count & (count - 1)) != 0
        || count > AudioNodeAnalyser::kMaxFrames / 2) {
        JSUtils::ReportError(
            cx, "The array must have a power of two of elements, %d at most",
            AudioNodeAnalyser::kMaxFrames / 2);
        return false;
    }

    args.rval().setBoolean(
        this->getNode<AudioNodeAnalyser>()->spectrum(out, count, c, hann));

    return true;
}

JSFunctionSpec *JSAudioNodeAnalyser::ListMethods()
{
    static JSFunctionSpec funcs[]
        = { CLASSMAPPER_FN(JSAudioNodeAnalyser, getSamples, 1),
            CLASSMAPPER_FN(JSAudioNodeAnalyser, getSpectrum, 1), JS_FS_END };

    return funcs;
}
// }}}

} // namespace Binding
} // namespace Nidium
