---
title: KeyboardEvent
description: "A keyboard event, with the key and the modifiers."
---

# KeyboardEvent

A keyboard event, with the key and the modifiers. It's an [`Event`](event.md), sent to the focused element, or to the body.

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

The name of the key: `"a"`, `"Enter"`, `"ArrowLeft"`, `"Escape"`, `" "`.

For `keydown`, this is the key as named on a US keyboard, whatever layout the user has. The typed text is in the `keypress` event, or in the `input` event of a field.

### code

```ts
readonly code: string
```

The physical position of the key: `"KeyA"`, `"Digit1"`, `"ShiftLeft"`, `"Numpad5"`.

### keyCode

```ts
readonly keyCode: number
readonly charCode: number
readonly which: number
```

The old numeric code of the key: 13 for Enter, 27 for Escape.

### location

```ts
readonly location: number
```

1 for a modifier on the left, 2 for a modifier on the right, 3 for the keypad, 0 for the other keys.

### repeat

```ts
readonly repeat: boolean
```

True if the event repeats because the key is held down.

### isComposing

```ts
readonly isComposing: boolean
```

Exists for code that reads it. nidium sends no key events while text is being composed.

## Modifiers

### ctrlKey

```ts
readonly ctrlKey: boolean
readonly shiftKey: boolean
readonly altKey: boolean
readonly metaKey: boolean
getModifierState(key: string): boolean
```

The modifier keys that are held down. `metaKey` is Cmd on a Mac.

## Events

### keydown

```ts
addEventListener("keydown" | "keyup", (event: KeyboardEvent) => void)
```

Fired when a key is pressed or released. `preventDefault()` on `keydown` cancels the action of the key: typing, moving the caret, or moving the focus with Tab.

### keypress

```ts
addEventListener("keypress", (event: KeyboardEvent) => void)
```

Fired when text is typed. `key` is the character.
