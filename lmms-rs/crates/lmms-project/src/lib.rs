//! Reader for LMMS project files (`.mmp` plain XML, `.mmpz` = 4-byte big-endian
//! length + zlib-compressed XML). Dependency-free so it builds anywhere.

pub mod inflate;
pub mod model;
pub mod xml;

pub use model::*;
pub use xml::Element;

#[derive(Debug)]
pub enum Error {
    Io(std::io::Error),
    Inflate(inflate::InflateError),
    Xml(xml::XmlError),
    Format(&'static str),
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Error::Io(e) => write!(f, "I/O error: {e}"),
            Error::Inflate(e) => write!(f, "decompression error: {}", e.0),
            Error::Xml(e) => write!(f, "{e}"),
            Error::Format(m) => write!(f, "not an LMMS project: {m}"),
        }
    }
}
impl std::error::Error for Error {}
impl From<std::io::Error> for Error {
    fn from(e: std::io::Error) -> Self {
        Error::Io(e)
    }
}
impl From<xml::XmlError> for Error {
    fn from(e: xml::XmlError) -> Self {
        Error::Xml(e)
    }
}
impl From<inflate::InflateError> for Error {
    fn from(e: inflate::InflateError) -> Self {
        Error::Inflate(e)
    }
}

/// Turn raw file bytes into XML text, detecting compression.
pub fn bytes_to_xml(data: &[u8]) -> Result<String, Error> {
    let raw: Vec<u8> = if data.iter().find(|b| !b.is_ascii_whitespace()) == Some(&b'<') {
        data.to_vec()
    } else if data.len() > 6 {
        // LMMS (qCompress): 4-byte big-endian uncompressed size, then zlib.
        inflate::zlib_decompress(&data[4..])?
    } else {
        return Err(Error::Format("file too short"));
    };
    Ok(String::from_utf8_lossy(&raw).into_owned())
}

pub fn load_bytes(data: &[u8]) -> Result<Project, Error> {
    let root = xml::parse(&bytes_to_xml(data)?)?;
    Project::from_element(root)
}

pub fn load(path: impl AsRef<std::path::Path>) -> Result<Project, Error> {
    load_bytes(&std::fs::read(path)?)
}
