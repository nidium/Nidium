---
title: DebuggerCompartment
description: "For debugging purpose, Nidium use the <a href=\"https://developer.mozilla.org/en-US/docs/Tools/Debugger-API/Debugger\">Debugger of SpiderMonkey</a>"
group: Essentials
products: [frontend, server]
---

# DebuggerCompartment

For debugging purpose, Nidium use the <a href="https://developer.mozilla.org/en-US/docs/Tools/Debugger-API/Debugger">Debugger of SpiderMonkey</a>.

As the Debugger is not residing in the same <a href="https://developer.mozilla.org/en-US/docs/Mozilla/Projects/SpiderMonkey/Compartmentshttps://developer.mozilla.org/en-US/docs/Mozilla/Projects/SpiderMonkey/Compartments">compartment</a> you need to use a DebuggerCompartment to initialize and execute code inside the Debugger.

## Constructor

### new DebuggerCompartment()

```ts
new DebuggerCompartment()
```

Create a new instance of a <a href="https://developer.mozilla.org/en-US/docs/Tools/Debugger-API/Debugger">Debugger</a> inside a new compartment.

- Returns: return a DebuggerCompartment

See also: [`run()`](#run)

## Static methods

### run()

```ts
run(context: DebuggerCompartment, callback: (dbg: DebuggerCompartment, params: any[]) => void, arg?: any): any
```

Run a function inside the Debugger compartment.

Important note: You cannot share variables between compartments as you usually do in JS. Each compartment is like a sandbox. If you want to have access to variables from the main compartment, you can pass them as an arguments to the run() method. Nidium will wrap your variables to make them accessible inside the Debugger compartment.
The compartment of the debugger only expose the console API. None of Nidium APIs will be available.

- `context`: Debugger compartment context
- `callback`: Function to be executed in the Debugger compartment
  - `dbg`: Debugger instance
  - `params`: arguments
- `arg`: Optional variable to wrap into the Debugger compartment. The wrapped variable is passed as an argument of the callback. Default: `0`
- Returns: the value returned from the callback function

```js
var dbg = new DebuggerCompartment();
dbg.run(function(dbg) {
    // dbg is the Debugger instance
    dbg.onEnterFrame = function(frame) {
        console.log("Entering inside function " + (frame.callee && frame.callee.displayName ? frame.callee.displayName : "anonymous"));
    }
});

// The main compartment is not shared with the Debugger.
// You cannot use variables from the parent scope.
var foo = "bar";
dbg.run(function(dbg) {
    try {
        console.log(foo); // undefined
    } catch ( e ) {
        console.log("as expected, 'foo' is undefined");
    }
});

// However you can explicitly pass a variable into the Debugger compartment
var foo = "bar";
var obj = {"foo": "bar"};
dbg.run(function(dbg, wrappedFoo, wrappedObj) {
    console.log(wrappedFoo); // bar
    console.log(JSON.stringify(wrappedObj)); // {"foo": "bar"}
}, foo, obj);
```
