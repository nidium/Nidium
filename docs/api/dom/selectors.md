---
title: Selectors
description: "The selectors of stylesheets, and of querySelector(), matches() and closest()."
classes: none
---

# Selectors

The selectors of stylesheets, and of `querySelector()`, `matches()` and `closest()`. One that isn't valid throws a `SyntaxError`.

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
| `a > b` | `b` right in `a` |
| `a + b` | `b` just after `a` |
| `a ~ b` | `b` after `a`, in the same parent |
| `a, b` | either one |
| `&` | the rule around, in nested CSS |
| `:is()`, `:where()` | one of a list |
| `:not()` | none of a list |
| `:has()` | what has something in it: `.card:has(img)` |

## Place in the tree

| Selector | Matches |
|---|---|
| `:first-child`, `:last-child`, `:only-child` | the first, the last, the only one |
| `:nth-child()`, `:nth-last-child()` | `odd`, `even`, `3n + 1`, and `of` a selector |
| `:first-of-type`, `:last-of-type`, `:only-of-type`, `:nth-of-type()`, `:nth-last-of-type()` | the same among the elements of its tag |
| `:empty` | an element without children |
| `:root`, `:scope` | `<html>`, and what the search starts from |

## State

| Selector | Matches |
|---|---|
| `:hover`, `:active` | under the mouse, pressed |
| `:focus`, `:focus-visible`, `:focus-within` | it has the focus, it has it from the keyboard, something in it does |
| `:checked`, `:indeterminate`, `:default` | checkboxes, radio buttons, options |
| `:disabled`, `:enabled`, `:read-only`, `:read-write` | what can be changed |
| `:required`, `:optional`, `:placeholder-shown` | fields |
| `:link`, `:any-link` | an `<a>` with a `href` |
| `:lang()`, `:dir()`, `:defined` | as in CSS |

## Never matched

`:visited`, `:target`, `:invalid`, `:fullscreen`, `:popover-open`. `:valid` matches every control, as nothing is validated.

`::before`, `::after`, `::placeholder`, `::selection` are read, and displayed nowhere. `getComputedStyle(element, "::before")` gives their style.
