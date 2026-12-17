---
title: HTMLSelectElement
description: "A <select> and its options."
classes: HTMLSelectElement HTMLOptionElement
---

# HTMLSelectElement

A `<select>` and its options.

It shows the option that is selected, and works from a script, but **the user can't open it**. Make a list of your own with elements meanwhile.

It also has what every [control](htmlinputelement.md#every-control) has.

## HTMLSelectElement

### value

```ts
value: string
```

The value of the option that is selected. Setting it selects the option that has it.

### selectedIndex

```ts
selectedIndex: number
```

The number of the option that is selected, or -1.

### selectedOptions

```ts
readonly selectedOptions: HTMLCollection
```

The options that are selected, as a live list.

### options

```ts
readonly options: HTMLCollection
readonly length: number
item(index: number): HTMLOptionElement | null
```

Its options, as a live list.

### add()

```ts
add(option: HTMLElement, before?: HTMLElement | number | null): void
```

Adds an option, at the end or before another one.

### remove()

```ts
remove(index: number): void
remove(): void
```

Removes an option, or the whole `<select>` without argument.

### multiple

```ts
multiple: boolean
required: boolean
size: number
readonly type: "select-one" | "select-multiple"
```

`multiple` lets several options be selected. The others are kept.

## HTMLOptionElement

### selected

```ts
selected: boolean
defaultSelected: boolean
```

Whether it's selected, and how it starts.

### text

```ts
text: string
label: string
```

What it shows: its text, or its `label` attribute.

### index

```ts
readonly index: number
```

Its number in the list.
