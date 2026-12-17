// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::io::Write;
use std::path::Path;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

fn executable() -> std::path::PathBuf {
    let path = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(std::path::PathBuf::from)
        .unwrap_or_else(|| {
            Path::new(env!("CARGO_MANIFEST_DIR"))
                .join("../../Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    path.canonicalize().unwrap()
}

fn tool(root: &Path, argv: &[&str], expected: i32) -> Value {
    let out = Command::new(executable())
        .args(argv)
        .current_dir(root)
        .output()
        .unwrap();
    assert_eq!(out.status.code(), Some(expected), "{out:?}");
    serde_json::from_slice(&out.stdout).unwrap()
}

// A game-free transport test also runs on the hosted Windows and Apple workers.
#[test]
fn export_exercise_and_reopen_from_disk() {
    exercise_recording(false);
    exercise_recording(true);
}

fn exercise_recording(state: bool) {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let game = root.join("Saved/VaCuus/Agent/fixture");
    fs::create_dir_all(&game).unwrap();
    fs::write(root.join("Demo.uproject"), "{}").unwrap();
    let docs = root.join("Content/DevUI");
    fs::create_dir_all(&docs).unwrap();
    fs::write(
        docs.join("shop.rml"),
        r#"<rml><head><style>body,div {display:block;width:220px;height:40px;font-family:LatoLatin;}</style></head><body data-model="store"><div id="count">{{Items[0].Amount}}</div></body></rml>"#,
    )
    .unwrap();

    let handler = std::thread::spawn(move || {
        for op in ["record_start", "record_stop", "record_start"] {
            let start = Instant::now();
            let req = loop {
                if let Some(p) = fs::read_dir(&game)
                    .unwrap()
                    .filter_map(Result::ok)
                    .map(|e| e.path())
                    .find(|p| {
                        p.extension().is_some_and(|s| s == "request")
                            && !p.with_extension("response").exists()
                    })
                {
                    let action: Value = serde_json::from_slice(&fs::read(&p).unwrap()).unwrap();
                    if action["op"] == op {
                        if state && op == "record_start" {
                            assert_eq!(action["state"], true);
                        } else {
                            assert!(action.get("state").is_none());
                        }
                        break p;
                    }
                }
                assert!(start.elapsed() < Duration::from_secs(8));
                std::thread::sleep(Duration::from_millis(10));
            };
            let reply = if op == "record_start" {
                json!({"ok":true,"document":"shop.rml","width":400,"height":120,"view":7,"dpi":1.0,
                    "models":{"store":{"Items":[{"Amount":27}],"Empty":false}}})
            } else {
                json!({"ok":true,"skipped":0,"scenario":[{"wait":4},{"expect":{"id":"count","text":"27"}}]})
            };
            let tmp = req.with_extension("temp");
            fs::write(&tmp, reply.to_string()).unwrap();
            fs::rename(tmp, req.with_extension("response")).unwrap();
        }
    });
    let args = |action| {
        [
            "record",
            action,
            "--project",
            "Demo.uproject",
            "--session",
            "fixture",
            "--out",
            "shop",
        ]
    };
    let mut start = args("start").to_vec();
    if state {
        start.push("--state");
    }
    let started = tool(root, &start, 0);
    assert_eq!(started["view"], 7);
    assert_eq!(started["state"], state);
    let mut bad = args("stop").to_vec();
    bad.push("--state");
    tool(root, &bad, 2);
    tool(root, &args("start"), 2);
    assert_eq!(tool(root, &args("stop"), 0)["ticks"], 4);
    let mut mcp = Command::new(executable())
        .args(["mcp", "--project", "Demo.uproject", "--session", "fixture"])
        .current_dir(root)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let mut input = mcp.stdin.take().unwrap();
    let mut options = json!({"view":7});
    if state {
        options["state"] = json!(true);
    }
    for request in [
        json!({"id":1,"jsonrpc":"2.0","method":"tools/list"}),
        json!({"id":2,"jsonrpc":"2.0","method":"tools/call","params":{"name":"vacuus_record_start","arguments":{"state":"true"}}}),
        json!({"id":3,"jsonrpc":"2.0","method":"tools/call","params":{"name":"vacuus_record_start","arguments":options}}),
    ] {
        writeln!(input, "{request}").unwrap();
    }
    drop(input);
    let response = mcp.wait_with_output().unwrap();
    assert!(response.status.success());
    let replies = String::from_utf8(response.stdout)
        .unwrap()
        .lines()
        .map(|line| serde_json::from_str::<Value>(line).unwrap())
        .collect::<Vec<_>>();
    let tools = replies[0]["result"]["tools"].as_array().unwrap();
    assert_eq!(
        tools
            .iter()
            .filter(|x| x["inputSchema"]["properties"]["state"].is_object())
            .count(),
        1
    );
    assert_eq!(replies[1]["result"]["isError"], true);
    assert_eq!(replies[2]["result"]["isError"], false);
    handler.join().unwrap();
    let replay = [
        "preview",
        "shop",
        "--root",
        "Content/DevUI",
        "--out",
        "view.png",
    ];
    assert_eq!(tool(root, &replay, 0)["ok"], true);
    let data: Value =
        serde_json::from_slice(&fs::read(root.join("shop/data.json")).unwrap()).unwrap();
    assert_eq!(data["store"]["Empty"], false);
    assert_eq!(data["store"]["Items"][0]["Amount"], 27);
    fs::write(
        root.join("shop/data.json"),
        r#"{"store":{"Items":[{"Amount":26}]}}"#,
    )
    .unwrap();
    assert_eq!(tool(root, &replay, 1)["ok"], false);
}
