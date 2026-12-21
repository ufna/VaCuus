// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;
use base64::Engine;
use tempfile::TempDir;

#[derive(Parser)]
#[command(about = "Local stdio MCP server. Only connect to trusted projects and games.")]
pub struct Mcp {
    /// Asset root for standalone rendering
    #[arg(long)]
    root: Option<PathBuf>,
    /// Project running with -VaCuusAgent=<session> in a development build
    #[arg(long, requires = "session")]
    project: Option<PathBuf>,
    #[arg(long,requires="project",value_parser=session)]
    session: Option<String>,
}

pub(super) fn session(s: &str) -> Result<String> {
    ensure!(
        (1..=48).contains(&s.len())
            && s.bytes()
                .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || matches!(c, b'-' | b'_')),
        "invalid game session"
    );
    Ok(s.into())
}

fn png(path: &Path) -> Result<Value> {
    ensure!(path.metadata()?.len() <= 24 << 20, "image exceeds 24 MiB");
    let bytes = fs::read(path)?;
    ensure!(bytes.starts_with(b"\x89PNG\r\n\x1a\n"), "no PNG returned");
    Ok(
        json!({"type":"image","mimeType":"image/png","data":base64::engine::general_purpose::STANDARD.encode(bytes)}),
    )
}
fn text_block(value: &Value) -> Value {
    json!({"type":"text","text":value.to_string()})
}

struct Server {
    root: Option<PathBuf>,
    game: Option<PathBuf>,
    scratch: TempDir,
    worker: Option<server::Worker>,
}

const OPERATIONS: &[(&str, &str)] = &[
    (
        "capture",
        "Read a typed offline fixture of bound models, document path and display size. May include private game data",
    ),
    (
        "record_start",
        "Start recording actions and return the initial fixture. Set state to include later model changes. These may contain private game data.",
    ),
    (
        "record_stop",
        "Stop recording and return a timed scenario and skipped action count",
    ),
    ("views", "List running UI views and their sizes"),
    (
        "materials",
        "List registered UI materials and their exposed parameter defaults",
    ),
    (
        "tree",
        "Read the top visible document, text, focus and boxes",
    ),
    (
        "styles",
        "Read winning declarations and element bounds by ID",
    ),
    (
        "models",
        "Read UI-side model field descriptions. May contain private game data",
    ),
    ("click", "Click the hit-tested centre of an element by ID"),
    ("drag", "Drag between two visible elements by ID"),
    ("focus", "Focus a visible element by ID"),
    ("hover", "Move the pointer to a visible element by ID"),
    ("key", "Send a named key such as tab, enter, back or left"),
    ("text", "Send text to the focused control"),
    (
        "device",
        "Set the prompt device to keyboard, gamepad or touch",
    ),
    ("screenshot", "Capture the running game viewport with UI"),
];

impl Server {
    fn tools(&self) -> Value {
        let mut list = vec![];
        if self.root.is_some() {
            list.push(json!({"name":"vacuus_preview","description":"Render a document under the configured DevUI root with a persistent renderer and include diagnostics and PNG",
              "inputSchema":{"type":"object","properties":{"document":{"type":"string"},"size":{"type":"string"},"frame":{"type":"integer","minimum":0,"maximum":3600},"scenario":{"type":"string"}},"required":["document"],"additionalProperties":false}}));
        }
        if self.game.is_some() {
            for &(name, description) in OPERATIONS {
                let mut properties = json!({});
                let mut required = vec![];
                if !matches!(name, "views" | "screenshot" | "materials") {
                    properties["view"] = json!({"type":"integer","minimum":1,"maximum":u32::MAX});
                }
                if name == "record_start" {
                    properties["state"] = json!({"type":"boolean","default":false});
                }
                if name == "drag" {
                    for key in ["from", "to"] {
                        properties[key] = json!({"type":"string","minLength":1,"maxLength":4096});
                        required.push(key);
                    }
                }
                if let Some(key) = argument(name) {
                    properties[key] = json!({"type":"string","minLength":1,"maxLength":4096});
                    required.push(key);
                }
                list.push(json!({"name":format!("vacuus_{name}"),"description":description,
                   "inputSchema":{"type":"object","properties":properties,"required":required,"additionalProperties":false}}));
            }
        }
        json!({"tools":list})
    }

    fn preview(&mut self, args: &Value) -> Result<Value> {
        let root = self.root.as_ref().context("preview root not configured")?;
        let path = |key: &str, suffix: &str| -> Result<PathBuf> {
            let path = root
                .join(args[key].as_str().context("missing path")?)
                .canonicalize()?;
            ensure!(
                path.starts_with(root)
                    && path.is_file()
                    && path.extension().is_some_and(|s| s == suffix),
                "invalid {suffix} file"
            );
            Ok(path)
        };
        let mut opts = Preview::try_parse_from(["preview", "input.rml", "--out", "preview.png"])?;
        opts.document = path("document", "rml")?;
        opts.root = Some(root.clone());
        opts.out = self.scratch.path().join("preview.png");
        if let Some(v) = args.get("size") {
            opts.size = size(v.as_str().context("invalid size")?)?;
        }
        if let Some(v) = args.get("frame") {
            opts.frame = v.as_u64().filter(|n| *n <= 3600).context("invalid frame")? as u32;
        }
        if args.get("scenario").is_some() {
            opts.scenario = Some(path("scenario", "json")?)
        }
        let mut capture = Capture::new(opts)?;
        let mut report = capture.render(Some(&mut self.worker))?;
        let image = report["image"].is_string();
        report.as_object_mut().unwrap().remove("report");
        report.as_object_mut().unwrap().remove("image");
        let mut blocks = vec![text_block(&report)];
        if image {
            blocks.push(png(&capture.output)?);
        }
        Ok(json!({"content":blocks,"isError":report["ok"]!=true}))
    }

    fn call(&mut self, params: &Value) -> Result<Value> {
        let op = params["name"]
            .as_str()
            .and_then(|n| n.strip_prefix("vacuus_"))
            .context("unknown tool")?;
        let args = params
            .get("arguments")
            .cloned()
            .unwrap_or_else(|| json!({}));
        let descriptors = self.tools();
        let schema = &descriptors["tools"]
            .as_array()
            .unwrap()
            .iter()
            .find(|t| t["name"] == params["name"])
            .context("unknown tool")?["inputSchema"];
        for key in args.as_object().context("invalid arguments")?.keys() {
            ensure!(
                schema["properties"].get(key).is_some(),
                "unknown argument {key}"
            );
        }
        if op == "preview" {
            return self.preview(&args);
        }
        let mut action = json!({"op":op});
        if let Some(state) = args.get("state") {
            action["state"] = json!(state.as_bool().context("state must be boolean")?);
        }
        if let Some(v) = args.get("view") {
            let id = v
                .as_u64()
                .filter(|x| (1..=u32::MAX as u64).contains(x))
                .context("invalid view")?;
            action["view"] = json!(id);
        }
        if let Some(k) = argument(op) {
            let arg = args[k]
                .as_str()
                .filter(|s| !s.is_empty() && s.len() <= 4096 && !s.contains('\0'))
                .context("invalid argument")?;
            action["arg"] = json!(arg);
        }
        if op == "drag" {
            for key in ["from", "to"] {
                let id = args[key]
                    .as_str()
                    .filter(|s| !s.is_empty() && s.len() <= 4096 && !s.contains('\0'))
                    .context("invalid drag target")?;
                action["arg"][key] = json!(id);
            }
        }
        self.send(&action)
    }

    fn send(&self, action: &Value) -> Result<Value> {
        let dir = self.game.as_ref().context("game not configured")?;
        let (reply, image) = exchange(dir, action)?;
        let mut blocks = vec![text_block(&reply)];
        blocks.extend(image);
        Ok(json!({"content":blocks,"isError":reply["ok"]!=true}))
    }

    fn rpc(&mut self, request: Result<Value>) -> Option<Value> {
        let error = |id: &Value, code: i32, message: &str| {
            Some(json!({"jsonrpc":"2.0","id":id,"error":{"code":code,"message":message}}))
        };
        let Ok(r) = request else {
            return error(&Value::Null, -32700, "Parse error");
        };
        let id = &r["id"];
        if r["jsonrpc"] != "2.0" || !r["method"].is_string() {
            return error(id, -32600, "Invalid request");
        }
        r.get("id")?;
        let params = &r["params"];
        let result = match r["method"].as_str()? {
            "initialize" => {
                let version = params["protocolVersion"]
                    .as_str()
                    .filter(|v| matches!(*v, "2024-11-05" | "2025-03-26" | "2025-06-18"))
                    .unwrap_or("2025-11-25");
                json!({"protocolVersion":version,"capabilities":{"tools":{}},"serverInfo":{"name":"vacuus","version":env!("CARGO_PKG_VERSION")}})
            }
            "ping" => json!({}),
            "tools/list" => self.tools(),
            "tools/call" => self.call(params).unwrap_or_else(
                |e| json!({"isError":true,"content":[{"type":"text","text":format!("{e:#}")}]}),
            ),
            _ => return error(id, -32601, "Method not found"),
        };
        Some(json!({"jsonrpc":"2.0","id":id,"result":result}))
    }
}

fn argument(op: &str) -> Option<&'static str> {
    match op {
        "styles" | "click" | "hover" | "focus" => Some("id"),
        "key" | "text" | "device" => Some("value"),
        _ => None,
    }
}

impl Mcp {
    pub fn run(self) -> Result<bool> {
        let game = if let (Some(p), Some(s)) = (self.project, self.session) {
            Some(directory(&p, &s)?)
        } else {
            None
        };
        let root = self.root.map(|p| p.canonicalize()).transpose()?;
        ensure!(
            root.is_some() || game.is_some(),
            "provide --root or --project with --session"
        );
        let mut server = Server {
            game,
            root,
            worker: None,
            scratch: tempfile::tempdir()?,
        };
        server::read_lines(|r| server.rpc(r))
    }
}

pub(super) fn directory(project: &Path, session: &str) -> Result<PathBuf> {
    let path = project.canonicalize()?;
    ensure!(
        path.is_file() && path.extension().is_some_and(|v| v == "uproject"),
        "expected .uproject"
    );
    Ok(path
        .parent()
        .unwrap()
        .join("Saved/VaCuus/Agent")
        .join(session))
}

pub(super) fn query(dir: &Path, action: &Value) -> Result<Value> {
    let (reply, _) = exchange(dir, action)?;
    ensure!(
        reply["ok"] == true,
        "{}",
        reply["error"].as_str().unwrap_or("game rejected request")
    );
    Ok(reply)
}

fn exchange(dir: &Path, action: &Value) -> Result<(Value, Option<Value>)> {
    ensure!(
        dir.is_dir(),
        "start the development game with -VaCuusAgent matching --session"
    );
    let mut tmp = tempfile::Builder::new().rand_bytes(24).tempfile_in(dir)?;
    let id: String = tmp
        .path()
        .file_name()
        .unwrap()
        .to_string_lossy()
        .bytes()
        .rev()
        .take(16)
        .map(|b| format!("{b:02x}"))
        .collect();
    let file = |ext: &str| dir.join(format!("{id}.{ext}"));
    let response = file("response");
    let capture = file("png");
    serde_json::to_writer(&mut tmp, action)?;
    let request = tmp.into_temp_path();
    let request_path = file("request");
    request.persist_noclobber(&request_path)?;
    let result = (|| -> Result<(Value, Option<Value>)> {
        let start = Instant::now();
        while !response.is_file() {
            ensure!(start.elapsed() < Duration::from_secs(12), "game timed out");
            std::thread::sleep(Duration::from_millis(15));
        }
        ensure!(
            response.metadata()?.len() <= 16 << 20,
            "response exceeds 16 MiB"
        );
        let reply: Value = serde_json::from_slice(&fs::read(&response)?)?;
        let mut image = None;
        if action["op"] == "screenshot" && reply["ok"] == true {
            image = Some(png(&capture)?);
        }
        Ok((reply, image))
    })();
    for path in [request_path, response, capture] {
        let _ = fs::remove_file(path);
    }
    result
}
