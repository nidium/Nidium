# Platforms: Linux, arm64 macOS

## Building on Linux

Linux (Ubuntu 26.04 arm64, clang 21): the packages are `build-essential clang lld llvm libclang-dev cmake
ninja-build python3 pkg-config git curl m4 rustc cargo libgtk-3-dev libx11-dev libxext-dev
libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev
libdecor-0-dev libfontconfig-dev libfreetype-dev libgl-dev libegl-dev libgles-dev libdrm-dev libgbm-dev
libasound2-dev libpulse-dev` (without the two of Wayland SDL has no Wayland driver), and `libffi-dev` (`ctypes`).
On the Mac the Linux build runs in the `ubuntu` machine of OrbStack (`orb -m ubuntu <command>`), on the sources
of this tree (the machine sees `/Users`), with its own build and dependency directories on its disk, and the
executables in `bin-linux/` (inside the tree: they find `src/Embed` from where they are, elsewhere nothing of the DOM runs; ignored by `.git/info/exclude`):
`. ~/nidium-build/env.sh && cmake -S $SRC -B ~/nidium-build/release -G Ninja
-DCMAKE_BUILD_TYPE=RelWithDebInfo -DNIDIUM_DEPS_DIR=$HOME/nidium-deps -DNIDIUM_BIN_DIR=$SRC/bin-linux`
(`$SRC` is this checkout, by its path on the Mac; `env.sh` puts `~/.cargo/bin` first in the `PATH` and sets `CC=clang CXX=clang++`). An edit made on the Mac
doesn't always make ninja configure again there (the times of the files through the mount): run `cmake
~/nidium-build/release` after changing a CMake file. The machine has a display since OrbStack 2.3 (Wayland and X11, windows
on the Mac; Wayland by default, `SDL_VIDEODRIVER`) and a GPU (zink on Venus: `eglinfo -B`; its Vulkan driver refuses what `NIDIUM_VULKAN` asks, 2026-12-28).
For what the CI has, llvmpipe under Xvfb: `unset WAYLAND_DISPLAY SDL_VIDEODRIVER MESA_LOADER_DRIVER_OVERRIDE; export LIBGL_ALWAYS_SOFTWARE=1
GALLIUM_DRIVER=llvmpipe`, then `xvfb-run -a -s "-screen 0 1600x1000x24" bin-linux/nidium ...`, with the OpenGL of Mesa. Its ports are
forwarded to the Mac: no suite there while one runs on the Mac. The tests server of
the Mac is `host.orb.internal` from there: give `--tests-server host.orb.internal` to the suites (and
`--tests-server-port`, `--tests-server-secure-port` when it doesn't listen on 8888 and 8443), their default
is 127.0.0.1. Expected (2026-12-25): the 239 server tests, 547 of the 558 frontend ones
(`ROADMAP.md` has the others), and `tests/dom/run.sh` with `NIDIUM=bin-linux/nidium`: the same counts as on macOS for
`wpt`, `interact`, `styles` and the targets (`react-todo` and `vue-sfc` are built on the Mac, the machine has no node), 701 of 704 for `display` (2026-12-28: fonts, a pixel of rounding, and the pointer of Xvfb, which is over the window before the first event; a build of the day before stopped at 293, a video test timing out). On Linux the cache (`private://`) is `$XDG_CACHE_HOME/nidium/`.

## The Linux of a release

The Linux of a release has to run on other distributions than the one that built it (2026-12-18). What
nidium is made of is in the executable, the C++ library included (`-static-libstdc++ -static-libgcc`,
and `--as-needed`: `nidium_executable_exports()`), and libpng, libjpeg-turbo and libwebp, which nidium
builds for Skia (`libjpeg.so.8` only exists on Debian and Ubuntu). It asks the system for libc, libm,
GTK 3 with GLib, fontconfig, FreeType and libGL (nidium's own OpenGL calls and the GLX of Skia), and
loads the rest when it's needed: X11, Wayland and libdecor (SDL), PulseAudio or ALSA (cubeb), ICU for
the line breaks (any version; without it a message and no window, `Paragraph.cpp`), libnotify at the
first notification (`Interface/linux/System.cpp`). `readelf -d bin/nidium | grep NEEDED` is the check
after adding a dependency: a library that isn't everywhere is built in or loaded, never linked.

An executable needs the glibc it was built with or a later one (`objdump -T bin/nidium | grep -o
"GLIBC_[0-9.]*" | sort -V | tail -1`): a release is built in a container of Ubuntu 22.04 (glibc 2.35),
where `tools/ci/linux-env.sh` installs the compilers that distribution doesn't have (clang 21 from
apt.llvm.org, rustup, cmake from pip; the C++ headers are the ones of GCC 12). Nothing of nidium may
call what glibc got after 2.35 (`strlcpy()` is 2.38: the build there fails). `tools/ci/linux-distro-test.sh
NIDIUM TESTS` runs an executable in the container of another distribution (`docker run --rm -v ...
debian:12 sh .../linux-distro-test.sh ...`): passed on Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13,
Fedora 45, openSUSE Tumbleweed, Arch and AlmaLinux 10 (Xwayland in a headless mutter: RHEL 10 has no Xvfb).
AlmaLinux 9 (glibc 2.34) doesn't run it (`ROADMAP.md`). The job of the CI was replayed step by step in
such a container, x86_64 and emulated: 65.0 MB stripped, a `.run` of 25.4 MB.

## x86_64

x86_64 (2026-12-18) was built and run in a container of OrbStack, emulated (`docker run --platform
linux/amd64 ubuntu:26.04`, the sources mounted read only, the build and the dependencies in a volume; `nasm`
is needed for FFmpeg): 20 minutes for everything on 18 cores. What is the
container's and not nidium's: GNU tar extracts nothing under the emulation (`openat2` isn't there:
`libarchive-tools`, and `bsdtar` as `tar` first in the `PATH`); the tests run as root, where
`process.setOwner(1000, 1000)` of `Process/process.js` really changes the user, so every test after it that
writes a file fails (errno 13: 1 of the server ones, 9 of the frontend ones); no sound server (19 tests of
`AV`); `gdb` can't trace an emulated process (a `SIGSEGV` handler in a library given to `LD_PRELOAD`, with
`backtrace_symbols_fd()`, then `llvm-symbolizer`, is what found the crash below). With that: the 189 server
tests, `tests/dom/run.sh interact`, and the frontend tests as on arm64.

## What is specific to Linux

What is specific to Linux (`src/Interface/linux`, `src/Frontend/app/linux`):

- Nothing calls X11 or GLX directly: the window, the events and the cursors are the ones of SDL, and Skia gets
  the OpenGL functions from `SDL_GL_GetProcAddress()` (`SDLUIInterface::getGLProcAddress()`, which
  `GLContext::createInterface()` asks), so the same executable
  runs with X11 (GLX) and Wayland (EGL). The names of EGL Skia asks for (`eglQueryString`) are only
  looked up when the context is one of EGL (`SDL_EGL_GetCurrentDisplay()`): GLX makes a function that does
  nothing for any name it's asked, whose result is what a register had (null on arm64, a pointer Skia read
  on x86_64: every start crashed there). SDL is asked for X11 first, then Wayland (`SDL_HINT_VIDEO_DRIVER`
  in `SDLUIInterface::createWindow()`): X11 is what the tests run with, `SDL_VIDEODRIVER=wayland` forces the
  other (checked in a headless weston only). The window has one pixel per point (no
  `SDL_WINDOW_HIGH_PIXEL_DENSITY` and a pixel ratio of 1): a compositor that scales enlarges it.
- GTK (dialogs, the console window) is initialized with `gtk_init_check()` after the window exists; without a
  display for it `InitSystemUI()` returns false and an alert is written to stderr. `System::alert()` asks
  for it only when a window may be shown: it answers `HidesWindow()` before `InitSystemUI()` since 2026-12-30, so
  a run with `NIDIUM_HIDDEN_WINDOW=1` opens no display for a dialog nobody could answer (it did until then, which
  a marker in `InitSystemUI()` showed, as neither strace nor a quieter sign of it was at hand). The message is on
  stderr before either check, so what a run with no window has to say is said whatever happens.
- `InitSystemUI()` and `SystemUIReady()` are free functions of `Interface/linux/System.h` over two statics of
  `System.cpp`, as `ToWide()` and `PathOf()` are on Windows, since 2026-12-31. They were `System::initSystemUI()`
  and `System::systemUIReady()` over two members until then, which put the toolkit of the desktop inside the class
  that answers for the operating system and left `X11UIInterface` casting `SystemInterface::_interface` down to the
  `System` of the platform to reach them -- the last two of the five such casts in the tree (issue 33). Nothing of
  the state was ever per-instance: `gtk_init_check()` opens the library once for the process, and there is one
  `System`, made before `main()` (`Frontend/app/linux/main.cpp:29`). `-fno-rtti` is PUBLIC
  (`src/CMakeLists.txt:204`), so a `dynamic_cast` was never the alternative.
- The dialogs that ask for a file answer with nothing when the window is hidden, decided in
  `JS_openFileDialog()` and `JS_openDirDialog()` (`AnswerWithNothing()`) rather than per platform,
  as `JS_saveFileDialog()` has always done. Until 2026-12-30 they opened: the panel of macOS and
  of Windows hangs off a window that is never on screen, and GTK waits in `gtk_dialog_run()` for
  somebody to close it, so a test or a CI job put a modal dialog on the desktop of whoever was
  there and stopped. A marker before `gtk_file_chooser_dialog_new()` showed it printing three
  times in one hidden run, which is how it was seen without opening one. What the callback is
  called from is settled since 2026-12-31 -- the next turn of the loop, on every system and for
  the three dialogs ([interface.md](interface.md)).
- What the open dialog answered with was wrong in three ways until 2026-12-31, all of them read
  rather than hit. On Linux it could answer nothing at all: the array of paths was allocated with
  `malloc(sizeof(char *) * len)` and a null came back to `return;`, past both `cb()` and
  `gtk_widget_destroy()` -- the callback of JS is never called and the dialog stays on screen with
  nobody to close it. `len` is zero for an ACCEPT with no selection, and `malloc(0)` is allowed to
  answer null, so it isn't only a machine out of memory. The list is now only allocated for a
  file, a `strdup()` that fails leaves one out instead of giving null to
  `JSFile::GenerateJSObject()`, and the dialog goes whatever happened. On macOS the paths handed
  to the callback were `[[url relativePath] UTF8String]`: the buffer belongs to an autoreleased
  string, and `-relativePath` is the path of a URL that has a base and nil for one that hasn't,
  where `-path` is what a panel answers about. It builds `std::string`s of its own now, as
  Windows does, and its `malloc()` -- `sizeof(char **)`, and never checked -- is gone with them.
  In the binding, `JS_openFileDialog()` counted the bytes of the list of types in 32 bits:
  `new Array(4294967295)` made `len + 1` zero, so `malloc()` gave back a few bytes and the
  terminating NULL was written outside them. It is a `size_t` now, and the loops that walk the
  array are `uint32_t` rather than `int`. The TODO above it about leaking on a cancel went too:
  every platform calls the callback exactly once, which is what frees what waits.
- Linux reads what the caller asks of the open dialog since 2026-12-31. The three
  `kOpenFile_` flags were counted nowhere in `X11UIInterface.cpp` (macOS reads all three, Windows
  all three): the chooser was always `GTK_FILE_CHOOSER_ACTION_OPEN` with
  `gtk_file_chooser_set_select_multiple(..., TRUE)` hard-coded, so `window.openDirDialog()` put up
  an *Open File* chooser and answered with files, and a caller that asked for one file could pick
  several. It is `GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER` now when the caller wants directories and
  not files -- the rule Windows derives `FOS_PICKFOLDERS` by -- with the filter of extensions left
  off, since none says anything about a directory, and multiple selection follows its flag. A
  chooser of GTK does files or directories, not both at once, where `NSOpenPanel` takes
  `setCanChooseFiles:` and `setCanChooseDirectories:` apart; nothing in the tree asks for both.
- `main()` sets the locale of the user but keeps `LC_NUMERIC` to "C", and GTK is told not to set it
  (`gtk_disable_setlocale()`): with a decimal comma (fr_FR, de_DE...) `strtod()` and `printf()` would read
  and write "0,5", and no `rgba()` color nor length would parse. nidium-server does the same since 2026-12-30
  (`src/Server/app/main.cpp`). What the language of the user is doesn't come from here: see below.
- `System::openURLInBrowser()`, what `window.openURL()` calls, hands the URL to the program the desktop has
  registered for it, through `gtk_show_uri_on_window()` -- GIO, and no `xdg-open`, which none of the nine
  distributions of `tools/ci/linux-distro-test.sh` installs. GTK is already linked, so nothing of what the
  executable needs changes (`readelf -d`), and the URL is an argument and never a line for a shell. Which URL
  is passed on is `SystemInterface::OpensInBrowser()`, one check for the four platforms since 2026-12-30
  (beside `HidesWindow()`, and hand-rolled rather than `strncasecmp()`, which on Windows arrives with
  `windows.h` behind it): `http:`, `https:` and `mailto:`, the case of the scheme ignored, because another
  scheme could name a program for the desktop to run and the URL comes from an application. Windows and Linux
  each had a copy of it and macOS and iOS had none. macOS read the URL as ASCII
  (`NSASCIIStringEncoding`) until the same day and handed what it got to `[NSURL URLWithString:]`
  without looking: a URL outside ASCII gave nil there, and nil raises `NSInvalidArgumentException`,
  which nothing catches. It is `@(url)` now -- UTF-8, which is what a string of JS is encoded to
  (`JSAutoByteString`), which encodes with `kReplaceInvalidUtf8`, so what an application sends
  is always valid and the nil is for a C++ caller rather than for anything JS can say. Nothing
  catches that exception: nidium runs its own loop, not `[NSApp run]`, so it reaches
  `objc_terminate`. iOS asked `@()` and checked the URL it got back but not the string in
  between, which is the step that raises; it has both since the same day, though nothing can
  reach it there either.
  The two others of the same family went the same day. `CocoaUIInterface::openFileDialog()`
  built the extensions of its dialog with `NSASCIIStringEncoding`, so `window.openFileDialog(["ü"],
  cb)` -- one line of an application -- gave nil to `addObject:`, which raises; it reads UTF-8 now,
  as `saveFileDialog()` beside it always did. Neither panel is given an empty list any more either:
  "If you specify an empty array for this parameter, the Save panel raises an exception" says the
  documentation of `allowedFileTypes`, and `window.openFileDialog([], cb)` arrives exactly there,
  since an empty array of JS isn't null and `JS_openFileDialog()` then hands over a list holding
  one NULL. Windows has guarded that since before (`WindowsUIInterface.cpp:895`), and Linux
  since the next day: it added a `GtkFileFilter` carrying no pattern at all, and a filter with
  none lets no file through, so the dialog showed an empty directory and nothing could be
  chosen. The filter now reaches the chooser only once it has a pattern, and is dropped
  otherwise -- `gtk_file_filter_new()` answers a floating reference (`GtkFileFilter` derives
  from `GInitiallyUnowned`, asked of the GTK of this machine rather than remembered), so
  nothing taking it means `g_object_ref_sink()` and then `g_object_unref()`. What the dialog
  shows is all that changes, so nothing of it is in a test: it was read, compiled and reasoned
  about, no more. `UIConsole.mm` read what a process writes as ASCII, so a
  line with one character outside it became nil and was dropped, and it leaked the string besides;
  it reads UTF-8 now, falls back to Latin-1 for a read that ends in the middle of a character (the
  whole of that chunk is then mojibake rather than lost -- carrying the tail over to the next
  notification is what would be exact), and releases it. Nothing of that runs today: the observer
  is registered only by `attachToStdout()`, and both of its calls are commented out
  (`UIConsole.mm:165`, `Frontend/app/osx/AppDelegate.mm:180`). Linux had no body for it at all until
  2026-12-30 -- the empty one of `SystemInterface` answered, so `window.openURL()` did nothing and said nothing.
  A desktop with nothing registered for the URL is logged now, rather than passing in silence. Checked with a
  program of its own put in an `XDG_DATA_HOME` of a test, which was given the URL unchanged, with `;` in it and
  all: a scheme that isn't one of the three never reached it.
- `System::execute()`, what `window.exec()` runs, keeps its output in `m_Output`, a member of the `System` of the
  platform like the one of Windows: it returns `m_Output.c_str()`, good until the next call, and `JSWindow::JS_exec`
  copies it into a JS string at once. It returned the `c_str()` of a `std::string` it had allocated until
  2026-12-29, which nobody could free, as the caller only ever got a pointer inside it: a leak of the string and
  its buffer at each call, and of the string alone when `popen()` failed. macOS gives the `UTF8String` of an
  autoreleased `NSString`, which is what the FIXME meant by the implementations being different. It reads with
  `while (fgets(...) != nullptr)` since 2026-12-30: it looped `while (!feof(fp))` with the `fgets()` inside, and
  `feof()` only answers true at the end of the file, so a read that failed for any other reason (a signal between
  `popen()` and the first byte, `EINTR`) left nothing to end the loop -- it spun at full CPU, appending nothing,
  for as long as the application lived. Nothing in the tests reaches that: `window.exec()` has no test of its own
  (`tests/testrunner.js:291` runs skdiff through it, which is the happy path), and a read that fails rather than
  ending cannot be asked for from JS, so the fix is the shape of the loop, not something a test can show.
- `System::getEmbedDirectory()` can answer null on Linux, and whoever reads it has to take that: the `System` of the
  platform builds `m_EmbedPath` in its constructor from `readlink("/proc/self/exe")`, and leaves the null it was
  given when that says nothing. Since 2026-12-29 an allocation that fails leaves it null too, rather than being
  written through (`snprintf()` into a null pointer, checked with a failing `malloc()`: it crashed). Windows keeps
  the same thing in a `std::string` and has none of this. Its destructor frees the buffer since 2026-12-29; until
  then nothing did, which LeakSanitizer never showed, as the `System` is made once and outlives everything, so the
  buffer it still points to is reachable rather than lost -- counting the allocations against the frees shows it.
- **The language of the user** is `Core::System::GetLanguage()` since 2026-12-30, a `std::string` of a BCP 47 tag
  that both products link (`core_sources`); `SystemInterface` had a `getLanguage()` with a body on each of the four
  platforms until then, and `__nidium__.language` was its only caller anywhere (`JSWindow::RegisterObject`), which
  is what issue 33 was about. Of the environment on a system of POSIX (`LC_ALL`, `LC_MESSAGES`, `LANG`, in that
  order) and no longer of `setlocale(LC_MESSAGES, NULL)`: `setlocale()` answers "C" for a locale whose data the
  system hasn't got installed, so a desktop asking for `fr_FR.UTF-8` where only `en_US` is generated read "en-US",
  while ICU answered "fr-FR" to `Intl` in the same process -- the two agree now. nidium-server never called
  `setlocale()` at all, so moving the old body as it was would have answered "en-US" there for everybody. Apple
  asks `CFLocaleCopyPreferredLanguages()` (an application started from the Finder has no `LANG`; CoreFoundation is
  linked into both products for it, iOS included) and Windows `GetUserPreferredUILanguages()`. "en-US" is what
  every platform answers when the system names none, "C" and "POSIX" included. `tests/gunittest/system.cpp` has
  the environment it reads, platform by platform.
- `cwd()` and the two of the virtual keyboard left `SystemInterface` on 2026-12-30: `cwd()` was implemented by the
  four platforms and called by none (what JS reads comes from `Core::System` through `node:process`), and the
  keyboard had no body anywhere. `MAXPATHLEN` went with it, but `<sys/param.h>` stays in `linux/System.cpp`: it is
  what `PATH_MAX`, which `getEmbedDirectory()` uses, arrives through.

## iOS

The application of iOS (December 2026: runs in the simulator and on an iPhone 18 Pro Max with iOS 27.2) is a scene of UIKit with
one view, `NidiumView` (`src/Interface/ios`, `src/Frontend/app/ios/main.mm`), whose layer is the host of the one
`MetalContext` draws in: no SDL. How it's built is in "iOS" in [build.md](build.md).

- **The loop.** UIKit owns the main thread, so `APE_loop_run()` isn't called: `UIKitUIInterface::runLoop()` makes
  the kqueue of libapenetwork a source of the run loop of the main thread (a `CFFileDescriptor`, enabled again
  after each turn) and its next timer a `CFRunLoopTimer`, both calling `APE_loop_step(ape, 0)`, and returns. What UIKit calls
  outside of that step (a frame, the keyboard) is a `UIKitTurn`, which brings the timer forward when it made one that is due
  sooner: a `setTimeout()` of 5 ms made in a frame was 14 to 16 ms late, 0.5 ms since (2026-12-26, in the simulator). A
  `CADisplayLink` on the same run loop runs the frame itself (`UIInterface::displayRefresh()`: no wake up of the
  loop, which the display link of macOS needs from its own thread; `targetTimestamp` is the clock of
  `Utils::GetTick()`), up to 120 Hz (`CADisableMinimumFrameDurationOnPhone`). Neither runs inside the other (a run
  loop that runs inside a turn, an alert: `m_Busy`). The `HandleEvents` timer stays, for when the link doesn't tick.
  At rest the link stops (2026-12-18): after 10 ticks in a row that drew nothing (80 ms, 30 until 2026-12-24),
  with no event waiting, no keyboard that moves and nothing `TouchScroll` goes on with, it's paused
  (`m_DisplayIdle`). What may need a frame wakes it (`wakeDisplay()`): an event of the system
  (`queueEvent()`), a turn of the loop where JS ran or a message was handled (`stepLoop()`, the counts
  `Context::needsFrame()` uses), the keyboard that starts to move. While it's paused `HandleEvents` ticks every
  500 ms, for native code that would need a frame otherwise. Measured in the simulator, 10 s at rest: a
  document that draws nothing 0.02 s of processor (0.06 s with the link always on); `dom-showcase`, which
  draws twice a second, 0.10 s (0.11 s). A timer that changes the document is shown at once.
- **Events.** What the view gets (touches, the keys of a keyboard, its size) waits in a queue and is given to
  `UIInterface` at the next tick (`pollEvents()`), as the events of SDL are elsewhere. The first finger is also a
  mouse, as SDL makes one: it moves, then presses, before the finger is told (`TouchScroll::passes()` relies on
  that order); the others are fingers only. What a finger that scrolled throws goes on as UIKit makes it go on: a `UIScrollView`
that shows nothing, whose pan recognizer is on the view (it never takes a touch from nidium), decelerates with
the velocity it measured, and what it moves by then is the momentum (`TouchScroll::setSystemMomentum()`,
`UIInterface::fingerMomentum()`); whether the finger scrolls or drags, and the scroll while it's down, stay
nidium's, since only the frame knows what scrolls under it. Tried by hand on the iPhone (2026-12-18): it feels as
the lists of the system. A key is its `UIKey`: the letters and digits are the ones the layout
  types, the rest its usage of USB (`HIDToDOM()`), and what it types is `textInput()` when no shortcut is held.
  A finger that comes down on what still moves only stops it, as in the lists of the system (2026-12-18): the
  scroll view stops by itself when the finger comes down and may say its momentum ended before the touch
  is queued, so `NidiumView` decides it (coasting, decelerating, or ended less than 150 ms ago) and tells
  `TouchScroll` before the press (`fingerCaught()`): the press presses nothing, the finger can still drag.
- **The keyboard** (2026-12-18). While a field has the focus (`startTextInput()`), the first responder is
  `NidiumTextInput`: a view of its own over the caret (`setTextInputArea()`), which draws nothing and takes no
  touch, and is a `UITextInput`, so the keyboard of the screen comes, made for the field (`TextInputOptions`
  to the traits). Its questions are synchronous: it answers from a copy of the field (text, selection, what is
  composed), which the DOM gives again whenever it differs (`window.setTextInputState()`, from
  `editing.syncTextInput()`: when the field is drawn, and after each thing the system did, which the field
  may have refused). What the system does changes the copy at once, then goes to the application as on the
  other platforms: `insertText` is `textInput()` (its "\n" is the Return key), `deleteBackward` the Backspace
  key, `setMarkedText` and `unmarkText` are `textEditing()` (`editing.compose()`), and a correction or a
  prediction (`replaceRange`) and the caret moved on the keyboard (`setSelectedTextRange`) are `textSelect()`
  (`_ontextselect`, `editing.selectRange()`) then the text. Only the caret has a place: every rectangle
  asked for is the view's.
  The keys of a keyboard (`NidiumKeys`, for the view and the field): their keydown and keyup go to nidium;
  in a field, what types (and every key while something is composed) also goes to `super`. It has to reach
  no responder: the view is the next one, and lets what the field passed on go by. Only then does the system
  compose it (dead keys, input methods), capitalize and correct it, and give it back as `insertText`. The
  other keys (arrows, Backspace, Return, Tab, shortcuts) are the field's own (`editing.keydown()`), and a key
  held repeats (0.5 s, then 30 times a second: UIKit repeats nothing a view takes). Seen in the simulator
  (its keyboard of the screen, and the Mac's): typing, a suggestion that replaces the word, the capitals of
  a field, Backspace, the arrows, Tab, Return in a `<textarea>`, a tap elsewhere ends it. Where a keyboard is
  attached the one of the screen is minimized, as in any application.
  The caret, the selection, its handles, the magnifier and the menu are UIKit's (`UITextInteraction`,
  2026-12-18): the DOM gives the canvas of the field, its `Paragraph` and where the text is in it
  (`window.setTextInputLayout()`, at each paint of the field), and doesn't draw its own caret and selection
  then (`field.system`). A password too (2026-12-19): its paragraph has a dot for each UTF-16 unit, so its
  offsets are the ones of the text, and `secureTextEntry` keeps the menu from copying. The caret has
  `caret-color` (the DOM gives it as `0xRRGGBBAA`, the tint of `NidiumTextInput`, which UIKit draws the caret,
  the selection and the handles with; `auto` is the system's). Up and down (`positionFromPosition:inDirection:`,
  the arrows of a keyboard) go to the same place on the line above or below in the paragraph
  (`position:lines:`, `Paragraph::offsetAt()`), the start of the text above the first line, its end under the
  last one. Dead keys of a keyboard weren't tried: the Device Hub of Xcode doesn't pass keys sent to it in
  the background. `NidiumTextInput` then covers the field (the place of its
  canvas, read at each frame: the page may scroll) and answers the geometry from the paragraph, natively
  (`caretRectForPosition`, `selectionRectsForRange`, `closestPositionToPoint`: `Paragraph::offsetAt()`).
  The menu's commands are the keys of the field (`copy:` is ⌘C...); `paste:` reads the pasteboard at once
  (`setPasted`: later the system would ask). Its touches go to the application too (scrolling a
  `<textarea>`), but a press in the field already typed in is left to UIKit's gestures (`display.js`: it
  would put the caret under the finger, on a handle). Pitfalls seen: `UITextInteraction` brings its own
  `UITextSelectionDisplayInteraction`, which it only activates after one of its gestures: it's activated
  when the field is typed in (a second one drew everything twice); its caret only blinks when it's told
  (`cursorView.blinking`); the layer `MetalContext` draws in has to be under the subviews (`AddLayer()`),
  or it covers what UIKit draws; the view has to take touches all the time, or UIKit takes the first
  responder from it and the keyboard goes between two fields; and while what the system did is on its way
  to the application (`queueTextEvent()`), what the application says of the field is older than the copy
  and isn't taken: each step of a handle that is dragged came back over the next one.
  While the keyboard of the screen is there, the window is what it doesn't cover, as on Android and in Flutter
  (not as in Safari, whose page stays and is panned): `NidiumView` takes its end frame
  (`UIKeyboardWillChangeFrameNotification`; a keyboard that floats on an iPad covers nothing) from the height
  it gives (`tellSize`) and from the bottom of the safe area. Once laid out in that size, `display.js` scrolls
  the field that has the focus into view, in the boxes that scroll around it then in the window
  (`showFocus()`, also when the focus comes to a field). Seen on the iPhone: the field of a chat at the bottom
  of a flex column is right above the keyboard, a field hidden in a list that scrolls comes into view.
  The height follows the keyboard at each frame (`window.keyboardResize`, `"animated"` by default; `"once"`
  changes it when the keyboard starts to move): the notification comes inside the animation of the
  keyboard, so a view that draws nothing (`m_KeyboardTracker`), moved there, is animated by it, with its
  curve (7, which isn't public: an animation of our own with it, through the options of
  `animateWithDuration`, has another easing, which could be seen) and its timing; at each tick of the
  display link, before the frame, `keyboardStep` reads where its presentation layer is and gives that
  size. What is read at a tick is on the screen a frame or two later: the animations of the tracker begin
  two frames earlier (`beginTime`), or the window is behind the keyboard and ends after it. If the
  notification isn't inside an animation, the old API (`setAnimationCurve:`, which takes curve 7) does the
  same. Pitfalls seen on the iPhone (2026-12-18): a view created then isn't animated, so the tracker is made
  with the view; the first frame may still have the old place, which is skipped (outside the way from
  where to where). Measured: one size per frame at 120 Hz, 0.38 s each way.
- **The window** is the view: `hasFixedSize()`, its size is the bounds of the view, and a rotation is a resize
  (`layoutSubviews`). Its safe area (what the status bar, the island and the indicator of home cover) is
  `env(safe-area-inset-*)` (`safeAreaInsetsDidChange`, `UIInterface::setSafeArea()`): seen right on the iPhone.
  A script, with or without the DOM, reads it in `window.safeAreaInsets` and is told by `safeareachange`
  (`JSWindow::safeAreaChanged()`, which `setSafeArea()` calls; `dom/window.js` fires it as a DOM event). The scale of the screen is the pixel ratio
  (`SystemInterface::setBackingStorePixelRatio()`, on the base since 2026-12-31; given before the application
  runs) and the `contentsScale` of the layer.
- **The size of an application.** `<orientation>landscape</orientation>` (or `portrait`) is the only way the
  window turns (the controller's `supportedInterfaceOrientations`, and a request to the scene when it starts).
  An application that needs more than the screen (`<minsize>`) gets it, scaled down to fit:
  `NidiumContainer`, the view of the controller, has `NidiumView` scaled by a transform, so touches, the
  keyboard and the text field are in the points of the window without anything else to do; the layer has
  the pixels of the screen (`contentsScale` times the scale), and so has the pixel ratio nidium is given,
  decided in `createWindow()` for the size the screen has in the orientation asked for. onde-rpi-vue
  (`<minsize>1180x620</minsize>`) is 1347 x 620 points on an iPhone 18 Pro Max on its side, scaled by 0.71.
  The pixel ratio isn't changed afterwards (nothing in nidium follows a change of it: canvases read it once):
  an application that turns gets the larger of the scales of its two orientations (2026-12-19), so it's sharp
  in both, the other one drawing more pixels than the screen shows.
- **The bars of the system** (2026-12-19): `window.statusBarText` (`"auto"`, `"dark"`, `"light"`: the color of the
  text), `statusBarHidden`, `homeIndicatorHidden` and `edgeGesturesDeferred` are `UIInterface::SystemBars`; the
  NML's `<statusbar>` gives the first ones. `UIKitUIInterface::setSystemBars()` asks the controller of the window
  to read them again (`setNeedsStatusBarAppearanceUpdate`, faded), whose `preferredStatusBarStyle`,
  `prefersStatusBarHidden`, `prefersHomeIndicatorAutoHidden` and `preferredScreenEdgesDeferringSystemGestures`
  answer from them. Seen in the simulator: the light text over a dark application, the bar hidden. On a
  desktop they're kept and do nothing.
- **Haptics** (2026-12-19): `window.haptic()` (`UIInterface::haptic()`, `hapticPattern()`) plays the feedback
  generators of UIKit (`UIImpactFeedbackGenerator` by style with its intensity, `UINotificationFeedbackGenerator`,
  `UISelectionFeedbackGenerator`; made the first time and prepared again after each, so the next one is on time)
  or a pattern of Core Haptics (`CHHapticEngine`, made the first time and started again before each pattern, its
  `resetHandler` starting it after the system stopped it). `navigator.vibrate()` of the DOM is a pattern of it.
  The simulator plays nothing (the generators answer, the engine says the hardware has no haptics). Elsewhere
  `false`: the trackpads of Macs have haptics too (`NSHapticFeedbackManager`), not given.
- **Where the keyboard is** (2026-12-19): `keyboardWillChange` also gives the part of the view the keyboard will
  cover, in points of the window, and its duration (`UIInterface::setKeyboardRect()`: `window.keyboardRect`, the
  `keyboardchange` event, an `Event` with `duration` in a document). `keyboardResize = "none"` keeps the size of
  the window: the keyboard covers the application, which moves what it needs.
- **Arguments** reach `process.argv` (`devicectl device process launch ... org.nidium.dev app/index.nml
  --an=option`). **TLS**: the certificates of servers are checked by the system (2026-12-19, as on macOS: see
  "TLS" in [network.md](network.md)), with the authorities the user added; nothing is put in the bundle.
- **A real application without JIT** (2026-12-18): onde-rpi-vue (Vue, Pinia, its pages of lists and its
  desk, MilkDrop on WebGPU) on an iPhone 18 Pro Max, with the library kept by onde-vue on the Mac (its
  player, librespot through ctypes, can't be there: nothing plays). Its probe (`--probe`, a benchmark added
  for this) measured: a page is shown 10 to 155 ms after it's asked for (a record or a playlist about 130),
  then 118 to 120 frames a second; a fling through the 28,600 points of the tracks that were kept, 40
  points a frame, at 114 to 120 frames a second (3 frames over 12.5 ms out of 229, the slowest 59 ms, as
  rows come); MilkDrop running (its equations in JS at each frame) 111 to 120 frames a second, the heaviest
  preset found without JIT on the Mac included. On the Mac (M-series, the same benchmark) with its JIT the
  pages take 11 to 68 ms, without it (the interpreter alone, slower than the baseline interpreter of iOS)
  9 to 107 ms; the lists and MilkDrop are at 120 frames a second in the three cases. What the phone spends is
  in the first layout of a page (Vue renders it whole), not in its frames.
- **The lifecycle.** The engine belongs to the application (`main.mm`), a scene lends it its view: a scene the
  system discards and connects again gives a new view, where `MetalContext::setHost()` moves the layer. In the
  background (`sceneDidEnterBackground`) the display link stops and `m_Suspended` keeps
  the `HandleEvents` timer from running frames: the GPU can't be used there. Measured in the simulator: 0% of the
  processor there, and the window drawn again when the application comes back. A memory warning runs the GC and
  empties the caches of Skia (its textures, its glyphs).
- **The rest** of `UIInterface`: the clipboard is `UIPasteboard`, `quitApplication()` ends the process (only
  tests ask for it), alerts are logged. The cache is `Library/Caches/nidium`, the user directory `Documents`.
- **The file dialogs** are `UIDocumentPickerViewController`, since 2026-12-31; they answered with nothing until
  then (`/* TODO: UIDocumentPickerViewController */`), and `saveFileDialog()` wasn't even overridden -- the
  default of `UIInterface` answered "no path", which an application can't tell from a user who cancelled. That
  default is gone: the virtual is pure, as `openFileDialog()` always was.
  A file is asked for with `UIDocumentPickerModeImport` (`asCopy:YES`), so the system puts a copy in the
  application's own temporary directory and the path needs no security scope to be read or written -- which is
  what the path of the other three platforms promises. A directory can't be copied, so it is taken as it is
  (`UIDocumentPickerModeOpen`) and `startAccessingSecurityScopedResource` is called and never stopped: the
  application is given a path and reads it whenever it likes.
  iOS has no panel that asks where to save, so `saveFileDialog()` asks for the directory and puts
  `options.name` in it (`Untitled` when there is none), with `WithExtension()` as Windows does. Nothing asks
  about a file that is already there: a picker of a directory doesn't list what is in it, so there is nothing to
  ask about before the application writes, and the other platforms ask because their panel knows the name.
  The extensions become `UTType`s (`UniformTypeIdentifiers`, linked for this, iOS 14), and an older system is
  offered `public.item` instead -- `CMAKE_OSX_DEPLOYMENT_TARGET` is one variable for macOS 11 and iOS 11, which
  nobody has split. The delegate keeps itself while the picker is up (the file has no ARC, and `-delegate` is
  weak) and answers exactly once: a sheet swiped away calls no delegate of the picker, only
  `presentationControllerDidDismiss:`, so it listens to both.
  None of this was compiled or run: there is no Mac on this machine (2026-12-31).
- **The application run** is the NML given as the first argument (relative to `Documents` if it isn't absolute
  nor a URL), else `embed://default.nml`. In the simulator a path of the Mac can be given: `xcrun simctl install <device> bin-ios-sim/nidium.app`, then
  `SIMCTL_CHILD_NIDIUM_MUTE=1 xcrun simctl launch <device> org.nidium.app ~/dev/nidium-demo/demos/dom-showcase/index.nml`
  (`SIMCTL_CHILD_` passes a variable to the application). `xcrun simctl io <device> screenshot out.png` reads the
  screen. Nothing simulates a touch from a script (no `idb` installed): the touches weren't tried yet.
- What was seen running, 2026-12-18, iOS 27.2 simulator (iPhone 18 Pro) on macmax: `default.nml` (its animation)
  and `dom-showcase` (rich text, emoji, the system font, idle at 2 frames a second): Metal, IOSurfaces given to
  the layer as its contents (which isn't documented on iOS, and works), and the engine without JIT.
- **On a device**: configure with a team and a profile that lists the device (`NIDIUM_IOS_TEAM`,
  `NIDIUM_IOS_PROFILE`, `NIDIUM_IOS_SIGN_IDENTITY`, and a development identifier, `NIDIUM_IOS_BUNDLE_ID`): the
  build copies the profile in the bundle and signs it with the entitlements it allows. The wildcard profile of
  the team (`iOS Team Provisioning Profile: *`) does for a development identifier: Xcode makes it list a new
  device when a project of that team is built for it with `-allowProvisioningUpdates`. Then
  `xcrun devicectl device install app --device <udid> bin-ios/nidium.app`, an application copied in its
  container (`xcrun devicectl device copy to --device <udid> --domain-type appDataContainer --domain-identifier
  <identifier> --source <dir> --destination Documents/<dir>`), and
  `xcrun devicectl device process launch --device <udid> --environment-variables '{"NIDIUM_MUTE":"1"}'
  <identifier> <dir>/index.nml` (`--console` for its output, `capture screenshot` for its screen, `copy from
  --domain-type systemCrashLogs` for its crashes). Used with `org.nidium.dev` on 2026-12-18.
- What only a device found: it refuses a stack whose size isn't a multiple of its pages, of 16 KB, which the
  simulator takes (the helper threads of SpiderMonkey asked for 2 MB minus 8 KB); and it refuses to reserve a
  large range of addresses to an application without the entitlement of extended addressing (V8's cages, see
  [bindings.md](bindings.md)).
- The simulator of the Mac Studio stopped launching anything that day (Settings included, on any device), after a
  launch of nidium was killed while it waited: CoreSimulator kept helpers of the day before (some of root), and
  restarting its service didn't help. The cause wasn't found; macmax was used instead. A reboot is the likely cure.

## Platforms that are gone

The code dates from 2016-2018. In December 2026 it was ported to arm64 macOS / Python 3, then to SpiderMonkey 153 and
Skia m159, and built again on Linux (Ubuntu 26.04, arm64 and x86_64). Intel macs weren't tested since.
Android isn't supported anymore: SpiderMonkey 153 wasn't ported to it, and its sources were removed (git has them, before
December 2026). The Windows code of libapenetwork, which never built, was removed too.

## arm64 macOS pitfalls

Already hit once, worth checking first when something behaves differently than on x86_64:

- `mach_absolute_time()` isn't in nanoseconds, use `clock_gettime_nsec_np(CLOCK_UPTIME_RAW)`
- `va_list` is a `char *`: never overload a variadic function with a `va_list` version (see `Context::vlogArgs`)
- variadic arguments are always on the stack: calling a variadic function through a non variadic prototype breaks
