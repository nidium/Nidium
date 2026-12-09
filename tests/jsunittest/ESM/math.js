// Counts how many times the module is evaluated
globalThis.__esmMathRuns = (globalThis.__esmMathRuns || 0) + 1;

export let counter = 0;

export function increment() {
    return ++counter;
}

export function add(a, b) {
    return a + b;
}

export default class Vector {
    constructor(x, y) {
        this.x = x;
        this.y = y;
    }

    get length() {
        return Math.hypot(this.x, this.y);
    }
}
