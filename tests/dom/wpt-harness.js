/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The API of testharness.js (web-platform-tests), for the tests to run
    before the DOM is able to run the real one : it uses nothing of the
    document. One file at a time :

        harness.begin(options) ... the scripts of the file ... harness.end()

    harness.end() returns a promise of {tests: [{name, status, message}]}
*/

(function(global) {

const PASS = "PASS", FAIL = "FAIL", TIMEOUT = "TIMEOUT", NOTRUN = "NOTRUN", SKIP = "PRECONDITION_FAILED";

let run = null;

class AssertionError extends Error {
    constructor(message) {
        super(message);
        this.name = "AssertionError";
    }
}

class OptionalFeatureUnsupportedError extends Error {}

function format_value(value) {
    try {
        if (typeof value == "string") {
            return JSON.stringify(value.length > 80 ? value.slice(0, 80) + "..." : value);
        }
        if (value === 0 && 1 / value < 0) {
            return "-0";
        }
        if (Array.isArray(value)) {
            return "[" + value.slice(0, 12).map(format_value).join(", ") + (value.length > 12 ? ", ..." : "") + "]";
        }
        if (typeof value == "function") {
            return "function " + (value.name || "(anonymous)");
        }
        if (value && typeof value == "object") {
            const tag = Object.prototype.toString.call(value);

            if (value.nodeType === 1 && typeof value.localName == "string") {
                return "Element <" + value.localName + ">";
            }

            return "object " + JSON.stringify(tag.slice(8, -1));
        }

        return String(value);
    } catch (e) {
        return "(unprintable)";
    }
}

function assert(condition, name, description, message) {
    if (condition !== true) {
        throw new AssertionError(name + ": " + (description ? description + " " : "") + message);
    }
}

function same_value(x, y) {
    if (y !== y) {
        return x !== x;
    }
    if (x === 0 && y === 0) {
        return 1 / x === 1 / y;
    }
    return x === y;
}

/* {{{ Tests */
class Test {
    constructor(name) {
        this.name = name;
        this.status = null;
        this.message = null;
        this.cleanups = [];
        this.timer = null;
        this.index = run.tests.length;

        run.tests.push(this);
        run.pending++;
    }

    step(fn, thisObject, ...args) {
        if (this.status !== null) {
            return;
        }

        const previous = run.current;
        run.current = this;

        try {
            return fn.apply(thisObject === undefined ? this : thisObject, args);
        } catch (e) {
            this._finish(e instanceof OptionalFeatureUnsupportedError ? SKIP : FAIL, describe(e));
        } finally {
            run.current = previous;
        }
    }

    step_func(fn, thisObject) {
        const test = this;

        return function(...args) {
            return test.step(fn, thisObject === undefined ? this : thisObject, ...args);
        };
    }

    step_func_done(fn, thisObject) {
        const test = this;

        return function(...args) {
            if (fn) {
                test.step(fn, thisObject === undefined ? this : thisObject, ...args);
            }
            test.done();
        };
    }

    unreached_func(description) {
        return this.step_func(() => {
            assert_unreached(description);
        });
    }

    step_timeout(fn, timeout, ...args) {
        return setTimeout(this.step_func(() => fn.apply(this, args)), timeout);
    }

    step_wait_func(condition, fn, description, timeout = 3000, interval = 100) {
        const started = Date.now();
        const poll = this.step_func(() => {
            if (condition()) {
                fn();
            } else if (Date.now() - started > timeout) {
                assert(false, "step_wait_func", description, "Timed out waiting on condition");
            } else {
                setTimeout(poll, interval);
            }
        });

        poll();
    }

    step_wait_func_done(condition, fn, description, timeout, interval) {
        this.step_wait_func(condition, () => {
            if (fn) {
                fn();
            }
            this.done();
        }, description, timeout, interval);
    }

    step_wait(condition, description, timeout, interval) {
        return new Promise((resolve) => {
            this.step_wait_func(condition, resolve, description, timeout, interval);
        });
    }

    add_cleanup(fn) {
        this.cleanups.push(fn);
    }

    done() {
        this._finish(PASS, null);
    }

    force_timeout() {
        this._finish(TIMEOUT, "Test timed out");
    }

    _finish(status, message) {
        if (this.status !== null) {
            return;
        }

        this.status = status;
        this.message = message;
        clearTimeout(this.timer);

        for (const cleanup of this.cleanups) {
            try {
                cleanup();
            } catch (e) {}
        }

        const owner = this._run;

        if (owner && owner === run) {
            owner.pending--;
            for (const callback of owner.resultCallbacks) {
                try { callback(this); } catch (e) {}
            }
            owner.check();
        }
    }
}

function describe(e) {
    if (e instanceof AssertionError) {
        return e.message;
    }

    try {
        if (e && typeof e == "object" && "message" in e) {
            return (e.name || "Error") + ": " + e.message;
        }
        return "threw " + format_value(e);
    } catch (err) {
        return "threw (unprintable)";
    }
}

function create(name) {
    if (!run) {
        throw new Error("No test file is running");
    }

    let unique = String(name === undefined || name === null ? run.title : name);

    /* The names are what the results are compared with : they have to be unique */
    if (run.names.has(unique)) {
        let n = 1;
        while (run.names.has(unique + " " + n)) n++;
        unique += " " + n;
    }
    run.names.add(unique);

    const test = new Test(unique);
    test._run = run;

    return test;
}

function test(fn, name) {
    const t = create(name);

    t.step(fn, t, t);
    t.done();
}

function async_test(fn, name) {
    if (typeof fn != "function") {
        name = fn;
        fn = null;
    }

    const t = create(name);
    const owner = run;

    t.timer = setTimeout(() => {
        if (run === owner) t.force_timeout();
    }, owner.testTimeout);

    if (fn) {
        t.step(fn, t, t);
    }

    return t;
}

function promise_test(fn, name) {
    const t = create(name);
    const owner = run;

    /* One after the other, like the real harness */
    owner.promises = owner.promises.then(() => {
        if (run !== owner || t.status !== null) {
            return;
        }

        return new Promise((resolve) => {
            t.timer = setTimeout(() => {
                t.force_timeout();
                resolve();
            }, owner.testTimeout);

            const promise = t.step(fn, t, t);

            if (t.status !== null) {
                return resolve();
            }

            if (!promise || typeof promise.then != "function") {
                t._finish(FAIL, "promise_test: test body must return a 'thenable' object");
                return resolve();
            }

            Promise.resolve(promise).then(() => {
                t.done();
                resolve();
            }, (e) => {
                t._finish(e instanceof OptionalFeatureUnsupportedError ? SKIP : FAIL, describe(e));
                resolve();
            });
        });
    });
}

function generate_tests(fn, parameters) {
    for (const [name, ...args] of parameters) {
        test(function() {
            fn.apply(this, args);
        }, name);
    }
}

function setup(first, second) {
    let fn = null, options = {};

    if (typeof first == "function") {
        fn = first;
        options = second || {};
    } else {
        options = first || {};
    }

    if (options.explicit_done) run.explicitDone = true;
    if (options.single_test) {
        run.explicitDone = true;
        run.single = create(run.title);
    }
    if (options.allow_uncaught_exception) run.allowUncaught = true;

    if (fn) {
        fn();
    }
}

function done() {
    if (!run) {
        return;
    }

    if (run.single) {
        run.single.done();
    }

    run.doneCalled = true;
    run.check();
}

function promise_setup(fn) {
    const owner = run;

    owner.promises = owner.promises.then(() => fn()).catch((e) => {
        owner.failure = "promise_setup: " + describe(e);
    });
}
/* }}} */

/* {{{ Assertions */
function assert_true(actual, description) {
    assert(actual === true, "assert_true", description, "expected true got " + format_value(actual));
}

function assert_false(actual, description) {
    assert(actual === false, "assert_false", description, "expected false got " + format_value(actual));
}

function assert_equals(actual, expected, description) {
    if (typeof actual != typeof expected) {
        assert(false, "assert_equals", description,
            "expected (" + typeof expected + ") " + format_value(expected)
            + " but got (" + typeof actual + ") " + format_value(actual));
    }
    assert(same_value(actual, expected), "assert_equals", description,
        "expected " + format_value(expected) + " but got " + format_value(actual));
}

function assert_not_equals(actual, expected, description) {
    assert(!same_value(actual, expected), "assert_not_equals", description,
        "got disallowed value " + format_value(actual));
}

function assert_in_array(actual, expected, description) {
    assert(expected.indexOf(actual) != -1, "assert_in_array", description,
        "value " + format_value(actual) + " not in array " + format_value(expected));
}

function assert_array_equals(actual, expected, description) {
    assert(typeof actual == "object" && actual !== null && "length" in actual, "assert_array_equals", description,
        "value is " + format_value(actual) + ", expected array");
    assert(actual.length === expected.length, "assert_array_equals", description,
        "lengths differ, expected array " + format_value(Array.from(expected)) + " length " + expected.length
        + ", got " + format_value(Array.from(actual)) + " length " + actual.length);

    for (let i = 0; i < actual.length; i++) {
        assert(Object.prototype.hasOwnProperty.call(actual, i) === Object.prototype.hasOwnProperty.call(expected, i),
            "assert_array_equals", description, "expected property " + i + " to be "
            + (Object.prototype.hasOwnProperty.call(expected, i) ? "found" : "missing"));
        assert(same_value(expected[i], actual[i]), "assert_array_equals", description,
            "expected property " + i + " to be " + format_value(expected[i]) + " but got " + format_value(actual[i]));
    }
}

function assert_array_approx_equals(actual, expected, epsilon, description) {
    assert(actual.length === expected.length, "assert_array_approx_equals", description,
        "lengths differ, expected " + expected.length + " got " + actual.length);

    for (let i = 0; i < actual.length; i++) {
        assert(Math.abs(actual[i] - expected[i]) <= epsilon, "assert_array_approx_equals", description,
            "property " + i + ", expected " + expected[i] + " +/- " + epsilon + " but got " + actual[i]);
    }
}

function assert_object_equals(actual, expected, description) {
    const check = (a, e, stack) => {
        stack.push(a);

        for (const p in a) {
            assert(Object.prototype.hasOwnProperty.call(e, p), "assert_object_equals", description,
                "unexpected property " + format_value(p));

            if (typeof a[p] == "object" && a[p] !== null) {
                if (stack.indexOf(a[p]) == -1) {
                    check(a[p], e[p], stack);
                }
            } else {
                assert(same_value(a[p], e[p]), "assert_object_equals", description,
                    "property " + format_value(p) + " expected " + format_value(e[p]) + " got " + format_value(a[p]));
            }
        }

        for (const p in e) {
            assert(Object.prototype.hasOwnProperty.call(a, p), "assert_object_equals", description,
                "expected property " + format_value(p) + " missing");
        }

        stack.pop();
    };

    assert(typeof actual == "object" && actual !== null, "assert_object_equals", description,
        "value is " + format_value(actual) + ", expected object");
    check(actual, expected, []);
}

function assert_approx_equals(actual, expected, epsilon, description) {
    assert(typeof actual == "number", "assert_approx_equals", description,
        "expected a number but got a " + typeof actual);
    assert(Math.abs(actual - expected) <= epsilon || (actual === expected), "assert_approx_equals", description,
        "expected " + expected + " +/- " + epsilon + " but got " + actual);
}

function assert_less_than(actual, expected, description) {
    assert(typeof actual == typeof expected && actual < expected, "assert_less_than", description,
        "expected a number less than " + format_value(expected) + " but got " + format_value(actual));
}

function assert_greater_than(actual, expected, description) {
    assert(typeof actual == typeof expected && actual > expected, "assert_greater_than", description,
        "expected a number greater than " + format_value(expected) + " but got " + format_value(actual));
}

function assert_less_than_equal(actual, expected, description) {
    assert(typeof actual == typeof expected && actual <= expected, "assert_less_than_equal", description,
        "expected a number less than or equal to " + format_value(expected) + " but got " + format_value(actual));
}

function assert_greater_than_equal(actual, expected, description) {
    assert(typeof actual == typeof expected && actual >= expected, "assert_greater_than_equal", description,
        "expected a number greater than or equal to " + format_value(expected) + " but got " + format_value(actual));
}

function assert_between_exclusive(actual, lower, upper, description) {
    assert(typeof actual == "number" && actual > lower && actual < upper, "assert_between_exclusive", description,
        "expected a number greater than " + lower + " and less than " + upper + " but got " + format_value(actual));
}

function assert_between_inclusive(actual, lower, upper, description) {
    assert(typeof actual == "number" && actual >= lower && actual <= upper, "assert_between_inclusive", description,
        "expected a number greater than or equal to " + lower + " and less than or equal to " + upper
        + " but got " + format_value(actual));
}

function assert_regexp_match(actual, expected, description) {
    assert(expected.test(actual), "assert_regexp_match", description,
        "expected " + expected + " but got " + format_value(actual));
}

function assert_class_string(object, expected, description) {
    const actual = Object.prototype.toString.call(object);

    assert(same_value(actual, "[object " + expected + "]"), "assert_class_string", description,
        "expected " + format_value("[object " + expected + "]") + " but got " + format_value(actual));
}

function assert_own_property(object, name, description) {
    assert(Object.prototype.hasOwnProperty.call(object, name), "assert_own_property", description,
        "expected property " + format_value(name) + " missing");
}

function assert_not_own_property(object, name, description) {
    assert(!Object.prototype.hasOwnProperty.call(object, name), "assert_not_own_property", description,
        "unexpected property " + format_value(name) + " is found on object");
}

function assert_inherits(object, name, description) {
    assert((typeof object == "object" && object !== null) || typeof object == "function", "assert_inherits",
        description, "provided value is not an object");
    assert(name in object, "assert_inherits", description, "property " + format_value(name) + " not found in prototype chain");
    assert(!Object.prototype.hasOwnProperty.call(object, name), "assert_inherits", description,
        "property " + format_value(name) + " found on object expected in prototype chain");
}

function assert_readonly(object, name, description) {
    const initial = object[name];

    try {
        object[name] = initial + "a";
        assert(same_value(object[name], initial), "assert_readonly", description,
            "changing property " + format_value(name) + " succeeded");
    } finally {
        object[name] = initial;
    }
}

function assert_unreached(description) {
    assert(false, "assert_unreached", description, "Reached unreachable code");
}

function assert_any(fn, actual, expected, ...rest) {
    const errors = [];

    for (const candidate of expected) {
        try {
            fn(actual, candidate, ...rest);
            return;
        } catch (e) {
            errors.push(e.message);
        }
    }

    throw new AssertionError(errors.join("\n\n"));
}

function assert_implements(condition, description) {
    assert(!!condition, "assert_implements", description, "assert_implements");
}

function assert_implements_optional(condition, description) {
    if (!condition) {
        throw new OptionalFeatureUnsupportedError(description);
    }
}

function assert_throws_js(constructor, fn, description) {
    assert_throws_js_impl(constructor, fn, description, "assert_throws_js");
}

function assert_throws_js_impl(constructor, fn, description, name) {
    let thrown;

    try {
        fn.call(this);
    } catch (e) {
        thrown = { e };
    }

    assert(thrown !== undefined, name, description, format_value(fn) + " did not throw");

    const e = thrown.e;

    if (e instanceof AssertionError) {
        throw e;
    }

    assert(typeof e == "object" && e !== null, name, description,
        format_value(fn) + " threw " + format_value(e) + " with type " + typeof e + ", not an object");
    assert(e.constructor === constructor, name, description,
        format_value(fn) + " threw " + describe(e) + " (constructor " + (e.constructor && e.constructor.name)
        + "), expected " + constructor.name);
}

function assert_throws_exactly(exception, fn, description) {
    let thrown;

    try {
        fn.call(this);
    } catch (e) {
        thrown = { e };
    }

    assert(thrown !== undefined, "assert_throws_exactly", description, format_value(fn) + " did not throw");

    if (thrown.e instanceof AssertionError) {
        throw thrown.e;
    }

    assert(same_value(thrown.e, exception), "assert_throws_exactly", description,
        format_value(fn) + " threw " + format_value(thrown.e) + " but we expected it to throw " + format_value(exception));
}

const DOM_ERRORS = {
    IndexSizeError: 1, HierarchyRequestError: 3, WrongDocumentError: 4, InvalidCharacterError: 5,
    NoModificationAllowedError: 7, NotFoundError: 8, NotSupportedError: 9, InUseAttributeError: 10,
    InvalidStateError: 11, SyntaxError: 12, InvalidModificationError: 13, NamespaceError: 14,
    InvalidAccessError: 15, TypeMismatchError: 17, SecurityError: 18, NetworkError: 19, AbortError: 20,
    URLMismatchError: 21, QuotaExceededError: 22, TimeoutError: 23, InvalidNodeTypeError: 24, DataCloneError: 25,
    EncodingError: 0, NotReadableError: 0, UnknownError: 0, ConstraintError: 0, DataError: 0,
    TransactionInactiveError: 0, ReadOnlyError: 0, VersionError: 0, OperationError: 0, NotAllowedError: 0,
    OptOutError: 0
};

const DOM_LEGACY_NAMES = {
    INDEX_SIZE_ERR: "IndexSizeError", HIERARCHY_REQUEST_ERR: "HierarchyRequestError",
    WRONG_DOCUMENT_ERR: "WrongDocumentError", INVALID_CHARACTER_ERR: "InvalidCharacterError",
    NO_MODIFICATION_ALLOWED_ERR: "NoModificationAllowedError", NOT_FOUND_ERR: "NotFoundError",
    NOT_SUPPORTED_ERR: "NotSupportedError", INUSE_ATTRIBUTE_ERR: "InUseAttributeError",
    INVALID_STATE_ERR: "InvalidStateError", SYNTAX_ERR: "SyntaxError",
    INVALID_MODIFICATION_ERR: "InvalidModificationError", NAMESPACE_ERR: "NamespaceError",
    INVALID_ACCESS_ERR: "InvalidAccessError", TYPE_MISMATCH_ERR: "TypeMismatchError",
    SECURITY_ERR: "SecurityError", NETWORK_ERR: "NetworkError", ABORT_ERR: "AbortError",
    URL_MISMATCH_ERR: "URLMismatchError", QUOTA_EXCEEDED_ERR: "QuotaExceededError", TIMEOUT_ERR: "TimeoutError",
    INVALID_NODE_TYPE_ERR: "InvalidNodeTypeError", DATA_CLONE_ERR: "DataCloneError"
};

function assert_throws_dom(type, constructorOrFn, fnOrDescription, maybeDescription) {
    let constructor, fn, description;

    if (typeof constructorOrFn == "function" && typeof fnOrDescription == "function") {
        constructor = constructorOrFn;
        fn = fnOrDescription;
        description = maybeDescription;
    } else {
        constructor = global.DOMException;
        fn = constructorOrFn;
        description = fnOrDescription;
    }

    let thrown;

    try {
        fn.call(this);
    } catch (e) {
        thrown = { e };
    }

    assert(thrown !== undefined, "assert_throws_dom", description, format_value(fn) + " did not throw");
    check_dom_exception(thrown.e, type, constructor, description, format_value(fn) + " threw");
}

function check_dom_exception(e, type, constructor, description, prefix) {
    if (e instanceof AssertionError) {
        throw e;
    }

    assert(typeof e == "object" && e !== null, "assert_throws_dom", description,
        prefix + " " + format_value(e) + " with type " + typeof e + ", not an object");

    let name = type;

    if (typeof type == "number") {
        name = Object.keys(DOM_ERRORS).find((key) => DOM_ERRORS[key] === type);
    } else if (type in DOM_LEGACY_NAMES) {
        name = DOM_LEGACY_NAMES[type];
    }

    assert(name in DOM_ERRORS, "assert_throws_dom", description, "Test bug: unrecognized DOMException " + type);
    assert(typeof constructor == "function", "assert_throws_dom", description, "DOMException is not defined");
    assert(e.name === name, "assert_throws_dom", description,
        prefix + " " + describe(e) + " that is not a DOMException " + name + ": property \"name\" is "
        + format_value(e.name));
    assert(e.code === DOM_ERRORS[name], "assert_throws_dom", description,
        prefix + " " + describe(e) + " that is not a DOMException " + name + ": property \"code\" is "
        + format_value(e.code) + ", expected " + DOM_ERRORS[name]);
    assert(e.constructor === constructor || e.constructor.name === "DOMException" && constructor === global.DOMException,
        "assert_throws_dom", description, prefix + " an exception from the wrong global");
}

function rejects(promise, check) {
    return Promise.resolve(promise).then(
        () => {
            assert(false, "promise_rejects", undefined, "Should have rejected");
        },
        check);
}

function promise_rejects_js(test, constructor, promise, description) {
    return rejects(promise, (e) => {
        assert_throws_js_impl(constructor, () => { throw e; }, description, "promise_rejects_js");
    });
}

function promise_rejects_dom(test, type, constructorOrPromise, promiseOrDescription, maybeDescription) {
    let constructor = global.DOMException, promise = constructorOrPromise, description = promiseOrDescription;

    if (typeof constructorOrPromise == "function") {
        constructor = constructorOrPromise;
        promise = promiseOrDescription;
        description = maybeDescription;
    }

    return rejects(promise, (e) => {
        check_dom_exception(e, type, constructor, description, "promise rejected with");
    });
}

function promise_rejects_exactly(test, exception, promise, description) {
    return rejects(promise, (e) => {
        assert_throws_exactly(exception, () => { throw e; }, description);
    });
}
/* }}} */

/* {{{ Helpers of testharness.js */
function on_event(object, event, callback) {
    object.addEventListener(event, callback, false);
}

function step_timeout(fn, timeout, ...args) {
    return setTimeout(() => fn.apply(global, args), timeout);
}

function EventWatcher(test, watchedNode, eventTypes) {
    if (typeof eventTypes == "string") {
        eventTypes = [eventTypes];
    }

    let waiting = null;
    const recorded = [];

    const handler = test.step_func((event) => {
        if (!waiting) {
            recorded.push(event);
            return;
        }

        const expected = waiting.types.shift();

        assert_equals(event.type, expected, "EventWatcher received an unexpected event");

        if (waiting.types.length == 0) {
            const resolve = waiting.resolve;
            waiting = null;
            resolve(event);
        }
    });

    for (const type of eventTypes) {
        watchedNode.addEventListener(type, handler, false);
    }

    this.wait_for = function(types) {
        if (typeof types == "string") {
            types = [types];
        }

        return new Promise((resolve, reject) => {
            waiting = { types: types.slice(), resolve, reject };

            while (recorded.length && waiting) {
                handler(recorded.shift());
            }
        });
    };

    this.stop_watching = function() {
        for (const type of eventTypes) {
            watchedNode.removeEventListener(type, handler, false);
        }
    };

    test.add_cleanup(this.stop_watching);
}

function add_completion_callback(callback) {
    run.completionCallbacks.push(callback);
}

function add_result_callback(callback) {
    run.resultCallbacks.push(callback);
}

function add_start_callback() {}
function add_test_state_callback() {}

/* The tests fetch their data with it : here, the files of the checkout */
function fetch_json(resource) {
    return new Promise((resolve, reject) => {
        try {
            resolve(JSON.parse(run.read(resource)));
        } catch (e) {
            reject(e);
        }
    });
}

/*
    Some tests read their data with fetch(), relative to the test : the files of
    the checkout are read here. nidium's fetch() resolves them against the
    application (tests/dom), as a browser does against the document, which isn't
    the directory of the test (the tests of url/ found nothing, 2026-12-20)
*/
function fetch_local(resource) {
    return new Promise((resolve, reject) => {
        try {
            const text = run.read(String(resource));

            resolve({ ok: true, status: 200, text: async () => text, json: async () => JSON.parse(text) });
        } catch (e) {
            reject(new TypeError("fetch (of the tests) : " + e));
        }
    });
}
/* }}} */

/* {{{ Run of one file */
const harness = {
    begin(options) {
        run = {
            title: options.title || "Untitled",
            read: options.read,
            testTimeout: options.timeout || 2000,
            tests: [],
            names: new Set(),
            pending: 0,
            current: null,
            explicitDone: false,
            doneCalled: false,
            single: null,
            loaded: false,
            failure: null,
            promises: Promise.resolve(),
            completionCallbacks: [],
            resultCallbacks: [],
            resolve: null,
            check() {
                if (!this.loaded || !this.resolve) {
                    return;
                }

                if (this.pending == 0 && (!this.explicitDone || this.doneCalled)) {
                    const resolve = this.resolve;
                    this.resolve = null;
                    /* The tests registered by the last callbacks are still taken */
                    this.promises.then(() => setTimeout(resolve, 0));
                }
            }
        };
    },

    /* An exception that no test caught */
    error(e) {
        if (!run) {
            return;
        }

        if (run.single) {
            run.single._finish(FAIL, describe(e));
        } else if (!run.allowUncaught) {
            run.failure = describe(e);
        }
    },

    /* The scripts of the file have run : resolves when its tests are done */
    end(fileTimeout) {
        const owner = run;

        owner.loaded = true;

        return new Promise((resolve) => {
            const finish = () => {
                clearTimeout(timer);

                if (run !== owner) {
                    return;
                }

                for (const test of owner.tests) {
                    if (test.status === null) {
                        test.status = owner.timedOut ? TIMEOUT : NOTRUN;
                        test.message = owner.timedOut ? "Test timed out" : "Not run";
                        clearTimeout(test.timer);
                    }
                }

                for (const callback of owner.completionCallbacks) {
                    try { callback(owner.tests, { status: 0 }); } catch (e) {}
                }

                run = null;

                resolve({
                    failure: owner.failure,
                    tests: owner.tests.map((test) => ({ name: test.name, status: test.status, message: test.message }))
                });
            };

            const timer = setTimeout(() => {
                owner.timedOut = true;
                finish();
            }, fileTimeout);

            owner.resolve = finish;
            owner.promises.then(() => owner.check());
            owner.check();
        });
    }
};

Object.assign(global, {
    test, async_test, promise_test, promise_setup, generate_tests, setup, done, on_event, step_timeout,
    format_value, EventWatcher, add_completion_callback, add_result_callback, add_start_callback,
    add_test_state_callback, fetch_json, AssertionError,
    assert_true, assert_false, assert_equals, assert_not_equals, assert_in_array, assert_array_equals,
    assert_array_approx_equals, assert_object_equals, assert_approx_equals, assert_less_than,
    assert_greater_than, assert_less_than_equal, assert_greater_than_equal, assert_between_exclusive,
    assert_between_inclusive, assert_regexp_match, assert_class_string, assert_own_property,
    assert_not_own_property, assert_inherits, assert_idl_attribute: assert_inherits, assert_readonly,
    assert_unreached, assert_any, assert_implements, assert_implements_optional, assert_throws_js,
    assert_throws_dom, assert_throws_exactly, promise_rejects_js, promise_rejects_dom, promise_rejects_exactly
});

const nativeFetch = typeof global.fetch == "function" ? global.fetch : null;

global.fetch = function(resource, init) {
    const href = resource instanceof Request ? resource.url : String(resource);

    /* A URL with a scheme is fetched for real */
    if (nativeFetch !== null && /^[a-z][a-z0-9+.-]*:/i.test(href)) {
        return nativeFetch(resource, init);
    }

    return fetch_local(href);
};

global.__wptHarness = harness;

})(globalThis);
