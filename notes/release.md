# Packages, releases, CI, size of the executables

## Packages

`tools/package.py frontend|server` builds a package in `build/package`; `--from bin` packages a build that
exists (configured with `-DNIDIUM_EMBED=ON`, its executables are stripped in place). The `.dmg` is made by
`tools/installer/osx/create-dmg`, whose AppleScript asks the Finder for the layout of the window: without
it (no session) the image is made anyway, without background nor places for its icons. A package is named
after the tag of its commit (`Nidium_frontend_1.2.3_Darwin_arm64.dmg`), after the date and the commit
without one.

On macOS what is packaged is signed for the **hardened runtime**, with the entitlements of
`resources/osx/nidium.entitlements` (no comment in that file: it's embedded as it is): `allow-jit`, without
which `JS_Init()` fails (the server then restarts its worker for ever); `disable-library-validation`,
without which `dlopen()` refuses a native module or a library of ctypes that somebody else signed; the
microphone. Ad hoc by default; `--sign "Developer ID Application"` signs with that certificate of the
keychain, and `--notarize [profile]` sends the `.dmg` (and the server, zipped) to Apple, waits, and
staples the ticket to the `.dmg` (credentials: a profile of `xcrun notarytool store-credentials`, or
`NIDIUM_NOTARY_KEY`, `NIDIUM_NOTARY_KEY_ID`, `NIDIUM_NOTARY_ISSUER`). The hardened runtime is enforced
with an ad hoc signature too, which is how it's tried without a certificate: `codesign --force --options
runtime --entitlements resources/osx/nidium.entitlements --sign -` on a copy, then the tests. Signing
with a real identity and notarizing were never run (2026-12-18).

## Releases

A release is a tag `v1.2.3` on a commit whose `CMakeLists.txt` has that version (`project(nidium VERSION`:
what `NIDIUM_VERSION_STR` and the bundle say; three numbers, for npm later). `tools/release.py 1.2.3` writes
the version, commits and tags (`1.2.3-rc.1`: a prerelease of 1.2.3), and pushes nothing: `git push origin
master v1.2.3` starts the CI, which checks the tag (`tools/release.py --check`), builds, signs and
notarizes, and drafts a release on GitHub with the packages and their `SHA256SUMS`, to publish by hand.

## Size of the executables

The size of the executables (2026-12-19, on V8, stripped with `strip -x`): 66.5 MB for the frontend of macOS
and 37.4 MB for the server (57.5 and 26.9 on SpiderMonkey, 2026-12-18; 105.8 and 76.9 on V8 when all its
symbols were exported). The executable of iOS is 54.9 MB (64.8 when it exported everything and had all of ICU). What made the difference, to keep when something is added:

- The executables export a list (`cmake/exports/macos.txt`, `linux.txt`: `v8::` and `cppgc::`, `Nidium::`,
  the classes of `Binding/JSApi.h`, libapenetwork; `nidium_executable_exports()` in `src/CMakeLists.txt`),
  not everything (`-rdynamic`): an exported symbol is a root for the linker, so nothing was ever removed as
  dead code. V8 is built as Electron builds it: its symbols hidden but its API (`V8_EXPORT`,
  `v8_expose_public_symbols`, and `gni/v8.gni` changed by `tools/v8/build.sh`, whose monolithic build made
  them all visible), so `v8::` matches its API only (with its internals, 35 MB more). On iOS, where nothing
  loads a module, only `main` is exported (`-exported_symbol`): the names of everything were 7.4 MB of the
  stripped executable.
  What a native module calls has to be in the list: `hello-module` ([tests.md](tests.md)) is the check.
- FFmpeg is configured with `--disable-everything`, then the decoders, parsers and demuxers of the lists
  of `cmake/Dependencies.cmake`, and its `file` protocol (a `Video` opens a file of the disk by its
  path). A format that doesn't open isn't in the lists.
- The data of ICU (what `Intl` formats with) is the one Chromium has for iOS, everywhere (6.3 MB instead of
  10.7: about 45 languages, no dictionary of the words of Chinese; `tools/v8/build.sh` changes
  `third_party/icu/BUILD.gn`). With SpiderMonkey it was built again with 25 languages (3.6 MB): doing the
  same with V8 is in `ROADMAP.md`.
- OpenSSL is configured without what TLS doesn't use (`no-quic`, `no-sm2`...: the list of
  `cmake/Dependencies.cmake`).

To see where the bytes are: link with `-Wl,-map,file` and add the sizes of the symbols per archive.

Link time optimization is only in the host of Stylo. For nidium's own code alone (ThinLTO, measured on
macOS) the executable is 0.45 MB bigger: nothing to gain without the engines built for it too.

## CI

CI (`.github/workflows/build.yml`, GitHub Actions: the repository is public, so its hosted runners are
free and without a limit of minutes, the Apple Silicon ones included; 20 jobs at once, 5 of macOS): each
push to master, each pull request (but the ones that only change markdown or `docs/`) and each tag
`v*` builds the `release` preset with `-DNIDIUM_EMBED=ON -DNIDIUM_SERVER=OFF -DNIDIUM_UNIT_TESTS=ON` on `macos-26` (arm64) and
on Linux x86_64, in a container of Ubuntu 22.04 (see the Linux of a release, in [platforms.md](platforms.md)). Only the frontend: nidium-server is neither built nor released there (decided
2026-12-18; `tools/package.py server` still makes its package by hand). The C++ tests run (the core
library they test is built for them, not nidium-server), then `tests/tests-server` is started (a venv,
for the rest of the job), and the frontend runs the suites that decide: the ones of the server list that
pass with the OpenGL of Mesa, the network ones (`HTTP/`, `Socket/`, `JS_modules.js`) included,
`Paragraph.js`, `Layout.js`, `ImageFormats.js` and the native module of the tests (one suite per
process, `--file=`: under Xvfb on Linux, with `NIDIUM_HIDDEN_WINDOW=1` on macOS), and `tests/dom/run.sh
interact` on Linux. Then the whole frontend suite, which doesn't decide (`continue-on-error`: on Linux
Mesa draws a few pictures its own way, there is no sound card, and macOS has the two `skdiff` ones): what
failed is a notice of the job. On Linux the tests run under `tools/ci/stack-on-crash.sh`, gdb printing the
stack of each thread of what crashes or is stopped by a timeout (the container can't set
`kernel.core_pattern`, for core dumps); on macOS a
step that fails uploads the reports of the system (`~/Library/Logs/DiagnosticReports/nidium*`). These
were written 2026-12-20 and checked locally (the configuration, the C++ tests, the network suites, gdb in
an Ubuntu 22.04 container), not yet by a run. It's packaged with `tools/package.py
frontend --from bin`, and what was packaged (stripped, hardened) runs two suites again: the `.dmg` and the
`.run` are the artifacts of the run (14 days; 90 for a tag). A job in a container is root, and the tests
of Linux run as a `ci` user (`runuser`): see what root does to them in the x86_64 container, below.

The `distributions` job then unpacks the `.run` in the containers of other distributions (Debian 12,
Ubuntu 24.04 and 26.04, Fedora, AlmaLinux 10, openSUSE Tumbleweed, Arch) and runs
`tools/ci/linux-distro-test.sh` there; a release waits for it.

For a tag, or a run started by hand with `sign`, the packages of macOS are signed and notarized with
the secrets of the repository (`MACOS_CERTIFICATE`, the `.p12` in base64, `MACOS_CERTIFICATE_PASSWORD`,
`MACOS_NOTARY_KEY`, `MACOS_NOTARY_KEY_ID`, `MACOS_NOTARY_ISSUER`: the top of the file says what each
is); a tag without them fails. `build/deps` is cached, by runner, compiler
and rustc (which the stamps don't know; not the `Target:` line of `cc --version`, which on macOS has the
version of the system: a new image of the runner found nothing and built for hours. The name of before
2026-12-20 is the second restore key, a notice says what was found) and by a hash of what describes the dependencies (`cmake`, `patch`,
`tools/v8`, `tools/dawn`, `tools/stylo-host`): a cache of an older commit is restored and the stamps
build again what changed. The commands of the dependencies have the number of processors (`make -j`), so
a cache is only good for runners of the same size. A dependency that fails leaves its logs as an artifact.
