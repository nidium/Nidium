---
title: Selectors
description: "The selectors supported in stylesheets, and in querySelector(), matches() and closest()."
classes: none
---

# Selectors

This page lists the selectors supported in stylesheets, and in `querySelector()`, `matches()` and `closest()`. These functions throw a `SyntaxError` if a selector isn't valid.

## Elements

| Selector | Matches |
|---|---|
| `div`, `*` | a tag, any element |
| `#id`, `.class` | an id, a class |
| `[name]`, `[name=value]` | an attribute. Also `~=`, `\|=`, `^=`, `$=`, `*=`, and `i` to ignore the case |
| `svg\|rect` | a tag of a namespace, in a stylesheet that declares it with `@namespace`. `querySelector()` throws |

## Combining

| Selector | Matches |
|---|---|
| `a b` | `b` anywhere in `a` |
| `a > b` | `b` directly in `a` |
| `a + b` | `b` just after `a` |
| `a ~ b` | `b` after `a`, in the same parent |
| `a, b` | either one |
| `&` | the enclosing rule, in nested CSS |
| `:is()`, `:where()` | any selector of a list |
| `:not()` | none of the selectors of a list |
| `:has()` | an element that contains a match: `.card:has(img)` |

## Place in the tree

| Selector | Matches |
|---|---|
| `:first-child`, `:last-child`, `:only-child` | the first, the last, the only child |
| `:nth-child()`, `:nth-last-child()` | `odd`, `even`, `3n + 1`, and `of` a selector |
| `:first-of-type`, `:last-of-type`, `:only-of-type`, `:nth-of-type()`, `:nth-last-of-type()` | the same, among the elements with the same tag |
| `:empty` | an element without children |
| `:root`, `:scope` | `<html>`, and the element the search starts from |

## State

| Selector | Matches |
|---|---|
| `:hover`, `:active` | under the mouse, pressed |
| `:focus`, `:focus-visible`, `:focus-within` | the element has the focus, has it from the keyboard, contains the focused element |
| `:checked`, `:indeterminate`, `:default` | checkboxes, radio buttons, options |
| `:disabled`, `:enabled`, `:read-only`, `:read-write` | controls that can or can't be used or changed |
| `:required`, `:optional`, `:placeholder-shown` | fields |
| `:link`, `:any-link` | an `<a>` with an `href` |
| `:lang()`, `:defined` | as in CSS |

## Never matched

`:visited`, `:target`, `:invalid`, `:fullscreen`, `:popover-open`. `:valid` matches every control, as nothing is validated.

`:dir()` isn't supported: `querySelector()` throws, and a stylesheet ignores the rule. Use `[dir=rtl]`.

`::before`, `::after`, `::placeholder`, `::selection` are parsed, but never displayed. `getComputedStyle(element, "::before")` returns their style.
