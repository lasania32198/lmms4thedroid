//! Built-in instruments. Every instrument is a polyphonic voice allocator that
//! renders additively into a stereo block.

pub fn midi_to_hz(key: f32) -> f32 {
    440.0 * 2f32.powf((key - 69.0) / 12.0)
}

pub trait Instrument {
    fn note_on(&mut self, key: i32, velocity: f32);
    fn note_off(&mut self, key: i32);
    /// Add output into `out` (interleaved L,R).
    fn render(&mut self, out: &mut [f32]);
}

/// Build the instrument for a project plugin name. Unported plugins fall back to
/// a basic synth so old projects still make sound instead of failing.
pub fn create(plugin: &str, sample_rate: f32) -> Box<dyn Instrument + Send> {
    match plugin {
        "kicker" => Box::new(Kicker::new(sample_rate)),
        _ => Box::new(PolySynth::new(sample_rate, Wave::Saw)),
    }
}

#[derive(Clone, Copy)]
pub enum Wave {
    Sine,
    Saw,
    Square,
}

struct Voice {
    key: i32,
    phase: f32,
    freq: f32,
    vel: f32,
    env: f32,
    releasing: bool,
}

pub struct PolySynth {
    sr: f32,
    wave: Wave,
    voices: Vec<Voice>,
}

impl PolySynth {
    pub fn new(sr: f32, wave: Wave) -> Self {
        Self { sr, wave, voices: Vec::new() }
    }
}

impl Instrument for PolySynth {
    fn note_on(&mut self, key: i32, velocity: f32) {
        if self.voices.len() >= 32 {
            self.voices.remove(0);
        }
        self.voices.push(Voice { key, phase: 0.0, freq: midi_to_hz(key as f32), vel: velocity, env: 0.0, releasing: false });
    }
    fn note_off(&mut self, key: i32) {
        for v in self.voices.iter_mut().filter(|v| v.key == key && !v.releasing) {
            v.releasing = true;
        }
    }
    fn render(&mut self, out: &mut [f32]) {
        let attack = 1.0 / (0.003 * self.sr);
        let release = 1.0 / (0.08 * self.sr);
        let wave = self.wave;
        let sr = self.sr;
        for v in self.voices.iter_mut() {
            for f in out.chunks_exact_mut(2) {
                if v.releasing {
                    v.env -= release;
                } else if v.env < 1.0 {
                    v.env = (v.env + attack).min(1.0);
                }
                if v.env <= 0.0 {
                    break;
                }
                let s = match wave {
                    Wave::Sine => (v.phase * std::f32::consts::TAU).sin(),
                    Wave::Saw => 2.0 * v.phase - 1.0,
                    Wave::Square => if v.phase < 0.5 { 1.0 } else { -1.0 },
                };
                let a = s * v.env * v.vel * 0.25;
                f[0] += a;
                f[1] += a;
                v.phase += v.freq / sr;
                if v.phase >= 1.0 {
                    v.phase -= 1.0;
                }
            }
        }
        self.voices.retain(|v| !(v.releasing && v.env <= 0.0));
    }
}

/// Kick drum: a sine with an exponential pitch drop and an amplitude decay
/// (the same idea as LMMS's Kicker).
pub struct Kicker {
    sr: f32,
    hits: Vec<(f32, f32, f32)>, // (time since hit s, phase, velocity)
}

impl Kicker {
    pub fn new(sr: f32) -> Self {
        Self { sr, hits: Vec::new() }
    }
}

impl Instrument for Kicker {
    fn note_on(&mut self, _key: i32, velocity: f32) {
        self.hits.push((0.0, 0.0, velocity));
    }
    fn note_off(&mut self, _key: i32) {}
    fn render(&mut self, out: &mut [f32]) {
        let dt = 1.0 / self.sr;
        for h in self.hits.iter_mut() {
            for f in out.chunks_exact_mut(2) {
                let freq = 50.0 + 150.0 * (-h.0 * 35.0).exp();
                let amp = (-h.0 * 9.0).exp();
                let a = (h.1 * std::f32::consts::TAU).sin() * amp * h.2 * 0.8;
                f[0] += a;
                f[1] += a;
                h.1 = (h.1 + freq * dt).fract();
                h.0 += dt;
            }
        }
        self.hits.retain(|h| h.0 < 0.6);
    }
}
