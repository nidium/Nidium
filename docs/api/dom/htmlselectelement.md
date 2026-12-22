---
title: HTMLSelectElement
description: "A <select> and its options."
classes: HTMLSelectElement HTMLOptionElement
---

# HTMLSelectElement

A `<select>` and its options.

It shows the selected option, and works from a script, but **the user can't open it**. For now, build your own list with elements.

It also has the members of every [control](htmlinputelement.md#every-control).

## HTMLSelectElement

### value

```ts
value: string
```

The value of the selected option. Setting it selects the option with this value.

### selectedIndex

```ts
selectedIndex: number
```

The index of the selected option, or -1.

### selectedOptions

```ts
readonly selectedOptions: HTMLCollection
```

The selected options, as a live list.

### options

```ts
readonly options: HTMLCollection
readonly length: number
item(index: number): HTMLOptionElement | null
```

The options, as a live list. The first option that isn't disabled is selected initially, unless another option has the `selected` attribute.

### add()

```ts
add(option: HTMLElement, before?: HTMLElement | number | null): void
```

Adds an option, at the end or before another option.

### remove()

```ts
remove(index: number): void
remove(): void
```

Removes an option, or the whole `<select>` if called without an argument.

### multiple

```ts
multiple: boolean
required: boolean
size: number
readonly type: "select-one" | "select-multiple"
```

`multiple` allows selecting several options. `required` and `size` are kept.

## HTMLOptionElement

### selected

```ts
selected: boolean
defaultSelected: boolean
```

`selected` is true if the option is selected, and `defaultSelected` is its initial state.

### text

```ts
text: string
label: string
```

The displayed text: the text of the option, or its `label` attribute.

### value

```ts
value: string
disabled: boolean
readonly form: HTMLFormElement | null
```

`value` is the `value` attribute, or the text of the option without one. `form` is the form of its `<select>`.

### index

```ts
readonly index: number
```

The index of the option in the list.
