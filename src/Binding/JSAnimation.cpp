/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSAnimation.h"

#include <cmath>

using namespace Nidium::Graphics;

namespace Nidium {
namespace Binding {

static bool ToEasing(v8::Isolate *cx, v8::Local<v8::Value> value, Easing *out)
{
    size_t length = 0;

    if (const float *table = JSUtils::TypedArrayData<float>(value, &length); table && length >= 2) {
        *out = Easing(std::vector<float>(table, table + length));
        return true;
    }

    const double *v = JSUtils::TypedArrayData<double>(value, &length);

    if (!v || length != 6 || !(v[0] >= 0 && v[0] < Easing::kKinds) || v[0] == Easing::kTable
        || !(v[1] >= Easing::kIn && v[1] <= Easing::kInOut)) {
        return JSUtils::ReportError(cx, "Animate: not an easing");
    }

    *out = Easing(static_cast<Easing::Kind>(v[0]), static_cast<Easing::Mode>(v[1]), v[2], v[3], v[4], v[5]);

    return true;
}

JSAnimation *JSAnimation::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    Easing easing;

    if (!ToEasing(cx, args.get(0), &easing)) {
        return nullptr;
    }

    JSAnimation *animation = new JSAnimation();

    animation->setEasing(std::move(easing));
    animation->m_FrameCallback = args.get(1);
    animation->m_OverCallback  = args.get(2);

    return animation;
}

void JSAnimation::jsTrace(JSTracer *trc)
{
    m_FrameCallback.trace(trc);
    m_OverCallback.trace(trc);
}

void JSAnimation::call(JSHeap<v8::Value> &callback, JSCallValues args)
{
    v8::Isolate *cx = v8::Isolate::GetCurrent();
    /* It keeps the object too, whatever the callback does */
    v8::HandleScope scope(cx);
    v8::Local<v8::Object> self       = m_Instance;
    v8::Local<v8::Value> function    = callback;
    v8::Local<v8::Value> rval;

    if (self.IsEmpty() || !JSUtils::IsCallable(function)) {
        return;
    }

    JSUtils::CallFunctionValue(cx, self, function, args, &rval);
}

void JSAnimation::onFrame()
{
    if (m_More) {
        this->call(m_FrameCallback, {});
    }
}

void JSAnimation::onOver(bool finished)
{
    v8::Isolate *cx = v8::Isolate::GetCurrent();
    v8::HandleScope scope(cx);
    /* No collection takes it before its callback ran */
    v8::Local<v8::Object> self   = m_Instance;
    v8::Local<v8::Value> args[1] = { v8::Boolean::New(cx, finished) };

    this->unroot();
    this->call(m_OverCallback, args);
}

bool JSAnimation::JS_beginBlock(v8::Isolate *cx, JSCallArgs &args)
{
    this->beginBlock();

    return true;
}

bool JSAnimation::JS_endBlock(v8::Isolate *cx, JSCallArgs &args)
{
    this->endBlock();

    return true;
}

bool JSAnimation::JS_start(v8::Isolate *cx, JSCallArgs &args)
{
    Options options;

    if (!JSUtils::ToNumber(cx, args.get(0), &options.duration) || !JSUtils::ToNumber(cx, args.get(1), &options.delay)
        || !JSUtils::ToNumber(cx, args.get(2), &options.loops) || !JSUtils::ToNumber(cx, args.get(4), &options.speed)) {
        return false;
    }

    options.reverse = args.get(3)->BooleanValue(cx);
    m_More          = args.get(5)->BooleanValue(cx);

    /* It plays whether or not somebody has it */
    this->root();
    this->start(options);

    return true;
}

bool JSAnimation::JS_pause(v8::Isolate *cx, JSCallArgs &args)
{
    if (this->isPlaying()) {
        this->pause();
        this->unroot();
    }

    return true;
}

bool JSAnimation::JS_resume(v8::Isolate *cx, JSCallArgs &args)
{
    this->resume();

    if (this->isPlaying()) {
        this->root();
    }

    return true;
}

bool JSAnimation::JS_stop(v8::Isolate *cx, JSCallArgs &args)
{
    this->stop();

    return true;
}

bool JSAnimation::JS_finish(v8::Isolate *cx, JSCallArgs &args)
{
    this->finish();

    return true;
}

bool JSAnimation::JS_progress(v8::Isolate *cx, JSCallArgs &args)
{
    double velocity = 0;

    if (args.length() > 0 && !JSUtils::ToNumber(cx, args[0], &velocity)) {
        return false;
    }

    args.rval().setNumber(this->progress(this->elapsed(), velocity));

    return true;
}

bool JSAnimation::JSStatic_ease(v8::Isolate *cx, JSCallArgs &args)
{
    Easing easing;
    double time;

    if (!ToEasing(cx, args.get(0), &easing) || !JSUtils::ToNumber(cx, args.get(1), &time)) {
        return false;
    }

    args.rval().setNumber(easing.at(time));

    return true;
}

bool JSAnimation::JSStatic_springDuration(v8::Isolate *cx, JSCallArgs &args)
{
    Easing easing;
    double velocity = 0;

    if (!ToEasing(cx, args.get(0), &easing) || (args.length() > 1 && !JSUtils::ToNumber(cx, args[1], &velocity))) {
        return false;
    }

    args.rval().setNumber(easing.duration(velocity));

    return true;
}

/* spring(easing, seconds, velocity) : where it is, from 0 to 1 */
bool JSAnimation::JSStatic_spring(v8::Isolate *cx, JSCallArgs &args)
{
    Easing easing;
    double seconds, velocity;

    if (!ToEasing(cx, args.get(0), &easing) || !JSUtils::ToNumber(cx, args.get(1), &seconds)
        || !JSUtils::ToNumber(cx, args.get(2), &velocity)) {
        return false;
    }

    args.rval().setNumber(easing.spring(seconds, velocity));

    return true;
}

bool JSAnimation::JSGetter_playing(v8::Isolate *cx, JSRval vp)
{
    vp.setBoolean(this->isPlaying());

    return true;
}

bool JSAnimation::JSGetter_elapsed(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(this->elapsed());

    return true;
}

bool JSAnimation::JSGetter_duration(v8::Isolate *cx, JSRval vp)
{
    vp.setNumber(Animation::duration());

    return true;
}

JSFunctionSpec *JSAnimation::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSAnimation, beginBlock, 0),
        CLASSMAPPER_FN(JSAnimation, endBlock, 0),
        CLASSMAPPER_FN(JSAnimation, start, 6),
        CLASSMAPPER_FN(JSAnimation, pause, 0),
        CLASSMAPPER_FN(JSAnimation, resume, 0),
        CLASSMAPPER_FN(JSAnimation, stop, 0),
        CLASSMAPPER_FN(JSAnimation, finish, 0),
        CLASSMAPPER_FN(JSAnimation, progress, 0),
        JS_FS_END
    };

    return funcs;
}

JSFunctionSpec *JSAnimation::ListStaticMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN_STATIC(JSAnimation, ease, 2),
        CLASSMAPPER_FN_STATIC(JSAnimation, springDuration, 2),
        CLASSMAPPER_FN_STATIC(JSAnimation, spring, 3),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSAnimation::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_G(JSAnimation, playing),
        CLASSMAPPER_PROP_G(JSAnimation, elapsed),
        CLASSMAPPER_PROP_G(JSAnimation, duration),
        JS_PS_END
    };

    return props;
}

void JSAnimation::RegisterObject(v8::Isolate *cx)
{
    /* animate.js takes it out of the global object */
    JSAnimation::ExposeClass<3>(cx, "__Animation");
}

} // namespace Binding
} // namespace Nidium
