#!/usr/bin/env python3
"""
Rewrites what a source of nidium calls of SpiderMonkey with what the binding
has for V8 (src/Binding/JSApi.h, JSUtils.h). It does what is mechanical: what
it leaves doesn't compile, on purpose, and is finished by hand.

    tools/v8/port.py src/Binding/JSFile.cpp src/Binding/JSFile.h ...
"""
import re
import sys

LOCAL = {
    "Object": "v8::Local<v8::Object>",
    "Value": "v8::Local<v8::Value>",
    "String": "v8::Local<v8::String>",
    "Function": "v8::Local<v8::Function>",
}


def balanced(text, start):
    """The index after the parenthesis that closes the one at |start|."""
    depth = 0
    i = start
    quote = None

    while i < len(text):
        c = text[i]

        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1

    return -1


def split_args(text):
    """The arguments of what is between two parentheses."""
    args = []
    depth = 0
    quote = None
    current = ""
    i = 0

    while i < len(text):
        c = text[i]

        if quote:
            current += c
            if c == "\\":
                i += 1
                current += text[i]
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
            current += c
        elif c in "([{<" and not (c == "<" and depth == 0 and False):
            if c != "<":
                depth += 1
            current += c
        elif c in ")]}":
            depth -= 1
            current += c
        elif c == "," and depth == 0:
            args.append(current.strip())
            current = ""
        else:
            current += c
        i += 1

    if current.strip():
        args.append(current.strip())

    return args


def each_call(text, name, fn):
    """Replaces each |name(...)| by what fn(arguments, whole) gives (None: left)."""
    pattern = re.compile(r"(?<![\w:])" + re.escape(name) + r"\s*\(")
    out = ""
    pos = 0

    while True:
        m = pattern.search(text, pos)
        if not m:
            break

        end = balanced(text, m.end() - 1)
        if end < 0:
            break

        inner = text[m.end():end - 1]
        replaced = fn(split_args(inner), text[m.start():end])

        if replaced is None:
            out += text[pos:end]
        else:
            out += text[pos:m.start()] + replaced
        pos = end

    return out + text[pos:]


def simple(arg):
    return arg if re.fullmatch(r"[\w:\.\->\[\]\(\), \*&]+", arg) and " " not in arg.replace(", ", "") else "(" + arg + ")"


def port(text):
    # {{{ What is declared
    text = re.sub(r"\b(?:struct|class)\s+JSContext\b", "v8::Isolate", text)
    text = re.sub(r"\bJSContext\b", "v8::Isolate", text)
    text = re.sub(r"\bclass\s+JSTracer\b", "JSTracer", text)

    # Getters and setters of the classes
    text = re.sub(r"(JSGetter_\w+\s*\(\s*v8::Isolate \*\w+,\s*)JS::MutableHandleValue\b",
                  r"\1JSRval", text)
    text = re.sub(r"(JSSetter_\w+\s*\(\s*v8::Isolate \*\w+,\s*)JS::MutableHandleValue\b",
                  r"\1v8::Local<v8::Value>", text)

    text = re.sub(r"\bconst JS::CallArgs\b", "const JSCallArgs", text)
    text = re.sub(r"\bJS::CallArgs &", "JSCallArgs &", text)

    # Natives that aren't methods
    text = re.sub(r"\bbool (\w+)\(v8::Isolate \*(\w+), unsigned (\w+), JS::Value \*(\w+)\)",
                  r"bool \1(v8::Isolate *\2, JSCallArgs &args)", text)
    text = re.sub(r"[ \t]*JS::CallArgs (\w+)\s*=\s*JS::CallArgsFromVp\(\w+, \w+\);\n\n?", "", text)

    for sm, v8 in (("JS::MutableHandleValue", "v8::Local<v8::Value> *"),
                   ("JS::MutableHandleObject", "v8::Local<v8::Object> *"),
                   ("JS::MutableHandleString", "v8::Local<v8::String> *")):
        text = re.sub(re.escape(sm) + r"\s*", v8, text)

    for sm, v8 in (("JS::Handle<JS::Value>", LOCAL["Value"]),
                   ("JS::Handle<JSObject *>", LOCAL["Object"]),
                   ("JS::Handle<JSObject*>", LOCAL["Object"]),
                   ("JS::HandleValueArray::empty()", "JSCallValues()"),
                   ("const JS::HandleValueArray &", "JSCallValues "),
                   ("JS::HandleValue", LOCAL["Value"]),
                   ("JS::HandleObject", LOCAL["Object"]),
                   ("JS::HandleString", LOCAL["String"]),
                   ("JS::Heap<JSObject *>", "JSHeap<v8::Object>"),
                   ("JS::Heap<JSObject*>", "JSHeap<v8::Object>"),
                   ("JS::Heap<JS::Value>", "JSHeap<v8::Value>"),
                   ("JS::Heap<JSString *>", "JSHeap<v8::String>"),
                   ("JS::PersistentRootedObject", "JSPersistent<v8::Object>"),
                   ("JS::PersistentRootedValue", "JSPersistent<v8::Value>"),
                   ("JS::NullHandleValue", "v8::Null(cx)"),
                   ("JS::UndefinedHandleValue", "v8::Undefined(cx)"),
                   ("JS::TrueHandleValue", "v8::True(cx)"),
                   ("JS::FalseHandleValue", "v8::False(cx)")):
        text = text.replace(sm, v8)

    text = re.sub(r"JS::HandleValueArray\((\w+)\)", r"\1", text)
    # }}}

    # {{{ Values
    def value(name, make):
        nonlocal text
        text = each_call(text, name, lambda args, whole: make(args))

    value("JS::ObjectValue", lambda a: simple(a[0].lstrip("*")) if a[0].startswith("*") else None)
    value("JS::ObjectOrNullValue", lambda a: "JSUtils::ObjectOrNullValue(cx, %s)" % a[0])
    value("JS::StringValue", lambda a: "v8::Local<v8::Value>(%s)" % a[0])
    value("JS::NumberValue", lambda a: "v8::Number::New(cx, %s)" % a[0])
    value("JS_NumberValue", lambda a: "v8::Number::New(cx, %s)" % a[0])
    value("JS::DoubleValue", lambda a: "v8::Number::New(cx, %s)" % a[0])
    value("JS::Int32Value", lambda a: "v8::Integer::New(cx, %s)" % a[0])
    value("JS::BooleanValue", lambda a: "v8::Boolean::New(cx, %s)" % a[0])
    value("JS::NullValue", lambda a: "v8::Null(cx)")
    value("JS::UndefinedValue", lambda a: "v8::Undefined(cx)")
    value("JS::TrueValue", lambda a: "v8::True(cx)")
    value("JS::FalseValue", lambda a: "v8::False(cx)")
    # }}}

    # {{{ Rooted things are handles
    def rooted(kind):
        nonlocal text
        pattern = re.compile(r"\bJS::Rooted" + kind + r"\s+(\w+)\s*\(")
        pos = 0
        out = ""

        while True:
            m = pattern.search(text, pos)
            if not m:
                break

            end = balanced(text, m.end() - 1)
            args = split_args(text[m.end():end - 1])
            out += text[pos:m.start()]

            if len(args) <= 1:
                out += "%s %s" % (LOCAL[kind], m.group(1))
            else:
                init = ", ".join(args[1:])
                out += "%s %s = %s" % (LOCAL[kind], m.group(1), init)
            pos = end

        text = out + text[pos:]

    for kind in LOCAL:
        rooted(kind)

    text = re.sub(r"\bJS::Rooted<JSObject ?\*>\s+(\w+)\(\w+\);", LOCAL["Object"] + r" \1;", text)
    text = re.sub(r"\bJS::RootedValueArray<(\d+)>\s+(\w+)\(\w+\);", r"v8::Local<v8::Value> \2[\1];", text)
    text = re.sub(r"\bJS::RootedValueVector\s+(\w+)\(\w+\);", r"std::vector<v8::Local<v8::Value>> \1;", text)
    text = re.sub(r"\bJS::RootedObjectVector\s+(\w+)\(\w+\);", r"std::vector<v8::Local<v8::Object>> \1;", text)

    text = re.sub(r"\bJSObject \*(?=[\w&)>,]|\s)", LOCAL["Object"] + " ", text)
    text = re.sub(r"\bJSString \*(?=[\w&)>,]|\s)", LOCAL["String"] + " ", text)
    text = re.sub(r"\bJSFunction \*(?=[\w&)>,]|\s)", LOCAL["Function"] + " ", text)
    text = re.sub(r"\bJS::Value\b(?!\s*\*)", LOCAL["Value"], text)
    text = re.sub(r"(v8::Local<v8::\w+>)  +", r"\1 ", text)
    text = re.sub(r"(v8::Local<v8::\w+>) ([),>])", r"\1\2", text)
    # }}}

    # {{{ What a value is
    for sm, v8 in (("isString", "IsString"), ("isObject", "IsObject"),
                   ("isNumber", "IsNumber"), ("isInt32", "IsInt32"),
                   ("isDouble", "IsNumber"), ("isBoolean", "IsBoolean"),
                   ("isNull", "IsNull"), ("isUndefined", "IsUndefined"),
                   ("isNullOrUndefined", "IsNullOrUndefined"),
                   ("isSymbol", "IsSymbol"), ("isTrue", "IsTrue"),
                   ("isFalse", "IsFalse")):
        text = re.sub(r"\.%s\(\)" % sm, "->%s()" % v8, text)

    receiver = r"((?:\w+(?:\.get\(\w+\)|\[[^\]]+\])?))"

    text = re.sub(r"!" + receiver + r"\.isPrimitive\(\)", r"\1->IsObject()", text)
    text = re.sub(receiver + r"\.isPrimitive\(\)", r"!\1->IsObject()", text)

    text = re.sub(r"&" + receiver + r"\.toObject\(\)", r"\1.As<v8::Object>()", text)
    text = re.sub(receiver + r"\.toObjectOrNull\(\)", r"JSUtils::ToObjectOrNull(\1)", text)
    text = re.sub(r"\.toString\(\)", ".As<v8::String>()", text)
    text = re.sub(r"\.toInt32\(\)", ".As<v8::Int32>()->Value()", text)
    text = re.sub(r"(?<!m_Args\[\d\])\.toNumber\(\)", ".As<v8::Number>()->Value()", text)
    text = re.sub(r"(?<!m_Args\[\d\])\.toDouble\(\)", ".As<v8::Number>()->Value()", text)
    text = re.sub(r"\.toBoolean\(\)", "->IsTrue()", text)

    # What is returned keeps its setters (JSRval), a handle is assigned
    text = re.sub(r"(\.rval\(\)|\bvp)\.set(Object|ObjectOrNull)\(\*", r"\1.set\2(", text)

    setters = {
        "Object": lambda a: a.lstrip("*"),
        "ObjectOrNull": lambda a: "JSUtils::ObjectOrNullValue(cx, %s)" % a,
        "String": lambda a: a,
        "Int32": lambda a: "v8::Integer::New(cx, %s)" % a,
        "Number": lambda a: "v8::Number::New(cx, %s)" % a,
        "Double": lambda a: "v8::Number::New(cx, %s)" % a,
        "Boolean": lambda a: "v8::Boolean::New(cx, %s)" % a,
        "Null": lambda a: "v8::Null(cx)",
        "Undefined": lambda a: "v8::Undefined(cx)",
        "": lambda a: a,
    }

    pattern = re.compile(r"(?<![\w\.>])((?:\w+)(?:\[[^\]]+\])?)\.set(Object|ObjectOrNull|String|Int32|Number|Double|Boolean|Null|Undefined|)\(")
    out = ""
    pos = 0

    while True:
        m = pattern.search(text, pos)
        if not m:
            break

        end = balanced(text, m.end() - 1)
        target = m.group(1)

        if target in ("vp", "rval") and "JSRval " + target in text:
            out += text[pos:end]
        elif m.group(2) == "" and not re.search(
                r"v8::Local<v8::\w+> \*?" + re.escape(target.split("[")[0]) + r"\b", text):
            # x.set(...) of something that isn't a handle
            out += text[pos:end]
        elif m.group(2) == "" and len(split_args(text[m.end():end - 1])) > 1:
            # builder.set("name", value)
            out += text[pos:end]
        else:
            inner = text[m.end():end - 1].strip()
            star = "*" if re.search(r"v8::Local<v8::\w+> \*" + re.escape(target) + r"\b", text) else ""
            out += text[pos:m.start()] + "%s%s = %s" % (star, target, setters[m.group(2)](inner))
        pos = end

    text = out + text[pos:]
    # }}}

    # {{{ Functions of the engine
    for sm, v8 in (("JS_ReportErrorUTF8", "JSUtils::ReportError"),
                   ("JS_ReportErrorASCII", "JSUtils::ReportError"),
                   ("JS_ReportOutOfMemory", "JSUtils::ReportOutOfMemory"),
                   ("JS::WarnUTF8", "JSUtils::ReportWarning"),
                   ("JS_IsExceptionPending", "JSUtils::IsExceptionPending"),
                   ("JS_DefineProperty", "JSUtils::DefineProperty"),
                   ("JS_GetProperty", "JSUtils::GetProperty"),
                   ("JS_SetProperty", "JSUtils::SetProperty"),
                   ("JS_HasProperty", "JSUtils::HasProperty"),
                   ("JS_DeleteProperty", "JSUtils::DeleteProperty"),
                   ("JS_GetElement", "JSUtils::GetElement"),
                   ("JS_SetElement", "JSUtils::SetElement"),
                   ("JS_DefineElement", "JSUtils::DefineElement"),
                   ("JS_DefineFunction", "JSUtils::DefineFunction"),
                   ("JS_NewPlainObject", "JSUtils::NewObject"),
                   ("JS::NewArrayObject", "JSUtils::NewArray"),
                   ("JS_NewStringCopyZ", "JSUtils::NewString"),
                   ("JS_NewStringCopyN", "JSUtils::NewStringLatin1"),
                   ("JS_NewStringCopyUTF8N", "JSUtils::NewString"),
                   ("JS_NewUCStringCopyN", "JSUtils::NewStringUTF16"),
                   ("JS::ToString", "JSUtils::ToString"),
                   ("JS::ToObject", "JSUtils::ToObject"),
                   ("JS::ToNumber", "JSUtils::ToNumber"),
                   ("JS::ToInt32", "JSUtils::ToInt32"),
                   ("JS::ToUint32", "JSUtils::ToUint32"),
                   ("JS::ToUint16", "JSUtils::ToUint16"),
                   ("JS::IsArrayObject", "JSUtils::IsArrayObject"),
                   ("JS::GetArrayLength", "JSUtils::GetArrayLength"),
                   ("JS_NewInt32ArrayFromArray", "JSUtils::NewTypedArrayFrom<v8::Int32Array>"),
                   ("JS_NewFloat32ArrayFromArray", "JSUtils::NewTypedArrayFrom<v8::Float32Array>"),
                   ("JS::IsCallable", "JSUtils::IsCallable")):
        text = re.sub(r"(?<![\w:])" + re.escape(sm) + r"\b(?=\s*\()", v8, text)

    # Objects that had a class for their name only
    text = re.sub(r"\bJS_NewObject\((\w+), &\w+_class\)", r"JSUtils::NewObject(\1)", text)
    text = re.sub(r"\bJS::UniqueChars (\w+) = JS_EncodeStringToUTF8\((\w+), ([^;]+)\);",
                  r"JSAutoByteString \1(\2, \3);", text)
    value("JS::UTF8Chars", lambda a: ", ".join(a))

    value("JS_GetEmptyStringValue", lambda a: "v8::String::Empty(%s)" % a[0])
    value("JS_GetEmptyString", lambda a: "v8::String::Empty(%s)" % a[0])
    value("JS_ConcatStrings", lambda a: "v8::String::Concat(%s)" % ", ".join(a))
    value("JS_ParseJSON", lambda a: "JSUtils::ParseJSON(%s)" % ", ".join(a))
    value("JS::ToBoolean", lambda a: "JSUtils::ToBoolean(cx, %s)" % a[0])
    value("JS::CurrentGlobalOrNull", lambda a: "%s->GetCurrentContext()->Global()" % a[0])
    value("JS::TraceEdge", lambda a: "%s.trace(%s)" % (a[1].lstrip("&"), a[0]))

    text = re.sub(r"JS_TypeOfValue\(\w+, ([^()]+?)\)\s*== JSTYPE_FUNCTION", r"\1->IsFunction()", text)
    text = re.sub(r"JS_TypeOfValue\(\w+, ([^()]+?)\)\s*!= JSTYPE_FUNCTION", r"!\1->IsFunction()", text)

    # Buffers and typed arrays
    value("JS::IsArrayBufferObject", lambda a: "%s->IsArrayBuffer()" % a[0])
    value("JS::IsSharedArrayBufferObject", lambda a: "%s->IsSharedArrayBuffer()" % a[0])
    value("JS::GetArrayBufferByteLength", lambda a: "%s.As<v8::ArrayBuffer>()->ByteLength()" % a[0])
    value("JS::GetArrayBufferData", lambda a: "JSUtils::BufferData(%s)" % a[0])
    value("JS_IsTypedArrayObject", lambda a: "%s->IsTypedArray()" % a[0])
    value("JS_IsArrayBufferViewObject", lambda a: "%s->IsArrayBufferView()" % a[0])
    value("JS_GetArrayBufferViewByteLength", lambda a: "%s.As<v8::ArrayBufferView>()->ByteLength()" % a[0])
    value("JS_GetTypedArrayLength", lambda a: "%s.As<v8::TypedArray>()->Length()" % a[0])
    value("JS_GetArrayBufferViewData", lambda a: "static_cast<uint8_t *>(JSUtils::ViewData(%s))" % a[0])

    for kind, ctype, size in (("Float32", "float", 4), ("Float64", "double", 8),
                              ("Int32", "int32_t", 4), ("Uint32", "uint32_t", 4),
                              ("Int16", "int16_t", 2), ("Uint16", "uint16_t", 2),
                              ("Int8", "int8_t", 1), ("Uint8", "uint8_t", 1),
                              ("Uint8Clamped", "uint8_t", 1)):
        value("JS_Get%sArrayData" % kind,
              lambda a, ctype=ctype: "static_cast<%s *>(JSUtils::ViewData(%s))" % (ctype, a[0]))
        value("JS_Is%sArray" % kind, lambda a, kind=kind: "%s->Is%sArray()" % (a[0], kind))
        value("JS_New%sArray" % kind,
              lambda a, kind=kind, size=size:
              "v8::%sArray::New(v8::ArrayBuffer::New(%s, (%s) * %d), 0, %s)" % (kind, a[0], a[1], size, a[1]))

    text = re.sub(r"[ \t]*bool shared;\n\n?", "", text)
    text = re.sub(r"[ \t]*JSAutoRealm \w+\([^;]*\);\n", "", text)
    text = re.sub(r"[ \t]*JS::AutoCheckCannotGC \w+;\n", "", text)
    text = re.sub(r"CallFunctionValue\((\w+), (?:nullptr|NULL|JS::NullPtr\(\)),", r"CallFunctionValue(\1, {},", text)
    text = re.sub(r"fireJSEvent\(([^,;]+), &(\w+)\)", r"fireJSEvent(\1, \2)", text)
    text = re.sub(r"\bJSPROP_ENUMERATE \| JSPROP_PERMANENT \| JSPROP_READONLY\b",
                  "JSPROP_ENUMERATE | JSPROP_READONLY | JSPROP_PERMANENT", text)
    # }}}

    # Getters and setters made by a macro
    text = re.sub(r"(JSGetter_##\w+\(v8::Isolate \*cx, )v8::Local<v8::Value> \*vp\)", r"\1JSRval vp)", text)
    text = re.sub(r"(JSSetter_##\w+\(v8::Isolate \*cx, )v8::Local<v8::Value> \*vp\)", r"\1v8::Local<v8::Value> vp)", text)

    # {{{ A handle that is empty
    names = set(re.findall(r"v8::Local<v8::\w+> (\w+)\b(?!\s*\(|::)", text))
    names -= {"vp", "args"}

    for name in names:
        text = re.sub(r"!" + name + r"\b(?![\.\[\(]|->)", name + ".IsEmpty()", text)
        text = re.sub(r"\b" + name + r" == (?:nullptr|NULL)\b", name + ".IsEmpty()", text)
        text = re.sub(r"\b" + name + r" != (?:nullptr|NULL)\b", "!" + name + ".IsEmpty()", text)
    # }}}

    return text


def main():
    for path in sys.argv[1:]:
        with open(path) as f:
            before = f.read()

        after = port(before)

        if after != before:
            with open(path, "w") as f:
                f.write(after)

        left = len(re.findall(r"\bJS::|\bJS_[A-Z][a-z]|\bJSAuto(?!Entry|Report|ByteString)", after))
        print("%-44s %d left" % (path, left))


if __name__ == "__main__":
    main()
