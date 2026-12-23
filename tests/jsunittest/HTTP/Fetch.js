/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// fetch(), Headers, Request and Response (src/Embed/additions/fetch.js), against the tests server and the
// files of the tests. An async test gives next() once its promise settled, and fails with what it threw.

function fetchTest(name, fn, timeout = 5000) {
    Tests.registerAsync(name, function(next) {
        fn().then(() => next(), (e) => {
            // Thrown from a callback : the runner fails the test that runs
            setTimeout(() => { throw e; }, 0);
        });
    }, timeout);
}

async function rejects(promise, check, message) {
    let error = null;

    try {
        await promise;
    } catch (e) {
        error = e;
    }

    Assert(error !== null, message + " : it didn't reject");
    check(error);
}

fetchTest("fetch() : a text", async function() {
    const response = await fetch(HTTP_TEST_URL + "/hello");

    Assert(response instanceof Response);
    Assert.strictEqual(response.ok, true);
    Assert.strictEqual(response.status, 200);
    Assert.strictEqual(response.statusText, "OK");
    Assert.strictEqual(response.type, "basic");
    Assert.strictEqual(response.redirected, false);
    Assert.strictEqual(response.url, HTTP_TEST_URL + "/hello");
    Assert.strictEqual(response.headers.get("Server"), "Nidium tests server");
    Assert.strictEqual(response.bodyUsed, false);
    Assert.strictEqual(await response.text(), "Hello World !");
    Assert.strictEqual(response.bodyUsed, true);
});

fetchTest("fetch() : JSON, UTF-8 and bytes", async function() {
    const json = await fetch(HTTP_TEST_URL + "/json");

    Assert.strictEqual(json.headers.get("content-type"), "application/json");
    Assert.deepEqual(await json.json(), { hello: "world" });

    Assert.strictEqual(await (await fetch(HTTP_TEST_URL + "/utf8")).text(), "♥ nidium ♥");

    // An image is bytes, whatever its type says
    const bytes = await (await fetch(HTTP_TEST_URL + "/image")).bytes();

    Assert(bytes instanceof Uint8Array);
    Assert.deepEqual(Array.from(bytes.slice(0, 4)), [0x89, 0x50, 0x4e, 0x47], "the signature of a PNG");

    const buffer = await (await fetch(HTTP_TEST_URL + "/image")).arrayBuffer();

    Assert(buffer instanceof ArrayBuffer);
    Assert.strictEqual(buffer.byteLength, bytes.byteLength);
});

fetchTest("fetch() : a status that isn't a success is a response", async function() {
    const response = await fetch(HTTP_TEST_URL + "/404");

    Assert.strictEqual(response.ok, false);
    Assert.strictEqual(response.status, 404);
    Assert.strictEqual(response.statusText, "Not Found");
});

fetchTest("fetch() : methods, bodies and headers", async function() {
    // The method in capitals, the body as UTF-8
    Assert.strictEqual(await (await fetch(HTTP_TEST_URL + "/method", { method: "post", body: "é" })).text(),
                       "POST é");
    Assert.strictEqual(await (await fetch(HTTP_TEST_URL + "/method", { method: "PUT",
                                                                         body: new Uint8Array([104, 105]) })).text(),
                       "PUT hi");

    // The echo gives back the headers it got, and the body
    const echo = await fetch(HTTP_TEST_URL + "/echo", {
        method: "POST",
        headers: { "X-Test": "one", "x-other": "two" },
        body: new URLSearchParams({ a: "1", b: "é" })
    });

    Assert.strictEqual(echo.headers.get("x-test"), "one");
    Assert.strictEqual(echo.headers.get("x-other"), "two");
    Assert.strictEqual(echo.headers.get("content-type"), "application/x-www-form-urlencoded;charset=UTF-8");
    Assert.strictEqual(echo.headers.get("accept"), "*/*");
    Assert.strictEqual(await echo.text(), "a=1&b=%C3%A9");

    const text = await fetch(HTTP_TEST_URL + "/echo", { method: "POST", body: "hello" });

    Assert.strictEqual(text.headers.get("content-type"), "text/plain;charset=UTF-8");
    Assert.strictEqual(text.headers.get("request-content-length"), "5");

    // A Request given to fetch()
    const request = new Request(HTTP_TEST_URL + "/method", { method: "DELETE", body: "x" });

    Assert.strictEqual(await (await fetch(request)).text(), "DELETE x");
    // As in a browser, the body of the Request went to the request that was sent
    Assert.strictEqual(request.bodyUsed, true, "fetch() takes the body");
});

fetchTest("fetch() : redirections", async function() {
    const to = encodeURIComponent(HTTP_TEST_URL + "/hello");
    const followed = await fetch(HTTP_TEST_URL + "/redirect?to=" + to);

    Assert.strictEqual(followed.status, 200);
    Assert.strictEqual(followed.redirected, true);
    Assert.strictEqual(followed.url, HTTP_TEST_URL + "/hello");
    Assert.strictEqual(await followed.text(), "Hello World !");

    await rejects(fetch(HTTP_TEST_URL + "/redirect?to=" + to, { redirect: "error" }),
                  (e) => Assert(e instanceof TypeError, `${e}`), "redirect: error");

    const manual = await fetch(HTTP_TEST_URL + "/redirect?to=" + to, { redirect: "manual" });

    Assert.strictEqual(manual.type, "opaqueredirect");
    Assert.strictEqual(manual.status, 0);
});

fetchTest("fetch() : network errors are TypeErrors", async function() {
    await rejects(fetch("http://127.0.0.1:1245/"), (e) => {
        Assert(e instanceof TypeError, `${e}`);
        Assert(e.cause && typeof e.cause.error == "string", "the error of HTTP is the cause");
    }, "a port nothing listens on");

    // The certificate of the tests server is its own
    await rejects(fetch(HTTP_TEST_SECURE_URL + "/hello"), (e) => Assert(e instanceof TypeError, `${e}`),
                  "a certificate that isn't valid");

    await rejects(fetch("ftp://example.org/"), (e) => Assert(e instanceof TypeError, `${e}`), "ftp:");
    await rejects(fetch("http://u:p@127.0.0.1/"), (e) => Assert(e instanceof TypeError, `${e}`), "credentials");
    await rejects(fetch(HTTP_TEST_URL + "/hello", { body: "x" }), (e) => Assert(e instanceof TypeError, `${e}`),
                  "a GET with a body");
}, 10000);

fetchTest("fetch() : aborted", async function() {
    // The progress of the tests server takes half a second
    const controller = new AbortController();
    const pending = fetch(HTTP_TEST_URL + "/progress", { signal: controller.signal });

    setTimeout(() => controller.abort(), 50);
    await rejects(pending, (e) => Assert.strictEqual(e.name, "AbortError"), "aborted while it loads");

    const before = new AbortController();

    before.abort("mine");
    await rejects(fetch(HTTP_TEST_URL + "/hello", { signal: before.signal }),
                  (e) => Assert.strictEqual(e, "mine"), "aborted before, with its reason");

    await rejects(fetch(HTTP_TEST_URL + "/progress", { signal: AbortSignal.timeout(50) }),
                  (e) => Assert.strictEqual(e.name, "TimeoutError"), "AbortSignal.timeout()");

    // The HTTP that was stopped doesn't settle it again : a request after works
    Assert.strictEqual(await (await fetch(HTTP_TEST_URL + "/hello")).text(), "Hello World !");
});

fetchTest("fetch() : a body is read once, a clone has its own", async function() {
    const response = await fetch(HTTP_TEST_URL + "/hello");
    const copy = response.clone();

    Assert.strictEqual(await response.text(), "Hello World !");
    await rejects(response.text(), (e) => Assert(e instanceof TypeError, `${e}`), "read twice");
    Assert.throws(() => response.clone(), TypeError);
    Assert.strictEqual(await copy.text(), "Hello World !");
    Assert.throws(() => response.headers.set("x", "y"), TypeError, "the headers of a response are immutable");
});

fetchTest("fetch() : the files of the application and data: URLs", async function() {
    // Relative to the directory of the application (the one of unittests.nml)
    const png = await fetch("images/colors.png");

    Assert.strictEqual(png.status, 200);
    Assert.strictEqual(png.headers.get("content-type"), "image/png");

    const bytes = await png.bytes();

    Assert.strictEqual(png.headers.get("content-length"), `${bytes.byteLength}`);
    Assert.deepEqual(Array.from(bytes.slice(1, 4)), [0x50, 0x4e, 0x47]);

    const head = await fetch("images/colors.png", { method: "HEAD" });

    Assert.strictEqual((await head.bytes()).byteLength, 0);

    await rejects(fetch("images/does-not-exist.png"), (e) => Assert(e instanceof TypeError, `${e}`),
                  "a file that isn't there");
    await rejects(fetch("images/colors.png", { method: "POST", body: "x" }),
                  (e) => Assert(e instanceof TypeError, `${e}`), "a POST to a file");

    const plain = await fetch("data:,Hello%2C%20World%21");

    Assert.strictEqual(plain.headers.get("content-type"), "text/plain;charset=US-ASCII");
    Assert.strictEqual(await plain.text(), "Hello, World!");

    const base64 = await fetch("data:application/json;base64," + btoa('{"a":1}'));

    Assert.strictEqual(base64.headers.get("content-type"), "application/json");
    Assert.deepEqual(await base64.json(), { a: 1 });
});

Tests.register("Headers", function() {
    const headers = new Headers({ "Content-Type": "text/plain", "X-B": "1" });

    headers.append("x-b", " 2 ");
    headers.append("Set-Cookie", "a=1");
    headers.append("Set-Cookie", "b=2");

    Assert.strictEqual(headers.get("CONTENT-TYPE"), "text/plain");
    Assert.strictEqual(headers.get("x-b"), "1, 2", "values joined, the spaces around them removed");
    Assert.strictEqual(headers.get("nothing"), null);
    Assert.deepEqual(headers.getSetCookie(), ["a=1", "b=2"]);
    Assert.deepEqual([...headers], [["content-type", "text/plain"], ["set-cookie", "a=1"], ["set-cookie", "b=2"],
                                    ["x-b", "1, 2"]], "sorted, the cookies apart");

    headers.set("X-B", "3");
    Assert.strictEqual(headers.get("x-b"), "3");
    headers.delete("x-b");
    Assert.strictEqual(headers.has("x-b"), false);

    Assert.deepEqual([...new Headers([["a", "1"], ["b", "2"]]).keys()], ["a", "b"]);
    Assert.deepEqual([...new Headers(headers).values()].length, 3);
    Assert.throws(() => new Headers({ "bad name": "x" }), TypeError);
    Assert.throws(() => headers.set("x", "a\nb"), TypeError);
    Assert.throws(() => new Headers([["a"]]), TypeError);
    Assert.strictEqual(Object.prototype.toString.call(headers), "[object Headers]");

    const seen = [];

    headers.forEach((value, name) => seen.push(name + "=" + value));
    Assert.deepEqual(seen, ["content-type=text/plain", "set-cookie=a=1", "set-cookie=b=2"]);
});

fetchTest("Request and Response", async function() {
    const request = new Request("data/x.json", { method: "patch", headers: { a: "1" }, body: "{}" });

    // PATCH isn't written in capitals by a browser either
    Assert.strictEqual(request.method, "patch");
    Assert(request.url.endsWith("/data/x.json") && request.url.includes("://"), "relative to the application");
    Assert.strictEqual(request.headers.get("content-type"), "text/plain;charset=UTF-8");
    Assert.strictEqual(request.redirect, "follow");
    Assert(request.signal instanceof AbortSignal);
    Assert.strictEqual(await request.clone().text(), "{}");
    Assert.strictEqual(await request.text(), "{}");
    Assert.throws(() => new Request("http://example.org/", { method: "TRACE" }), TypeError);
    Assert.throws(() => new Request("http://example.org/", { redirect: "nowhere" }), TypeError);

    const response = new Response("made here", { status: 201, statusText: "Created", headers: { a: "b" } });

    Assert.strictEqual(response.status, 201);
    Assert.strictEqual(response.type, "default");
    Assert.strictEqual(response.headers.get("a"), "b");
    Assert.strictEqual(await response.text(), "made here");
    Assert.strictEqual(new Response().status, 200);
    Assert.strictEqual(await new Response(null).text(), "");
    Assert.throws(() => new Response("x", { status: 600 }), RangeError);
    Assert.throws(() => new Response("x", { status: 204 }), TypeError);

    const json = Response.json({ a: [1] }, { status: 202 });

    Assert.strictEqual(json.headers.get("content-type"), "application/json");
    Assert.deepEqual(await json.json(), { a: [1] });

    const error = Response.error();

    Assert.strictEqual(error.type, "error");
    Assert.strictEqual(error.status, 0);

    const redirect = Response.redirect("http://example.org/next", 301);

    Assert.strictEqual(redirect.status, 301);
    Assert.strictEqual(redirect.headers.get("location"), "http://example.org/next");
    Assert.throws(() => Response.redirect("http://example.org/", 200), RangeError);
});

Tests.registerAsync("AbortSignal.any() lives as long as it has a listener", function(next) {
    const controller = new AbortController();
    let fired = 0, idle;

    (function() {
        for (let i = 0; i < 20; i++) {
            const signal = AbortSignal.any([controller.signal]);

            if (i % 2) {
                signal.addEventListener("abort", () => { fired++; });
            } else {
                signal.onabort = () => { fired++; };
            }
        }

        // Nothing waits for this one : it's collected
        const signal = AbortSignal.any([controller.signal]), listener = () => { fired += 100; };

        signal.addEventListener("abort", listener);
        signal.removeEventListener("abort", listener);
        idle = new WeakRef(signal);
    })();

    // Garbage until it is
    const start = Date.now(), timer = setInterval(function() {
        let hold = [];

        for (let i = 0; i < 200000; i++) {
            hold.push({ i, a: [i] });
        }

        if (idle.deref() !== undefined && Date.now() - start < 8000) {
            return;
        }

        clearInterval(timer);
        Assert.strictEqual(idle.deref(), undefined, "The one without a listener is collected");
        controller.abort();
        Assert.equal(fired, 20);
        next();
    }, 5);
}, 10000);

Tests.registerAsync("Request with a signal that outlives it", function(next) {
    const controller = new AbortController(), refs = [];

    (function() {
        for (let i = 0; i < 50; i++) {
            refs.push(new WeakRef(new Request("http://example.org/", { signal: controller.signal }).signal));
        }
    })();

    const followed = new Request("http://example.org/", { signal: controller.signal });
    const start = Date.now(), timer = setInterval(function() {
        let hold = [];

        for (let i = 0; i < 200000; i++) {
            hold.push({ i, a: [i] });
        }

        if (refs.some((ref) => ref.deref() !== undefined) && Date.now() - start < 8000) {
            return;
        }

        clearInterval(timer);
        Assert.strictEqual(refs.filter((ref) => ref.deref() !== undefined).length, 0, "signals of requests nobody has");

        controller.abort("enough");
        Assert.strictEqual(followed.signal.aborted, true);
        Assert.strictEqual(followed.signal.reason, "enough");
        next();
    }, 20);
}, 10000);
