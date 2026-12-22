---
title: InputEvent
description: "The events fired when text is typed, composed or pasted in a field."
classes: InputEvent CompositionEvent ClipboardEvent DataTransfer
---

# InputEvent

The events fired when text is typed, composed or pasted in a field. `InputEvent` is an [`Event`](event.md).

```js
field.addEventListener("beforeinput", (event) => {
    if (event.data && /\D/.test(event.data)) event.preventDefault();     // digits only
});
```

## InputEvent

### inputType

```ts
readonly inputType: string
```

The type of change: `"insertText"`, `"insertLineBreak"`, `"insertFromPaste"`, `"insertCompositionText"`, `"deleteContentBackward"`, `"deleteWordBackward"`, `"deleteByCut"`, `"historyUndo"`...

### data

```ts
readonly data: string | null
```

The added text, or null.

### isComposing

```ts
readonly isComposing: boolean
```

True while text is being composed.

### dataTransfer

```ts
readonly dataTransfer: DataTransfer | null
getTargetRanges(): []
```

Always null, and an empty list. They exist for code that reads them.

## CompositionEvent

Fired when an accent is typed with two keys, or when an input method for Chinese or Japanese is used: `compositionstart`, `compositionupdate`, then `compositionend`, with the text in `data`.

## ClipboardEvent

The class of the `copy`, `cut` and `paste` events.

### clipboardData

```ts
readonly clipboardData: DataTransfer | null
```

The copied or pasted data. Only text is supported.

### getData()

```ts
getData(type: string): string
setData(type: string, text: string): void
clearData(type?: string): void
readonly types: string[]
readonly files: []
```

The members of `DataTransfer`. To copy something other than the selection, cancel the event and set your own text:

```js
field.addEventListener("copy", (event) => {
    event.clipboardData.setData("text/plain", "my text");
    event.preventDefault();
});
```

## Events

### beforeinput

```ts
addEventListener("beforeinput" | "input", (event: InputEvent) => void)
```

Fired before and after the user changes the value. Canceling `beforeinput` refuses the change.

### paste

```ts
addEventListener("copy" | "cut" | "paste", (event: ClipboardEvent) => void)
```

Fired when the user copies, cuts or pastes. Canceling `paste` prevents the text from being added.
