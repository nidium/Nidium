---
title: Forms and focus
---

# Forms and focus

This page covers keyboard focus, text input and forms: `focus()` and the Tab key, `<input>` and `<textarea>` that the
user edits (caret, selection, the editing keys of the system, clipboard, undo, input methods), `textFormats` to build a rich text editor
on a field, buttons, checkboxes, radio buttons and the `submit` event. The user can't open a `<select>`, and
validation isn't supported. For keyboard events in general, see [Nodes and events](nodes-and-events.md#the-keyboard).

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

- These elements can have the focus: `<input>` (except `type="hidden"`), `<textarea>`, `<select>`, `<button>` and
  `<summary>` that aren't disabled, `<a>` with an `href`, and any element with a `tabindex` attribute.
- From a script, use `element.focus()`, `element.blur()`, `document.activeElement` and `document.hasFocus()`.
- Events: the element that loses the focus gets `blur` then `focusout`, and the element that receives it gets `focus`
  then `focusin` (`FocusEvent`, with `relatedTarget`). `blur` and `focus` don't bubble; `focusout` and `focusin` do.
- The mouse: a press focuses the closest element under it that can have the focus, and removes the focus when there is
  none (unless `mousedown` was canceled).
- The Tab key goes to the next focusable element, in document order (positive `tabindex` first, `tabindex="-1"` is
  skipped), and Shift+Tab goes to the previous one. Elements that aren't displayed are skipped. Tab selects the whole
  content of an `<input>`, and nothing in a `<textarea>`.
- A `<label>` focuses its control (and clicks it). `autofocus` sets the focus when the layout is ready.
- Enter clicks a focused button or link; the space bar, when released, clicks a focused button, checkbox or
  radio button.
- CSS: `:focus`, `:focus-within`, and `:focus-visible`, which matches after a key press and always for a text field,
  but not after a click on a button. The default stylesheet draws
  `:focus-visible { outline: 2px solid accentcolor; outline-offset: 1px }`; override it to use your own look:

```css
.btn:focus-visible { outline: 3px solid rgba(0, 122, 255, 0.45); }
.field:focus { outline: 3px solid rgba(0, 122, 255, 0.45); }
```

When the window loses the system focus, `window` gets `blur` and the caret is hidden. It gets `focus` when the focus
comes back.

## Text fields

`<textarea>` and the `<input>` types `text`, `search`, `url`, `tel`, `email`, `password` and `number` (edited as text,
with no arrows and no check of the value) are edited by the user.

- **The value** is `value`. Setting it from a script puts the caret at the end, and fires no event (as in a browser).
- **The selection** is `selectionStart` and `selectionEnd`, and `setSelectionRange(start, end)` changes it. Offsets
  are UTF-16 code units, as in JS. The caret only stops between characters (an emoji made of several code points is
  one).
- **Each change** the user makes fires `beforeinput`, which can refuse it, then `input`. `change` fires when the field
  loses the focus or on Enter, if the value changed.
- Display: the field draws its value as a paragraph, scrolled to keep the caret in view, with the selection and a
  blinking caret in `caret-color`. A password shows one bullet per character. The wheel scrolls a `<textarea>` whose
  text doesn't fit.
- The mouse: a press places the caret, a drag selects, a double click selects a word, and a triple click selects the
  line.

On a phone, the attributes of the field choose its keyboard: `type`, `inputmode` (`numeric`, `decimal`, `email`...),
`enterkeyhint` (`done`, `go`, `next`, `search`, `send`...), `autocapitalize` and `autocorrect`.

All the members of a field are in [`HTMLInputElement`](../../api/dom/htmlinputelement.md), and those of its events in
[`InputEvent`](../../api/dom/inputevent.md).

React's controlled inputs and Vue's `v-model` work. When the user types, the field changes its value without going
through the `value` property, which React replaces to track its own writes.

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
| Ctrl+A, Ctrl+E, Ctrl+B, Ctrl+F, Ctrl+P, Ctrl+N, Ctrl+D, Ctrl+H, Ctrl+K | the standard keys of macOS text fields |

On Windows and Linux, Ctrl replaces Cmd for the clipboard, select all, undo and redo (Ctrl+Y also redoes), and it replaces Alt to
move or delete by word. Home and End go to the start and the end of the line, and Ctrl+Home and Ctrl+End to the start
and the end of the text. The last row of the table is for macOS only.

Enter in an `<input>` clicks the submit button of the form, if there is one. When that button is disabled, nothing is
submitted.

A `keydown` listener that calls `preventDefault()` stops the key from doing any of this.

## Clipboard, undo, composition

- **Clipboard**: copy, cut and paste fire `copy`, `cut`, `paste` (`ClipboardEvent`, `clipboardData` with
  `"text/plain"`). Canceling `paste` stops it; canceling `copy` or `cut` and calling
  `e.clipboardData.setData("text/plain", text)` puts that text in the clipboard. A password field copies nothing. To
  use the system clipboard directly, call `document.setPasteBuffer(text)` and `document.getPasteBuffer()`. Only text
  is supported.
- **Undo**: each field keeps the value and the selection from before each group of edits, up to 256 groups. Typing or
  deleting in a row is one group, until a space. Setting the value from a script clears the history.
- **Composition** (a dead key, an input method for Chinese or Japanese): the text being composed is in the value,
  underlined, between `compositionstart` and `compositionend` (with `compositionupdate` and `input` events of type
  `insertCompositionText`); keys go to the input method meanwhile. The field calls
  `window.setTextInputArea(x, y, w, h)` with the position of the caret, so the candidates window shows next to it.

Tests can type: call `field.focus()`, then `window.fireEvent("keypress", { char: "a" })` for text,
`window.fireEvent("keydown", { keyCode: 8 })` and `"keyup"` for a key, `window._ontextedit({ val: "´", start: 1 })`
for a text being composed. If a test copies or pastes, replace `document.setPasteBuffer` and `document.getPasteBuffer`
first, because they use the real clipboard of the person running it.

## Rich text: textFormats

`textFormats` (a nidium addition) is a property of `<input>` and `<textarea>`. It's a list of parts of the value, each
with its own look. The field draws its paragraph with them, so the caret, the selection and the mouse follow the
different sizes and fonts:

```js
editor.textFormats = [
    { start: 0, end: 5, bold: true },
    { start: 6, end: 11, italic: true, color: "#e0383e" },
    { start: 12, end: 20, underline: true, background: "#ffe066", size: 22 }
];
```

- Members: `start`, `end` (offsets in the value, UTF-16), `bold`, `italic`, `underline`, `strike` (booleans), `color`,
  `background` (CSS colors), `size` (pixels). Later formats in the list override earlier ones.
- Editing doesn't update the formats. When the value changes, you have to move them yourself, in an `input` listener:
  find what was replaced (from the caret and the old value) and shift the parts after it.
- Formats aren't used for a password field or while the placeholder shows.

You can build a complete editor this way on a `<textarea>`: keep one number per code unit for its look, add a toolbar,
and rebuild the formats after each `input`.

## Buttons, checkboxes, radio buttons

- `<button>` (and `<input type="button|submit|reset">`): displayed with its label centered (the default stylesheet
  uses `align-content: center`). A `type="submit"` button (the default `type` of `<button>`) submits its form when
  clicked, and `type="reset"` resets it. `disabled` stops clicks.
- `<input type="checkbox">`: a click toggles `checked` (and `indeterminate` is cleared), then `input` and `change`
  fire; canceling the click restores it. It's drawn as a box (style it with CSS: `width`, `height`, `border`,
  `border-radius`, `background`) with a filled square of the text color when checked.
- `<input type="radio">`: a click checks it and unchecks the other buttons of its group (same `name`, same form). It's
  drawn round.
- `<label>` (`for` or wrapping): a click on it clicks its control.

Most applications build their own sliders, switches or segmented controls from elements: a `<div>` with
`tabindex="0"`, a class for its state, and keys handled in `keydown`.

## Forms

- Submitting (clicking a submit button, or pressing Enter in an `<input>`) fires `submit` (`SubmitEvent` with
  `submitter`) on the form. **Nothing else happens**, whether or not you call `preventDefault()`: there is no page to
  send it to. Read the values in the listener and send them with `HTTP` if needed.
- `form.reset()` fires `reset`, then restores the controls to the values of their attributes.
- `form.submit()` does nothing.
- There is no `FormData`: collect values with `form.elements`.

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

- `<select>` only shows the text of its selected option. The user can't open it, but `value`, `selectedIndex`,
  `options` and `selectedOptions` work from scripts. Use a custom control.
- Validation: `checkValidity()` and `reportValidity()` always return true, `validationMessage` is empty, `:valid`
  always matches, and `required`/`pattern`/`min`/`max` check nothing.
- `type="range"`, `date`, `time`, `color`, `file` show their value as text, and can't be edited.
- Also not supported: `contenteditable`, selecting page text, drag and drop of text, spell checking, the `select` and
  `selectionchange` events, and a scroll bar in a `<textarea>`.

## Pitfalls

- Setting `field.value` from a script fires no `input` or `change`, and clears the undo history.
- Submitting a form never navigates. Without a `submit` listener it does nothing visible.
- `<select>` can't be used by the user.
- `type="number"` accepts any text: check the value yourself.
- Keys only reach a field while it has the focus: call `focus()` (or `autofocus`) before typing in a test.
