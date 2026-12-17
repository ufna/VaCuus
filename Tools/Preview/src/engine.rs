// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

#[derive(Parser)]
#[command(
    about = "Render one DevUI document in Unreal and Preview. Save both PNGs and a difference image."
)]
pub struct Verify {
    /// Installed file underneath Content/DevUI
    document: PathBuf,
    #[arg(long)]
    editor: PathBuf,
    #[arg(long)]
    project: PathBuf,
    /// New directory for this comparison
    #[arg(long)]
    out: PathBuf,
    #[arg(long, default_value="1280x720",value_parser=size)]
    size: (u32, u32),
    /// Number of 60 Hz updates, starting at time zero.
    #[arg(long, default_value_t=8,value_parser=clap::value_parser!(u32).range(1..=120))]
    pulses: u32,
    /// Replay the same timed interactions in both renderers, including state assertions
    #[arg(long)]
    scenario: Option<PathBuf>,
    #[arg(long, default_value_t = 0)]
    max_changed: usize,
    #[arg(long, default_value_t = 0)]
    tolerance: u8,
    /// Stop the editor process we started if automation stalls
    #[arg(long, default_value_t=240,value_parser=clap::value_parser!(u64).range(10..=3600))]
    timeout: u64,
}

impl Verify {
    pub fn run(mut self) -> Result<bool> {
        let replay = self
            .scenario
            .as_ref()
            .map(|p| scenario::load(p))
            .transpose()?;
        if let Some((actions, ticks)) = &replay {
            ensure!(
                !actions
                    .as_array()
                    .unwrap()
                    .iter()
                    .any(|a| a["op"] == "model"),
                "verify-engine cannot replay model updates. Use preview or audit for timed fixture data."
            );
            self.pulses = self.pulses.max(ticks + 1);
        }
        let project = self.project.canonicalize().context("missing .uproject")?;
        ensure!(
            project.is_file() && project.extension().is_some_and(|s| s == "uproject"),
            "expected .uproject"
        );
        let editor = self
            .editor
            .canonicalize()
            .context("missing editor executable")?;
        let doc = self.document.canonicalize()?;
        let root = doc
            .ancestors()
            .find(|p| p.ends_with("Content/DevUI"))
            .context("document must be under Content/DevUI")?;
        let relative = doc
            .strip_prefix(root)?
            .to_str()
            .context("invalid document path")?
            .replace(std::path::MAIN_SEPARATOR, "/");
        ensure!(
            relative.ends_with(".rml")
                && !relative.contains(['"', ',', '\n', '\r'])
                && !relative.contains(".."),
            "invalid VFS path"
        );
        let dir = project.parent().unwrap();
        let plugin = dir.join("Plugins/VaCuus/Content/DevUI");
        let resolved = [
            plugin.join(&relative),
            dir.join("Content/DevUI").join(&relative),
        ]
        .into_iter()
        .find(|p| p.is_file());
        ensure!(
            resolved
                .context("install document into the selected project or its VaCuus plugin")?
                .canonicalize()?
                == doc,
            "document is shadowed by a plugin or belongs to a different project"
        );
        super::new_directory(&self.out)?;
        let out = self.out.canonicalize()?;
        let log = out.join("editor.log");
        let reference = out.join("unreal.png");
        let (w, h) = self.size;
        let token = tempfile::Builder::new().rand_bytes(24).tempfile_in(&out)?;
        let mut id = String::new();
        for b in token
            .path()
            .file_name()
            .unwrap()
            .to_string_lossy()
            .bytes()
            .rev()
            .take(16)
        {
            id.push_str(&format!("{b:02x}"));
        }
        let source = dir
            .join("Saved/Automation/VaCuus")
            .join(format!("{id}.png"));
        ensure!(!source.exists(), "stale engine capture");
        let actions = source.with_extension("actions");
        let trace = source.with_extension("trace");
        let _cleanup = if let Some((steps, _)) = &replay {
            ensure!(!trace.exists(), "stale engine trace");
            fs::create_dir_all(source.parent().unwrap())?;
            let mut file = NamedTempFile::new_in(source.parent().unwrap())?;
            serde_json::to_writer(&mut file, steps)?;
            file.persist_noclobber(&actions)?;
            Some((
                tempfile::TempPath::try_from_path(&actions)?,
                tempfile::TempPath::try_from_path(&trace)?,
            ))
        } else {
            None
        };
        let mut child = Command::new(editor)
            .arg(&project)
            .args(self.scenario.as_ref().map(|_| "-VaCuusReplay"))
            .args([
                "-unattended",
                "-nosplash",
                "-nosound",
                "-nop4",
                "-RenderOffscreen",
                "-NoAnalytics",
                "-NoLiveCoding",
            ])
            .arg(format!("-abslog={}", log.display()))
            .arg(format!("-VaCuusCaptureId={id}"))
            .arg(format!("-VaCuusDocument={relative}"))
            .arg(format!("-VaCuusWidth={w}"))
            .arg(format!("-VaCuusHeight={h}"))
            .arg(format!("-VaCuusPulses={}", self.pulses))
            .arg("-ExecCmds=Automation RunTests VaCuus.Render.PreviewParity; Quit")
            .stdout(Stdio::null())
            .stderr(Stdio::inherit())
            .spawn()?;
        let start = Instant::now();
        let status = loop {
            if let Some(status) = child.try_wait()? {
                break status;
            }
            if start.elapsed().as_secs() >= self.timeout {
                let _ = child.kill();
                let _ = child.wait();
                bail!("Unreal timed out, see {}", log.display());
            }
            std::thread::sleep(Duration::from_millis(100));
        };
        if source.is_file() {
            fs::copy(&source, &reference)?;
            fs::remove_file(&source)?;
        }
        ensure!(
            status.success() && reference.is_file(),
            "Unreal capture failed ({status}), see {}",
            log.display()
        );
        let before = decode(&reference, self.size)?;
        let mut args = vec![
            "preview".into(),
            doc.into_os_string(),
            "--frame".into(),
            (self.pulses - 1).to_string().into(),
            "--size".into(),
            format!("{w}x{h}").into(),
            "--out".into(),
            out.join("preview.png").into_os_string(),
            "--baseline".into(),
            reference.clone().into_os_string(),
            "--max-changed".into(),
            self.max_changed.to_string().into(),
            "--tolerance".into(),
            self.tolerance.to_string().into(),
        ];
        let mut issues = Vec::new();
        if let Some(scenario_path) = self.scenario {
            args.extend(["--scenario".into(), scenario_path.into_os_string()]);
            let steps: Vec<Value> = serde_json::from_slice(
                &fs::read(&trace).context("engine did not export a scenario trace")?,
            )?;
            let actions = replay.as_ref().unwrap().0.as_array().unwrap();
            ensure!(steps.len() == actions.len(), "engine skipped steps");
            for (step, action) in steps.iter().zip(actions) {
                ensure!(
                    ["step", "tick", "op"]
                        .iter()
                        .all(|k| step[*k] == action[*k]),
                    "mismatched engine timeline"
                );
                if step["ok"] != true {
                    issues.push(json!({"code":"engine-action","result":step}));
                }
                if step["op"] == "expect" && step["ok"] == true {
                    ensure!(step["expect"] == action["arg"], "missing engine assertion");
                }
            }
            let report = json!({"steps":steps});
            scenario::check(&report, &mut issues);
            fs::write(out.join("unreal.json"), serde_json::to_vec_pretty(&report)?)?;
        }
        let (capture, info) = super::run_capture(&args)?;
        let capture = capture && issues.is_empty();
        ensure!(
            info["changedPixels"].is_number(),
            "Preview comparison did not run: {info}"
        );
        let mut pixels = decode(&out.join("preview.png"), self.size)?;
        for (src, ref_pixel) in pixels
            .as_chunks_mut::<4>()
            .0
            .iter_mut()
            .zip(before.as_chunks::<4>().0.iter())
        {
            let error = src
                .iter()
                .zip(ref_pixel)
                .map(|(&a, &b)| a.abs_diff(b))
                .max()
                .unwrap();
            src.copy_from_slice(if error > self.tolerance {
                &[255, 52, 80, 255]
            } else {
                &[16, 24, 36, 255]
            });
        }
        let diff = out.join("diff.png");
        super::write_png(&diff, self.size, &pixels)?;
        let summary = json!({"ok":capture,"engineIssues":issues,"previewIssues":info["issues"],"document":relative,"pulses":self.pulses,"size":self.size,"tolerance":self.tolerance,"maxChanged":self.max_changed,"changedPixels":info["changedPixels"],"preview":info["image"],"engine":reference,"diff":diff,"log":log});
        fs::write(
            out.join("comparison.json"),
            serde_json::to_vec_pretty(&summary)?,
        )?;
        println!("{summary}");
        Ok(capture)
    }
}
