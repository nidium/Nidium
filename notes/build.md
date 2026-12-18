# Build

What `CLAUDE.md` doesn't say about the build. Packages, releases and the CI are in [release.md](release.md), Linux
in [platforms.md](platforms.md), the versions of the dependencies in [dependencies.md](dependencies.md).

CMake only (3.25+, with Ninja): no other repository, no `PYTHONPATH`. `src/libapenetwork` is a git submodule.
On macOS this needs Xcode, `cmake`, `ninja`, `python3`, `rust` and `cbindgen`.

```sh
cmake --preset release            # build/release, also downloads and builds the dependencies (once, ~4 min on 18 cores)
cmake --build --preset release    # -> bin/nidium.app and bin/nidium-server
```

- Presets: `release` (RelWithDebInfo, `bin/`), `debug` (debug SpiderMonkey, `bin-debug/`), `server` (no frontend, so no
  graphical dependency), `sanitize` and `sanitize-frontend` (see [tests.md](tests.md)). The builds are independent, all can be built
  at any time.
- Options: `NIDIUM_FRONTEND`, `NIDIUM_SERVER`, `NIDIUM_AUDIO`, `NIDIUM_AUDIO_BACKEND` (`cubeb`, the default, or `portaudio`), `NIDIUM_CUBEB_RUST`, `NIDIUM_WEBGL`, `NIDIUM_WEBGL_ANGLE`, `NIDIUM_WEBGPU`, `NIDIUM_METAL`, `NIDIUM_VULKAN`, `NIDIUM_UI_CONSOLE`, `NIDIUM_EMBED`,
  `NIDIUM_GL_DEBUG`, `NIDIUM_SERVER_NO_FORK`, `NIDIUM_SANITIZE`, `NIDIUM_UNIT_TESTS`, `NIDIUM_DEPS_DIR`, `NIDIUM_BIN_DIR`, `NIDIUM_ICU_LOCALES`.
- The targets are in `src/CMakeLists.txt` (and `src/libapenetwork/CMakeLists.txt`, which also builds alone with the
  libraries of the system). `libnidiumcore` is built once per product (`nidiumcore-server`, `nidiumcore-frontend`):
  some of its files depend on `NIDIUM_PRODUCT_FRONTEND`.
- The dependencies are described in `cmake/Dependencies.cmake` with `nidium_dependency()` (`cmake/NidiumDependency.cmake`):
  an archive (URL + SHA-256) or a fetch command, patches, shell commands, and what nidium uses. They are downloaded and
  built **when cmake configures**, in `build/deps` (shared by all the presets, `NIDIUM_DEPS_DIR`), and used through the
  `dep::<name>` targets. Logs: `build/deps/.log/<name>.log`.
- A dependency is fetched again when its description or one of its patches changes, and built again when its commands,
  a dependency or a watched file (`cmake/skia`, `cmake/angle`, `cmake/yoga`, `tools/mozjs`) changes: the stamps in
  `build/deps/.stamp` are hashes of all that, and ninja reruns cmake when one of these files changes. To force a
  dependency: delete its `.stamp/<name>.build` (or `.fetch`) and rerun `cmake --preset ...`.
- The stamps have the paths of the sources (the scripts of `tools/`): another checkout (a git worktree)
  configured with the same `NIDIUM_DEPS_DIR` fetches SpiderMonkey again there, which removes what was built for
  the first one. Give a second checkout its own directory (the default), or build other commits in place.
- The frontend finds `src/Embed` relatively to its bundle (`<root>/<dir>/nidium.app`), so the executables must be in a
  directory of the root of the sources, unless `NIDIUM_EMBED` is used: `src/Embed` is then an image in the
  executable (packed by `dir2nvfs`), which runs from anywhere. A script read from it keeps its URL as a name
  (`embed://preload.js`, `Assets::Item::download()`), so that its `import "./dom/index.js"` is looked for in
  the image. Checked on Linux (2026-12-11: the DOM tests give the same results and `default.nml` starts), not on
  macOS.
- `-DNIDIUM_SERVER_NO_FORK=ON` runs the JS in the main process. Use it to debug: otherwise a crashed worker is restarted
  (with a delay up to 16s), and `lldb` with `follow-fork-mode` ends up with hundreds of processes.
- `build/<preset>/compile_commands.json` is generated for the editors.
