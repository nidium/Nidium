---
title: HTMLInputElement
description: "An <input>: a text field, a checkbox, a radio button or a button."
classes: HTMLInputElement HTMLTextAreaElement
---

# HTMLInputElement

An `<input>`: a text field, a checkbox, a radio button or a button. `HTMLTextAreaElement`, the class of `<textarea>`, has the members related to text.

To learn how the user edits a field, see [Forms and focus](../../guide/dom/forms-and-focus.md).

## Value

### type

```ts
type: string
```

The type of control. `"text"`, `"search"`, `"url"`, `"tel"`, `"email"`, `"password"` and `"number"` are edited as text. `"checkbox"`, `"radio"`, `"button"`, `"submit"`, `"reset"` and `"hidden"` work too.

The other types (`"range"`, `"date"`, `"color"`, `"file"`...) only show their value.

### value

```ts
value: string
```

The content of the field. Setting it fires no event, puts the caret at the end, and clears the undo history.

### defaultValue

```ts
defaultValue: string
```

The initial value, restored by `form.reset()`.

### valueAsNumber

```ts
valueAsNumber: number
```

The value as a number, for the types `"number"` and `"range"`. `NaN` if the field is empty.

### placeholder

```ts
placeholder: string
```

The text shown in gray while the field is empty.

### readOnly

```ts
readOnly: boolean
```

True if the user can't change the value.

### maxLength

```ts
maxLength: number
minLength: number
```

The maximum length the user can type or paste, -1 for no limit. `minLength` is kept, but not checked.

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

True if the control is checked. Checking a radio button unchecks the others with the same `name` in its form.

### defaultChecked

```ts
defaultChecked: boolean
```

The initial state, restored by `form.reset()`.

### indeterminate

```ts
indeterminate: boolean
```

True if the control is neither checked nor unchecked, until a click. `:indeterminate` matches it.

## Selection

Offsets are in UTF-16 code units, like string indexes.

### selectionStart

```ts
selectionStart: number | null
selectionEnd: number | null
selectionDirection: "forward" | "backward" | "none" | null
```

The start, the end and the direction of the selection. The start and the end are both the position of the caret when nothing is selected. Null for a control without text.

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

Replaces the selection, or another part of the text. `mode` sets the selection afterwards.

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

The look of parts of the text, used to build a rich text editor. It's a nidium addition: see [Rich text](../../guide/dom/forms-and-focus.md#rich-text-textformats).

### size

```ts
size: number
rows: number
cols: number
wrap: string
```

`rows` and `cols` set the size of a `<textarea>` when CSS doesn't. `size` and `wrap` are kept, but have no effect.

## Every control

`<button>` (`HTMLButtonElement`), `<select>` (`HTMLSelectElement`) and `<textarea>` have these too.

### name

```ts
name: string
```

The name of the control in its form.

### disabled

```ts
disabled: boolean
```

True if the control can't be used or have the focus. `:disabled` matches it.

### form

```ts
readonly form: HTMLFormElement | null
```

The form that contains the control, or the form named by its `form` attribute.

### labels

```ts
readonly labels: NodeList
```

The `<label>` elements of the control.

### checkValidity()

```ts
checkValidity(): boolean
reportValidity(): boolean
setCustomValidity(message: string): void
readonly willValidate: boolean
readonly validationMessage: string
```

Nothing is validated, so these always report a valid value. Check it yourself.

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

Kept as attributes. `inputMode` selects the keyboard on a phone. `:required` and `:optional` match, but the value isn't checked.

## Events

### input

```ts
addEventListener("input", (event: InputEvent) => void)
```

Fired when the user changes the value. `beforeinput` is fired before the change, and `preventDefault()` on it refuses the change. See [`InputEvent`](inputevent.md).

### change

```ts
addEventListener("change", (event: Event) => void)
```

Fired when the user is done: the field lost the focus, Enter was pressed, or a box was checked.
