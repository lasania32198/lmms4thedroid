//! Desktop-style main window (menu bar, transport, track list) built with plain gpui.

use crate::audio::{self, AudioOutput};
use gpui::{div, prelude::*, rgb, Context, IntoElement, MouseButton, Render, Window};
use lmms_project::Project;
use std::sync::Arc;

const DEMO: &[u8] = include_bytes!("../../../../data/projects/demos/DnB.mmpz");

const BG: u32 = 0x1c1f24;
const PANEL: u32 = 0x262a31;
const PANEL_HI: u32 = 0x323843;
const TEXT: u32 = 0xe6e9ee;
const SUB: u32 = 0x9aa3b0;
const GREEN: u32 = 0x39c57a;
const RED: u32 = 0xe5534b;

pub struct MainView {
    project: Option<Project>,
    status: String,
    pcm: Option<Arc<Vec<f32>>>,
    out: Option<AudioOutput>,
}

impl MainView {
    pub fn new() -> Self {
        match lmms_project::load_bytes(DEMO) {
            Ok(p) => Self { status: format!("Loaded demo: {} tracks, {} BPM", p.tracks.len(), p.bpm), project: Some(p), pcm: None, out: None },
            Err(e) => Self { status: format!("Load failed: {e}"), project: None, pcm: None, out: None },
        }
    }

    fn play(&mut self) {
        if let Some(mut o) = self.out.take() {
            o.stop();
        }
        let Some(p) = &self.project else { return };
        if self.pcm.is_none() {
            let mut song = lmms_engine::Song::from_project(p, audio::SAMPLE_RATE as f32);
            self.pcm = Some(Arc::new(song.render(1.0)));
        }
        match audio::play(self.pcm.clone().unwrap()) {
            Ok(o) => {
                self.out = Some(o);
                self.status = "Playing".into();
            }
            Err(e) => self.status = e,
        }
    }

    fn stop(&mut self) {
        if let Some(mut o) = self.out.take() {
            o.stop();
        }
        self.status = "Stopped".into();
    }
}

fn menu(label: &str) -> impl IntoElement {
    div().px_3().py_1().text_sm().text_color(rgb(TEXT)).child(label.to_string())
}

impl Render for MainView {
    fn render(&mut self, _window: &mut Window, cx: &mut Context<Self>) -> impl IntoElement {
        let tracks: Vec<(String, String)> = self
            .project
            .as_ref()
            .map(|p| {
                p.tracks
                    .iter()
                    .map(|t| {
                        let inst = t.instrument.as_ref().map(|i| i.plugin.clone()).unwrap_or_else(|| format!("{:?}", t.kind));
                        (t.name.clone(), inst)
                    })
                    .collect()
            })
            .unwrap_or_default();

        div()
            .flex()
            .flex_col()
            .size_full()
            .bg(rgb(BG))
            .text_color(rgb(TEXT))
            // Menu bar
            .child(
                div()
                    .flex()
                    .flex_row()
                    .bg(rgb(PANEL))
                    .child(menu("File"))
                    .child(menu("Edit"))
                    .child(menu("Tools"))
                    .child(menu("Help")),
            )
            // Transport bar
            .child(
                div()
                    .flex()
                    .flex_row()
                    .items_center()
                    .gap_3()
                    .px_3()
                    .py_2()
                    .bg(rgb(PANEL_HI))
                    .child(
                        div()
                            .px_5()
                            .py_2()
                            .rounded_md()
                            .bg(rgb(GREEN))
                            .text_color(rgb(BG))
                            .child("Play")
                            .on_mouse_down(MouseButton::Left, cx.listener(|this, _e, _w, cx| {
                                this.play();
                                cx.notify();
                            })),
                    )
                    .child(
                        div()
                            .px_5()
                            .py_2()
                            .rounded_md()
                            .bg(rgb(RED))
                            .text_color(rgb(BG))
                            .child("Stop")
                            .on_mouse_down(MouseButton::Left, cx.listener(|this, _e, _w, cx| {
                                this.stop();
                                cx.notify();
                            })),
                    )
                    .child(div().text_sm().text_color(rgb(SUB)).child(self.status.clone())),
            )
            // Track list
            .child(
                div().flex().flex_col().flex_1().p_2().gap_1().children(tracks.into_iter().map(|(name, inst)| {
                    div()
                        .flex()
                        .flex_row()
                        .justify_between()
                        .px_3()
                        .py_1()
                        .rounded_sm()
                        .bg(rgb(PANEL))
                        .child(div().text_sm().child(name))
                        .child(div().text_sm().text_color(rgb(SUB)).child(inst))
                })),
            )
    }
}
