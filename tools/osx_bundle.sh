#!/bin/bash

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Create nidium.app. The support of bundles in gyp is broken with python 3.
#
# usage: osx_bundle.sh EXECUTABLE RESOURCES_DIR DEPLOYMENT_TARGET OUTPUT.app

set -e

EXECUTABLE=$1
RESOURCES=$2
DEPLOYMENT_TARGET=$3
APP=$4
NAME=$(basename "$APP" .app)

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/en.lproj"

cp "$EXECUTABLE" "$APP/Contents/MacOS/$NAME"
printf "APPL????" > "$APP/Contents/PkgInfo"

sed -e "s/\${EXECUTABLE_NAME}/$NAME/" \
    -e "s/\${MACOSX_DEPLOYMENT_TARGET}/$DEPLOYMENT_TARGET/" \
    "$RESOURCES/osx/Info.plist" > "$APP/Contents/Info.plist"
plutil -lint -s "$APP/Contents/Info.plist"

cp "$RESOURCES/osx/nidium.icns" "$APP/Contents/Resources/"
cp "$RESOURCES/osx/en.lproj/InfoPlist.strings" "$APP/Contents/Resources/en.lproj/"
xcrun ibtool --errors --minimum-deployment-target "$DEPLOYMENT_TARGET" \
    --compile "$APP/Contents/Resources/en.lproj/MainMenu.nib" \
    "$RESOURCES/osx/en.lproj/MainMenu.xib"

# arm64 macs only run signed code ("-" : ad hoc signature)
codesign --force --sign - "$APP"
