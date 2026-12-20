/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsimage_h__
#define binding_jsimage_h__

#include "Core/Messages.h"
#include "IO/Stream.h"
#include "Binding/ClassMapperWithEvents.h"
#include <v8-external-memory-accounter.h>

using Nidium::Core::Path;

namespace Nidium {
namespace Graphics {
    class Image;
}
namespace Binding {

class JSImage : public ClassMapperWithEvents<JSImage>, public Core::Messages
{
public:
    JSImage();
    virtual ~JSImage();
    static JSPropertySpec *ListProperties();
    static JSImage *Constructor(v8::Isolate *cx, JSCallArgs &args,
        v8::Local<v8::Object> obj);

    static Graphics::Image *JSObjectToImage(v8::Local<v8::Object> obj);
    static void RegisterObject(v8::Isolate *cx);
    static bool JSObjectIs(v8::Isolate *cx, v8::Local<v8::Object> obj);
    static v8::Local<v8::Object> BuildImageObject(v8::Isolate *cx,
                                      Graphics::Image *image,
                                      const char name[] = NULL);

    void onMessage(const Core::SharedMessages::Message &msg);
    void onMessageLost(const Core::SharedMessages::Message &msg);

    Graphics::Image *getImage() const {
        return m_Image;
    }

protected:
    NIDIUM_DECL_JSGETTERSETTER(src);
    NIDIUM_DECL_JSGETTER(width);
    NIDIUM_DECL_JSGETTER(height);
private:
    bool setupWithBuffer(buffer *buf);
    void cancelLoad();
    void endStream();

    Graphics::Image *m_Image;
    /* What m_Image takes, told to V8 (countPixels()) */
    v8::ExternalMemoryAccounter m_PixelMemory;
    size_t m_PixelBytes = 0;
    void countPixels();
    IO::Stream *m_Stream;
    Path *m_Path;
    /* The messages with the bytes of an image (src = buffer) that are on their way */
    uint32_t m_EncodedPending = 0;
};

} // namespace Binding
} // namespace Nidium

#endif
