---
title: VM
description: "Runs JavaScript given as a string"
group: Essentials
---

# VM

Runs JavaScript given as a string.

## Methods

### run()

```ts
run(code: string | Stream, options?: {
  /** An object whose properties are variables of the code */
  scope?: object
  /** An object that becomes the global of the code: it doesn't see the ones of the application */
  sandbox?: object
  /** The name of the code in the errors */
  filename?: string
  /** The number of its first line in the errors (1 by default) */
  lineOffset?: number
}): any
```

Compiles and runs JavaScript code. A sandbox isn't a security boundary: don't run hostile code in it.

- `code`: The code to execute, or a `Stream` to read it from
- Returns: the completion value of evaluating the given code. If the completion value is empty, undefined is returned.

```js
import VM from "VM";

VM.run("console.log('Hello world');"); // Print "Hello world"

// Global variables are available
globalThis.str = "Hello world";
VM.run("console.log(str);"); // Print "Hello world"

// Variables of the module or of a function aren't
(function() {
    var x = 1;
    VM.run("console.log(x);"); // x is not defined
})();
```

```js
import VM from "VM";

// The scope option takes an object whose properties are
// visible as variables.
// Variables from the global object are still available, but
// the variables from the scope are resolved first.
var myScope = {"name": "Nidium"};
VM.run("console.log(`Hello ${name}`)", {"scope": myScope});

// Assigning a property of the scope changes it; what the code
// declares (var, let, class) stays in the code
VM.run("name = 'nidium'; var x = 15", {"scope": myScope});
console.log(myScope.name, myScope.x); // "nidium" undefined
```

```js
import VM from "VM";
// The sandbox option lets you provide your own environment.
// It's empty by default: the code doesn't see any object
// of the current environment
var mySandbox = {"console": console, "x": 1};
VM.run("console.log(x)", {"sandbox": mySandbox});

// The sandbox gets the variables the code sets, global ones included
VM.run("hello = 'world'", {"sandbox": mySandbox});
console.log(mySandbox.hello); // print world
```
