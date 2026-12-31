# src/Interface : the window and the OS

One directory per platform, and `UIInterface` (which has no SDL) is what the rest of the engine asks. `sdl/` is
the window and the events of macOS, Linux and Windows, which the three derive from; iOS has no SDL at all.

| | Window and events | System | Where |
|---|---|---|---|
| macOS | SDL3 + AppKit (`UICocoaInterface`) | `osx/System.mm` | `src/Interface/osx` |
| Linux | SDL3 + GTK 3 (`UIX11Interface`) | `linux/System.cpp` | `src/Interface/linux` |
| Windows | SDL3 + Win32/COM (`WindowsUIInterface`) | `windows/System.cpp` | `src/Interface/windows` |
| iOS | UIKit (`UIKitUIInterface`) | `ios/System.mm` | `src/Interface/ios` |

Most of what is specific to a platform is in [platforms.md](platforms.md); what follows is what the four have to
agree on, written down after issue 63 found that they didn't.

## The file dialogs

Three calls of JS over two virtuals of `UIInterface`:

| JS | Virtual | What it asks for |
|---|---|---|
| `window.openFileDialog(types, fn)` | `openFileDialog()` | files, more than one, filtered by extension |
| `window.openDirDialog(fn)` | `openFileDialog()` | directories, `OpenFileOptions::directories` |
| `window.saveFileDialog(options, fn)` | `saveFileDialog()` | where to save one file, which isn't made |

| Platform | Open | Save | Picks a directory |
|---|---|---|---|
| macOS | `NSOpenPanel`, a sheet | `NSSavePanel`, a sheet | `setCanChooseDirectories:` |
| Linux | `gtk_file_chooser_dialog_new()`, modal | the same, `ACTION_SAVE` | `ACTION_SELECT_FOLDER` |
| Windows | `IFileOpenDialog`, modal | `IFileSaveDialog` | `FOS_PICKFOLDERS` |
| iOS | `UIDocumentPickerViewController`, a sheet | the picker, for a directory | `UTTypeFolder` |

Both virtuals have the same shape since 2026-12-31: a struct of options in, and a `std::function` that is called
with what was chosen -- paths as `std::string`, owned by the caller of the callback and copied by whoever keeps
them. `openFileDialog()` took `const char *files[]`, a C function pointer, a `void *` and a bitfield of
`kOpenFile_` flags until then, which is why only two of the four platforms read what was asked of it.

What every platform owes the binding:

- **The callback is called exactly once.** Cancelling is an answer: no path, or no file. A platform that returns
  without calling it leaves a callback of JS rooted forever and, where the dialog is modal, a window nobody can
  close (Linux did, on a failed allocation).
- **The paths belong to the platform until the callback returns.** The binding copies them; nothing may hand over
  a buffer that an autorelease pool owns past that point (macOS did).
- **A chooser does files or directories, never both.** GTK and the dialogs of COM only do one of the two, so
  `OpenFileOptions` says which rather than carrying the two booleans `NSOpenPanel` takes.
- **An empty list of types asks for every file.** It is not a filter that lets nothing through: GTK showed an
  empty directory, and AppKit raises for an empty `allowedFileTypes`.
- **A path can be read and written whenever the application likes.** iOS is the one that has to work for this:
  a file is asked for as a copy the system puts in the application's own storage, and the scope of a directory
  that was picked is taken and never given back ([platforms.md](platforms.md)).
- **No platform answers by default.** Both virtuals are pure. `saveFileDialog()` had a default that answered
  "no path", and iOS inherited it for a year without anybody noticing: an application can't tell that from a
  user who cancelled.

What the binding owes JS, in `JSWindow`:

- **The answer comes at the next turn of the loop, on every system.** `armDialog()` keeps the callback and hands
  back what answers it; the platform calls that from wherever it runs, and `DialogDone()` (an `APE_timer` of 0)
  calls JS. A dialog runs a loop of its own on Linux and Windows and is a sheet on macOS, and in neither is there
  a `HandleScope`, a turn to run the jobs of the promises, or a stack without a native of nidium still on it.
  Until 2026-12-31 only `saveFileDialog()` did this and the two others answered from inside the call -- before
  it returned on Linux and Windows, long after on macOS, with nothing in the reference saying which.
- **Nobody is there to answer a hidden window.** `SystemInterface::HidesWindow()` (`NIDIUM_HIDDEN_WINDOW`) is
  checked in the binding, not per platform: a test or a CI job put a modal dialog on the desktop of whoever was
  there and waited.
- **What is thrown is thrown from the call.** The callback is checked before the dialog opens, since nothing
  looks at what is thrown from a callback of the loop.

## Files dropped on the window

`JSWindow::dragBegin()`, `dragUpdate()`, `dragDroped()`, `dragLeave()` and `dragEnd()` are what a platform calls;
they turn into `window._onFileDragEnter`, `_onFileDrag`, `_onFileDrop` and `_onFileDragLeave`, which return a
boolean to accept or refuse (`docs/api/window.md`).
