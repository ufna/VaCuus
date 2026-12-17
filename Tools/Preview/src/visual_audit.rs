// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;
use base64::Engine;
use std::ffi::OsString;

#[derive(Parser)]
#[command(
    name = "vacuus audit",
    about = "Audit trusted RML or a Preview batch matrix. Prints JSON and writes screenshots, findings and crops."
)]
pub(super) struct Audit {
    /// Document or batch .json manifest
    input: PathBuf,
    /// New or empty output directory
    #[arg(long, short)]
    out: PathBuf,
    /// Visible container or image ID allowed to repeat icons (repeatable)
    #[arg(long)]
    allow_repeat: Vec<String>,
    /// Container or element ID exempt from visual checks (repeatable)
    #[arg(long)]
    ignore: Vec<String>,
    /// Minimum out-and-back excursion in physical pixels
    #[arg(long, default_value_t = 4.)]
    min_excursion: f64,
    /// Fail above this absolute change of speed in px/tick²
    #[arg(long)]
    max_acceleration: Option<f64>,
    /// Fail above this absolute change of acceleration in px/tick³
    #[arg(long)]
    max_jerk: Option<f64>,
    /// Record per-element performance counters for a future baseline
    #[arg(long)]
    profile: bool,
    /// JSON per-element limits and optional previous raw Preview report
    #[arg(long)]
    budget: Option<PathBuf>,
    /// Repeat every case with long, RTL and CJK stress text
    #[arg(long)]
    locale_matrix: bool,
    /// Exclude an entrance animation from per-tick checks
    #[arg(long,default_value_t=0,value_parser=clap::value_parser!(u32).range(0..=3600))]
    motion_from: u32,
    /// Also fail on renderer warnings
    #[arg(long)]
    strict: bool,
    /// Skip generic Preview layout checks, e.g. for deliberate bleed
    #[arg(long)]
    no_layout: bool,
    /// Single-document viewport, e.g. 1920x1080
    #[arg(long)]
    size: Option<String>,
    #[arg(long)]
    frame: Option<u32>,
    #[arg(long)]
    dpi: Option<f32>,
    #[arg(long)]
    root: Option<PathBuf>,
    #[arg(long)]
    data: Option<PathBuf>,
    #[arg(long)]
    scenario: Option<PathBuf>,
    #[arg(long)]
    locale: Option<PathBuf>,
    #[arg(long)]
    font: Option<PathBuf>,
    #[arg(long)]
    click: Option<String>,
    #[arg(long)]
    focus: Option<String>,
    #[arg(long)]
    input_device: Option<String>,
    #[arg(long)]
    stable: Vec<String>,
    #[arg(long)]
    expect: Vec<String>,
    #[arg(long)]
    max_shift: Option<f64>,
    #[arg(long)]
    a11y: bool,
}

fn number(n: &Value, k: &str) -> f64 {
    n[k].as_f64().unwrap_or_default()
}

fn parent(nodes: &[Value], i: usize) -> Option<usize> {
    nodes[i]["parent"]
        .as_f64()
        .filter(|n| *n >= 0. && *n < i as f64)
        .map(|p| p as usize)
}

fn chain(nodes: &[Value], i: usize) -> impl Iterator<Item = usize> + '_ {
    std::iter::successors(Some(i), move |&j| parent(nodes, j))
}

fn owner(nodes: &[Value], i: usize) -> usize {
    chain(nodes, i)
        .find(|&j| nodes[j]["id"].is_string())
        .unwrap_or(i)
}

fn ids(nodes: &[Value], indices: &[usize]) -> Vec<String> {
    let mut ids = Vec::new();
    for &i in indices {
        if let Some(id) = nodes[owner(nodes, i)]["id"].as_str()
            && !ids.iter().any(|a| a == id)
        {
            ids.push(id.to_owned());
        }
    }
    ids
}

#[derive(Clone, Copy, Debug)]
struct Bounds(f64, f64, f64, f64);
impl Bounds {
    fn new(n: &Value) -> Self {
        let (x, y) = (number(n, "x"), number(n, "y"));
        Self(x, y, x + number(n, "width"), y + number(n, "height"))
    }
    fn area(self) -> f64 {
        (self.2 - self.0).max(0.) * (self.3 - self.1).max(0.)
    }
    fn union(self, b: Self) -> Self {
        Self(
            self.0.min(b.0),
            self.1.min(b.1),
            self.2.max(b.2),
            self.3.max(b.3),
        )
    }
    fn clip(&mut self, box_: Self, axis: &str) {
        if axis == "clipX" {
            self.0 = self.0.max(box_.0);
            self.2 = self.2.min(box_.2)
        } else {
            self.1 = self.1.max(box_.1);
            self.3 = self.3.min(box_.3)
        }
    }
    fn as_json(self) -> Value {
        json!([self.0, self.1, self.2 - self.0, self.3 - self.1])
    }
}

struct Finding {
    code: String,
    indices: Vec<usize>,
    tick: u32,
    evidence: Value,
    fix: &'static str,
}

fn advise(code: &str) -> &'static str {
    match code {
        "repeated-icon-column" => {
            "Index the icon by the item or absolute grid index. Check modulo by the column count and recycled-cell keys."
        }
        "repeated-icon" => {
            "Check that each label binds its own asset. Mark intentional sets with data-audit-allow-repeat."
        }
        "empty-image" => {
            "Check src, SVG viewBox, dimensions and opacity. Check whether another layer covers this image."
        }
        "clipped-image" => {
            "Fit the image inside its clipping ancestor or correct the ancestor's overflow and dimensions."
        }
        "transient-shift" | "layout-shift" => {
            "Reserve the final box before painting. Check asynchronous measurements, placeholder dimensions and one-tick style overrides."
        }
        "transient-hidden" | "motion-hidden" => {
            "Keep the element mounted during the update. Check display, visibility and recycled keys."
        }
        "motion-jerk" | "motion-acceleration" => {
            "Inspect transform, animation timing and layout at this tick. Reconcile keyframes and avoid resetting animated properties during a frame."
        }
        "profile-regression" => {
            "Coalesce repeated writes and layout reads. Compare the element counters against the same input sequence and viewport."
        }
        "profile-target-missing" => {
            "Keep a stable ID for the measured control and check that this scenario opens the intended screen."
        }
        "missing-glyph" => {
            "Add a fallback face containing the reported codepoint and rerun this locale case."
        }
        "rtl-direction" => "Check that the root and layout respect the active locale direction.",
        "control-overlap" => "Separate the interactive bounds or remove unintended focusability.",
        "viewport-overflow" | "clipped-content" => {
            "Inspect width, height, padding and overflow at this viewport."
        }
        _ => "Inspect the native diagnostic and the capture report.",
    }
}

struct Icon {
    index: usize,
    x: f64,
    y: f64,
    width: f64,
    height: f64,
    label: String,
    src: String,
    mask: Vec<u32>,
    color: [u8; 3],
}
impl Icon {
    fn matches(&self, b: &Self) -> bool {
        if (self.width - b.width).abs() > 2. || (self.height - b.height).abs() > 2. {
            return false;
        }
        let same_source = !self.src.is_empty() && self.src == b.src;
        let tolerance = if same_source { 48 } else { 10 };
        if self
            .color
            .iter()
            .zip(b.color)
            .any(|(a, b)| a.abs_diff(b) > tolerance)
        {
            return false;
        }
        if same_source {
            return true;
        }
        // Require near-identical, nontrivial silhouettes for copied assets.
        let ink = self.mask.iter().map(|n| n.count_ones()).sum::<u32>();
        (60..910).contains(&ink)
            && self.mask.len() == 32
            && b.mask.len() == 32
            && self
                .mask
                .iter()
                .zip(&b.mask)
                .map(|(x, y)| (x ^ y).count_ones())
                .sum::<u32>()
                <= 10
    }
}

fn repetitions(group: &[Icon], tick: u32, out: &mut Vec<Finding>) {
    if group.len() < 3 {
        return;
    }
    let mut sets: Vec<Vec<&Icon>> = Vec::new();
    for icon in group {
        if let Some(set) = sets.iter_mut().find(|set| set[0].matches(icon)) {
            set.push(icon);
        } else {
            sets.push(vec![icon]);
        }
    }
    for set in &sets {
        if set.len() < 2 {
            continue;
        }
        let distinct = set
            .iter()
            .filter(|x| !x.label.is_empty())
            .map(|x| &x.label)
            .collect::<HashSet<_>>()
            .len();
        let mut columns: Vec<Vec<&Icon>> = Vec::new();
        for &icon in set {
            if let Some(column) = columns.iter_mut().find(|c| (c[0].x - icon.x).abs() <= 3.) {
                column.push(icon);
            } else {
                columns.push(vec![icon]);
            }
        }
        let mut repeated_column = false;
        for mut column in columns {
            column.sort_by(|a, b| a.y.total_cmp(&b.y));
            column.dedup_by(|a, b| (a.y - b.y).abs() <= 3.);
            if column.len() >= 3 && sets.len() >= 2 {
                let code = "repeated-icon-column";
                out.push(Finding {code:code.into(),indices:column.iter().map(|i|i.index).collect(),tick,
                    evidence:json!({"columnX":column[0].x,"rows":column.len(),"src":column[0].src}),
                    fix:advise(code)});
                repeated_column = true;
            }
        }
        // Unlabelled bullets, identical status marks, and coincidental pairs
        // in small lists are weak evidence. Distinct content raises confidence.
        if !repeated_column
            && ((set.len() >= 3 && (distinct >= 2 || sets.len() >= 3))
                || (set.len() == 2 && distinct == 2 && sets.len() >= 4))
        {
            let code = "repeated-icon";
            out.push(Finding {
                code: code.into(),
                indices: set.iter().map(|i| i.index).collect(),
                tick,
                evidence: json!({"instances":set.len(),"src":set[0].src,"distinctLabels":distinct}),
                fix: advise(code),
            });
        }
    }
}

fn matches_id(node: &Value, allow: &[String]) -> bool {
    node["id"]
        .as_str()
        .is_some_and(|id| allow.iter().any(|a| a == id))
}

impl Audit {
    fn images(
        &self,
        nodes: &[Value],
        size: (u32, u32),
        tick: u32,
        out: &mut Vec<Finding>,
    ) -> usize {
        let mut groups = BTreeMap::<(usize, String), Vec<Icon>>::new();
        let mut inspected = 0;
        for (i, n) in nodes.iter().enumerate() {
            if !n["src"].is_string()
                || n["paintVisible"] != true
                || chain(nodes, i).any(|j| {
                    let p = &nodes[j];
                    p["ignoreAudit"] == true
                        || matches_id(p, &self.ignore)
                        || number(p, "opacity") <= 0.
                })
            {
                continue;
            }
            let bounds = Bounds::new(n);
            let mut shown = bounds;
            let mut cut_by = None;
            let mut scrolled = false;
            // Do not mistake virtual list overscan for empty images. A hidden
            // ancestor crop is different from an intentional scroll boundary.
            for j in chain(nodes, i).skip(1) {
                for axis in ["clipX", "clipY"] {
                    if nodes[j][axis].is_null() {
                        continue;
                    }
                    let old = shown.area();
                    shown.clip(Bounds::new(&nodes[j]), axis);
                    if old - shown.area() > 1. {
                        if nodes[j][axis] == "scroll" {
                            scrolled = true;
                        } else {
                            cut_by = Some(j);
                        }
                    }
                }
            }
            if scrolled && (bounds.area() == 0. || shown.area() / bounds.area() < 0.98) {
                continue;
            }
            let viewport = Bounds(0., 0., size.0.into(), size.1.into());
            shown.clip(viewport, "clipX");
            shown.clip(viewport, "clipY");
            if shown.area() == 0. && cut_by.is_none() && bounds.area() > 0. {
                continue;
            }
            inspected += 1;
            let ignore_layout = chain(nodes, i).any(|j| nodes[j]["ignoreLayout"] == true);
            let code = if bounds.area() == 0. || (n["tag"] == "img" && n["src"] == "") {
                "empty-image"
            } else if !ignore_layout
                && shown.area() / bounds.area() < 0.9
                && bounds.area() < viewport.area() * 0.5
            {
                "clipped-image"
            } else if shown.area() > 0. && n["inkPixels"] == 0 {
                "empty-image"
            } else {
                ""
            };
            if !code.is_empty() {
                out.push(Finding{code:code.into(),indices:vec![i],tick,fix:advise(code),
                    evidence:json!({"src":n["src"],"inkPixels":n["inkPixels"],"clipIndex":cut_by,"visibleArea":shown.area(),"area":bounds.area()})});
                continue;
            }
            if chain(nodes, i).any(|j| {
                nodes[j]["allowRepeat"] == true || matches_id(&nodes[j], &self.allow_repeat)
            }) {
                continue;
            }
            let (w, h) = (number(n, "width"), number(n, "height"));
            if w.min(h) < 8. || w.max(h) > 384. || w.max(h) > w.min(h) * 3. {
                continue;
            }
            let cell = chain(nodes, i)
                .skip(1)
                .find(|&j| nodes[j]["focusable"] == true)
                .unwrap_or_else(|| owner(nodes, i));
            let container = if cell == i {
                parent(nodes, i).unwrap_or(i)
            } else if n["class"].is_string()
                && nodes[cell]["focusable"] != true
                && !n["id"].is_string()
            {
                // A shared named wrapper can own several anonymous images.
                if nodes[cell]["class"].is_null() {
                    cell
                } else {
                    parent(nodes, cell).unwrap_or(cell)
                }
            } else {
                parent(nodes, cell).unwrap_or(cell)
            };
            let label = [
                &nodes[cell]["aria-label"],
                &n["aria-label"],
                &n["alt"],
                &n["title"],
            ]
            .into_iter()
            .find_map(|s| s.as_str().filter(|s| !s.is_empty()))
            .unwrap_or("");
            let kind = n["class"]
                .as_str()
                .unwrap_or("")
                .split_whitespace()
                .next()
                .unwrap_or("")
                .to_string();
            groups.entry((container, kind)).or_default().push(Icon {
                index: i,
                x: bounds.0 + w / 2.,
                y: bounds.1 + h / 2.,
                width: w,
                height: h,
                label: label
                    .trim_end_matches(|c: char| c.is_ascii_digit() || c.is_whitespace())
                    .to_lowercase(),
                src: n["src"].as_str().unwrap_or("").to_string(),
                color: std::array::from_fn(|c| n["inkColor"][c].as_u64().unwrap_or_default() as u8),
                mask: n["inkMask"]
                    .as_array()
                    .into_iter()
                    .flatten()
                    .filter_map(|v| v.as_u64().map(|v| v as u32))
                    .collect(),
            });
        }
        for group in groups.values() {
            repetitions(group, tick, out);
        }
        inspected
    }
}

// Source text embedded by the TSX bundler is evidence. Never run the build
// command or follow source paths from a map while inspecting an application.
struct Sources {
    rml: String,
    tsx: Vec<(String, String)>,
}

impl Sources {
    fn read(path: &Path, report: &Value) -> Self {
        let mut result = Self {
            rml: fs::read_to_string(path).unwrap_or_default(),
            tsx: vec![],
        };
        let mut remaining = 32u64 << 20;
        for path in report["dependencies"]
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(Value::as_str)
            .map(Path::new)
        {
            if !matches!(
                path.extension().and_then(|e| e.to_str()),
                Some("js" | "mjs")
            ) {
                continue;
            }
            let Ok(meta) = path.metadata() else { continue };
            if !meta.is_file() || meta.len() > remaining {
                continue;
            }
            remaining -= meta.len();
            let Ok(bundle) = fs::read_to_string(path) else {
                continue;
            };
            let Some((_, tail)) =
                bundle.rsplit_once("//# sourceMappingURL=data:application/json;base64,")
            else {
                continue;
            };
            let Some(encoded) = tail.split_whitespace().next() else {
                continue;
            };
            let Ok(bytes) = base64::engine::general_purpose::STANDARD.decode(encoded) else {
                continue;
            };
            let Ok(map) = serde_json::from_slice::<Value>(&bytes) else {
                continue;
            };
            if let (Some(sources), Some(content)) =
                (map["sources"].as_array(), map["sourcesContent"].as_array())
            {
                for (file, text) in sources.iter().zip(content) {
                    if let (Some(file), Some(text)) = (file.as_str(), text.as_str())
                        && file.ends_with(".tsx")
                    {
                        result.tsx.push((file.to_string(), text.to_string()));
                    }
                }
            }
        }
        result
    }
    fn locate(&self, node: &Value) -> Value {
        let mut at = json!({});
        for attr in ["id", "class", "src"] {
            let Some(value) = node[attr].as_str().filter(|s| !s.is_empty()) else {
                continue;
            };
            let probes = [format!("{attr}=\"{value}\""), format!("{attr}='{value}'")];
            let has = |line: &str| probes.iter().any(|needle| line.contains(needle));
            if at["line"].is_null() {
                let mut lines = self.rml.lines().enumerate().filter(|(_, l)| has(l));
                if let Some((line, _)) = lines.next()
                    && lines.next().is_none()
                {
                    at["line"] = json!(line + 1);
                }
            }
            if at["tsx"].is_null() {
                let mut lines = self.tsx.iter().flat_map(|(name, text)| {
                    text.lines()
                        .enumerate()
                        .filter(|(_, l)| has(l))
                        .map(move |(line, _)| (name, line + 1))
                });
                if let Some((name, line)) = lines.next()
                    && lines.next().is_none()
                {
                    at["tsx"] = json!({"source":name,"line":line,"matchedBy":attr,"inferred":true});
                }
            }
            if at["line"].is_number() && !at["tsx"].is_null() {
                break;
            }
        }
        let styles=node["styles"].as_array().into_iter().flatten()
            .filter(|s|s["inherited"]!=true && s["source"].is_string() && s["line"].is_number())
            .filter(|s|matches!(s["property"].as_str(),Some("width"|"height"|"overflow-x"|"overflow-y"|"display"|"visibility"|"opacity"|"left"|"right"|"top"|"bottom"|"transform"|"animation"|"position"|"margin-left"|"margin-top"|"background-color")))
            .take(12).map(|s|json!({"property":s["property"],"value":s["value"],"source":s["source"],"line":s["line"],"selector":s["selector"]})).collect::<Vec<_>>();
        at["styles"] = json!(styles);
        at
    }
}

fn crop(rgba: &[u8], size: (u32, u32), area: Bounds, path: &Path) -> Result<Value> {
    let x0 = (area.0.floor() - 8.).max(0.) as u32;
    let y0 = (area.1.floor() - 8.).max(0.) as u32;
    let x1 = ((area.2.ceil() + 8.) as u32).min(size.0);
    let y1 = ((area.3.ceil() + 8.) as u32).min(size.1);
    if x0 >= x1 || y0 >= y1 {
        return Ok(Value::Null);
    }
    let stride = 4 * (x1 - x0) as usize;
    let mut buffer = Vec::with_capacity(stride * (y1 - y0) as usize);
    for y in y0..y1 {
        let i = 4 * (y * size.0 + x0) as usize;
        buffer.extend_from_slice(&rgba[i..i + stride]);
    }
    write_png(path, (x1 - x0, y1 - y0), &buffer)?;
    Ok(json!({"image":path,"bounds":[x0,y0,x1-x0,y1-y0]}))
}

fn read_report(capture: &mut Capture) -> Result<Value> {
    capture.render(None)?;
    Ok(serde_json::from_slice(&fs::read(
        capture.output.with_extension("json"),
    )?)?)
}

// Keep the original scenario timeline through the evidence tick. Otherwise
// Preview would advance to the last action, hiding the transient once again.
fn evidence_frame(job: &batch::Job, tick: u32, path: &Path) -> Result<Value> {
    let mut a = agent_qa::expand(&job.args)?;
    let mut truncated = None;
    if let Some(scenario) = &a.scenario {
        let script: Value = serde_json::from_slice(&fs::read(scenario)?)?;
        let mut t = 0;
        let mut keep = Vec::new();
        for step in script.as_array().context("missing steps")? {
            t += step["wait"].as_u64().unwrap_or_default();
            if t > tick as u64 {
                break;
            }
            keep.push(step);
        }
        a.scenario = None;
        if !keep.is_empty() {
            let mut tmp = NamedTempFile::new_in(path.parent().unwrap())?;
            serde_json::to_writer(&mut tmp, &keep)?;
            a.scenario = Some(tmp.path().to_path_buf());
            truncated = Some(tmp);
        }
    }
    a.out = path.to_path_buf();
    a.frame = tick;
    a.styles = true;
    a.motion_from = 0;
    a.visual_audit = true;
    let report = read_report(&mut Capture::new(a)?)?;
    drop(truncated);
    Ok(report)
}

fn index_for(nodes: &[Value], id: &str) -> Option<usize> {
    nodes.iter().position(|n| n["id"] == id)
}

impl Audit {
    fn motion(&self, nodes: &[Value], report: &Value, out: &mut Vec<Finding>) {
        for row in report["motion"].as_array().into_iter().flatten() {
            let Some(id) = row["id"].as_str() else {
                continue;
            };
            let Some(i) = index_for(nodes, id) else {
                continue;
            };
            if chain(nodes, i)
                .any(|j| nodes[j]["ignoreAudit"] == true || matches_id(&nodes[j], &self.ignore))
            {
                continue;
            }
            let jerk = if self.max_jerk.is_some() {
                "jerk"
            } else {
                "movingJerk"
            };
            for (field, limit, code) in [
                ("acceleration", self.max_acceleration, "motion-acceleration"),
                (jerk, self.max_jerk.or(Some(32.)), "motion-jerk"),
            ] {
                let Some(limit) = limit else { continue };
                let peak = &row[field];
                if number(peak, "value") <= limit
                    || (field == "movingJerk"
                        && number(row, "transientShift") >= self.min_excursion)
                {
                    continue;
                }
                out.push(Finding{code:code.into(),indices:vec![i],tick:number(peak,"tick") as u32,
                    evidence:json!({"axis":peak["axis"],"value":peak["value"],"allowed":limit,"velocities":peak["velocities"],"metric":field}),
                    fix:advise(code)});
            }
            for (key, code) in [
                ("transientTick", "transient-shift"),
                ("missingTick", "transient-hidden"),
            ] {
                let Some(tick) = row[key].as_f64() else {
                    continue;
                };
                if key == "transientTick" && number(row, "transientShift") < self.min_excursion {
                    continue;
                }
                out.push(Finding{code:code.into(),indices:vec![i],tick:tick as u32,
                    evidence:json!({"shift":row["transientShift"],"box":row["transientBox"],"samples":row["samples"]}),
                    fix:advise(code)});
            }
        }
    }

    fn native(&self, nodes: &[Value], report: &Value, findings: &mut Vec<Finding>) {
        for issue in report["issues"].as_array().into_iter().flatten() {
            let code = issue["code"].as_str().unwrap_or("native");
            let mut indices: Vec<_> = issue["indices"]
                .as_array()
                .into_iter()
                .flatten()
                .chain([&issue["index"]])
                .filter_map(|v| v.as_u64().map(|n| n as usize))
                .filter(|&i| i < nodes.len())
                .collect();
            if indices.is_empty()
                && let Some(id) = issue["id"].as_str()
                && let Some(i) = index_for(nodes, id)
            {
                indices.push(i);
            }
            // Leaf image overflow is judged against the clipped fraction.
            // A large non-interactive illustration may intentionally bleed.
            if code == "viewport-overflow"
                && indices
                    .iter()
                    .any(|&i| nodes[i]["src"].is_string() && nodes[i]["focusable"] != true)
            {
                continue;
            }
            if matches!(
                code,
                "control-overlap" | "viewport-overflow" | "clipped-content"
            ) && indices.iter().any(|&i| {
                chain(nodes, i)
                    .any(|j| nodes[j]["ignoreAudit"] == true || matches_id(&nodes[j], &self.ignore))
            }) {
                continue;
            }
            let tick = issue["peakTick"]
                .as_f64()
                .or_else(|| issue["tick"].as_f64())
                .unwrap_or_else(|| number(report, "frame"));
            findings.push(Finding {
                code: code.to_owned(),
                indices,
                tick: tick as u32,
                evidence: issue.clone(),
                fix: advise(code),
            });
        }
    }

    fn jobs(&self, out: &Path) -> Result<Vec<batch::Job>> {
        let mut flags = Vec::<OsString>::new();
        for (f, v) in [
            ("--root", &self.root),
            ("--data", &self.data),
            ("--scenario", &self.scenario),
            ("--locale", &self.locale),
            ("--font", &self.font),
        ] {
            if let Some(v) = v {
                flags.extend([f.into(), v.as_os_str().to_owned()]);
            }
        }
        for (f, v) in [
            ("--size", self.size.clone()),
            ("--frame", self.frame.map(|v| v.to_string())),
            ("--dpi", self.dpi.map(|v| v.to_string())),
            ("--input-device", self.input_device.clone()),
            ("--focus", self.focus.clone()),
            ("--click", self.click.clone()),
            ("--max-shift", self.max_shift.map(|v| v.to_string())),
        ] {
            if let Some(v) = v {
                flags.extend([OsString::from(f), v.into()]);
            }
        }
        for (f, items) in [("--stable", &self.stable), ("--expect", &self.expect)] {
            for id in items {
                flags.extend([OsString::from(f), id.into()]);
            }
        }
        if self.a11y {
            flags.push("--a11y".into());
        }
        if self
            .input
            .extension()
            .is_some_and(|s| s.eq_ignore_ascii_case("json"))
        {
            ensure!(
                flags.is_empty(),
                "set viewport, actions and capture options inside the matrix"
            );
            let batch = batch::Batch::try_parse_from([
                OsString::from("batch"),
                self.input.clone().into_os_string(),
                "--out".into(),
                out.as_os_str().to_owned(),
            ])?;
            return batch.expand();
        }
        let image = out.join("screen.png");
        let mut args = vec![
            "preview".into(),
            self.input.clone().into_os_string(),
            "--out".into(),
            image.clone().into_os_string(),
        ];
        args.extend(flags);
        let size = agent_qa::expand(&args)?.size;
        Ok(vec![batch::Job {
            key: "screen".to_owned(),
            args,
            size,
            image,
        }])
    }

    fn run_case(&self, job: &batch::Job, out: &Path, budget: Option<&Budget>) -> Result<Value> {
        let mut a = agent_qa::expand(&job.args)?;
        a.visual_audit = true;
        a.styles = true;
        a.motion = true;
        a.profile |= self.profile || budget.is_some();
        a.motion_from = self.motion_from;
        a.layout |= !self.no_layout;
        a.strict |= self.strict;
        let strict = a.strict;
        let document = a.document.canonicalize()?;
        let report = read_report(&mut Capture::new(a)?)?;
        ensure!(
            !report["image"].is_string() || report["visualAudit"] == 1,
            "The renderer lacks visual audit metrics. Rebuild or update both Preview binaries together."
        );
        let nodes = report["elements"]
            .as_array()
            .map(Vec::as_slice)
            .unwrap_or_default();
        let frame = number(&report, "frame") as u32;
        let mut findings = Vec::new();
        self.motion(nodes, &report, &mut findings);
        if let Some(policy) = budget {
            policy.check(job, nodes, &report, &mut findings)?;
        }
        let inspected = self.images(nodes, job.size, frame, &mut findings);
        self.native(nodes, &report, &mut findings);
        let sources = (!findings.is_empty()).then(|| Sources::read(&document, &report));
        let mut evidence_frames = BTreeMap::new();
        let mut records = Vec::new();
        let mut crop_budget = 16;
        let mut decoded = (String::new(), Vec::new());
        let total = findings.len();
        for (ordinal, finding) in findings.into_iter().take(128).enumerate() {
            let mut ids = ids(nodes, &finding.indices);
            if ids.is_empty()
                && let Some(id) = finding.evidence["id"].as_str()
            {
                ids.push(id.to_string());
            }
            let mut screenshot = report["image"].clone();
            let mut tick = frame;
            if finding.tick < frame {
                if !evidence_frames.contains_key(&finding.tick) && evidence_frames.len() < 4 {
                    let path = out.join(format!("{}-tick-{}.png", job.key, finding.tick));
                    evidence_frames.insert(finding.tick, evidence_frame(job, finding.tick, &path)?);
                }
                if let Some(replay) = evidence_frames.get(&finding.tick)
                    && replay["image"].is_string()
                {
                    screenshot = replay["image"].clone();
                    tick = finding.tick;
                }
            }
            let replay_nodes = evidence_frames
                .get(&tick)
                .and_then(|r| r["elements"].as_array());
            let mut area: Option<Bounds> = None;
            let mut elements = Vec::new();
            for &i in finding.indices.iter().take(32) {
                let n = &nodes[i];
                let sample = replay_nodes
                    .and_then(|e| index_for(e, n["id"].as_str()?).map(|idx| &e[idx]))
                    .unwrap_or(n);
                let mut bounds = Bounds::new(sample);
                if bounds.area() == 0. {
                    bounds = Bounds::new(n);
                }
                area = Some(area.map_or(bounds, |a| a.union(bounds)));
                elements.push(json!({"index":i,"id":n["id"],"owner":nodes[owner(nodes,i)]["id"],"class":n["class"],
                    "tag":n["tag"],"src":n["src"],"inkPixels":n["inkPixels"],"bounds":bounds.as_json(),
                    "location":sources.as_ref().map(|s|s.locate(sample))}));
            }
            let mut record = json!({"code":finding.code,"ids":ids,"tick":finding.tick,"elements":elements,
                "evidence":finding.evidence,"suggestion":finding.fix,"screenshot":screenshot,"screenshotTick":tick});
            if crop_budget > 0
                && let Some(bounds) = area
                && let Some(image) = screenshot.as_str()
            {
                let path = out.join(format!("{}-crop-{}.png", job.key, ordinal + 1));
                if decoded.0 != image {
                    decoded = (image.to_string(), decode(Path::new(image), job.size)?);
                }
                record["crop"] = crop(&decoded.1, job.size, bounds, &path)?;
                crop_budget -= 1;
            }
            records.push(record);
        }
        let native_error = number(&report, "errors") > 0.
            || (strict && number(&report, "warnings") > 0.)
            || !report["image"].is_string()
            || (report["ok"] != true && report["issues"].as_array().is_none_or(|v| v.is_empty()));
        Ok(
            json!({"case":job.key,"ok":total==0 && !native_error,"document":document,"image":report["image"],
            "frame":frame,"size":job.size,"localeStress":report["localeStress"],"direction":report["direction"],"report":report["report"],"imagesChecked":inspected,
            "diagnostics":report["diagnostics"],"findingCount":total,"findings":records}),
        )
    }

    pub(super) fn run(self) -> Result<bool> {
        ensure!(
            self.min_excursion.is_finite() && self.min_excursion > 0.,
            "minimum excursion must be positive"
        );
        let out = std::env::current_dir()?.join(&self.out);
        ensure!(
            [self.max_acceleration, self.max_jerk]
                .into_iter()
                .flatten()
                .all(|n| n.is_finite() && n >= 0.),
            "motion limits must be non-negative"
        );
        let budget = self.budget.as_deref().map(Budget::load).transpose()?;
        let jobs = batch::locale_matrix(self.jobs(&out)?, self.locale_matrix)?;
        new_directory(&out)?;
        let mut cases = Vec::new();
        for job in &jobs {
            cases.push(
                self.run_case(job, &out, budget.as_ref()).unwrap_or_else(
                    |e| json!({"case":job.key,"ok":false,"error":format!("{e:#}")}),
                ),
            );
        }
        let failed = cases.iter().filter(|s| s["ok"] != true).count();
        let path = out.join("audit.json");
        let result = json!({"version":1,"ok":failed==0,"count":cases.len(),"failed":failed,"report":path,"cases":cases});
        fs::write(&path, serde_json::to_vec_pretty(&result)?)?;
        println!("{result}");
        Ok(failed == 0)
    }
}

type Counters = BTreeMap<String, u64>;
const METRICS: [&str; 6] = [
    "writes",
    "redundantWrites",
    "geometryReads",
    "peakSubtreeNodes",
    "peakTextBytes",
    "boxChanges",
];

#[derive(serde::Deserialize)]
#[serde(deny_unknown_fields, rename_all = "camelCase")]
struct Budget {
    #[serde(default)]
    defaults: Counters,
    #[serde(default)]
    elements: BTreeMap<String, Counters>,
    baseline: Option<PathBuf>,
    #[serde(default)]
    max_growth_percent: f64,
}

impl Budget {
    fn load(path: &Path) -> Result<Self> {
        let mut policy: Self = serde_json::from_slice(&fs::read(path)?)?;
        ensure!(
            !policy.elements.is_empty() || !policy.defaults.is_empty() || policy.baseline.is_some(),
            "empty profile budget"
        );
        ensure!(
            policy.max_growth_percent.is_finite() && policy.max_growth_percent >= 0.,
            "invalid maxGrowthPercent"
        );
        ensure!(
            policy.max_growth_percent == 0. || policy.baseline.is_some(),
            "maxGrowthPercent needs a baseline"
        );
        for metric in policy
            .defaults
            .keys()
            .chain(policy.elements.values().flat_map(|m| m.keys()))
        {
            ensure!(
                METRICS.contains(&metric.as_str()),
                "unknown per-element counter {metric}"
            );
        }
        for (id, limits) in &policy.elements {
            ensure!(
                !id.is_empty() && !limits.is_empty(),
                "profile target needs an ID and limits"
            );
        }
        if let Some(base) = &mut policy.baseline {
            *base = path
                .parent()
                .unwrap()
                .join(&*base)
                .canonicalize()
                .context("missing profile baseline")?;
        }
        Ok(policy)
    }

    fn check(
        &self,
        job: &batch::Job,
        nodes: &[Value],
        report: &Value,
        out: &mut Vec<Finding>,
    ) -> Result<()> {
        ensure!(report["profile"].is_object(), "missing profile counters");
        let baseline = if let Some(file) = &self.baseline {
            let path = if file.is_dir() {
                file.join(format!("{}.json", job.key))
            } else {
                file.clone()
            };
            let old: Value = serde_json::from_slice(
                &fs::read(&path).with_context(|| format!("read {}", path.display()))?,
            )?;
            ensure!(
                old["profile"].is_object() && old["motion"].is_array(),
                "baseline needs a raw report captured with --profile"
            );
            for field in ["size", "frame", "dpi"] {
                ensure!(
                    old[field] == report[field],
                    "profile baseline {field} differs"
                );
            }
            ensure!(
                old["motionSummary"]["start"] == report["motionSummary"]["start"],
                "profile motion window differs"
            );
            old
        } else {
            Value::Null
        };
        let previous = baseline["motion"]
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(|row| Some((row["id"].as_str()?, row)))
            .collect::<BTreeMap<_, _>>();
        let mut pending = self
            .elements
            .keys()
            .collect::<std::collections::BTreeSet<_>>();
        let frame = number(report, "frame") as u32;
        for row in report["motion"].as_array().into_iter().flatten() {
            let Some(id) = row["id"].as_str() else {
                continue;
            };
            pending.remove(&id.to_string());
            let mut violations = vec![];
            for key in METRICS {
                let current = row[key].as_f64().context("counter missing from profile")? as u64;
                let absolute = self
                    .elements
                    .get(id)
                    .and_then(|m| m.get(key))
                    .or_else(|| self.defaults.get(key))
                    .copied();
                let old = previous.get(id).and_then(|r| r[key].as_f64());
                let growth =
                    old.map(|v| (v * (1. + self.max_growth_percent / 100.)).floor() as u64);
                if let Some(limit) = absolute.into_iter().chain(growth).min()
                    && current > limit
                {
                    violations.push(
                        json!({"counter":key,"current":current,"allowed":limit,"baseline":old}),
                    );
                }
            }
            if !violations.is_empty() {
                let code = "profile-regression";
                out.push(Finding {
                    code: code.into(),
                    indices: index_for(nodes, id).into_iter().collect(),
                    tick: frame,
                    evidence: json!({"id":id,"violations":violations}),
                    fix: advise(code),
                });
            }
        }
        for id in pending {
            let code = "profile-target-missing";
            out.push(Finding {
                code: code.into(),
                indices: vec![],
                tick: frame,
                evidence: json!({"id":id}),
                fix: advise(code),
            });
        }
        Ok(())
    }
}
