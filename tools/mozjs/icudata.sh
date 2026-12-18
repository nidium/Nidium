#!/bin/bash

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The data of ICU that SpiderMonkey has in its library (Intl : dates, numbers, currencies,
# time zones, the names of languages and regions). The one that comes with Firefox has 251
# languages, 12.9 MB : this builds it again with the languages given, as Firefox builds its
# own (intl/icu_sources_data.py : the tools of ICU, then its data with a filter). 3.6 MB
# with 25 languages, 1.6 MB of it for no language in particular.
#
# Must be executed from the sources of SpiderMonkey, before it's built.
#
# usage: icudata.sh all|LOCALES     (en,fr,de...)

set -e

LOCALES=$1
SRC=$(pwd -P)
TOOLS=$(cd "$(dirname "$0")" && pwd -P)
DATA=$SRC/config/external/icu/data
WORK=$SRC/icu-data
JOBS=$(getconf _NPROCESSORS_ONLN 2> /dev/null || echo 4)

mkdir -p "$WORK"

# The one that came with the sources is kept. Under its name : the tools of ICU take the
# name of a file for the one of what it has
NAME=$(cd "$DATA" && ls icudt*.dat)
ORIGINAL=$WORK/original/$NAME
FILTERED=$WORK/filtered/$NAME
mkdir -p "$WORK/original" "$WORK/filtered"
[ -f "$ORIGINAL" ] || cp "$DATA/$NAME" "$ORIGINAL"

use() {
    if ! cmp -s "$1" "$DATA/$NAME"; then
        cp "$1" "$DATA/$NAME"
        # The file is included by this one, which nothing would assemble again
        touch "$DATA/icu_data.S"
    fi
}

if [ "$LOCALES" = all ] || [ -z "$LOCALES" ]; then
    use "$ORIGINAL"
    exit 0
fi

if [ ! -f "$FILTERED" ] || [ "$(cat "$WORK/locales.txt" 2> /dev/null)" != "$LOCALES" ]; then
    rm -rf "$WORK/obj" "$FILTERED" "$WORK/locales.txt"
    mkdir -p "$WORK/obj"

    python3 "$TOOLS/icu_filter.py" "$SRC/intl/icu/data_filter.json" "$LOCALES" "$WORK/filter.json"

    (
        cd "$WORK/obj"
        unset CFLAGS CXXFLAGS LDFLAGS
        # The options SpiderMonkey builds ICU with : its tools then write the data it reads
        export CPPFLAGS="-DU_NO_DEFAULT_INCLUDE_UTF_HEADERS=1 -DU_HIDE_OBSOLETE_UTF_OLD_H=1 \
            -DUCONFIG_NO_LEGACY_CONVERSION -DUCONFIG_NO_TRANSLITERATION -DUCONFIG_NO_REGULAR_EXPRESSIONS \
            -DUCONFIG_NO_BREAK_ITERATION -DUCONFIG_NO_IDNA -DUCONFIG_NO_MF2 -DUCONFIG_NO_NORMALIZATION=1 \
            -DUCONFIG_NO_COLLATION -DU_CHARSET_IS_UTF8"
        export ICU_DATA_FILTER_FILE=$WORK/filter.json

        sh "$SRC/intl/icu/source/configure" --with-data-packaging=archive --enable-static --disable-shared \
            --disable-extras --disable-icuio --disable-layout --disable-layoutex --disable-tests \
            --disable-samples --disable-strict
        make -j"$JOBS"

        # Firefox updates the time zones apart from ICU (intl/tzdata) : the ones of its data
        # are newer than the sources of ICU, and go in the new one
        printf 'metaZones.res\ntimezoneTypes.res\nwindowsZones.res\nzoneinfo64.res\n' > tz.txt
        mkdir -p tz
        bin/icupkg -d tz -x tz.txt "$ORIGINAL"
        bin/icupkg -s tz -a tz.txt data/out/"$NAME" "$FILTERED"
    )

    echo "$LOCALES" > "$WORK/locales.txt"
    rm -rf "$WORK/obj"
fi

use "$FILTERED"
