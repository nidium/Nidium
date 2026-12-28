#!/bin/sh

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# Run the nidium that was built for the releases (tools/ci/linux-env.sh) in the container of
# another distribution, as root : install what a desktop has there, check that no library the
# executable asks for is missing, and run the suites that need no network.
#
# usage: linux-distro-test.sh NIDIUM TESTS      (the executable, and the tests directory of the sources)
#
# What it installs is what nidium needs of a system : GTK 3 (which brings GLib, fontconfig and
# FreeType), OpenGL (libGL and a driver), ICU (any version : it's loaded, not linked), and a
# display, here one that isn't shown : Xvfb, or where there is no X server anymore (RHEL 10)
# Xwayland in a compositor without output.

NIDIUM=$1
TESTS=$2

DISPLAY_RUN='xvfb-run -a -s "-screen 0 1600x1000x24"'

. /etc/os-release
echo "== $PRETTY_NAME, glibc $(ldd --version 2>&1 | head -1 | grep -o '[0-9.]*$')"

if command -v apt-get > /dev/null; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q > /tmp/install.log 2>&1
    # The package of ICU has its version in its name
    icu=$(apt-cache pkgnames libicu | grep -E '^libicu[0-9]+$' | sort -V | tail -1)
    apt-get install -y -q --no-install-recommends libgtk-3-0 libgl1 libegl1 libgl1-mesa-dri libglx-mesa0 \
        $icu xvfb xauth fonts-dejavu-core >> /tmp/install.log 2>&1 || { tail -5 /tmp/install.log; exit 1; }
elif command -v dnf > /dev/null; then
    dnf install -y -q gtk3 mesa-dri-drivers mesa-libGL mesa-libEGL libicu dejavu-sans-fonts which \
        > /tmp/install.log 2>&1 || { tail -5 /tmp/install.log; exit 1; }
    if ! dnf install -y -q xorg-x11-server-Xvfb xorg-x11-xauth >> /tmp/install.log 2>&1; then
        dnf install -y -q xwayland-run mutter dbus-daemon >> /tmp/install.log 2>&1 || { tail -5 /tmp/install.log; exit 1; }
        export XDG_RUNTIME_DIR=/tmp/xdg-runtime
        mkdir -p $XDG_RUNTIME_DIR && chmod 700 $XDG_RUNTIME_DIR
        DISPLAY_RUN="dbus-run-session -- xwfb-run -c mutter --"
    fi
elif command -v zypper > /dev/null; then
    zypper -n -q install gtk3 Mesa-dri Mesa-libGL1 Mesa-libEGL1 libicu-devel xorg-x11-server-Xvfb xvfb-run xauth dejavu-fonts which \
        > /tmp/install.log 2>&1 || { tail -5 /tmp/install.log; exit 1; }
elif command -v pacman > /dev/null; then
    pacman -Sy --noconfirm --disable-sandbox gtk3 mesa icu xorg-server-xvfb xorg-xauth ttf-dejavu which > /tmp/install.log 2>&1 \
        || { tail -5 /tmp/install.log; exit 1; }
else
    echo "No package manager this script knows"
    exit 1
fi

missing=$(ldd "$NIDIUM" 2>&1 | grep "not found")
if [ -n "$missing" ]; then
    echo "The system misses what the executable asks for :"
    echo "$missing"
    exit 1
fi

# The suites write next to themselves
rm -rf /tmp/nidium-tests && mkdir -p /tmp/nidium-tests && cp -R "$TESTS" /tmp/nidium-tests/tests
cd /tmp/nidium-tests/tests/jsunittest || exit 1

failed=0
for suite in VM.js Thread.js File/File.js Paragraph.js Layout.js ImageFormats.js WebGL.js; do
    NIDIUM_MUTE=1 eval "timeout 300 $DISPLAY_RUN \"\$NIDIUM\" unittests.nml --frontend --file=$suite" \
        > /tmp/suite.log 2>&1
    code=$?
    echo "$suite: exit $code, $(grep -a -o -E '(Success|Failed)[^0-9]*[0-9]+' /tmp/suite.log | tr -s '\t\n ' ' ')"
    if [ $code != 0 ]; then
        failed=1
        tail -30 /tmp/suite.log
    fi
done

exit $failed
