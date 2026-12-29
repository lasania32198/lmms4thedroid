//! Audio output. On Android this uses Oboe (AAudio/OpenSL ES); elsewhere it is a stub.

use std::sync::Arc;

pub const SAMPLE_RATE: u32 = 48_000;

#[cfg(target_os = "android")]
mod imp {
    use super::*;
    use oboe::{
        AudioOutputCallback, AudioOutputStreamSafe, AudioStream, AudioStreamAsync, AudioStreamBuilder,
        DataCallbackResult, Output, PerformanceMode, SharingMode, Stereo,
    };

    struct Player {
        pcm: Arc<Vec<f32>>,
        pos: usize,
    }

    impl AudioOutputCallback for Player {
        type FrameType = (f32, Stereo);
        fn on_audio_ready(&mut self, _s: &mut dyn AudioOutputStreamSafe, frames: &mut [(f32, f32)]) -> DataCallbackResult {
            for f in frames.iter_mut() {
                if self.pos + 1 < self.pcm.len() {
                    *f = (self.pcm[self.pos], self.pcm[self.pos + 1]);
                    self.pos += 2;
                } else {
                    *f = (0.0, 0.0);
                }
            }
            if self.pos + 1 >= self.pcm.len() {
                DataCallbackResult::Stop
            } else {
                DataCallbackResult::Continue
            }
        }
    }

    pub struct Output_ {
        stream: AudioStreamAsync<Output, Player>,
    }

    pub fn play(pcm: Arc<Vec<f32>>) -> Result<Output_, String> {
        let mut stream = AudioStreamBuilder::default()
            .set_performance_mode(PerformanceMode::PowerSaving)
            .set_sharing_mode(SharingMode::Shared)
            .set_format::<f32>()
            .set_channel_count::<Stereo>()
            .set_sample_rate(SAMPLE_RATE as i32)
            .set_callback(Player { pcm, pos: 0 })
            .open_stream()
            .map_err(|e| format!("open audio stream: {e:?}"))?;
        stream.start().map_err(|e| format!("start audio stream: {e:?}"))?;
        Ok(Output_ { stream })
    }

    impl Output_ {
        pub fn stop(&mut self) {
            let _ = self.stream.stop();
        }
    }
}

#[cfg(not(target_os = "android"))]
mod imp {
    use super::*;
    pub struct Output_;
    pub fn play(_pcm: Arc<Vec<f32>>) -> Result<Output_, String> {
        Err("audio output is only implemented on Android".into())
    }
    impl Output_ {
        pub fn stop(&mut self) {}
    }
}

pub use imp::{play, Output_ as AudioOutput};
