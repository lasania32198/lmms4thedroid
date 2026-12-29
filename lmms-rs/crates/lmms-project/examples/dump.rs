fn main() {
    for a in std::env::args().skip(1) {
        match lmms_project::load(&a) {
            Ok(p) => {
                println!("{a}: LMMS {} v{} bpm {} tracks {}", p.creator_version, p.file_version, p.bpm, p.tracks.len());
                for (n, c) in p.instrument_usage() {
                    println!("   {n} x{c}");
                }
            }
            Err(e) => println!("{a}: ERROR {e}"),
        }
    }
}
