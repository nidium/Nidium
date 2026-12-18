#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
Build and package nidium, in build/package :

    tools/package.py frontend [--sign IDENTITY]     .dmg (macOS) or installer (Linux)
    tools/package.py server                         .tar.gz

The frontend is built with its framework (src/Embed) inside the executable.

--from DIR packages what was already built there instead (the directory of the
executables of a build configured with -DNIDIUM_EMBED=ON, which they are stripped in) :
what the CI does, to build once.
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKAGE_DIR = os.path.join(ROOT, "build", "package")
SYSTEM = platform.system()

LICENSE = """Nidium is released under MIT License. This software is provided as is without warranty of any kind.

This Software includes third-party libraries released with various open source license. Please refer to https://github.com/nidium/Nidium/blob/master/LICENSE for more information.
"""


def run(*cmd, **kwargs):
    print("$ " + " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, **kwargs)


def output(*cmd):
    return subprocess.run(cmd, cwd=ROOT, check=True, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, universal_newlines=True).stdout.strip()


def package_name(flavour):
    revision = output("git", "rev-parse", "HEAD")
    try:
        version = output("git", "describe", "--exact-match", revision)
    except subprocess.CalledProcessError:
        version = "%s_%s" % (time.strftime("%Y%m%d_%H%M%S"), revision)

    return "Nidium_%s_%s_%s_%s" % (flavour, version, SYSTEM, platform.machine())


def build(flavour):
    """Build the product in its own directories, returns the one of the executables"""
    build_dir = os.path.join(PACKAGE_DIR, flavour + "-build")
    bin_dir = os.path.join(PACKAGE_DIR, flavour + "-bin")
    frontend = flavour == "frontend"

    run("cmake", "-G", "Ninja", "-S", ROOT, "-B", build_dir,
        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
        "-DNIDIUM_BIN_DIR=" + bin_dir,
        "-DNIDIUM_FRONTEND=" + ("ON" if frontend else "OFF"),
        "-DNIDIUM_SERVER=" + ("OFF" if frontend else "ON"),
        "-DNIDIUM_EMBED=" + ("ON" if frontend else "OFF"))
    run("cmake", "--build", build_dir)

    return bin_dir


def sign(path, identity):
    # Stripping the executable invalidates its signature, and arm64 macs only run
    # signed code : without identity, the signature is an ad hoc one
    run("codesign", "--force", "--sign",
        "Developer ID Application: %s" % identity if identity else "-", path)


def write_license(directory):
    path = os.path.join(directory, "LICENSE")
    with open(path, "w") as f:
        f.write(LICENSE)
    return path


def package_server(bin_dir):
    name = package_name("server")
    tmp_dir = os.path.join(PACKAGE_DIR, "nidium-server")
    executable = os.path.join(bin_dir, "nidium-server")

    run("strip", "-x" if SYSTEM == "Darwin" else "--strip-unneeded", executable)
    if SYSTEM == "Darwin":
        sign(executable, None)

    shutil.rmtree(tmp_dir, ignore_errors=True)
    os.makedirs(tmp_dir)
    write_license(tmp_dir)
    shutil.copy(executable, tmp_dir)

    run("tar", "-czf", name + ".tar.gz", "nidium-server/", cwd=PACKAGE_DIR)
    shutil.rmtree(tmp_dir)

    return os.path.join(PACKAGE_DIR, name + ".tar.gz")


def package_frontend(bin_dir, identity):
    name = package_name("frontend")
    resources = os.path.join(ROOT, "resources")
    tmp_dir = os.path.join(PACKAGE_DIR, "nidium.tmp")

    shutil.rmtree(tmp_dir, ignore_errors=True)
    os.makedirs(tmp_dir)

    if SYSTEM == "Darwin":
        app = os.path.join(bin_dir, "nidium.app")
        # Keep the global symbols, the native modules use them
        run("strip", "-x", os.path.join(app, "Contents", "MacOS", "nidium"))
        sign(app, identity)

        # create-dmg copies the whole directory
        shutil.copytree(app, os.path.join(tmp_dir, "nidium.app"), symlinks=True)

        name += ".dmg"
        package = os.path.join(PACKAGE_DIR, name)
        if os.path.exists(package):
            os.remove(package)
        # No license in the image (--eula) : it needs "hdiutil flatten", which
        # doesn't exist anymore
        run(os.path.join(ROOT, "tools", "installer", "osx", "create-dmg"),
            "--volname", "Nidium",
            "--no-internet-enable",
            "--volicon", os.path.join(resources, "osx", "nidium.icns"),
            "--background", os.path.join(resources, "osx", "dmg-background.png"),
            "--window-size", "555", "418",
            "--icon-size", "96",
            "--app-drop-link", "460", "290",
            "--icon", "nidium.app", "460", "80",
            package, tmp_dir)
    elif SYSTEM == "Linux":
        name += ".run"
        package = os.path.join(PACKAGE_DIR, name)
        executable = os.path.join(bin_dir, "nidium")
        license_file = write_license(tmp_dir)

        run("strip", "--strip-unneeded", executable)

        os.makedirs(os.path.join(tmp_dir, "dist"))
        os.makedirs(os.path.join(tmp_dir, "resources"))
        shutil.copy(os.path.join(resources, "linux", "nidium.desktop"), os.path.join(tmp_dir, "resources"))
        shutil.copy(os.path.join(resources, "linux", "x-application-nidium.xml"), os.path.join(tmp_dir, "resources"))
        shutil.copy(os.path.join(resources, "icons", "nidium.iconset", "nidium_32x32@2x.png"),
                    os.path.join(tmp_dir, "resources", "nidium.png"))
        shutil.copy(os.path.join(resources, "linux", "installer.sh"), tmp_dir)
        shutil.copy(executable, os.path.join(tmp_dir, "dist"))

        run(os.path.join(ROOT, "tools", "installer", "linux", "makeself.sh"),
            "--license", license_file, tmp_dir, package, "Nidium installer", "./installer.sh")
    else:
        sys.exit("Packaging the frontend isn't supported on %s" % SYSTEM)

    shutil.rmtree(tmp_dir)

    return package


def main():
    parser = argparse.ArgumentParser(description="Build and package nidium")
    parser.add_argument("flavour", choices=["frontend", "server"])
    parser.add_argument("--sign", metavar="IDENTITY",
                        help="macOS: sign the application with this \"Developer ID Application\" identity")
    parser.add_argument("--from", dest="bin_dir", metavar="DIR",
                        help="package the executables of this directory, without building")
    args = parser.parse_args()

    if args.bin_dir:
        bin_dir = os.path.abspath(args.bin_dir)
        os.makedirs(PACKAGE_DIR, exist_ok=True)
    else:
        bin_dir = build(args.flavour)
    if args.flavour == "frontend":
        package = package_frontend(bin_dir, args.sign)
    else:
        package = package_server(bin_dir)

    print("Package: " + package)


if __name__ == '__main__':
    main()
