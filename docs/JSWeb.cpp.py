# Copyright 2026 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

from dokumentor import *

ClassDoc("URL", """A URL and its components, as on the web (https://url.spec.whatwg.org).

The components are `href`, `origin` (read-only), `protocol`, `username`, `password`, `host`, `hostname`, `port`, `pathname`, `search` and `hash`. Setting one changes the URL; a value that isn't valid for a component is ignored. `searchParams` is the `URLSearchParams` of the query: changing it changes the URL.

`URL.canParse(url, base)` tells if a URL is valid, and `URL.parse(url, base)` returns null instead of throwing.""",
    SeesDocs("URLSearchParams"),
    [ExampleDoc("""var url = new URL("../list?page=2#top", "https://example.org/app/index.nml");
console.log(url.href); // https://example.org/list?page=2#top
url.searchParams.set("page", "3");
url.hash = "";
console.log(String(url)); // https://example.org/list?page=3""")],
    products=["Frontend", "Server"])

ConstructorDoc("URL", "Parse a URL. A `TypeError` is thrown when it isn't valid.",
    SeesDocs("URLSearchParams"),
    [ExampleDoc("""var url = new URL("https://example.org:8080/a/b");
console.log(url.host, url.pathname);""")],
    [ParamDoc("url", "The URL, absolute or relative to `base`", "string", NO_Default, IS_Obligated),
     ParamDoc("base", "What a relative URL is relative to", "string", NO_Default, IS_Optional)])

ClassDoc("URLSearchParams", """The parameters of a query string (`a=1&b=2`), as on the web.

Methods: `append(name, value)`, `set(name, value)`, `get(name)`, `getAll(name)`, `has(name)`, `delete(name)`, `sort()`, `forEach(callback)`, `keys()`, `values()`, `entries()`, `toString()`, and the `size` property. The object can be iterated: each item is a `[name, value]` pair.""",
    SeesDocs("URL"),
    [ExampleDoc("""var params = new URLSearchParams("q=nidium&lang=en");
params.append("page", "2");
for (var [name, value] of params) {
    console.log(name, value);
}
console.log(params.toString()); // q=nidium&lang=en&page=2""")],
    products=["Frontend", "Server"])

ConstructorDoc("URLSearchParams", "Create the parameters from a query string, an object or a list of pairs.",
    SeesDocs("URL"),
    [ExampleDoc("""var params = new URLSearchParams({q: "a b", n: "1"});
console.log(params.toString()); // q=a+b&n=1""")],
    [ParamDoc("init", "A query string (with or without its `?`), an object, or an array of `[name, value]` pairs", "string|object|array", NO_Default, IS_Optional)])

ClassDoc("TextEncoder", """Encode strings in UTF-8.

`encode(string)` returns a `Uint8Array`. `encodeInto(string, array)` writes in an existing `Uint8Array` and returns `{read, written}`: the code units of the string that were read, and the bytes written (a character is never cut).""",
    SeesDocs("TextDecoder"),
    [ExampleDoc("""var bytes = new TextEncoder().encode("h\\u00e9llo");
console.log(bytes.length); // 6""")],
    products=["Frontend", "Server"])

ClassDoc("TextDecoder", """Decode UTF-8 bytes (an `ArrayBuffer` or a typed array) to a string. UTF-8 is the only encoding.

Invalid bytes become U+FFFD, or throw a `TypeError` with the `fatal` option. A byte order mark at the start is removed unless the `ignoreBOM` option is set. `decode(bytes, {stream: true})` keeps a character cut at the end of the bytes for the next call.""",
    SeesDocs("TextEncoder"),
    [ExampleDoc("""var decoder = new TextDecoder();
console.log(decoder.decode(new Uint8Array([104, 195, 169, 108, 108, 111])));""")],
    products=["Frontend", "Server"])

ConstructorDoc("TextDecoder", "Create a decoder. A `RangeError` is thrown for another encoding than UTF-8.",
    SeesDocs("TextEncoder"),
    [ExampleDoc("""var decoder = new TextDecoder("utf-8", {fatal: true});""")],
    [ParamDoc("label", "The encoding", "string", "utf-8", IS_Optional),
     ParamDoc("options", "`fatal` and `ignoreBOM`", "object", NO_Default, IS_Optional)])
