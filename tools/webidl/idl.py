"""
    A parser for the part of Web IDL that the specifications nidium generates
    bindings from use : webgpu.idl (tools/webgpu), webgl.idl, webgl2.idl and
    the extensions of WebGL (tools/webgl).

    parse(text) returns an Idl : interfaces (their partial definitions and the
    mixins they include merged), dictionaries, enums, typedefs and namespaces.
    Whatever isn't understood is a SyntaxError : a newer file that uses
    something else of the language must not be read wrong.
"""

import re

TOKEN = re.compile(r"""
    (?P<space>\s+|//[^\n]*|/\*.*?\*/)
  | (?P<string>"[^"]*")
  | (?P<number>-?(?:0[xX][0-9a-fA-F]+|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?))
  | (?P<name>[A-Za-z_][A-Za-z0-9_]*)
  | (?P<punct>[{}()\[\]<>,;:=?])
""", re.S | re.X)

# What a type made of several words starts with
INTEGERS = ("unsigned long long", "unsigned long", "unsigned short", "long long", "long", "short", "octet", "byte")
FLOATS = ("unrestricted double", "unrestricted float", "double", "float")
STRINGS = ("DOMString", "USVString", "ByteString")


class Type:
    """
        name : a word ("GPUBuffer", "unsigned long", "sequence", "union"...)
        args : the types of a union, or the ones between < and >
        ext : its extended attributes (EnforceRange, Clamp...)
    """
    def __init__(self, name, args=(), nullable=False, ext=()):
        self.name = name
        self.args = list(args)
        self.nullable = nullable
        self.ext = list(ext)

    def __str__(self):
        if self.name == "union":
            text = "(" + " or ".join(str(arg) for arg in self.args) + ")"
        elif self.args:
            text = self.name + "<" + ", ".join(str(arg) for arg in self.args) + ">"
        else:
            text = self.name

        return text + ("?" if self.nullable else "")

    def with_(self, nullable=False, ext=()):
        return Type(self.name, self.args, self.nullable or nullable, self.ext + list(ext))


class Member:
    """
        kind : "attribute", "operation", "const", "constructor", "setlike" (interfaces),
               "member" (dictionaries)
    """
    def __init__(self, kind, name, type=None, **more):
        self.kind = kind
        self.name = name
        self.type = type
        self.args = more.get("args", [])
        self.readonly = more.get("readonly", False)
        self.required = more.get("required", False)
        self.optional = more.get("optional", False)
        # None, or the text of the default value : a number, "a string" with its quotes,
        # true, false, null, {}, []
        self.default = more.get("default")
        self.ext = more.get("ext", [])
        # The interface or mixin it was written in
        self.owner = more.get("owner")


class Definition:
    def __init__(self, kind, name, parent=None):
        self.kind = kind
        self.name = name
        self.parent = parent
        self.members = []
        self.ext = []


class Idl:
    def __init__(self):
        self.interfaces = {}
        self.mixins = {}
        self.dictionaries = {}
        self.enums = {}
        self.typedefs = {}
        self.namespaces = {}
        self.includes = []

    def resolve(self, type):
        """ The type a typedef stands for, with what was added along the way """
        seen = set()

        while type.name in self.typedefs and not type.args:
            if type.name in seen:
                raise SyntaxError("typedef %s refers to itself" % type.name)

            seen.add(type.name)
            type = self.typedefs[type.name].with_(type.nullable, type.ext)

        return type

    def dictionary_members(self, name):
        """ The members of a dictionary, the ones of its parents first """
        definition = self.dictionaries[name]
        members = self.dictionary_members(definition.parent) if definition.parent else []

        return members + definition.members


class Parser:
    def __init__(self, text, source="idl"):
        self.source = source
        self.tokens = []
        pos = 0

        while pos < len(text):
            match = TOKEN.match(text, pos)

            if not match:
                line = text.count("\n", 0, pos) + 1
                raise SyntaxError("%s:%d: unexpected %r" % (source, line, text[pos:pos + 20]))

            if match.lastgroup != "space":
                self.tokens.append((match.lastgroup, match.group(), text.count("\n", 0, pos) + 1))

            pos = match.end()

        self.pos = 0

    # {{{ Tokens
    def peek(self, ahead=0):
        if self.pos + ahead < len(self.tokens):
            return self.tokens[self.pos + ahead][1]

        return None

    def fail(self, expected):
        if self.pos < len(self.tokens):
            kind, text, line = self.tokens[self.pos]
            raise SyntaxError("%s:%d: %s expected, got %r" % (self.source, line, expected, text))

        raise SyntaxError("%s: %s expected at the end" % (self.source, expected))

    def next(self):
        if self.pos >= len(self.tokens):
            self.fail("something")

        self.pos += 1

        return self.tokens[self.pos - 1][1]

    def accept(self, text):
        if self.peek() == text:
            self.pos += 1
            return True

        return False

    def expect(self, text):
        if not self.accept(text):
            self.fail(repr(text))

    def name(self):
        if self.pos >= len(self.tokens) or self.tokens[self.pos][0] != "name":
            self.fail("a name")

        return self.next()
    # }}}

    # {{{ Types and values
    def extended_attributes(self):
        """ [A, B=C, D=(E, F)] : a list of the texts between the commas """
        found = []

        if not self.accept("["):
            return found

        depth, current = 0, []

        while True:
            token = self.next()

            if token in "([":
                depth += 1
            elif token == ")" or (token == "]" and depth > 0):
                depth -= 1
            elif token == "]" or (token == "," and depth == 0):
                found.append("".join(current))
                current = []

                if token == "]":
                    return found

                continue

            current.append(token)

    def type(self):
        ext = self.extended_attributes()

        if self.accept("("):
            args = [self.type()]

            while self.accept("or"):
                args.append(self.type())

            self.expect(")")
            found = Type("union", args)
        else:
            found = None

            for words in INTEGERS + FLOATS:
                parts = words.split(" ")

                if [self.peek(i) for i in range(len(parts))] == parts:
                    self.pos += len(parts)
                    found = Type(words)
                    break

            if not found:
                found = Type(self.name())

                if self.accept("<"):
                    found.args.append(self.type())

                    while self.accept(","):
                        found.args.append(self.type())

                    self.expect(">")

        found.ext = ext
        found.nullable = self.accept("?")

        return found

    def default(self):
        token = self.next()

        if token == "{":
            self.expect("}")
            return "{}"

        if token == "[":
            self.expect("]")
            return "[]"

        if token[0] in '"-.0123456789' or token in ("true", "false", "null"):
            return token

        self.pos -= 1
        self.fail("a default value")

    def arguments(self):
        args = []
        self.expect("(")

        while not self.accept(")"):
            # What is written before an argument is about its type ([Clamp], [AllowShared]...)
            ext = self.extended_attributes()
            optional = self.accept("optional")
            type = self.type().with_(ext=ext)
            name = self.name()
            default = self.default() if self.accept("=") else None
            args.append(Member("argument", name, type, optional=optional, default=default, ext=ext))

            if self.peek() != ")":
                self.expect(",")

        return args
    # }}}

    # {{{ Definitions
    def interface_member(self, owner):
        ext = self.extended_attributes()

        if self.accept("const"):
            type = self.type()
            name = self.name()
            self.expect("=")
            member = Member("const", name, type, default=self.next())
        elif self.accept("constructor"):
            member = Member("constructor", "constructor", args=self.arguments())
        else:
            readonly = self.accept("readonly")

            if self.accept("attribute"):
                type = self.type()
                member = Member("attribute", self.name(), type, readonly=readonly)
            elif self.accept("setlike"):
                self.expect("<")
                member = Member("setlike", "setlike", self.type(), readonly=readonly)
                self.expect(">")
            elif readonly:
                self.fail("attribute")
            else:
                type = self.type()
                name = self.name()
                member = Member("operation", name, type, args=self.arguments())

        self.expect(";")
        member.ext = ext
        member.owner = owner

        return member

    def block(self, definition, read):
        self.expect("{")

        while not self.accept("}"):
            definition.members.append(read())

        self.expect(";")

    def parse(self):
        idl = Idl()

        while self.pos < len(self.tokens):
            ext = self.extended_attributes()
            partial = self.accept("partial")
            word = self.name()

            if word == "interface":
                mixin = self.accept("mixin")
                name = self.name()
                table = idl.mixins if mixin else idl.interfaces
                definition = table.get(name)

                if definition is None:
                    definition = table[name] = Definition("mixin" if mixin else "interface", name)
                elif not partial and definition.ext is not None:
                    # A partial interface can come before the interface
                    pass

                if self.accept(":"):
                    definition.parent = self.name()

                if not partial:
                    definition.ext = ext

                self.block(definition, lambda: self.interface_member(name))
            elif word == "dictionary" and not partial:
                name = self.name()
                definition = idl.dictionaries[name] = Definition("dictionary", name)

                if self.accept(":"):
                    definition.parent = self.name()

                def member():
                    # As for an argument
                    ext = self.extended_attributes()
                    required = self.accept("required")
                    type = self.type().with_(ext=ext)
                    name = self.name()
                    default = self.default() if self.accept("=") else None
                    self.expect(";")

                    return Member("member", name, type, required=required, default=default, ext=ext,
                                  owner=definition.name)

                self.block(definition, member)
            elif word == "enum" and not partial:
                name = self.name()
                values = idl.enums[name] = []
                self.expect("{")

                while not self.accept("}"):
                    value = self.next()

                    if value[0] != '"':
                        self.pos -= 1
                        self.fail("a string")

                    values.append(value[1:-1])

                    if self.peek() != "}":
                        self.expect(",")

                self.expect(";")
            elif word == "typedef" and not partial:
                type = self.type()
                idl.typedefs[self.name()] = type
                self.expect(";")
            elif word == "namespace" and not partial:
                name = self.name()
                definition = idl.namespaces[name] = Definition("namespace", name)
                self.block(definition, lambda: self.interface_member(name))
            elif self.peek() == "includes" and not partial and not ext:
                self.next()
                idl.includes.append((word, self.name()))
                self.expect(";")
            else:
                self.pos -= 1
                self.fail("a definition")

        # The members of a mixin are the ones of what includes it
        for target, mixin in idl.includes:
            if mixin not in idl.mixins:
                raise SyntaxError("%s: %s includes %s, which isn't defined" % (self.source, target, mixin))

            if target in idl.interfaces:
                idl.interfaces[target].members += idl.mixins[mixin].members

        return idl
    # }}}


def parse(text, source="idl"):
    """ |source| : the name of the file, for the errors """
    return Parser(text, source).parse()
