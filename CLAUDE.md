# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

ReZound is a graphical audio file editor for Linux, written in C++14. Its original GUI uses the FOX toolkit.

**This is the `dev/qt` branch: the frontend is being ported from FOX to Qt6.** On this branch:
- `src/qt` is the frontend that gets built.
- `src/frontend_fox` is **not** built (its `add_subdirectory` is commented out in the top-level `CMakeLists.txt`). Keep it as the reference implementation for behaviour while porting, and don't edit it here. FOX fixes belong on `master`.
- The backend (`src/misc`, `src/PoolFile`, `src/backend`) is shared with `master`. Make backend fixes on `master` and merge `master` into `dev/qt`, so they don't drift apart.

## Build

CMake, out-of-source:

```sh
mkdir -p build && cd build
cmake ..                      # CMAKE_BUILD_TYPE defaults to Debug
make -j$(nproc)
```

- The `rezound` binary is written to the **top of the build dir** (`src/qt/CMakeLists.txt` sets `RUNTIME_OUTPUT_DIRECTORY` to `${CMAKE_CURRENT_BINARY_DIR}/../../`). On `master`, the FOX build writes it to the source root instead.
- Useful cache vars: `-DSAMPLE_TYPE=float|int16` (internal sample type, default float), `-DCMAKE_CXX_COMPILER=clang++`.
- Hard requirements: Qt6 Widgets (`find_package(Qt6 COMPONENTS Widgets)`; tested with Qt 6.2.4 from `qt6-base-dev`; if it isn't found, set `CMAKE_PREFIX_PATH`, e.g. `/usr/lib/x86_64-linux-gnu/cmake`), bison, and flex (for the `CNestedDataFile` config parser in `src/misc`). libfox and `reswrap` are **not** needed on this branch. Optional libraries (ALSA, PulseAudio, JACK, PortAudio, audiofile, vorbis/ogg, FLAC, fftw3, SoundTouch) are found with `pkg_import_module` in `src/backend/CMakeLists.txt`, and each one turns on matching `ENABLE_*`/`HAVE_*` macros in the generated `config/config.h` (template: `config/config.h.in`). See `docs/INSTALL` for the full dependency list.
- Other targets: `make tarball` (packs the git-tracked files), `make uninstall`, and `cpack` (STGZ/DEB).
- Known break, shared with `master`: the top-level `CMakeLists.txt` still points `install(FILES ...)` and `CPACK_RESOURCE_FILE_LICENSE` at `docs/COPYING`, which the Dec 2023 license commits replaced with the top-level `LICENSE`. Configuring fails until that is fixed (on `master`).

### CMake differences from `master`

- Top level: `add_subdirectory(src/qt)` replaces `src/frontend_fox`. `-fPIC` is added to `CMAKE_CXX_FLAGS` globally, because Qt6 needs it. A `QT_DISABLE_DEPRECATED_BEFORE` definition is present but commented out.
- `src/backend/CMakeLists.txt` links `dl` when `ENABLE_LADSPA` is on.
- `src/qt/CMakeLists.txt` uses `CMAKE_AUTOMOC`, `CMAKE_AUTOUIC` and `CMAKE_AUTORCC`, and defines `QT_NO_EMIT` and `QT_NO_SIGNALS_SLOTS_KEYWORDS`. Every `.cpp`/`.h` goes in its `srcs` list, and every `.ui` goes in its `uis` list. There are no globs here either.
- Icons are PNGs in `src/qt/images`, compiled in through `src/qt/resources.qrc` and loaded with `loadIcon("name.png")`. The FOX GIFs in `src/images` and `convert_images.sh` aren't used.

## Tests

The only automated tests are GoogleTest tests for PoolFile, in `src/PoolFile/test/test_poolfile.cpp`. CMake downloads googletest with FetchContent at configure time.

```sh
cd build
make test_poolfile && ./src/PoolFile/test/test_poolfile
./src/PoolFile/test/test_poolfile --gtest_filter='PoolFile.one_pool'   # a single test
ctest -R <pattern>                                                      # through ctest
```

## Source conventions

- Every `.cpp`/`.h` must include `config/common.h` first. It does `using namespace std;` globally and includes the generated `config/config.h`. In `src/frontend_fox`, `fox_compat.h` must be the second include. `src/VerifySourceFiles.sh` checks this. (`src/qt/qt_compat.h` exists but is empty.)
- Naming: `A*` = abstract base class, `C*` = concrete class, `T*` = template. Action classes end in `Edit`, `Effect`, `Filter`, and so on, each with a matching `*Factory`.
- Every new source file must also be listed by hand in its directory's `CMakeLists.txt`. There are no globs.
- The linker runs with `--allow-multiple-definition`.

Qt frontend (`src/qt`) conventions:
- Class names drop the `C`/`FX` prefix: FOX's `CMainWindow` is `MainWindow`, and `FXGraphParamValue` is `ActionParam/GraphParamValue`.
- Use `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`. The bare `signals`, `slots` and `emit` keywords are disabled.
- A widget with a Designer form privately inherits the generated class, e.g. `class MainWindow : public QMainWindow, private Ui::MainWindow`. Dialog bodies are `*DialogContent.ui` forms hosted inside `ModalDialog`.

## Architecture

There are four static libraries/targets: `src/misc` → `src/PoolFile` → `src/backend` → `src/qt` (the `rezound` executable; on `master` this is `src/frontend_fox`). The backend does not depend on the GUI. It reaches the GUI only through abstract interfaces that the frontend implements: `AFrontendHooks`, `ASoundFileManager`, `AStatusComm`, and `AActionDialog`. In `src/qt` these are `FrontendHooks`, `SoundFileManager`, `StatusComm`, and `ActionParam/ActionParamDialog`.

**Storage: TPoolFile (`src/PoolFile`).** This is a disk-backed container of named "pools". Each pool is a logical, contiguous address space mapped onto physical blocks, so inserting or removing space anywhere is cheap. Data is read and written through `TPoolAccesser`/`TStaticPoolAccesser`. A `CSound` (`src/backend/CSound.*`) keeps one pool per channel (`"Channel 1"`, ...), peak/min-max pools for waveform rendering, and format/cue/notes pools. The native `.rez` format is simply a TPoolFile on disk.

**Actions (undoable operations).** Every edit, effect, filter, generator and so on derives from `AAction` (`src/backend/AAction.h`). An action implements `doActionSizeSafe`/`undoActionSizeSafe` and is created by an `AActionFactory`, which runs the parameter dialog, handles crossfading the edges, and records macros. The action applies to the region and channels given in a `CActionSound`, which is not always the selection. Actions must call `invalidatePeakData` on any range they modify. `CLoadedSound` (an open file: `CSound` + `CSoundPlayerChannel` + filename) holds the undo stack. Action categories are in the `src/backend/{Edits,Effects,Filters,Looping,Remaster,Generate,File,LADSPA}` folders. Reusable DSP is header-only in `src/backend/DSP`.

To add a new action, all of the following are needed:
1. The backend `AAction` + `AActionFactory` in the right category folder, plus its entry in `src/backend/CMakeLists.txt`.
2. A parameter dialog in the matching `src/qt/*ActionDialogs.cpp` (on `master`: `src/frontend_fox/*ActionDialogs.cpp`).
3. Registration in `src/qt/MainWindow.cpp` (`registerAction(new RezAction(new XFactory(new XDialog(this)), loadIcon("x.png")))`). On `master` this is `CMainWindow.cpp` (`addToActionMap(new CActionMenuCommand(...))`).
4. The menu-item name in `share/menu.dat` (menu layout data). Default presets are in `share/presets.dat` and hotkeys in `share/key_bindings.dat`.

**File formats.** Each format derives from `ASoundTranslator`. A translator creates the working pool file and copies PCM into the channel pools. `ApipedSoundTranslator` is the base for formats that go through an external program (lame, vox). The translator is chosen by file extension or file signature.

**Audio I/O.** Each backend (`ALSA`, `Pulse`, `JACK`, `PortAudio`, `OSS`) derives from `ASoundPlayer`/`ASoundRecorder`. The device thread calls `ASoundPlayer::mixSoundPlayerChannels()`, which mixes every playing `CSoundPlayerChannel` in software. Playback reads from the PoolFile while the user edits, so `CSound` uses size-change and read/write locks. `TODO.txt` notes known glitches from races in the PoolFile cache.

**Settings and data files** are parsed by `CNestedDataFile` (bison/flex) in `src/misc`. Runtime settings are in `src/backend/settings.*`, and startup is in `src/backend/initialize.cpp`.

## Qt port status

The Qt frontend builds and covers most of the FOX one. Each FOX file has a Qt counterpart without the `C`/`FX` prefix, with these exceptions:
- Renamed or merged: `CActionMenuCommand` → `RezAction`; `FXModalDialogBox` → `ModalDialog`; `FXRezWaveView`/`FXWaveCanvas`/`FXWaveScrollArea` → `SoundWindow` + `drawPortion`; `CMetersWindow` → `LevelMeters`/`StereoPhaseMeters`/`FrequencyAnalyzer`; `CMp3Dialog`/`COggDialog`/`CRawDialog`/`CVoxDialog`/`ClibaudiofileSaveParametersDialog` → `*SaveParametersDialog`/`*OpenParametersDialog`; `CMIDIDumpSampleIdDialog` → `MIDISampleDumpParametersDialog`.
- Not ported yet: `CAboutDialog`, `CCueDialog`, `CCueListDialog`, and `CJACKPortChoiceDialog` (`FrontendHooks::promptForJACKPort` is stubbed to return `""`).
- Partial: `share/key_bindings.dat` isn't applied (see the `???` notes in `RezAction.cpp`). Unported pieces sit in `#if 0` blocks or commented-out code, especially in `SoundWindow.cpp`, `MainWindow.cpp`, `ActionParam/ActionParamDialog.cpp`, and `ActionParam/PluginRoutingParamValue.cpp`. Some `ActionParamDialog` parameter types still throw "unimplemented".
- The menu layout still comes from `share/menu.dat` (`MainWindow.cpp`).

When porting a piece, read the FOX version in `src/frontend_fox` for the intended behaviour, and match how existing Qt dialogs are structured rather than translating FOX code line by line.

## Further docs

- `docs/code/*`: the author's design notes on actions, audio I/O, crossfading, file management, sound file formats, waveform (peak) rendering, and clipboards. Read the relevant one before changing these subsystems.
- `TODO.txt`, `src/backend/TODO`, `src/PoolFile/TODO`, and `docs/devel/TODO`: known issues and planned work.
- `salvage/`: untracked experiments that are not part of the build.
