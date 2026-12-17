---
title: InputEvent
description: "What is typed in a field, composed and pasted."
classes: InputEvent CompositionEvent ClipboardEvent DataTransfer
---

# InputEvent

What is typed in a field, composed and pasted. It's an [`Event`](event.md).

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

What is done: `"insertText"`, `"insertLineBreak"`, `"insertFromPaste"`, `"insertCompositionText"`, `"deleteContentBackward"`, `"deleteWordBackward"`, `"deleteByCut"`, `"historyUndo"`...

### data

```ts
readonly data: string | null
```

The text that is added, or null.

### isComposing

```ts
readonly isComposing: boolean
```

True while a text is composed.

### dataTransfer

```ts
readonly dataTransfer: DataTransfer | null
getTargetRanges(): []
```

For the code that reads them: null, and an empty list.

## CompositionEvent

An accent made of two keys, or an input method for Chinese or Japanese: `compositionstart`, `compositionupdate`, then `compositionend`, with the text in `data`.

## ClipboardEvent

`copy`, `cut` and `paste`.

### clipboardData

```ts
readonly clipboardData: DataTransfer | null
```

What is copied or pasted. Only text.

### getData()

```ts
getData(type: string): string
setData(type: string, text: string): void
clearData(type?: string): void
readonly types: string[]
readonly files: []
```

What a `DataTransfer` has. To copy something else than the selection, cancel the event and give your text:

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

Before the user changes the value, and after. Canceling the first one refuses the change.

### paste

```ts
addEventListener("copy" | "cut" | "paste", (event: ClipboardEvent) => void)
```

The clipboard is used. Canceling `paste` adds nothing.
