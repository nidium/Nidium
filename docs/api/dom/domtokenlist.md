---
title: DOMTokenList
description: "The words of an attribute: classList is the one of the class attribute."
---

# DOMTokenList

The words of an attribute: `classList` is the one of the `class` attribute.

```js
button.classList.add("primary", "large");
button.classList.toggle("loading", isLoading);
```

## Changing

### add()

```ts
add(...tokens: string[]): void
```

Adds words. The ones that are there stay.

### remove()

```ts
remove(...tokens: string[]): void
```

Removes words.

### toggle()

```ts
toggle(token: string, force?: boolean): boolean
```

Adds a word that isn't there, removes one that is. `force` says which of the two. Returns whether it's there afterwards.

### replace()

```ts
replace(token: string, newToken: string): boolean
```

Replaces a word. Returns false when it isn't there.

### value

```ts
value: string
```

The whole attribute.

## Reading

### contains()

```ts
contains(token: string): boolean
```

True when a word is there.

### length

```ts
readonly length: number
item(index: number): string | null
```

How many words there are, and one of them. `list[0]` works too.

### forEach()

```ts
forEach(callback: (token: string, index: number, list: DOMTokenList) => void): void
keys(): Iterator<number>
values(): Iterator<string>
entries(): Iterator<[number, string]>
```

Go through the words, as `for (const name of element.classList)` does.

### supports()

```ts
supports(token: string): boolean
```

For the `relList` of a `<link>`: true for `"stylesheet"` only. Throws for a list that has no such question, as `classList`.
