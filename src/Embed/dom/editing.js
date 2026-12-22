/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What the user does in a text field (<input>, <textarea>) : typing, the
    keys that move the caret and delete, the selection with the mouse, the
    clipboard, undo, and the text being composed (dead keys, input methods).

    The value and the selection are the ones of the element (html.js) : this
    changes them as the user would, with the events ("beforeinput", "input",
    "change", "composition*", "copy", "cut", "paste"). Offsets are UTF-16
    code units; the caret only stops between characters (grapheme clusters :
    an emoji is one, whatever it's made of).

    What depends on the lines of the text (up, down, the ends of a line) is
    asked to what displays the field : its paragraph, see hooks.
*/

import * as tree from "./tree.js";
import * as events from "./events.js";
import * as uievents from "./uievents.js";
import * as html from "./html.js";
import * as focusing from "./focus.js";
import * as selectors from "./selectors.js";
import OS from "OS";

const { s_Doc, s_Local } = tree.symbols;
const { getAttr } = tree.internals;
const { rawValue, selectionOf, setSelection, setText, formOwner } = html.internals;
const { InputEvent, CompositionEvent, ClipboardEvent, DataTransfer } = uievents.interfaces;

/* What an element that was edited keeps : see stateOf() */
const s_Edit = Symbol("editing");

const hooks = {
    /*
        The paragraph that displays the value of |element|, laid out, with
        the offsets of the value. null when it isn't displayed.
    */
    paragraph: (element) => null,
    /* The caret of |element| moved, or its focus changed : it has to be seen */
    reveal: (element) => {}
};

/* The keys aren't the same on macOS */
const mac = ["mac", "osx", "darwin", "ios"].includes(`${OS.platform}`.toLowerCase());

let graphemeSegmenter = null, wordSegmenter = null;

function graphemes(text) {
    if (graphemeSegmenter === null) {
        graphemeSegmenter = new Intl.Segmenter(undefined, { granularity: "grapheme" });
    }

    return graphemeSegmenter.segment(text);
}

function words(text) {
    if (wordSegmenter === null) {
        wordSegmenter = new Intl.Segmenter(undefined, { granularity: "word" });
    }

    return wordSegmenter.segment(text);
}

/* {{{ State */
function stateOf(element) {
    let state = element[s_Edit];

    if (state === undefined) {
        state = element[s_Edit] = {
            /* The value after the last edit : a script that changes it drops the history */
            value: null,
            /* What undo and redo bring back : {value, start, end} */
            undo: [], redo: [],
            /* The kind of the last edit and where it left the caret : the next one of the same kind there goes with it */
            kind: "", at: -1,
            /* Where the caret wants to be when it goes up and down, -1 once it moved otherwise */
            goal: -1,
            /* The text being composed : {start, end} in the value */
            composition: null,
            /* The value when the field got the focus : "change" is fired when it's another one */
            initial: rawValue(element)
        };
    }

    return state;
}

function isPassword(element) {
    return element[s_Local] === "input" && element.type === "password";
}

/* A text field the user can type in */
function isEditable(element) {
    return focusing.isTextField(element) && !selectors.isDisabled(element) && getAttr(element, "readonly") === null;
}

/* The end of a selection that moves, and the one that doesn't */
function focusOf(selection) {
    return selection.direction === "backward" ? selection.start : selection.end;
}

function anchorOf(selection) {
    return selection.direction === "backward" ? selection.end : selection.start;
}

function select(element, anchor, focus) {
    setSelection(element, Math.min(anchor, focus), Math.max(anchor, focus),
                 focus < anchor ? "backward" : (focus > anchor ? "forward" : "none"));
    hooks.reveal(element);
}
/* }}} */

/* {{{ Where the caret can go */
/* The paragraph of a field, when its lines tell something */
function paragraphOf(element, value) {
    return value === "" || element[s_Local] !== "textarea" ? null : hooks.paragraph(element);
}

/* The index of the line of |lines| (7 numbers each, see Paragraph.lines()) that has |offset| */
function lineOf(lines, offset) {
    let index = 0;

    for (let i = 7; i < lines.length && lines[i] <= offset; i += 7) {
        index = i;
    }

    return index;
}

function isWord(segment) {
    return segment.isWordLike || /[\p{L}\p{N}]/u.test(segment.segment);
}

/* The next place of the caret after |offset| (before, without |forward|), by character, word or line */
function boundary(element, offset, forward, unit) {
    const value = rawValue(element);
    const length = value.length;

    if (isPassword(element) && unit === "word") {
        /* Its words aren't shown */
        unit = "line";
    }

    switch (unit) {
        case "character": {
            if (forward) {
                if (offset >= length) {
                    return length;
                }

                const at = graphemes(value).containing(offset);

                return at.index + at.segment.length;
            }

            return offset <= 0 ? 0 : graphemes(value).containing(offset - 1).index;
        }
        case "word": {
            const segments = words(value);

            /* Over what isn't a word, then to the end of the word (to its start, backward) */
            while (forward ? offset < length : offset > 0) {
                const at = segments.containing(forward ? offset : offset - 1);

                offset = forward ? at.index + at.segment.length : at.index;

                if (isWord(at)) {
                    break;
                }
            }

            return offset;
        }
        case "line": {
            const paragraph = paragraphOf(element, value);

            if (paragraph === null) {
                /* The lines of the value */
                if (element[s_Local] !== "textarea") {
                    return forward ? length : 0;
                }

                const end = value.indexOf("\n", offset);

                return forward ? (end < 0 ? length : end) : value.lastIndexOf("\n", offset - 1) + 1;
            }

            const lines = paragraph.lines();
            const line = lineOf(lines, offset);

            if (!forward) {
                return lines[line];
            }

            let end = Math.min(lines[line + 1], length);

            if (end < length && value[end] !== "\n") {
                /* A line broken by its width : before the spaces it ends with, where the caret is still in it */
                while (end > lines[line] && /\s/.test(value[end - 1])) {
                    end--;
                }
            }

            return Math.max(end, offset);
        }
        default:
            return forward ? length : 0;
    }
}

/* Where the caret goes from |offset| one line down (or up) */
function vertical(element, state, offset, down) {
    const value = rawValue(element);
    const paragraph = paragraphOf(element, value);

    if (paragraph === null) {
        return down ? value.length : 0;
    }

    const lines = paragraph.lines();
    const line = lineOf(lines, offset) + (down ? 7 : -7);

    if (line < 0) {
        return 0;
    }

    if (line >= lines.length) {
        return value.length;
    }

    if (state.goal < 0) {
        state.goal = paragraph.caret(offset)[0];
    }

    const at = paragraph.offsetAt(state.goal, lines[line + 3] + lines[line + 5] / 2);

    return Math.max(lines[line], Math.min(at, lines[line + 1], value.length));
}

/* The word around |offset| : [start, end] */
function wordAt(element, offset) {
    const value = rawValue(element);

    if (value === "" || isPassword(element)) {
        return [0, value.length];
    }

    const at = words(value).containing(Math.min(offset, value.length - 1));

    return [at.index, at.index + at.segment.length];
}

/* The line of the value around |offset| */
function lineAt(element, offset) {
    const value = rawValue(element);

    if (element[s_Local] !== "textarea") {
        return [0, value.length];
    }

    const end = value.indexOf("\n", offset);

    return [value.lastIndexOf("\n", offset - 1) + 1, end < 0 ? value.length : end];
}
/* }}} */

/* {{{ Changes */
function inputEvent(element, type, state, inputType, data, cancelable) {
    return events.fire(element, new InputEvent(type, {
        bubbles: true, cancelable, composed: true, view: globalThis, data, inputType,
        isComposing: state.composition !== null
    }));
}

/* Forgets what can be undone when the value isn't the one the last edit left */
function checkHistory(state, value) {
    if (state.value !== null && state.value !== value) {
        state.undo.length = 0;
        state.redo.length = 0;
        state.kind = "";
    }
}

/*
    Replaces [start, end) of the value by |text| as the user does : "beforeinput"
    (a listener can refuse), the change, then "input". The caret goes after
    the text, or where |caret| says.
*/
function replace(element, start, end, text, inputType, data = text === "" ? null : text, caret = -1) {
    const state = stateOf(element);
    const composing = inputType === "insertCompositionText";

    if (!inputEvent(element, "beforeinput", state, inputType, data, !composing) && !composing) {
        return false;
    }

    /* What the listeners left */
    const value = rawValue(element);
    const selection = selectionOf(element);

    start = Math.min(start, value.length);
    end = Math.max(Math.min(end, value.length), start);

    checkHistory(state, value);

    /* Typing, or deleting, in a row is undone at once */
    const kind = composing ? "compose" : (inputType === "insertText" || inputType.startsWith("deleteContent") ? inputType : "");

    if (kind === "" || kind !== state.kind || state.at !== (inputType === "insertText" ? start : focusOf(selection))
        || (text === " " && !composing)) {
        state.undo.push({ value, start: selection.start, end: selection.end });

        if (state.undo.length > 256) {
            state.undo.shift();
        }
    }

    state.redo.length = 0;
    state.kind = kind;

    const next = value.slice(0, start) + text + value.slice(end);

    if (caret < 0) {
        caret = start + text.length;
    }

    setText(element, next, caret, caret);

    state.value = next;
    state.at = caret;
    state.goal = -1;

    hooks.reveal(element);
    inputEvent(element, "input", state, inputType, data, false);

    return true;
}

/* Undo, or redo */
function history(element, back) {
    const state = stateOf(element);
    const value = rawValue(element);

    checkHistory(state, value);

    const from = back ? state.undo : state.redo;
    const inputType = back ? "historyUndo" : "historyRedo";

    if (from.length === 0 || !inputEvent(element, "beforeinput", state, inputType, null, true)) {
        return;
    }

    const selection = selectionOf(element);
    const entry = from.pop();

    (back ? state.redo : state.undo).push({ value: rawValue(element), start: selection.start, end: selection.end });

    setText(element, entry.value, entry.start, entry.end);

    state.value = entry.value;
    state.kind = "";
    state.goal = -1;

    hooks.reveal(element);
    inputEvent(element, "input", state, inputType, null, false);
}

/* Ends the composition : |text| is what it gave */
function endComposition(element, state, text) {
    state.composition = null;
    state.kind = "";

    events.fire(element, new CompositionEvent("compositionend", {
        bubbles: true, cancelable: false, composed: true, view: globalThis, data: text
    }));
}

/* The user typed (or pasted) |text| : it replaces what is selected */
function insert(element, text, inputType = "insertText") {
    if (!isEditable(element)) {
        return false;
    }

    const state = stateOf(element);
    const value = rawValue(element);
    const selection = selectionOf(element);
    let start = selection.start, end = selection.end;

    if (state.composition !== null) {
        /* What was composed becomes this text */
        start = state.composition.start;
        end = state.composition.end;
    }

    if (element[s_Local] === "textarea") {
        text = text.replace(/\r\n?/g, "\n");
    } else {
        /* One line */
        text = text.replace(/[\r\n]+/g, inputType === "insertText" ? "" : " ");
    }

    const max = parseInt(getAttr(element, "maxlength"), 10);

    if (max >= 0) {
        let room = Math.max(max - (value.length - (end - start)), 0);

        if (room < text.length) {
            /* Whole characters only */
            const code = text.charCodeAt(room - 1);

            if (room > 0 && code >= 0xD800 && code <= 0xDBFF) {
                room--;
            }

            text = text.slice(0, room);
        }
    }

    if (state.composition !== null) {
        replace(element, start, end, text, "insertCompositionText", text);
        endComposition(element, state, text);

        return true;
    }

    if (text === "" && start === end) {
        return true;
    }

    return replace(element, start, end, text, inputType, inputType === "insertLineBreak" ? null : text);
}

/* Deletes what is selected, or from the caret to the next boundary */
function remove(element, forward, unit) {
    if (!isEditable(element)) {
        return false;
    }

    const selection = selectionOf(element);
    let start = selection.start, end = selection.end;

    if (start === end) {
        const to = boundary(element, start, forward, unit);

        start = Math.min(start, to);
        end = Math.max(end, to);

        if (start === end && unit === "line" && forward && rawValue(element)[end] === "\n") {
            /* At the end of its line : the line break */
            end++;
        }
    } else {
        unit = "character";
    }

    if (start === end) {
        return true;
    }

    return replace(element, start, end, "",
                   `delete${unit === "word" ? "Word" : (unit === "line" ? "SoftLine" : "Content")}${forward ? "Forward" : "Backward"}`);
}

/* Moves the caret, or the end of the selection with |extend| */
function move(element, forward, unit, extend) {
    const state = stateOf(element);
    const selection = selectionOf(element);
    const focus = focusOf(selection);
    const goal = state.goal;
    let to;

    if (!extend && selection.start !== selection.end && unit === "character") {
        /* To the end of what was selected */
        to = forward ? selection.end : selection.start;
    } else if (unit === "vertical") {
        state.goal = goal;
        to = vertical(element, state, focus, forward);
    } else {
        to = boundary(element, focus, forward, unit);
    }

    const kept = unit === "vertical" ? state.goal : -1;

    select(element, extend ? anchorOf(selection) : to, to);

    state.goal = kept;
    state.kind = "";
}

function selectAll(element) {
    setSelection(element, 0, rawValue(element).length, "none");
    stateOf(element).kind = "";
    hooks.reveal(element);
}

/* "copy", "cut" or "paste" */
function clipboard(element, type) {
    const doc = element[s_Doc];
    const transfer = new DataTransfer();
    const fire = () => events.fire(element, new ClipboardEvent(type, {
        bubbles: true, cancelable: true, composed: true, clipboardData: transfer
    }));

    if (type === "paste") {
        const text = typeof doc.getPasteBuffer == "function" ? doc.getPasteBuffer() : null;

        if (text !== null && text !== undefined) {
            transfer.setData("text/plain", `${text}`);
        }

        if (fire() && text) {
            insert(element, `${text}`, "insertFromPaste");
        }

        return;
    }

    const selection = selectionOf(element);
    let text = isPassword(element) ? "" : rawValue(element).slice(selection.start, selection.end);
    const allowed = fire();

    if (!allowed) {
        /* What the listener wants in the clipboard */
        text = transfer.types.includes("text/plain") ? transfer.getData("text/plain") : "";
    }

    if (text !== "" && typeof doc.setPasteBuffer == "function") {
        doc.setPasteBuffer(text);
    }

    if (allowed && text !== "" && type === "cut" && isEditable(element)) {
        replace(element, selection.start, selection.end, "", "deleteByCut");
    }
}
/* }}} */

/* {{{ What the window gets */
/* "change", once the user is done with a value that isn't the one the field had */
function commit(element) {
    const state = stateOf(element);
    const value = rawValue(element);

    if (value !== state.initial) {
        state.initial = value;
        events.fire(element, new events.Event("change", { bubbles: true }));
    }
}

/* Enter in an <input> : its form is submitted, by its submit button when it has one */
function submit(element) {
    const form = formOwner(element);

    if (form === null) {
        return;
    }

    for (const control of form.elements) {
        if ((control[s_Local] === "button" || control[s_Local] === "input")
            && (control.type === "submit" || control.type === "image")) {
            if (!control.disabled) {
                control.click();
            }

            return;
        }
    }

    form.requestSubmit();
}

/*
    A key was pressed while |element| had the focus : true when it did something
    here. |native| is the event of nidium (keyCode, shiftKey, altKey, ctrlKey, metaKey).
*/
function keydown(element, native) {
    if (!focusing.isTextField(element) || selectors.isDisabled(element)) {
        return false;
    }

    const state = stateOf(element);

    if (state.composition !== null) {
        /* The keys are the ones of what composes */
        return true;
    }

    const code = native.keyCode | 0;
    const shift = Boolean(native.shiftKey), alt = Boolean(native.altKey);
    const ctrl = Boolean(native.ctrlKey), meta = Boolean(native.metaKey);
    /* The key of the commands, the one that moves by words and the one that moves by lines */
    const command = mac ? meta && !ctrl : ctrl && !alt && !meta;
    const byWord = mac ? alt : ctrl;
    const byLine = mac && meta;
    const multiline = element[s_Local] === "textarea";

    switch (code) {
        case 37: case 39:
            move(element, code === 39, byLine ? "line" : (byWord ? "word" : "character"), shift);
            return true;
        case 38: case 40:
            move(element, code === 40, byLine ? "all" : "vertical", shift);
            return true;
        case 36: case 35:
            move(element, code === 35, !mac && ctrl ? "all" : "line", shift);
            return true;
        case 8: case 46:
            remove(element, code === 46, byLine ? "line" : (byWord ? "word" : "character"));
            return true;
        case 13:
            if (meta || ctrl || alt) {
                return false;
            }

            if (multiline) {
                insert(element, "\n", "insertLineBreak");
            } else {
                commit(element);
                submit(element);
            }

            return true;
    }

    if (command) {
        switch (code) {
            case 65:
                selectAll(element);
                return true;
            case 67:
                clipboard(element, "copy");
                return true;
            case 88:
                clipboard(element, "cut");
                return true;
            case 86:
                clipboard(element, "paste");
                return true;
            case 90:
                if (isEditable(element)) {
                    history(element, !shift);
                }

                return true;
            case 89:
                if (!mac && isEditable(element)) {
                    history(element, false);
                }

                return !mac;
        }

        return false;
    }

    if (mac && ctrl && !meta && !alt) {
        /* The keys of the text fields of macOS */
        switch (code) {
            case 65: case 69:
                move(element, code === 69, "line", shift);
                return true;
            case 66: case 70:
                move(element, code === 70, "character", shift);
                return true;
            case 80: case 78:
                move(element, code === 78, "vertical", shift);
                return true;
            case 68: case 72:
                remove(element, code === 68, "character");
                return true;
            case 75:
                remove(element, true, "line");
                return true;
        }
    }

    return false;
}

/*
    The text being composed changed (a dead key, an input method) : it's in
    the value, where the selection was, until it's replaced by what is typed
    in the end. An empty text ends the composition. |cursor| is where the
    caret is in it, in characters.
*/
function compose(element, text, cursor = -1) {
    if (!isEditable(element)) {
        return;
    }

    const state = stateOf(element);
    let composition = state.composition;

    if (composition === null) {
        if (text === "") {
            return;
        }

        const selection = selectionOf(element);

        composition = state.composition = { start: selection.start, end: selection.end };

        events.fire(element, new CompositionEvent("compositionstart", {
            bubbles: true, cancelable: true, composed: true, view: globalThis,
            data: rawValue(element).slice(selection.start, selection.end)
        }));
    }

    events.fire(element, new CompositionEvent("compositionupdate", {
        bubbles: true, cancelable: false, composed: true, view: globalThis, data: text
    }));

    const start = composition.start, end = composition.end;
    let caret = text.length;

    if (cursor >= 0) {
        /* Characters, as Unicode has them */
        caret = 0;

        for (const char of text) {
            if (cursor-- <= 0) {
                break;
            }

            caret += char.length;
        }
    }

    composition.end = start + text.length;

    replace(element, start, end, text, "insertCompositionText", text, start + caret);

    if (text === "") {
        const last = state.undo[state.undo.length - 1];

        if (last !== undefined && last.value === rawValue(element)) {
            /* Nothing was typed in the end : nothing to undo */
            state.undo.pop();
        }

        endComposition(element, state, "");
    }
}

/*
    The mouse was pressed at |offset| of the value, for the |clicks|-th time
    in a row : the caret goes there, the second click selects the word and the
    third the line. Returns what drag() keeps selected : [start, end].
*/
function press(element, offset, clicks, extend) {
    const state = stateOf(element);

    state.kind = "";
    state.goal = -1;

    if (clicks >= 2) {
        const [start, end] = clicks == 2 ? wordAt(element, offset) : lineAt(element, offset);

        select(element, start, end);

        return [start, end];
    }

    if (extend) {
        const anchor = anchorOf(selectionOf(element));

        select(element, anchor, offset);

        return [anchor, anchor];
    }

    select(element, offset, offset);

    return [offset, offset];
}

/* The mouse moved to |offset| while pressed : |anchor| is what press() returned */
function drag(element, anchor, offset, clicks) {
    let start = offset, end = offset;

    if (clicks >= 2) {
        [start, end] = clicks == 2 ? wordAt(element, offset) : lineAt(element, offset);
    }

    if (start < anchor[0]) {
        select(element, anchor[1], start);
    } else {
        select(element, anchor[0], Math.max(end, anchor[1]));
    }
}

/* {{{ The keyboard of the system */
/*
    What the keyboard on the screen is made for (a touch screen : window.startTextInput()), from
    the attributes of the field, as browsers on phones do
*/
function textInputOptions(element) {
    const attr = (name) => {
        const value = getAttr(element, name);

        return value === null ? "" : value.trim().toLowerCase();
    };
    const multiline = element[s_Local] === "textarea";
    const kind = multiline ? "text" : (attr("type") || "text");
    const modes = { none: "text", text: "text", decimal: "decimal", numeric: "number", tel: "tel",
                    search: "search", email: "email", url: "url" };
    const enterKeys = new Set(["enter", "done", "go", "next", "previous", "search", "send"]);
    /* Names, addresses and secrets are typed as they are */
    const verbatim = kind === "email" || kind === "url" || kind === "password";
    let capitalize = attr("autocapitalize");

    if (capitalize === "off") {
        capitalize = "none";
    } else if (capitalize === "on") {
        capitalize = "sentences";
    } else if (!["none", "sentences", "words", "characters"].includes(capitalize)) {
        capitalize = verbatim ? "none" : "sentences";
    }

    const correct = attr("autocorrect") || attr("spellcheck");

    return {
        type: kind === "password" ? "password" : (modes[attr("inputmode")] ?? kind),
        enterKey: enterKeys.has(attr("enterkeyhint")) ? attr("enterkeyhint") : (kind === "search" ? "search" : "enter"),
        autocapitalize: capitalize,
        autocorrect: correct === "" ? !verbatim : correct === "on" || correct === "true",
        multiline
    };
}

/*
    The keyboard goes when no field has the focus anymore : not between two fields, where the
    focus leaves one before it enters the other
*/
let textInputEnds = false;

/* What the system was last given of the field that has the focus (syncTextInput()) */
let synced = null;

function textInput(element) {
    textInputEnds = false;

    if (isEditable(element) && typeof globalThis.startTextInput == "function") {
        globalThis.startTextInput(textInputOptions(element));
        syncTextInput(element, true);
    }
}

function endTextInput() {
    textInputEnds = true;

    queueMicrotask(() => {
        if (textInputEnds && typeof globalThis.stopTextInput == "function") {
            textInputEnds = false;
            synced = null;
            globalThis.stopTextInput();
        }
    });
}

/*
    Where the system edits a copy of the field itself (iOS : the keyboard of the screen, its
    corrections, the input methods), the copy is the field again (window.setTextInputState()) :
    when it changed, and with |force| after what the system did, which the field may not have
    done (a maxlength, a listener that refused it).
*/
function syncTextInput(element, force = false) {
    if (element === null || !isEditable(element) || typeof globalThis.setTextInputState != "function") {
        return;
    }

    const value = rawValue(element), selection = selectionOf(element);

    if (!force && synced !== null && synced.element === element && synced.value === value
        && synced.start === selection.start && synced.end === selection.end) {
        return;
    }

    synced = { element, value, start: selection.start, end: selection.end };
    globalThis.setTextInputState(value, selection.start, selection.end);
}

/* The system selected from |start| to |end| (UTF-16 offsets of the value) : a correction, a move of the caret */
function selectRange(element, start, end) {
    if (!isEditable(element)) {
        return;
    }

    const state = stateOf(element);

    if (state.composition !== null) {
        return;
    }

    state.kind = "";
    state.goal = -1;
    setSelection(element, Math.max(start | 0, 0), Math.max(end | 0, start | 0), "none");
    hooks.reveal(element);
}
/* }}} */

focusing.hooks.entered = (element, source) => {
    if (!focusing.isTextField(element)) {
        return;
    }

    textInput(element);

    const state = stateOf(element);

    state.initial = rawValue(element);
    state.kind = "";
    state.goal = -1;

    if (source === "key" && element[s_Local] === "input") {
        /* The Tab key selects what a field has */
        setSelection(element, 0, state.initial.length, "none");
    }

    hooks.reveal(element);
};

focusing.hooks.leaving = (element) => {
    if (!focusing.isTextField(element)) {
        return;
    }

    const state = stateOf(element);

    if (state.composition !== null) {
        /* What was composed stays */
        endComposition(element, state, rawValue(element).slice(state.composition.start, state.composition.end));
    }

    commit(element);
    hooks.reveal(element);
    endTextInput();
};

/* A field that was removed while it was typed in : the keyboard of a phone goes away, without a "change" */
focusing.hooks.gone = (element) => {
    if (focusing.isTextField(element)) {
        endTextInput();
    }
};
/* }}} */

const symbols = { s_Edit };

export { hooks, keydown, insert, compose, press, drag, selectAll, isEditable, focusOf, syncTextInput, selectRange, symbols };
