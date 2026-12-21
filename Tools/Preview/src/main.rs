// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
mod agent_qa;
mod audit;
mod batch;
mod benchmark;
mod engine;
mod inspect;
mod live;
mod material_catalog;
mod mcp;
mod scenario;
mod server;
mod visual_audit;
use anyhow::{Context, Result, bail, ensure};
use clap::Parser;
use serde_json::{Value, json};
use std::collections::{BTreeMap, HashSet};
use std::fs;
use std::io::{BufReader, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, ExitCode, Stdio};
use std::time::{Duration, Instant, SystemTime};
use tempfile::NamedTempFile;

#[derive(Parser)]
#[command(
    name = "vacuus preview",
    about = "Capture RML without opening Unreal. Prints one JSON record per capture."
)]
struct Preview {
    #[arg(skip)]
    visual_audit: bool,
    #[arg(skip)]
    observe: bool,
    #[arg(skip)]
    explore: bool,
    /// Document path, relative to the calling directory
    document: PathBuf,
    /// Asset root, defaults to the closest DevUI ancestor or the document directory
    #[arg(long)]
    root: Option<PathBuf>,
    /// PNG destination (a sibling JSON report is written automatically)
    #[arg(long, short)]
    out: PathBuf,
    /// Width x height, in physical pixels
    #[arg(long,default_value="1280x720",value_parser=size)]
    size: (u32, u32),
    /// JSON object mapping model names to objects
    #[arg(long)]
    data: Option<PathBuf>,
    /// Additional font relative to the root
    #[arg(long)]
    font: Option<PathBuf>,
    /// Device prompts to display in this capture
    #[arg(long, default_value = "keyboard", value_parser = ["keyboard", "gamepad", "touch"])]
    input_device: String,
    /// Focus this ID before capture
    #[arg(long)]
    focus: Option<String>,
    /// Activate this element by ID after the initial update
    #[arg(long)]
    click: Option<String>,
    /// Require a visible element by ID (repeatable)
    #[arg(long)]
    expect: Vec<String>,
    /// JSON array of input actions, waits and assertions
    #[arg(long, conflicts_with_all=["click","focus"])]
    scenario: Option<PathBuf>,
    /// Include the winning RCSS declarations and source locations
    #[arg(long)]
    styles: bool,
    /// Check viewport overflow, hidden overflow and overlapping sibling controls
    #[arg(long)]
    layout: bool,
    /// Require distinct boxes, e.g. --no-overlap score,unit
    #[arg(long, value_parser=audit::pair)]
    no_overlap: Vec<(String, String)>,
    /// Require the first box to fit in the second, e.g. --inside title,card
    #[arg(long, value_parser=audit::pair)]
    inside: Vec<(String, String)>,
    /// Minimum text contrast ratio over known solid backgrounds
    #[arg(long)]
    contrast: Option<f64>,
    /// Expand resolved display text in the final frame
    #[arg(long,conflicts_with_all=["flash_check","video"])]
    pseudo: bool,
    /// Inspect broad changes in brightness at every tick
    #[arg(long)]
    flash_check: bool,
    /// Stress-test colour distinctions in the PNG
    #[arg(long, conflicts_with="video",value_parser=["gray","protan","deutan","tritan"])]
    simulate: Option<String>,
    /// Record per-ID position and size ranges across all ticks
    #[arg(long)]
    motion: bool,
    /// First tick to measure after any entrance animation
    #[arg(long,default_value_t=0,value_parser=clap::value_parser!(u32).range(0..=3600))]
    motion_from: u32,
    /// Simulate physical safe-area insets in left,top,right,bottom order
    #[arg(long, value_delimiter = ',')]
    insets: Vec<u32>,
    /// Assert an element remains visible and stationary (repeatable)
    #[arg(long)]
    stable: Vec<String>,
    /// Allowed total excursion per axis in physical pixels
    #[arg(long, default_value_t = 0.5)]
    max_shift: f64,
    /// Attribute DOM writes and layout reads to IDs and sample JS heap, subtree and phase costs
    #[arg(long)]
    profile: bool,
    /// Include timed console messages, JS listeners and host emits
    #[arg(long)]
    debug: bool,
    /// Translation JSON containing lang, dir and strings. Enables layout and glyph checks
    #[arg(long)]
    locale: Option<PathBuf>,
    /// Stress display text after the final action and check layout and font coverage
    #[arg(long,value_parser=["long","rtl","cjk"],conflicts_with_all=["pseudo","video","flash_check"])]
    stress_locale: Option<String>,
    /// Capture after this many fixed 60 Hz ticks
    #[arg(long,default_value_t=2,value_parser=clap::value_parser!(u32).range(0..=3600))]
    frame: u32,
    #[arg(long, default_value_t = 1.0)]
    dpi: f32,
    /// Stream a sibling MP4 to FFmpeg (30 fps by default)
    #[arg(long, conflicts_with = "watch")]
    video: bool,
    /// Capture every tick at 60 fps or every other tick at 30 fps
    #[arg(long, requires = "video", value_parser = ["30", "60"])]
    video_fps: Option<String>,
    /// Compare to a previous RGBA capture
    #[arg(long)]
    baseline: Option<PathBuf>,
    /// Maximum number of pixels allowed to differ
    #[arg(long, default_value_t = 0, requires = "baseline")]
    max_changed: usize,
    /// Maximum absolute difference to ignore per channel
    #[arg(long, default_value_t = 0, requires = "baseline")]
    tolerance: u8,
    /// Return failure for warnings too
    #[arg(long)]
    strict: bool,
    /// Check accessible labels, keyboard reachability and image descriptions
    #[arg(long)]
    a11y: bool,
    /// Re-render on edits to the document, model file and loaded dependencies
    #[arg(long)]
    watch: bool,
}

fn size(s: &str) -> Result<(u32, u32)> {
    let (w, h) = s.split_once('x').context("use WIDTHxHEIGHT")?;
    let (w, h) = (w.parse::<u32>()?, h.parse::<u32>()?);
    ensure!(
        (1..=8192).contains(&w) && (1..=8192).contains(&h) && w * h <= 16_777_216,
        "invalid viewport"
    );
    Ok((w, h))
}

fn decode(path: &Path, size: (u32, u32)) -> Result<Vec<u8>> {
    let mut reader = png::Decoder::new(BufReader::new(fs::File::open(path)?)).read_info()?;
    ensure!(reader.info().size() == size, "baseline dimensions differ");
    ensure!(
        reader.info().color_type == png::ColorType::Rgba
            && reader.info().bit_depth == png::BitDepth::Eight,
        "use an RGBA8 preview PNG as baseline"
    );
    let mut buf = vec![0; size.0 as usize * size.1 as usize * 4];
    reader.next_frame(&mut buf)?;
    Ok(buf)
}

fn changed(a: &[u8], b: &[u8], tolerance: u8) -> usize {
    a.as_chunks::<4>()
        .0
        .iter()
        .zip(b.as_chunks::<4>().0.iter())
        .filter(|(x, y)| x.iter().zip(*y).any(|(&l, &r)| l.abs_diff(r) > tolerance))
        .count()
}

fn label(node: &Value, key: &str) -> bool {
    node[key].as_str().is_some_and(|s| !s.trim().is_empty())
}

fn check(nodes: &[Value], args: &Preview) -> Vec<Value> {
    let mut issues = Vec::new();
    let mut ids = HashSet::new();
    let mut named = vec![false; nodes.len()];
    let mut hidden = vec![false; nodes.len()];
    for (i, n) in nodes.iter().enumerate() {
        let parent = n["parent"].as_f64().unwrap_or(-1.) as isize;
        hidden[i] = n["visible"] == false
            || n["aria-hidden"]
                .as_str()
                .is_some_and(|v| v.eq_ignore_ascii_case("true"))
            || (n["tag"] == "input" && n["type"] == "hidden")
            || (parent >= 0 && hidden.get(parent as usize) == Some(&true));
        if let Some(id) = n["id"].as_str()
            && !ids.insert(id)
        {
            issues.push(json!({"code":"duplicate-id","id":id,"index":i}));
        }
    }
    for id in &args.expect {
        if !nodes.iter().any(|n| {
            let x = n["x"].as_f64().unwrap_or_default();
            let y = n["y"].as_f64().unwrap_or_default();
            n["id"] == *id
                && x < args.size.0 as f64
                && y < args.size.1 as f64
                && x + n["width"].as_f64().unwrap_or_default() > 0.
                && y + n["height"].as_f64().unwrap_or_default() > 0.
                && n["visible"] == true
                && n["width"].as_f64().unwrap_or_default() > 0.
                && n["height"].as_f64().unwrap_or_default() > 0.
        }) {
            issues.push(json!({"code":"missing-visible-element","id":id}));
        }
    }
    if !args.a11y {
        return issues;
    }
    for (i, n) in nodes.iter().enumerate().rev() {
        if hidden[i] {
            continue;
        }
        let parent = n["parent"].as_f64().unwrap_or(-1.) as isize;
        named[i] |= ["aria-label", "text", "title", "alt", "placeholder", "value"]
            .iter()
            .any(|k| label(n, k));
        if parent >= 0 && named[i] {
            named[parent as usize] = true;
        }
    }
    for (i, n) in nodes.iter().enumerate() {
        if hidden[i] {
            continue;
        }
        if matches!(n["role"].as_str(), Some("none" | "presentation")) {
            continue;
        }
        let control = matches!(
            n["tag"].as_str(),
            Some("button" | "textarea" | "input" | "select" | "a")
        ) || matches!(
            n["role"].as_str(),
            Some(
                "button"
                    | "textbox"
                    | "slider"
                    | "combobox"
                    | "checkbox"
                    | "switch"
                    | "radio"
                    | "link"
            )
        );
        let referenced = n["aria-labelledby"].as_str().is_some_and(|refs| {
            refs.split_whitespace().any(|id| {
                nodes
                    .iter()
                    .enumerate()
                    .any(|(index, other)| named[index] && !hidden[index] && other["id"] == id)
            })
        });
        let mut warn = |code: &str| issues.push(json!({"code":code,"id":n["id"],"index":i}));
        if control
            && !named[i]
            && !referenced
            && !nodes.iter().enumerate().any(|(index, label)| {
                !n["id"].is_null()
                    && label["for"] == n["id"]
                    && label["tag"] == "label"
                    && !hidden[index]
                    && named[index]
            })
        {
            warn("control-without-name");
        }
        if control
            && n["focusable"] != true
            && n["disabled"] != true
            && !n["aria-disabled"]
                .as_str()
                .is_some_and(|s| s.eq_ignore_ascii_case("true"))
            && n["aria-readonly"] != "true"
        {
            warn("keyboard-unreachable");
        }
        let decorative = n["tag"] == "img" && n["alt"] == "" && n["role"] != "img";
        if (n["tag"] == "img" || n["role"] == "img") && !decorative && !named[i] && !referenced {
            warn("missing-alt");
        }
    }
    issues
}

type Stamp = Option<(SystemTime, u64)>;
fn stamp(path: &Path) -> Stamp {
    let m = fs::metadata(path).ok()?;
    Some((m.modified().ok()?, m.len()))
}

struct Capture {
    args: Preview,
    root: PathBuf,
    document: PathBuf,
    renderer: PathBuf,
    output: PathBuf,
    inputs: BTreeMap<PathBuf, Stamp>,
}
impl Capture {
    fn new(mut args: Preview) -> Result<Self> {
        ensure!(
            args.max_shift.is_finite() && args.max_shift >= 0.0,
            "invalid motion threshold"
        );
        if !args.insets.is_empty() {
            ensure!(
                args.insets.len() == 4
                    && args.insets.iter().all(|n| *n <= 8192)
                    && args.insets[0] + args.insets[2] < args.size.0
                    && args.insets[1] + args.insets[3] < args.size.1,
                "invalid safe area"
            );
        }
        args.layout |= args.locale.is_some() || args.stress_locale.is_some();
        ensure!(
            !args.video || (args.size.0.is_multiple_of(2) && args.size.1.is_multiple_of(2)),
            "video requires even viewport dimensions"
        );
        ensure!(args.dpi > 0. && args.dpi <= 8., "expected 0 < dpi <= 8");
        if let Some(minimum) = args.contrast {
            ensure!(
                (1.0..=21.0).contains(&minimum),
                "contrast must be between 1 and 21"
            );
        }
        let file = args
            .document
            .canonicalize()
            .context("missing RML document")?;
        let root = if let Some(root) = &args.root {
            root.canonicalize()?
        } else {
            file.ancestors()
                .find(|p| p.ends_with("DevUI"))
                .or(file.parent())
                .context("no root")?
                .to_owned()
        };
        let document = file
            .strip_prefix(&root)
            .context("document outside root")?
            .to_owned();
        ensure!(
            args.out.extension().is_some_and(|e| e == "png"),
            "--out must be a .png"
        );
        let dir = args.out.parent().context("missing output folder")?;
        fs::create_dir_all(dir)?;
        let output = std::env::current_dir()?
            .join(dir)
            .canonicalize()?
            .join(args.out.file_name().unwrap());
        let renderer = std::env::current_exe()?
            .with_file_name(format!("vacuus-preview{}", std::env::consts::EXE_SUFFIX));
        ensure!(
            renderer.is_file(),
            "missing capture backend, build Tools/Preview with CMake"
        );
        let mut inputs = BTreeMap::new();
        for path in [
            Some(&file),
            args.data.as_ref(),
            args.baseline.as_ref(),
            args.scenario.as_ref(),
            args.locale.as_ref(),
        ]
        .into_iter()
        .flatten()
        {
            let path = path.canonicalize()?;
            ensure!(
                path != output
                    && path != output.with_extension("json")
                    && (!args.video || path != output.with_extension("mp4")),
                "capture would replace an input"
            );
            inputs.insert(path.clone(), stamp(&path));
        }
        Ok(Self {
            args,
            root,
            document,
            renderer,
            output,
            inputs,
        })
    }

    fn render(&mut self, mut worker: Option<&mut Option<server::Worker>>) -> Result<Value> {
        let start = Instant::now();
        let a = &self.args;
        let dir = self.output.parent().unwrap();
        let image = NamedTempFile::new_in(dir)?;
        let data = if let Some(path) = &a.data {
            let value: Value = serde_json::from_slice(&fs::read(path)?)?;
            ensure!(value.is_object(), "--data must contain a model map");
            path.canonicalize()?
        } else {
            PathBuf::new()
        };
        let mut renderer = Command::new(&self.renderer);
        renderer
            .env_remove("VACUUS_SCENARIO")
            .env_remove("VACUUS_STYLES")
            .env_remove("VACUUS_LOCALE");
        let locale = if let Some(path) = &a.locale {
            let spec = inspect::locale(path)?;
            renderer.env("VACUUS_LOCALE", path.canonicalize()?);
            Some(spec)
        } else {
            None
        };
        for (key, on) in [
            ("VACUUS_PSEUDO", a.pseudo),
            ("VACUUS_MOTION", a.motion || !a.stable.is_empty()),
            ("VACUUS_PROFILE", a.profile),
            ("VACUUS_DEBUG", a.debug),
            ("VACUUS_FLASH", a.flash_check),
            (
                "VACUUS_AUDIT",
                a.layout || a.contrast.is_some() || a.visual_audit || a.explore,
            ),
            ("VACUUS_VISUAL_AUDIT", a.visual_audit),
            ("VACUUS_OBSERVE", a.observe),
        ] {
            if on {
                renderer.env(key, "1");
            } else {
                renderer.env_remove(key);
            }
        }
        if a.styles {
            renderer.env("VACUUS_STYLES", "1");
        }
        if let Some(mode) = &a.stress_locale {
            renderer.env("VACUUS_STRESS_LOCALE", mode);
        } else {
            renderer.env_remove("VACUUS_STRESS_LOCALE");
        }
        let mut frame = a.frame;
        let _scenario = if let Some(path) = &a.scenario {
            let (actions, ticks) = scenario::load(path)?;
            frame = frame.max(ticks);
            let mut file = NamedTempFile::new_in(dir)?;
            serde_json::to_writer(&mut file, &actions)?;
            renderer.env("VACUUS_SCENARIO", file.path());
            Some(file)
        } else {
            None
        };
        ensure!(
            a.motion_from <= frame,
            "motion window starts after the last tick"
        );
        renderer
            .env("VACUUS_MOTION_FROM", a.motion_from.to_string())
            .env("VACUUS_INSETS", json!(a.insets).to_string());
        // A portable installation lives below a checkout. Only trust its own plugin tree
        // or an explicit override when rendering a document from another directory.
        if std::env::var_os("VACUUS_DEVUI").is_none()
            && let Some(base) = self
                .renderer
                .ancestors()
                .skip(1)
                .find(|p| p.join("VaCuus.uplugin").is_file())
        {
            renderer.env("VACUUS_DEVUI", base.join("Content/DevUI"));
        }
        renderer
            .env("VACUUS_INPUT_DEVICE", &a.input_device)
            .current_dir(&self.root)
            .arg(
                self.document
                    .to_string_lossy()
                    .replace(std::path::MAIN_SEPARATOR, "/"),
            )
            .arg(a.size.0.to_string())
            .arg(a.size.1.to_string())
            .arg(frame.to_string())
            .arg(a.dpi.to_string())
            .arg(data)
            .arg(a.font.as_deref().unwrap_or(Path::new("")))
            .arg(image.path())
            .arg(a.focus.as_deref().unwrap_or(""))
            .arg(a.click.as_deref().unwrap_or(""));
        // JSON moves to a side channel while the renderer streams bottom-up RGBA to FFmpeg.
        let mut movie = None;
        let (success, bytes) = if a.video {
            let fps = a.video_fps.as_deref().unwrap_or("30");
            renderer.env("VACUUS_VIDEO_FPS", fps);
            let metadata = NamedTempFile::new_in(dir)?;
            let mp4 = NamedTempFile::new_in(dir)?;
            let mut child = renderer
                .arg(metadata.path())
                .stdout(Stdio::piped())
                .spawn()?;
            let encode = Command::new("ffmpeg")
                .stdin(child.stdout.take().unwrap())
                .args([
                    "-hide_banner",
                    "-loglevel",
                    "error",
                    "-f",
                    "rawvideo",
                    "-pixel_format",
                    "rgba",
                    "-video_size",
                    &format!("{}x{}", a.size.0, a.size.1),
                    "-framerate",
                    fps,
                    "-i",
                    "pipe:0",
                    "-vf",
                    "vflip",
                    "-c:v",
                    "libx264",
                    "-threads",
                    "8",
                    "-crf",
                    "16",
                    "-pix_fmt",
                    "yuv420p",
                    "-movflags",
                    "+faststart",
                    "-f",
                    "mp4",
                    "-y",
                ])
                .arg(mp4.path())
                .status();
            let rendered = child.wait()?.success();
            let encoded = encode
                .context("--video requires FFmpeg with libx264")?
                .success();
            if rendered {
                ensure!(encoded, "FFmpeg failed to encode preview");
                movie = Some(mp4);
            }
            (rendered, fs::read(metadata.path())?)
        } else if let Some(slot) = worker.as_deref_mut() {
            server::Worker::render(slot, &renderer, a.size)?
        } else {
            let raw = renderer.output()?;
            ensure!(
                !raw.stdout.is_empty(),
                "renderer {}: {}",
                raw.status,
                String::from_utf8_lossy(&raw.stderr)
            );
            (raw.status.success(), raw.stdout)
        };
        let mut report: Value =
            serde_json::from_slice(&bytes).context("invalid renderer report")?;
        for dependency in report["dependencies"]
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(Value::as_str)
        {
            let path = PathBuf::from(dependency);
            #[cfg(windows)]
            let path = path.canonicalize().unwrap_or(path);
            ensure!(
                path != self.output
                    && path != self.output.with_extension("json")
                    && (!a.video || path != self.output.with_extension("mp4")),
                "capture would replace a loaded resource"
            );
            self.inputs
                .entry(path.clone())
                .or_insert_with(|| stamp(&path));
        }
        let mut issues = check(
            report["elements"]
                .as_array()
                .map(Vec::as_slice)
                .unwrap_or_default(),
            a,
        );
        scenario::check(&report, &mut issues);
        inspect::analyze(&mut report, a, frame, locale.as_ref(), &mut issues)?;
        audit::inspect(&mut report, a, &mut issues);
        if a.pseudo {
            report["pseudo"] = json!(true);
        }
        let mut ok =
            success && issues.is_empty() && (!a.strict || report["warnings"].as_f64() == Some(0.));
        let rendered = image.as_file().metadata()?.len() > 0;
        if let Some(mode) = &a.simulate
            && rendered
        {
            let mut buffer = decode(image.path(), a.size)?;
            audit::simulate(&mut buffer, mode);
            image.as_file().set_len(0)?;
            let mut encoder = png::Encoder::new(image.as_file(), a.size.0, a.size.1);
            encoder.set_color(png::ColorType::Rgba);
            encoder.set_depth(png::BitDepth::Eight);
            let mut writer = encoder.write_header()?;
            writer.write_image_data(&buffer)?;
            writer.finish()?;
            report["simulate"] = json!(mode);
        }
        if let Some(baseline) = &a.baseline
            && rendered
        {
            let different = changed(
                &decode(image.path(), a.size)?,
                &decode(baseline, a.size)?,
                a.tolerance,
            );
            report["changedPixels"] = json!(different);
            ok &= different <= a.max_changed;
        }
        ok &= rendered;
        if let Some(mp4) = movie {
            let path = self.output.with_extension("mp4");
            mp4.persist(&path)?;
            report["video"] = json!(path);
        }
        if let Some(Some(worker)) = worker {
            report["workerPid"] = json!(worker.pid());
        }
        report["ok"] = json!(ok);
        report["issues"] = json!(issues);
        report["size"] = json!(a.size);
        report["frame"] = json!(frame);
        report["dpi"] = json!(a.dpi);
        report["elapsedMs"] = json!(start.elapsed().as_millis());
        report["image"] = if rendered {
            json!(self.output)
        } else {
            Value::Null
        };
        report["report"] = json!(self.output.with_extension("json"));
        if rendered {
            image.persist(&self.output)?;
        }
        let mut details = NamedTempFile::new_in(dir)?;
        serde_json::to_writer(&mut details, &report)?;
        details.persist(self.output.with_extension("json"))?;
        report["elementCount"] = json!(
            report["elements"]
                .as_array()
                .map(Vec::len)
                .unwrap_or_default()
        );
        report.as_object_mut().unwrap().remove("motion");
        report.as_object_mut().unwrap().remove("elements");
        report.as_object_mut().unwrap().remove("dependencies");
        report.as_object_mut().unwrap().remove("observations");
        Ok(report)
    }
    fn run(&mut self) -> Result<bool> {
        let mut worker = None;
        loop {
            let result = self
                .render(self.args.watch.then_some(&mut worker))
                .and_then(|report| {
                    writeln!(std::io::stdout().lock(), "{report}")?;
                    Ok(report["ok"] == true)
                });
            if let Err(e) = &result {
                // Invalidate only our own previous report. An input may itself be named scene.json.
                let path = self.output.with_extension("json");
                if let Ok(bytes) = fs::read(&path)
                    && let Ok(old) = serde_json::from_slice::<Value>(&bytes)
                    && old["report"] == json!(path)
                    && (old["image"] == json!(self.output) || old["image"].is_null())
                {
                    let mut details = NamedTempFile::new_in(path.parent().unwrap())?;
                    serde_json::to_writer(
                        &mut details,
                        &json!({"ok":false,"error":format!("{e:#}"),"report":path,"image":null}),
                    )?;
                    details.persist(path)?;
                }
            }
            if !self.args.watch {
                return result;
            }
            if let Err(e) = result {
                println!("{}", json!({"ok":false,"error":format!("{e:#}")}));
            }
            loop {
                std::thread::sleep(Duration::from_millis(60));
                if self
                    .inputs
                    .iter()
                    .any(|(path, before)| stamp(path) != *before)
                {
                    std::thread::sleep(Duration::from_millis(35));
                    for (path, before) in &mut self.inputs {
                        *before = stamp(path);
                    }
                    break;
                }
            }
        }
    }
}

fn write_png(path: &Path, size: (u32, u32), pixels: &[u8]) -> Result<()> {
    let mut tmp = NamedTempFile::new_in(path.parent().unwrap())?;
    {
        let mut encoder = png::Encoder::new(&mut tmp, size.0, size.1);
        encoder.set_color(png::ColorType::Rgba);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder.write_header()?;
        writer.write_image_data(pixels)?;
        writer.finish()?;
    }
    tmp.persist(path)?;
    Ok(())
}

fn new_directory(path: &Path) -> Result<()> {
    fs::create_dir_all(path)?;
    ensure!(
        fs::read_dir(path)?.next().is_none(),
        "output folder must be empty"
    );
    Ok(())
}

fn run_capture(args: &[std::ffi::OsString]) -> Result<(bool, Value)> {
    let output = Command::new(std::env::current_exe()?).args(args).output()?;
    let record: Value = serde_json::from_slice(&output.stdout).with_context(|| {
        format!(
            "preview failed: {}",
            String::from_utf8_lossy(&output.stderr)
        )
    })?;
    Ok((output.status.success() && record["ok"] == true, record))
}

fn main() -> ExitCode {
    let result = (|| -> Result<bool> {
        let mut argv = std::env::args_os();
        let exe = argv.next().unwrap();
        let command = argv.next();
        if command.as_deref() == Some(std::ffi::OsStr::new("materials")) {
            return material_catalog::Materials::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("capture")) {
            return live::Live::parse_from(std::iter::once(exe).chain(argv)).run("capture", false);
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("record")) {
            let cmd = live::Record::parse_from(std::iter::once(exe).chain(argv));
            let action = if cmd.action == "start" {
                "record_start"
            } else {
                "record_stop"
            };
            return cmd.live.run(action, cmd.state);
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("mcp")) {
            return mcp::Mcp::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("serve")) {
            return server::Serve::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("explore")) {
            return agent_qa::Explore::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("expect")) {
            return agent_qa::Expect::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("audit")) {
            return visual_audit::Audit::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("batch")) {
            return batch::Batch::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("verify-engine")) {
            return engine::Verify::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() == Some(std::ffi::OsStr::new("benchmark")) {
            return benchmark::Bench::parse_from(std::iter::once(exe).chain(argv)).run();
        }
        if command.as_deref() != Some(std::ffi::OsStr::new("preview")) {
            bail!(
                "usage: vacuus <materials|capture|record|expect|explore|preview|audit|serve|mcp|batch|verify-engine|benchmark> --help"
            )
        }
        let raw = std::iter::once(exe).chain(argv).collect::<Vec<_>>();
        let mut args = Preview::parse_from(&raw);
        live::expand(&mut args, &raw)?;
        Capture::new(args)?.run()
    })();
    match result {
        Ok(true) => ExitCode::SUCCESS,
        Ok(false) => ExitCode::FAILURE,
        Err(e) => {
            println!("{}", json!({"ok":false,"error":format!("{e:#}")}));
            ExitCode::from(2)
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn tolerance_counts_pixels_including_alpha() {
        assert_eq!(
            changed(
                &[5, 4, 4, 255, 1, 1, 1, 20],
                &[0, 0, 0, 254, 1, 1, 1, 15],
                4
            ),
            2
        );
        assert_eq!(changed(&[5, 4, 4, 255], &[0, 0, 0, 254], 5), 0);
    }
    #[test]
    fn viewport_is_bounded() {
        assert!(size("3840x2160").is_ok());
        for v in ["0x100", "8192x8192", "100x0", "-1x17", "3.4x11"] {
            assert!(size(v).is_err());
        }
    }
}
