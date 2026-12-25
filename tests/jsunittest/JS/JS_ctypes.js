/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    ctypes: the functions of the C library, called with what the documentation says can be
    given (docs/apps/native/system.md). The audio thread has it too: AV/Graph.js.
*/

import OS from "OS";

// iOS has no ctypes (no libffi there, and nothing to call that isn't linked): its tests aren't registered
const hasCtypes = typeof ctypes != "undefined";
const register = hasCtypes ? Tests.register.bind(Tests) : () => {};
const LIBC = { mac: "libSystem.dylib", linux: "libc.so.6", windows: "ucrtbase.dll" };
const GETPID = OS.platform == "windows" ? "_getpid" : "getpid";
const libc = () => ctypes.open(LIBC[OS.platform]);
const abi = hasCtypes ? ctypes.default_abi : undefined;

Tests.register("ctypes : there but on iOS", function() {
    Assert.equal(hasCtypes, OS.platform != "ios");
});

register("ctypes : a function that takes nothing", function() {
    const getpid = libc().declare(GETPID, abi, ctypes.int32_t);
    const pid = getpid();

    Assert.equal(typeof getpid, "function");
    Assert.equal(getpid.name, GETPID);
    Assert(Number.isInteger(pid) && pid > 0, "getpid() gave " + pid);
    Assert.equal(getpid(), pid);
});

register("ctypes : numbers", function() {
    const lib = libc();
    const abs = lib.declare("abs", abi, ctypes.int, ctypes.int);
    const toupper = lib.declare("toupper", abi, ctypes.int32_t, ctypes.int32_t);
    const atof = lib.declare("atof", abi, ctypes.double, ctypes.char.ptr);
    const strlen = lib.declare("strlen", abi, ctypes.size_t, ctypes.char.ptr);
    const llabs = lib.declare("llabs", abi, ctypes.int64_t, ctypes.int64_t);

    Assert.strictEqual(abs(-5), 5);
    Assert.strictEqual(abs(7.9), 7, "A number that isn't an integer is truncated");
    Assert.strictEqual(toupper(97), 65);
    Assert.strictEqual(atof("1.5"), 1.5, "A string is given as a pointer to char");
    Assert.strictEqual(strlen("héllo"), 6, "The text is UTF-8");
    Assert.strictEqual(strlen(""), 0);
    Assert.strictEqual(llabs(-4294967296 * 3), 4294967296 * 3, "An integer of 64 bits is a number");
});

register("ctypes : a pointer that is returned", function() {
    const lib = libc();
    const strerror = lib.declare("strerror", abi, ctypes.char.ptr, ctypes.int);
    const getenv = lib.declare("getenv", abi, ctypes.char.ptr, ctypes.char.ptr);
    const strlen = lib.declare("strlen", abi, ctypes.size_t, ctypes.char.ptr);
    const text = strerror(2);
    const none = getenv("NIDIUM_NO_SUCH_VARIABLE");

    Assert.strictEqual(text.isNull(), false);
    Assert(text.readString().length > 0, "strerror(2) is a text");
    Assert.strictEqual(strlen(text), text.readString().length, "A pointer is given back as it is");

    Assert.strictEqual(none.isNull(), true, "A null pointer is an object too");
    Assert.throws(() => none.readString(), /null pointer/);
    Assert.strictEqual(strlen.length, 1);
});

register("ctypes : a typed array is the address of its bytes", function() {
    const lib = libc();
    const memset = lib.declare("memset", abi, ctypes.voidptr_t, ctypes.voidptr_t, ctypes.int, ctypes.size_t);
    const memcpy = lib.declare("memcpy", abi, ctypes.voidptr_t, ctypes.voidptr_t, ctypes.voidptr_t, ctypes.size_t);
    const bytes = new Uint8Array(8);
    const floats = new Float32Array(new ArrayBuffer(16));

    memset(bytes, 0x41, 8);
    Assert.equal(bytes.join(), "65,65,65,65,65,65,65,65");

    // A view starts where it says
    memset(bytes.subarray(2, 4), 0, 2);
    Assert.equal(bytes.join(), "65,65,0,0,65,65,65,65");

    memset(floats.buffer, 0x3f, 8);
    Assert(Math.abs(floats[0] - 0.7470588) < 0.0001 && floats[2] === 0, "An ArrayBuffer, filled by half");

    memcpy(new DataView(floats.buffer, 8), floats, 8);
    Assert.strictEqual(floats[3], floats[0], "A DataView");

    // What was returned is the address that was given
    Assert.strictEqual(memset(bytes, 1, 1).isNull(), false);
    Assert.strictEqual(memset(null, 0, 0).isNull(), true, "null is a null pointer");
});

register("ctypes : arrays", function() {
    const lib = libc();
    const memset = lib.declare("memset", abi, ctypes.voidptr_t, ctypes.voidptr_t, ctypes.int, ctypes.size_t);
    const Bytes = ctypes.uint8_t.array(16);
    const bytes = new Bytes();
    const numbers = new (ctypes.int32_t.array(4))();

    Assert.equal(bytes.length, 16);
    Assert.equal(Array.from(bytes).join(""), "0000000000000000");

    memset(bytes.address(), 7, 16);
    Assert.equal(Array.from(bytes).join(""), "7777777777777777", "address() is where the elements are");
    Assert.strictEqual(bytes.address().isNull(), false);

    // The array itself is given as its address too
    memset(numbers, 0xff, 8);
    Assert.equal(numbers.join(), "-1,-1,0,0");
    numbers[3] = 12;
    Assert.equal(numbers[3], 12);

    Assert.throws(() => ctypes.voidptr_t.array(2), /isn't supported/);
    Assert.throws(() => ctypes.int32_t.array(-1), /positive integer/);
});

register("ctypes : types", function() {
    Assert.strictEqual(ctypes.char.ptr, ctypes.char.ptr, "type.ptr is always the same type");
    Assert.equal(ctypes.int32_t.size, 4);
    Assert.equal(ctypes.double.size, 8);
    Assert.equal(ctypes.voidptr_t.size, ctypes.size_t.size);
    Assert.equal(ctypes.int32_t.name, "int32_t");
    Assert.equal(ctypes.char.ptr.name, "char.ptr");
    Assert.equal(String(ctypes.int32_t), "type int32_t");
    Assert.equal(String(ctypes.default_abi), "ctypes.default_abi");
});

register("ctypes : what is refused", function() {
    const lib = libc();
    const strlen = lib.declare("strlen", abi, ctypes.size_t, ctypes.char.ptr);
    const memset = lib.declare("memset", abi, ctypes.voidptr_t, ctypes.voidptr_t, ctypes.int, ctypes.size_t);

    Assert.throws(() => ctypes.open("/nowhere/libnothing.so"), /couldn't open library/);
    Assert.throws(() => lib.declare("nidium_no_such_function", abi, ctypes.int), /no function named/);
    Assert.throws(() => lib.declare(GETPID, {}, ctypes.int), /default_abi/);
    Assert.throws(() => lib.declare(GETPID, abi, "int"), /not a type/);
    Assert.throws(() => lib.declare("abs", abi, ctypes.int, ctypes.void_t), /void_t/);

    Assert.throws(() => strlen(), /takes 1 argument/);
    Assert.throws(() => strlen("a", "b"), /takes 1 argument/);
    Assert.throws(() => strlen(12), /not a pointer/);
    Assert.throws(() => memset("text", 0, 0), /not a pointer/, "A string is only a pointer to char");

    Assert.equal(strlen("abc"), 3);
    lib.close();
    Assert.throws(() => strlen("abc"), /was closed/);
    Assert.throws(() => lib.declare(GETPID, abi, ctypes.int), /was closed/);
});

(hasCtypes ? Tests.registerAsync.bind(Tests) : () => {})("ctypes : a function keeps its library", function(next) {
    let strlen = libc().declare("strlen", abi, ctypes.size_t, ctypes.char.ptr);

    // The library object is only known by its function from here
    for (let i = 0; i < 20000; i++) {
        new Array(64).fill(i);
    }

    setTimeout(function() {
        Assert.equal(strlen("still there"), 11);
        next();
    }, 50);
}, 2000);
