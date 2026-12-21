---
title: Forms and focus
---

# Forms and focus

What a standard application gets for the keyboard focus, text input and forms: `focus()` and the Tab key,
`<input>` and `<textarea>` that the user edits (caret, selection, keys of macOS, clipboard, undo, input methods),
`textFormats` to build a rich text editor on a field, buttons, checkboxes, radio buttons and the `submit` event.
`<select>` and validation aren't done. Keyboard events in general are in
[Nodes and events](nodes-and-events.md#the-keyboard).

- [The focus](#the-focus)
- [Text fields](#text-fields)
- [Editing keys](#editing-keys)
- [Clipboard, undo, composition](#clipboard-undo-composition)
- [Rich text: textFormats](#rich-text-textformats)
- [Buttons, checkboxes, radio buttons](#buttons-checkboxes-radio-buttons)
- [Forms](#forms)
- [What isn't done](#what-isnt-done)
- [Pitfalls](#pitfalls)

## The focus

- What can have it: `<input>` (but `type="hidden"`), `<textarea>`, `<select>`, `<button>`, `<summary>` that
  aren't disabled, `<a>` with an `href`, and any element with a `tabindex` attribute.
- `element.focus()`, `element.blur()`, `document.activeElement`, `document.hasFocus()`.
- Events: on what loses it `blur` then `focusout`, on what gets it `focus` then `focusin` (`FocusEvent`, with
  `relatedTarget`). `blur` and `focus` don't bubble, `focusout` and `focusin` do.
- The mouse: a press gives the focus to the closest element under it that can have it, and takes it away when
  there is none (unless `mousedown` was canceled).
- The Tab key goes to the next element that can have it, in the order of the document (positive `tabindex`
  first, `tabindex="-1"` is skipped), Shift+Tab to the previous one; elements that aren't displayed are
  skipped. It selects the whole content of an `<input>`, and nothing in a `<textarea>`.
- A `<label>` gives the focus to its control (and clicks it); `autofocus` gives it when the layout is ready.
- Enter clicks a focused button or link; the space bar, when released, clicks a focused button, checkbox or
  radio button.
- CSS: `:focus`, `:focus-within`, and `:focus-visible`, which is true after a key and always for a text field,
  not after a click on a button. The default stylesheet draws `:focus-visible { outline: 2px solid accentcolor;
  outline-offset: 1px }`; override it to give your own look:

```css
.btn:focus-visible { outline: 3px solid rgba(0, 122, 255, 0.45); }
.field:focus { outline: 3px solid rgba(0, 122, 255, 0.45); }
```

When the window loses the focus of the system, `window` gets `blur` and the caret stops showing; `focus` when it
comes back.

## Text fields

`<textarea>` and the `<input>` types `text`, `search`, `url`, `tel`, `email`, `password` and `number` (edited as
text: no arrows, no check of the value) are edited by the user.

- **The value** is `value`. Setting it from a script puts the caret at the end, and fires nothing (as in a browser).
- **The selection** is `selectionStart` and `selectionEnd`, and `setSelectionRange(start, end)` changes it. Offsets are
  UTF-16 code units, as in JS; the caret only stops between characters (an emoji made of several code points is one).
- **Each change** the user makes fires `beforeinput`, which can refuse it, then `input`. `change` comes when the field
  loses the focus or on Enter, if the value changed.
- Display: the field draws its value as a paragraph, scrolled to keep the caret in view, with the selection,
  a blinking caret of `caret-color`, a bullet per character for a password. The wheel scrolls a `<textarea>`
  that has more than it shows.
- The mouse: a press puts the caret, a drag selects, a double click selects a word, a triple click the line.

On a phone, the attributes of the field choose its keyboard: `type`, `inputmode` (`numeric`, `decimal`, `email`...),
`enterkeyhint` (`done`, `go`, `next`, `search`, `send`...), `autocapitalize` and `autocorrect`.

Everything a field has is in [`HTMLInputElement`](../../api/dom/htmlinputelement.md), and what its events say in
[`InputEvent`](../../api/dom/inputevent.md).

React's controlled inputs and Vue's `v-model` work: the field changes its value as the user does, without going
through the `value` property that React replaces to know what it wrote itself.

## Editing keys

On macOS (Cmd is the command key):

| Key | Does |
|---|---|
| Left, Right | a character; with Alt a word, with Cmd the start or end of the line |
| Up, Down | a line (in a `<textarea>`); with Cmd the start or end of the text |
| Home, End | the start or end of the line |
| Backspace, Delete | the character before or after the caret; with Alt a word, with Cmd everything up to the start (Backspace) or the end (Delete) of the line |
| Shift + any of these | extends the selection |
| Enter | a line break in a `<textarea>`; in an `<input>`: `change`, then the form is submitted |
| Cmd+A, Cmd+C, Cmd+X, Cmd+V | select all, copy, cut, paste |
| Cmd+Z, Cmd+Shift+Z | undo, redo |
| Ctrl+A, Ctrl+E, Ctrl+B, Ctrl+F, Ctrl+P, Ctrl+N, Ctrl+D, Ctrl+H, Ctrl+K | the keys of the text fields of macOS |

On Linux, Ctrl replaces Cmd for the clipboard, select all, undo and redo (Ctrl+Y also redoes), and it replaces Alt to
move or delete by word. Home and End go to the start and the end of the line, Ctrl+Home and Ctrl+End to the start and
the end of the text. The last row of the table is for macOS only.

Enter in an `<input>` clicks the submit button of the form, if there is one. When that button is disabled, nothing is
submitted.

A `keydown` listener that calls `preventDefault()` stops the key from doing any of this.

## Clipboard, undo, composition

- **Clipboard**: copy, cut and paste fire `copy`, `cut`, `paste` (`ClipboardEvent`, `clipboardData` with
  `"text/plain"`). Canceling `paste` stops it; canceling `copy` or `cut` and calling
  `e.clipboardData.setData("text/plain", text)` puts that text in the clipboard. A password field copies
  nothing. The clipboard of the system is `document.setPasteBuffer(text)` and `document.getPasteBuffer()`.
  Only text.
- **Undo**: each field keeps the value and the selection before each group of edits (typing or deleting in a row
  is one group, until a space), 256 at most. A value set by a script forgets the history.
- **Composition** (a dead key, an input method for Chinese or Japanese): the text being composed is in the value,
  underlined, between `compositionstart` and `compositionend` (with `compositionupdate` and `input` events of type
  `insertCompositionText`); keys go to the input method meanwhile. `window.setTextInputArea(x, y, w, h)` is set
  for the caret so the candidates window shows next to it.

Tests can type: `field.focus()`, then `window.fireEvent("keypress", { char: "a" })` for text,
`window.fireEvent("keydown", { keyCode: 8 })` and `"keyup"` for a key, `window._ontextedit({ val: "´", start: 1 })`
for a text being composed. A test that copies or pastes replaces `document.setPasteBuffer` and
`document.getPasteBuffer` first: they are the clipboard of whoever runs it.

## Rich text: textFormats

`textFormats` (of nidium, not of the web) is a property of `<input>` and `<textarea>`: a list of parts of the value
that have a look of their own. The field draws its paragraph with them, so the caret, the selection and the
mouse follow the different sizes and fonts:

```js
editor.textFormats = [
    { start: 0, end: 5, bold: true },
    { start: 6, end: 11, italic: true, color: "#e0383e" },
    { start: 12, end: 20, underline: true, background: "#ffe066", size: 22 }
];
```

- Members: `start`, `end` (offsets in the value, UTF-16), `bold`, `italic`, `underline`, `strike` (booleans),
  `color`, `background` (CSS colors), `size` (pixels). The ones later in the list win over the ones before.
- The field stays a plain field: editing doesn't know about the formats. Whoever sets them moves them when the
  value changes, in an `input` listener: find what was replaced (from the caret and the old value) and shift
  the parts after it.
- Not used for a password field nor while the placeholder shows.

A complete editor can be made this way on a `<textarea>`: one number per code unit for its look, a toolbar, and the
formats rebuilt after each `input`.

## Buttons, checkboxes, radio buttons

- `<button>` (and `<input type="button|submit|reset">`): displayed with its label, centered (the default stylesheet
  uses `align-content: center`); a `type="submit"` button (the default `type` of `<button>`) submits its form when
  clicked, `type="reset"` resets it. `disabled` stops clicks.
- `<input type="checkbox">`: a click toggles `checked` (and `indeterminate` is cleared), then `input` and
  `change` fire; canceling the click puts it back. Drawn as a box (style it with CSS: `width`, `height`,
  `border`, `border-radius`, `background`) with a filled square of the text color when checked.
- `<input type="radio">`: a click checks it and unchecks the others of its group (same `name`, same form),
  drawn round.
- `<label>` (`for` or wrapping): a click on it clicks its control.

Most applications make their own controls from elements (a `<div>` with `tabindex="0"`, a class for its state, keys
handled in `keydown`): a slider, a switch, a segmented control.

## Forms

- Submitting (a submit button clicked, Enter in an `<input>`) fires `submit` (`SubmitEvent` with `submitter`) on
  the form. **Nothing else happens**: there is no page to send it to, whether `preventDefault()` was called or
  not. Read the values in the listener and send them with `HTTP` if needed.
- `reset` fires `reset`, then puts the controls back to their attributes.
- `form.submit()` does nothing.
- No `FormData`: collect values with `form.elements`.

```js
form.addEventListener("submit", (e) => {
    e.preventDefault();
    const data = {};
    for (const control of form.elements) {
        if (control.name) data[control.name] = control.type == "checkbox" ? control.checked : control.value;
    }
    save(data);
});
```

## What isn't done

- `<select>`: only shows the text of its selected option. The user can't open it; `value`, `selectedIndex`,
  `options`, `selectedOptions` work from scripts. Use a custom control.
- Validation: `checkValidity()` and `reportValidity()` are always true, `validationMessage` is empty, `:valid`
  always matches, `required`/`pattern`/`min`/`max` check nothing.
- `type="range"`, `date`, `time`, `color`, `file`: shown as their value in text, not editable.
- `contenteditable`, selecting the text of the page, drag and drop of text, spell checking, the `select` and
  `selectionchange` events, a scrollbar in a `<textarea>`.

## Pitfalls

- Setting `field.value` from a script fires no `input` nor `change`, and clears the undo history.
- Submitting a form never navigates; without a `submit` listener it does nothing visible.
- `<select>` can't be used by the user.
- `type="number"` accepts any text: check the value yourself.
- Keys reach a field only while it has the focus: call `focus()` (or `autofocus`) before typing in a test.
