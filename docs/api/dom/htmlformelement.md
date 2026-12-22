---
title: HTMLFormElement
description: "A <form>, with its controls and the event fired when it's submitted."
---

# HTMLFormElement

A `<form>`, with its controls and the event fired when it's submitted. Nothing is sent anywhere: read the values in a `submit` listener.

```js
form.addEventListener("submit", (event) => {
    event.preventDefault();
    const values = {};
    for (const control of form.elements) {
        if (control.name) values[control.name] = control.value;
    }
    save(values);
});
```

There is no `FormData`.

## Controls

### elements

```ts
readonly elements: HTMLCollection
readonly length: number
```

The controls of the form, as a live list. `form.elements.namedItem("email")` finds a control by its name.

## Submitting

### requestSubmit()

```ts
requestSubmit(submitter?: HTMLElement | null): void
```

Submits the form as a click on its button does, by firing `submit`.

### submit()

```ts
submit(): void
```

Does nothing. In a browser, it sends the form without firing `submit`.

### reset()

```ts
reset(): void
```

Fires `reset`, then restores the initial values of the controls.

### checkValidity()

```ts
checkValidity(): boolean
reportValidity(): boolean
```

Always return true, because nothing is validated.

## Attributes without effect

### action

```ts
action: string
method: string
enctype: string
target: string
name: string
acceptCharset: string
autocomplete: string
noValidate: boolean
readonly relList: DOMTokenList
```

Kept as attributes.

## Events

### submit

```ts
addEventListener("submit", (event: SubmitEvent) => void)
```

Fired when a submit button is clicked, or Enter is pressed in an `<input>`. `event.submitter` is the button.

### reset

```ts
addEventListener("reset", (event: Event) => void)
```

Fired before the controls get their initial values back.
