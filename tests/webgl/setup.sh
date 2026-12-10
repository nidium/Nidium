#!/bin/sh
# Fetches what the WebGL tests need and that isn't in this repository : khronos/, the repository of the WebGL
# working group of Khronos at a pinned commit, only its conformance tests (sdk/tests, without the ones ported
# from dEQP), its IDL files and its extensions.
set -e
cd "$(dirname "$0")"

WEBGL_COMMIT=39443210f7f81db4773eb104facadfb85d05dfa4

if [ ! -d khronos/.git ]; then
    git clone --quiet --filter=blob:none --no-checkout https://github.com/KhronosGroup/WebGL.git khronos
fi

(
    cd khronos
    git sparse-checkout set --no-cone '/specs/latest/1.0/*.idl' '/specs/latest/2.0/*.idl' '/extensions/' \
        '/sdk/tests/*.txt' '/sdk/tests/js/' '/sdk/tests/resources/' '/sdk/tests/conformance/' \
        '/sdk/tests/conformance2/' '/LICENSE*' '/README*'
    git fetch --quiet --depth 1 origin "$WEBGL_COMMIT"
    git checkout --quiet "$WEBGL_COMMIT"
)
