// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::io::Write;
use std::path::Path;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

fn launch(root: &Path, command: &str) -> Command {
    let exe = std::env::var_os("VACUUS_PREVIEW_CLI")
        .unwrap_or_else(|| env!("CARGO_BIN_EXE_vacuus").into());
    let mut child = Command::new(exe);
    child
        .current_dir(root)
        .args([command, "--project", "Demo.uproject", "--session", "lab"]);
    child
}

// Use the same on-disk exchange as a live development process. No game or view required.
fn answer(root: &Path, catalog: Value) -> std::thread::JoinHandle<()> {
    let game = root.join("Saved/VaCuus/Agent/lab");
    fs::create_dir_all(&game).unwrap();
    fs::write(root.join("Demo.uproject"), "{}").unwrap();
    std::thread::spawn(move || {
        let start = Instant::now();
        let request = loop {
            if let Some(path) = fs::read_dir(&game)
                .unwrap()
                .map(|entry| entry.unwrap().path())
                .find(|path| path.extension().is_some_and(|ext| ext == "request"))
            {
                break path;
            }
            assert!(start.elapsed() < Duration::from_secs(8));
            std::thread::sleep(Duration::from_millis(10));
        };
        let action: Value = serde_json::from_slice(&fs::read(&request).unwrap()).unwrap();
        assert_eq!(action, json!({"op":"materials"}));
        let reply = json!({"ok":true, "catalog":catalog});
        let temp = request.with_extension("tmp");
        fs::write(&temp, reply.to_string()).unwrap();
        fs::rename(temp, request.with_extension("response")).unwrap();
    })
}

#[test]
fn export_catalog_preserves_types_and_existing_files() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let catalog = json!({"version":1,"materials":{"orb":{
        "description":"Rare orb", "asset":"/Game/M_Gem.M_Gem","static":false,
        "parameters":{"Power":{"type":"scalar","description":"Brightness","default":0.5},
            "Tint":{"type":"vector","description":"Color","default":[0,1.5,0.2,1]}},
        "preview":{"effect":"plasma","color":"#11AAFF"}
    }}});
    let export = |data: Value| {
        let handler = answer(root, data);
        let output = launch(root, "materials")
            .args(["--out", "materials.json"])
            .output()
            .unwrap();
        handler.join().unwrap();
        output
    };
    let output = export(catalog.clone());
    assert!(output.status.success(), "{output:?}");
    assert_eq!(
        serde_json::from_slice::<Value>(&output.stdout).unwrap(),
        catalog
    );
    assert!(
        !export(json!({"version":1, "materials":{}}))
            .status
            .success()
    );
    let file = fs::read(root.join("materials.json")).unwrap();
    assert_eq!(serde_json::from_slice::<Value>(&file).unwrap(), catalog);
}

#[test]
fn refuses_unknown_catalog_version() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let handler = answer(root, json!({"version":2, "materials":{}}));
    let out = launch(root, "materials")
        .args(["--out", "materials.json"])
        .output()
        .unwrap();
    handler.join().unwrap();
    assert!(!out.status.success());
    assert!(!root.join("materials.json").exists());
}

#[test]
fn mcp_catalog_does_not_require_a_view() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let catalog = json!({"version":1, "materials":{}});
    let handler = answer(root, catalog.clone());
    let mut server = launch(root, "mcp")
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let request = json!({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"vacuus_materials","arguments":{}}});
    writeln!(server.stdin.take().unwrap(), "{request}").unwrap();
    let output = server.wait_with_output().unwrap();
    handler.join().unwrap();
    assert!(output.status.success(), "{output:?}");
    let reply: Value = serde_json::from_slice(&output.stdout).unwrap();
    let body = reply["result"]["content"][0]["text"].as_str().unwrap();
    assert_eq!(
        serde_json::from_str::<Value>(body).unwrap(),
        json!({"ok":true,"catalog":catalog})
    );
}

#[test]
fn export_rejects_files_over_the_preview_limit() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let handler = answer(
        root,
        json!({"version":1, "materials":{"orb":{"description":"x".repeat(4 << 20)}}}),
    );
    let out = launch(root, "materials")
        .args(["--out", "materials.json"])
        .output()
        .unwrap();
    handler.join().unwrap();
    assert!(!out.status.success());
    assert!(!root.join("materials.json").exists());
}
