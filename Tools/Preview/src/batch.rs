// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;
use serde::Deserialize;
use std::ffi::OsString;

#[derive(Parser)]
#[command(
    about = "Render a JSON screen matrix with a contact sheet, per-case reports and optional baselines."
)]
pub struct Batch {
    manifest: PathBuf,
    /// New directory for outputs
    #[arg(long)]
    out: PathBuf,
    #[arg(long)]
    baseline: Option<PathBuf>,
    #[arg(long, default_value_t = 0, requires = "baseline")]
    tolerance: u8,
    #[arg(long, default_value_t = 0, requires = "baseline")]
    max_changed: usize,
    #[arg(long,default_value_t=3,value_parser=clap::value_parser!(u32).range(1..=8))]
    columns: u32,
    #[arg(long,default_value_t=2,value_parser=clap::value_parser!(u32).range(1..=4))]
    jobs: u32,
    /// Also capture long, RTL and CJK stress text for each case
    #[arg(long)]
    locale_matrix: bool,
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
struct Manifest {
    sizes: Vec<String>,
    devices: Option<Vec<String>>,
    locales: Option<Vec<PathBuf>>,
    screens: Vec<Screen>,
}
#[derive(Deserialize)]
#[serde(deny_unknown_fields, rename_all = "camelCase")]
struct Screen {
    name: String,
    document: PathBuf,
    root: Option<PathBuf>,
    data: Option<PathBuf>,
    scenario: Option<PathBuf>,
    font: Option<PathBuf>,
    stable: Option<Vec<String>>,
    max_shift: Option<f64>,
    #[serde(default)]
    profile: bool,
    frame: Option<u32>,
    dpi: Option<f32>,
    expect: Option<Vec<String>>,
    #[serde(default)]
    strict: bool,
    #[serde(default)]
    styles: bool,
    #[serde(default)]
    a11y: bool,
    #[serde(default)]
    layout: bool,
    #[serde(default)]
    pseudo: bool,
    contrast: Option<f64>,
    simulate: Option<String>,
}
const TILE: (u32, u32) = (384, 216);
pub(super) struct Job {
    pub key: String,
    pub args: Vec<OsString>,
    pub size: (u32, u32),
    pub image: PathBuf,
}

fn thumbnail(sheet: &mut [u8], columns: u32, index: u32, job: &Job, passed: bool) -> Result<()> {
    let (w, h) = job.size;
    let (tw, th) = TILE;
    let x = index % columns * tw;
    let y = index / columns * th;
    let stride = tw * columns;
    let mut draw = |i: u32, j: u32, px: &[u8]| {
        let at = 4 * ((j + y) * stride + x + i) as usize;
        sheet[at..at + 4].copy_from_slice(px);
    };
    for i in 2..tw - 2 {
        for j in th - 5..th - 2 {
            draw(
                i,
                j,
                if passed {
                    &[48, 215, 158, 255]
                } else {
                    &[255, 65, 84, 255]
                },
            );
        }
    }
    if !job.image.exists() {
        return Ok(());
    }
    let src = decode(&job.image, job.size)?;
    let scale = ((tw - 8) as f64 / w as f64).min((th - 12) as f64 / h as f64);
    let width = (scale * w as f64).round().max(1.) as u32;
    let height = (scale * h as f64).round().max(1.) as u32;
    for j in 0..height {
        for i in 0..width {
            let from = 4 * ((j * h / height) * w + i * w / width) as usize;
            draw(
                i + (tw - width) / 2,
                j + (th - 6 - height) / 2,
                &src[from..from + 4],
            );
        }
    }
    Ok(())
}

pub(super) fn locale_matrix(jobs: Vec<Job>, enabled: bool) -> Result<Vec<Job>> {
    if !enabled {
        return Ok(jobs);
    }
    ensure!(
        jobs.len() <= 32,
        "locale matrix expands each case fourfold, limit 32 base cases"
    );
    let mut expanded = Vec::new();
    let mut keys = HashSet::new();
    for job in jobs {
        for suffix in ["", "long", "rtl", "cjk"] {
            let key = if suffix.is_empty() {
                job.key.clone()
            } else {
                format!("{}-{suffix}", job.key)
            };
            ensure!(
                keys.insert(key.to_ascii_lowercase()),
                "duplicate locale case {key}"
            );
            let image = job.image.with_file_name(format!("{key}.png"));
            let mut args = job.args.clone();
            if !suffix.is_empty() {
                ensure!(
                    !args.iter().any(|a| a == "--pseudo"),
                    "--locale-matrix conflicts with a screen's pseudo flag"
                );
                for flag in ["--out", "--baseline"] {
                    if let Some(pos) = args.iter().position(|a| a == flag) {
                        args[pos + 1] = PathBuf::from(&args[pos + 1])
                            .with_file_name(format!("{key}.png"))
                            .into_os_string();
                    }
                }
                args.extend(["--stress-locale".into(), suffix.into()]);
            }
            expanded.push(Job {
                key,
                args,
                size: job.size,
                image,
            });
        }
    }
    Ok(expanded)
}

impl Batch {
    pub(super) fn expand(&self) -> Result<Vec<Job>> {
        let file = self.manifest.canonicalize()?;
        let root = file.parent().unwrap();
        let m: Manifest = serde_json::from_slice(&fs::read(&file)?)?;
        let devices = m.devices.unwrap_or_else(|| vec!["keyboard".to_owned()]);
        let mut locales = vec![(String::new(), None)];
        if let Some(paths) = m.locales {
            ensure!(paths.len() <= 128, "too many locales");
            locales.clear();
            let mut required = HashSet::new();
            for path in paths {
                let path = root.join(path);
                let spec = inspect::locale(&path)?;
                let strings = spec["strings"].as_object().unwrap();
                if locales.is_empty() {
                    required.extend(strings.keys().cloned());
                }
                for key in &required {
                    ensure!(
                        strings.contains_key(key),
                        "{} missing translation {key}",
                        path.display()
                    );
                }
                locales.push((format!("-{}", spec["lang"].as_str().unwrap()), Some(path)));
            }
        }
        let count = m
            .screens
            .len()
            .saturating_mul(m.sizes.len())
            .saturating_mul(devices.len())
            .saturating_mul(locales.len());
        ensure!((1..=128).contains(&count), "expected 1 to 128 captures");
        let out = std::env::current_dir()?.join(&self.out);
        let mut jobs = Vec::new();
        let mut names = HashSet::new();
        for screen in m.screens {
            ensure!(
                !screen.name.is_empty()
                    && screen.name.len() <= 72
                    && screen
                        .name
                        .bytes()
                        .all(|c| c.is_ascii_alphanumeric() || b"_-".contains(&c)),
                "invalid screen name"
            );
            for (suffix, language) in &locales {
                for resolution in &m.sizes {
                    let dimensions = size(resolution)?;
                    for device in &devices {
                        ensure!(
                            matches!(device.as_str(), "keyboard" | "gamepad" | "touch"),
                            "unknown device"
                        );
                        let key = format!(
                            "{}-{}x{}-{device}{suffix}",
                            screen.name, dimensions.0, dimensions.1
                        );
                        ensure!(
                            names.insert(key.to_ascii_lowercase()),
                            "duplicate case {key}"
                        );
                        let filename = format!("{key}.png");
                        let image = out.join(&filename);
                        let mut args = vec![
                            "preview".into(),
                            root.join(&screen.document).into_os_string(),
                            "--size".into(),
                            resolution.into(),
                            "--input-device".into(),
                            device.into(),
                            "--out".into(),
                            image.clone().into_os_string(),
                        ];
                        for (flag, value) in [
                            ("--root", &screen.root),
                            ("--data", &screen.data),
                            ("--scenario", &screen.scenario),
                            ("--locale", language),
                        ] {
                            if let Some(value) = value {
                                args.extend([flag.into(), root.join(value).into_os_string()]);
                            }
                        }
                        for (flag, value) in [
                            ("--frame", screen.frame.map(|v| v.to_string())),
                            ("--max-shift", screen.max_shift.map(|v| v.to_string())),
                            ("--dpi", screen.dpi.map(|v| v.to_string())),
                            ("--contrast", screen.contrast.map(|v| v.to_string())),
                            ("--simulate", screen.simulate.clone()),
                        ] {
                            if let Some(value) = value {
                                args.extend([flag.into(), value.into()]);
                            }
                        }
                        for (flag, on) in [
                            ("--strict", screen.strict),
                            ("--profile", screen.profile),
                            ("--styles", screen.styles),
                            ("--a11y", screen.a11y),
                            ("--layout", screen.layout),
                            ("--pseudo", screen.pseudo),
                        ] {
                            if on {
                                args.push(flag.into());
                            }
                        }
                        if let Some(font) = &screen.font {
                            args.extend(["--font".into(), font.into()]);
                        }
                        for id in screen.stable.iter().flatten() {
                            args.extend(["--stable".into(), id.into()]);
                        }
                        for id in screen.expect.iter().flatten() {
                            args.extend(["--expect".into(), id.into()]);
                        }
                        if let Some(base) = &self.baseline {
                            args.extend([
                                "--baseline".into(),
                                base.join(&filename).into_os_string(),
                                "--tolerance".into(),
                                self.tolerance.to_string().into(),
                                "--max-changed".into(),
                                self.max_changed.to_string().into(),
                            ]);
                        }
                        jobs.push(Job {
                            key,
                            args,
                            size: dimensions,
                            image,
                        });
                    }
                }
            }
        }
        Ok(jobs)
    }

    pub fn run(self) -> Result<bool> {
        let jobs = locale_matrix(self.expand()?, self.locale_matrix)?;
        let count = jobs.len();
        let columns = self.columns.min(count as u32);
        let dims = (columns * TILE.0, (count as u32).div_ceil(columns) * TILE.1);
        ensure!(
            dims.1 <= 8192,
            "increase --columns to keep sheet height <=8192"
        );
        let out = std::env::current_dir()?.join(&self.out);
        new_directory(&out)?;
        let mut sheet = vec![0; 4 * (dims.0 * dims.1) as usize];
        for px in sheet.as_chunks_mut::<4>().0 {
            px.copy_from_slice(&[17, 23, 35, 255]);
        }
        let mut results = Vec::new();
        let mut ok = true;
        for chunk in jobs.chunks(self.jobs as usize) {
            std::thread::scope(|s| -> Result<()> {
                let runners: Vec<_> = chunk
                    .iter()
                    .map(|job| s.spawn(move || run_capture(&job.args)))
                    .collect();
                for (job, runner) in chunk.iter().zip(runners) {
                    let (pass, result) = runner
                        .join()
                        .map_err(|_| anyhow::anyhow!("preview worker failed"))?
                        .unwrap_or_else(|e| (false, json!({"ok":false,"error":format!("{e:#}")})));
                    thumbnail(&mut sheet, columns, results.len() as u32, job, pass)?;
                    results.push(json!({"case":job.key,"result":result}));
                    ok &= pass;
                }
                Ok(())
            })?;
        }
        write_png(&out.join("sheet.png"), dims, &sheet)?;
        let report = out.join("batch.json");
        fs::write(
            &report,
            serde_json::to_vec_pretty(
                &json!({"ok":ok,"columns":columns,"tileSize":TILE,"cases":results}),
            )?,
        )?;
        println!(
            "{}",
            json!({"ok":ok,"count":count,"failed":results.iter().filter(|v|v["result"]["ok"]!=true).count(),"sheet":out.join("sheet.png"),"report":report})
        );
        Ok(ok)
    }
}
