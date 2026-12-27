# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

ReZound is a graphical audio file editor for Linux, written in C++20 (gcc 11 or later). Its original GUI uses the FOX toolkit.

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
- Useful cache vars: `-DSAMPLE_TYPE=float|int16` (internal sample type, default float), `-DCMAKE_CXX_COMPILER=clang++`. Build an int16 variant in its own build directory (e.g. `build/s16`) to check that code compiles for both sample types.
- Hard requirements: Qt6 Widgets (`find_package(Qt6 COMPONENTS Widgets)`; tested with Qt 6.2.4 from `qt6-base-dev`; if it isn't found, set `CMAKE_PREFIX_PATH`, e.g. `/usr/lib/x86_64-linux-gnu/cmake`), bison, flex (for the `CNestedDataFile` config parser in `src/misc`), and FFmpeg 7.1 or later (libavformat, libavcodec, libavutil, libswresample; 8.0+ preferred). libfox and `reswrap` are **not** needed on this branch. pkg-config picks the FFmpeg to build against; to use one in a private prefix, set `PKG_CONFIG_PATH=<prefix>/lib/pkgconfig` and `-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,<prefix>/lib` (and keep `LD_LIBRARY_PATH` from pointing at another FFmpeg with the same library versions). Optional libraries (ALSA, PulseAudio, JACK, PortAudio, fftw3, SoundTouch) are found with `pkg_import_module` in `src/backend/CMakeLists.txt`, and each one turns on matching `ENABLE_*`/`HAVE_*` macros in the generated `config/config.h` (template: `config/config.h.in`). See `docs/INSTALL` for the full dependency list.
- Warnings are errors in ReZound's own targets (`-DREZOUND_WERROR=OFF` to turn that off, e.g. with a newer compiler than gcc 11/12). Optimized builds report more (`-Wmaybe-uninitialized`, and `-Wunused-result` from `_FORTIFY_SOURCE`), so check a change with a Release build too, not only Debug.
- Other targets: `make tarball` (packs the git-tracked files), `make uninstall`, and `cpack` (STGZ/DEB).

### CMake differences from `master`

- Top level: `add_subdirectory(src/qt)` replaces `src/frontend_fox`. `-fPIC` is added to `CMAKE_CXX_FLAGS` globally, because Qt6 needs it. A `QT_DISABLE_DEPRECATED_BEFORE` definition is present but commented out.
- `src/backend/CMakeLists.txt` links `dl` when `ENABLE_LADSPA` is on.
- `src/qt/CMakeLists.txt` uses `CMAKE_AUTOMOC`, `CMAKE_AUTOUIC` and `CMAKE_AUTORCC`, and defines `QT_NO_EMIT` and `QT_NO_SIGNALS_SLOTS_KEYWORDS`. Every `.cpp`/`.h` goes in its `srcs` list, and every `.ui` goes in its `uis` list. There are no globs here either.
- Icons are PNGs in `src/qt/images`, compiled in through `src/qt/resources.qrc` and loaded with `loadIcon("name.png")`. The FOX GIFs in `src/images` and `convert_images.sh` aren't used.

## Tests

There are two GoogleTest suites. CMake downloads googletest with FetchContent at configure time (`src/PoolFile/test` makes it available, and `src/backend/test` reuses it).

- `src/PoolFile/test/test_poolfile.cpp`: CPoolFile basics.
- `src/backend/test/test_backend.cpp`: builds real `CSound`s in a temporary work directory and runs actions on them directly. It checks that undo restores audio exactly and that peak chunks match the audio after edits and undo. Its stress test, `edit_and_undo_while_playing`, plays the sound through `TestSoundPlayer` (an `ASoundPlayer` with no device whose thread calls `mixSoundPlayerChannels()` like a device would) while repeatedly running and undoing actions; a watchdog aborts with `DEADLOCK` if a step stalls for 20 seconds. Set `REZOUND_STRESS_ITERATIONS` (default 200) for longer runs.
- `src/backend/test/test_translators.cpp` (also in `test_backend`): saves and reloads a sound in every format the FFmpeg in use can save, checking the audio, cues and user notes against what the format's `SoundFormat` says it supports (formats this FFmpeg can't save are skipped); loads the fixtures in `src/backend/test/data` that were written the way ReZound did before FFmpeg (`make_old_fixtures.c` regenerates them); and round-trips raw PCM and `.rez` in every audio encoding. `data/old_tpoolfile.rez` was saved before the pool file stopped being a template; loading it checks that the `.rez` format hasn't moved.
- `src/backend/test/test_dsp.cpp` (also in `test_backend`): unit tests for the header-only DSP blocks in `src/backend/DSP`, each checking behavior that was once wrong (delay interpolation on long selections, compressor gain during release, quantizer rounding, convolver alignment, pitch changer offset).
- `src/backend/test/test_sample_types.cpp` and `test_misc.cpp` (also in `test_backend`): `convert_sample()` for every pair of sample types, checked against the old conversion table; `anytype` (the registry's string conversions) checked against the old stream-based code; `CPath`; `endian_util`.

```sh
cd build
make test_poolfile test_backend
./src/PoolFile/test/test_poolfile
./src/backend/test/test_backend
./src/backend/test/test_backend --gtest_filter='*while_playing*'   # a single test
REZOUND_STRESS_ITERATIONS=2000 ./src/backend/test/test_backend --gtest_filter='*while_playing*'
ctest -R <pattern>                                                 # through ctest
```

Run the test binaries from a scratch directory: `test_poolfile` writes `test.pf*` files into the current directory.

Tests reach private members through the access macros in `config/common.h`: declare members with `PRIVATE:`/`PROTECTED:` instead of `private:`/`protected:`, and the test targets compile with `-DPRIVATE=public -DPROTECTED=public` (see `src/backend/test/CMakeLists.txt`). Use this rather than friend declarations or test-only accessors.

To check for data races, build the tests with ThreadSanitizer in a separate build directory and run the stress test (it should report no warnings):

```sh
mkdir -p build/tsan && cd build/tsan
cmake ../.. -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=thread -O1 -g" -DCMAKE_C_FLAGS="-fsanitize=thread -O1 -g" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
make test_backend && ./src/backend/test/test_backend --gtest_filter='*edit_and_undo*'
```

AddressSanitizer and UBSan work the same way (`-fsanitize=address,undefined -fno-omit-frame-pointer`, e.g. in `build/asan`); both suites run clean under them, so any report is new.

## Source conventions

- Every `.cpp`/`.h` must include `config/common.h` first. It does `using namespace std;` globally and includes the generated `config/config.h`. In `src/frontend_fox`, `fox_compat.h` must be the second include. `src/VerifySourceFiles.sh` checks this. (`src/qt/qt_compat.h` exists but is empty.)
- Naming: `A*` = abstract base class, `C*` = concrete class, `T*` = template. Action classes end in `Edit`, `Effect`, `Filter`, and so on, each with a matching `*Factory`.
- Every new source file must also be listed by hand in its directory's `CMakeLists.txt`. There are no globs.
- The linker runs with `--allow-multiple-definition`.
- Modern C++ in `src/backend`, `src/misc` and `src/PoolFile`: `nullptr`, `override` on every overriding member (without a redundant `virtual`), `using` aliases rather than `typedef`, range-based `for` and structured bindings where they read better, `auto` where the type is spelled on the right. Own heap objects with `std::unique_ptr` or containers rather than `new`/`delete` pairs (FOX widgets are the exception: their parent owns them). Threads are `std::jthread` with a `std::stop_token`. `src/frontend_fox` has not been converted, since the Qt frontend will replace it.
- Sample conversions go through `convert_sample<from,to>()` in `src/backend/CSound_defs.h` (constrained by the `SampleType` concept). Byte order: `endian_util.h` (templates on `std::endian`); `WORDS_BIGENDIAN` is defined in `config/common.h` for the few `#ifdef`s that need it.
- clang-tidy only sees the float build, so after a mechanical pass also build with `-DSAMPLE_TYPE=int16`: `auto` can deduce `sample_t` where the old code said `mix_sample_t`.

Qt frontend (`src/qt`) conventions:
- Class names drop the `C`/`FX` prefix: FOX's `CMainWindow` is `MainWindow`, and `FXGraphParamValue` is `ActionParam/GraphParamValue`.
- Use `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`. The bare `signals`, `slots` and `emit` keywords are disabled.
- Connect signals with pointers to members (`connect(button,&QPushButton::clicked,this,&X::onClicked)`), never the string-based `SIGNAL()`/`SLOT()` macros, so a mismatch is a build error. Qt 6 dropped some overloads Qt 5 had (e.g. `QComboBox::currentIndexChanged(QString)`); auto-connected `on_<object>_<signal>` slots that name one silently never fire, and Qt only logs "No matching signal" at startup.
- `nullptr`, `override` and `using` aliases, as in the backend.
- A widget with a Designer form privately inherits the generated class, e.g. `class MainWindow : public QMainWindow, private Ui::MainWindow`. Dialog bodies are `*DialogContent.ui` forms hosted inside `ModalDialog`.

## Architecture

There are four static libraries/targets: `src/misc` → `src/PoolFile` → `src/backend` → `src/qt` (the `rezound` executable; on `master` this is `src/frontend_fox`). The backend does not depend on the GUI. It reaches the GUI only through abstract interfaces that the frontend implements: `AFrontendHooks`, `ASoundFileManager`, `AStatusComm`, and `AActionDialog`. In `src/qt` these are `FrontendHooks`, `SoundFileManager`, `StatusComm`, and `ActionParam/ActionParamDialog`.

**Storage: CPoolFile (`src/PoolFile`).** This is a disk-backed container of named "pools". Each pool is a logical, contiguous address space mapped onto physical blocks, so inserting or removing space anywhere is cheap. Data is read and written through `TPoolAccesser`/`TStaticPoolAccesser`, templates on the element type. `CPoolFile` itself is a plain class with 64-bit address types: `l_addr_t` (`int64_t`, a position within a pool) and `p_addr_t` (`CFile::offset_t`, an offset in the file). `sample_pos_t` in `CSound_defs.h` is `CPoolFile::l_addr_t`. What CPoolFile manages in each accesser (its pool, cached block and cached range) is in the non-template base `CPoolAccesserBase`, so the pool file keeps one list of all accessers whatever their element type. The element-type member templates (`getPoolAccesser<T>`, `createPool<T>`, ...) are defined at the end of `CPoolFile.h`; everything else is compiled in `CPoolFile.cpp`. A `CSound` (`src/backend/CSound.*`) keeps one pool per channel (`"Channel 1"`, ...), peak/min-max pools for waveform rendering, and format/cue/notes pools. The native `.rez` format is simply a CPoolFile on disk. CPoolFile does its disk I/O through `CFile` (`pread`/`pwrite` on one file). `CFile` keeps the 512-byte header (`CMFL`) of the `CMultiFile` class it replaced, which split files over 2GB into `name`, `name.1`, ..., so existing `.rez` files still open; split files are refused.

**Actions (undoable operations).** Every edit, effect, filter, generator and so on derives from `AAction` (`src/backend/AAction.h`). An action implements `doActionSizeSafe`/`undoActionSizeSafe` and is created by an `AActionFactory`, which runs the parameter dialog, handles crossfading the edges, and records macros. The action applies to the region and channels given in a `CActionSound`, which is not always the selection. Actions must call `invalidatePeakData` on any range they modify. `CLoadedSound` (an open file: `CSound` + `CSoundPlayerChannel` + filename) owns the sound and its channel and holds the undo stack. Action categories are in the `src/backend/{Edits,Effects,Filters,Looping,Remaster,Generate,File,LADSPA}` folders. Reusable DSP is header-only in `src/backend/DSP`.

To add a new action, all of the following are needed:
1. The backend `AAction` + `AActionFactory` in the right category folder, plus its entry in `src/backend/CMakeLists.txt`.
2. A parameter dialog in the matching `src/qt/*ActionDialogs.cpp` (on `master`: `src/frontend_fox/*ActionDialogs.cpp`).
3. Registration in `src/qt/MainWindow.cpp` (`registerAction(new RezAction(new XFactory(new XDialog(this)), loadIcon("x.png")))`). On `master` this is `CMainWindow.cpp` (`addToActionMap(new CActionMenuCommand(...))`).
4. The menu-item name in `share/menu.dat` (menu layout data). Default presets are in `share/presets.dat` and hotkeys in `share/key_bindings.dat`.

**File formats.** Each translator derives from `ASoundTranslator`, creates the working pool file and copies PCM into the channel pools. The translator is chosen by file signature (`supportsFormat()`, tried in the registration order in `ASoundTranslator.cpp`) or by file extension; saving always goes by extension. `ClibavSoundTranslator` handles everything except `.rez` (`CrezSoundTranslator`, plus `Cold_rezSoundTranslator` for loading the ancient format), raw PCM (`CrawSoundTranslator`), VOX (`CvoxSoundTranslator`, through the external vox/devox programs via `ApipedSoundTranslator`) and MIDI sample dumps. It loads anything FFmpeg can decode and saves the curated list in `getSaveFormatDefs()`, each offered only if the FFmpeg in use has the muxer and encoder. Its header comment documents how cues and user notes are stored per format; `docs/code/SoundFileFormats` explains the code that works around FFmpeg (WAV cue chunks, Ogg Vorbis comments, joined CUE= comments for FFmpeg 7.1) and when it can be removed.
- Translators describe their formats with `SoundFormat` (id, name, extensions, whether it can be loaded/saved, cue and notes support) from `getFormats()`; the frontend builds its file dialog filters from these, so it has no format-specific code.
- Save parameters are described as data (`SaveOption`: choices, integers, booleans) and passed to `AFrontendHooks::promptForSaveOptions()`, which the frontend renders generically (`CSaveOptionsDialog` in FOX, `SaveOptionsDialog` in Qt). `ASoundTranslator::getSaveOptions()` remembers the user's choices per format in the settings registry. Adding a format or parameter needs no frontend code. Only raw, VOX, `.rez` and MIDI sample dumps still have their own hooks and dialogs.

**Audio I/O.** Each backend (`ALSA`, `Pulse`, `JACK`, `PortAudio`, `OSS`) derives from `ASoundPlayer`/`ASoundRecorder`. The device thread calls `ASoundPlayer::mixSoundPlayerChannels()`, which mixes every playing `CSoundPlayerChannel` in software.

**Threads and locking.** Playback reads the sound while the user edits it, so the rules below matter. Breaking them caused crashes, hangs and corrupted audio when editing or undoing during playback.
- Three kinds of thread touch a sound: the GUI thread (runs actions and undo), one prebuffer thread per `CSoundPlayerChannel` (reads audio from the pool file into pipes), and the audio device thread (`mixOntoBuffer()`, reads only from those pipes).
- `CSoundLocker` maps onto CPoolFile's `std::shared_timed_mutex`: a shared lock (`lockForResize=false`) keeps the sound's size and structure from changing; an exclusive lock (`true`) is required for anything that changes structure: creating or removing pools, inserting or removing space, moving data between pools. `CSound` methods check with `ASSERT_SIZE_LOCK`/`ASSERT_RESIZE_LOCK`; keep those checks on any new structural method.
- The audio device thread must never touch the sound or its pool file. Anything it needs from the sound is copied into the channel beforehand (e.g. `outputRouteCache`, refreshed in `updateAfterEdit()` while `prebufferReadingMutex` is held).
- Actions are destroyed with no lock held (e.g. right after an undo, or when undo history is cleared). A destructor that frees temp pools must take the exclusive lock itself, as `~AAction` does.
- The mutex is not recursive. Never take a sound lock in a thread that already holds one (e.g. inside `doActionSizeSafe()`).
- Fields shared between threads are `std::atomic`, not `volatile`, which does not synchronize threads in C++.
- Inside CPoolFile, all block reads and write-backs happen in `cacheBlock()`/`unreferenceCachedBlock()` while `accesserInfoMutex` is held, so only one thread does block I/O at a time even when several hold the shared lock. Other file I/O (header, SAT, defragmenting) happens under the exclusive lock or while opening.

**Peak data.** Waveform rendering uses a min/max summary per 500-sample chunk (`PEAK_CHUNK_SIZE`), recomputed lazily when a chunk is marked dirty. After inserting or removing space, `CSound::dirtyPeakChunksAfterSpaceChange()` marks only the chunks around the edit. When the length isn't a multiple of 500, chunks to the right then describe audio shifted by up to 499 samples until the edit is undone. That drift is accepted on purpose, to avoid recalculating peaks to the end of a long file after every edit.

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
