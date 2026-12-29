//! Audio engine for lmms-rs. Pure Rust, no allocation-free guarantees yet, but
//! `Song::render` is deterministic and block based so the same code can later be
//! driven by a real-time audio callback (Oboe/cpal).

pub mod instruments;
pub mod song;
pub mod wav;

pub use song::Song;

pub const TICKS_PER_BEAT: f64 = 48.0; // LMMS: 192 ticks per 4/4 bar
