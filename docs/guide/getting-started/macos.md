---
title: An application for macOS
---

# An application for macOS

The `nidium` command turns your application's directory into a macOS application. It gets its own name, icon,
identifier and version, keeps its data where macOS applications do, and is signed and notarized so that it opens on
any Mac. The command only needs the tools that come with macOS, and Xcode's command line tools to notarize.

- [The command](#the-command)
- [The application](#the-application)
- [Its documents](#its-documents)
- [Building it](#building-it)
- [Distributing it](#distributing-it)
- [What it is](#what-it-is)

## The command

The command is the executable of `Nidium.app`: it runs the commands below, or opens an NML file. `install-cli` puts
it in the `PATH`:

```sh
/Applications/Nidium.app/Contents/MacOS/nidium install-cli     # a link in /usr/local/bin
nidium help                                                    # the commands
nidium help build                                              # the options of one
```

Put `Nidium.app` in `/Applications` first: `install-cli` refuses to link to a disk image. If there is already
another program named `nidium`, it leaves it alone unless you pass `--force`.

| Command | What it does |
|---|---|
| `nidium init <dir>` | A new application: `index.nml`, `main.js`, `style.css` |
| `nidium run <dir>` | Runs it, with its output in the terminal |
| `nidium build <dir>` | Makes `build/<Name>.app` |
| `nidium dmg <App.app>` | Makes a disk image to distribute it |
| `nidium notarize <file>` | Has Apple notarize it, and staples the ticket |
| `nidium verify <file>` | Checks it as another Mac will: signature, ticket, Gatekeeper |
| `nidium publish <dir>` | Runs all the steps, in order |
| `nidium sign <App.app>` | Signs it again |
| `nidium notary-setup` | Saves the notarization credentials, once |
| `nidium doctor` | Lists what is missing to build and to distribute |
| `nidium version` | Prints the version of nidium, and its location |

`run`, `build` and `publish` take the current directory when none is given. `nidium notes/index.nml` and
`nidium notes` run an application too. The arguments after the application are passed to it, in `process.argv`:
`nidium run notes today.txt --verbose`.

`init` writes nothing if one of its files already exists, and `build` doesn't replace an existing application: pass
`--force` to overwrite, for both. A build that fails leaves the previous application in place.

Each command prints its progress, and explains what to do when something is missing. You can ask an agent to "make
a macOS application of this directory": it will find its way from `nidium help`.

## The application

An application is a directory with its NML (`index.nml`) and its files, written by hand or built by [Vite](vite.md)
(use its `dist/`). The `<meta>` of the NML describes it:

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

The icon is an `icon.png` next to the NML (or the file `<icon>` names in the `<meta>`), a square of 1024 × 1024 pixels.
It's also the one in the Dock while you run the application with `nidium`. macOS doesn't round it, so draw the
rounded shape of macOS icons yourself.

An `icon.icns` works too. Without either, the application gets nidium's icon.

`nidium build` refuses an application without an `<identifier>`. Choose the identifier once: macOS uses it to
recognize the application, and the application's data is stored under it. If you change it, macOS sees another
application, which doesn't find its data.

If your application uses the microphone, explain why with `<microphone>To record your notes</microphone>` (or
`--microphone`): macOS shows this text when it asks the user. If it loads libraries that aren't signed by your team
(native modules, `ctypes`), build it with `--unsigned-libraries`. The libraries in its directory are signed with
it: they need nothing more with a Developer ID, but they need that option with the ad hoc signature of
`nidium build`.

Every file in the directory goes in the application, except hidden files (`.git`, `.env`, `.vscode`...),
`node_modules`, `native/`, and the applications `nidium build` made there. `--exclude <pattern>` leaves out other
files, and `--include <pattern>` keeps a hidden file the application reads.

## Its documents

If your application has documents, declare them in the `<meta>`, one `<document>` per extension. The Finder then shows
them with their name and icon, and opens them with your application:

```xml
<meta>
    ...
    <document extension="notes" name="Notes Document" icon="document.png"/>
    <document extension="png" type="public.png"/>
</meta>
```

| Attribute | |
|---|---|
| `extension` | The extension, without its dot |
| `name` | What the Finder calls these files. Default: the name of the application, then "Document" |
| `icon` | Their icon: a square picture of 1024 × 1024 pixels, or an `.icns`. Without it, macOS makes one from the icon of the application |
| `type` | The type of the file, when it isn't yours: `public.png`, `com.adobe.pdf`... Leave it out for a format of your application, which then opens these files by default |

The application gets the paths with the [`openfiles`](../../api/window.md#openfiles) event of `window`: for a double click in the
Finder, "Open With", or files dropped on its icon in the Dock. When a file starts the application, the event waits for
your listener:

```js
window.addEventListener("openfiles", (event) => {
    for (const path of event.files) openDocument(path);
});
```

To ask the user where to save a document, see [`saveFileDialog()`](../../api/window.md#savefiledialog).

## Building it

```sh
nidium build ./notes
open build/Notes.app
```

`build/Notes.app` runs on this Mac: it has an ad hoc signature. You can pass any value of the `<meta>` as an option
instead (`--name`, `--identifier`, `--version`, `--icon`...). `--output` sets where the application goes, and
`--nml` which NML file to open when it isn't `index.nml`.

The application keeps its data (`private://`, and the databases there: `new DB("private://notes")`) in
`~/Library/Application Support/<identifier>/`, and its cache in `~/Library/Caches/<identifier>/`. Its files are in
its bundle, which it must not change, so don't open a database with a relative path: it would be in the bundle.

## Distributing it

Other Macs open an application if it's signed with a Developer ID and notarized by Apple. You need to set up two
things, once:

1. The Apple Developer Program, and a **Developer ID Application** certificate in the keychain
   (developer.apple.com, Certificates; Xcode can make it: Settings, Accounts, Manage Certificates).
2. The notarization credentials, saved in the keychain:
   ```sh
   nidium notary-setup --profile notary --apple-id you@example.com --team-id ABCDE12345
   ```
   The password it asks for is an app-specific password (account.apple.com, Sign-In and Security). In a CI, use an
   App Store Connect API key instead: `--key AuthKey.p8 --key-id <id> --issuer <uuid>`, or the environment
   (`NIDIUM_NOTARY_KEY`, `NIDIUM_NOTARY_KEY_ID`, `NIDIUM_NOTARY_ISSUER`, or `NIDIUM_NOTARY_PROFILE` for a saved
   profile).

`nidium doctor` lists what is missing. Then:

```sh
nidium publish ./notes --keychain-profile notary
```

It signs with the Developer ID in the keychain (use `--identity` to pick one when there are several). It refuses an
identifier that starts with `com.example`, as `nidium init` writes: choose yours before anyone has the application.
Publishing again replaces the previous application and image.

`publish` builds and signs the application, makes `build/Notes-1.2.0.dmg` and signs it, sends the image to Apple,
waits for the answer (a few minutes), staples the ticket to the image and to the application, and verifies them.
Distribute the image: it contains the application and a link to `/Applications`.

You can also run the steps one by one: `build --sign`, `dmg --identity`, `notarize`, `verify`. When Apple refuses
the application, `notarize` prints Apple's log, which gives the reason.

## What it is

`<Name>.app` is a copy of `Nidium.app`: the engine, with the application in `Contents/Resources/app`, opened at
launch (`NidiumApplication` in its `Info.plist`). Its executable, icon and menus are its own. It opens no other
application, and doesn't have nidium's console or refresh. Its JavaScript runs with the JIT (the hardened runtime
allows it, `com.apple.security.cs.allow-jit`).

It runs on Macs with Apple Silicon and macOS 11 or later: nidium isn't built for Intel Macs. It isn't for the Mac
App Store, which asks for the sandbox. `nidium build` needs a release of nidium. To use a build from the sources,
build it with `-DNIDIUM_EMBED=ON` (`tools/package.py frontend` makes one).
