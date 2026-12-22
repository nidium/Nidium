---
title: An application for iOS
---

# An application for iOS

On an iPhone or an iPad, a nidium application is a regular iOS application, with its own name, identifier and icon
on the home screen. Its files are in its bundle and its native code is linked into it. You build it on a Mac, with
Xcode.

- [What it needs](#what-it-needs)
- [The application](#the-application)
- [Building it](#building-it)
- [On a device](#on-a-device)
- [For the App Store](#for-the-app-store)

## What it needs

You need a Mac with Xcode and the tools that build nidium for macOS, plus LLVM (`brew install llvm`, for V8's
archives) and rustup (`brew install rustup`: the configure step prints which toolchain to install, with the iOS
targets). The first configure builds every library for iOS, in `build/deps-ios` (`build/deps-ios-sim` for the
simulator). It takes a while, but only once.

## The application

An application is a directory with its NML and its files, either written by hand or built by [Vite](vite.md)
(`dist/`). The NML describes the bundle:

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

The directory can also contain:

| | |
|---|---|
| `icon.png` | the icon: 1024 x 1024 pixels, without transparency. The system rounds its corners |
| `native/<name>/` | the [native modules](../native/native-modules.md) to link into the application, each with its `CMakeLists.txt` |
| `PrivacyInfo.xcprivacy` | the privacy manifest, when the native code needs more than nidium's (below) |

Every other file is put in the bundle as it is, in `app/`, and the application reads it with relative paths, as on
a desktop.

## Building it

```sh
cmake --preset ios-sim -DNIDIUM_APP=$PWD/../notes/dist     # the simulator
cmake --build --preset ios-sim
xcrun simctl install booted bin-ios-sim/nidium.app
xcrun simctl launch booted com.example.notes
```

`NIDIUM_APP` is your application's directory, and `NIDIUM_APP_NML` its NML if it isn't `index.nml`. The bundle
(`bin-ios-sim/nidium.app`, `bin-ios/nidium.app`) is your application: it takes its identifier and its name from the
NML, and opens it at launch.

Without `NIDIUM_APP`, you get nidium itself, which runs the NML you pass at launch
(`xcrun simctl launch booted org.nidium.app /path/to/index.nml`). Use it while you write the application.

## On a device

A device only runs applications signed by a team, with a provisioning profile that lists the device. For
development, you can use the profile Xcode makes for your team (`iOS Team Provisioning Profile: *`, in
`~/Library/Developer/Xcode/UserData/Provisioning Profiles`).

```sh
cmake --preset ios -DNIDIUM_APP=$PWD/../notes/dist \
      -DNIDIUM_IOS_TEAM=<team> -DNIDIUM_IOS_PROFILE=<profile.mobileprovision>
cmake --build --preset ios
xcrun devicectl device install app --device <device> bin-ios/nidium.app
```

`xcrun devicectl list devices` lists the devices. Developer Mode has to be on, in the device's settings.

## For the App Store

The bundle contains everything Apple asks for:

- **A privacy manifest** (`PrivacyInfo.xcprivacy`): nidium tracks nothing and collects nothing, and declares its
  reasons for calling the APIs that require one (the metadata of the application's files, the clock of its timers).
  If your native code calls more of these APIs, or collects data, put your own manifest in the application's
  directory.
- **Its encryption**: `ITSAppUsesNonExemptEncryption` is false, because nidium only uses encryption for TLS (HTTPS,
  WebSocket), which export rules exempt. If your application encrypts in other ways (in its native code), declare
  it to Apple.
- **Its icon**, from `icon.png`.
- **The permissions it asks for**, in `Info.plist`: the local network (`NSLocalNetworkUsageDescription`, for a
  socket to a machine on the network) and the microphone (`NSMicrophoneUsageDescription`). For now, their texts are
  nidium's own, and generic.

For the App Store, sign it with a distribution certificate and an App Store profile
(`-DNIDIUM_IOS_SIGN_IDENTITY="Apple Distribution"`, `-DNIDIUM_IOS_PROFILE=<the App Store profile>`). This turns off
the features reserved to development builds (a debugger can't attach). An `.ipa` is the bundle in a `Payload`
directory, zipped (`mkdir Payload && cp -R bin-ios/nidium.app Payload/ && zip -qr Notes.ipa Payload`), which
Apple's Transporter uploads. No nidium application has been submitted to the App Store yet.

If the application can't be opened (its NML is missing or isn't valid), it shows the reason on the screen instead
of quitting.

Not supported on iOS: `ctypes` (link a native module instead), modules loaded as shared libraries, WebAssembly,
`window.exec()`. JavaScript runs without JIT, as iOS requires of an application that isn't a browser: see
[Performance](../concepts/performance.md) for the cost.
