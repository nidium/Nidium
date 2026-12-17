---
title: VM
description: "Runs JavaScript given as a string"
group: Essentials
products: [frontend, server]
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
  /** The number of its first line in the errors */
  lineOffset?: number
  /** Gives a `Debugger` to the sandbox. Default: false */
  debugger?: boolean
}): any
```

Compile and run JavaScript code.

- `script`: The code to execute
- Returns: the completion value of evaluating the given code. If the completion value is empty, undefined is returned.

```js
import VM from "VM";

VM.run("console.log('Hello world');"); // Print "Hello world"

// Variables from the global scope are available
var str = "Hello world";
VM.run("console.log(str);"); // Print "Hello world"

// Variables from the current scope are not shared
(function() {
    var x = 1;
    VM.run("console.log(x);"); // x is not defined
})();
```

```js
import VM from "VM";

// The scope arguments, enable you to provide a custom object
// that will expose all of his properties to the scope.
// Variables from the global object are still available, but
// the variables from the scope are resolved first.
var myScope = {"name", "Nidium"};
VM.run("console.log(`Hello ${name}`)", {"scope": myScope});

// The scope object will also capture variables defined during
// the execution (only var, no let or class)
VM.run("var x = 15", {"scope": myScope});
console.log(myScope.x);
```

```js
import VM from "VM";
// The sandbox option enable you to provide a custom javascript
// environement. By default the sandbox is completely empty and
// you do not have access to any object from the current environement
var mySandbox = {"console": console, "x": 1};
VM.run("console.log(x)", {"sandbox": mySandbox});

// Just like the scope the sandbox can be used to variables (including global variables)
VM.run("hello = 'world'", {"sandbox": mySandbox});
console.log(mySandbox.hello); // print world
```
