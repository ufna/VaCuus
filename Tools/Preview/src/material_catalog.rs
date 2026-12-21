// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

#[derive(Parser)]
#[command(about = "Read the UI materials registered in a running development game")]
pub struct Materials {
    #[arg(long)]
    project: PathBuf,
    #[arg(long, value_parser=mcp::session)]
    session: String,
    /// Save a new Preview catalog. Existing files are never replaced.
    #[arg(long)]
    out: Option<PathBuf>,
}

impl Materials {
    pub fn run(self) -> Result<bool> {
        let game = mcp::directory(&self.project, &self.session)?;
        let reply = mcp::query(&game, &json!({"op":"materials"}))?;
        let catalog = &reply["catalog"];
        ensure!(
            catalog["version"] == 1 && catalog["materials"].is_object(),
            "expected material catalog v1 from the game"
        );
        if let Some(path) = self.out {
            ensure!(
                path.extension().is_some_and(|ext| ext == "json"),
                "--out requires a new .json file"
            );
            let mut tmp = NamedTempFile::new_in(path.parent().context("missing output folder")?)?;
            serde_json::to_writer_pretty(&mut tmp, catalog)?;
            tmp.write_all(b"\n")?;
            ensure!(
                tmp.as_file().metadata()?.len() <= 4 << 20,
                "materials.json exceeds Preview's 4 MiB limit"
            );
            tmp.persist_noclobber(&path)?;
        }
        println!("{catalog}");
        Ok(true)
    }
}
