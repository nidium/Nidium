#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
icu_filter.py <intl/icu/data_filter.json> <locales, separated by commas> <output>

The filter the data of ICU is built with (icudata.sh) : the one of Firefox, which leaves
out what SpiderMonkey doesn't read, with the languages nidium keeps. A language comes
with its regions and its scripts (zh : zh_Hant_TW).
"""

import json
import sys

source, locales, output = sys.argv[1:4]
locales = [locale for locale in locales.split(",") if locale]

with open(source) as f:
    filters = json.load(f)

keep = {"filterType": "locale", "includelist": locales, "includeScripts": True}
filters["localeFilter"] = keep

# A tree that has a filter of its own doesn't follow localeFilter
features = filters.setdefault("featureFilters", {})
features["locales_tree"] = keep
rbnf = features.get("rbnf_tree")
if rbnf and "includelist" in rbnf:
    rbnf["includelist"] = [locale for locale in rbnf["includelist"] if locale in locales]

with open(output, "w") as f:
    json.dump(filters, f, indent=1)
