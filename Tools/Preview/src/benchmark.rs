// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use anyhow::{Context, Result, ensure};
use clap::{Parser, ValueEnum};
use serde_json::json;
use std::fs;
use std::io::BufReader;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

#[derive(Clone, Copy, PartialEq, ValueEnum)]
enum Variant {
    Empty,
    Umg,
    Vacuus,
    Peer,
}

#[derive(Parser)]
#[command(
    name = "vacuus benchmark",
    about = "Measure a single isolated UiBench case on Linux"
)]
pub struct Bench {
    #[arg(long)]
    project: PathBuf,
    #[arg(long)]
    editor: PathBuf,
    #[arg(long, value_enum)]
    variant: Variant,
    /// External UWidget class path. Supplied privately and omitted from the report.
    #[arg(long)]
    widget: Option<String>,
    #[arg(long)]
    animated: bool,
    /// New directory for this case. Existing data is never replaced.
    #[arg(long)]
    out: PathBuf,
}

fn document(animated: bool) -> String {
    let motion = if animated {
        "animation: 1s linear-in-out infinite pulse;"
    } else {
        ""
    };
    let mut html = format!(
        r#"<rml><head><title>UiBench</title><style>
    body {{ display:block; width:100%; height:100%; margin:0px; }}
    @keyframes pulse {{ 0% {{opacity:1;}} 50% {{opacity:0.55;}} 100% {{opacity:1;}} }}
    div {{ display:block; position:absolute; width:58px; height:34px; background-color:#18b4d6; {motion} }}
    </style></head><body>"#
    );
    for i in 0..192 {
        html += &format!(
            "<div style=\"left:{}px;top:{}px;\"/>",
            24 + 76 * (i % 16),
            24 + 54 * (i / 16)
        );
    }
    html + "</body></rml>"
}

fn probes(path: &Path) -> Result<Vec<u8>> {
    let mut reader = png::Decoder::new(BufReader::new(fs::File::open(path)?)).read_info()?;
    ensure!(reader.info().size() == (1280, 720), "wrong viewport");
    let mut buffer = vec![
        0;
        reader
            .output_buffer_size()
            .context("unexpected screenshot")?
    ];
    let frame = reader.next_frame(&mut buffer)?;
    let stride = frame.color_type.samples();
    ensure!(
        (3..=4).contains(&stride) && frame.bit_depth == png::BitDepth::Eight,
        "unexpected pixels"
    );
    let sample = |x: usize, y: usize| {
        let p = (1280 * y + x) * stride;
        let rgb = &buffer[p..p + 3];
        (rgb[1].saturating_sub(rgb[0]) > 45 && rgb[2] > rgb[1]).then_some(rgb[2])
    };
    let mut colors = vec![];
    for i in 0..192 {
        let (x, y) = (24 + 76 * (i % 16), 24 + 54 * (i / 16));
        for (dx, dy) in [(2, 2), (55, 31), (29, 17)] {
            colors.push(sample(x + dx, y + dy).with_context(|| format!("missing tile {i}"))?);
        }
        ensure!(
            sample(x + 65, y + 17).is_none() && sample(x + 29, y + 42).is_none(),
            "unexpected tile bounds"
        );
    }
    Ok(colors)
}

impl Bench {
    pub fn run(self) -> Result<bool> {
        let project = self.project.canonicalize()?;
        ensure!(
            project.ends_with("UiBench.uproject"),
            "use Tools/Benchmark host"
        );
        let base = project.parent().unwrap();
        let label = match self.variant {
            Variant::Empty => "Empty",
            Variant::Umg => "UMG",
            Variant::Vacuus => "VaCuus",
            Variant::Peer => "Competing UI plugin",
        };
        let widget = match self.variant {
            Variant::Peer => Some(self.widget.context("peer requires --widget")?),
            Variant::Vacuus => Some("/Script/VaCuusRender.VaCuusWidget".to_owned()),
            _ => None,
        };
        let saved = base.join("Saved");
        fs::create_dir_all(&saved)?;
        fs::create_dir(&self.out)?;
        let mut command = Command::new(self.editor);
        command.arg(&project).args([
            "/Engine/Maps/Entry",
            "-game",
            "-RenderOffscreen",
            "-ForceRes",
            "-resx=1280",
            "-resy=720",
            "-unattended",
            "-nosplash",
            "-nosound",
            "-nop4",
            "-NoVSync",
            "-UiBench",
        ]);
        let root = base.join("Content/DevUI");
        fs::create_dir_all(&root)?;
        let markup = if self.animated {
            "motion.rml"
        } else {
            "tiles.rml"
        };
        let file = root.join(markup);
        let source = document(self.animated);
        if file.exists() {
            ensure!(fs::read_to_string(&file)? == source, "conflicting fixture");
        } else {
            fs::write(&file, source)?;
        }
        if self.animated {
            command.arg("-Animate");
        }
        if self.variant == Variant::Empty {
            command.arg("-Empty");
        }
        if let Some(class) = widget {
            let prefix = if self.variant == Variant::Peer {
                "Content/DevUI/"
            } else {
                ""
            };
            command
                .arg(format!("-WidgetClass={class}"))
                .arg(format!("-Document={prefix}{markup}"));
        }
        let outputs = ["check75.png", "check115.png", "cpu.csv"];
        for file in outputs {
            ensure!(
                !saved.join(file).exists(),
                "previous run left {file} in the host, archive it before rerunning"
            );
        }
        let mut child = command
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()?;
        let start = Instant::now();
        loop {
            if let Some(status) = child.try_wait()? {
                ensure!(
                    status.success(),
                    "editor failed ({status}), inspect the private host log"
                );
                break;
            }
            if start.elapsed() > Duration::from_secs(900) {
                child.kill()?;
                child.wait()?;
                anyhow::bail!("editor timed out");
            }
            std::thread::sleep(Duration::from_millis(100));
        }
        for file in outputs {
            fs::copy(saved.join(file), self.out.join(file))?;
            fs::remove_file(saved.join(file))?;
        }
        if self.variant != Variant::Empty {
            let a = probes(&self.out.join(outputs[0]))?;
            let b = probes(&self.out.join(outputs[1]))?;
            ensure!(
                (a != b) == self.animated,
                "unexpected motion, repeat if screenshots hit the same phase"
            );
        }
        let mut values = fs::read_to_string(self.out.join("cpu.csv"))?
            .lines()
            .map(str::parse::<f64>)
            .collect::<Result<Vec<_>, _>>()?;
        ensure!(
            values.len() == 600 && values.iter().all(|v| v.is_finite() && *v > 0.),
            "bad sample stream"
        );
        values.sort_by(f64::total_cmp);
        let report = json!({"variant":label, "animated":self.animated,"tiles":if self.variant == Variant::Empty {0} else {192},
            "metric":"game-thread CPU us/frame", "warmup":240, "n":600,"p50":(values[299]+values[300])/2., "p95":values[569]});
        fs::write(self.out.join("report.json"), report.to_string())?;
        println!("{report}");
        Ok(true)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn workload() {
        let idle = document(false);
        assert_eq!(idle.matches("<div ").count(), 192);
        assert_eq!(
            document(true).replace("animation: 1s linear-in-out infinite pulse;", ""),
            idle
        );
    }
}
