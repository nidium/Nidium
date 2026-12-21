---
title: An application for macOS
---

# An application for macOS

The `nidium` command turns the directory of an application into an application of macOS: its own name, icon,
identifier and version, its data where macOS keeps the ones of applications, signed and notarized so that it opens
on any Mac. It needs nothing else installed: the tools of macOS, and Xcode's command line tools to notarize.

- [The command](#the-command)
- [The application](#the-application)
- [Building it](#building-it)
- [Distributing it](#distributing-it)
- [What it is](#what-it-is)

## The command

The executable of `Nidium.app` is the command: given a command, it runs it; given an NML file, it opens it.
`install-cli` puts it in the `PATH`:

```sh
/Applications/Nidium.app/Contents/MacOS/nidium install-cli     # a link in /usr/local/bin
nidium help                                                    # the commands
nidium help build                                              # the options of one
```

Put `Nidium.app` in `/Applications` first: `install-cli` refuses to link to a disk image. It leaves another program
named `nidium` that is already there, unless it's given `--force`.

| Command | What it does |
|---|---|
| `nidium init <dir>` | A new application: `index.nml`, `main.js`, `style.css` |
| `nidium run <dir>` | Runs it, what it prints in the terminal |
| `nidium build <dir>` | Makes `build/<Name>.app` |
| `nidium dmg <App.app>` | A disk image to distribute it |
| `nidium notarize <file>` | Has Apple notarize it, staples the ticket |
| `nidium verify <file>` | What another Mac will check: signature, ticket, Gatekeeper |
| `nidium publish <dir>` | All of them, in order |
| `nidium sign <App.app>` | Signs it again |
| `nidium notary-setup` | Saves the credentials of the notarization, once |
| `nidium doctor` | What is missing to build and to distribute |
| `nidium version` | The version of nidium, and where it is |

`run`, `build` and `publish` take the current directory when none is given. `nidium notes/index.nml` and
`nidium notes` run an application too. What follows the application is given to it, in `process.argv`:
`nidium run notes today.txt --verbose`.

`init` writes nothing when one of its files is already there, and `build` doesn't replace an application: `--force`
does, for both. A build that fails leaves the application that was there.

Each command says what it does as it goes, and what to do when something is missing: an agent can be told
"make a macOS application of this directory" and find its way from `nidium help`.

## The application

A directory with its NML (`index.nml`) and its files, written by hand or built by [Vite](vite.md) (give its
`dist/`). The `<meta>` of the NML says what the application is:

```xml
<application>
    <meta>
        <title>Notes</title>                          <!-- its name: the .app, its menus, the Dock -->
        <identifier>com.example.notes</identifier>    <!-- what macOS knows it by -->
        <version>1.2.0</version>                      <!-- what the Finder shows (default: 1.0.0) -->
        <build>42</build>                             <!-- CFBundleVersion (default: the version) -->
        <copyright>© 2026 Example</copyright>
        <category>public.app-category.productivity</category>
    </meta>
    ...
</application>
```

`icon.png` next to it is its icon: a square of 1024 × 1024 pixels. macOS doesn't round it: draw its shape, as the icons of
macOS have.

An `icon.icns` works too. Without either, the application gets nidium's icon.

`nidium build` refuses an application without an `<identifier>`. The identifier is chosen once: macOS knows the application by it, and its data is under it. Change it and the
application is another one, which doesn't find its data.

An application that uses the microphone says why, which macOS shows when it asks the user:
`<microphone>To record your notes</microphone>` (or `--microphone`). One that loads libraries that aren't signed by
its team (native modules, `ctypes`) is built with `--unsigned-libraries`. The libraries in its directory are signed with
it: with a Developer ID they need nothing, with the ad hoc signature of `nidium build` they need that option.

Every file of the directory goes in the application, but the hidden ones (`.git`, `.env`, `.vscode`...), `node_modules`,
`native/`, and the applications `nidium build` made there. `--exclude <pattern>` leaves out others, and
`--include <pattern>` keeps a hidden file the application reads.

## Building it

```sh
nidium build ./notes
open build/Notes.app
```

`build/Notes.app` runs on this Mac: its signature is an ad hoc one. Every value of the `<meta>` can be given
instead (`--name`, `--identifier`, `--version`, `--icon`...), and `--output` says where the application goes. `--nml` says which
NML file to open when it isn't `index.nml`.

It keeps its data (`private://`, and the databases there: `new DB("private://notes")`) in
`~/Library/Application Support/<identifier>/`, and its cache in `~/Library/Caches/<identifier>/`. Its files are
in its bundle, which it must not change: a database opened with a relative path would be among them.

## Distributing it

Another Mac opens an application that a Developer ID signed and that Apple notarized. What that takes, once:

1. The Apple Developer Program, and a **Developer ID Application** certificate in the keychain
   (developer.apple.com, Certificates; Xcode can make it: Settings, Accounts, Manage Certificates).
2. The credentials of the notarization, saved in the keychain:
   ```sh
   nidium notary-setup --profile notary --apple-id you@example.com --team-id ABCDE12345
   ```
   The password it asks for is an app-specific password (account.apple.com, Sign-In and Security). A CI uses an
   API key of App Store Connect instead: `--key AuthKey.p8 --key-id <id> --issuer <uuid>`, or the environment
   (`NIDIUM_NOTARY_KEY`, `NIDIUM_NOTARY_KEY_ID`, `NIDIUM_NOTARY_ISSUER`, or `NIDIUM_NOTARY_PROFILE` for a saved profile).

`nidium doctor` says what is missing. Then:

```sh
nidium publish ./notes --keychain-profile notary
```

It signs with the Developer ID of the keychain (`--identity` says which when there are several), and refuses an
identifier of `com.example`, the one `nidium init` gives: choose yours before anyone has the application.
Publishing again replaces the application and the image of the time before.

It builds and signs the application, makes `build/Notes-1.2.0.dmg` and signs it, sends the image to Apple, waits
for its answer (a few minutes), staples the ticket to the image and to the application, and verifies them. The
image is what to distribute: it has the application and a link to `/Applications`.

The steps can be run one by one: `build --sign`, `dmg --identity`, `notarize`, `verify`. When Apple refuses,
`notarize` prints its log, which says why.

## What it is

`<Name>.app` is a copy of `Nidium.app`: the engine, with the application in `Contents/Resources/app`, opened at
launch (`NidiumApplication` in its `Info.plist`). Its executable has its name, it has its icon and its menus say
its name; it opens no other application, and has neither the console nor the refresh of nidium. Its JavaScript
runs with the JIT (the hardened runtime allows it, `com.apple.security.cs.allow-jit`).

It runs on Macs with Apple Silicon and macOS 11 or later: nidium isn't built for Intel Macs. It isn't for the Mac
App Store, which asks for the sandbox. `nidium build` needs a release of nidium: a build from the sources is one
with `-DNIDIUM_EMBED=ON` (`tools/package.py frontend` makes one).
