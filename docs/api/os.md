---
title: OS
description: "The operating system: its name and the language of the user"
group: Essentials
---

# OS

The operating system: its name and the language of the user.

## Properties

### language

```ts
readonly language: string
```

The language of the user, as a BCP 47 tag: `"en-US"`, `"fr-FR"`.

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
* mac
* linux
* ios

```js
import OS from "OS";
console.log(OS.platform)
```
