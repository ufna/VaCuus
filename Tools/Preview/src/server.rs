// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;
use std::io::{BufRead, Read};
use std::process::Child;
use std::sync::mpsc;

pub struct Worker {
    key: (PathBuf, (u32, u32)),
    child: Child,
    responses: mpsc::Receiver<Vec<u8>>,
}

impl Drop for Worker {
    fn drop(&mut self) {
        let _ = self.child.kill();
        let _ = self.child.wait();
    }
}

impl Worker {
    fn start(cmd: &Command, key: (PathBuf, (u32, u32))) -> Result<Self> {
        let mut child = Command::new(cmd.get_program());
        child
            .current_dir(&key.0)
            .arg("--worker")
            .stdin(Stdio::piped())
            .stdout(Stdio::piped());
        for (k, v) in cmd.get_envs() {
            if let Some(value) = v {
                child.env(k, value);
            } else {
                child.env_remove(k);
            }
        }
        let mut child = child.spawn()?;
        let mut reader = BufReader::new(child.stdout.take().unwrap());
        let (tx, responses) = mpsc::sync_channel(1);
        std::thread::spawn(move || {
            loop {
                let mut line = Vec::new();
                if (&mut reader)
                    .take(64 << 20)
                    .read_until(b'\n', &mut line)
                    .is_err()
                    || !line.ends_with(b"\n")
                    || tx.send(line).is_err()
                {
                    break;
                }
            }
        });
        Ok(Self {
            key,
            child,
            responses,
        })
    }

    pub fn render(
        slot: &mut Option<Self>,
        cmd: &Command,
        size: (u32, u32),
    ) -> Result<(bool, Vec<u8>)> {
        let key = (cmd.get_current_dir().unwrap().to_owned(), size);
        let mut worker = match slot.take() {
            Some(w) if w.key == key => w,
            _ => Self::start(cmd, key)?,
        };
        let args = cmd
            .get_args()
            .map(|v| v.to_str().context("non-UTF8 preview argument"))
            .collect::<Result<Vec<_>>>()?;
        let env = cmd
            .get_envs()
            .filter_map(|(k, v)| Some((k.to_str()?, v?.to_str()?)))
            .collect::<BTreeMap<_, _>>();
        writeln!(
            worker.child.stdin.as_mut().unwrap(),
            "{}",
            json!({"args":args,"env":env})
        )?;
        let bytes = worker
            .responses
            .recv_timeout(Duration::from_secs(60))
            .context("preview worker failed or timed out")?;
        let report: Value = serde_json::from_slice(&bytes)?;
        *slot = Some(worker);
        Ok((report["errors"].as_f64() == Some(0.), bytes))
    }
    pub fn pid(&self) -> u32 {
        self.child.id()
    }
}

#[derive(Parser)]
#[command(
    about = "Read one JSON object with id and args per line on stdin. Reuse the renderer across captures."
)]
pub struct Serve {}

pub fn read_lines(mut process: impl FnMut(Result<Value>) -> Option<Value>) -> Result<bool> {
    let mut input = std::io::stdin().lock();
    loop {
        let mut line = Vec::new();
        if (&mut input).take(1 << 20).read_until(b'\n', &mut line)? == 0 {
            break;
        }
        ensure!(line.len() < 1 << 20, "request too large");
        if let Some(response) = process(serde_json::from_slice(&line).map_err(Into::into)) {
            writeln!(std::io::stdout().lock(), "{response}")?;
        }
    }
    Ok(true)
}

impl Serve {
    pub fn run(self) -> Result<bool> {
        let mut worker = None;
        read_lines(|input| {
            let mut id = Value::Null;
            let response = (|| -> Result<Value> {
                let request = input?;
                id = request["id"].clone();
                let args: Vec<String> = serde_json::from_value(request["args"].clone())?;
                let opts =
                    Preview::try_parse_from(std::iter::once("preview".to_owned()).chain(args))?;
                ensure!(
                    !opts.watch && !opts.video,
                    "serve accepts single image requests"
                );
                Capture::new(opts)?.render(Some(&mut worker))
            })();
            let mut result =
                response.unwrap_or_else(|e| json!({"ok":false,"error":format!("{e:#}")}));
            result["id"] = id;
            Some(result)
        })
    }
}
