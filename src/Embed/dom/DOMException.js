/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* https://webidl.spec.whatwg.org/#idl-DOMException */

const s_Name = Symbol("name");
const s_Message = Symbol("message");

/* The names that have a code, in the order of their code (1...25) */
const LEGACY = [
    ["IndexSizeError", "INDEX_SIZE_ERR"],
    ["DOMStringSizeError", "DOMSTRING_SIZE_ERR"],
    ["HierarchyRequestError", "HIERARCHY_REQUEST_ERR"],
    ["WrongDocumentError", "WRONG_DOCUMENT_ERR"],
    ["InvalidCharacterError", "INVALID_CHARACTER_ERR"],
    ["NoDataAllowedError", "NO_DATA_ALLOWED_ERR"],
    ["NoModificationAllowedError", "NO_MODIFICATION_ALLOWED_ERR"],
    ["NotFoundError", "NOT_FOUND_ERR"],
    ["NotSupportedError", "NOT_SUPPORTED_ERR"],
    ["InUseAttributeError", "INUSE_ATTRIBUTE_ERR"],
    ["InvalidStateError", "INVALID_STATE_ERR"],
    ["SyntaxError", "SYNTAX_ERR"],
    ["InvalidModificationError", "INVALID_MODIFICATION_ERR"],
    ["NamespaceError", "NAMESPACE_ERR"],
    ["InvalidAccessError", "INVALID_ACCESS_ERR"],
    ["ValidationError", "VALIDATION_ERR"],
    ["TypeMismatchError", "TYPE_MISMATCH_ERR"],
    ["SecurityError", "SECURITY_ERR"],
    ["NetworkError", "NETWORK_ERR"],
    ["AbortError", "ABORT_ERR"],
    ["URLMismatchError", "URL_MISMATCH_ERR"],
    ["QuotaExceededError", "QUOTA_EXCEEDED_ERR"],
    ["TimeoutError", "TIMEOUT_ERR"],
    ["InvalidNodeTypeError", "INVALID_NODE_TYPE_ERR"],
    ["DataCloneError", "DATA_CLONE_ERR"]
];

const CODES = new Map(LEGACY.map(([name], index) => [name, index + 1]));

// The accessors are only for the exceptions (DOMException.prototype.name throws)
function slot(obj, symbol) {
    if (obj === null || typeof obj != "object" || !(s_Name in obj)) {
        throw new TypeError("Not a DOMException");
    }

    return obj[symbol];
}

class DOMException extends Error {
    constructor(message = "", name = "Error") {
        super();

        this[s_Message] = String(message);
        this[s_Name] = String(name);
    }

    get name() {
        return slot(this, s_Name);
    }

    get message() {
        return slot(this, s_Message);
    }

    get code() {
        return CODES.get(slot(this, s_Name)) || 0;
    }
}

for (let i = 0; i < LEGACY.length; i++) {
    const constant = { value: i + 1, enumerable: true };

    Object.defineProperty(DOMException, LEGACY[i][1], constant);
    Object.defineProperty(DOMException.prototype, LEGACY[i][1], constant);
}

for (const name of ["name", "message", "code"]) {
    Object.defineProperty(DOMException.prototype, name, { enumerable: true });
}

Object.defineProperty(DOMException.prototype, Symbol.toStringTag, { value: "DOMException", configurable: true });

module.exports = DOMException;
