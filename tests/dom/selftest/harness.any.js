// META: title=What the harness of the runner reports (5 of the 10 tests pass)
test(() => { assert_equals(1 + 1, 2); assert_array_equals([1, 2], [1, 2]); }, "passes");
test(() => { assert_equals(0, -0); }, "fails: 0 is not -0");
test(() => { assert_throws_js(TypeError, () => null.x); }, "passes: expected exception");
test(() => { assert_throws_js(RangeError, () => null.x); }, "fails: other exception");
test(() => { undefinedFunction(); }, "fails: throws");
async_test((t) => { setTimeout(t.step_func_done(() => assert_true(true)), 10); }, "passes: async");
async_test((t) => { setTimeout(t.step_func_done(() => assert_true(false)), 10); }, "fails: async assertion");
async_test((t) => {}, "fails: never done (timeout)");
promise_test(async (t) => { await new Promise((r) => setTimeout(r, 10)); assert_equals(typeof t.name, "string"); }, "passes: promise");
promise_test((t) => promise_rejects_js(t, TypeError, Promise.reject(new TypeError("x"))), "passes: rejection");
