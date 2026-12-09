export const meta = import.meta;
export const isStrict = (function() { return this === undefined; })();
// require() is relative to the module too
export const required = require("./cjs.js");
