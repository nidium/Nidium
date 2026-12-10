// The package is in the node_modules of the parent directory
module.exports = require("cjs-lib").value + require("cjs-lib/sub")();
