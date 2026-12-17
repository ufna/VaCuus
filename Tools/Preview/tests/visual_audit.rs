// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

fn plugin() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..")
}

fn audit(root: &Path, input: &str, out: &str, flags: &[&str], code: i32) -> Value {
    let exe = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            plugin()
                .join("Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    let output = Command::new(exe.canonicalize().unwrap())
        .current_dir(root)
        .env(
            "VACUUS_DEVUI",
            plugin().join("Content/DevUI").canonicalize().unwrap(),
        )
        .args(["audit", input, "--out", out])
        .args(flags)
        .output()
        .unwrap();
    let result: Value = serde_json::from_slice(&output.stdout).unwrap_or_else(|_| {
        panic!(
            "{} {}",
            String::from_utf8_lossy(&output.stdout),
            String::from_utf8_lossy(&output.stderr)
        )
    });
    assert_eq!(output.status.code(), Some(code), "{result}");
    if code < 2 {
        let file = fs::read(root.join(out).join("audit.json")).unwrap();
        assert_eq!(result, serde_json::from_slice::<Value>(&file).unwrap());
    }
    result
}

fn findings(result: &Value) -> &[Value] {
    result["cases"][0]["findings"]
        .as_array()
        .unwrap_or_else(|| panic!("{result}"))
}

#[test]
fn actual_gear_column_regression_points_from_pixels_to_tsx() {
    // Change only a throwaway copy of the real bundle. Its dependencies resolve
    // through the shared DevUI fallback used by the installed command.
    let tmp = tempfile::tempdir().unwrap();
    let root = tmp.path();
    let dir = root.join("DevUI/SummitOps");
    fs::create_dir_all(&dir).unwrap();
    let source = plugin().join("Content/DevUI/SummitOps");
    fs::copy(source.join("ops.rml"), dir.join("ops.rml")).unwrap();
    let js = fs::read_to_string(source.join("ops.js")).unwrap();
    let marker = "function cargoAt(index) {";
    assert!(
        js.contains(marker),
        "fixture must mutate the actual cargo index"
    );
    fs::write(
        dir.join("ops.js"),
        js.replacen(marker, &format!("{marker} index %= cargoColumns;"), 1),
    )
    .unwrap();
    let app = "DevUI/SummitOps/ops.rml";
    let args = [
        "--size", "1600x900", "--frame", "22", "--click", "tab-pack", "--expect", "stock-23",
        "--strict",
    ];
    let broken = audit(root, app, "broken", &args, 1);
    let list = findings(&broken);
    assert_eq!(list.len(), 6);
    let first = &list[0];
    assert!(list.iter().all(|f| f["code"] == "repeated-icon-column"));
    assert_eq!(
        first["ids"],
        json!(["stock-0", "stock-6", "stock-12", "stock-18"])
    );
    assert!(Path::new(first["crop"]["image"].as_str().unwrap()).is_file());
    assert!(first["crop"]["bounds"][3].as_u64().unwrap() > 360);
    let loc = &first["elements"][0]["location"];
    assert!(loc["tsx"]["source"].as_str().unwrap().ends_with("ops.tsx"));
    assert_eq!(loc["tsx"]["inferred"], true);
    assert!(loc["tsx"]["line"].as_u64().unwrap() > 0);
    assert!(
        loc["styles"]
            .as_array()
            .unwrap()
            .iter()
            .any(|d| d["selector"] == ".gear-icon"
                && d["source"].as_str().unwrap().ends_with("ops.rcss")
                && d["line"].as_u64().unwrap() > 0)
    );
    let mut allowed = args.to_vec();
    allowed.extend(["--allow-repeat", "stock"]);
    audit(root, app, "intentional", &allowed, 0);
    fs::write(dir.join("ops.js"), js).unwrap();
    let fixed = audit(root, app, "restored", &args, 0);
    assert!(findings(&fixed).is_empty());
    assert_eq!(
        fixed["cases"][0]["imagesChecked"],
        broken["cases"][0]["imagesChecked"]
    );
    assert_ne!(
        fs::read(root.join("broken/screen.png")).unwrap(),
        fs::read(root.join("restored/screen.png")).unwrap()
    );
}

const TILE: &str = r##"<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32"><circle cx="16" cy="16" r="13" fill="#fd2"/></svg>"##;

#[test]
fn ink_is_measured_independently_of_a_backdrop_and_overscan() {
    let tmp = tempfile::tempdir().unwrap();
    let root = tmp.path();
    fs::write(root.join("tile.svg"), TILE).unwrap();
    fs::write(root.join("contrast.svg"), TILE.replace("#fd2", "#218")).unwrap();
    fs::write(
        root.join("blank.svg"),
        TILE.replace("<circle", "<circle opacity=\"0\""),
    )
    .unwrap();
    let rml = r#"<rml><head><style>body{width:100%;height:100%;background:#bec;}
        svg{display:block;width:32px;height:32px;}
        #crop {position:absolute; top:20px; left:14px; width:15px;height:32px;overflow:hidden;}
        #zero{position:absolute;left:48px;top:14px;width:0px;}
        #blank{position:absolute;left:90px;top:14px;}
        #back{position:absolute;left:70px;top:0;width:80px;height:80px;}
        #scroll{position:absolute;left:154px;width:62px;height:32px;overflow:auto;}
        </style></head>
        <body><svg id="back" src="tile.svg"/><div id="crop"><svg id="cut" src="tile.svg"/></div>
        <svg id="zero" src="tile.svg"/><svg id="blank" src="blank.svg"/>
        <div id="scroll"><svg src="tile.svg"/><svg id="overscan" src="tile.svg"/></div></body></rml>"#;
    fs::write(root.join("case.rml"), rml).unwrap();
    let flags = ["--size", "240x90"];
    let result = audit(root, "case.rml", "bad", &flags, 1);
    let list = findings(&result);
    for (id, code) in [
        ("zero", "empty-image"),
        ("blank", "empty-image"),
        ("cut", "clipped-image"),
    ] {
        assert!(
            list.iter().any(|f| f["code"] == code && f["ids"][0] == id),
            "{list:?}"
        );
    }
    assert!(list.iter().all(|f| f["ids"][0] != "overscan"));
    fs::write(
        root.join("case.rml"),
        rml.replace("width:0px", "width:32px")
            .replace("width:15px", "width:32px")
            .replace("blank.svg", "contrast.svg"),
    )
    .unwrap();
    let fixed = audit(root, "case.rml", "fixed", &flags, 0);
    assert!(findings(&fixed).is_empty());
}

#[test]
fn out_and_back_is_replayed_at_the_offending_tick_in_a_matrix() {
    let tmp = tempfile::tempdir().unwrap();
    let root = tmp.path();
    let rml = r#"<rml><head><style>#score {position:absolute;width:30px;height:20px;left:8px;top:8px;background:#fd2;}</style>
        <script>setTimeout(()=>{document.getElementById('score').style.width='52px'},12);
        setTimeout(()=>{document.getElementById('score').style.width='30px'},28)</script></head>
        <body><div id="score"/></body></rml>"#;
    fs::write(root.join("case.rml"), rml).unwrap();
    fs::write(
        root.join("steps.json"),
        r#"[{"wait":6},{"expect":{"id":"score","visible":true}}]"#,
    )
    .unwrap();
    fs::write(root.join("matrix.json"),json!({"sizes":["160x90","320x180"],"screens":[{"name":"hud","document":"case.rml","scenario":"steps.json"}]}).to_string()).unwrap();
    let result = audit(root, "matrix.json", "bad", &[], 1);
    assert_eq!(result["failed"], 2);
    let f = &findings(&result)[0];
    assert_eq!(f["code"], "transient-shift");
    assert_eq!(f["screenshotTick"], 1);
    assert_eq!(f["tick"], 1);
    assert_eq!(f["elements"][0]["bounds"][2], 52.);
    assert_ne!(
        fs::read(f["screenshot"].as_str().unwrap()).unwrap(),
        fs::read(result["cases"][0]["image"].as_str().unwrap()).unwrap()
    );
    audit(root, "matrix.json", "after", &["--motion-from", "2"], 0);
    let blink = rml
        .replace("style.width='52px'", "style.display='none'")
        .replace("style.width='30px'", "style.display='block'");
    fs::write(root.join("case.rml"), blink).unwrap();
    let hidden = audit(
        root,
        "case.rml",
        "blink",
        &["--size", "160x90", "--frame", "4"],
        1,
    );
    assert_eq!(findings(&hidden)[0]["code"], "transient-hidden");
    assert_eq!(findings(&hidden)[0]["screenshotTick"], 1);
    audit(
        root,
        "case.rml",
        "exempt",
        &["--size", "160x90", "--frame", "4", "--ignore", "score"],
        0,
    );
    fs::write(root.join("case.rml"), rml.replace("52px", "30px")).unwrap();
    audit(root, "matrix.json", "fixed", &[], 0);
    let occupied = audit(root, "matrix.json", "fixed", &[], 2);
    assert!(occupied["error"].as_str().unwrap().contains("empty"));
}

#[test]
fn repeated_icon_marks_distinct_labels_but_respects_intent() {
    let tmp = tempfile::tempdir().unwrap();
    let root = tmp.path();
    fs::write(root.join("tile.svg"), TILE).unwrap();
    let rml = r#"<rml><head><style>div{display:flex;}svg{width:32px;height:32px;}</style></head><body>
    <div id="status"><svg id="a" aria-label="Oil" src="tile.svg"/><svg id="b" aria-label="Gas" src="tile.svg"/>
    <svg id="c" aria-label="Water" src="tile.svg"/></div></body></rml>"#;
    fs::write(root.join("view.rml"), rml).unwrap();
    let args = ["--size", "160x90"];
    let result = audit(root, "view.rml", "duplicates", &args, 1);
    assert_eq!(findings(&result)[0]["code"], "repeated-icon");
    fs::write(
        root.join("view.rml"),
        rml.replace(
            "id=\"status\"",
            "id=\"status\" data-audit-allow-repeat=\"true\"",
        ),
    )
    .unwrap();
    audit(root, "view.rml", "intentional", &args, 0);

    // Copying a file to another name should not evade the pixel test.
    let aliases = rml
        .replace("Gas\" src=\"tile", "Gas\" src=\"gas")
        .replace("Water\" src=\"tile", "Water\" src=\"water");
    assert!(aliases.contains("gas.svg") && aliases.contains("water.svg"));
    fs::write(root.join("view.rml"), aliases).unwrap();
    fs::write(root.join("gas.svg"), TILE).unwrap();
    fs::write(root.join("water.svg"), TILE).unwrap();
    audit(root, "view.rml", "copies", &args, 1);
    fs::write(root.join("gas.svg"), TILE.replace("#fd2", "#ef6374")).unwrap();
    fs::write(root.join("water.svg"), TILE.replace("#fd2", "#4188fe")).unwrap();
    audit(root, "view.rml", "tints", &args, 0);
}
