//! Small, forgiving XML parser sufficient for LMMS project files (std only).

#[derive(Debug, Clone, Default, PartialEq)]
pub struct Element {
    pub name: String,
    pub attrs: Vec<(String, String)>,
    pub children: Vec<Element>,
    pub text: String,
}

impl Element {
    pub fn attr(&self, key: &str) -> Option<&str> {
        self.attrs.iter().find(|(k, _)| k == key).map(|(_, v)| v.as_str())
    }
    pub fn attr_f32(&self, key: &str, default: f32) -> f32 {
        self.attr(key).and_then(|v| v.trim().parse().ok()).unwrap_or(default)
    }
    pub fn attr_i32(&self, key: &str, default: i32) -> i32 {
        self.attr(key)
            .and_then(|v| v.trim().parse::<i32>().ok().or_else(|| v.trim().parse::<f64>().ok().map(|f| f as i32)))
            .unwrap_or(default)
    }
    pub fn attr_bool(&self, key: &str) -> bool {
        self.attr_i32(key, 0) != 0
    }
    pub fn child(&self, name: &str) -> Option<&Element> {
        self.children.iter().find(|c| c.name == name)
    }
    pub fn children_named<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a Element> {
        self.children.iter().filter(move |c| c.name == name)
    }
}

#[derive(Debug)]
pub struct XmlError {
    pub msg: &'static str,
    pub offset: usize,
}

impl std::fmt::Display for XmlError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "XML error at byte {}: {}", self.offset, self.msg)
    }
}
impl std::error::Error for XmlError {}

pub fn unescape(s: &str) -> String {
    if !s.contains('&') {
        return s.to_string();
    }
    let mut out = String::with_capacity(s.len());
    let mut rest = s;
    while let Some(i) = rest.find('&') {
        out.push_str(&rest[..i]);
        rest = &rest[i..];
        match rest.find(';') {
            Some(j) if j <= 10 => {
                let ent = &rest[1..j];
                let rep = match ent {
                    "lt" => Some('<'),
                    "gt" => Some('>'),
                    "amp" => Some('&'),
                    "quot" => Some('"'),
                    "apos" => Some('\''),
                    _ if ent.starts_with("#x") => u32::from_str_radix(&ent[2..], 16).ok().and_then(char::from_u32),
                    _ if ent.starts_with('#') => ent[1..].parse().ok().and_then(char::from_u32),
                    _ => None,
                };
                match rep {
                    Some(c) => {
                        out.push(c);
                        rest = &rest[j + 1..];
                    }
                    None => {
                        out.push('&');
                        rest = &rest[1..];
                    }
                }
            }
            _ => {
                out.push('&');
                rest = &rest[1..];
            }
        }
    }
    out.push_str(rest);
    out
}

struct P<'a> {
    s: &'a [u8],
    src: &'a str,
    i: usize,
}

impl<'a> P<'a> {
    fn err<T>(&self, msg: &'static str) -> Result<T, XmlError> {
        Err(XmlError { msg, offset: self.i })
    }
    fn starts(&self, p: &str) -> bool {
        self.s[self.i..].starts_with(p.as_bytes())
    }
    fn ws(&mut self) {
        while self.i < self.s.len() && self.s[self.i].is_ascii_whitespace() {
            self.i += 1;
        }
    }
    fn skip_until(&mut self, end: &str) -> Result<(), XmlError> {
        match self.src[self.i..].find(end) {
            Some(p) => {
                self.i += p + end.len();
                Ok(())
            }
            None => self.err("unterminated construct"),
        }
    }
    fn name(&mut self) -> Result<String, XmlError> {
        let st = self.i;
        while self.i < self.s.len() && !matches!(self.s[self.i], b' ' | b'\t' | b'\r' | b'\n' | b'=' | b'>' | b'/') {
            self.i += 1;
        }
        if st == self.i {
            return self.err("expected name");
        }
        Ok(self.src[st..self.i].to_string())
    }
    /// Skip prolog items / comments at the current position.
    fn misc(&mut self) -> Result<(), XmlError> {
        loop {
            self.ws();
            if self.starts("<?") {
                self.skip_until("?>")?;
            } else if self.starts("<!--") {
                self.skip_until("-->")?;
            } else if self.starts("<!DOCTYPE") {
                // DOCTYPE may contain an internal subset in [...]
                let mut depth = 0;
                while self.i < self.s.len() {
                    match self.s[self.i] {
                        b'[' => depth += 1,
                        b']' => depth -= 1,
                        b'>' if depth <= 0 => {
                            self.i += 1;
                            break;
                        }
                        _ => {}
                    }
                    self.i += 1;
                }
            } else {
                return Ok(());
            }
        }
    }
    fn element(&mut self) -> Result<Element, XmlError> {
        if self.i >= self.s.len() || self.s[self.i] != b'<' {
            return self.err("expected '<'");
        }
        self.i += 1;
        let mut el = Element { name: self.name()?, ..Default::default() };
        loop {
            self.ws();
            match self.s.get(self.i) {
                None => return self.err("unexpected end in tag"),
                Some(b'/') => {
                    self.i += 1;
                    if self.s.get(self.i) != Some(&b'>') {
                        return self.err("expected '>'");
                    }
                    self.i += 1;
                    return Ok(el);
                }
                Some(b'>') => {
                    self.i += 1;
                    break;
                }
                _ => {
                    let k = self.name()?;
                    self.ws();
                    if self.s.get(self.i) != Some(&b'=') {
                        return self.err("expected '='");
                    }
                    self.i += 1;
                    self.ws();
                    let q = match self.s.get(self.i) {
                        Some(&q) if q == b'"' || q == b'\'' => q,
                        _ => return self.err("expected quote"),
                    };
                    self.i += 1;
                    let st = self.i;
                    while self.i < self.s.len() && self.s[self.i] != q {
                        self.i += 1;
                    }
                    if self.i >= self.s.len() {
                        return self.err("unterminated attribute");
                    }
                    el.attrs.push((k, unescape(&self.src[st..self.i])));
                    self.i += 1;
                }
            }
        }
        // content
        loop {
            if self.i >= self.s.len() {
                return self.err("unexpected end of document");
            }
            if self.starts("</") {
                self.i += 2;
                let n = self.name()?;
                if n != el.name {
                    return self.err("mismatched closing tag");
                }
                self.ws();
                if self.s.get(self.i) != Some(&b'>') {
                    return self.err("expected '>'");
                }
                self.i += 1;
                el.text = el.text.trim().to_string();
                return Ok(el);
            } else if self.starts("<!--") {
                self.skip_until("-->")?;
            } else if self.starts("<![CDATA[") {
                self.i += 9;
                let st = self.i;
                self.skip_until("]]>")?;
                el.text.push_str(&self.src[st..self.i - 3]);
            } else if self.starts("<?") {
                self.skip_until("?>")?;
            } else if self.s[self.i] == b'<' {
                el.children.push(self.element()?);
            } else {
                let st = self.i;
                while self.i < self.s.len() && self.s[self.i] != b'<' {
                    self.i += 1;
                }
                el.text.push_str(&unescape(&self.src[st..self.i]));
            }
        }
    }
}

pub fn parse(src: &str) -> Result<Element, XmlError> {
    let mut p = P { s: src.as_bytes(), src, i: 0 };
    p.misc()?;
    p.element()
}
