#!/bin/bash

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# SpiderMonkey isn't released alone : download the sources of Firefox ESR and only
# extract what is needed by the JS engine, in the current directory.
#
# usage: fetch.sh VERSION SHA256 [DOWNLOAD_DIR]

set -e

VERSION=$1
SHA256=$2
ARCHIVE=firefox-$VERSION.source.tar.xz
URL=https://ftp.mozilla.org/pub/firefox/releases/$VERSION/source/$ARCHIVE
# The archive (800 MB) is kept, by default next to the current directory
CACHE=${3:-$(dirname "$(pwd -P)")}/$ARCHIVE

check() {
    echo "$SHA256  $CACHE" | shasum -a 256 -c - > /dev/null 2>&1
}

if ! check; then
    curl --fail --location --output "$CACHE" "$URL"
    check || { echo "Invalid checksum for $ARCHIVE" >&2; exit 1; }
fi

# See rsync_filter_list in js/src/make-source-package.py
PATHS=(
    client.mk configure.py LICENSE mach Makefile.in moz.build moz.configure test.mozbuild
    Cargo.lock Cargo.toml .cargo/config.toml.in .lldbinit .ycm_extra_conf.py
    build config js mfbt python
    intl/bidi intl/icu intl/icu_capi intl/icu_segmenter_data intl/components
    memory/build memory/moz.build memory/mozalloc memory/replace
    modules/fdlibm modules/zlib modules/libpref/init/StaticPrefList.yaml
    mozglue
    nsprpub
    layout/tools/reftest/reftest
    testing/moz.build testing/manifest testing/mozbase testing/mozharness
    testing/performance testing/test
    third_party/fmt third_party/function2 third_party/gemmology third_party/python
    third_party/rust third_party/xsimd
    toolkit/components/glean toolkit/crashreporter/tools
    toolkit/mozapps/installer/package-name.mk
    tools/fuzzing tools/rb
    xpcom/ds/tools xpcom/geckoprocesstypes_generator
)

tar xJf "$CACHE" --strip-components 1 \
    --exclude '*/js/src/jit-test' --exclude '*/js/src/tests/test262' --exclude '*/js/src/tests/non262' \
    "${PATHS[@]/#/firefox-${VERSION%esr}/}"

# Of the tests of ICU, only what its configure reads : the data of ICU is built again (icudata.sh)
rm -rf intl/icu/source/test/testdata/*/
find intl/icu/source/test -type f \
    ! -name Makefile.in ! -name pkgdataMakefile.in ! -name BUILDRULES.py -delete

# Only keep the members and the patches of the cargo workspace that were extracted,
# see copy_cargo_toml() in js/src/make-source-package.py
python3 - << 'PYTHON'
import re

with open("Cargo.toml") as f:
    lines = f.readlines()

out = []
section = None
for line in lines:
    stripped = line.strip()
    if stripped == "members = [":
        section = "members"
    elif stripped.startswith("["):
        section = stripped
    elif section == "members" and stripped == "]":
        section = None
    elif section == "members" and not stripped.startswith('"js/'):
        continue
    elif section == "[patch.crates-io]" and "path = " in line:
        if not re.search(r'path = "(js|build|third_party/rust|intl)', line):
            continue
    out.append(line)

with open("Cargo.toml", "w") as f:
    f.writelines(out)
PYTHON
