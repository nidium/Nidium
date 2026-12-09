/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsapi_h__
#define binding_jsapi_h__

/*
    All the headers of SpiderMonkey needed by Nidium, plus some glue.
    This file should be included instead of <jsapi.h>.
*/
#include <string.h>

#include <jsapi.h>
#include <jsfriendapi.h>

#include <js/Array.h>
#include <js/ArrayBuffer.h>
#include <js/CallAndConstruct.h>
#include <js/CallArgs.h>
#include <js/CharacterEncoding.h>
#include <js/CompilationAndEvaluation.h>
#include <js/CompileOptions.h>
#include <js/Context.h>
#include <js/ContextOptions.h>
#include <js/Conversions.h>
#include <js/Debug.h>
#include <js/EnvironmentChain.h>
#include <js/ErrorReport.h>
#include <js/Exception.h>
#include <js/GCAPI.h>
#include <js/GCVector.h>
#include <js/GlobalObject.h>
#include <js/Id.h>
#include <js/Initialization.h>
#include <js/Interrupt.h>
#include <js/JSON.h>
#include <js/MemoryFunctions.h>
#include <js/NativeStackLimits.h>
#include <js/Object.h>
#include <js/Promise.h>
#include <js/PropertyAndElement.h>
#include <js/PropertyDescriptor.h>
#include <js/PropertySpec.h>
#include <js/Realm.h>
#include <js/RealmOptions.h>
#include <js/RootingAPI.h>
#include <js/SourceText.h>
#include <js/String.h>
#include <js/StructuredClone.h>
#include <js/TracingAPI.h>
#include <js/Value.h>
#include <js/ValueArray.h>
#include <js/Warnings.h>
#include <js/Wrapper.h>
#include <js/experimental/CTypes.h>
#include <js/experimental/TypedData.h>
#include <js/MapAndSet.h>
#include <js/Modules.h>

/*
    JSObject don't have a private pointer anymore. The first reserved slot is
    used instead, see JSUtils::GetPrivate(). The slots available through
    JSUtils::GetSlot() & JSUtils::SetSlot() are the following ones.
*/
#define NIDIUM_JSCLASS_PRIVATE_SLOT 0
#define NIDIUM_JSCLASS_HAS_SLOTS(n) JSCLASS_HAS_RESERVED_SLOTS((n) + 1)
#define NIDIUM_JSCLASS_HAS_PRIVATE NIDIUM_JSCLASS_HAS_SLOTS(0)

/*
    Hold a char * version of a JSString, in UTF-8 unless encodeLatin1() is used :
    one byte per character (binary strings), what is outside of latin1 is lost.
*/
class JSAutoByteString
{
public:
    JSAutoByteString() {}

    JSAutoByteString(JSContext *cx, JSString *str)
    {
        JS::RootedString rooted(cx, str);
        if (rooted) {
            this->encodeUtf8(cx, rooted);
        }
    }

    char *encodeLatin1(JSContext *cx, JSString *str)
    {
        JS::RootedString rooted(cx, str);
        m_Bytes  = rooted ? JS_EncodeStringToLatin1(cx, rooted) : nullptr;
        m_Length = m_Bytes ? JS::GetStringLength(rooted) : 0;

        return m_Bytes.get();
    }

    char *encodeUtf8(JSContext *cx, JS::HandleString str)
    {
        m_Bytes  = JS_EncodeStringToUTF8(cx, str);
        m_Length = 0;

        if (m_Bytes) {
            // Not strlen() : the string can contain null characters
            JSLinearString *linear = JS_EnsureLinearString(cx, str);
            m_Length = linear ? JS::GetDeflatedUTF8StringLength(linear) : 0;
        }

        return m_Bytes.get();
    }

    char *ptr() const
    {
        return m_Bytes.get();
    }

    size_t length() const
    {
        return m_Length;
    }

    bool operator!() const
    {
        return !m_Bytes;
    }

private:
    JSAutoByteString(const JSAutoByteString &) = delete;
    JSAutoByteString &operator=(const JSAutoByteString &) = delete;

    JS::UniqueChars m_Bytes;
    size_t m_Length = 0;
};

#endif
