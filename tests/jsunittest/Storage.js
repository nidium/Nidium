/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

// localStorage and sessionStorage. What stays from a run to the next is in tests/dom/run.sh reload

(function() {

for (const name of ["localStorage", "sessionStorage"]) {
    const storage = globalThis[name];

    Tests.register(`${name}, its methods`, () => {
        storage.clear();
        Assert.equal(storage.length, 0);
        Assert(storage.getItem("a") === null, "a key that isn't there");
        storage.setItem("a", 1);
        storage.setItem("b", { toString: () => "text" });
        storage.setItem("c", undefined);
        Assert.equal([storage.getItem("a"), storage.getItem("b"), storage.getItem("c")].join(), "1,text,undefined");
        Assert(storage.getItem("a") === "1", "strings only");
        Assert.equal([storage.key(0), storage.key(1), storage.key(2)].sort().join(), "a,b,c");
        Assert(storage.key(3) === null && storage.key(-1) === null, "past the last one");
        storage.removeItem("b");
        storage.removeItem("nothing");
        Assert.equal(storage.length, 2);

        for (const key of ["", "a\0b", "é→😀", "__proto__", "length"]) {
            storage.setItem(key, key);
            Assert(storage.getItem(key) === key, JSON.stringify(key));
        }

        Assert.equal(storage.length, 7);
        Assert.throws(() => storage.setItem("a"));
        Assert.throws(() => storage.getItem());
        Assert.throws(() => storage.setItem("a", Symbol()));
        Assert.throws(() => new Storage());
        Assert(storage instanceof Storage && `${storage}` == "[object Storage]", "what it is");
        storage.clear();
        Assert.equal(storage.length, 0);
    });

    Tests.register(`${name}, its keys as properties`, () => {
        storage.clear();
        storage.theme = "dark";
        storage["font size"] = 12;
        Assert.equal(storage.getItem("theme"), "dark");
        Assert(storage["font size"] === "12", "a string");
        Assert("theme" in storage && !("other" in storage) && storage.other === undefined, "in");
        Assert.equal(Object.keys(storage).sort().join(), "font size,theme");

        const copy = { ...storage };

        Assert.equal(`${copy.theme} ${copy["font size"]} ${Object.keys(copy).length}`, "dark 12 2");
        delete storage.theme;
        Assert(storage.getItem("theme") === null, "deleted");

        /* The methods stay what they are */
        storage.setItem("getItem", "mine");
        Assert(typeof storage.getItem == "function" && storage.getItem("getItem") === "mine", "a key named as a method");
        Assert.equal(Object.keys(storage).join(), "font size");
        storage.clear();
    });
}

Tests.register("localStorage and sessionStorage are two", () => {
    localStorage.setItem("where", "local");
    Assert(sessionStorage.getItem("where") === null, "not the same");
    localStorage.clear();
});

})();
