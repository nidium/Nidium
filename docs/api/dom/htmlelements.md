---
title: HTML elements
description: "Every tag of HTML: how it's displayed, and the properties it adds."
classes: HTMLElement
---

# HTML elements

Every tag of HTML: how it's displayed, and the properties it adds. Each has a class, and the look the default stylesheet gives it. They all have what an [`HTMLElement`](htmlelement.md) has. The ones with more to say have a page of their own.

## Sections and text

| Tag | Class | What it is here |
|---|---|---|
| `div`, `p`, `pre` | `HTMLDivElement`, `HTMLParagraphElement`, `HTMLPreElement` | blocks |
| `h1` to `h6` | `HTMLHeadingElement` | blocks, with the sizes of HTML |
| `section`, `article`, `main`, `nav`, `header`, `footer`, `aside`, `figure`, `address` | `HTMLElement` | blocks |
| `blockquote`, `q` | `HTMLQuoteElement` | `cite` is kept. No quotes are added around a `q` |
| `span` | `HTMLSpanElement` | a part of the text |
| `b`, `strong`, `i`, `em`, `u`, `s`, `code`, `kbd`, `small`, `sub`, `sup`, `mark` | `HTMLElement` | parts of the text, with their usual look |
| `ins`, `del` | `HTMLModElement` | underlined, struck. `cite` and `dateTime` are kept |
| `time`, `data` | `HTMLTimeElement`, `HTMLDataElement` | parts of the text. `dateTime` and `value` are kept |
| `br` | `HTMLBRElement` | a line break |
| `hr` | `HTMLHRElement` | a line |

## Links

| Tag | Class | Properties |
|---|---|---|
| `a` | `HTMLAnchorElement` | `href` (a whole URL when it's read), `text`, `target`, `download`, `rel`, `relList`, `hreflang`, `type`, `name`. `toString()` gives `href` |
| `area`, `map` | `HTMLAreaElement`, `HTMLMapElement` | `href`, `relList`. Image maps do nothing |

A click on a link fires its `click` event, and nothing else: there are no pages to go to. [`openURL()`](../window.md#openurl) opens one in the browser of the system.

## Lists

| Tag | Class | Properties |
|---|---|---|
| `ul`, `menu`, `dl` | `HTMLUListElement`, `HTMLMenuElement`, `HTMLDListElement` | |
| `ol` | `HTMLOListElement` | `start`, `reversed`: kept, nothing is numbered |
| `li` | `HTMLLIElement` | `value`: kept |

Lists have their margins, but **no bullets nor numbers**.

## Tables

| Tag | Class | Properties |
|---|---|---|
| `table`, `caption` | `HTMLTableElement`, `HTMLTableCaptionElement` | |
| `thead`, `tbody`, `tfoot` | `HTMLTableSectionElement` | |
| `tr` | `HTMLTableRowElement` | |
| `td`, `th` | `HTMLTableCellElement` | `colSpan`, `rowSpan`: kept, not applied |
| `col`, `colgroup` | `HTMLTableColElement` | |

A row shares its width between its cells, and that's all: columns don't line up by themselves. Give the cells a width, or use flexbox.

## Forms

| Tag | Class | Properties |
|---|---|---|
| `form` | [`HTMLFormElement`](htmlformelement.md) | |
| `input`, `textarea` | [`HTMLInputElement`](htmlinputelement.md), `HTMLTextAreaElement` | |
| `select`, `option` | [`HTMLSelectElement`](htmlselectelement.md), `HTMLOptionElement` | |
| `button` | `HTMLButtonElement` | `type` (`"submit"` by default, `"reset"`, `"button"`), `value`, and what every [control](htmlinputelement.md#every-control) has |
| `label` | `HTMLLabelElement` | `htmlFor`, `control`, `form`. A click on it clicks its control |
| `fieldset`, `legend` | `HTMLFieldSetElement`, `HTMLLegendElement` | `disabled`, `name` |
| `optgroup` | `HTMLOptGroupElement` | `label`, `disabled` |
| `output` | `HTMLOutputElement` | `htmlFor` |
| `progress`, `meter`, `datalist` | `HTMLProgressElement`, `HTMLMeterElement`, `HTMLDataListElement` | nothing is drawn: make a bar with two `div` |

## Pictures and media

| Tag | Class |
|---|---|
| `img` | [`HTMLImageElement`](htmlimageelement.md) |
| `canvas` | [`HTMLCanvasElement`](htmlcanvaselement.md) |
| `video`, `audio` | [`HTMLVideoElement`, `HTMLAudioElement`](htmlmediaelement.md) |
| `picture`, `source`, `track` | `HTMLPictureElement`, `HTMLSourceElement` (`src`, `type`), `HTMLTrackElement`: ignored, use `src` |

## Interactive

| Tag | Class | Properties |
|---|---|---|
| `details`, `summary` | `HTMLDetailsElement`, `HTMLElement` | `open`: what it has is displayed. A click on the summary doesn't change it: set it in a listener |
| `dialog` | `HTMLDialogElement` | `open`: displayed or not. There is no `showModal()` |
| `template` | `HTMLTemplateElement` | `content`: a [`DocumentFragment`](documentfragment.md) to copy with `document.importNode()` |
| `slot` | `HTMLSlotElement` | `name`. There is no shadow DOM |

## The head

| Tag | Class | Properties |
|---|---|---|
| `html`, `head`, `body` | `HTMLHtmlElement`, `HTMLHeadElement`, `HTMLBodyElement` | |
| `style` | `HTMLStyleElement` | `sheet`, `media`, `type`, `disabled` |
| `link` | `HTMLLinkElement` | `rel`, `relList`, `href`, `sheet`, `media`, `type`, `sizes`, `disabled`. Reads the stylesheets that are local files, and fires `load` or `error` |
| `title` | `HTMLTitleElement` | `text` |
| `meta`, `base` | `HTMLMetaElement`, `HTMLBaseElement` | `name`, `content`, `httpEquiv`; `href`, `target`. No effect |
| `script` | `HTMLScriptElement` | `src`, `text`, `type`, `async`, `defer`, `noModule`, `integrity`, `crossOrigin`, `charset`, `event`, `htmlFor`. **Not run**: the scripts are in the `<assets>` of the application |

## Not displayed

`iframe` (`HTMLIFrameElement`: `src`, `name`, `sandbox`), `object`, `embed` and `param` (`HTMLObjectElement`, `HTMLEmbedElement`, `HTMLParamElement`) are boxes without content. An `svg` is drawn from its markup (its elements are `SVGElement`, with a `style`): see [Layout and text](../../guide/dom/layout-and-text.md).

The tags HTML dropped have a class too: `HTMLFontElement`, `HTMLDirectoryElement`, `HTMLFrameElement`, `HTMLFrameSetElement`, `HTMLMarqueeElement`. A tag nobody knows is an `HTMLUnknownElement`, displayed as a part of the text.
