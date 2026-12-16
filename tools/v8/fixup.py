#!/usr/bin/env python3
"""
Applies what the compiler says of a source converted by port.py, where the
fix is the same each time: a handle tested as a pointer, the context of a
method that is m_Cx, null returned for a handle.

    tools/v8/fixup.py build.log     (the output of the build)
"""
import re
import sys
from collections import defaultdict

ERROR = re.compile(r"^(/[^:]+):(\d+):(\d+): error: (.*)$")


def main():
    fixes = defaultdict(dict)

    for line in open(sys.argv[1], errors="replace"):
        m = ERROR.match(line.rstrip())
        if not m:
            continue

        path, row, col, message = m.group(1), int(m.group(2)), int(m.group(3)), m.group(4)
        fixes[path].setdefault(row, []).append((col, message))

    total = 0

    for path, rows in fixes.items():
        # What a generator wrote is fixed in the generator : the next build writes it again
        if "/build/" in path or "/gen/" in path:
            print("generated, not fixed: %s (%d lines)" % (path, len(rows)))
            continue

        lines = open(path).read().split("\n")

        for row, errors in rows.items():
            line = lines[row - 1]
            before = line

            # From the right, so that the columns of the others stay
            for col, message in sorted(errors, reverse=True):
                i = col - 1

                if "use of undeclared identifier 'cx'" in message:
                    line = re.sub(r"\bcx\b", "m_Cx", line)
                elif "not contextually convertible to 'bool'" in message and "v8::Local" in message:
                    m = re.compile(r"[\w\.]+(?:->\w+)*").match(line, i)
                    if m and not line[m.end():].startswith("("):
                        name = m.group(0)
                        if i > 0 and line[i - 1] == "!":
                            line = line[:i - 1] + name + ".IsEmpty()" + line[m.end():]
                        else:
                            line = line[:i] + "!" + name + ".IsEmpty()" + line[m.end():]
                elif "invalid argument type 'v8::Local" in message and line[i:i + 1] == "!":
                    m = re.compile(r"!([\w\.]+(?:->\w+)*)").match(line, i)
                    if m and not line[m.end():].startswith("("):
                        line = line[:i] + m.group(1) + ".IsEmpty()" + line[m.end():]
                elif "to function return type 'v8::Local" in message and re.search(r"return (nullptr|NULL);", line):
                    line = re.sub(r"return (nullptr|NULL);", "return {};", line)
                elif re.search(r"assigning to 'v8::Local<v8::\w+> \*' from incompatible type", message):
                    line = re.sub(r"^(\s*)(\w+) = ", r"\1*\2 = ", line)
                elif re.search(r"no viable conversion from 'v8::Local<v8::(\w+)>' to 'v8::Local<v8::\1> \*'", message):
                    line = line[:i] + "&" + line[i:]
                elif "is a pointer; did you mean to use '->'" in message and line[i:].startswith(".IsEmpty()"):
                    m = re.search(r"(!?)([\w\.]+(?:->\w+)*)$", line[:i])
                    if m:
                        name = m.group(2)
                        negated = m.group(1) == "!"
                        line = line[:m.start()] + (name if negated else "!" + name) + line[i + len(".IsEmpty()"):]
                elif "no member named 'get' in 'JSAutoByteString'" in message and line[i:].startswith("get()"):
                    line = line[:i] + "ptr()" + line[i + 5:]
                elif "'JSAutoByteString' is not contextually convertible to 'bool'" in message:
                    m = re.compile(r"\w+").match(line, i)
                    if m:
                        line = line[:m.end()] + ".ptr()" + line[m.end():]
                elif "invalid argument type 'JSAutoByteString'" in message and line[i:i + 1] == "!":
                    m = re.compile(r"!\w+").match(line, i)
                    if m:
                        line = line[:m.end()] + ".ptr()" + line[m.end():]
                elif re.search(r"no member named 'set(Null|Undefined)' in 'JSHeap<", message):
                    line = re.sub(r"\.set(Null|Undefined)\(\)", ".reset()", line)
                elif re.search(r"no member named 'setNull' in 'v8::Local<v8::Value>'", message) \
                        and re.match(r"\s*vp\.setNull\(\);$", line):
                    # The value of a setter is only read
                    line = ""
                elif re.search(r"no member named 'get' in 'v8::Local<", message) and line[i:].startswith("get()"):
                    m = re.search(r"(!?)([\w]+(?:(?:->|\.)\w+)*)\.$", line[:i])
                    if m and m.group(1) == "!":
                        line = line[:m.start()] + m.group(2) + ".IsEmpty()" + line[i + 5:]
                    elif m and re.search(r"(if|while) \($|&& $|\|\| $", line[:m.start()]):
                        line = line[:m.start()] + "!" + m.group(2) + ".IsEmpty()" + line[i + 5:]
                    elif m:
                        line = line[:i - 1] + line[i + 5:]
                elif "no member named 'append' in 'std::vector<v8::Local<v8::Value>>'" in message:
                    line = re.sub(r"if \(!(\w+)\.append\((.*)\)\) \{$", r"\1.push_back(\2); if (false) {", line)
                elif "no viable overloaded '='" in message or "no viable conversion from 'std::nullptr_t' to 'v8::Local" in message:
                    line = re.sub(r"(\w+) = (nullptr|NULL);", r"\1 = {};", line)

            if line != before:
                lines[row - 1] = line
                total += 1

        open(path, "w").write("\n".join(lines))

    print("%d lines fixed" % total)


if __name__ == "__main__":
    main()
