// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.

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

#[test]
fn field_kit_selection_matches_a_model_fixture() {
    let scene = Scene::new("");
    let file =
        PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../Content/DevUI/FieldKit/kit.rml");
    scene.write("state.json", r#"{"kit":{"Selected":"cell"}}"#);
    let render = |args: &[&str], code| {
        let output = scene
            .preview()
            .arg(&file)
            .args(["--a11y", "--strict", "--expect", "pack", "--focus", "pack"])
            .args(args)
            .output()
            .unwrap();
        if output.status.code() != Some(code)
            && let Some(path) = std::env::var_os("VACUUS_TEST_ARTIFACTS")
        {
            let path = PathBuf::from(path).join("field-kit");
            fs::create_dir_all(&path).unwrap();
            for entry in fs::read_dir(scene.0.path()).unwrap().flatten() {
                fs::copy(entry.path(), path.join(entry.file_name())).unwrap();
            }
        }
        assert_eq!(output.status.code(), Some(code), "{output:?}");
        serde_json::from_slice::<Value>(&output.stdout).unwrap()
    };
    render(&["--click", "gear-cell", "--out", "selected.png"], 0);
    let by_data = render(
        &[
            "--data",
            "state.json",
            "--baseline",
            "selected.png",
            "--out",
            "model.png",
        ],
        0,
    );
    assert_eq!(by_data["changedPixels"], 0);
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
