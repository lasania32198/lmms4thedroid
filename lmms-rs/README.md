# lmms-rs

Rust rewrite of LMMS, desktop-style UI, targeting Android (OpenGL ES) and desktop.

## Status

| Crate | State |
|---|---|
| `lmms-project` | Done: reads `.mmp` and `.mmpz` (own XML + inflate, no deps). Tested against every bundled demo. |
| `lmms-engine` | Planned: audio graph, mixer, Oboe/cpal output |
| `lmms-instruments` | Planned: Rust ports of the built-in instruments |
| `lmms-plugin-host` | Planned: LV2 / CLAP / VST3 hosting, LADSPA |
| `lmms-ui` | Planned: gpui + gpui-material, wgpu GLES backend |

## Backwards compatibility plan

Old projects load today. Playing them needs each plugin they name. Instrument usage across the bundled demos:
audiofileprocessor 451, zynaddsubfx 268, kicker 115, tripleoscillator 97, bitinvader 21, lb302 20, sid 14, sfxr 4, vibedstrings 2, freeboy 2, organic 1, papu 1.

1. Port the instruments in that order (audiofileprocessor and kicker first; they are simple and the most used).
2. zynaddsubfx: wrap the existing C++ ZynAddSubFX core through FFI (its state is stored as opaque XML in the project).
3. LADSPA/LV2/VST: host through Rust crates; effect plugins named in `<effect>` tags map to those.
4. Unknown plugins load as silent placeholders and are kept in the saved file, so nothing is lost.

Run `cargo test` in this folder to verify project loading.

## Android app (`crates/lmms-app`)

gpui window + Oboe audio, built by `.github/workflows/rust-android.yml` (artifact `lmms-rs-debug-apk`).
It depends on `gpui-mobile` (pinned commit, cloned into `vendor/` by CI). The UI asks for OpenGL ES
(`WGPU_BACKEND=gl`); gpui-mobile stores a backend preference but the wgpu instance is created inside gpui,
so whether GL is really forced is unverified. Check `adb logcat -s LMMS`.
Install: uninstall the old app first (`adb uninstall org.lmms.rs`), then `adb install app-debug.apk`.
