//! Typed view over the LMMS project tree. The full XML tree is kept in
//! `Project::root` so nothing is lost for plugins we do not model yet.

use crate::xml::Element;
use crate::Error;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum TrackKind {
    Instrument,
    Beat, // BB track
    Sample,
    Event,
    Automation,
    Controller,
    Hidden,
    Pattern,
    Unknown(i32),
}

impl TrackKind {
    fn from_i32(v: i32) -> Self {
        match v {
            0 => TrackKind::Instrument,
            1 => TrackKind::Beat,
            2 => TrackKind::Sample,
            3 => TrackKind::Event,
            4 => TrackKind::Automation,
            5 => TrackKind::Hidden,
            6 => TrackKind::Pattern,
            n => TrackKind::Unknown(n),
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
pub struct Note {
    pub key: i32,
    pub vol: i32,
    pub pan: i32,
    pub pos: i32,
    pub len: i32,
}

#[derive(Debug, Clone)]
pub struct Pattern {
    pub name: String,
    pub pos: i32,
    pub steps: i32,
    pub muted: bool,
    pub notes: Vec<Note>,
}

#[derive(Debug, Clone)]
pub struct Instrument {
    /// Plugin identifier, e.g. `tripleoscillator`, `zynaddsubfx`, `audiofileprocessor`.
    pub plugin: String,
    /// Raw plugin settings, so a future engine can interpret them.
    pub settings: Element,
}

#[derive(Debug, Clone)]
pub struct Effect {
    pub plugin: String,
    pub name: String,
    pub enabled: bool,
    pub wet: f32,
    pub settings: Element,
}

#[derive(Debug, Clone)]
pub struct Track {
    pub name: String,
    pub kind: TrackKind,
    pub muted: bool,
    pub solo: bool,
    pub volume: f32,
    pub pan: f32,
    pub mixer_channel: i32,
    pub instrument: Option<Instrument>,
    pub effects: Vec<Effect>,
    pub patterns: Vec<Pattern>,
    /// Tracks nested inside a Beat/Bassline track (its own trackcontainer).
    pub sub_tracks: Vec<Track>,
    pub element: Element,
}

#[derive(Debug, Clone)]
pub struct MixerChannel {
    pub num: i32,
    pub name: String,
    pub volume: f32,
    pub muted: bool,
    pub effects: Vec<Effect>,
}

#[derive(Debug, Clone)]
pub struct Project {
    pub creator_version: String,
    pub file_version: i32,
    pub bpm: i32,
    pub time_sig: (i32, i32),
    pub master_volume: f32,
    pub master_pitch: i32,
    pub tracks: Vec<Track>,
    pub mixer: Vec<MixerChannel>,
    pub root: Element,
}

fn effects_of(chain: &Element) -> Vec<Effect> {
    chain
        .children_named("effect")
        .map(|e| Effect {
            plugin: e.attr("name").unwrap_or("").to_string(),
            name: e.attr("name").unwrap_or("").to_string(),
            enabled: e.attr_bool("on"),
            wet: e.attr_f32("wet", 1.0),
            settings: e.clone(),
        })
        .collect()
}

fn parse_track(t: &Element) -> Track {
    let kind = TrackKind::from_i32(t.attr_i32("type", -1));
    let inst_track = t.child("instrumenttrack");
    let instrument = inst_track.and_then(|it| it.child("instrument")).map(|i| Instrument {
        plugin: i.attr("name").unwrap_or("").to_string(),
        settings: i.clone(),
    });
    let effects = inst_track
        .and_then(|it| it.child("fxchain"))
        .map(effects_of)
        .unwrap_or_default();
    let patterns = t
        .children_named("pattern")
        .map(|p| Pattern {
            name: p.attr("name").unwrap_or("").to_string(),
            pos: p.attr_i32("pos", 0),
            steps: p.attr_i32("steps", 16),
            muted: p.attr_bool("muted"),
            notes: p
                .children_named("note")
                .map(|n| Note {
                    key: n.attr_i32("key", 0),
                    vol: n.attr_i32("vol", 100),
                    pan: n.attr_i32("pan", 0),
                    pos: n.attr_i32("pos", 0),
                    len: n.attr_i32("len", 0),
                })
                .collect(),
        })
        .collect();
    Track {
        name: t.attr("name").unwrap_or("").to_string(),
        kind,
        muted: t.attr_bool("muted"),
        solo: t.attr_bool("solo"),
        volume: inst_track.map(|i| i.attr_f32("vol", 100.0)).unwrap_or(100.0),
        pan: inst_track.map(|i| i.attr_f32("pan", 0.0)).unwrap_or(0.0),
        mixer_channel: inst_track.map(|i| i.attr_i32("mixch", i.attr_i32("fxch", 0))).unwrap_or(0),
        instrument,
        effects,
        patterns,
        sub_tracks: t
            .child("bbtrack")
            .and_then(|b| b.child("trackcontainer"))
            .map(|tc| tc.children_named("track").map(parse_track).collect())
            .unwrap_or_default(),
        element: t.clone(),
    }
}

impl Project {
    pub fn from_element(root: Element) -> Result<Project, Error> {
        if root.name != "lmms-project" {
            return Err(Error::Format("root element is not <lmms-project>"));
        }
        let head = root.child("head");
        let song = root.child("song");
        let tracks = song
            .and_then(|s| s.child("trackcontainer"))
            .map(|tc| tc.children_named("track").map(parse_track).collect())
            .unwrap_or_default();
        // Renamed from <fxmixer>/<fxchannel> to <mixer>/<mixerchannel> in LMMS 1.3.
        let mixer_el = song.and_then(|s| s.child("mixer").or_else(|| s.child("fxmixer")));
        let mixer = mixer_el
            .map(|m| {
                m.children
                    .iter()
                    .filter(|c| c.name == "mixerchannel" || c.name == "fxchannel")
                    .map(|c| MixerChannel {
                        num: c.attr_i32("num", 0),
                        name: c.attr("name").unwrap_or("").to_string(),
                        volume: c.attr_f32("volume", 1.0),
                        muted: c.attr_bool("muted"),
                        effects: c.child("fxchain").map(effects_of).unwrap_or_default(),
                    })
                    .collect()
            })
            .unwrap_or_default();
        Ok(Project {
            creator_version: root.attr("creatorversion").unwrap_or("").to_string(),
            file_version: root.attr_i32("version", 0),
            bpm: head.map(|h| h.attr_i32("bpm", 140)).unwrap_or(140),
            time_sig: head
                .map(|h| (h.attr_i32("timesig_numerator", 4), h.attr_i32("timesig_denominator", 4)))
                .unwrap_or((4, 4)),
            master_volume: head
                .and_then(|h| h.child("mastervol"))
                .map(|m| m.attr_f32("value", 100.0))
                .unwrap_or(100.0),
            master_pitch: head.map(|h| h.attr_i32("masterpitch", 0)).unwrap_or(0),
            tracks,
            mixer,
            root,
        })
    }

    /// All distinct instrument plugin names used, with usage counts.
    pub fn instrument_usage(&self) -> Vec<(String, usize)> {
        fn walk(ts: &[Track], v: &mut Vec<(String, usize)>) {
            for t in ts {
                if let Some(i) = &t.instrument {
                    match v.iter_mut().find(|(n, _)| *n == i.plugin) {
                        Some(e) => e.1 += 1,
                        None => v.push((i.plugin.clone(), 1)),
                    }
                }
                walk(&t.sub_tracks, v);
            }
        }
        let mut v = Vec::new();
        walk(&self.tracks, &mut v);
        v
    }
}
