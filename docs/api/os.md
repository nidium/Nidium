---
title: OS
description: "The name of the operating system and the user's language"
group: Essentials
---

# OS

The name of the operating system and the user's language.

## Properties

### language

```ts
readonly language: string
```

The user's language, as a BCP 47 tag: `"en-US"`, `"fr-FR"`.

```js
import OS from "OS";
console.log(OS.language)
```

### platform

```ts
readonly platform: string
```

The platform nidium is running on.

Possible values are:
* mac
* windows
* linux
* ios

```js
import OS from "OS";
console.log(OS.platform)
```
