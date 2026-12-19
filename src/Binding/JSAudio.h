/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsaudio_h__
#define binding_jsaudio_h__

#include "AV/Audio.h"
#include "Core/TaskManager.h"
#include "Binding/JSAudioContext.h"

using namespace Nidium::AV;

namespace Nidium {
namespace Binding {

class JSAudio : public ClassMapper<JSAudio>, public Core::Managed
{
public:
    ~JSAudio();

    void onMessage(const Core::SharedMessages::Message &msg) override;
    void onMessageLost(const Core::SharedMessages::Message &msg) override;

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();
    static void RegisterObject(v8::Isolate *cx);
    static void RegisterAllObjects(v8::Isolate *cx);

protected:
    NIDIUM_DECL_JSCALL(getContext);
    NIDIUM_DECL_JSCALL(getInputs);
    NIDIUM_DECL_JSCALL(getOutputs);
    NIDIUM_DECL_JSCALL(openInput);
    NIDIUM_DECL_JSGETTERSETTER(sessionType);

private:
    /* The devices that were asked for, and the promise of them */
    struct DeviceList;

    bool listDevices(v8::Isolate *cx, JSCallArgs &args, bool input);
};

} // namespace Binding
} // namespace Nidium


#endif
