#!/bin/bash

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Finish the nidium.app made by cmake (the executable, Info.plist and the resources
# that are files) : compile the interface, then sign the bundle.
#
# usage: osx_bundle.sh BUNDLE.app RESOURCES_DIR DEPLOYMENT_TARGET

set -e

APP=$1
RESOURCES=$2
DEPLOYMENT_TARGET=$3

printf "APPL????" > "$APP/Contents/PkgInfo"
plutil -lint -s "$APP/Contents/Info.plist"

xcrun ibtool --errors --output-format human-readable-text \
    --minimum-deployment-target "$DEPLOYMENT_TARGET" \
    --compile "$APP/Contents/Resources/en.lproj/MainMenu.nib" \
    "$RESOURCES/en.lproj/MainMenu.xib"

# arm64 macs only run signed code ("-" : ad hoc signature). The linker signs the
# executable, not the bundle.
if ! OUTPUT=$(codesign --force --sign - "$APP" 2>&1); then
    echo "$OUTPUT" >&2
    exit 1
fi
