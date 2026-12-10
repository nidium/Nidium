/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/JSWeb.h"

#include <string>

#include <ada.h>
#include <js/experimental/TypedData.h>

#include "Binding/JSUtils.h"
#include "Binding/JSWebScript.h"

namespace Nidium {
namespace Binding {

// {{{ Strings
/*
    The UTF-8 form of a string of JS, a lone surrogate becoming U+FFFD
    (what the specifications call a USVString)
*/
static void AppendUTF8(std::string &out, uint32_t cp)
{
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

/* The code point at |*index| of the string, which is moved after it */
static uint32_t NextCodePoint(JSLinearString *str, size_t len, size_t *index)
{
    char16_t c = JS::GetLinearStringCharAt(str, (*index)++);

    if (c >= 0xD800 && c <= 0xDBFF && *index < len) {
        char16_t low = JS::GetLinearStringCharAt(str, *index);

        if (low >= 0xDC00 && low <= 0xDFFF) {
            (*index)++;
            return 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
        }
    }

    return (c >= 0xD800 && c <= 0xDFFF) ? 0xFFFD : c;
}

static bool ToUTF8(JSContext *cx, JS::HandleValue value, std::string *out)
{
    JS::RootedString str(cx, JS::ToString(cx, value));

    if (!str) {
        return false;
    }

    JS::Rooted<JSLinearString *> linear(cx, JS_EnsureLinearString(cx, str));

    if (!linear) {
        return false;
    }

    size_t len = JS::GetLinearStringLength(linear);

    out->clear();
    out->reserve(len);

    for (size_t i = 0; i < len;) {
        AppendUTF8(*out, NextCodePoint(linear, len, &i));
    }

    return true;
}

static JSString *FromUTF8(JSContext *cx, std::string_view str)
{
    return JS_NewStringCopyUTF8N(cx, JS::UTF8Chars(str.data(), str.size()));
}
// }}}

// {{{ URL
/* Order of the components in the array given to the script */
enum {
    kURL_Href, kURL_Origin, kURL_Protocol, kURL_Username, kURL_Password,
    kURL_Host, kURL_Hostname, kURL_Port, kURL_Pathname, kURL_Search, kURL_Hash,
    kURL_Count
};

static bool URLComponents(JSContext *cx, const ada::url_aggregator &url,
                          JS::MutableHandleValue out)
{
    std::string origin = url.get_origin();
    std::string_view parts[kURL_Count] = {
        url.get_href(), origin, url.get_protocol(), url.get_username(),
        url.get_password(), url.get_host(), url.get_hostname(), url.get_port(),
        url.get_pathname(), url.get_search(), url.get_hash()
    };

    JS::RootedValueVector values(cx);

    for (std::string_view part : parts) {
        JSString *str = FromUTF8(cx, part);

        if (!str || !values.append(JS::StringValue(str))) {
            return false;
        }
    }

    JSObject *array = JS::NewArrayObject(cx, values);

    if (!array) {
        return false;
    }

    out.setObject(*array);

    return true;
}

/* parse(url, base) : the components of the URL, null when it's invalid */
static bool URL_parse(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    std::string input, base;

    if (!ToUTF8(cx, args.get(0), &input)) {
        return false;
    }

    args.rval().setNull();

    if (!args.get(1).isUndefined()) {
        if (!ToUTF8(cx, args[1], &base)) {
            return false;
        }

        auto baseURL = ada::parse<ada::url_aggregator>(base);

        if (!baseURL) {
            return true;
        }

        auto url = ada::parse<ada::url_aggregator>(input, &baseURL.value());

        return url ? URLComponents(cx, url.value(), args.rval()) : true;
    }

    auto url = ada::parse<ada::url_aggregator>(input);

    return url ? URLComponents(cx, url.value(), args.rval()) : true;
}

/*
    set(href, component, value) : the components of the URL once the setter
    of the component was given the value. null when the URL becomes invalid
    (href only : the other setters leave it as it is).
*/
static bool URL_set(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    std::string href, value;
    int32_t component = 0;

    if (!ToUTF8(cx, args.get(0), &href) || !JS::ToInt32(cx, args.get(1), &component)
        || !ToUTF8(cx, args.get(2), &value)) {
        return false;
    }

    args.rval().setNull();

    auto url = ada::parse<ada::url_aggregator>(href);

    if (!url) {
        return true;
    }

    switch (component) {
        case kURL_Href:
            if (!url->set_href(value)) {
                return true;
            }
            break;
        case kURL_Protocol: url->set_protocol(value); break;
        case kURL_Username: url->set_username(value); break;
        case kURL_Password: url->set_password(value); break;
        case kURL_Host:     url->set_host(value); break;
        case kURL_Hostname: url->set_hostname(value); break;
        case kURL_Port:     url->set_port(value); break;
        case kURL_Pathname: url->set_pathname(value); break;
        case kURL_Search:   url->set_search(value); break;
        case kURL_Hash:     url->set_hash(value); break;
        default: break;
    }

    return URLComponents(cx, url.value(), args.rval());
}
// }}}

// {{{ UTF-8
/* The bytes of an ArrayBuffer or of a view. False if |value| is neither */
static bool BytesOf(JS::HandleValue value, JS::AutoCheckCannotGC &nogc,
                    uint8_t **data, size_t *len)
{
    *data = nullptr;
    *len  = 0;

    if (!value.isObject()) {
        return false;
    }

    JSObject *obj = &value.toObject();
    bool shared   = false;

    if (JS_IsArrayBufferViewObject(obj)) {
        *data = static_cast<uint8_t *>(JS_GetArrayBufferViewData(obj, &shared, nogc));
        *len  = JS_GetArrayBufferViewByteLength(obj);
        return true;
    }

    if (JS::IsArrayBufferObject(obj)) {
        *data = JS::GetArrayBufferData(obj, &shared, nogc);
        *len  = JS::GetArrayBufferByteLength(obj);
        return true;
    }

    return false;
}

/* encode(string) : its UTF-8 form, in a Uint8Array */
static bool Text_encode(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    std::string utf8;

    if (!ToUTF8(cx, args.get(0), &utf8)) {
        return false;
    }

    JS::RootedObject array(cx, JS_NewUint8Array(cx, utf8.size()));

    if (!array) {
        return false;
    }

    if (!utf8.empty()) {
        JS::AutoCheckCannotGC nogc;
        bool shared;

        memcpy(JS_GetArrayBufferViewData(array, &shared, nogc), utf8.data(), utf8.size());
    }

    args.rval().setObject(*array);

    return true;
}

/*
    encodeInto(string, Uint8Array) : [read, written], the code units of the
    string that fit in the array (a character is never cut) and their bytes
*/
static bool Text_encodeInto(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    JS::RootedString str(cx, JS::ToString(cx, args.get(0)));

    if (!str) {
        return false;
    }

    JS::Rooted<JSLinearString *> linear(cx, JS_EnsureLinearString(cx, str));

    if (!linear) {
        return false;
    }

    size_t len = JS::GetLinearStringLength(linear), read = 0, written = 0;
    bool valid = false;

    {
        /* Nothing may allocate in the engine while the bytes are held */
        JS::AutoCheckCannotGC nogc;
        uint8_t *data;
        size_t capacity;
        std::string one;

        valid = BytesOf(args.get(1), nogc, &data, &capacity);

        while (valid && read < len) {
            size_t next = read;

            one.clear();
            AppendUTF8(one, NextCodePoint(linear, len, &next));

            if (written + one.size() > capacity) {
                break;
            }

            memcpy(data + written, one.data(), one.size());
            written += one.size();
            read = next;
        }
    }

    if (!valid) {
        return JSUtils::ThrowTypeError(cx,
            "TextEncoder.encodeInto : the destination is not a Uint8Array");
    }

    JS::RootedValueArray<2> values(cx);

    values[0].setNumber(static_cast<double>(read));
    values[1].setNumber(static_cast<double>(written));

    JSObject *result = JS::NewArrayObject(cx, values);

    if (!result) {
        return false;
    }

    args.rval().setObject(*result);

    return true;
}

/*
    decode(bytes, fatal, flush) : [string, pending]. The decoder of
    https://encoding.spec.whatwg.org/#utf-8-decoder : each invalid sequence
    becomes one U+FFFD, or a TypeError when |fatal|. Without |flush|, the
    bytes of a character cut at the end aren't decoded : |pending| is their
    number, for the caller to give them again with what follows.
*/
static bool Text_decode(JSContext *cx, unsigned argc, JS::Value *vp)
{
    JS::CallArgs args = JS::CallArgsFromVp(argc, vp);
    bool fatal        = JS::ToBoolean(args.get(1));
    bool flush        = JS::ToBoolean(args.get(2));
    std::u16string out;
    size_t pending = 0;
    bool failed    = false;
    bool valid     = false;

    {
        JS::AutoCheckCannotGC nogc;
        uint8_t *data;
        size_t len;

        valid = BytesOf(args.get(0), nogc, &data, &len);

        out.reserve(len);

        uint32_t cp = 0;
        int needed = 0, seen = 0;
        uint8_t lower = 0x80, upper = 0xBF;

        auto emit = [&out](uint32_t c) {
            if (c >= 0x10000) {
                c -= 0x10000;
                out.push_back(static_cast<char16_t>(0xD800 + (c >> 10)));
                out.push_back(static_cast<char16_t>(0xDC00 + (c & 0x3FF)));
            } else {
                out.push_back(static_cast<char16_t>(c));
            }
        };

        for (size_t i = 0; i < len && !failed; i++) {
            uint8_t b = data[i];

            if (needed == 0) {
                if (b <= 0x7F) {
                    out.push_back(b);
                } else if (b >= 0xC2 && b <= 0xDF) {
                    needed = 1;
                    cp     = b & 0x1F;
                } else if (b >= 0xE0 && b <= 0xEF) {
                    if (b == 0xE0) lower = 0xA0;
                    if (b == 0xED) upper = 0x9F;
                    needed = 2;
                    cp     = b & 0x0F;
                } else if (b >= 0xF0 && b <= 0xF4) {
                    if (b == 0xF0) lower = 0x90;
                    if (b == 0xF4) upper = 0x8F;
                    needed = 3;
                    cp     = b & 0x07;
                } else if (fatal) {
                    failed = true;
                } else {
                    out.push_back(0xFFFD);
                }

                continue;
            }

            if (b < lower || b > upper) {
                /* The sequence ends here : this byte starts another one */
                cp = needed = seen = 0;
                lower = 0x80;
                upper = 0xBF;
                i--;

                if (fatal) {
                    failed = true;
                } else {
                    out.push_back(0xFFFD);
                }

                continue;
            }

            lower = 0x80;
            upper = 0xBF;
            cp    = (cp << 6) | (b & 0x3F);

            if (++seen == needed) {
                emit(cp);
                cp = needed = seen = 0;
            }
        }

        if (needed != 0 && !failed) {
            if (!flush) {
                pending = seen + 1;
            } else if (fatal) {
                failed = true;
            } else {
                out.push_back(0xFFFD);
            }
        }
    }

    if (!valid) {
        return JSUtils::ThrowTypeError(cx,
            "TextDecoder.decode : the input is not an ArrayBuffer nor a view");
    }

    if (failed) {
        return JSUtils::ThrowTypeError(cx, "TextDecoder.decode : the encoded data is not valid");
    }

    JS::RootedString str(cx, JS_NewUCStringCopyN(cx, out.data(), out.size()));

    if (!str) {
        return false;
    }

    JS::RootedValueArray<2> values(cx);

    values[0].setString(str);
    values[1].setNumber(static_cast<double>(pending));

    JSObject *result = JS::NewArrayObject(cx, values);

    if (!result) {
        return false;
    }

    args.rval().setObject(*result);

    return true;
}
// }}}

bool JSWeb::RegisterObject(JSContext *cx, JS::HandleObject global)
{
    static const JSFunctionSpec natives[] = {
        JS_FN("parseURL", URL_parse, 2, 0),
        JS_FN("setURL", URL_set, 3, 0),
        JS_FN("encode", Text_encode, 1, 0),
        JS_FN("encodeInto", Text_encodeInto, 2, 0),
        JS_FN("decode", Text_decode, 3, 0),
        JS_FS_END
    };

    JS::RootedObject native(cx, JS_NewPlainObject(cx));

    if (!native || !JS_DefineFunctions(cx, native, natives)) {
        return false;
    }

    /* A function that returns the one to call with the natives */
    JS::CompileOptions options(cx);
    options.setFileAndLine("nidium:web", 1);

    JS::RootedFunction factory(cx, JSUtils::CompileFunction(cx, options, g_WebScript,
                                                            strlen(g_WebScript)));

    if (!factory) {
        return false;
    }

    JS::RootedValue setup(cx);

    if (!JSUtils::CallFunction(cx, global, factory, JS::HandleValueArray::empty(), &setup)
        || !setup.isObject()) {
        return false;
    }

    JS::RootedValueArray<1> params(cx);
    JS::RootedValue rval(cx);

    params[0].setObject(*native);

    return JSUtils::CallFunctionValue(cx, global, setup, params, &rval);
}

} // namespace Binding
} // namespace Nidium
