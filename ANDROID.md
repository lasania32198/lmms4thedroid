# LMMS for Android

This branch ports the desktop LMMS (Qt widgets, the full editor UI) to Android. It is **the real
desktop interface**, scaled to the phone, with extra input modes for touch screens.

## How it works

| Piece | Where |
|---|---|
| Qt activity, env setup, first-run data copy, UI scale, immersive mode | `android/src/org/lmms/android/LmmsActivity.java` |
| APK build (Qt for Android) | `android/CMakeLists.txt`, `android/AndroidManifest.xml` |
| LMMS core as a shared lib (plugins link against it) | `src/CMakeLists.txt` (`lmmscore`) |
| Audio output (AAudio, low latency, no extra deps) | `src/core/audio/AudioAAudio.cpp` |
| Touch / virtual mouse / keyboard+mouse | `src/gui/android/InputManager.cpp` |
| Cursor + button bar of the virtual mouse | `src/gui/android/VirtualMouseOverlay.cpp` |
| "Android" tab in Settings | `src/gui/android/AndroidSettings.cpp` |
| Bionic replacements for shm/semaphores | `src/common/SharedMemory.cpp`, `SystemSemaphore.cpp` |

### Scaling to any phone
`LmmsActivity` measures the screen in dp and sets `QT_SCALE_FACTOR` so that roughly a
1280 x 720 desktop layout fits (never below 0.35x). A 6.5" phone therefore gets the whole
desktop window, a tablet gets a larger scale. Settings > Android > *Interface size* lets you
pick a fixed size instead (applied on next start).

### Input modes (Settings > Android)
* **Touch** - tap = click, hold = right click, drag = drag, two fingers = scroll, pinch = zoom
  (Ctrl + wheel, which LMMS editors use for zoom).
* **Virtual mouse** - a cursor is drawn on screen. One finger moves it like a touchpad, tap = left
  click, double-tap and hold = drag, two-finger tap = right click, three-finger tap = middle click,
  two fingers scroll/pinch. A small bar has toggles for *Drag lock*, one-shot *R* / *M* click and
  sticky *Ctrl / Shift / Alt*.
* **Keyboard and mouse only** - hardware keyboard and mouse work natively. Optionally the
  touchscreen is ignored completely.
* Safety net: touching with **four fingers** always switches back to Touch mode.

### Plugins
Only plugins without extra desktop dependencies are built: no VST, LV2, Carla, ZynAddSubFx,
SoundFont (FluidSynth), GIG, STK, SID or the LADSPA packs. Out-of-process plugin hosts cannot run on
Android.

### Files
Projects and user data live in the app's external folder
`Android/data/org.lmms.android/files/lmms/`. Factory samples/presets are copied from the APK to
private storage on first start (this takes a few seconds once).

## Building

CI does everything: `.github/workflows/android.yml` produces a debug APK as an artifact.

Locally you need Qt 6.5.3 for Android (arm64-v8a) **and** the matching desktop Qt, NDK 26.1.10909125 (needed for the C++20 <ranges>/<memory_resource> headers),
JDK 17 and vcpkg packages `libsamplerate libsndfile[external-libs,mpeg] fftw3` for `arm64-android`.
See the *Configure* step of the workflow for the exact cmake command, then:

```
cmake --build build --target apk
```

## Status
This code was written without being able to compile or run it. Expect a round or two of
compile/runtime fixes on the first CI run. Points most likely to need tuning:
* `QT_ANDROID_EXTRA_LIBS` receiving generator expressions (`android/CMakeLists.txt`)
* wheel step sizes and gesture thresholds (`InputManager.cpp`, constants at the top)
* `-DSndFile_VERSION` / `-DSamplerate_VERSION` cache values, which are normally auto-detected
