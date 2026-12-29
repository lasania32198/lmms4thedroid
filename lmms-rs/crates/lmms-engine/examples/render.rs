fn main() {
    let a: Vec<String> = std::env::args().collect();
    let p = lmms_project::load(&a[1]).expect("load");
    let mut s = lmms_engine::Song::from_project(&p, 44100.0);
    let pcm = s.render(1.0);
    lmms_engine::wav::write_wav(&a[2], &pcm, 44100).expect("write");
    println!("rendered {:.1}s", pcm.len() as f32 / 2.0 / 44100.0);
}
