// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

#[derive(Parser)]
#[command(about = "Export a live development view as an offline Preview fixture")]
pub struct Live {
    /// Game project launched with -VaCuusAgent=<session>
    #[arg(long)]
    project: PathBuf,
    #[arg(long, value_parser=mcp::session)]
    session: String,
    /// Required if several game views are available
    #[arg(long, value_parser=clap::value_parser!(u32).range(1..))]
    view: Option<u32>,
    /// New capture folder, or the same folder when stopping a recording
    #[arg(long)]
    out: PathBuf,
}

#[derive(Parser)]
#[command(about = "Record player or agent actions as a timed Preview scenario")]
pub struct Record {
    #[arg(value_parser = ["start", "stop"])]
    pub action: String,
    /// Also record model updates. Use on start only. May include private game data.
    #[arg(long)]
    pub state: bool,
    #[command(flatten)]
    pub live: Live,
}

fn save(path: &Path, value: &Value) -> Result<()> {
    let mut tmp = NamedTempFile::new_in(path.parent().context("missing output folder")?)?;
    serde_json::to_writer(&mut tmp, value)?;
    tmp.write_all(b"\n")?;
    tmp.persist_noclobber(path)?;
    Ok(())
}

fn read_meta(folder: &Path) -> Result<Value> {
    let m: Value = serde_json::from_slice(
        &fs::read(folder.join("capture.json")).context("missing capture.json in fixture folder")?,
    )?;
    ensure!(m["format"] == "vacuus-1", "unknown capture format");
    Ok(m)
}

fn document(meta: &Value) -> Result<PathBuf> {
    let name = meta["document"].as_str().context("missing document")?;
    ensure!(
        !name.contains(['\\', ':', '\0'])
            && name.split('/').all(|s| !matches!(s, "" | "." | ".."))
            && name.ends_with(".rml"),
        "expected a relative DevUI RML path"
    );
    Ok(PathBuf::from(name))
}

impl Live {
    pub fn run(self, action: &str, state: bool) -> Result<bool> {
        ensure!(
            !state || action == "record_start",
            "--state is only valid on record start"
        );
        let game = mcp::directory(&self.project, &self.session)?;
        let mut req = json!({"op":action});
        if state {
            req["state"] = json!(true);
        }
        let path = self.out.join("scenario.json");
        if let Some(view) = self.view {
            req["view"] = json!(view);
        }
        if action == "record_stop" {
            let meta = read_meta(&self.out)?;
            ensure!(
                meta["recording"] == true && meta["session"] == self.session,
                "use the recording folder from this session"
            );
            ensure!(!path.exists(), "scenario already saved");
            if self.view.is_some() {
                ensure!(req["view"] == meta["view"], "wrong view");
            }
            req["view"] = meta["view"].clone();
            let reply = mcp::query(&game, &req)?;
            let mut tmp = NamedTempFile::new_in(&self.out)?;
            serde_json::to_writer(&mut tmp, &reply["scenario"])?;
            tmp.flush()?;
            let (_, ticks) = scenario::load(tmp.path())?;
            tmp.persist_noclobber(&path)?;
            println!(
                "{}",
                json!({"ok":true,"scenario":path,"ticks":ticks,"skipped":reply["skipped"]})
            );
            return Ok(true);
        }
        let parent = self
            .out
            .parent()
            .filter(|p| !p.as_os_str().is_empty())
            .unwrap_or(Path::new("."));
        fs::create_dir_all(parent)?;
        fs::create_dir(&self.out).context("capture requires a new output directory")?;
        let mut reply = match mcp::query(&game, &req) {
            Ok(reply) => reply,
            Err(error) => {
                let _ = fs::remove_dir(&self.out);
                return Err(error);
            }
        };
        let recording = action == "record_start";
        let result = (|| -> Result<()> {
            let name = document(&reply)?;
            let models = reply["models"].take();
            ensure!(models.is_object(), "invalid model data");
            let mut meta = json!({"format":"vacuus-1","document":name,"width":reply["width"],"height":reply["height"],
                "dpi":reply["dpi"],"view":reply["view"],"recording":recording});
            if recording {
                meta["session"] = json!(self.session);
                meta["state"] = json!(state);
            }
            save(&self.out.join("data.json"), &models)?;
            save(&self.out.join("capture.json"), &meta)?;
            println!(
                "{}",
                json!({"ok":true,"document":name,"view":reply["view"],"out":self.out,
                "models":models.as_object().unwrap().len(),"recording":recording,"state":state})
            );
            Ok(())
        })();
        if result.is_err() && recording {
            let _ = mcp::query(&game, &json!({"op":"record_stop","view":reply["view"]}));
        }
        result?;
        Ok(true)
    }
}

// Treat capture metadata as data only. The caller chooses the trusted asset
// root, never the game or the recorded file. Capture::new checks canonical paths.
pub fn expand(opts: &mut Preview, args: &[std::ffi::OsString]) -> Result<()> {
    if !opts.document.is_dir() {
        return Ok(());
    }
    let folder = &opts.document;
    let meta = read_meta(folder)?;
    let explicit = |name: &str| {
        args.iter()
            .any(|a| a == name || a.to_string_lossy().starts_with(&format!("{name}=")))
    };
    if !explicit("--size") {
        opts.size =
            size(&format!("{}x{}", meta["width"], meta["height"])).map_err(anyhow::Error::msg)?;
    }
    if !explicit("--dpi") {
        opts.dpi = meta["dpi"].as_f64().context("invalid capture DPI")? as f32;
    }
    if opts.data.is_none() {
        opts.data = Some(folder.join("data.json"));
    }
    if meta["recording"] == true && opts.scenario.is_none() {
        opts.scenario = Some(folder.join("scenario.json"));
    }
    let root = opts.root.get_or_insert_with(|| {
        std::env::var_os("VACUUS_DEVUI")
            .map(PathBuf::from)
            .unwrap_or_else(|| PathBuf::from("Content/DevUI"))
    });
    opts.document = root.join(document(&meta)?);
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn offline_replay_uses_the_caller_root_and_preserves_overrides() -> Result<()> {
        let d = tempfile::tempdir()?;
        let fixture = d.path().join("capture.json");
        save(
            &fixture,
            &json!({"format":"vacuus-1","document":"Hud/view.rml","width":900,"height":620,"dpi":1.5,"recording":true}),
        )?;
        let argv = [
            "preview",
            d.path().to_str().unwrap(),
            "--root",
            "art",
            "--size=640x480",
            "--out",
            "out.png",
        ]
        .map(Into::into);
        let mut opts = Preview::try_parse_from(&argv)?;
        expand(&mut opts, &argv)?;
        assert_eq!(opts.document, Path::new("art/Hud/view.rml"));
        assert_eq!(opts.size, (640, 480));
        assert_eq!(opts.dpi, 1.5);
        assert_eq!(opts.scenario, Some(d.path().join("scenario.json")));
        assert_eq!(opts.data, Some(d.path().join("data.json")));
        assert!(save(&fixture, &Value::Null).is_err());
        for path in [
            "../bad.rml",
            "C:/other.rml",
            "/abs.rml",
            "not.js",
            "foo\\bar.rml",
        ] {
            assert!(document(&json!({"document":path})).is_err());
        }
        Ok(())
    }
}
