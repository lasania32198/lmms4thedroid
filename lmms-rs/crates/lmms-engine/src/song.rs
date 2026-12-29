use crate::instruments::{self, Instrument};
use crate::TICKS_PER_BEAT;
use lmms_project::{Project, Track, TrackKind};

struct Event {
    tick: f64,
    on: bool,
    key: i32,
    vel: f32,
}

struct Channel {
    inst: Box<dyn Instrument + Send>,
    events: Vec<Event>,
    next: usize,
    gain_l: f32,
    gain_r: f32,
}

pub struct Song {
    sample_rate: f32,
    bpm: f32,
    master: f32,
    channels: Vec<Channel>,
    /// Song length in ticks (end of the last note).
    pub length_ticks: f64,
}

fn gather(tracks: &[Track], sr: f32, out: &mut Vec<Channel>, any_solo: bool) {
    for t in tracks {
        if matches!(t.kind, TrackKind::Instrument) {
            if let Some(inst) = &t.instrument {
                if t.muted || (any_solo && !t.solo) {
                    continue;
                }
                let mut events = Vec::new();
                for p in &t.patterns {
                    for n in &p.notes {
                        let start = (p.pos + n.pos) as f64;
                        events.push(Event { tick: start, on: true, key: n.key, vel: n.vol as f32 / 100.0 });
                        events.push(Event { tick: start + n.len.max(1) as f64, on: false, key: n.key, vel: 0.0 });
                    }
                }
                events.sort_by(|a, b| a.tick.partial_cmp(&b.tick).unwrap().then(a.on.cmp(&b.on)));
                let vol = t.volume / 100.0;
                let pan = (t.pan / 100.0).clamp(-1.0, 1.0);
                out.push(Channel {
                    inst: instruments::create(&inst.plugin, sr),
                    events,
                    next: 0,
                    gain_l: vol * (1.0 - pan.max(0.0)),
                    gain_r: vol * (1.0 + pan.min(0.0)),
                });
            }
        }
        gather(&t.sub_tracks, sr, out, any_solo);
    }
}

fn has_solo(tracks: &[Track]) -> bool {
    tracks.iter().any(|t| t.solo || has_solo(&t.sub_tracks))
}

impl Song {
    pub fn from_project(p: &Project, sample_rate: f32) -> Song {
        let mut channels = Vec::new();
        gather(&p.tracks, sample_rate, &mut channels, has_solo(&p.tracks));
        let length_ticks = channels
            .iter()
            .flat_map(|c| c.events.iter().map(|e| e.tick))
            .fold(0.0, f64::max);
        Song {
            sample_rate,
            bpm: p.bpm.max(1) as f32,
            master: p.master_volume / 100.0,
            channels,
            length_ticks,
        }
    }

    pub fn duration_secs(&self) -> f32 {
        (self.length_ticks / TICKS_PER_BEAT) as f32 * 60.0 / self.bpm
    }

    /// Render the whole song (plus `tail` seconds) to interleaved stereo f32.
    pub fn render(&mut self, tail: f32) -> Vec<f32> {
        let total = ((self.duration_secs() + tail) * self.sample_rate) as usize;
        let mut out = vec![0.0f32; total * 2];
        let ticks_per_sample = self.bpm as f64 / 60.0 * TICKS_PER_BEAT / self.sample_rate as f64;
        const BLOCK: usize = 64;
        let mut pos = 0usize;
        let mut buf = [0.0f32; BLOCK * 2];
        while pos < total {
            let n = BLOCK.min(total - pos);
            let end_tick = (pos + n) as f64 * ticks_per_sample;
            for ch in self.channels.iter_mut() {
                // Events are quantised to block boundaries (1.3 ms at 48 kHz).
                while ch.next < ch.events.len() && ch.events[ch.next].tick < end_tick {
                    let e = &ch.events[ch.next];
                    if e.on {
                        ch.inst.note_on(e.key, e.vel);
                    } else {
                        ch.inst.note_off(e.key);
                    }
                    ch.next += 1;
                }
                buf[..n * 2].fill(0.0);
                ch.inst.render(&mut buf[..n * 2]);
                for i in 0..n {
                    out[(pos + i) * 2] += buf[i * 2] * ch.gain_l * self.master;
                    out[(pos + i) * 2 + 1] += buf[i * 2 + 1] * ch.gain_r * self.master;
                }
            }
            pos += n;
        }
        out
    }
}
