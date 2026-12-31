# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

ReZound is a graphical audio file editor for Linux, written in C++20 (gcc 11 or later), with a Qt6 GUI in `src/qt`.

The original GUI used the FOX toolkit. It was removed once the Qt frontend matched it; the last commit with it is tagged `fox-final`. To see how FOX did something, read it there (e.g. `git show fox-final:src/frontend_fox/CMainWindow.cpp`).

## Build

CMake, out-of-source:

```sh
mkdir -p build && cd build
cmake ..                      # CMAKE_BUILD_TYPE defaults to Debug
make -j$(nproc)
```

- The `rezound` binary is written to the **top of the build dir** (`src/qt/CMakeLists.txt` sets `RUNTIME_OUTPUT_DIRECTORY` to `${CMAKE_CURRENT_BINARY_DIR}/../../`).
- Useful cache vars: `-DSAMPLE_TYPE=float|int16` (internal sample type, default float), `-DCMAKE_CXX_COMPILER=clang++`. Build an int16 variant in its own build directory (e.g. `build/s16`) to check that code compiles for both sample types.
- Hard requirements: Qt6 Widgets and Network (`find_package(Qt6 COMPONENTS Widgets Network)`; Network is for `SingleInstance`; tested with Qt 6.2.4 from `qt6-base-dev`; if it isn't found, set `CMAKE_PREFIX_PATH`, e.g. `/usr/lib/x86_64-linux-gnu/cmake`), bison and flex (only for `src/deprecated`, which converts old settings files), and FFmpeg 7.1 or later (libavformat, libavcodec, libavutil, libswresample; 8.0+ preferred). pkg-config picks the FFmpeg to build against; to use one in a private prefix, set `PKG_CONFIG_PATH=<prefix>/lib/pkgconfig` and `-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,<prefix>/lib` (and keep `LD_LIBRARY_PATH` from pointing at another FFmpeg with the same library versions). Optional libraries (ALSA, PulseAudio, JACK, PortAudio, fftw3, SoundTouch) are found with `pkg_import_module` in `src/backend/CMakeLists.txt`, and each one turns on matching `ENABLE_*`/`HAVE_*` macros in the generated `config/config.h` (template: `config/config.h.in`). See `docs/INSTALL` for the full dependency list.
- ReZound's own targets build with `-Wall -Wextra -Wpedantic -Wshadow`, and warnings are errors (`-DREZOUND_WERROR=OFF` to turn that off, e.g. with a newer compiler than gcc 11/12). Optimized builds report more (`-Wmaybe-uninitialized`, and `-Wunused-result` from `_FORTIFY_SOURCE`), so check a change with a Release build too, not only Debug.
- Other targets: `make tarball` (packs the git-tracked files), `make uninstall`, and `cpack` (STGZ/DEB).

### Qt build details

- `-fPIC` is added to `CMAKE_CXX_FLAGS` globally, because Qt6 needs it. A `QT_DISABLE_DEPRECATED_BEFORE` definition is present but commented out.
- `src/backend/CMakeLists.txt` links `dl` when `ENABLE_LADSPA` is on.
- `src/qt/CMakeLists.txt` uses `CMAKE_AUTOMOC`, `CMAKE_AUTOUIC` and `CMAKE_AUTORCC`, and defines `QT_NO_EMIT` and `QT_NO_SIGNALS_SLOTS_KEYWORDS`. Every `.cpp`/`.h` goes in its `srcs` list, and every `.ui` goes in its `uis` list. There are no globs here either.
- Icons are PNGs in `src/qt/images` (GIMP sources in `src/qt/images/WORK`), compiled in through `src/qt/resources.qrc` (each file is listed there by hand) and loaded with `loadIcon("name.png")` or, from the backend's settings code, `loadPixmap`.

## Tests

There are two GoogleTest suites. CMake downloads googletest with FetchContent at configure time (`src/PoolFile/test` makes it available, and `src/backend/test` reuses it). It is pinned to a commit archive and checked with `URL_HASH`; to update it, change both (`git ls-remote https://github.com/google/googletest refs/tags/<tag>` gives the commit).

- `src/PoolFile/test/test_poolfile.cpp`: CPoolFile basics.
- `src/backend/test/test_backend.cpp`: builds real `CSound`s in a temporary work directory and runs actions on them directly. It checks that undo restores audio exactly and that peak chunks match the audio after edits and undo. Its stress test, `edit_and_undo_while_playing`, plays the sound through `TestSoundPlayer` (an `ASoundPlayer` with no device whose thread calls `mixSoundPlayerChannels()` like a device would) while repeatedly running and undoing actions; a watchdog aborts with `DEADLOCK` if a step stalls for 20 seconds. Set `REZOUND_STRESS_ITERATIONS` (default 200) for longer runs.
- `src/backend/test/test_translators.cpp` (also in `test_backend`): saves and reloads a sound in every format the FFmpeg in use can save, checking the audio, cues and user notes against what the format's `SoundFormat` says it supports (formats this FFmpeg can't save are skipped); loads the fixtures in `src/backend/test/data` that were written the way ReZound did before FFmpeg (`make_old_fixtures.c` regenerates them); and round-trips raw PCM and `.rez` in every audio encoding. `data/old_tpoolfile.rez` was saved before the pool file stopped being a template; loading it checks that the `.rez` format hasn't moved.
- `src/backend/test/test_dsp.cpp` (also in `test_backend`): unit tests for the header-only DSP blocks in `src/backend/DSP`, each checking behavior that was once wrong (delay interpolation on long selections, compressor gain during release, quantizer rounding, convolver alignment, pitch changer offset), plus noise reduction (`NoiseReduction.h`: output length, kept plus removed equals the input, noise turned down while a tone is kept) and the spectrum analyzer (`SpectrumAnalyzer.h`: a sine reads its amplitude at its frequency whatever its phase).
- `src/backend/test/test_sample_types.cpp` and `test_misc.cpp` (also in `test_backend`): `convert_sample()` for every pair of sample types, checked against the old conversion table; `anytype` (the old format's string conversions, in `src/deprecated`) checked against the stream-based code before it; `CPath`; `endian_util`.
- `src/backend/test/test_config.cpp` (also in `test_backend`): `CDataTree`'s get/require rules and value types, `CConfigFile`'s writers (save on destruction, `ignore()`, `commit()`, a full disk simulated with a file size limit), and the conversion of the old format.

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

- Every `.cpp`/`.h` must include `config/common.h` first. It does `using namespace std;` globally and includes the generated `config/config.h`. `src/VerifySourceFiles.sh` checks this. (`src/qt/qt_compat.h` exists but is empty.)
- Naming: `A*` = abstract base class, `C*` = concrete class, `T*` = template. Action classes end in `Edit`, `Effect`, `Filter`, and so on, each with a matching `*Factory`.
- Every new source file must also be listed by hand in its directory's `CMakeLists.txt`. There are no globs.
- The linker runs with `--allow-multiple-definition`.
- Modern C++ in `src/backend`, `src/misc` and `src/PoolFile`: `nullptr`, `override` on every overriding member (without a redundant `virtual`), `using` aliases rather than `typedef`, range-based `for` and structured bindings where they read better, `auto` where the type is spelled on the right. Own heap objects with `std::unique_ptr` or containers rather than `new`/`delete` pairs (Qt objects given a parent are the exception: the parent owns them). Threads are `std::jthread` with a `std::stop_token`.
- Sample conversions go through `convert_sample<from,to>()` in `src/backend/CSound_defs.h` (constrained by the `SampleType` concept). Byte order: `endian_util.h` (templates on `std::endian`); `WORDS_BIGENDIAN` is defined in `config/common.h` for the few `#ifdef`s that need it.
- clang-tidy only sees the float build, so after a mechanical pass also build with `-DSAMPLE_TYPE=int16`: `auto` can deduce `sample_t` where the old code said `mix_sample_t`.

Qt frontend (`src/qt`) conventions:
- Class names have no `C`/`FX` prefix. The FOX frontend's classes (at `fox-final`) had one: its `CMainWindow` is `MainWindow` here, and `FXGraphParamValue` is `ActionParam/GraphParamValue`.
- Use `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`. The bare `signals`, `slots` and `emit` keywords are disabled.
- Connect signals with pointers to members (`connect(button,&QPushButton::clicked,this,&X::onClicked)`), never the string-based `SIGNAL()`/`SLOT()` macros, so a mismatch is a build error. Qt 6 dropped some overloads Qt 5 had (e.g. `QComboBox::currentIndexChanged(QString)`); auto-connected `on_<object>_<signal>` slots that name one silently never fire, and Qt only logs "No matching signal" at startup.
- `nullptr`, `override` and `using` aliases, as in the backend.
- A widget with a Designer form privately inherits the generated class, e.g. `class MainWindow : public QMainWindow, private Ui::MainWindow`. Dialog bodies are `*DialogContent.ui` forms hosted inside `ModalDialog`.

## Architecture

There are four static libraries/targets: `src/misc` → `src/PoolFile` → `src/backend` → `src/qt` (the `rezound` executable). The backend does not depend on the GUI. It reaches the GUI only through abstract interfaces that the frontend implements: `AFrontendHooks`, `ASoundFileManager`, `AStatusComm`, and `AActionDialog`. In `src/qt` these are `FrontendHooks`, `SoundFileManager`, `StatusComm`, and `ActionParam/ActionParamDialog`.

**Storage: CPoolFile (`src/PoolFile`).** This is a disk-backed container of named "pools". Each pool is a logical, contiguous address space mapped onto physical blocks, so inserting or removing space anywhere is cheap. Data is read and written through `TPoolAccesser`/`TStaticPoolAccesser`, templates on the element type. `CPoolFile` itself is a plain class with 64-bit address types: `l_addr_t` (`int64_t`, a position within a pool) and `p_addr_t` (`CFile::offset_t`, an offset in the file). `sample_pos_t` in `CSound_defs.h` is `CPoolFile::l_addr_t`. What CPoolFile manages in each accesser (its pool, cached block and cached range) is in the non-template base `CPoolAccesserBase`, so the pool file keeps one list of all accessers whatever their element type. The element-type member templates (`getPoolAccesser<T>`, `createPool<T>`, ...) are defined at the end of `CPoolFile.h`; everything else is compiled in `CPoolFile.cpp`. A `CSound` (`src/backend/CSound.*`) keeps one pool per channel (`"Channel 1"`, ...), peak/min-max pools for waveform rendering, and format/cue/notes pools. The native `.rez` format is simply a CPoolFile on disk. CPoolFile does its disk I/O through `CFile` (`pread`/`pwrite` on one file). `CFile` keeps the 512-byte header (`CMFL`) of the `CMultiFile` class it replaced, which split files over 2GB into `name`, `name.1`, ..., so existing `.rez` files still open; split files are refused.

**Actions (undoable operations).** Every edit, effect, filter, generator and so on derives from `AAction` (`src/backend/AAction.h`). An action implements `doActionSizeSafe`/`undoActionSizeSafe` and is created by an `AActionFactory`, which runs the parameter dialog, handles crossfading the edges, and records macros. The action applies to the region and channels given in a `CActionSound`, which is not always the selection. Actions must call `invalidatePeakData` on any range they modify. `CLoadedSound` (an open file: `CSound` + `CSoundPlayerChannel` + filename) owns the sound and its channel and holds the undo stack. Action categories are in the `src/backend/{Edits,Effects,Filters,Looping,Remaster,Generate,File,LADSPA}` folders. Reusable DSP is header-only in `src/backend/DSP`.

To add a new action, all of the following are needed:
1. The backend `AAction` + `AActionFactory` in the right category folder, plus its entry in `src/backend/CMakeLists.txt`.
2. A parameter dialog in the matching `src/qt/*ActionDialogs.cpp`.
3. Registration in `src/qt/MainWindow.cpp` (`registerAction(new RezAction(new XFactory(new XDialog(this)), loadIcon("x.png")))`), plus its icon in `src/qt/images` and `resources.qrc`.
4. The menu-item name in `share/menu.json` (menu layout data). Default presets are in `share/presets.json` and hotkeys in `share/key_bindings.json`.

**File formats.** Each translator derives from `ASoundTranslator`, creates the working pool file and copies PCM into the channel pools. The translator is chosen by file signature (`supportsFormat()`, tried in the registration order in `ASoundTranslator.cpp`) or by file extension; saving always goes by extension. `ClibavSoundTranslator` handles everything except `.rez` (`CrezSoundTranslator`, plus `Cold_rezSoundTranslator` for loading the ancient format), raw PCM (`CrawSoundTranslator`), VOX (`CvoxSoundTranslator`, through the external vox/devox programs via `ApipedSoundTranslator`) and MIDI sample dumps. It loads anything FFmpeg can decode and saves the curated list in `getSaveFormatDefs()`, each offered only if the FFmpeg in use has the muxer and encoder. Its header comment documents how cues and user notes are stored per format; `docs/code/SoundFileFormats` explains the code that works around FFmpeg (WAV cue chunks, Ogg Vorbis comments, joined CUE= comments for FFmpeg 7.1) and when it can be removed.
- Translators describe their formats with `SoundFormat` (id, name, extensions, whether it can be loaded/saved, cue and notes support) from `getFormats()`; the frontend builds its file dialog filters from these, so it has no format-specific code.
- Save parameters are described as data (`SaveOption`: choices, integers, booleans) and passed to `AFrontendHooks::promptForSaveOptions()`, which the frontend renders generically (`SaveOptionsDialog`). `ASoundTranslator::getSaveOptions()` remembers the user's choices per format in the settings registry. Adding a format or parameter needs no frontend code. Only raw, VOX, `.rez` and MIDI sample dumps still have their own hooks and dialogs.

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

**Settings and data files** are JSON, through two classes in `src/misc/config` that wrap nlohmann/json (fetched by CMake, pinned by hash like googletest). Nothing else uses the library directly.
- `CDataTree` is a tree of scopes and values with `|`-joined keys (`"Flange" DOT "Simple Flange" DOT "value"`). `get<T>(key,def)` returns `def` if the key is missing or holds another type; `require<T>(key)` throws instead, naming the key and file. Numbers convert between numeric types when the value fits; a string is never read as a number or the reverse. Values are numbers, bools, strings, vectors, and types with `writeToFile(CDataTree*,key)`/`readFromFile(const CDataTree*,key)` (`CLFODescription`, `CPluginMapping`, `CGraphParamValueNode`), which store themselves as scopes. `CActionParameters` is a `CDataTree`, and actions read their parameters with `require`.
- `CConfigFile` is a file of one: reads go straight through, and changes only through a writer (`auto w=file->edit(); w.set(...)`, or `file->edit().set(...)` for one change). The writer's destructor saves unless `ignore()` was called (which puts the old contents back); `commit()` saves early and throws on failure, while a failure in the destructor goes to the handler set in `readBackendSettings()` (an error dialog). A save writes `name.json.tmp` and renames it over the file, so a full disk leaves the old file whole.
- The user's files are `registry`, `presets`, `macros`, `key_bindings` (and an optional `menu`) `.json` in `$XDG_CONFIG_HOME/rezound` (`~/.config/rezound`), opened with `openUserConfigFile()` in `src/backend/settings.cpp`; the defaults are `share/*.json`. Runtime settings are in `src/backend/settings.*`, and startup is in `src/backend/initialize.cpp`.
- Older versions kept these as `~/.rezound/*.dat` in their own format. `openUserConfigFile()` converts one when its `.json` doesn't exist yet and leaves the old file in place. The old parser (`CNestedDataFile`, bison/flex) and the converter are in `src/deprecated`, used only by `openUserConfigFile()`, `upgradeRegistryKeys()` (which moves the Qt frontend's settings from the old `Qt4` and `FOX` keys to `Qt`, called in `readBackendSettings()`) and the tests (`test_misc.cpp`'s anytype tests go with it); deleting that folder removes the conversion and the bison/flex requirement.

## Qt frontend

The Qt frontend does everything the FOX one did. Notes on it:
- Menus are built from `share/menu.json`, and hotkeys come from `key_bindings.json` (both applied in `MainWindow.cpp`). File → Setup Hotkeys saves to `~/.config/rezound/key_bindings.json`, which overrides the defaults in `share/`.
- In `ModalDialog`, Return means OK, as it did in FOX. Action parameter dialogs are `ActionParam/ActionParamDialog`, with one `*ParamValue` widget per parameter.
- `ActionParamDialog::setValue()` throws for graph, LFO and plugin-routing parameters, as FOX did: no macro or preset path calls it for them.
- To check a change in the GUI, run `build/rezound <file>` and use the menus; every menu item opens its dialog or runs. Recording can be tested without a microphone against a dummy JACK server (`jackd -d dummy -r 44100`).
- The loaded sounds are tabs above the sound windows (`LoadedSoundsTabBar`); `SoundFileManager` calls its `rebuild()` whenever sounds are opened, closed, edited or marked modified, and `SoundWindow` tells it when its play state changes. The tabs' order is `SoundFileManager`'s order (the sound numbers), so dragging a tab calls `moveSoundWindow()`.
- Only one ReZound runs per user and settings folder (`SingleInstance`, a `QLocalServer` named from a hash of `~/.config/rezound`). A ReZound started while one is running sends it its command line (filenames made absolute), which it runs through `handleMoreBackendArgs()` once it is ready and no modal dialog is up, and exits. ReZounds started together (a file manager's `%f` starts one per file) take turns through a `QLockFile`, so only one of them listens. `--new-instance` starts another anyway. GUI tests with their own `XDG_CONFIG_HOME` therefore never reach the user's own ReZound.
- `Knob` is a reusable round knob (range, value, optional origin drawn at the top, logarithmic option; drag, wheel, arrow keys; right-click or double-click resets). It takes the theme's colors unless `setColorScheme(Knob::MeterColors)`, as in the dark meters. `UiSignals::get()` has app-wide signals: `resetLayout()`, emitted by View -> Reset Layout so controls with settings of their own put them back, and `meterSettingsChanged()`.
- The level meters (`LevelMeters`) are one painted widget: a dB scale whose top the Scale knob moves, a channel per row filling the height, the max readouts, and the Peaks/RMS Time/Scale knobs as child widgets laid out in `layoutKnobs()`. RMS Time reaches the audio thread through `ASoundPlayer::setRMSWindowTime()` (an atomic it applies at its next buffer). `MeterStyle` holds what they share with the frequency analyzer: the panel, the level colors (set in dB), the hover bubble and the knob layout.
- The frequency analyzer (`FrequencyAnalyzer`) paints `ASoundPlayer::getFrequencySpectrum()`: the amplitude per FFT bin (`DSP/SpectrumAnalyzer.h`, Blackman-Harris window, calibrated so a full scale sine reads 0 dBFS) of a ring buffer of the last N samples played, which the audio thread fills. The FFT size depends only on the sample rate (bins about 5.4 Hz wide); each pixel column shows the loudest bin it covers, or interpolates between bins where a column is narrower than one, so the display can be any width.
- The stereo phase meters (`StereoPhaseMeters`) are upright goniometers (mid up, side across; one square per pair of channels) plotting every frame from `ASoundPlayer::getSamplingForStereoPhaseMeters()`, a ring buffer of whole frames the audio thread fills. Their rings are the channels' combined level, sqrt((L^2+R^2)/2). The widget's `sizeHint()` width follows its height, and `MainWindow::eventFilter()` gives the dock that width, so the squares grow as the dock gets taller.
- Known rough edges: the routing editor (`PluginRoutingParamValue`) shows no plugin icon.
- The About dialog's Tips tab is a short introduction; `docs/FrontendFeatures.txt` is the full list of mouse and keyboard features. Keep both in step with the UI.

## Further docs

- `docs/code/*`: the author's design notes on actions, audio I/O, crossfading, file management, sound file formats, waveform (peak) rendering, and clipboards. Read the relevant one before changing these subsystems.
- `TODO.txt`, `src/backend/TODO`, `src/PoolFile/TODO`, and `docs/devel/TODO`: known issues and planned work.
- `salvage/`: untracked experiments that are not part of the build.
