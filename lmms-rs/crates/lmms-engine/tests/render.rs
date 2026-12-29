use lmms_engine::Song;

#[test]
fn demo_renders_audible_finite_audio() {
    let p = lmms_project::load(concat!(env!("CARGO_MANIFEST_DIR"), "/../../../data/projects/demos/DnB.mmpz")).unwrap();
    let mut song = Song::from_project(&p, 22050.0);
    assert!(song.duration_secs() > 1.0);
    let pcm = song.render(0.5);
    assert!(pcm.iter().all(|s| s.is_finite()));
    let peak = pcm.iter().fold(0.0f32, |m, s| m.max(s.abs()));
    assert!(peak > 0.01, "silent render, peak {peak}");
}
