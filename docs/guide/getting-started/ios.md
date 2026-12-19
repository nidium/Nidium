---
title: An application for iOS
---

# An application for iOS

An application of nidium runs on an iPhone or an iPad as an application of its own: its files are in its bundle,
it has its name, its identifier and its icon on the home screen, and its native code is linked into it. It's built
on a Mac, with Xcode.

- [What it needs](#what-it-needs)
- [The application](#the-application)
- [Building it](#building-it)
- [On a device](#on-a-device)
- [For the App Store](#for-the-app-store)

## What it needs

A Mac with Xcode, and what the build of nidium for iOS needs besides the one for macOS: LLVM (`brew install llvm`,
for the archives of V8) and rustup (`brew install rustup`: the configure says which toolchain to install, with the
targets of iOS). The first configure builds every library for iOS, in `build/deps-ios` (`build/deps-ios-sim` for
the simulator): it takes a while, once.

## The application

A directory with its NML and its files: the one of a project written by hand, or what
[Vite](vite.md) built (`dist/`). The NML says what the bundle is:

```xml
<application>
    <meta>
        <title>Notes</title>                          <!-- its name, under its icon -->
        <identifier>com.example.notes</identifier>    <!-- the identifier of its bundle -->
        <statusbar>dark</statusbar>                   <!-- the text of the status bar, from the start -->
    </meta>
    ...
</application>
```

What else the directory can have:

| | |
|---|---|
| `icon.png` | its icon: 1024 x 1024 pixels, without transparency. The system rounds its corners |
| `native/<name>/` | its [native modules](../native/native-modules.md), each with its `CMakeLists.txt`: linked into the application |
| `PrivacyInfo.xcprivacy` | its privacy manifest, when its native code needs more than nidium's (below) |

Every other file is put in the bundle as it is, in `app/`, and the application reads it with relative paths, as on
a desktop.

## Building it

```sh
cmake --preset ios-sim -DNIDIUM_APP=$PWD/../notes/dist     # the simulator
cmake --build --preset ios-sim
xcrun simctl install booted bin-ios-sim/nidium.app
xcrun simctl launch booted com.example.notes
```

`NIDIUM_APP` is the directory of the application, `NIDIUM_APP_NML` its NML if it isn't `index.nml`. The bundle
(`bin-ios-sim/nidium.app`, `bin-ios/nidium.app`) is the application: its identifier and its name are the ones of the
NML, and it opens it when it starts.

Without `NIDIUM_APP` the build is nidium itself, which runs the NML it's given when it's launched
(`xcrun simctl launch booted org.nidium.app /path/to/index.nml`): what to use while the application is written.

## On a device

A device runs what a team signed, with a provisioning profile that lists it: the one Xcode makes for its team
(`iOS Team Provisioning Profile: *`, in `~/Library/Developer/Xcode/UserData/Provisioning Profiles`) does for
development.

```sh
cmake --preset ios -DNIDIUM_APP=$PWD/../notes/dist \
      -DNIDIUM_IOS_TEAM=<team> -DNIDIUM_IOS_PROFILE=<profile.mobileprovision>
cmake --build --preset ios
xcrun devicectl device install app --device <device> bin-ios/nidium.app
```

`xcrun devicectl list devices` lists the devices; Developer Mode has to be on, in the settings of the device.

## For the App Store

What Apple asks of an application, the bundle has:

- **A privacy manifest** (`PrivacyInfo.xcprivacy`): nidium tracks nothing and collects nothing, and gives the
  reasons of the APIs it calls that Apple asks them for (the metadata of the files of the application, the clock
  of its timers). An application whose native code calls more of them, or collects data, puts its own in its
  directory.
- **Its encryption**: the one of TLS (HTTPS, WebSocket), which export rules exempt:
  `ITSAppUsesNonExemptEncryption` is false. An application that encrypts otherwise (in its native code) declares
  it with Apple.
- **Its icon**, from `icon.png`.
- **What it asks the user**, in `Info.plist`: the local network (`NSLocalNetworkUsageDescription`, for a socket to
  a machine of the network) and the microphone (`NSMicrophoneUsageDescription`). Their texts are generic ones of
  nidium for now.

It's signed for the App Store with a distribution certificate and an App Store profile
(`-DNIDIUM_IOS_SIGN_IDENTITY="Apple Distribution"`, `-DNIDIUM_IOS_PROFILE=<the App Store profile>`), which turns
off what only a development build has (a debugger can't attach). An `.ipa` is the bundle in a `Payload` directory,
zipped (`mkdir Payload && cp -R bin-ios/nidium.app Payload/ && zip -qr Notes.ipa Payload`), which Apple's
Transporter uploads. No application of nidium was submitted to the App Store yet.

An application that can't be opened (its NML is missing or isn't valid) shows why on the screen, instead of
ending.

What isn't on iOS: `ctypes` (link a native module instead), modules loaded as shared libraries, WebAssembly,
`window.exec()`. JavaScript runs without JIT, as iOS requires of an application that isn't a browser:
[Performance](../concepts/performance.md) says what that costs.
