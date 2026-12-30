# Packages, releases, CI, size of the executables

## Packages

`tools/package.py frontend|server` builds a package in `build/package`; `--from bin` packages a build that
exists (configured with `-DNIDIUM_EMBED=ON`, its executables are stripped in place). The `.dmg` is made by
`tools/installer/osx/create-dmg`, whose AppleScript asks the Finder for the layout of the window: without
it (no session) the image is made anyway, without background nor places for its icons. A package is named
after the tag of its commit (`Nidium_1.2.3_Darwin_arm64.dmg`), after the date and the commit
without one.

On macOS what is packaged is signed for the **hardened runtime**, with the entitlements of
`resources/osx/nidium.entitlements` (no comment in that file: it's embedded as it is): `allow-jit`, without
which `v8::V8::Initialize()` fails (the server then restarts its worker for ever); `disable-library-validation`,
without which `dlopen()` refuses a native module or a library of ctypes that somebody else signed; the
microphone. Ad hoc by default; `--sign "Developer ID Application"` signs with that certificate of the
keychain, and `--notarize [profile]` sends the `.dmg` (and the server, zipped) to Apple, waits, and
staples the ticket to the `.dmg` (credentials: a profile of `xcrun notarytool store-credentials`, or
`NIDIUM_NOTARY_KEY`, `NIDIUM_NOTARY_KEY_ID`, `NIDIUM_NOTARY_ISSUER`). The hardened runtime is enforced
with an ad hoc signature too, which is how it's tried without a certificate: `codesign --force --options
runtime --entitlements resources/osx/nidium.entitlements --sign -` on a copy, then the tests. Signing
with the Developer ID and notarizing work on GitHub (2026-12-24: 53 seconds for the step, and Gatekeeper accepts the image and
the application, "Notarized Developer ID"). The ticket is stapled to the image only.

The identifier of the bundle is `org.nidium.nidium` (2026-12-24, `com.nidium.www` before: a domain that isn't the project's
anymore). It never changes once a release is out: macOS gives the permissions (the microphone) to it. Not
`org.nidium.app`: a directory named after it (caches, saved state) would be an application for the Finder. nidium's own data
doesn't depend on it (`Caches/nidium`), and `nidium build` refuses it for an application.

On Windows the package is a `.zip` with `nidium.exe` (33 MB, 2026-12-25: everything is in it, it only asks for libraries that come
with Windows), and an installer made by Inno Setup 6 (`tools/installer/windows/nidium.iss`) when it's there: for one user, without an
administrator, in `%LOCALAPPDATA%\Programs\nidium`; it opens the `.nml` files and puts its directory in the PATH of the user, and
removes both. Its `AppId` never changes: it's how a new version replaces the one before. Nothing is signed (the user, 2026-12-25:
not now), so SmartScreen warns. The icon and the version of the executable are in `resources/windows/nidium.rc.in`; `nidium.ico` is made
from `resources/icons/nidium.iconset`. `tests/package/windows.ps1` tries both: with the installer, only where nidium isn't installed.

## Releases

A release is a tag `v1.2.3` on a commit whose `CMakeLists.txt` has that version (`project(nidium VERSION`:
what `NIDIUM_VERSION_STR` and the bundle say; three numbers, for npm later). `tools/release.py 1.2.3` writes
the version, commits and tags (`1.2.3-rc.1`: a prerelease of 1.2.3), and pushes nothing: `git push origin
master v1.2.3` starts the CI, which checks the tag (`tools/release.py --check`), builds, signs and
notarizes, and drafts a release on GitHub with the packages and their `SHA256SUMS`, to publish by hand.

The window of the `.dmg` has `resources/osx/dmg-background.tiff` behind its icons, drawn by `dmg-background.html` (its comment says
how to make it again). The image is what the window has under its title (32 points on macOS 26 and 27): bigger, Finder shows
scroll bars. Look at the window after a change: `tools/package.py frontend --from <a copy of bin-embed>`, then open the image.

The packages of a release are `Nidium-1.2.3-macos-arm64.dmg`, `Nidium-1.2.3-linux-x86_64.run`, `Nidium-1.2.3-windows-x64.exe` and `.zip`. What links to them (the page
of the downloads, the documentation) uses `www.nidium.org/downloads/macos` and `/linux`: the Worker of the website
(`web/worker/index.js` there) asks GitHub which release is the last one that is published (neither a draft nor a prerelease),
and redirects to its file. Nothing has to be deployed for a new release; renaming a package breaks these links.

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
`Paragraph.js`, `Layout.js`, `ImageFormats.js`, `WebGL.js` (that WebGL starts and draws: also in each distribution, whose Mesa differ) and the native module of the tests (one suite per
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

Windows has a job of its own (`windows`, on `windows-2025-vs2026`: the compiler nidium is built with there). `tools/ci/windows-env.ps1`
installs NASM and gives the next steps the environment of Visual Studio; git leaves the line ends as they are, which patches and scripts need.
The runner has no GPU: Direct3D draws with WARP. A run started by hand chooses what it builds (`system`: `windows`, `others`):
`gh workflow run build.yml --ref <branch> -f system=windows`. The symbols (`nidium.pdb`) are an artifact, not a part of the release.
Building the dependencies takes some 1 h 50 there, and a run that finds them 7 minutes (2026-12-26). The runner has no audio device either: of the whole suite,
555 of 582 pass, the 27 being the three of any Windows and the 24 that listen to an output.

The `distributions` job then unpacks the `.run` in the containers of other distributions and runs
`tools/ci/linux-distro-test.sh` there: Ubuntu 26.04 and Fedora for a push (since 2026-12-26: the build itself runs on Ubuntu
22.04, older than all of them), and Debian 12, Ubuntu 24.04, AlmaLinux 10, openSUSE Tumbleweed and Arch too for a tag,
whose release waits for it, or a run started by hand (`gh workflow run build.yml --ref <branch> -f system=others`): to
do when a dependency, or what is linked, changes.

For a tag, or a run started by hand with `sign`, the packages of macOS are signed and notarized with
the secrets of the repository (`MACOS_CERTIFICATE`, the `.p12` in base64, `MACOS_CERTIFICATE_PASSWORD`,
`MACOS_NOTARY_KEY`, `MACOS_NOTARY_KEY_ID`, `MACOS_NOTARY_ISSUER`: the top of the file says what each
is); a tag without them fails. `build/deps` is cached, by runner, compiler
and rustc (which the stamps don't know; not the `Target:` line of `cc --version`, which on macOS has the
version of the system: a new image of the runner found nothing and built for hours. The name of before
2026-12-20 is the second restore key, a notice says what was found) and by a hash of what describes the dependencies (`cmake`, `patch`,
`tools/v8`, `tools/dawn`, `tools/stylo-host`): a cache of an older commit is restored and the stamps
build again what changed. The commands of the dependencies have the number of processors (`make -j`), so
a cache is only good for runners of the same size. The version of Rust is
given in `tools/ci/linux-env.sh`: with the last one, the release of 1.101 (2026-12-24) made Linux build everything again, for
more than an hour. Changing it there costs that once. macOS has the one of the runner's image. A dependency that fails leaves its logs as an artifact.
A push to a branch cancels the build of the one before on macOS and Linux, but waits for it on Windows (2026-12-26): its
dependencies take more than two hours and are only kept at the end, which two pushes in a row prevented.

## Applications built with nidium (macOS, 2026-12-20)

The executable of `Nidium.app` is also the command line tool: given one of its commands (`main.mm`, `kCommands`)
it runs (`zsh -f`: the `~/.zshenv` of the user could redefine what it calls) `Contents/Resources/cli/nidium.zsh` (`resources/osx/cli`, a resource of the bundle, signed with it) with
`NIDIUM_EXECUTABLE` set to itself. An NML, a URL or an option is for the application; a directory is given to `run`, and
a name that is nothing is an error of the CLI (`CommandFor()`: Cocoa took it for a file to open, and waited). Started
through a link (`install-cli`), the executable starts itself again by its real path: `NSBundle` looks for the bundle
around the link, so there was no nib, no delegate, and it waited for ever. When the first argument is the application,
the others are its arguments: `NSTreatUnknownArgumentsAsOpen` is off, or Cocoa opened each one instead of it. zsh and the tools of macOS only
(`codesign`, `notarytool`, `stapler`, `diskutil image` or `hdiutil`, `iconutil`, `sips`, `plutil`, `xmllint`,
`ditto`, `rsync`), so that nothing is installed. `docs/guide/getting-started/macos.md` says what it does.

`nidium build` works in `<output>/.nidium-build.<pid>`, then puts the application in its place: one that fails leaves the
application that was there. It copies the bundle (`ditto`, which copies the quarantine
of a download: it's taken off once signed, `ditto --noqtn` leaves it), removes what is nidium's (`_CodeSignature`, `cli/`, its icon), renames
the executable after the application, copies the directory into `Contents/Resources/app` (without hidden files,
which had a `.env` go out, `node_modules`, `native/`, `icon.png`, the output when it's inside, and what was built there before), rewrites `Info.plist` (identifier, names,
versions, `NidiumApplication`, without the document types, the URL scheme and the keys of Breakpad), makes
`AppIcon.icns` (`sips` and `iconutil`), and signs with the hardened runtime and its own entitlements: the JIT always,
`disable-library-validation` and `audio-input` only when asked. Mach-O files of the application are signed first.
It refuses a bundle without `NidiumEmbedded` in its `Info.plist` (a build without `NIDIUM_EMBED`, which reads
`src/Embed` from the source tree relative to the bundle: a copy elsewhere had no DOM).

Each `<document extension name icon type>` of the `<meta>` gives a `CFBundleDocumentTypes`, by its type
(`LSItemContentTypes`). Without `type`, it's the application's own: `<identifier>.<extension>`, exported
(`UTExportedTypeDeclarations`) with the rank `Owner`. An application that would export a type for `.png` takes these files from the
whole Mac, so an extension for which macOS has a `public.*` or `com.apple.*` type is refused without `type` (asked with
`osascript`, there is no tool for it). The icons are `Resources/Document-<extension>.icns`.

At run time a bundle with `NidiumApplication` (as on iOS) opens it, never another NML nor a CLI command; it doesn't
claim `nidium://`, has no menu of nidium (refresh, console) and its menus are renamed (`AppDelegate.mm`). Its
`private://` is `~/Library/Application Support/<identifier>/` (`SystemInterface::getDataDirectory()`), its cache
`~/Library/Caches/<identifier>/`: nidium's `private://` stays in its cache, by NML identifier.

`publish`: build (Developer ID), dmg (signed), notarize the image (which notarizes what it has), staple the image
and the application, verify (`codesign --verify --deep --strict`, the runtime flag, `stapler validate`, `spctl`).
`tests/cli/macos.sh [nidium.app]` runs it end to end with ad hoc signatures (83 checks; the CI runs it), with a build that embeds
(`cmake --preset release -B build/embed -DNIDIUM_EMBED=ON -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-embed`). Not
run yet: a Developer ID signature and a notarization (this Mac has no Developer ID certificate, 2026-12-20).

## The Vite plugin on npm

`@nidium/vite-plugin` is `tools/vite-plugin-nidium` (the directory kept its name), in the `nidium` organization of npm, with its own version: raise it in its
`package.json`, then `npm publish` from that directory (`npm login` before; `publishConfig` makes it public). A version that was published can't be replaced.
Before: `npm pack`, and the tarball installed in a new application of `npm create vite` (built, and with the dev server): the tests use the directory through a
link, so they don't see a file that `files` forgets. Applications that have it by `file:` under its old name, `vite-plugin-nidium`, still work.
