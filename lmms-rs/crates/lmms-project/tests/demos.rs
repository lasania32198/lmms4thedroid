use std::path::PathBuf;

fn demo_dir() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../data/projects")
}

fn collect(dir: &std::path::Path, out: &mut Vec<PathBuf>) {
    if let Ok(rd) = std::fs::read_dir(dir) {
        for e in rd.flatten() {
            let p = e.path();
            if p.is_dir() {
                collect(&p, out);
            } else if matches!(p.extension().and_then(|e| e.to_str()), Some("mmp" | "mmpz")) {
                out.push(p);
            }
        }
    }
}

#[test]
fn all_bundled_projects_load() {
    let mut files = Vec::new();
    collect(&demo_dir(), &mut files);
    assert!(files.len() > 10, "expected bundled demo projects, found {}", files.len());
    let mut failed = Vec::new();
    for f in &files {
        match lmms_project::load(f) {
            Ok(p) => assert!(p.bpm > 0 && !p.tracks.is_empty(), "{f:?} looks empty"),
            Err(e) => failed.push(format!("{f:?}: {e}")),
        }
    }
    assert!(failed.is_empty(), "failed:\n{}", failed.join("\n"));
}

#[test]
fn inflate_stored_and_fixed() {
    // zlib: "hello" with fixed huffman
    let z = [0x78, 0x9c, 0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x07, 0x00, 0x06, 0x2c, 0x02, 0x15];
    assert_eq!(lmms_project::inflate::zlib_decompress(&z).unwrap(), b"hello");
}
