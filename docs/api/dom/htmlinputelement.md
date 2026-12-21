---
title: HTMLInputElement
description: "An <input>: a text field, a checkbox, a radio button or a button."
classes: HTMLInputElement HTMLTextAreaElement
---

# HTMLInputElement

An `<input>`: a text field, a checkbox, a radio button or a button. `HTMLTextAreaElement`, the class of `<textarea>`, has what is about text.

How the user edits one is in [Forms and focus](../../guide/dom/forms-and-focus.md).

## Value

### type

```ts
type: string
```

What it is. `"text"`, `"search"`, `"url"`, `"tel"`, `"email"`, `"password"` and `"number"` are edited as text. `"checkbox"`, `"radio"`, `"button"`, `"submit"`, `"reset"` and `"hidden"` work too.

The others (`"range"`, `"date"`, `"color"`, `"file"`...) only show their value.

### value

```ts
value: string
```

What the field has. Setting it fires no event, puts the caret at the end, and forgets what can be undone.

### defaultValue

```ts
defaultValue: string
```

The value it starts with, which `form.reset()` gives back.

### valueAsNumber

```ts
valueAsNumber: number
```

The value as a number, for the types `"number"` and `"range"`. `NaN` when it's empty.

### placeholder

```ts
placeholder: string
```

What is shown in gray while it's empty.

### readOnly

```ts
readOnly: boolean
```

The user can't change it.

### maxLength

```ts
maxLength: number
minLength: number
```

The most the user can type or paste, -1 for no limit. `minLength` is kept, and not checked.

### textLength

```ts
readonly textLength: number
```

The length of the value, for a `<textarea>`.

## Checkboxes and radio buttons

### checked

```ts
checked: boolean
```

Whether it's checked. Checking a radio button unchecks the others that have its `name`, in its form.

### defaultChecked

```ts
defaultChecked: boolean
```

How it starts, which `form.reset()` gives back.

### indeterminate

```ts
indeterminate: boolean
```

Neither checked nor unchecked, until a click. `:indeterminate` matches it.

## Selection

Offsets are in UTF-16 code units, as the ones of a string.

### selectionStart

```ts
selectionStart: number | null
selectionEnd: number | null
selectionDirection: "forward" | "backward" | "none" | null
```

Where the selection starts and ends. Both are the caret when nothing is selected. Null for a control that has no text.

### setSelectionRange()

```ts
setSelectionRange(start: number, end: number, direction?: "forward" | "backward" | "none"): void
```

Selects a part of the text, or moves the caret when `start` and `end` are the same.

### select()

```ts
select(): void
```

Selects everything.

### setRangeText()

```ts
setRangeText(text: string): void
setRangeText(text: string, start: number, end: number, mode?: "select" | "start" | "end" | "preserve"): void
```

Replaces the selection, or another part of the text. `mode` says what is selected afterwards.

## Look

### textFormats

```ts
textFormats: TextFormat[]

interface TextFormat {
    start: number
    end: number
    bold?: boolean
    italic?: boolean
    underline?: boolean
    strike?: boolean
    color?: string
    background?: string
    size?: number
}
```

The look of parts of the text, to make a rich text editor. It's an addition of nidium: see [Rich text](../../guide/dom/forms-and-focus.md#rich-text-textformats).

### size

```ts
size: number
rows: number
cols: number
wrap: string
```

`rows` and `cols` give a `<textarea>` its size, when CSS doesn't. `size` and `wrap` are kept, without effect.

## Every control

`<button>` (`HTMLButtonElement`), `<select>` (`HTMLSelectElement`) and `<textarea>` have these too.

### name

```ts
name: string
```

Its name in its form.

### disabled

```ts
disabled: boolean
```

It can't be used, nor have the focus. `:disabled` matches it.

### form

```ts
readonly form: HTMLFormElement | null
```

The form it's in, or the one its `form` attribute names.

### labels

```ts
readonly labels: NodeList
```

The `<label>` elements it has.

### checkValidity()

```ts
checkValidity(): boolean
reportValidity(): boolean
setCustomValidity(message: string): void
readonly willValidate: boolean
readonly validationMessage: string
```

Nothing is validated: these always say that the value is fine. Check it yourself.

## Attributes without effect

### required

```ts
required: boolean
pattern: string
min: string
max: string
step: string
multiple: boolean
accept: string
alt: string
src: string
autocomplete: string
inputMode: string
dirName: string
readonly list: null
readonly files: null
```

Kept as attributes. `inputMode` chooses the keyboard on a phone. `:required` and `:optional` match, but the value isn't checked.

## Events

### input

```ts
addEventListener("input", (event: InputEvent) => void)
```

The user changed the value. `beforeinput` comes before, and can refuse the change with `preventDefault()`. See [`InputEvent`](inputevent.md).

### change

```ts
addEventListener("change", (event: Event) => void)
```

The user is done: the field lost the focus or Enter was pressed, or a box was checked.
