export * from "./math.js";
export { default as Vector } from "./math.js";
export { default as data } from "./data.json" with { type: "json" };
import pkg, { name as pkgName } from "pkg";
export { pkg, pkgName };
