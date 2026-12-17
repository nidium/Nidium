---
title: KeyboardEvent
description: "The keyboard: the key, and the modifiers."
---

# KeyboardEvent

The keyboard: the key, and the modifiers. It's an [`Event`](event.md), sent to the element that has the focus, or to the body.

```js
window.addEventListener("keydown", (event) => {
    if (event.key == "s" && event.metaKey) save();
});
```

## The key

### key

```ts
readonly key: string
```

What the key is: `"a"`, `"Enter"`, `"ArrowLeft"`, `"Escape"`, `" "`.

For `keydown` it's the key of a US keyboard, whatever the one of the user is. What was really typed is in the `keypress` event, or the `input` event of a field.

### code

```ts
readonly code: string
```

Its place: `"KeyA"`, `"Digit1"`, `"ShiftLeft"`, `"Numpad5"`.

### keyCode

```ts
readonly keyCode: number
readonly charCode: number
readonly which: number
```

Its old number: 13 for Enter, 27 for Escape.

### location

```ts
readonly location: number
```

1 for a modifier on the left, 2 on the right, 3 for the keypad, 0 for the others.

### repeat

```ts
readonly repeat: boolean
```

True when the key is held down.

### isComposing

```ts
readonly isComposing: boolean
```

For the code that reads it: nidium sends no key while a text is composed.

## Modifiers

### ctrlKey

```ts
readonly ctrlKey: boolean
readonly shiftKey: boolean
readonly altKey: boolean
readonly metaKey: boolean
getModifierState(key: string): boolean
```

The keys that are down with it. `metaKey` is Cmd on a Mac.

## Events

### keydown

```ts
addEventListener("keydown" | "keyup", (event: KeyboardEvent) => void)
```

A key is pressed, or released. `preventDefault()` on the first one stops what the key does: typing, moving the caret, the Tab key.

### keypress

```ts
addEventListener("keypress", (event: KeyboardEvent) => void)
```

A text was typed: `key` is the character.
