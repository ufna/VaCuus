// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::io::{BufRead, BufReader};
use std::path::PathBuf;
use std::process::{Child, Command, Stdio};
use std::sync::mpsc;
use std::time::Duration;
use tempfile::TempDir;

struct Scene(TempDir);

impl Scene {
    fn new(source: &str) -> Self {
        let scene = Self(tempfile::tempdir().unwrap());
        scene.write("scene.rml", source);
        scene
    }

    fn write(&self, name: &str, data: &str) {
        fs::write(self.0.path().join(name), data).unwrap();
    }

    fn preview(&self) -> Command {
        // The native renderer is resolved relative to the installed CLI, not Cargo's test binary.
        let exe = std::env::var_os("VACUUS_PREVIEW_CLI")
            .map(PathBuf::from)
            .unwrap_or_else(|| {
                PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                    .join("../../Intermediate/Preview")
                    .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
            });
        let mut cmd = Command::new(
            exe.canonicalize()
                .expect("Build Tools/Preview with CMake first"),
        );
        cmd.current_dir(self.0.path()).arg("preview");
        cmd
    }

    fn command(&self, out: &str) -> Command {
        let mut cmd = self.preview();
        cmd.args(["scene.rml", "--size", "330x100", "--out", out]);
        cmd
    }

    fn run(&self, out: &str, args: &[&str], code: i32) -> Value {
        let result = self.command(out).args(args).output().unwrap();
        assert_eq!(result.status.code(), Some(code), "{result:?}");
        let record: Value = serde_json::from_slice(&result.stdout)
            .unwrap_or_else(|e| panic!("Unexpected CLI output {e} {result:?}"));
        assert_eq!(record["ok"], code == 0, "{record}");
        record
    }

    fn details(&self) -> Value {
        serde_json::from_slice(&fs::read(self.0.path().join("view.json")).unwrap()).unwrap()
    }

    fn element(&self, id: &str) -> Value {
        let details = self.details();
        details["elements"]
            .as_array()
            .unwrap()
            .iter()
            .find(|e| e["id"] == id)
            .unwrap_or_else(|| panic!("Missing {id} in {details}"))
            .clone()
    }
}

#[test]
fn nested_model_resolves_into_text_and_grid_geometry() {
    let scene = Scene::new(
        r#"<rml><head><style>
body { display: grid; width: calc(100% - 10dp); grid-template-columns: 50px 1fr 2fr;
       grid-auto-rows: 40px; gap: 5px 10px; font-family: LatoLatin; font-size: 15px; }
div { display: block; background-color: #884422; }
#bar { height: 12px; }
</style></head>
<body data-model="hud">
<div id="bar" data-style-width="stats.width"/><div id="score">{{stats.name}}</div><div id="final"/>
</body></rml>"#,
    );
    scene.write(
        "model.json",
        r#"{"hud":{"stats":{"width":"30px","name":"North"}}}"#,
    );
    let status = scene.run(
        "view.png",
        &[
            "--data",
            "model.json",
            "--dpi",
            "2",
            "--strict",
            "--expect",
            "score",
            "--expect",
            "final",
        ],
        0,
    );
    let details = scene.details();
    assert_eq!(status["size"], json!([330, 100]));
    assert_eq!(
        status["elementCount"],
        details["elements"].as_array().unwrap().len()
    );
    assert_eq!(scene.element("bar")["width"], 30.);
    assert_eq!(scene.element("score")["width"], 80.);
    assert_eq!(scene.element("final")["width"], 160.);
    assert_eq!(scene.element("final")["x"], 150.);
    assert!(
        details["elements"]
            .as_array()
            .unwrap()
            .iter()
            .any(|e| e["text"] == "North")
    );
}

#[test]
fn warnings_are_fatal_only_in_strict_mode() {
    let scene =
        Scene::new("<rml><head><style>body { invalid-property: 1; }</style></head><body/></rml>");
    let loose = scene.run("view.png", &[], 0);
    let strict = scene.run("view.png", &["--strict"], 1);
    assert_eq!(loose["errors"], 0.);
    assert!(loose["warnings"].as_f64().unwrap() > 0.);
    assert_eq!(loose["diagnostics"], strict["diagnostics"]);
    assert_eq!(scene.details()["ok"], false);
}

#[test]
fn visible_ids_and_accessible_controls_are_checked_separately() {
    let scene = Scene::new(
        r#"<rml><head><style>div { display: block; width: 20px; height: 20px; }</style></head>
<body><div id="control" role="button"/><div id="hidden" style="display: none;" role="button"/></body></rml>"#,
    );
    scene.run("view.png", &["--expect", "control"], 0);
    let hidden = scene.run("view.png", &["--expect", "hidden"], 1);
    assert_eq!(hidden["issues"][0]["code"], "missing-visible-element");
    let a11y = scene.run("view.png", &["--a11y"], 1);
    let issues = a11y["issues"].as_array().unwrap();
    assert!(issues.iter().all(|i| i["id"] == "control"));
    assert!(issues.iter().any(|i| i["code"] == "control-without-name"));
    assert!(issues.iter().any(|i| i["code"] == "keyboard-unreachable"));

    scene.write(
        "scene.rml",
        r#"<rml><body><div id="x"/><div id="x"/></body></rml>"#,
    );
    let duplicate = scene.run("view.png", &[], 1);
    assert_eq!(duplicate["issues"][0]["code"], "duplicate-id");
}

#[test]
fn click_dispatches_to_script_and_focus_reaches_the_report() {
    let scene = Scene::new(
        r#"<rml><head><style>
div { display: block; width: 20px; height: 20px; background-color: #ffaa22; tab-index: auto; }
</style><script>
document.getElementById("trigger").addEventListener("click", () => {
    document.getElementById("trigger").style.width = "70px";
});
</script></head><body><div id="trigger" role="button" aria-label="Save"/></body></rml>"#,
    );
    scene.run("view.png", &["--strict", "--a11y"], 0);
    assert_eq!(scene.element("trigger")["width"], 20.);
    scene.run(
        "view.png",
        &[
            "--click", "trigger", "--focus", "trigger", "--a11y", "--strict",
        ],
        0,
    );
    let button = scene.element("trigger");
    assert_eq!(button["width"], 70.);
    assert_eq!(button["focused"], true);
    let failed = scene.run("view.png", &["--click", "missing"], 1);
    assert!(failed["image"].is_null());
    assert!(failed["errors"].as_f64().unwrap() > 0.);
}

#[test]
fn baseline_counts_changed_pixels_and_enforces_both_thresholds() {
    let document = "<rml><head><style>body { display: block; width: 10px; height: 10px; background-color: #ffffff; }</style></head><body/></rml>";
    let scene = Scene::new(document);
    scene.run("original.png", &[], 0);
    let same = scene.run("view.png", &["--baseline", "original.png"], 0);
    assert_eq!(same["changedPixels"], 0);
    scene.write("scene.rml", &document.replace("#ffffff", "#00ffff"));
    let changed = scene.run("view.png", &["--baseline", "original.png"], 1);
    assert_eq!(changed["changedPixels"], 100);
    scene.run(
        "view.png",
        &["--baseline", "original.png", "--max-changed", "100"],
        0,
    );
    let ignored = scene.run(
        "view.png",
        &["--baseline", "original.png", "--tolerance", "255"],
        0,
    );
    assert_eq!(ignored["changedPixels"], 0);
}

#[test]
fn an_output_cannot_replace_the_model_or_baseline() {
    let scene = Scene::new("<rml><body/></rml>");
    scene.write("view.json", "{}");
    scene.run("view.png", &["--data", "view.json"], 2);
    assert_eq!(scene.details(), json!({}));
    scene.run("original.png", &[], 0);
    let path = scene.0.path().join("original.png");
    let before = fs::read(&path).unwrap();
    scene.run("original.png", &["--baseline", "original.png"], 2);
    assert_eq!(before, fs::read(path).unwrap());
}

// Kill the watch process on assertion failures too. A blocked stdout reader must never stall CTest.
struct Watch(Child);
impl Drop for Watch {
    fn drop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}

#[test]
fn watch_recovers_after_invalid_model_and_tracks_linked_styles() {
    let scene = Scene::new(
        r#"<rml><head><link type="text/rcss" href="cards.rcss"/></head>
<body data-model="hud"><div id="bar" data-style-width="width"/></body></rml>"#,
    );
    scene.write("cards.rcss", "div { display: block; height: 20px; }");
    scene.write("model.json", r#"{"hud":{"width":"30px"}}"#);
    let mut watch = Watch(
        scene
            .command("view.png")
            .args(["--watch", "--data", "model.json", "--strict"])
            .stdout(Stdio::piped())
            .spawn()
            .unwrap(),
    );
    let stream = watch.0.stdout.take().unwrap();
    let (writer, reader) = mpsc::channel();
    std::thread::spawn(move || {
        for line in BufReader::new(stream).lines().map_while(Result::ok) {
            if writer.send(line).is_err() {
                break;
            }
        }
    });
    let next = || {
        let line = reader
            .recv_timeout(Duration::from_secs(10))
            .expect("No watch result");
        serde_json::from_str::<Value>(&line).unwrap()
    };
    assert_eq!(next()["ok"], true);
    assert_eq!(scene.element("bar")["width"], 30.);
    scene.write("model.json", "{");
    assert_eq!(next()["ok"], false);
    assert_eq!(scene.details()["ok"], false);
    scene.write("model.json", r#"{"hud":{"width":"125px"}}"#);
    assert_eq!(next()["ok"], true);
    assert_eq!(scene.element("bar")["width"], 125.);
    scene.write(
        "cards.rcss",
        "div { display: block; height: 42px; background-color: #00ffff; }",
    );
    assert_eq!(next()["ok"], true);
    assert_eq!(scene.element("bar")["height"], 42.);
}

#[test]
fn labels_require_visible_text_and_expected_boxes_intersect_the_viewport() {
    let scene = Scene::new(
        r#"<rml><head><style>body,div { display:block; font-family:LatoLatin; }
button { display:block; width:24px; height:18px; tab-index:auto; }
</style></head><body>
<div id="caption">Continue</div>
<button id="go" aria-labelledby="caption"/>
<div id="outside" style="position:absolute; left:340px; width:24px; height:12px;"/>
<input type="hidden"/>
</body></rml>"#,
    );
    scene.run("view.png", &["--a11y", "--expect", "go"], 0);
    let far = scene.run("view.png", &["--expect", "outside"], 1);
    assert_eq!(far["issues"][0]["code"], "missing-visible-element");
    let source = fs::read_to_string(scene.0.path().join("scene.rml")).unwrap();
    scene.write("scene.rml", &source.replace("Continue", " "));
    let blank = scene.run("view.png", &["--a11y"], 1);
    assert_eq!(blank["issues"][0]["code"], "control-without-name");
}

#[test]
fn northbound_climb_keeps_altitude_columns_in_place() {
    let scene = Scene::new("");
    let file = PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("../../Content/DevUI/Northbound/northbound.rml");
    let capture = |frame: &str, expected: &str| {
        let output = scene
            .preview()
            .arg(&file)
            .args(["--click", "equip", "--frame", frame, "--size", "1600x900"])
            .args([
                "--expect",
                "elevation",
                "--strict",
                "--a11y",
                "--out",
                "view.png",
            ])
            .output()
            .unwrap();
        assert!(output.status.success(), "{output:?}");
        let report = scene.details();
        let elements = report["elements"].as_array().unwrap();
        let mut text = String::new();
        let mut columns = Vec::new();
        for (index, el) in elements.iter().enumerate() {
            if !el["id"]
                .as_str()
                .is_some_and(|id| id.starts_with("elevation-"))
            {
                continue;
            }
            let glyph = elements
                .iter()
                .find(|child| child["parent"] == index as f64 && child["tag"] == "#text")
                .unwrap();
            text.push_str(glyph["text"].as_str().unwrap());
            columns.push((el["x"].clone(), el["width"].clone()));
        }
        assert_eq!(text, expected);
        assert_eq!(columns.len(), 5);
        columns
    };

    // The full label used to be 8 px wider at 2485 m than at 2637 m.
    assert_eq!(capture("95", "2485M"), capture("141", "2637M"));
}

// Hosted Apple GL rounded RGB differently on 17 pixels across input paths
// (Actions 49759466396) and on two pixels across identical replays (49765368169).
// Compare the entire element tree and alpha exactly, even on this backend.
fn field_kit_matches(path: &std::path::Path, capture: &str, max_rounding: usize) -> bool {
    let report = |name: &str| -> Value {
        serde_json::from_slice(&fs::read(path.join(name)).unwrap()).unwrap()
    };
    let click = report("selected.json");
    let actual = report(&format!("{capture}.json"));
    if click["elements"] != actual["elements"] || !click["elements"].is_array() {
        return false;
    }
    let pixels = |name: &str| {
        let file = BufReader::new(fs::File::open(path.join(name)).unwrap());
        let mut reader = png::Decoder::new(file).read_info().unwrap();
        let mut rgba = vec![0; reader.output_buffer_size().unwrap()];
        let frame = reader.next_frame(&mut rgba).unwrap();
        assert_eq!(frame.color_type, png::ColorType::Rgba);
        assert_eq!(frame.bit_depth, png::BitDepth::Eight);
        assert_eq!((frame.width, frame.height), (1280, 720));
        rgba
    };
    let a = pixels("selected.png");
    let b = pixels(&format!("{capture}.png"));
    let mut count = 0;
    for (a, b) in a.as_chunks::<4>().0.iter().zip(b.as_chunks::<4>().0) {
        if a != b {
            count += 1;
            if count > max_rounding
                || a[3] != b[3]
                || a.iter().zip(b).any(|(&u, &v)| u.abs_diff(v) > 1)
            {
                return false;
            }
        }
    }
    actual["changedPixels"] == count
}

#[test]
fn field_kit_selection_matches_a_model_fixture() {
    let scene = Scene::new("");
    let file =
        PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../Content/DevUI/FieldKit/kit.rml");
    scene.write("state.json", r#"{"kit":{"Selected":"cell"}}"#);
    let save_evidence = || {
        if let Some(path) = std::env::var_os("VACUUS_TEST_ARTIFACTS") {
            let path = PathBuf::from(path).join("field-kit");
            fs::create_dir_all(&path).unwrap();
            for entry in fs::read_dir(scene.0.path()).unwrap().flatten() {
                fs::copy(entry.path(), path.join(entry.file_name())).unwrap();
            }
        }
    };
    let render = |args: &[&str], code| {
        let output = scene
            .preview()
            .arg(&file)
            .args(["--a11y", "--strict", "--expect", "pack", "--focus", "pack"])
            .args(args)
            .output()
            .unwrap();
        if output.status.code() != Some(code) {
            save_evidence();
        }
        assert_eq!(output.status.code(), Some(code), "{output:?}");
        serde_json::from_slice::<Value>(&output.stdout).unwrap()
    };
    render(&["--click", "gear-cell", "--out", "selected.png"], 0);
    let max_rounding = if cfg!(target_os = "macos") { 17 } else { 0 };
    for (option, value, capture) in [
        ("--click", "gear-cell", "repeat"),
        ("--data", "state.json", "model"),
    ] {
        let status = render(
            &[
                option,
                value,
                "--baseline",
                "selected.png",
                "--max-changed",
                &max_rounding.to_string(),
                "--out",
                &format!("{capture}.png"),
            ],
            0,
        );
        if !field_kit_matches(scene.0.path(), capture, max_rounding) {
            save_evidence();
            panic!("Unexpected Field Kit difference in {capture}: {status}");
        }
    }
    let wrong = render(&["--baseline", "selected.png", "--out", "initial.png"], 1);
    assert!(wrong["changedPixels"].as_u64().unwrap() > 5_000);
}

#[test]
fn visibility_projects_the_parent_transform() {
    let scene = Scene::new(
        r#"<rml><head><style>div { display:block; position:absolute; width:60px; height:40px; }
        #stage { transform-origin:0% 0%; transform:scale(.5); }</style></head>
        <body><div id="stage"><div id="tile" style="left:400px;"/></div></body></rml>"#,
    );
    scene.run("view.png", &["--expect", "tile"], 0);
}

#[test]
fn video_has_one_frame_per_two_ticks_including_tick_zero() {
    if Command::new("ffprobe").arg("-version").output().is_err()
        || Command::new("ffmpeg").arg("-version").output().is_err()
    {
        return;
    }
    let scene = Scene::new("<rml><body/></rml>");
    let record = scene.run("view.png", &["--video", "--frame", "6"], 0);
    let probe = Command::new("ffprobe")
        .args([
            "-v",
            "error",
            "-select_streams",
            "v:0",
            "-show_entries",
            "stream=width,height,nb_frames,r_frame_rate",
            "-of",
            "json",
        ])
        .arg(record["video"].as_str().unwrap())
        .output()
        .unwrap();
    let stream = &serde_json::from_slice::<Value>(&probe.stdout).unwrap()["streams"][0];
    assert_eq!(stream["width"], 330);
    assert_eq!(stream["height"], 100);
    assert_eq!(stream["nb_frames"], "4");
    assert_eq!(stream["r_frame_rate"], "30/1");
    let full = scene.run(
        "full.png",
        &["--video", "--video-fps", "60", "--frame", "5"],
        0,
    );
    let probe = Command::new("ffprobe")
        .args([
            "-v",
            "error",
            "-show_entries",
            "stream=nb_frames,r_frame_rate",
            "-of",
            "json",
        ])
        .arg(full["video"].as_str().unwrap())
        .output()
        .unwrap();
    let stream = &serde_json::from_slice::<Value>(&probe.stdout).unwrap()["streams"][0];
    assert_eq!(stream["nb_frames"], "6");
    assert_eq!(stream["r_frame_rate"], "60/1");
}

#[test]
fn turntable_reprojects_the_same_mesh_and_rejects_bad_vertices() {
    let source = r#"<rml><body><img id="coat" width="100" height="100"
        src="coat.mesh.json#coat" data-yaw="0"/></body></rml>"#;
    let scene = Scene::new(source);
    // One amber triangle, packed as in Tools/Basecamp/scout.py.
    let model = r#"{"format":"northbound-1","pieces":[{"faces":1,"vertices":"eJxjYDjw4M3D/6vcGBgc5KEMBoYl8kAGALQ1DCo="}]}"#;
    scene.write("coat.mesh.json", model);
    scene.run("front.png", &["--strict"], 0);
    scene.write("scene.rml", &source.replace("yaw=\"0\"", "yaw=\"68\""));
    let side = scene.run("side.png", &["--baseline", "front.png"], 1);
    assert!(side["changedPixels"].as_u64().unwrap() > 900);
    scene.write("coat.mesh.json", &model.replace("faces\":1", "faces\":3"));
    scene.run("bad.png", &["--strict"], 1);
}

#[test]
fn prompts_preview_each_device_from_a_unicode_folder() {
    let scene = Scene::new("");
    let folder = scene.0.path().join("Новый HUD");
    fs::create_dir(&folder).unwrap();
    scene.write(
        "Новый HUD/сцена.rml",
        r#"<rml><head><style>
div { display:block; width:12px; height:12px; }
</style><script>
const stop = vacuus.onInputDeviceChange(() => { throw Error("unexpected change"); });
stop();
document.getElementById("prompt").id = vacuus.inputDevice();
</script></head><body><div id="prompt"/></body></rml>"#,
    );
    for device in ["keyboard", "gamepad", "touch"] {
        let output = scene
            .preview()
            .current_dir(&folder)
            .args([
                "сцена.rml",
                "--input-device",
                device,
                "--expect",
                device,
                "--strict",
                "--a11y",
                "--out",
                "экран.png",
            ])
            .output()
            .unwrap();
        assert!(output.status.success(), "{output:?}");
        assert!(folder.join("экран.png").is_file());
    }
}

#[test]
fn audit_matches_slate_roles_for_links_and_decorative_glyphs() {
    let scene = Scene::new(
        r#"<rml><head><style>
a, div { display:block; width:15px; height:15px; }
</style></head><body>
<a id="map"><span aria-hidden="true">M</span></a>
<div id="glyph" role="img"/>
<div role="img" aria-label="Compass"/>
<div role="img" aria-hidden="true"/>
<div role="button" aria-label="Locked" aria-disabled="true"/>
</body></rml>"#,
    );
    let status = scene.run("view.png", &["--a11y"], 1);
    let issues = status["issues"].as_array().unwrap();
    let has = |id: &str, code: &str| {
        issues
            .iter()
            .any(|issue| issue["id"] == id && issue["code"] == code)
    };
    assert!(has("map", "control-without-name"), "{issues:?}");
    assert!(has("map", "keyboard-unreachable"), "{issues:?}");
    assert!(has("glyph", "missing-alt"), "{issues:?}");
    assert_eq!(issues.len(), 3);
}

#[test]
fn interactive_steps_keep_focus_text_state_and_tick_order() {
    let scene = Scene::new(
        r#"<rml><head><style>
    body { font-family: LatoLatin; font-size: 15px; }
    input { display:block; tab-index:auto; height:24px; width:160px; }
    </style></head><body>
    <input id="name" type="text"/><input id="next" type="button" value="Next"/>
    </body></rml>"#,
    );
    scene.write(
        "steps.json",
        r#"[
      {"focus":"name"},{"text":"Hello"},{"key":"backspace"},{"wait":3},
      {"expect":{"id":"name","value":"Hell","focused":true}},
      {"key":"tab"},{"expect":{"id":"next","focused":true}},
      {"expect":{"id":"missing","visible":false}}]"#,
    );
    let result = scene.run("view.png", &["--scenario", "steps.json"], 0);
    assert_eq!(result["frame"], 3);
    assert_eq!(result["steps"][3]["tick"], 3);
    scene.write("steps.json", r#"[{"expect":{"id":"name","value":"Hell"}}]"#);
    let fail = scene.run("view.png", &["--scenario", "steps.json"], 1);
    assert_eq!(fail["issues"][0]["code"], "scenario-assertion");
    for invalid in [
        r#"[{"expect":{"id":"name","typo":1}}]"#,
        r#"[{"wait":4000}]"#,
        r#"[{"click":"id","key":"tab"}]"#,
    ] {
        scene.write("steps.json", invalid);
        scene.run("view.png", &["--scenario", "steps.json"], 2);
    }
}

#[test]
fn pointer_hit_testing_rejects_an_obscured_target() {
    let scene = Scene::new(
        r#"<rml><head><style>div { display:block; position:absolute; top:0; left:0; width:50px; height:50px; }</style></head>
        <body><div id="under"/><div id="over"/></body></rml>"#,
    );
    scene.write("steps.json", r#"[{"click":"under"}]"#);
    let bad = scene.run("view.png", &["--scenario", "steps.json"], 1);
    assert!(bad["diagnostics"].to_string().contains("cannot reach"));
    scene.write("steps.json", r#"[{"hover":"over"},{"click":"over"}]"#);
    scene.run("view.png", &["--scenario", "steps.json"], 0);
}

#[test]
fn scripted_device_change_updates_a_live_subscription() {
    let scene = Scene::new(
        r#"<rml><head><style>div {display:block; width:180px; height:24px; font-family:LatoLatin;}</style>
    <script>
    const model = vacuus.model('controls');
    vacuus.onInputDeviceChange(next => {
        document.getElementById('key').innerRML= next + model.get('Bindings.size') + model.get('Bindings[0].Key');
    });
    </script></head><body><div id="key"/></body></rml>"#,
    );
    scene.write(
        "input.json",
        r#"{"controls":{"Bindings":[{"Key":"Enter"}]}}"#,
    );
    scene.write(
        "steps.json",
        r#"[{"device":"touch"},{"wait":3},{"expect":{"id":"key","text":"touch1Enter"}}]"#,
    );
    scene.run(
        "view.png",
        &["--scenario", "steps.json", "--data", "input.json"],
        0,
    );
}

#[test]
fn pointer_hit_testing_uses_painted_transforms() {
    let scene = Scene::new(
        r#"<rml><head><style>
        #panel {display:block; position:absolute; left:340px; top:0; transform:translateX(-300px); width:100px; height:40px;}
        #target {display:block; width:80px; height:24px; tab-index:auto;}
        </style></head><body><div id="panel"><div id="target"/></div></body></rml>"#,
    );
    scene.write(
        "steps.json",
        r#"[{"click":"target"},{"expect":{"id":"target","visible":true,"focused":true}}]"#,
    );
    scene.run("view.png", &["--scenario", "steps.json"], 0);
}

#[test]
fn layout_and_contrast_report_specific_geometry_and_names() {
    let scene = Scene::new(
        r#"<rml><head><style>
    body{display:block;width:100%;height:100%;font-family:LatoLatin;font-size:16px;background-color:#fff;}
    div{display:block;width:100px;height:24px;color:#777;}
    #clip{overflow:hidden;width:35px;}
    #a,#b{tab-index:auto;position:absolute;top:50px;left:45px;} #b{left:60px;}
    </style></head><body><div id="clip"><div id="message">Hello</div></div>
    <div id="a">One</div><div id="b">Two</div></body></rml>"#,
    );
    let status = scene.run(
        "view.png",
        &[
            "--layout",
            "--contrast",
            "4.5",
            "--inside",
            "message,clip",
            "--no-overlap",
            "a,b",
            "--inside",
            "a,absent",
        ],
        1,
    );
    let issues = status["issues"].as_array().unwrap();
    let issue = |code: &str| {
        issues
            .iter()
            .find(|i| i["code"] == code)
            .unwrap_or_else(|| panic!("{code} missing in {issues:?}"))
    };
    assert_eq!(issue("clipped-content")["overflow"][0], 65.);
    assert_eq!(issue("control-overlap")["overlap"], json!([85., 24.]));
    assert_eq!(issue("overlap")["ids"], json!(["a", "b"]));
    assert_eq!(
        issue("outside-container")["ids"],
        json!(["message", "clip"])
    );
    assert_eq!(issue("missing-layout-target")["ids"][1], "absent");
    assert_eq!(issue("low-contrast")["ratio"], 4.48);
    scene.run("view.png", &["--contrast", "4.4"], 0);
    scene.run("view.png", &["--contrast", "22"], 2);
}

#[test]
fn pseudo_localization_preserves_opt_out_text_and_simulation_changes_pixels() {
    let scene = Scene::new(
        r#"<rml><head><style>body{display:block;font-family:LatoLatin;font-size:16px;background-color:#ff0033;}</style></head>
        <body><div>Hello</div><div data-noloc="">RX</div></body></rml>"#,
    );
    scene.run("plain.png", &["--pseudo"], 0);
    scene.run(
        "view.png",
        &["--pseudo", "--simulate", "gray", "--baseline", "plain.png"],
        1,
    );
    let detail = scene.details();
    assert!(detail["changedPixels"].as_u64().unwrap() > 1000);
    let nodes = detail["elements"].as_array().unwrap();
    assert!(nodes.iter().any(|e| e["text"] == "[Hello~~]"));
    assert!(nodes.iter().any(|e| e["text"] == "RX"));
    let image = fs::read(scene.0.path().join("view.png")).unwrap();
    let mut reader = png::Decoder::new(std::io::Cursor::new(image))
        .read_info()
        .unwrap();
    let mut rgba = vec![0; 330 * 100 * 4];
    reader.next_frame(&mut rgba).unwrap();
    assert!(
        rgba.as_chunks::<4>()
            .0
            .iter()
            .all(|px| px[0] == px[1] && px[1] == px[2])
    );
}

#[test]
fn first_paint_uses_the_initial_keyframe_even_on_the_same_tick() {
    let scene = Scene::new(
        r#"<rml><head><style>
          body { display:block; width:100%; height:100%; margin:0; background-color:#000; }
          div { display:block; width:100%; height:100%; background-color:#fff; animation:1s linear-in-out appear; }
          @keyframes appear { from {opacity:0;} to {opacity:1;} }
        </style></head><body><div/></body></rml>"#,
    );
    let brightness = |tick: &str| {
        scene.run("view.png", &["--frame", tick, "--strict"], 0);
        let file =
            std::io::BufReader::new(fs::File::open(scene.0.path().join("view.png")).unwrap());
        let mut reader = png::Decoder::new(file).read_info().unwrap();
        let mut rgba = vec![0; 330 * 100 * 4];
        reader.next_frame(&mut rgba).unwrap();
        rgba[4 * (330 * 50 + 165)]
    };
    assert!(brightness("0") < 3);
    assert!((120..=135).contains(&brightness("30")));
    assert!(brightness("62") > 250);
}

#[test]
fn flash_check_counts_changes_between_capture_frames() {
    let scene = Scene::new(
        r#"<rml><head><style>body,div{display:block;width:100%;height:100%;background-color:#000;} .on{background-color:#fff;}</style>
    <script>
    let bright = false;
    function pulse(){
      bright=!bright;
      document.getElementById('light').setAttribute('class',bright?'on':'off');
      requestAnimationFrame(pulse);
    }
    requestAnimationFrame(pulse);
    </script></head><body><div id="light"/></body></rml>"#,
    );
    scene.run("view.png", &["--frame", "4", "--flash-check"], 0);
    let bad = scene.run("view.png", &["--frame", "12", "--flash-check"], 1);
    assert_eq!(bad["issues"][0]["code"], "rapid-luminance-changes");
    assert!(bad["issues"][0]["transitions"].as_u64().unwrap() > 6);
}

#[test]
fn batch_keeps_all_results_when_a_baseline_changes() {
    let doc = r#"<rml><head><style>body{display:block;width:100%;height:100%;background-color:#fff;}</style></head><body></body></rml>"#;
    let scene = Scene::new(doc);
    scene.write("matrix.json",r#"{"sizes":["120x80","160x90"],"devices":["gamepad","keyboard"],"screens":[{"name":"hud","document":"scene.rml"}]}"#);
    let run = |dir: &str, extra: &[&str], code: i32| {
        let result = Command::new(scene.preview().get_program())
            .current_dir(scene.0.path())
            .args(["batch", "matrix.json", "--out", dir, "--jobs", "2"])
            .args(extra)
            .output()
            .unwrap();
        assert_eq!(result.status.code(), Some(code), "{result:?}");
        let record: Value = serde_json::from_slice(&result.stdout).unwrap();
        assert_eq!(record["count"], 4);
        assert!(scene.0.path().join(dir).join("sheet.png").is_file());
        record
    };
    run("original", &[], 0);
    assert_eq!(run("same", &["--baseline", "original"], 0)["failed"], 0);
    scene.write("scene.rml", &doc.replace("#fff", "#000"));
    assert_eq!(run("changed", &["--baseline", "original"], 1)["failed"], 4);
    let details: Value =
        serde_json::from_slice(&fs::read(scene.0.path().join("changed/batch.json")).unwrap())
            .unwrap();
    assert_eq!(details["cases"][0]["case"], "hud-120x80-gamepad");
    assert_eq!(details["cases"][0]["result"]["changedPixels"], 120 * 80);
}

fn stdio(scene: &Scene, args: &[&str], input: &[Value]) -> Vec<Value> {
    use std::io::Write;
    let mut child = Command::new(scene.preview().get_program())
        .current_dir(scene.0.path())
        .args(args)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let mut pipe = child.stdin.take().unwrap();
    for request in input {
        writeln!(pipe, "{request}").unwrap();
    }
    drop(pipe);
    let result = child.wait_with_output().unwrap();
    assert!(result.status.success(), "{result:?}");
    String::from_utf8(result.stdout)
        .unwrap()
        .lines()
        .map(|line| serde_json::from_str(line).unwrap())
        .collect()
}

#[test]
fn warm_renderer_resets_vm_and_options_even_after_bad_source() {
    let scene = Scene::new(
        r#"<rml><head><style>body{display:block;width:100%;height:100%;font-family:LatoLatin;font-size:15px;}</style>
    <script>if(globalThis.loaded)throw Error('leaked VM');globalThis.loaded=true;console.log('fresh');</script></head><body>Hi</body></rml>"#,
    );
    scene.write(
        "bad.rml",
        "<rml><head><script>throw Error('bad input')</script></head><body/></rml>",
    );
    let out = stdio(
        &scene,
        &["serve"],
        &[
            json!({"id":1,"args":["scene.rml","--out","a.png","--size","300x120","--debug","--profile"]}),
            json!({"id":2,"args":["bad.rml","--out","b.png","--size","300x120"]}),
            json!({"id":3,"args":["scene.rml","--out","c.png","--size","300x120","--baseline","a.png"]}),
        ],
    );
    assert_eq!(out.len(), 3);
    assert_eq!(out[0]["debug"][0]["message"], "fresh", "{out:?}");
    assert!(
        out[0]["workerPid"].is_number() && out[0]["profile"]["jsHeapBytes"].as_f64().unwrap() > 0.
    );
    assert_eq!(out[1]["ok"], false);
    assert_eq!(out[2]["workerPid"], out[0]["workerPid"]);
    assert_eq!(out[2]["changedPixels"], 0);
    assert_eq!(out[2]["ok"], true);
    assert!(out[2].get("debug").is_none() && out[2].get("motionSummary").is_none());
}

#[test]
fn motion_catches_transient_sibling_jitter_even_at_identical_endpoints() {
    let scene = Scene::new(
        r#"<rml><head><style>body{display:flex;width:330px;height:40px;}div{width:30px;height:30px;}</style>
    <script>setTimeout(()=>{document.getElementById('score').style.width='52px'},12);
    setTimeout(()=>{document.getElementById('score').style.width='30px'},28)</script></head>
    <body><div id="score"/><div id="unit"/></body></rml>"#,
    );
    let report = scene.run(
        "view.png",
        &[
            "--frame",
            "3",
            "--stable",
            "score",
            "--stable",
            "unit",
            "--profile",
        ],
        1,
    );
    scene.run(
        "settled.png",
        &["--frame", "4", "--stable", "unit", "--motion-from", "2"],
        0,
    );
    let issues = report["issues"].as_array().unwrap();
    assert_eq!(issues.len(), 2, "{report}");
    assert_eq!(issues[0]["range"][2], 22.0);
    assert_eq!(issues[1]["range"][0], 22.0);
    assert_eq!(issues[1]["code"], "layout-shift");
    assert_eq!(report["motionSummary"]["writes"][0]["id"], "score");
    assert_eq!(report["motionSummary"]["writes"][0]["count"], 2);
    scene.run("pass.png", &["--stable", "unit", "--max-shift", "22"], 0);
}

#[test]
fn locale_exercises_real_text_direction_clipping_and_glyph_coverage() {
    let scene = Scene::new(
        r#"<rml><head><style>body{display:block;width:100%;height:100%;font-family:LatoLatin;font-size:16px;}
    div{display:block;width:80px;height:20px;overflow:hidden;white-space:nowrap;}</style></head>
    <body><div id="label">start</div></body></rml>"#,
    );
    scene.write(
        "ok.json",
        r#"{"lang":"en","dir":"ltr","strings":{"start":"Launch"}}"#,
    );
    scene.run("view.png", &["--locale", "ok.json"], 0);
    assert!(
        scene.details()["elements"]
            .as_array()
            .unwrap()
            .iter()
            .any(|e| e["text"] == "Launch")
    );
    scene.write(
        "test.json",
        r#"{"lang":"ar","dir":"rtl","strings":{"start":"Extra long name for testing \u0378"}}"#,
    );
    let report = scene.run("view.png", &["--locale", "test.json"], 1);
    assert_eq!(report["direction"], "rtl");
    for code in ["missing-glyph", "clipped-content"] {
        assert!(
            report["issues"]
                .as_array()
                .unwrap()
                .iter()
                .any(|v| v["code"] == code),
            "{report}"
        );
    }
    scene.write("batch.json",r#"{"locales":["ok.json","test.json"],"sizes":["330x100"],"screens":[{"name":"launch","document":"scene.rml"}]}"#);
    let result = Command::new(scene.preview().get_program())
        .current_dir(scene.0.path())
        .args(["batch", "batch.json", "--out", "audit"])
        .output()
        .unwrap();
    assert_eq!(result.status.code(), Some(1), "{result:?}");
    for lang in ["en", "ar"] {
        assert!(
            scene
                .0
                .path()
                .join(format!("audit/launch-330x100-keyboard-{lang}.png"))
                .is_file()
        );
    }
}

#[test]
fn mcp_negotiates_and_rejects_access_outside_its_asset_root() {
    let scene = Scene::new("<rml><body/></rml>");
    scene.write("outside.rml", "<rml><body/></rml>");
    fs::create_dir(scene.0.path().join("assets")).unwrap();
    scene.write("assets/inside.rml", "<rml><body/></rml>");
    let out = stdio(
        &scene,
        &["mcp", "--root", "assets"],
        &[
            json!({"id":1,"jsonrpc":"2.0","method":"initialize","params":{"protocolVersion":"2025-06-18"}}),
            json!({"jsonrpc":"2.0","method":"notifications/initialized"}),
            json!({"id":2,"jsonrpc":"2.0","method":"tools/list"}),
            json!({"id":3,"jsonrpc":"2.0","method":"tools/call","params":{"name":"vacuus_preview","arguments":{"document":"../outside.rml"}}}),
            json!({"id":4,"jsonrpc":"2.0","method":"tools/call","params":{"name":"vacuus_preview","arguments":{"document":"inside.rml","size":"40x40"}}}),
            json!({"id":5,"jsonrpc":"2.0","method":"tools/call","params":{"name":"vacuus_preview","arguments":{"document":"inside.rml","out":"untrusted.png"}}}),
        ],
    );
    assert_eq!(out.len(), 5);
    assert_eq!(out[0]["result"]["protocolVersion"], "2025-06-18");
    assert_eq!(out[1]["result"]["tools"].as_array().unwrap().len(), 1);
    assert_eq!(out[2]["result"]["isError"], true);
    assert_eq!(out[3]["result"]["content"][1]["mimeType"], "image/png");
    assert_eq!(out[4]["result"]["isError"], true);
    assert!(!scene.0.path().join("untrusted.png").exists());
}

#[test]
fn safe_area_reaches_the_preview_facade_and_rejects_empty_viewports() {
    let scene = Scene::new(
        r#"<rml><head><script>
    const {left,top,right,bottom}=vacuus.view.safeArea;
    console.log([left,top,right,bottom].join('/'));
    </script></head><body/></rml>"#,
    );
    let status = scene.run("edges.png", &["--debug", "--insets", "5,12,9,24"], 0);
    assert_eq!(status["debug"][0]["message"], "5/12/9/24");
    scene.run("bad.png", &["--insets", "200,1,130,0"], 2);
}

#[test]
fn turntable_allows_three_outfits_per_party_slot_and_rejects_a_tenth_binding() {
    let source = |count: usize| {
        let images = (0..count)
            .map(|i| {
                format!(r#"<img id="p{i}" width="28" height="28" src="coat.mesh.json#p{i}"/>"#)
            })
            .collect::<String>();
        format!("<rml><body>{images}</body></rml>")
    };
    let scene = Scene::new(&source(9));
    let model = r#"{"format":"northbound-1","pieces":[{"faces":1,"vertices":"eJxjYDjw4M3D/6vcGBgc5KEMBoYl8kAGALQ1DCo="}]}"#;
    scene.write("coat.mesh.json", model);
    scene.run("full.png", &["--strict"], 0);
    scene.write("scene.rml", &source(10));
    scene.run("extra.png", &["--strict"], 1);
}
