---
title: HTML elements
description: "Every HTML tag: how it's displayed, and the properties it adds."
classes: HTMLElement
---

# HTML elements

This page lists every HTML tag, how it's displayed, and the properties it adds. Each tag has a class, and gets its look from the default stylesheet. They all have the members of [`HTMLElement`](htmlelement.md). The larger classes have their own page.

## Sections and text

| Tag | Class | Displayed as |
|---|---|---|
| `div`, `p`, `pre` | `HTMLDivElement`, `HTMLParagraphElement`, `HTMLPreElement` | blocks |
| `h1` to `h6` | `HTMLHeadingElement` | blocks, with the usual HTML sizes |
| `section`, `article`, `main`, `nav`, `header`, `footer`, `aside`, `figure`, `address` | `HTMLElement` | blocks |
| `blockquote`, `q` | `HTMLQuoteElement` | `cite` is kept. No quotes are added around a `q` |
| `span` | `HTMLSpanElement` | part of the text |
| `b`, `strong`, `i`, `em`, `u`, `s`, `code`, `kbd`, `small`, `sub`, `sup`, `mark` | `HTMLElement` | part of the text, with their usual look |
| `ins`, `del` | `HTMLModElement` | underlined, struck. `cite` and `dateTime` are kept |
| `time`, `data` | `HTMLTimeElement`, `HTMLDataElement` | part of the text. `dateTime` and `value` are kept |
| `br` | `HTMLBRElement` | a line break |
| `hr` | `HTMLHRElement` | a line |

## Links

| Tag | Class | Properties |
|---|---|---|
| `a` | `HTMLAnchorElement` | `href` (an absolute URL when you read it), `text`, `target`, `download`, `rel`, `relList`, `hreflang`, `type`, `name`. `toString()` returns `href` |
| `area`, `map` | `HTMLAreaElement`, `HTMLMapElement` | `href`, `relList`. Image maps do nothing |

A click on a link fires its `click` event, and nothing else: there are no pages to go to. [`openURL()`](../window.md#openurl) opens a URL in the system browser.

## Lists

| Tag | Class | Properties |
|---|---|---|
| `ul`, `menu`, `dl` | `HTMLUListElement`, `HTMLMenuElement`, `HTMLDListElement` | |
| `ol` | `HTMLOListElement` | `start`, `reversed`: kept, but nothing is numbered |
| `li` | `HTMLLIElement` | `value`: kept |

Lists have their margins, but **no bullets or numbers**.

## Tables

| Tag | Class | Properties |
|---|---|---|
| `table`, `caption` | `HTMLTableElement`, `HTMLTableCaptionElement` | |
| `thead`, `tbody`, `tfoot` | `HTMLTableSectionElement` | |
| `tr` | `HTMLTableRowElement` | |
| `td`, `th` | `HTMLTableCellElement` | `colSpan`, `rowSpan`: kept, not applied |
| `col`, `colgroup` | `HTMLTableColElement` | |

A row only shares its width between its cells, so columns don't line up by themselves. Set a width on the cells, or use flexbox.

## Forms

| Tag | Class | Properties |
|---|---|---|
| `form` | [`HTMLFormElement`](htmlformelement.md) | |
| `input`, `textarea` | [`HTMLInputElement`](htmlinputelement.md), `HTMLTextAreaElement` | |
| `select`, `option` | [`HTMLSelectElement`](htmlselectelement.md), `HTMLOptionElement` | |
| `button` | `HTMLButtonElement` | `type` (`"submit"` by default, `"reset"`, `"button"`), `value`, and the members of every [control](htmlinputelement.md#every-control) |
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
| `details`, `summary` | `HTMLDetailsElement`, `HTMLElement` | `open`: true if the content is displayed. A click on the summary doesn't change it, so set it in a listener |
| `dialog` | `HTMLDialogElement` | `open`: true if it's displayed. There is no `showModal()` |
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
| `script` | `HTMLScriptElement` | `src`, `text`, `type`, `async`, `defer`, `noModule`, `integrity`, `crossOrigin`, `charset`, `event`, `htmlFor`. **Not run**: put scripts in the `<assets>` of the application |

## Not displayed

`iframe` (`HTMLIFrameElement`: `src`, `name`, `sandbox`), `object`, `embed` and `param` (`HTMLObjectElement`, `HTMLEmbedElement`, `HTMLParamElement`) are boxes without content. An `svg` is drawn from its markup (its elements are `SVGElement`, with a `style`): see [Layout and text](../../guide/dom/layout-and-text.md).

Obsolete HTML tags have a class too: `HTMLFontElement`, `HTMLDirectoryElement`, `HTMLFrameElement`, `HTMLFrameSetElement`, `HTMLMarqueeElement`. An unknown tag is an `HTMLUnknownElement`, displayed as part of the text.
