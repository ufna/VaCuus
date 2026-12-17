// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

#[derive(Clone, Copy)]
struct Rect {
    x: f64,
    y: f64,
    right: f64,
    bottom: f64,
}

fn number(n: &Value, key: &str) -> f64 {
    n[key].as_f64().unwrap_or_default()
}
fn parent(n: &Value) -> Option<usize> {
    n["parent"]
        .as_f64()
        .filter(|x| *x >= 0.)
        .map(|x| x as usize)
}
impl Rect {
    fn from(n: &Value) -> Self {
        let (x, y) = (number(n, "x"), number(n, "y"));
        Self {
            x,
            y,
            right: x + number(n, "width"),
            bottom: y + number(n, "height"),
        }
    }
    fn overlap(self, b: Self) -> Option<[f64; 2]> {
        let w = self.right.min(b.right) - self.x.max(b.x);
        let h = self.bottom.min(b.bottom) - self.y.max(b.y);
        (w > 0.5 && h > 0.5).then_some([w, h])
    }
    fn overflow(self, b: Self) -> [f64; 4] {
        [
            b.x - self.x,
            b.y - self.y,
            self.right - b.right,
            self.bottom - b.bottom,
        ]
        .map(|v| v.max(0.))
    }
}
fn visible(n: &Value) -> bool {
    n["visible"] == true && number(n, "width") > 0. && number(n, "height") > 0.
}

fn layout(nodes: &[Value], size: (u32, u32), issues: &mut Vec<Value>) {
    let viewport = Rect {
        x: 0.,
        y: 0.,
        right: size.0.into(),
        bottom: size.1.into(),
    };
    let mut group = BTreeMap::<Option<usize>, Vec<usize>>::new();
    let mut ignored = vec![false; nodes.len()];
    let mut scroll = vec![[false; 2]; nodes.len()];
    for (i, n) in nodes.iter().enumerate() {
        let p = parent(n);
        ignored[i] = n["ignoreLayout"] == true || p.is_some_and(|p| ignored[p]);
        if let Some(p) = p {
            scroll[i] = [
                scroll[p][0] || nodes[p]["clipX"] == "scroll",
                scroll[p][1] || nodes[p]["clipY"] == "scroll",
            ];
        }
        if ignored[i] || !visible(n) {
            continue;
        }
        let width = number(n, "clipX");
        let height = number(n, "clipY");
        if width > 0.5 || height > 0.5 {
            issues.push(
                json!({"code":"clipped-content","id":n["id"],"index":i,"overflow":[width,height]}),
            );
        }
        if n["id"].is_null() && n["focusable"] != true && n["tag"] != "#text" {
            continue;
        }
        let mut overflow = Rect::from(n).overflow(viewport);
        for (edge, v) in overflow.iter_mut().enumerate() {
            if scroll[i][edge % 2] {
                *v = 0.;
            }
        }
        if overflow.iter().any(|e| *e > 0.5) {
            issues.push(
                json!({"code":"viewport-overflow","id":n["id"],"index":i,"overflow":overflow}),
            );
        }
        // Layered decorative siblings are common. Only infer collisions among
        // interactive siblings. Authors can require any other pair explicitly.
        if n["focusable"] == true && n["disabled"] != true && n["aria-disabled"] != "true" {
            group.entry(p).or_default().push(i);
        }
    }
    for indices in group.values_mut() {
        indices.sort_by(|&a, &b| number(&nodes[a], "x").total_cmp(&number(&nodes[b], "x")));
        for (k, &a) in indices.iter().enumerate() {
            let bounds = Rect::from(&nodes[a]);
            for &b in &indices[k + 1..] {
                if number(&nodes[b], "x") >= bounds.right {
                    break;
                }
                if let Some(area) = bounds.overlap(Rect::from(&nodes[b])) {
                    issues.push(json!({"code":"control-overlap","indices":[a,b],"ids":[nodes[a]["id"],nodes[b]["id"]],"overlap":area}));
                    if issues.len() >= 1024 {
                        return;
                    }
                }
            }
        }
    }
}

fn linear(c: f64) -> f64 {
    let c = c / 255.;
    if c <= 0.04045 {
        c / 12.92
    } else {
        ((c + 0.055) / 1.055).powf(2.4)
    }
}

fn luminance(rgb: [f64; 3]) -> f64 {
    0.2126 * linear(rgb[0]) + 0.7152 * linear(rgb[1]) + 0.0722 * linear(rgb[2])
}

fn rgb(n: &Value) -> [f64; 3] {
    std::array::from_fn(|i| n[i].as_f64().unwrap_or_default())
}

fn contrast(nodes: &[Value], minimum: f64, issues: &mut Vec<Value>) -> Value {
    let (mut measured, mut unknown) = (0, 0);
    for (i, n) in nodes.iter().enumerate() {
        if n["visible"] != true || !label(n, "text") {
            continue;
        }
        let mut current = Some(i);
        let mut owner = Value::Null;
        let mut bg = None;
        while let Some(k) = current {
            let item = &nodes[k];
            if owner.is_null() && item["id"].is_string() {
                owner = item["id"].clone();
            }
            let color = &item["background"];
            if item["decorated"] == true || number(item, "opacity") < 1. {
                break;
            }
            match color[3].as_u64() {
                Some(255) => {
                    bg = Some(rgb(color));
                    break;
                }
                Some(0) => current = parent(item),
                _ => break,
            }
        }
        let Some(bg) = bg else {
            unknown += 1;
            continue;
        };
        let alpha = n["foreground"][3].as_f64().unwrap_or_default() / 255.;
        let fg = rgb(&n["foreground"]);
        let a = luminance(std::array::from_fn(|c| {
            fg[c] * alpha + bg[c] * (1. - alpha)
        }));
        let b = luminance(bg);
        let ratio = (a.max(b) + 0.05) / (a.min(b) + 0.05);
        measured += 1;
        if ratio < minimum {
            issues.push(json!({"code":"low-contrast","id":owner,"index":i,"ratio":(ratio*100.).round()/100.,"minimum":minimum}));
        }
    }
    json!({"minimum":minimum,"measured":measured,"unknown":unknown})
}

pub fn inspect(report: &mut Value, a: &Preview, issues: &mut Vec<Value>) {
    let Some(nodes) = report["elements"].as_array() else {
        return;
    };
    if a.layout {
        layout(nodes, a.size, issues);
    }
    for (pairs, inside) in [(&a.no_overlap, false), (&a.inside, true)] {
        for (first, second) in pairs {
            let find = |id: &str| {
                nodes
                    .iter()
                    .find(|n| n["id"] == id && visible(n))
                    .map(Rect::from)
            };
            if let (Some(x), Some(y)) = (find(first), find(second)) {
                if inside {
                    let overflow = x.overflow(y);
                    if overflow.iter().any(|d| *d > 0.5) {
                        issues.push(json!({"code":"outside-container","ids":[first,second],"overflow":overflow}));
                    }
                } else if let Some(area) = x.overlap(y) {
                    issues.push(json!({"code":"overlap","ids":[first,second],"overlap":area}));
                }
            } else {
                issues.push(json!({"code":"missing-layout-target","ids":[first,second]}));
            }
        }
    }
    if let Some(threshold) = a.contrast {
        report["contrast"] = contrast(nodes, threshold, issues);
    }
    if report["flashTransitions"].as_u64().unwrap_or(0) > 6 {
        issues.push(json!({"code":"rapid-luminance-changes","transitions":report["flashTransitions"],"tick":report["flashPeakTick"]}));
    }
}

pub fn pair(s: &str) -> Result<(String, String)> {
    let (a, b) = s.split_once(',').context("use id,id")?;
    ensure!(
        !a.is_empty() && !b.is_empty() && !b.contains(',') && a != b,
        "use two distinct ids"
    );
    Ok((a.into(), b.into()))
}

// Machado, Oliveira & Fernandes (2009), severity 1, applied to linear RGB.
// https://www.inf.ufrgs.br/~oliveira/pubs_files/CVD_Simulation/CVD_Simulation.html
pub fn simulate(data: &mut [u8], mode: &str) {
    for px in data.as_chunks_mut::<4>().0 {
        let [r, g, b] = std::array::from_fn(|i| linear(px[i].into()));
        let y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        let out = match mode {
            "protan" => [
                0.152286 * r + 1.052583 * g - 0.204868 * b,
                0.114503 * r + 0.786281 * g + 0.099216 * b,
                -0.003882 * r - 0.048116 * g + 1.051998 * b,
            ],
            "deutan" => [
                0.367322 * r + 0.860646 * g - 0.227968 * b,
                0.280085 * r + 0.672501 * g + 0.047413 * b,
                -0.011820 * r + 0.042940 * g + 0.968881 * b,
            ],
            "tritan" => [
                1.255528 * r - 0.076749 * g - 0.178779 * b,
                -0.078411 * r + 0.930809 * g + 0.147602 * b,
                0.004733 * r + 0.691367 * g + 0.303900 * b,
            ],
            _ => [y, y, y],
        };
        for i in 0..3 {
            let v = out[i];
            let encoded = if v <= 0.0031308 {
                12.92 * v
            } else {
                1.055 * v.powf(1. / 2.4) - 0.055
            };
            px[i] = (encoded * 255.).round() as u8;
        }
    }
}
