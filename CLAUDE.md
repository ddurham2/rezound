# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

ReZound is a graphical audio file editor for Linux, written in C++14 with the FOX GUI toolkit.

## Build

CMake, out-of-source:

```sh
mkdir -p build && cd build
cmake ..                      # CMAKE_BUILD_TYPE defaults to Debug
make -j$(nproc)
```

- The `rezound` binary is written to the **source root** (`RUNTIME_OUTPUT_DIRECTORY` is `${SRC_ROOT}`), not the build dir.
- Useful cache vars: `-DSAMPLE_TYPE=float|int16` (internal sample type, default float), `-DCMAKE_CXX_COMPILER=clang++`.
- Hard requirements: libfox plus `reswrap` on `$PATH` (images in `src/images` are converted to C++ at configure time by `src/frontend_fox/convert_images.sh`), bison, and flex (for the `CNestedDataFile` config parser in `src/misc`). Optional libraries (ALSA, PulseAudio, JACK, PortAudio, audiofile, vorbis/ogg, FLAC, fftw3, SoundTouch) are found with `pkg_import_module` in `src/backend/CMakeLists.txt`, and each one turns on matching `ENABLE_*`/`HAVE_*` macros in the generated `config/config.h` (template: `config/config.h.in`). See `docs/INSTALL` for the full dependency list.
- Other targets: `make tarball` (packs the git-tracked files), `make uninstall`, and `cpack` (STGZ/DEB).

## Tests

The only automated tests are GoogleTest tests for PoolFile, in `src/PoolFile/test/test_poolfile.cpp`. CMake downloads googletest with FetchContent at configure time.

```sh
cd build
make test_poolfile && ./src/PoolFile/test/test_poolfile
./src/PoolFile/test/test_poolfile --gtest_filter='PoolFile.one_pool'   # a single test
ctest -R <pattern>                                                      # through ctest
```

## Source conventions

- Every `.cpp`/`.h` must include `config/common.h` first. It does `using namespace std;` globally and includes the generated `config/config.h`. In `src/frontend_fox`, `fox_compat.h` must be the second include. `src/VerifySourceFiles.sh` checks this.
- Naming: `A*` = abstract base class, `C*` = concrete class, `T*` = template. Action classes end in `Edit`, `Effect`, `Filter`, and so on, each with a matching `*Factory`.
- Every new source file must also be listed by hand in its directory's `CMakeLists.txt`. There are no globs.
- The linker runs with `--allow-multiple-definition`.

## Architecture

There are four static libraries/targets: `src/misc` → `src/PoolFile` → `src/backend` → `src/frontend_fox` (the `rezound` executable). The backend does not depend on the GUI. It reaches the GUI only through abstract interfaces that the frontend implements: `AFrontendHooks`, `ASoundFileManager`, `AStatusComm`, and `AActionDialog`.

**Storage: TPoolFile (`src/PoolFile`).** This is a disk-backed container of named "pools". Each pool is a logical, contiguous address space mapped onto physical blocks, so inserting or removing space anywhere is cheap. Data is read and written through `TPoolAccesser`/`TStaticPoolAccesser`. A `CSound` (`src/backend/CSound.*`) keeps one pool per channel (`"Channel 1"`, ...), peak/min-max pools for waveform rendering, and format/cue/notes pools. The native `.rez` format is simply a TPoolFile on disk.

**Actions (undoable operations).** Every edit, effect, filter, generator and so on derives from `AAction` (`src/backend/AAction.h`). An action implements `doActionSizeSafe`/`undoActionSizeSafe` and is created by an `AActionFactory`, which runs the parameter dialog, handles crossfading the edges, and records macros. The action applies to the region and channels given in a `CActionSound`, which is not always the selection. Actions must call `invalidatePeakData` on any range they modify. `CLoadedSound` (an open file: `CSound` + `CSoundPlayerChannel` + filename) holds the undo stack. Action categories are in the `src/backend/{Edits,Effects,Filters,Looping,Remaster,Generate,File,LADSPA}` folders. Reusable DSP is header-only in `src/backend/DSP`.

To add a new action, all of the following are needed:
1. The backend `AAction` + `AActionFactory` in the right category folder, plus its entry in `src/backend/CMakeLists.txt`.
2. A parameter dialog in the matching `src/frontend_fox/*ActionDialogs.cpp`.
3. Registration in `CMainWindow.cpp` (`addToActionMap(new CActionMenuCommand(new XFactory(...)))`).
4. The menu-item name in `share/menu.dat` (menu layout data). Default presets are in `share/presets.dat` and hotkeys in `share/key_bindings.dat`.

**File formats.** Each format derives from `ASoundTranslator`. A translator creates the working pool file and copies PCM into the channel pools. `ApipedSoundTranslator` is the base for formats that go through an external program (lame, vox). The translator is chosen by file extension or file signature.

**Audio I/O.** Each backend (`ALSA`, `Pulse`, `JACK`, `PortAudio`, `OSS`) derives from `ASoundPlayer`/`ASoundRecorder`. The device thread calls `ASoundPlayer::mixSoundPlayerChannels()`, which mixes every playing `CSoundPlayerChannel` in software. Playback reads from the PoolFile while the user edits, so `CSound` uses size-change and read/write locks. `TODO.txt` notes known glitches from races in the PoolFile cache.

**Settings and data files** are parsed by `CNestedDataFile` (bison/flex) in `src/misc`. Runtime settings are in `src/backend/settings.*`, and startup is in `src/backend/initialize.cpp`.

## Further docs

- `docs/code/*`: the author's design notes on actions, audio I/O, crossfading, file management, sound file formats, waveform (peak) rendering, and clipboards. Read the relevant one before changing these subsystems.
- `TODO.txt`, `src/backend/TODO`, `src/PoolFile/TODO`, and `docs/devel/TODO`: known issues and planned work.
- `salvage/`: untracked experiments that are not part of the build.
