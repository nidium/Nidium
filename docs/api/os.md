---
title: OS
description: "Operating system-related utility method"
group: Essentials
---

# OS

Operating system-related utility method.

## Properties

### language

```ts
readonly language: string
```

The language of the OS.

```js
import OS from "OS";
console.log(OS.language)
```

### platform

```ts
readonly platform: string
```

The platform running Nidium

Possible values are:
* linux
* win
* mac
* android
* ios
* bsd.

```js
import OS from "OS";
console.log(OS.platform)
```
