#!/usr/bin/env python3

# Copyright 2016 Nidium Inc. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

"""
Build and package nidium, in build/package :

    tools/package.py frontend       .dmg (macOS), installer (Linux), or .zip and installer (Windows)
    tools/package.py server         .tar.gz

The frontend is built with its framework (src/Embed) inside the executable.

--from DIR packages what was already built there instead (the directory of the
executables of a build configured with -DNIDIUM_EMBED=ON, which they are stripped in) :
what the CI does, to build once.

A package is named after the tag of the commit (v1.2.3 : Nidium_1.2.3_...), or
after the date and the commit when it has none.

Windows : the installer (tools/installer/windows/nidium.iss) needs Inno Setup 6. Without it only
the .zip is made.

macOS : what is packaged runs with the hardened runtime and the entitlements of
resources/osx/nidium.entitlements (the JIT of the JS engine ; libraries that aren't
signed by who signed nidium, which native modules and ctypes open ; the microphone).
Without --sign the signature is an ad hoc one : the package runs where it was made, and
elsewhere once the user allowed it.

--sign IDENTITY signs with a "Developer ID Application" certificate of the keychain :
its name ("Developer ID Application: Somebody (TEAMID)", or what follows the colon), its
hash, or "Developer ID Application" alone when the keychain has one.

--notarize [PROFILE] then sends the package to Apple, waits for its answer (minutes) and
staples the ticket to the .dmg (the executable of the server has nowhere to keep one :
macOS asks Apple). PROFILE is a profile of the keychain, made once with
"xcrun notarytool store-credentials". Without it, the key of App Store Connect that the
environment gives : NIDIUM_NOTARY_KEY (the path of its .p8 file), NIDIUM_NOTARY_KEY_ID
and NIDIUM_NOTARY_ISSUER.
"""

import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKAGE_DIR = os.path.join(ROOT, "build", "package")
SYSTEM = platform.system()
ENTITLEMENTS = os.path.join(ROOT, "resources", "osx", "nidium.entitlements")

LICENSE = """Nidium is released under MIT License. This software is provided as is without warranty of any kind.

This Software includes third-party libraries released with various open source license. Please refer to https://github.com/nidium/Nidium/blob/master/LICENSE for more information.
"""


def run(*cmd, **kwargs):
    print("$ " + " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, **kwargs)


def output(*cmd):
    return subprocess.run(cmd, cwd=ROOT, check=True, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, universal_newlines=True).stdout.strip()


def package_name(product):
    revision = output("git", "rev-parse", "HEAD")
    try:
        # The CI says which tag it builds : a commit can have two (v1.2.3-rc.2 and v1.2.3)
        if os.environ.get("GITHUB_REF_TYPE") == "tag":
            version = os.environ["GITHUB_REF_NAME"][1:]
        else:
            version = output("git", "describe", "--tags", "--exact-match", "--match", "v[0-9]*", revision)[1:]
    except subprocess.CalledProcessError:
        version = "%s_%s" % (time.strftime("%Y%m%d_%H%M%S"), revision)

    return "%s_%s_%s_%s" % (product, version, SYSTEM, platform.machine())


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


def sign(path, identity, code=True):
    # Stripping the executable invalidates its signature, and arm64 macs only run
    # signed code : without identity, the signature is an ad hoc one
    cmd = ["codesign", "--force"]
    if code:
        # What Apple asks of what it notarizes, and the same rules for the other packages
        cmd += ["--options", "runtime", "--entitlements", ENTITLEMENTS]
    if identity:
        if not identity.startswith("Developer ID Application") and not re.fullmatch("[0-9A-Fa-f]{40}", identity):
            identity = "Developer ID Application: " + identity
        # The date of the signature, from the server of Apple : also asked
        cmd += ["--timestamp"]
    run(*cmd, "--sign", identity or "-", path)


def notary_credentials(profile):
    if profile:
        return ["--keychain-profile", profile]

    names = ("NIDIUM_NOTARY_KEY", "NIDIUM_NOTARY_KEY_ID", "NIDIUM_NOTARY_ISSUER")
    missing = [name for name in names if not os.environ.get(name)]
    if missing:
        sys.exit("--notarize needs a profile of the keychain, or %s in the environment" % ", ".join(missing))
    key, key_id, issuer = (os.environ[name] for name in names)

    return ["--key", key, "--key-id", key_id, "--issuer", issuer]


def notarize(path, credentials):
    """Send a .dmg or a .zip to Apple and wait until it's accepted"""
    print("$ xcrun notarytool submit %s --wait" % path, flush=True)
    result = subprocess.run(["xcrun", "notarytool", "submit", path, "--wait", "--output-format", "json",
                             *credentials], stdout=subprocess.PIPE, universal_newlines=True)
    try:
        answer = json.loads(result.stdout)
    except ValueError:
        answer = {}

    print("Notarization: %s (%s)" % (answer.get("status"), answer.get("id")), flush=True)
    if answer.get("status") != "Accepted":
        # Why : what isn't signed, has no hardened runtime, no timestamp...
        if answer.get("id"):
            subprocess.run(["xcrun", "notarytool", "log", answer["id"], *credentials])
        sys.exit("Apple didn't notarize %s\n%s" % (path, result.stdout))


def write_license(directory):
    path = os.path.join(directory, "LICENSE")
    with open(path, "w") as f:
        f.write(LICENSE)
    return path


def package_server(bin_dir, identity, credentials):
    name = package_name("Nidium_server")
    tmp_dir = os.path.join(PACKAGE_DIR, "nidium-server")
    executable = os.path.join(bin_dir, "nidium-server")

    run("strip", "-x" if SYSTEM == "Darwin" else "--strip-unneeded", executable)
    if SYSTEM == "Darwin":
        sign(executable, identity)
        if credentials:
            archive = os.path.join(PACKAGE_DIR, "nidium-server.zip")
            run("ditto", "-c", "-k", executable, archive)
            notarize(archive, credentials)
            os.remove(archive)

    shutil.rmtree(tmp_dir, ignore_errors=True)
    os.makedirs(tmp_dir)
    write_license(tmp_dir)
    shutil.copy(executable, tmp_dir)

    run("tar", "-czf", name + ".tar.gz", "nidium-server/", cwd=PACKAGE_DIR)
    shutil.rmtree(tmp_dir)

    return os.path.join(PACKAGE_DIR, name + ".tar.gz")


def package_frontend(bin_dir, identity, credentials):
    name = package_name("Nidium")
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
            "--background", os.path.join(resources, "osx", "dmg-background.tiff"),
            "--window-size", "555", "428",
            "--icon-size", "96",
            "--app-drop-link", "460", "290",
            "--icon", "nidium.app", "460", "80",
            package, tmp_dir)

        if identity:
            sign(package, identity, code=False)
        if credentials:
            notarize(package, credentials)
            # The ticket goes with the image : it's checked without the network
            run("xcrun", "stapler", "staple", package)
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
    elif SYSTEM == "Windows":
        # The executable has everything : the C library, src/Embed. Its symbols are in nidium.pdb, which stays here
        folder = os.path.join(tmp_dir, "nidium")
        os.makedirs(folder)
        shutil.copy(os.path.join(bin_dir, "nidium.exe"), folder)
        os.rename(write_license(folder), os.path.join(folder, "LICENSE.txt"))

        package = shutil.make_archive(os.path.join(PACKAGE_DIR, name), "zip", tmp_dir, "nidium")

        compiler = shutil.which("iscc") or os.path.join(
            os.environ.get("ProgramFiles(x86)", ""), "Inno Setup 6", "ISCC.exe")
        if os.path.exists(compiler):
            with open(os.path.join(ROOT, "CMakeLists.txt")) as f:
                version = re.search(r"^project\(nidium VERSION ([0-9.]+)", f.read(), re.M).group(1)
            run(compiler, "/Qp", "/DVersion=" + version, "/DSource=" + folder, "/O" + PACKAGE_DIR, "/F" + name,
                os.path.join(ROOT, "tools", "installer", "windows", "nidium.iss"))
        else:
            print("No installer : Inno Setup 6 isn't there (https://jrsoftware.org/isinfo.php)")
    else:
        sys.exit("Packaging the frontend isn't supported on %s" % SYSTEM)

    shutil.rmtree(tmp_dir)

    return package


def main():
    parser = argparse.ArgumentParser(description="Build and package nidium")
    parser.add_argument("flavour", choices=["frontend", "server"])
    parser.add_argument("--sign", metavar="IDENTITY",
                        help="macOS: sign with this \"Developer ID Application\" identity")
    parser.add_argument("--notarize", metavar="PROFILE", nargs="?", const="",
                        help="macOS: have Apple notarize what was signed (a profile of the keychain, "
                             "or the key of the NIDIUM_NOTARY_* environment variables)")
    parser.add_argument("--from", dest="bin_dir", metavar="DIR",
                        help="package the executables of this directory, without building")
    args = parser.parse_args()

    credentials = None
    if args.notarize is not None and SYSTEM == "Darwin":
        if not args.sign:
            sys.exit("--notarize needs --sign : Apple only notarizes what a Developer ID signed")
        credentials = notary_credentials(args.notarize)

    if args.bin_dir:
        bin_dir = os.path.abspath(args.bin_dir)
        os.makedirs(PACKAGE_DIR, exist_ok=True)
    else:
        bin_dir = build(args.flavour)
    if args.flavour == "frontend":
        package = package_frontend(bin_dir, args.sign, credentials)
    else:
        package = package_server(bin_dir, args.sign, credentials)

    print("Package: " + package)


if __name__ == '__main__':
    main()
