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

#define JS_PROPAGATE_ERROR(cx, ...)       \
    JS_ReportErrorUTF8(cx, __VA_ARGS__);      \
    if (!JSUtils::ReportPendingException(cx)) { \
        JS_ClearPendingException(cx);     \
    }

// {{{ Utilities
JS::Value setArgsToObject(JSContext *cx, JS::CallArgs &args)
{
    if (args.length() == 1) {
        // Object with key/value pairs to set
        if (args[0].isObject()) {
            return args[0];
        } else {
            JS_ReportErrorUTF8(cx, "Invalid argument");
            return JS::NullValue();
        }
    } else {
        // Key & value as argument
        if (!args[0].isString()) {
            JS_ReportErrorUTF8(cx, "First argument must be a string");
            return JS::NullValue();
        }

        JSObjectBuilder o(cx);
        JSAutoByteString name(cx, args[0].toString());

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

bool JSAudioNode::JS__set(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue val(cx, setArgsToObject(cx, args));
    if (!val.isObject()) {
        return false;
    }

    ArgType type;
    void *value;
    int intVal       = 0;
    double doubleVal = 0;
    unsigned long size;

    JS::RootedObject props(cx, val.toObjectOrNull());

    JS::Rooted<JS::IdVector> ida(cx, JS::IdVector(cx));

    JS_Enumerate(cx, props, &ida);

    for (size_t i = 0; i < ida.length(); i++) {
        // Retrieve the current key & value
        JS::RootedId id(cx, ida[i]);
        JS::RootedValue idVal(cx);
        JS::RootedString idStr(cx);
        if (!JS_IdToValue(cx, id, &idVal) || !(idStr = JS::ToString(cx, idVal))) {
            return false;
        }
        JSAutoByteString key(cx, idStr);
        JS::RootedValue val(cx);
        if (!JS_GetPropertyById(cx, props, id, &val)) {
            break;
        }

        // Convert the value to the appropriate native type
        if (val.isInt32()) {
            type   = AV::INT;
            size   = sizeof(int);
            intVal = (int)val.toInt32();
            value = &intVal;
        } else if (val.isDouble()) {
            type      = AV::DOUBLE;
            size      = sizeof(double);
            doubleVal = val.toNumber();
            value     = &doubleVal;
        } else {
            JS_ReportErrorUTF8(cx, "Unsuported value for property %s\n", key.ptr());
            return false;
        }

        // And set the value on the node
        if (!m_Node->set(key.ptr(), type, value, size)) {
            JS_ReportErrorUTF8(cx, "Unknown argument name %s\n", key.ptr());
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
        JSContext *cx = t->getJSContext();
        JS::RootedValue val(cx, t->get());
        JS::RootedValue ev(cx);

        JS::RootedObject evObj(cx, JSEvents::CreateEventObject(cx));
        JSObjectBuilder evBuilder(cx, evObj);

        evBuilder.set("data", val);

        ev = evBuilder.jsval();

        this->fireJSEvent("message", &ev);

        delete t;
    }
}

bool JSAudioNodeCustomBase::JS__set(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue val(cx, setArgsToObject(cx, args));
    if (!val.isObject()) {
        return false;
    }

    JSTransferable *transferable
        = new JSTransferable(cx, this->getAudioContext()->m_JsTcx, val);

    transferable->setPrivate(this);

    m_Node->callback(JSAudioNodeCustomBase::OnSet, transferable);

    return true;
}

bool JSAudioNodeCustomBase::JS__assignProcessor(JSContext *cx,
                                                JS::CallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::PROCESS_FN);

    if (!fun->set(cx, args[0])) {
        JS_ReportErrorUTF8(cx, "First argument must be a function or null");
        return false;
    }

    AudioNodeCustom *node = this->getNode<AudioNodeCustom>();

    if (args[0].isNull()) {
        node->setProcessor(nullptr, nullptr);
    } else {
        node->setProcessor(JSAudioNodeCustomBase::Processor,
                           static_cast<void *>(this));
    }

    return true;
}

bool JSAudioNodeCustomBase::JS__assignInit(JSContext *cx, JS::CallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::INIT_FN);

    if (!fun->set(cx, args[0])) {
        JS_ReportErrorUTF8(cx, "First argument must be a function or null");
        return false;
    }

    m_Node->callback(JSAudioNodeCustomBase::OnAssignInit, this);

    return true;
}

bool JSAudioNodeCustomBase::JS__assignSetter(JSContext *cx, JS::CallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::SETTER_FN);

    if (!fun->set(cx, args[0])) {
        JS_ReportErrorUTF8(cx, "First argument must be a function or null");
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

    // XXX : We should re-use the same JSObject each time
    JSAudioNodeBuffers *buffers
        = new JSAudioNodeBuffers(audioContext, ev->data, jsNode,
                                 audioContext->m_Audio->m_OutputParameters);

    JS::RootedObject obj(cx, buffers->getJSObject());
    JS::RootedObject threadedNodeObj(cx, jsNode->m_ThreadedNode->getJSObject());
    JS::RootedValue rval(cx);
    JS::RootedValueArray<2> params(cx);
    params[0].setObjectOrNull(obj);
    params[1].setObjectOrNull(audioContext->m_JsGlobalObj);

    fn->call(threadedNodeObj, params, &rval);

    for (unsigned int i = 0; i < buffers->getCount(); i++) {
        JS::RootedValue val(cx);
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

    JS::RootedValue val(cx, t->get());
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


JSObject *JSAudioNodeCustomBase::getThreadedObject()
{
    return m_ThreadedNode->getJSObject();
}
// }}}

// {{{ JSAudioNodeBuffers
JSAudioNodeBuffers::JSAudioNodeBuffers(JSAudioContext *audioCtx,
                                       float **framesData,
                                       JSAudioNodeCustomBase *jsNode,
                                       AudioParameters *params)
{
    JSContext *cx   = audioCtx->m_JsTcx;
    AudioNode *node = jsNode->getNode();
    JS::RootedObject obj(cx, JSAudioNodeBuffers::CreateObject(cx, this));

    // Maximum number of buffers (max channels)
    m_Count = node->m_InCount > node->m_OutCount ? node->m_InCount
                                                 : node->m_OutCount;

    // Size of one buffer in bytes
    m_Size = params->m_BufferSize;

    JS::RootedObject frames(cx, JS::NewArrayObject(cx, 0));

    m_DataArray = frames;

    for (unsigned int i = 0; i < m_Count; i++) {
        // TODO : Avoid memcpy (custom allocator for AudioNode?)
        JS::RootedObject arrBuff(cx,
            JSUtils::NewArrayBufferWithCopiedContents(cx, m_Size, framesData[i]));

        JS::RootedObject arr(cx,
                             JS_NewFloat32ArrayWithBuffer(cx, arrBuff, 0, -1));

        JS_DefineElement(cx, frames, i, arr, JSPROP_ENUMERATE | JSPROP_PERMANENT);
    }

    JS::RootedObject global(cx, JS::CurrentGlobalOrNull(cx));
    JS::RootedValue vFrames(cx, JS::ObjectValue(*frames));
    JS::RootedValue vSize(cx, JS::DoubleValue(params->m_FramesPerBuffer));

    JS_DefineProperty(cx, obj, "data", vFrames,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE);
    JS_DefineProperty(cx, obj, "size", vSize,
                      JSPROP_PERMANENT | JSPROP_ENUMERATE);
}

/*
    Returned value could be modified by the GC.
    Make sure we're not calling any GC'able JSAPI function before using the
    returned value
*/
float *JSAudioNodeBuffers::getBuffer(unsigned int idx)
{
    JSContext *cx = this->getJSContext();
    JS::RootedObject obj(cx, m_DataArray);
    JS::RootedValue val(cx);

    if (!JS_GetElement(cx, obj, idx, &val)) {
        JS_ClearPendingException(cx);
        return nullptr;
    }
    if (!val.isObject()) {
        return nullptr;
    }

    JS::RootedObject arr(cx, val.toObjectOrNull());
    if (!arr.get() || !JS_IsFloat32Array(arr)) {
        return nullptr;
    }

    // The array may have been replaced by the user
    if (JS_GetTypedArrayLength(arr) * sizeof(float) < m_Size) {
        return nullptr;
    }

    bool shared;
    JS::AutoCheckCannotGC nogc;

    return JS_GetFloat32ArrayData(arr, &shared, nogc);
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

bool JSAudioNodeCustomSource::JSGetter_position(JSContext *cx,
                                                JS::MutableHandleValue vp)
{
    vp.setDouble(0);
    return true;
}

bool JSAudioNodeCustomSource::JSSetter_position(JSContext *cx,
                                                JS::MutableHandleValue vp)
{
    if (vp.isNumber()) {
        this->getNode<AudioSourceCustom>()->seek(vp.toNumber());
    }

    return true;
}

bool JSAudioNodeCustomSource::JS_play(JSContext *cx, JS::CallArgs &args)
{
    this->getNode<AudioSourceCustom>()->play();
    return true;
}

bool JSAudioNodeCustomSource::JS_pause(JSContext *cx, JS::CallArgs &args)
{
    this->getNode<AudioSourceCustom>()->pause();
    return true;
}

bool JSAudioNodeCustomSource::JS_stop(JSContext *cx, JS::CallArgs &args)
{
    this->getNode<AudioSourceCustom>()->stop();
    return true;
}

bool JSAudioNodeCustomSource::JS_assignSeek(JSContext *cx, JS::CallArgs &args)
{
    JSTransferableFunction *fun
        = this->getFunction(JSAudioNodeCustomBase::SEEK_FN);

    if (!fun->set(cx, args[0])) {
        JS_ReportErrorUTF8(cx, "First argument must be a function or null");
        return false;
    }

    AudioSourceCustom *node = this->getNode<AudioSourceCustom>();

    if (args[0].isNull()) {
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

    JS::RootedObject obj(cx, jnode->getThreadedObject());
    JS::RootedValue rval(cx);

    JS::RootedValueArray<2> params(cx);
    params[0].setDouble(seekTime);
    params[1].setObjectOrNull(global);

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

    JS::RootedObject hashObj(m_Cx, JS_NewPlainObject(m_Cx));

    m_HashObj = hashObj;

    // Root |m_HashObj| on this object
    JSUtils::SetSlot(this->getJSObject(), 0, JS::ObjectValue(*hashObj));
    // Released by the destructor
    this->root();

    JSTransferableFunction *initFn
        = m_Node->getFunction(JSAudioNodeCustomBase::INIT_FN);

    if (initFn && initFn->isSet()) {
        JS::RootedValueArray<1> params(m_Cx);
        JS::RootedObject thisObj(m_Cx, this->getJSObject());

        params[0].setObjectOrNull(global);

        JS::RootedValue rval(m_Cx);

        initFn->call(thisObj, params, &rval);

        m_Node->releaseFunction(JSAudioNodeCustomBase::INIT_FN);
    }
}

void JSAudioNodeThreaded::set(JS::HandleValue val)
{
    if (!val.isObject()) return;

    JS::RootedObject global(m_Cx, JSAudioContext::GetContext()->m_JsGlobalObj);
    JS::RootedObject thisObj(m_Cx, this->getJSObject());
    JS::RootedObject props(m_Cx, val.toObjectOrNull());

    JS::Rooted<JS::IdVector> ida(m_Cx, JS::IdVector(m_Cx));

    JS_Enumerate(m_Cx, props, &ida);

    for (size_t i = 0; i < ida.length(); i++) {
        // Retrieve the current key & value
        JS::RootedId id(m_Cx, ida[i]);
        JS::RootedValue idVal(m_Cx);
        JS::RootedString idStr(m_Cx);
        if (!JS_IdToValue(m_Cx, id, &idVal) || !(idStr = JS::ToString(m_Cx, idVal))) {
            return;
        }
        JSAutoByteString key(m_Cx, idStr);
        JS::RootedValue val(m_Cx);
        if (!JS_GetPropertyById(m_Cx, props, id, &val)) {
            break;
        }

        // Set the property
        JS::RootedObject hashObj(m_Cx, m_HashObj);
        JS_SetProperty(m_Cx, hashObj, key.ptr(), val);

        // Call the setter callback
        JSTransferableFunction *fun
            = m_Node->getFunction(JSAudioNodeCustomBase::SETTER_FN);
        if (fun->isSet()) {
            JS::RootedValue rval(m_Cx);
            JS::RootedString jskey(m_Cx, JSUtils::NewString(m_Cx, key.ptr()));
            JS::RootedValueArray<3> params(m_Cx);

            params[0].setString(jskey);
            params[1].set(val);
            params[2].setObjectOrNull(global);

            fun->call(thisObj, params, &rval);
        }
    }
}

bool JSAudioNodeThreaded::JS_get(JSContext *cx, JS::CallArgs &args)
{
    if (!args[0].isString()) {
        JS_ReportErrorUTF8(cx, "First argument must be a string");
        return false;
    }

    JS::RootedObject obj(cx, m_HashObj.get());
    JSAutoByteString str(cx, args[0].toString());
    JS::RootedValue val(cx);

    if (!JS_GetProperty(cx, obj, str.ptr(), &val)) {
        return false;
    }

    args.rval().set(val);

    return true;
}

bool JSAudioNodeThreaded::JS_set(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue val(cx, setArgsToObject(cx, args));
    if (!val.isObject()) {
        return false;
    }

    this->set(val);

    return true;
}

bool JSAudioNodeThreaded::JS_send(JSContext *cx, JS::CallArgs &args)
{
    JSAudioContext *audioContext = JSAudioContext::GetContext();

    JSTransferable *t
        = new JSTransferable(cx, audioContext->getJSContext(), args[0]);

    m_Node->postMessage(t, JSAudioNodeThreaded::THREADED_MESSAGE);

    return true;
}
// }}}

// {{{ JSAudioNodeAnalyser
float *JSAudioNodeAnalyser::output(JSContext *cx,
                                   JS::CallArgs &args,
                                   int *count)
{
    JS::RootedObject array(cx, args.get(0).isObject() ? &args[0].toObject()
                                                      : nullptr);

    if (!array || !JS_IsFloat32Array(array)) {
        JS_ReportErrorUTF8(cx, "The first argument must be a Float32Array");
        return nullptr;
    }

    size_t length = JS_GetTypedArrayLength(array);

    if (length < 1 || length > AudioNodeAnalyser::kMaxFrames) {
        JS_ReportErrorUTF8(cx, "The array must have from 1 to %d elements",
                           AudioNodeAnalyser::kMaxFrames);
        return nullptr;
    }

    bool shared;
    JS::AutoCheckCannotGC nogc;

    *count = static_cast<int>(length);

    return JS_GetFloat32ArrayData(array, &shared, nogc);
}

bool JSAudioNodeAnalyser::channel(JSContext *cx,
                                  JS::HandleValue value,
                                  int *channel)
{
    int32_t c = -1;

    if (m_Node == nullptr) {
        JS_ReportErrorUTF8(cx, "The node was released");
        return false;
    }

    if (!value.isUndefined() && !JS::ToInt32(cx, value, &c)) {
        return false;
    }

    if (c < -1 || c >= m_Node->m_InCount) {
        JS_ReportErrorUTF8(cx, "No input %d (the node has %d)", c,
                           m_Node->m_InCount);
        return false;
    }

    *channel = c;

    return true;
}

/* getSamples(out, channel = -1) : the samples heard now, see AudioNodeAnalyser::samples() */
bool JSAudioNodeAnalyser::JS_getSamples(JSContext *cx, JS::CallArgs &args)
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
bool JSAudioNodeAnalyser::JS_getSpectrum(JSContext *cx, JS::CallArgs &args)
{
    JS::RootedValue channel(cx);
    bool hann = true;
    int count, c;

    if (args.get(1).isObject()) {
        JS::RootedObject options(cx, &args[1].toObject());
        JS::RootedValue window(cx);

        if (!JS_GetProperty(cx, options, "channel", &channel)
            || !JS_GetProperty(cx, options, "window", &window)) {
            return false;
        }

        if (!window.isUndefined()) {
            JS::RootedString name(cx, JS::ToString(cx, window));
            bool none = false, isHann = false;

            if (!name || !JS_StringEqualsLiteral(cx, name, "none", &none)
                || !JS_StringEqualsLiteral(cx, name, "hann", &isHann)) {
                return false;
            }

            if (!none && !isHann) {
                JS_ReportErrorUTF8(cx, "The window is \"hann\" or \"none\"");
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
        JS_ReportErrorUTF8(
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
