#!/usr/bin/env python3
"""
    Generates the WebGPU bindings of nidium.

        generate.py webgpu.idl dawn.json OUTPUT_DIRECTORY

    webgpu.idl (of the specification) says what JavaScript sees : interfaces,
    methods, dictionaries, enums, defaults. dawn.json (of Dawn) says what there
    is to call : objects, functions, structures. Both are read, paired by their
    names ("GPUBufferDescriptor.mappedAtCreation" and the "mapped at creation"
    member of "buffer descriptor") and by their types, and the C++ between the
    two is written : JSWebGPUGenerated.h and JSWebGPUGenerated.cpp.

    Where the two APIs really differ, the code is written by hand, in
    src/Binding/JSWebGPU.cpp, and named in rules.py. Anything of the IDL that
    is neither paired nor named there stops the generation : after an update
    of Dawn, nothing of the API is left out without somebody knowing.
"""

import json
import os
import sys

sys.dont_write_bytecode = True
# The parser of Web IDL, shared with tools/webgl
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "webidl"))

import idl as webidl
import rules


class Failure(Exception):
    pass


def canon(name):
    """ What the names of both sides have in common : "mappedAtCreation", "mapped at creation" """
    return "".join(c for c in name.lower() if c.isalnum())


# {{{ The names Dawn gives in C, as generator/dawn_json_generator.py does
def camel_upper(name):
    return "".join(chunk[0].upper() + chunk[1:] for chunk in name.split(" "))


def camel_lower(name):
    chunks = name.split(" ")
    return chunks[0] + "".join(chunk[0].upper() + chunk[1:] for chunk in chunks[1:])


def snake_upper(name):
    return "_".join(chunk.upper() for chunk in name.split(" "))
# }}}


def indent(lines, levels=1):
    return [("    " * levels + line) if line else line for line in lines]


class Generator:
    def __init__(self, idl, dawn):
        self.idl = idl
        self.dawn = dawn
        self.used_rules = set()
        self.problems = []
        # (IDL dictionary or union, Dawn structure) -> lines of its converter
        self.converters = {}
        self.pending = []
        # Dawn enum -> IDL enum
        self.enum_pairs = {}
        self.notes = []

        self.objects = {}

        for name, definition in dawn.items():
            if isinstance(definition, dict) and definition.get("category") == "object":
                self.objects[canon(name)] = name

    # {{{ Rules
    def rule(self, table_name, *keys):
        """ The first of these keys that the table of rules has """
        table = getattr(rules, table_name)

        for key in keys:
            if key in table:
                self.used_rules.add((table_name, key))
                return key

        return None

    def problem(self, text):
        if text not in self.problems:
            self.problems.append(text)
    # }}}

    # {{{ Dawn
    def enabled(self, item):
        tags = item.get("tags")
        return not tags or bool(set(tags) & rules.ENABLED_TAGS)

    def category(self, name):
        return self.dawn[name]["category"]

    def c_type(self, name):
        if self.category(name) == "native":
            return name

        return "WGPU" + camel_upper(name)

    def dawn_object(self, interface):
        """ The object of Dawn an interface of the IDL stands for, if any """
        key = self.rule("OBJECTS", interface)

        if key:
            return rules.OBJECTS[key]

        return self.objects.get(canon(interface[3:])) if interface.startswith("GPU") else None

    def dawn_member(self, structure, name):
        for member in self.dawn[structure]["members"]:
            if canon(member["name"]) == canon(name) and self.enabled(member):
                return member

        return None

    def dawn_method(self, obj, name):
        for method in self.dawn[obj].get("methods", []):
            if canon(method["name"]) == canon(name) and self.enabled(method):
                return method

        return None

    def returned(self, method):
        """ The type a method returns (dawn.json also has it as {"type", "optional"}) """
        returns = method.get("returns")

        return returns["type"] if isinstance(returns, dict) else returns

    def constant(self, value):
        """ A default of dawn.json : a number, or the name of a constant """
        if isinstance(value, str) and value in self.dawn and self.category(value) == "constant":
            return "WGPU_" + snake_upper(value)

        if isinstance(value, bool):
            return "true" if value else "false"

        if isinstance(value, (int, float)):
            return str(value)

        if isinstance(value, str) and (value.isdigit() or value.startswith("0x")):
            return value

        return None
    # }}}

    # {{{ IDL types
    def kind(self, type):
        """ type : resolved """
        name = type.name

        if name in webidl.INTEGERS:
            return "integer"

        if name in webidl.FLOATS:
            return "float"

        if name in webidl.STRINGS:
            return "string"

        if name == "boolean":
            return "boolean"

        if name in self.idl.enums:
            return "enum"

        if name in self.idl.dictionaries:
            return "dictionary"

        if name in self.idl.interfaces:
            return "interface"

        if name == "union" and len(type.args) == 2:
            first, second = (self.idl.resolve(arg) for arg in type.args)

            if (first.name == "sequence" and second.name in self.idl.dictionaries
                    and self.kind(self.idl.resolve(first.args[0])) in ("integer", "float")):
                return "vector"

        return name

    INT_TYPES = {
        "unsigned long long": "uint64_t", "unsigned long": "uint32_t", "unsigned short": "uint16_t",
        "long long": "int64_t", "long": "int32_t", "short": "int16_t", "octet": "uint8_t", "byte": "int8_t",
    }

    def int_mode(self, type):
        if "EnforceRange" in type.ext:
            return "kEnforceRange"

        if "Clamp" in type.ext:
            return "kClamp"

        return "kWrap"
    # }}}

    # {{{ Enums
    def enum_pair(self, idl_enum, dawn_enum):
        known = self.enum_pairs.get(dawn_enum)

        if known and known != idl_enum:
            raise Failure("the enum %r of Dawn stands for both %s and %s" % (dawn_enum, known, idl_enum))

        self.enum_pairs[dawn_enum] = idl_enum

    def enum_values(self, idl_enum, dawn_enum):
        """ [(JS string, C constant)] for the values both sides have """
        found = []
        values = {}

        for value in self.dawn[dawn_enum]["values"]:
            if self.enabled(value):
                values[canon(value["name"])] = value["name"]

        for text in self.idl.enums[idl_enum]:
            name = values.get(canon(text))

            if name is None:
                self.notes.append("%s: Dawn has no %r" % (idl_enum, text))
                continue

            found.append((text, "WGPU%s_%s" % (camel_upper(dawn_enum), camel_upper(name))))

        return found

    def enum_constant(self, idl_enum, dawn_enum, text):
        for value, constant in self.enum_values(idl_enum, dawn_enum):
            if value == text:
                return constant

        raise Failure("%s has no value %r in Dawn" % (idl_enum, text))

    def write_enums(self, header, source):
        for dawn_enum in sorted(self.enum_pairs):
            idl_enum = self.enum_pairs[dawn_enum]
            c_type = self.c_type(dawn_enum)
            values = self.enum_values(idl_enum, dawn_enum)

            header += [
                "bool ToEnum(Scratch &s, v8::Local<v8::Value> v, %s *out, const char *what);" % c_type,
                "const char *FromEnum(%s value);" % c_type,
            ]

            source += [
                "// {{{ %s" % idl_enum,
                "bool ToEnum(Scratch &s, v8::Local<v8::Value> v, %s *out, const char *what)" % c_type,
                "{",
                "    // Sorted : FindEnum() looks for a name by dichotomy",
                "    static const EnumName names[] = {",
            ]
            # The order of strcmp() : bytes
            source += ['        { "%s", %s },' % pair for pair in sorted(values, key=lambda p: p[0].encode())]
            source += [
                "    };",
                "    uint32_t found;",
                "",
                '    if (!FindEnum(s, v, names, sizeof(names) / sizeof(names[0]), &found, what, "%s")) {' % idl_enum,
                "        return false;",
                "    }",
                "",
                "    *out = static_cast<%s>(found);" % c_type,
                "",
                "    return true;",
                "}",
                "",
                "const char *FromEnum(%s value)" % c_type,
                "{",
                "    switch (value) {",
            ]
            source += ['        case %s: return "%s";' % (constant, text) for text, constant in values]
            source += [
                "        default: return nullptr;",
                "    }",
                "}",
                "// }}}",
                "",
            ]
    # }}}

    # {{{ Values
    def convert(self, type, target, js, out, what):
        """
            The lines that convert the JS value |js| (an expression that is a
            handle) to the lvalue |out|.

            type : of the IDL
            target : {"type": a type of Dawn, "annotation": "const*" or nothing, "optional"}
            what : how error messages name the value, a C++ expression
        """
        type = self.idl.resolve(type)
        kind = self.kind(type)
        dawn_type = target["type"]
        category = self.category(dawn_type)
        pointer = target.get("annotation") == "const*"
        c_type = self.c_type(dawn_type)

        key = self.rule("TYPES", (str(type.with_()), dawn_type))

        if key:
            return ["if (!%s(s, %s, &%s, %s)) {" % (rules.TYPES[key], js, out, what), "    return false;", "}"]

        if kind == "integer" and category in ("native", "bitmask") and not pointer:
            int_type = self.INT_TYPES[type.name]

            if int_type == c_type:
                return [
                    "if (!ToInt(s, %s, &%s, %s, %s)) {" % (js, out, what, self.int_mode(type)),
                    "    return false;",
                    "}",
                ]

            return [
                "{",
                "    %s number;" % int_type,
                "",
                "    if (!ToInt(s, %s, &number, %s, %s)) {" % (js, what, self.int_mode(type)),
                "        return false;",
                "    }",
                "",
                "    %s = static_cast<%s>(number);" % (out, c_type),
                "}",
            ]

        if kind == "float" and dawn_type in ("float", "double") and not pointer:
            return [
                "if (!ToFloat(s, %s, &%s, %s, %s)) {" % (js, out, what,
                                                           "false" if type.name.startswith("unrestricted") else "true"),
                "    return false;",
                "}",
            ]

        if kind == "boolean" and dawn_type == "bool":
            return ["%s = JSUtils::ToBoolean(cx, %s);" % (out, js)]

        if kind == "boolean" and dawn_type == "optional bool":
            return ["%s = JSUtils::ToBoolean(cx, %s) ? WGPUOptionalBool_True : WGPUOptionalBool_False;" % (out, js)]

        if kind == "string" and dawn_type == "string view":
            return ["if (!ToStringView(s, %s, &%s)) {" % (js, out), "    return false;", "}"]

        if kind == "enum" and category == "enum" and not pointer:
            self.enum_pair(type.name, dawn_type)

            return ["if (!ToEnum(s, %s, &%s, %s)) {" % (js, out, what), "    return false;", "}"]

        if kind == "interface" and category == "object":
            if self.dawn_object(type.name) != dawn_type:
                raise Failure("%s isn't the %r of Dawn" % (type.name, dawn_type))

            return [
                "if (!ToHandle<JS%s>(s, %s, &%s, %s, %s)) {" % (type.name, js, out, what,
                                                                 "true" if type.nullable else "false"),
                "    return false;",
                "}",
            ]

        if kind in ("dictionary", "vector") and category == "structure":
            function = self.converter(type, dawn_type)

            if pointer:
                return [
                    "{",
                    "    %s *value = s.alloc<%s>();" % (c_type, c_type),
                    "",
                    "    if (!%s(s, %s, value, %s)) {" % (function, js, what),
                    "        return false;",
                    "    }",
                    "",
                    "    %s = value;" % out,
                    "}",
                ]

            return ["if (!%s(s, %s, &%s, %s)) {" % (function, js, out, what), "    return false;", "}"]

        raise Failure("no conversion from %s to %s%s" % (type, dawn_type, " const*" if pointer else ""))

    def convert_sequence(self, type, target, js, out, count, what):
        """ A sequence<> of the IDL, to an array of Dawn and its length """
        element = self.idl.resolve(type.args[0])
        kind = self.kind(element)
        dawn_type = target["type"]
        c_type = self.c_type(dawn_type)
        one = {"type": dawn_type}

        lines = [
            "{",
            "    std::vector<v8::Local<v8::Value>> items;",
            "",
            "    if (!ToSequence(s, %s, &items, %s)) {" % (js, what),
            "        return false;",
            "    }",
            "",
            "    %s *list = s.alloc<%s>(items.size());" % (c_type, c_type),
            "",
            "    for (size_t i = 0; i < items.size(); i++) {",
        ]

        if element.nullable and kind != "interface":
            # What is left out of a list : the value Dawn has for it
            if self.category(dawn_type) == "structure":
                empty = "WGPU_%s_INIT" % snake_upper(dawn_type)
            elif self.category(dawn_type) == "enum":
                empty = "static_cast<%s>(0)" % c_type
            else:
                raise Failure("no empty value for an element of %s" % type)

            lines += [
                "        if (items[i]->IsNullOrUndefined()) {",
                "            list[i] = %s;" % empty,
                "            continue;",
                "        }",
                "",
            ]

        lines += indent(self.convert(element, one, "items[i]", "list[i]", what), 2)
        lines += [
            "    }",
            "",
            "    %s = list;" % out,
            "    %s = items.size();" % count,
            "}",
        ]

        return lines

    def default(self, type, target, out, text, what):
        """ The lines that give |out| the default value the IDL has for it """
        type = self.idl.resolve(type)
        kind = self.kind(type)
        dawn_type = target["type"]

        if text in ("[]", "null") or (kind == "string" and text == '""'):
            # What the structures of Dawn start with
            return []

        if text == "{}" and target.get("annotation") != "const*":
            return self.convert(type, target, "v8::Undefined(cx)", out, what)

        if kind == "integer" or kind == "float":
            return ["%s = static_cast<%s>(%s);" % (out, self.c_type(dawn_type), text)]

        if kind == "boolean" and dawn_type == "bool":
            return ["%s = %s;" % (out, text)]

        if kind == "boolean" and dawn_type == "optional bool":
            return ["%s = WGPUOptionalBool_%s;" % (out, text.capitalize())]

        if kind == "enum" and self.category(dawn_type) == "enum":
            self.enum_pair(type.name, dawn_type)

            return ["%s = %s;" % (out, self.enum_constant(type.name, dawn_type, text.strip('"')))]

        raise Failure("no way to write the default %s of a %s" % (text, type))
    # }}}

    # {{{ Dictionaries
    def converter(self, type, structure):
        """ The name of the function that converts this dictionary (or union) to this structure """
        name = "From_" + (type.name if type.name != "union" else self.union_name(type))
        key = (name, structure)

        if key not in self.converters:
            self.converters[key] = None
            self.pending.append((key, type))

        return name

    def union_name(self, type):
        for name, other in self.idl.typedefs.items():
            if str(other) == str(type.with_()):
                return name

        raise Failure("the union %s has no name" % type)

    def target_of(self, structure, path):
        """ The member of a structure a path ("layout.offset") leads to : (member, C++ path) """
        parts = path.split(".")
        cpp = []
        member = None

        for i, part in enumerate(parts):
            member = self.dawn_member(structure, part)

            if member is None:
                return None, None

            cpp.append(camel_lower(member["name"]))

            if i + 1 < len(parts):
                structure = member["type"]

                if self.category(structure) != "structure" or member.get("annotation"):
                    return None, None

        return (member, structure), ".".join(cpp)

    def write_dictionary(self, name, dictionary, structure):
        """ The body of a converter : a dictionary of the IDL to a structure of Dawn """
        lines = []

        for member in self.idl.dictionary_members(dictionary):
            label = "%s.%s" % (dictionary, member.name)
            owned = "%s.%s" % (member.owner, member.name)
            what = '"%s"' % label
            type = self.idl.resolve(member.type)

            if self.rule("IGNORED_MEMBERS", label, owned):
                continue

            body = None
            fallback = []

            try:
                if self.rule("UNSUPPORTED_MEMBERS", label, owned):
                    body = ["return NotSupported(s, %s);" % what]
                elif self.rule("CUSTOM_MEMBERS", label, owned):
                    key = self.rule("CUSTOM_MEMBERS", label, owned)
                    function = "Custom_" + key.replace(".", "_")
                    self.custom_members.add((function, structure))
                    body = ["if (!%s(s, m, out)) {" % function, "    return false;", "}"]
                else:
                    path = member.name
                    key = self.rule("MEMBER_PATHS", label, owned)

                    if key:
                        path = rules.MEMBER_PATHS[key]

                    found, cpp = self.target_of(structure, path)

                    if found is None:
                        raise Failure("the %r of Dawn has no member for it" % structure)

                    target, owner = found
                    out = "out->" + cpp

                    if self.kind(type) == "sequence":
                        if target.get("annotation") != "const*" or not isinstance(target.get("length"), str):
                            raise Failure("%r isn't an array in Dawn" % target["name"])

                        length = self.dawn_member(owner, target["length"])
                        count = out[:len(out) - len(camel_lower(target["name"]))] + camel_lower(length["name"])
                        body = self.convert_sequence(type, target, "m", out, count, what)
                    else:
                        body = self.convert(type, target, "m", out, what)

                    if member.default is not None:
                        fallback = self.default(type, target, out, member.default, what)
            except Failure as failure:
                self.problem("%s: %s" % (label, failure))
                continue

            if member.required:
                fallback = ["return Required(s, %s);" % what]

            lines += ["", 'if (!GetMember(s, obj, "%s", &m)) {' % member.name, "    return false;", "}", ""]
            lines += ["if (!m->IsUndefined()) {"] + indent(body)

            if fallback:
                lines += ["} else {"] + indent(fallback)

            lines += ["}"]

        return [
            "v8::Isolate *cx = s.cx;",
            "v8::Local<v8::Object> obj;",
            "v8::Local<v8::Value> m;",
            "",
            "*out = WGPU_%s_INIT;" % snake_upper(structure),
            "",
            "if (!ToDictionary(s, v, &obj, what)) {",
            "    return false;",
            "}",
        ] + lines + ["", "return true;"]

    def write_vector(self, name, type, structure):
        """ (sequence<number> or XDict) : the members of the structure, in order, or by their names """
        sequence, dictionary = (self.idl.resolve(arg) for arg in type.args)
        members = self.idl.dictionary_members(dictionary.name)
        required = len([member for member in members if member.required])
        function = self.converter(dictionary, structure)

        lines = [
            "v8::Isolate *cx = s.cx;",
            "std::vector<v8::Local<v8::Value>> items;",
            "bool iterable;",
            "",
            "if (!ToOptionalSequence(s, v, &items, &iterable, what)) {",
            "    return false;",
            "}",
            "",
            "if (!iterable) {",
            "    return %s(s, v, out, what);" % function,
            "}",
            "",
            "if (items.size() < %d || items.size() > %d) {" % (required, len(members)),
            "    return BadLength(s, what, items.size());",
            "}",
            "",
            "*out = WGPU_%s_INIT;" % snake_upper(structure),
        ]

        for i, member in enumerate(members):
            target = self.dawn_member(structure, member.name)

            if target is None:
                raise Failure("the %r of Dawn has no member %s" % (structure, member.name))

            out = "out->" + camel_lower(target["name"])
            lines += ["", "if (items.size() > %d) {" % i]
            lines += indent(self.convert(sequence.args[0], target, "items[%d]" % i, out, "what"))

            if member.default is not None:
                lines += ["} else {"] + indent(self.default(member.type, target, out, member.default, "what"))

            lines += ["}"]

        return lines + ["", "return true;"]

    def write_converters(self, header, source):
        bodies = []

        while self.pending:
            (name, structure), type = self.pending.pop(0)
            signature = "bool %s(Scratch &s, v8::Local<v8::Value> v, WGPU%s *out, const char *what)" % (
                name, camel_upper(structure))

            try:
                if self.kind(type) == "vector":
                    lines = self.write_vector(name, type, structure)
                else:
                    lines = self.write_dictionary(name, type.name, structure)
            except Failure as failure:
                self.problem("%s: %s" % (type, failure))
                continue

            header.append(signature + ";")
            bodies += [signature, "{"] + indent(lines) + ["}", ""]

        source += bodies
    # }}}

    # {{{ Interfaces
    def write_operation(self, interface, obj, operation):
        """ The body of a native : its arguments converted, the function of Dawn called """
        method = self.dawn_method(obj, operation.name)

        if method is None:
            raise Failure("the %r of Dawn has no such method" % obj)

        dawn_args = method.get("args", [])
        lengths = {arg["length"] for arg in dawn_args if isinstance(arg.get("length"), str)}
        declarations = []
        conversions = []
        call = ["m_Handle"]
        # The label a descriptor gives is the one the object starts with
        label = "nullptr"
        todo = list(operation.args)
        position = 0
        # The array each length belongs to is seen after or before it
        counts = {}

        for arg in dawn_args:
            if arg["name"] in lengths:
                call.append("count_" + camel_lower(arg["name"]))
                continue

            if not todo:
                raise Failure("Dawn takes a %r that the IDL doesn't have" % arg["name"])

            given = todo.pop(0)
            type = self.idl.resolve(given.type)
            kind = self.kind(type)
            local = "a%d" % position
            js = "args.get(%d)" % position
            what = '"%s"' % given.name
            category = self.category(arg["type"])
            c_type = self.c_type(arg["type"])
            pointer = arg.get("annotation") == "const*"
            fallback = []

            if kind == "sequence":
                if not pointer or not isinstance(arg.get("length"), str):
                    raise Failure("%r isn't an array in Dawn" % arg["name"])

                count = "count_" + camel_lower(arg["length"])
                counts[arg["length"]] = True
                declarations += ["%s const *%s = nullptr;" % (c_type, local), "size_t %s = 0;" % count]
                body = self.convert_sequence(type, arg, js, local, count, what)
                call.append(local)
            elif category == "structure" and arg["type"] != "string view":
                declarations.append("%s %s = WGPU_%s_INIT;" % (c_type, local, snake_upper(arg["type"])))
                body = self.convert(type, {"type": arg["type"]}, js, local, what)
                call.append(("&" if pointer else "") + local)
                # A dictionary that isn't given is an empty one
                fallback = None

                if self.dawn_member(arg["type"], "label"):
                    label = "&%s.label" % local
            else:
                if pointer:
                    raise Failure("no conversion to the pointer %r" % arg["name"])

                initial = {"object": " = nullptr", "structure": " = WGPU_STRING_VIEW_INIT"}.get(category, "{}")
                declarations.append("%s %s%s;" % (c_type, local, initial))
                body = self.convert(type, {"type": arg["type"]}, js, local, what)
                call.append(local)

                if given.default is not None:
                    fallback = self.default(type, arg, local, given.default, what)
                elif given.optional:
                    value = self.constant(arg.get("default"))

                    if value is None:
                        raise Failure("no default for %s" % given.name)

                    fallback = ["%s = %s;" % (local, value)]

            if fallback is None or not (given.optional or (kind == "interface" and type.nullable)):
                # Always converted : what is missing is an error of its type, or is fine (dictionaries)
                conversions += body + [""]
            else:
                conversions += ["if (args.hasDefined(%d)) {" % position] + indent(body)

                if fallback:
                    conversions += ["} else {"] + indent(fallback)

                conversions += ["}", ""]

            position += 1

        if todo:
            raise Failure("the IDL has a %s that Dawn doesn't take" % todo[0].name)

        for length in lengths:
            if length not in counts:
                raise Failure("nothing gives the length %r" % length)

        function = "wgpu%s%s" % (camel_upper(obj), camel_upper(method["name"]))
        returned = self.idl.resolve(operation.type)
        lines = ['Scratch s(cx, "%s.%s");' % (interface, operation.name)] + declarations + [""] + conversions

        if returned.name == "undefined" and self.returned(method) is None:
            lines += ["%s(%s);" % (function, ", ".join(call)), "", "return true;"]
        elif self.kind(returned) == "interface" and self.dawn_object(returned.name) == self.returned(method):
            lines += ["return ReturnObject<JS%s>(cx, args, %s(%s), %s);" % (returned.name, function,
                                                                              ", ".join(call), label)]
        else:
            raise Failure("Dawn returns %r for a %s" % (self.returned(method) or "nothing", returned))

        return lines

    def write_getter(self, interface, obj, attribute):
        method = self.dawn_method(obj, "get " + attribute.name)

        if method is None or method.get("args"):
            raise Failure("the %r of Dawn has no getter for it" % obj)

        type = self.idl.resolve(attribute.type)
        kind = self.kind(type)
        returned = self.returned(method)
        category = self.category(returned)
        call = "wgpu%s%s(m_Handle)" % (camel_upper(obj), camel_upper(method["name"]))

        if kind == "integer" and category in ("native", "bitmask"):
            return ["vp.setNumber(static_cast<double>(%s));" % call, "", "return true;"]

        if kind == "boolean" and returned == "bool":
            return ["vp.setBoolean(%s);" % call, "", "return true;"]

        if kind == "enum" and category == "enum":
            self.enum_pair(type.name, returned)

            return ["return ReturnEnum(cx, vp, FromEnum(%s));" % call]

        raise Failure("no conversion from %s to %s" % (returned, type))

    def write_interface(self, name, header, source, registered):
        definition = self.idl.interfaces[name]
        obj = self.dawn_object(name)
        cls = "JS" + name
        handle = self.c_type(obj)
        state = self.rule("STATES", name)
        events = self.rule("EVENT_TARGETS", name)
        operations = {}
        declarations = []
        methods = []
        properties = []
        bodies = []
        has_label = False

        for member in definition.members:
            label = "%s.%s" % (name, member.name)
            owned = "%s.%s" % (member.owner, member.name)

            if member.kind == "operation":
                operations.setdefault(member.name, []).append(member)
                continue

            if member.kind != "attribute":
                self.problem("%s: a %s isn't generated" % (label, member.kind))
                continue

            if member.name == "label" and member.owner == "GPUObjectBase":
                if self.dawn_method(obj, "set label") is None:
                    self.problem("%s: the %r of Dawn has no label" % (label, obj))

                has_label = True
                properties.append("CLASSMAPPER_PROP_GS(%s, label)," % cls)
                # The accessors have to be members of the class itself
                declarations += [
                    "bool JSGetter_label(v8::Isolate *cx, JSRval vp) { return this->getLabel(cx, vp); }",
                    "bool JSSetter_label(v8::Isolate *cx, v8::Local<v8::Value> vp) { return this->setLabel(cx, vp); }",
                ]
                continue

            if self.rule("IGNORED", label, owned):
                continue

            setter = not member.readonly
            properties.append("CLASSMAPPER_PROP_G%s(%s, %s)," % ("S" if setter else "", cls, member.name))
            declarations.append("NIDIUM_DECL_JSGETTER%s(%s);" % ("SETTER" if setter else "", member.name))

            if self.rule("CUSTOM", label, owned):
                continue

            try:
                if setter:
                    raise Failure("an attribute that is set has to be written by hand")

                lines = self.write_getter(name, obj, member)
            except Failure as failure:
                self.problem("%s: %s" % (label, failure))
                continue

            bodies += ["bool %s::JSGetter_%s(v8::Isolate *cx, JSRval vp)" % (cls, member.name),
                       "{"] + indent(lines) + ["}", ""]

        for operation_name, overloads in operations.items():
            label = "%s.%s" % (name, operation_name)
            owned = "%s.%s" % (overloads[0].owner, operation_name)
            required = min(len([arg for arg in overload.args if not arg.optional and arg.default is None])
                           for overload in overloads)

            if self.rule("IGNORED", label, owned):
                continue

            declarations.append("NIDIUM_DECL_JSCALL(%s);" % operation_name)
            methods.append("CLASSMAPPER_FN(%s, %s, %d)," % (cls, operation_name, required))

            if self.rule("CUSTOM", label, owned):
                continue

            try:
                if self.rule("UNSUPPORTED", label, owned):
                    lines = ['Scratch s(cx, "%s");' % label, "", 'return NotSupported(s, "it");']
                elif len(overloads) > 1:
                    raise Failure("it has several forms : it has to be written by hand")
                else:
                    lines = self.write_operation(name, obj, overloads[0])
            except Failure as failure:
                self.problem("%s: %s" % (label, failure))
                continue

            bodies += ["bool %s::JS_%s(v8::Isolate *cx, JSCallArgs &args)" % (cls, operation_name),
                       "{"] + indent(lines) + ["}", ""]

        base = "GPUObject<%s, %s%s>" % (cls, handle, ", ClassMapperWithEvents" if events else "")

        header += [
            "class %s : public %s%s" % (cls, base, (", public " + rules.STATES[state]) if state else ""),
            "{",
            "public:",
            "    explicit %s(%s handle) : GPUObject(handle) {}" % (cls, handle),
            "",
            '    static const char *Name() { return "%s"; }' % name,
            "    static void AddRef(%s handle) { wgpu%sAddRef(handle); }" % (handle, camel_upper(obj)),
            "    static void Release(%s handle) { wgpu%sRelease(handle); }" % (handle, camel_upper(obj)),
        ]

        if has_label:
            header.append("    static void SetLabel(%s handle, WGPUStringView label) { wgpu%sSetLabel(handle, label); }"
                          % (handle, camel_upper(obj)))
        else:
            header.append("    static void SetLabel(%s handle, WGPUStringView label) {}" % handle)

        header += [
            "",
            "    static JSFunctionSpec *ListMethods();",
            "    static JSPropertySpec *ListProperties();",
            "",
        ]
        header += indent(declarations)

        if state:
            header += ["", "    NIDIUM_DECL_JSTRACER() { this->traceState(trc); }"]

        header += ["};", ""]

        source += ["// {{{ %s" % name]
        source += bodies
        source += [
            "JSFunctionSpec *%s::ListMethods()" % cls,
            "{",
            "    static JSFunctionSpec funcs[] = {",
        ]
        source += indent(methods, 2)
        source += [
            "        JS_FS_END",
            "    };",
            "",
            "    return funcs;",
            "}",
            "",
            "JSPropertySpec *%s::ListProperties()" % cls,
            "{",
            "    static JSPropertySpec props[] = {",
        ]
        source += indent(properties, 2)
        source += [
            "        JS_PS_END",
            "    };",
            "",
            "    return props;",
            "}",
            "// }}}",
            "",
        ]

        registered.append('%s::ExposeClass(cx, "%s");' % (cls, name))
    # }}}

    # {{{ Limits
    def write_limits(self, header, source):
        """ GPUSupportedLimits is a structure of Dawn : an object with its numbers, and the other way """
        to_js = []
        from_js = []

        for member in self.idl.interfaces["GPUSupportedLimits"].members:
            target = self.dawn_member("limits", member.name)

            if target is None:
                # Limits of the compatibility mode, which isn't exposed
                self.notes.append("GPUSupportedLimits: Dawn has no %s in its limits" % member.name)
                from_js += ['if (strcmp(name, "%s") == 0) {' % member.name, "    return true;", "}", ""]
                continue

            field = camel_lower(target["name"])
            c_type = target["type"]
            to_js += [
                'if (!JSUtils::DefineProperty(cx, obj, "%s", static_cast<double>(limits.%s), JSPROP_ENUMERATE)) {'
                % (member.name, field),
                "    return nullptr;",
                "}",
                "",
            ]
            from_js += [
                'if (strcmp(name, "%s") == 0) {' % member.name,
                "    limits->%s = static_cast<%s>(value);" % (field, c_type),
                "    return true;",
                "}",
                "",
            ]

        header += [
            "// An object with the limits, as GPUSupportedLimits has them",
            "v8::Local<v8::Object> LimitsToJS(v8::Isolate *cx, const WGPULimits &limits);",
            "// False for a name that isn't a limit",
            "bool SetLimit(WGPULimits *limits, const char *name, uint64_t value);",
            "",
        ]
        source += [
            "// {{{ Limits",
            "v8::Local<v8::Object> LimitsToJS(v8::Isolate *cx, const WGPULimits &limits)",
            "{",
            "    v8::Local<v8::Object> obj = JSUtils::NewObject(cx);",
            "",
            "    if (obj.IsEmpty()) {",
            "        return nullptr;",
            "    }",
            "",
        ]
        source += indent(to_js)
        source += [
            "    return obj;",
            "}",
            "",
            "bool SetLimit(WGPULimits *limits, const char *name, uint64_t value)",
            "{",
        ]
        source += indent(from_js)
        source += ["    return false;", "}", "// }}}", ""]
    # }}}

    # {{{ Features of WGSL
    def write_wgsl_features(self, header, source):
        """ No enum of the IDL has their names : the ones of Dawn, with underscores """
        header += [
            "// Null for a feature that has no name in JS",
            "const char *WGSLFeatureName(WGPUWGSLLanguageFeatureName feature);",
            "",
        ]
        source += [
            "const char *WGSLFeatureName(WGPUWGSLLanguageFeatureName feature)",
            "{",
            "    switch (feature) {",
        ]

        for value in self.dawn["WGSL language feature name"]["values"]:
            name = value["name"]

            if self.enabled(value) and not name.startswith("chromium "):
                source.append('        case WGPUWGSLLanguageFeatureName_%s: return "%s";'
                              % (camel_upper(name), name.replace(" ", "_")))

        source += ["        default: return nullptr;", "    }", "}", ""]
    # }}}

    def generate(self):
        header = []
        classes = []
        source = []
        registered = []
        generated = []
        self.custom_members = set()

        for name, definition in self.idl.interfaces.items():
            if self.rule("HANDWRITTEN", name):
                continue

            if self.dawn_object(name) is None:
                self.problem("%s: neither an object of Dawn nor written by hand" % name)
                continue

            generated.append(name)

        interfaces = []

        for name in generated:
            self.write_interface(name, classes, interfaces, registered)

        # What the code written by hand converts
        for dictionary, structure in rules.CONVERTERS:
            self.converter(self.idl.resolve(webidl.Type(dictionary)), structure)

        for idl_enum, dawn_enum in rules.ENUMS:
            self.enum_pair(idl_enum, dawn_enum)

        converters_header = []
        converters = []
        self.write_converters(converters_header, converters)

        enums_header = []
        enums = []
        self.write_enums(enums_header, enums)

        limits_header = []
        limits = []
        self.write_limits(limits_header, limits)
        self.write_wgsl_features(limits_header, limits)

        namespaces = []

        for name, definition in self.idl.namespaces.items():
            namespaces += ["", "{", "    static const NamedNumber constants[] = {"]

            for member in definition.members:
                namespaces.append('        { "%s", %s },' % (member.name, member.default))

            namespaces += [
                "    };",
                "",
                '    if (!DefineConstants(cx, "%s", constants, sizeof(constants) / sizeof(constants[0]))) {' % name,
                "        return false;",
                "    }",
                "}",
            ]

        for table_name in rules.TABLES:
            for key in getattr(rules, table_name):
                if (table_name, key) not in self.used_rules:
                    self.problem("rules.%s: %r is used by nothing" % (table_name, key))

        if self.problems:
            raise Failure("\n".join(self.problems))

        notice = [
            "/*",
            "    Generated by tools/webgpu/generate.py from webgpu.idl and dawn.json :",
            "    not to be changed by hand. See src/Binding/JSWebGPU.cpp.",
            "*/",
        ]

        header_text = notice + [
            "#ifndef binding_jswebgpugenerated_h__",
            "#define binding_jswebgpugenerated_h__",
            "",
            '#include "Binding/JSWebGPURuntime.h"',
            "",
            "namespace Nidium {",
            "namespace Binding {",
            "namespace WebGPU {",
            "",
        ]
        header_text += ["class JS%s;" % name for name in generated] + [""]
        header_text += ["// {{{ Enums"] + enums_header + ["// }}}", ""]
        header_text += ["// {{{ Dictionaries"] + converters_header + ["// }}}", ""]
        header_text += ["// {{{ Members converted by hand (JSWebGPU.cpp)"]
        header_text += ["bool %s(Scratch &s, v8::Local<v8::Value> v, WGPU%s *out);" % (function, camel_upper(structure))
                        for function, structure in sorted(self.custom_members)]
        header_text += ["// }}}", ""]
        header_text += limits_header
        header_text += ["// {{{ Interfaces"] + classes + ["// }}}", ""]
        header_text += [
            "// The classes and the constants, on the global object",
            "bool RegisterGenerated(v8::Isolate *cx);",
            "",
            "} // namespace WebGPU",
            "} // namespace Binding",
            "} // namespace Nidium",
            "",
            "#endif",
        ]

        source_text = notice + [
            '#include "Binding/JSWebGPUGenerated.h"',
            "",
            "#include <string.h>",
            "",
            "namespace Nidium {",
            "namespace Binding {",
            "namespace WebGPU {",
            "",
        ]
        source_text += enums + ["// {{{ Dictionaries"] + converters + ["// }}}", ""] + limits + interfaces
        source_text += ["bool RegisterGenerated(v8::Isolate *cx)", "{"]
        source_text += indent(registered) + indent(namespaces)
        source_text += [
            "",
            "    return true;",
            "}",
            "",
            "} // namespace WebGPU",
            "} // namespace Binding",
            "} // namespace Nidium",
        ]

        return "\n".join(header_text) + "\n", "\n".join(source_text) + "\n"


def main(argv):
    if len(argv) != 4:
        sys.stderr.write(__doc__)
        return 2

    with open(argv[1]) as f:
        idl = webidl.parse(f.read(), os.path.basename(argv[1]))

    with open(argv[2]) as f:
        dawn = json.load(f)

    generator = Generator(idl, dawn)

    try:
        header, source = generator.generate()
    except (Failure, SyntaxError) as failure:
        sys.stderr.write("tools/webgpu/generate.py: the bindings can't be generated\n%s\n" % failure)
        return 1

    os.makedirs(argv[3], exist_ok=True)

    for name, text in (("JSWebGPUGenerated.h", header), ("JSWebGPUGenerated.cpp", source)):
        with open(os.path.join(argv[3], name), "w") as f:
            f.write(text)

    if os.environ.get("NIDIUM_WEBGPU_NOTES"):
        sys.stderr.write("\n".join(sorted(set(generator.notes))) + "\n")

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
