#!/usr/bin/env python3

# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
    Generates the WebGL bindings of nidium.

        generate.py IDL_DIRECTORY ANGLE_DIRECTORY OUTPUT_DIRECTORY

    The IDL of the specification (idl/webgl.idl, idl/webgl2.idl and
    idl/extensions.idl, see update_idl.py) says what JavaScript sees :
    constants, methods, their arguments and what they return. The headers of
    ANGLE (src/libGLESv2/entry_points_gles_*_autogen.h) say what there is to
    call. For each method this writes the native JavaScript calls :

    - its arguments are converted as Web IDL says, the overload is chosen,
      nothing is done on a lost context, and the objects it's given are
      checked (another context, deleted) ;
    - then, when a function of OpenGL has its name and its arguments
      ("blendColor" and GL_BlendColor), it's called ;
    - otherwise a method of WebGLContext written by hand is, with the
      converted arguments : rules.py names them (BY_HAND), this declares
      them, src/Binding/JSWebGL.cpp has them.

    A method of the IDL that is neither paired nor named in rules.py stops the
    generation, and so does a rule nothing used : nothing of the API is left
    out, or kept, without somebody knowing.

    Written in OUTPUT_DIRECTORY :

        JSWebGLConstants.h      the constants of the IDL, for C++ (WGL::)
        JSWebGLEntryPoints.h    the functions of ANGLE that are called and that
                                <angle_entry_points.h> doesn't declare
        JSWebGLMethods.inc      what the class WebGLContext declares
        JSWebGLGenerated.cpp    the natives and the tables
"""

import os
import re
import sys

sys.dont_write_bytecode = True
# The parser of Web IDL, shared with tools/webgpu
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "webidl"))

import idl as webidl
import rules


class Failure(Exception):
    pass


IDL_FILES = ("webgl.idl", "webgl2.idl", "extensions.idl")
GL_HEADERS = ("entry_points_gles_2_0_autogen.h", "entry_points_gles_3_0_autogen.h",
              "entry_points_gles_ext_autogen.h")

# Web IDL type -> (C++ type, how a number of this type is returned)
NUMBERS = {
    "byte": ("int32_t", "setInt32"),
    "octet": ("uint32_t", "setNumber"),
    "short": ("int32_t", "setInt32"),
    "unsigned short": ("uint32_t", "setNumber"),
    "long": ("int32_t", "setInt32"),
    "unsigned long": ("uint32_t", "setNumber"),
    "long long": ("int64_t", "setNumber"),
    "unsigned long long": ("uint64_t", "setNumber"),
    "float": ("float", "setNumber"),
    "unrestricted float": ("float", "setNumber"),
    "double": ("double", "setNumber"),
    "unrestricted double": ("double", "setNumber"),
}
# The typedefs of the IDL that are the same C++ type everywhere : kept as they are in what is declared
GL_NAMES = {"GLenum": "uint32_t", "GLbitfield": "uint32_t", "GLuint": "uint32_t", "GLint": "int32_t",
            "GLsizei": "int32_t", "GLfloat": "float", "GLclampf": "float"}
TYPED_ARRAYS = {"Float32Array": ("float", "Float32"), "Int32Array": ("int32_t", "Int32"),
                "Uint32Array": ("uint32_t", "Uint32")}
# AllowSharedBufferSource and BufferSource are unions of Web IDL itself, which the IDL of WebGL doesn't define
BUFFERS = ("ArrayBuffer", "SharedArrayBuffer", "ArrayBufferView", "DataView", "AllowSharedBufferSource",
           "BufferSource")
# The scalar parameters of the functions of OpenGL
GL_SCALARS = ("GLenum", "GLbitfield", "GLuint", "GLint", "GLsizei", "GLfloat", "GLclampf", "GLboolean", "GLintptr",
              "GLsizeiptr", "GLint64", "GLuint64")


def indent(lines, levels=1):
    return [("    " * levels + line) if line else line for line in lines]


class Kind:
    """
        What an argument (or a result) of the IDL is for C++ :

        kind      bool, number, string, object, list, bytes, sequence, value, void
        cpp       the type of the variable that gets it
        param     the type a method written by hand takes it with
    """
    def __init__(self, kind, cpp=None, param=None, **more):
        self.kind = kind
        self.cpp = cpp
        self.param = param or cpp
        self.nullable = False
        self.__dict__.update(more)


class Generator:
    def __init__(self, idl, functions, declared, es3):
        self.idl = idl
        self.functions = functions
        # The functions <angle_entry_points.h> declares : the others are declared here
        self.declared = declared
        # The ones of OpenGL ES 3.0
        self.es3 = es3
        self.used_rules = set()
        self.problems = []
        # What WebGLContext declares : the natives, and the methods written by hand
        self.natives = []
        self.by_hand = []
        self.by_hand_signatures = set()
        self.source = []
        self.gl_used = set()
        # The natives of the methods two contexts have : name -> (native, length)
        self.shared = {}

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

    # {{{ Types
    def kind(self, type, what):
        resolved = self.idl.resolve(type)
        name = resolved.name
        result = None

        if name == "undefined":
            result = Kind("void", "void")
        elif name == "boolean":
            result = Kind("bool", "bool")
        elif name in NUMBERS:
            cpp = type.name if GL_NAMES.get(type.name) == NUMBERS[name][0] else NUMBERS[name][0]
            result = Kind("number", cpp, setter=NUMBERS[name][1], idl=name)
        elif name in webidl.STRINGS:
            result = Kind("string", "JS::RootedString", "JS::HandleString")
        elif name in self.idl.interfaces:
            cls = "JS" + name
            result = Kind("object", cls + " *", interface=name, cls=cls)
        elif name == "union":
            names = [str(arg) for arg in resolved.args]
            first = resolved.args[0]

            if len(resolved.args) == 2 and first.name in TYPED_ARRAYS and resolved.args[1].name == "sequence":
                element, scalar = TYPED_ARRAYS[first.name]
                item = self.idl.resolve(resolved.args[1].args[0]).name

                if NUMBERS.get(item, (None,))[0] != element:
                    self.problem("%s : a %s or a sequence of %s" % (what, first.name, item))

                result = Kind("list", "WebGL::List<%s>" % element, "const WebGL::List<%s> &" % element, scalar=scalar)
            elif all(arg.name in BUFFERS for arg in resolved.args):
                result = Kind("bytes", "WebGL::Bytes", "WebGL::Bytes &", views=False)
            elif self.rule("VALUES", type.name):
                result = Kind("value", "JS::RootedValue", "JS::HandleValue", test=rules.VALUES[type.name])
            else:
                self.problem("%s : the union %s has no rule (VALUES)" % (what, " or ".join(names)))
        elif name in BUFFERS:
            result = Kind("bytes", "WebGL::Bytes", "WebGL::Bytes &", views=name in ("ArrayBufferView", "DataView"))
        elif name == "sequence":
            item = self.idl.resolve(resolved.args[0])

            if item.name in NUMBERS:
                cpp = "std::vector<%s>" % NUMBERS[item.name][0]
                result = Kind("sequence", cpp, "const %s &" % cpp)
            elif item.name in webidl.STRINGS:
                result = Kind("sequence", "std::vector<std::string>", "const std::vector<std::string> &")
            else:
                result = Kind("value", "JS::RootedValue", "JS::HandleValue", test=None)
        elif name in ("any", "object") or name in self.idl.dictionaries:
            result = Kind("value", "JS::RootedValue", "JS::HandleValue", test=None)

        if result is None:
            self.problem("%s : the type %s isn't known" % (what, type))
            result = Kind("value", "JS::RootedValue", "JS::HandleValue", test=None)

        result.nullable = type.nullable or resolved.nullable
        result.type = type

        return result

    def returned(self, type, what):
        """ What a method written by hand returns for a type of the IDL, and how it's given to JS """
        kind = self.kind(type, what)

        if kind.kind == "void":
            return "void", None
        if kind.kind == "bool":
            return "bool", "args.rval().setBoolean(result);"
        if kind.kind == "number":
            cast = "static_cast<double>(result)" if kind.cpp in ("int64_t", "uint64_t") else "result"
            return kind.cpp, "args.rval().%s(%s);" % (kind.setter, cast)
        if kind.kind == "string":
            return "JSString *", "result ? args.rval().setString(result) : args.rval().setNull();"
        if kind.kind == "object" or type.name == "object" or self.idl.resolve(type).name in ("sequence",) \
                or self.idl.resolve(type).name in self.idl.dictionaries:
            return "JSObject *", "args.rval().setObjectOrNull(result);"

        return "JS::Value", "args.rval().set(result);"

    def lost_result(self, operation, type, what):
        """ What a method gives on a lost context """
        key = self.rule("LOST_RESULTS", operation.name)

        if key:
            return "args.rval().%s;" % rules.LOST_RESULTS[key]

        kind = self.kind(type, what)

        if kind.kind == "void":
            return "args.rval().setUndefined();"
        if kind.kind == "bool":
            return "args.rval().setBoolean(false);"
        if kind.kind == "number":
            return "args.rval().setInt32(0);"

        return "args.rval().setNull();"
    # }}}

    # {{{ Arguments
    def convert(self, argument, kind, index, where):
        """ The lines that give |argument| its value from args[index] """
        value = "args.get(%d)" % index
        what = '"%s"' % argument.name
        name = argument.name

        if kind.kind in ("bool", "number"):
            return ["WebGL::Convert(cx, %s, &%s)" % (value, name)]
        if kind.kind == "string":
            return ["WebGL::ToString(cx, %s, &%s)" % (value, name)]
        if kind.kind == "object":
            return ["WebGL::ToObject(cx, %s, &%s, %s, %s, \"%s\")" % (
                value, name, "true" if kind.nullable else "false", what, kind.interface)]
        if kind.kind == "list":
            return ["%s.from(cx, %s, JS::Scalar::%s, %s)" % (name, value, kind.scalar, what)]
        if kind.kind == "bytes":
            return ["%s.from(cx, %s, %s, %s, %s)" % (
                name, value, "true" if kind.nullable else "false", "true" if kind.views else "false", what)]
        if kind.kind == "sequence":
            return ["WebGL::ToVector(cx, %s, &%s, %s)" % (value, name, what)]

        return None

    def declare(self, argument, kind):
        name = argument.name

        if kind.kind in ("string", "value"):
            return "%s %s(cx%s);" % (kind.cpp, name, "" if kind.kind == "string" else ", args.get(%d)")
        if kind.kind in ("list", "bytes"):
            return "%s %s(cx);" % (kind.cpp, name)
        if kind.kind == "object":
            return "%s%s = nullptr;" % (kind.cpp, name)
        if kind.kind == "bool":
            return "bool %s = false;" % name

        return "%s %s%s;" % (kind.cpp, name, "" if kind.kind == "sequence" else " = 0")
    # }}}

    # {{{ OpenGL
    def pair(self, operation, kinds, owner):
        """
            The call of the function of OpenGL that has the name and the
            arguments of an operation, and what it returns. None when there
            is none like it : the method is then written by hand.
        """
        key = self.rule("GL_FUNCTIONS", operation.name)
        name = rules.GL_FUNCTIONS[key] if key else operation.name[0].upper() + operation.name[1:]
        function = self.functions.get(name)
        what = "%s.%s" % (owner, operation.name)

        if function is None:
            return None, "OpenGL has no %s()" % name

        result, parameters = function

        if len(parameters) != len(operation.args):
            return None, "GL_%s() takes %d arguments, not %d" % (name, len(parameters), len(operation.args))

        values = []

        for argument, kind, (ctype, _) in zip(operation.args, kinds, parameters):
            if kind.kind == "number" and ctype in GL_SCALARS:
                values.append("static_cast<%s>(%s)" % (ctype, argument.name))
            elif kind.kind == "bool" and ctype == "GLboolean":
                values.append("static_cast<GLboolean>(%s)" % argument.name)
            elif kind.kind == "number" and kind.cpp == "int64_t" and ctype == "const void *":
                # An offset in the buffer that is bound, where OpenGL had a pointer
                values.append("reinterpret_cast<const void *>(static_cast<intptr_t>(%s))" % argument.name)
            elif kind.kind == "object" and kind.interface == "WebGLUniformLocation" and ctype == "GLint":
                values.append("%s ? %s->location() : -1" % (argument.name, argument.name))
            elif kind.kind == "object" and ctype == "GLuint":
                values.append("%s ? %s->id() : 0" % (argument.name, argument.name))
            elif kind.kind == "string" and ctype == "const GLchar *":
                values.append("%sChars.get()" % argument.name)
            else:
                return None, "GL_%s() takes its %s as %s" % (name, argument.name, ctype)

        returns = self.kind(operation.type, what)

        if (result == "void") != (returns.kind == "void") or returns.kind not in ("void", "bool", "number"):
            return None, "GL_%s() returns %s" % (name, result)

        self.gl_used.add(name)

        return ("%s(%s)" % (name, ", ".join(values)), result), None
    # }}}

    # {{{ Operations
    def write_overload(self, owner, operation, native, extension):
        """ The native of one overload of an operation : conversions, checks, call """
        what = "%s.%s" % (owner, operation.name)
        kinds = [self.kind(argument.type, "%s(%s)" % (what, argument.name)) for argument in operation.args]
        lines = []
        conversions = []
        late = []

        for index, (argument, kind) in enumerate(zip(operation.args, kinds)):
            declaration = self.declare(argument, kind)
            lines.append(declaration % index if "%d" in declaration else declaration)
            conversion = self.convert(argument, kind, index, what)

            if conversion:
                # The bytes of a buffer are read last : what converts the other arguments can run JS
                (late if kind.kind in ("bytes", "list") else conversions).extend(conversion)

        conversions += late

        if conversions:
            lines += ["", "if (!" + ("\n        || !".join(conversions)) + ") {", "    return false;", "}"]

        lost = self.lost_result(operation, operation.type, what)
        by_hand = self.rule("BY_HAND", what, operation.name)
        call = None

        if not by_hand:
            call, reason = self.pair(operation, kinds, owner)

            if call is None:
                self.problem("%s : %s, and no rule says it's written by hand (BY_HAND)" % (what, reason))
                return []

        if not self.rule("WHEN_LOST", what, operation.name):
            lines += ["", lost, "", "if (this->isContextLost()) {", "    return true;", "}"]
        else:
            lines += ["", lost]

        if extension is not None and not self.rule("WHEN_LOST", what, operation.name):
            # An extension that was disabled (a context that was lost and restored) does nothing
            lines += ["", "if (!this->extensionEnabled(%d)) {" % extension,
                      "    this->generateError(WGL::INVALID_OPERATION, \"%s: the extension isn't enabled\");" % operation.name,
                      "    return true;", "}"]

        if not self.rule("NO_VALIDATION", what, operation.name):
            # A location is one of the program in use for what sets a uniform ; what reads one names its program
            checks = ["!this->validate(%s, \"%s\")" % (argument.name, operation.name)
                      for argument, kind in zip(operation.args, kinds)
                      if kind.kind == "object" and (kind.interface != "WebGLUniformLocation"
                                                    or operation.name.startswith("uniform"))]

            if checks:
                lines += ["", "if (" + "\n        || ".join(checks) + ") {", "    return true;", "}"]

        # WebGL : an offset or a size (GLintptr, GLsizeiptr) that is negative is an INVALID_VALUE,
        # which OpenGL can't tell once it's a pointer
        for argument, kind in zip(operation.args, kinds):
            if kind.kind == "number" and argument.type.name in ("GLintptr", "GLsizeiptr"):
                lines += ["", "if (%s < 0) {" % argument.name,
                          "    this->generateError(WGL::INVALID_VALUE, \"%s: %s is negative\");"
                          % (operation.name, argument.name),
                          "    return true;", "}"]

        # What WebGL asks that OpenGL doesn't : a method of the context that makes the error
        precondition = self.rule("PRECONDITIONS", what, operation.name)

        if precondition:
            lines += ["", "if (!this->%s) {" % rules.PRECONDITIONS[precondition], "    return true;", "}"]

        lines.append("")

        if call:
            expression, result = call

            for argument, kind in zip(operation.args, kinds):
                if kind.kind == "string":
                    lines += ["JS::UniqueChars %sChars = JS_EncodeStringToUTF8(cx, %s);" % (argument.name, argument.name),
                              "", "if (!%sChars) {" % argument.name, "    return false;", "}", ""]

            after = self.rule("AFTER", what, operation.name)

            if result == "void":
                lines.append("GL_CALL(this, %s);" % expression)

                if rules.DRAWS.match(operation.name):
                    lines.append("this->drew();")

                if after:
                    lines.append(rules.AFTER[after] + ";")
            else:
                returns = self.kind(operation.type, what)
                lines += ["%s result = 0;" % result, "", "GL_CALL_RET(this, %s, result);" % expression]

                if returns.kind == "bool":
                    lines.append("args.rval().setBoolean(result != 0);")
                else:
                    lines.append("args.rval().%s(result);" % returns.setter)

            lines += ["", "return true;"]
        else:
            cpp, give = self.returned(operation.type, what)
            values = ["cx"] + [argument.name for argument in operation.args]
            parameters = ["JSContext *cx"] + ["%s%s%s" % (kind.param, "" if kind.param.endswith(("*", "&")) else " ",
                                                         argument.name)
                                               for argument, kind in zip(operation.args, kinds)]
            declaration = "%s%s%s(%s);" % (cpp, "" if cpp.endswith("*") else " ", operation.name, ", ".join(parameters))

            # One method for the overloads of the two versions that take the same types, whatever their names
            signature = (operation.name,) + tuple(kind.param for kind in kinds)

            if signature not in self.by_hand_signatures:
                self.by_hand_signatures.add(signature)
                self.by_hand.append(declaration)

            expression = "this->%s(%s)" % (operation.name, ", ".join(values))

            if give is None:
                lines.append(expression + ";")

                if rules.DRAWS.match(operation.name):
                    lines.append("this->drew();")
            elif cpp == "JS::Value":
                lines += ["JS::RootedValue result(cx, %s);" % expression, ""]
            elif cpp in ("JSObject *", "JSString *"):
                lines += ["JS::Rooted<%s> result(cx, %s);" % (cpp, expression), ""]
            else:
                lines += ["%s result = %s;" % (cpp, expression), ""]

            # What is written by hand may throw (out of memory, what the IDL can't say)
            lines += ["", "if (JS_IsExceptionPending(cx)) {", "    return false;", "}"]

            if give:
                lines += ["", give]

            lines += ["", "return true;"]

        self.natives.append("bool %s(JSContext *cx, JS::CallArgs &args);" % native)
        self.source += ["bool WebGLContext::%s(JSContext *cx, JS::CallArgs &args)" % native, "{"]
        self.source += indent(lines) + ["}", ""]

        return kinds

    def category(self, kind):
        """ What tells the overloads apart : the kind of value JS gives """
        if kind.kind in ("bool", "number", "string"):
            return "primitive"
        if kind.kind in ("bytes", "list"):
            return "buffer"
        if kind.kind == "object":
            return kind.interface

        return "other"

    def write_operation(self, owner, name, overloads, prefix, extension):
        """ The native of an operation, which chooses between its overloads. Returns its name and its length """
        native = "%s%s" % (prefix, name)

        for operation in overloads:
            if any(argument.optional for argument in operation.args[:-1]) and len(overloads) > 1:
                pass

        if len(overloads) == 1:
            kinds = self.write_overload(owner, overloads[0], native, extension)

            return native, len([argument for argument in overloads[0].args if not argument.optional])

        # The overloads a number of arguments can be : as Web IDL chooses, by the count, then by one argument
        variants = []

        for index, operation in enumerate(overloads):
            kinds = self.write_overload(owner, operation, "%s_%d" % (native, index), extension)
            required = len([argument for argument in operation.args if not argument.optional])
            variants.append((required, len(operation.args), kinds, "%s_%d" % (native, index)))

        if not all(variant[2] or not overloads[i].args for i, variant in enumerate(variants)):
            return native, 0

        longest = max(variant[1] for variant in variants)
        shortest = min(variant[0] for variant in variants)
        lines = ["unsigned count = args.length() > %d ? %d : args.length();" % (longest, longest), ""]

        for count in range(shortest, longest + 1):
            candidates = [variant for variant in variants if variant[0] <= count <= variant[1]]

            if not candidates:
                continue

            lines.append("if (count == %d) {" % count)

            if len(candidates) == 1:
                lines.append("    return this->%s(cx, args);" % candidates[0][3])
            else:
                # The first argument whose kind differs for all of them
                position = None

                for index in range(count):
                    categories = [self.category(variant[2][index]) for variant in candidates]

                    if len(set(categories)) == len(categories):
                        position = index
                        break

                if position is None:
                    self.problem("%s.%s : its overloads with %d arguments can't be told apart" % (owner, name, count))
                    return native, shortest

                value = "args[%d]" % position
                ordered = sorted(candidates, key=lambda variant: {"buffer": 0, "other": 2, "primitive": 3}.get(
                    self.category(variant[2][position]), 1))
                nullable = [variant for variant in ordered if variant[2][position].nullable]

                if nullable:
                    lines += ["    if (%s.isNullOrUndefined()) {" % value,
                              "        return this->%s(cx, args);" % nullable[0][3], "    }", ""]

                for variant in ordered:
                    kind = variant[2][position]
                    category = self.category(kind)

                    if category == "buffer":
                        test = "WebGL::IsBuffer(%s)" % value
                    elif category == "primitive":
                        test = None
                    elif category == "other":
                        test = "%s.isObject()" % value
                    else:
                        test = "%s::InstanceOf(%s)" % (kind.cls, value)

                    if test is None or variant is ordered[-1]:
                        lines.append("    return this->%s(cx, args);" % variant[3])
                        break

                    lines += ["    if (%s) {" % test, "        return this->%s(cx, args);" % variant[3], "    }", ""]

            lines += ["}", ""]

        lines += ["JS_ReportErrorUTF8(cx, \"%s: no version of it takes %%u arguments\", args.length());" % name, "",
                  "return false;"]

        self.natives.append("bool %s(JSContext *cx, JS::CallArgs &args);" % native)
        self.source += ["bool WebGLContext::%s(JSContext *cx, JS::CallArgs &args)" % native, "{"]
        self.source += indent(lines) + ["}", ""]

        return native, shortest

    def write_methods(self, owner, table, prefix, wrapper, extension=None, share=None):
        """
            The natives of the operations of an interface, and the list of its
            methods. |share| : the mixin whose operations are the ones of
            another interface too : their natives are written once.
        """
        definition = self.idl.interfaces[owner]
        operations = {}
        specs = []

        for member in definition.members:
            if member.kind != "operation":
                continue

            key = self.rule("UNSUPPORTED", "%s.%s" % (owner, member.name), member.name)

            if key:
                continue

            operations.setdefault(member.name, []).append(member)

        self.source += ["// {{{ %s" % owner]

        for name, overloads in operations.items():
            mixins = set(operation.owner for operation in overloads)

            if share in mixins and len(mixins) > 1:
                self.problem("%s.%s : its overloads are in %s" % (owner, name, " and ".join(sorted(mixins))))

            if share in mixins and name in self.shared:
                native, length = self.shared[name]
            else:
                native, length = self.write_operation(owner, name, overloads, prefix, extension)

                if share in mixins:
                    self.shared[name] = (native, length)

            specs.append("    JS_FN(\"%s\", (%s<&WebGLContext::%s, %d>), %d, NIDIUM_JS_FNPROPS)," % (
                name, wrapper, native, length, length))

        self.source += ["static const JSFunctionSpec %s[] = {" % table] + specs + ["    JS_FS_END", "};", "// }}}", ""]

    def constants(self, owner):
        """ The constants of an interface : (name, value) """
        out = []

        for member in self.idl.interfaces[owner].members:
            if member.kind == "const":
                out.append((member.name, int(member.default, 0)))

        return out

    def write_constants(self, owner, table):
        items = self.constants(owner)

        self.source += ["static const WebGL::Constant %s[] = {" % table]
        self.source += ["    {\"%s\", %s}," % (name, "0x%X" % value if value >= 0 else str(value))
                        for name, value in items]
        self.source += ["    {nullptr, 0}", "};", ""]
    # }}}

    def generate(self):
        contexts = ["WebGLRenderingContext", "WebGL2RenderingContext"]
        extensions = []

        for name, definition in self.idl.interfaces.items():
            if "LegacyNoInterfaceObject" not in [ext[0] if isinstance(ext, (list, tuple)) else ext
                                                  for ext in (definition.ext or [])]:
                continue

            # The objects of an extension have no interface object either
            if definition.parent is not None or name.startswith("WebGL"):
                continue

            if self.rule("UNSUPPORTED_EXTENSIONS", name):
                continue

            if not self.rule("EXTENSIONS", name):
                self.problem("the extension %s has no rule (EXTENSIONS, or UNSUPPORTED_EXTENSIONS)" % name)
                continue

            extensions.append(name)

        # {{{ The constants, for C++
        values = {}
        header = ["/* Generated by tools/webgl/generate.py : the constants of the IDL of WebGL and of its extensions */",
                  "#ifndef binding_jswebglconstants_h__", "#define binding_jswebglconstants_h__", "",
                  "#include <cstdint>", "", "namespace Nidium {", "namespace Binding {", "namespace WGL {", ""]

        for owner in ["WebGLRenderingContext", "WebGL2RenderingContext"] + sorted(
                name for name, definition in self.idl.interfaces.items() if name not in (
                    "WebGLRenderingContext", "WebGL2RenderingContext")):
            for name, value in self.constants(owner):
                if name in values:
                    if values[name] != value:
                        self.problem("the constant %s is 0x%X and 0x%X (%s)" % (name, values[name], value, owner))
                    continue

                values[name] = value
                # The only one that isn't a GLenum : TIMEOUT_IGNORED, a GLint64 of -1
                header.append("constexpr uint32_t %s = 0x%X;" % (name, value) if value >= 0
                              else "constexpr int64_t %s = %d;" % (name, value))

        header += ["", "} // namespace WGL", "} // namespace Binding", "} // namespace Nidium", "", "#endif", ""]
        # }}}

        self.source += [
            "/* Generated by tools/webgl/generate.py from the IDL of WebGL : see there, and rules.py */",
            "#include \"Binding/JSWebGL.h\"", "#include \"Binding/JSWebGLCall.h\"", "",
            "namespace Nidium {", "namespace Binding {", ""]

        for index, name in enumerate(contexts):
            for member in self.idl.interfaces[name].members:
                if member.kind == "attribute" and not self.rule("ATTRIBUTES", member.name):
                    self.problem("the attribute %s.%s has no rule (ATTRIBUTES)" % (name, member.name))

            # WebGLRenderingContextBase is what the two versions share : one native for both
            self.write_methods(name, "k%sMethods" % name, "JS_" if index == 0 else "JS2_",
                               "WebGL::Native" if index == 0 else "WebGL::Native2", share="WebGLRenderingContextBase")
            self.write_constants(name, "k%sConstants" % name)

        for index, name in enumerate(extensions):
            self.write_methods(name, "k%s_Methods" % name, "JSExt_%s_" % name, "WebGL::ExtensionNative<%d>::Call" % index,
                               extension=index)
            self.write_constants(name, "k%s_Constants" % name)

        # {{{ The tables
        self.source += ["// {{{ Tables"]

        for name in contexts:
            self.source += ["const JSFunctionSpec *WebGLContext::%sMethods()" % name[:-len("RenderingContext")], "{",
                            "    return k%sMethods;" % name, "}", "",
                            "const WebGL::Constant *WebGLContext::%sConstants()" % name[:-len("RenderingContext")], "{",
                            "    return k%sConstants;" % name, "}", ""]

        self.source += ["static const WebGL::ExtensionInfo kExtensions[] = {"]

        for name in extensions:
            rule = rules.EXTENSIONS[name]
            versions = rule.get("versions", self.versions(name))
            names = lambda key: ", ".join(["\"%s\"" % need for need in rule.get(key, [])] + ["nullptr"])
            # What a context of WebGL 2 needs is the same unless the rule says otherwise
            needs2 = names("gl2" if "gl2" in rule else "gl")
            self.source.append("    {\"%s\", %d, {%s}, {%s}, {%s}, k%s_Constants, k%s_Methods}," % (
                name, versions, names("gl"), needs2, names("also"), name, name))

        self.source += ["};", "", "const WebGL::ExtensionInfo *WebGLContext::Extensions(size_t *count)", "{",
                        "    *count = %d;" % len(extensions), "", "    return kExtensions;", "}", "// }}}", "",
                        "} // namespace Binding", "} // namespace Nidium", ""]
        # }}}

        declarations = ["/* Generated by tools/webgl/generate.py : included in the class WebGLContext */", "",
                        "/* The natives, which convert what JS gives as the IDL says */"]
        declarations += self.natives
        declarations += ["", "/* Written by hand (JSWebGL.cpp, JSWebGL2.cpp) : what the natives call with the converted arguments */"]
        declarations += self.by_hand
        declarations += ["", "static const JSFunctionSpec *WebGLMethods();", "static const WebGL::Constant *WebGLConstants();"]

        declarations += ["static const JSFunctionSpec *WebGL2Methods();",
                         "static const WebGL::Constant *WebGL2Constants();"]
        declarations += ["static const WebGL::ExtensionInfo *Extensions(size_t *count);", ""]

        # A rule nothing used is a mistake, or something that left the IDL
        for table_name in rules.TABLES:
            for key in getattr(rules, table_name):
                if (table_name, key) not in self.used_rules:
                    self.problem("the rule %s[%r] isn't used" % (table_name, key))

        if self.problems:
            raise Failure("\n".join("webgl: " + problem for problem in self.problems))

        # {{{ The functions of ANGLE nothing declares yet
        entry_points = ["/* Generated by tools/webgl/generate.py from the headers of ANGLE (entry_points_gles_*) */",
                        "#ifndef binding_jswebglentrypoints_h__", "#define binding_jswebglentrypoints_h__", "",
                        "extern \"C\" {"]

        for name in rules.GL_BY_HAND:
            if name not in self.functions:
                self.problem("GL_BY_HAND : ANGLE has no GL_%s()" % name)

        # All of OpenGL ES 3.0 (WebGL 2), and of the extensions what is called
        for name in sorted(self.gl_used | self.es3 | set(name for name in rules.GL_BY_HAND if name in self.functions)):
            if name in self.declared:
                continue

            result, parameters = self.functions[name]
            entry_points.append("%s GL_%s(%s);" % (result, name, ", ".join(
                "%s%s%s" % (ctype, "" if ctype.endswith("*") else " ", pname) for ctype, pname in parameters)))

        entry_points += ["}", "", "#endif", ""]
        # }}}

        if self.problems:
            raise Failure("\n".join("webgl: " + problem for problem in self.problems))

        return {"JSWebGLConstants.h": header, "JSWebGLMethods.inc": declarations, "JSWebGLGenerated.cpp": self.source,
                "JSWebGLEntryPoints.h": entry_points}

    def versions(self, name):
        """ The versions of WebGL an extension is for, as its extension.xml says : 1, 2 or 3 (both) """
        return self.extension_versions.get(name, 3)


def gl_functions(angle):
    """
        The functions of OpenGL ANGLE has : name -> (what it returns, [(type, name) of each parameter]),
        the names of the ones cmake/angle/entry_points.py declares for everybody (OpenGL ES 2.0),
        and the ones of OpenGL ES 3.0
    """
    functions = {}
    declared = set()
    es3 = set()

    for header in GL_HEADERS:
        with open(os.path.join(angle, "src/libGLESv2", header), encoding="utf-8") as source:
            content = source.read()

        for match in re.finditer(r"^ANGLE_EXPORT\s+(.+?)\s*GL_APIENTRY\s+GL_(\w+)\(([^;]*)\);", content, re.M | re.S):
            result, name, text = match.group(1), match.group(2), " ".join(match.group(3).split())
            parameters = []

            for parameter in ([] if text in ("", "void") else text.split(",")):
                found = re.match(r"^(.*?)(\w+)$", parameter.strip())
                parameters.append((found.group(1).strip(), found.group(2)))

            functions[name] = (" ".join(result.split()), parameters)

            if header == GL_HEADERS[0]:
                declared.add(name)
            elif header == GL_HEADERS[1]:
                es3.add(name)

    if not functions:
        raise Failure("webgl: no function of OpenGL found in the headers of ANGLE")

    return functions, declared, es3


def main(argv):
    if len(argv) != 4:
        sys.stderr.write(__doc__)
        return 2

    text = ""

    for name in IDL_FILES:
        with open(os.path.join(argv[1], name), encoding="utf-8") as source:
            text += source.read() + "\n"

    try:
        generator = Generator(webidl.parse(text, "webgl"), *gl_functions(argv[2]))
        # The versions of each extension are in the comments update_idl.py writes
        generator.extension_versions = {}

        for match in re.finditer(r"^// \{\{\{ (\w+) \(\w+, WebGL ([^)]*)\)$", text, re.M):
            versions = match.group(2)
            generator.extension_versions[match.group(1)] = (1 if "1.0" in versions else 0) | (2 if "2.0" in versions else 0)

        files = generator.generate()
    except (Failure, SyntaxError) as failure:
        sys.stderr.write("%s\n" % failure)
        return 1

    os.makedirs(argv[3], exist_ok=True)

    for name, lines in files.items():
        with open(os.path.join(argv[3], name), "w", encoding="utf-8") as target:
            target.write("\n".join(lines))

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
