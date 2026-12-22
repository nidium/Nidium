---
title: DOMTokenList
description: "The words of an attribute. element.classList is the list of its classes."
---

# DOMTokenList

The words of an attribute. `element.classList` is the list for the `class` attribute.

```js
button.classList.add("primary", "large");
button.classList.toggle("loading", isLoading);
```

## Changing

### add()

```ts
add(...tokens: string[]): void
```

Adds words. Words already in the list are kept.

### remove()

```ts
remove(...tokens: string[]): void
```

Removes words.

### toggle()

```ts
toggle(token: string, force?: boolean): boolean
```

Adds the word if it's missing, removes it otherwise. `force` chooses: true adds, false removes. Returns true if the word is in the list afterwards.

### replace()

```ts
replace(token: string, newToken: string): boolean
```

Replaces a word. Returns false if it isn't in the list.

### value

```ts
value: string
```

The whole attribute, as a string.

## Reading

### contains()

```ts
contains(token: string): boolean
```

Returns true if the word is in the list.

### length

```ts
readonly length: number
item(index: number): string | null
```

The number of words, and the word at an index. `list[0]` works too.

### forEach()

```ts
forEach(callback: (token: string, index: number, list: DOMTokenList) => void): void
keys(): Iterator<number>
values(): Iterator<string>
entries(): Iterator<[number, string]>
```

Iterate over the words, as `for (const name of element.classList)` does.

### supports()

```ts
supports(token: string): boolean
```

For the `relList` of a `<link>`: true for `"stylesheet"` only. Throws for a list without supported values, such as `classList`.
