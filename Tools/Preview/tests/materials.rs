// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::path::PathBuf;
use std::process::Command;

fn preview() -> Command {
    let exe = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                .join("../../Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    Command::new(exe.canonicalize().unwrap())
}

fn render(body: &str, script: &str, catalog: Value, code: i32) -> (Value, Vec<u8>) {
    let dir = tempfile::tempdir().unwrap();
    let scene = format!(
        r#"<rml><head><style>body{{display:block;width:240px;height:120px;}}div{{display:block;width:120px;height:60px;}}</style><script>{script}</script></head><body>{body}</body></rml>"#
    );
    fs::write(dir.path().join("scene.rml"), scene).unwrap();
    if !catalog.is_null() {
        fs::write(dir.path().join("materials.json"), catalog.to_string()).unwrap();
    }
    let output = preview()
        .current_dir(dir.path())
        .args([
            "preview",
            "scene.rml",
            "--size",
            "240x120",
            "--strict",
            "--out",
            "view.png",
            "--frame",
            "3",
        ])
        .output()
        .unwrap();
    assert_eq!(
        output.status.code(),
        Some(code),
        "{}",
        String::from_utf8_lossy(&output.stdout)
    );
    let report: Value =
        serde_json::from_slice(&fs::read(dir.path().join("view.json")).unwrap()).unwrap();
    let mut image = png::Decoder::new(std::io::Cursor::new(
        fs::read(dir.path().join("view.png")).unwrap(),
    ))
    .read_info()
    .unwrap();
    let mut rgba = vec![0; image.output_buffer_size().unwrap()];
    image.next_frame(&mut rgba).unwrap();
    (report, rgba)
}

fn pixel(rgba: &[u8], x: usize, y: usize) -> &[u8] {
    let i = 4 * (x + y * 240);
    &rgba[i..i + 4]
}

fn catalog() -> Value {
    json!({"version":1,"materials":{
        "bar":{"static":false, "preview":{"effect":"gradient","color":"#11ffee"},
          "parameters":{"Power":{"type":"scalar","default":0.5},"Tint":{"type":"vector","default":[1,1,1,1]}}},
        "rim":{"static":true,"preview":{"effect":"box","color":"#55acff"}},
        "lens":{"preview":{"effect":"gradient"}},
        "spectral":{"preview":{"effect":"prism"}}
    }})
}

#[test]
fn nine_slice_borders_have_an_open_center_and_fixed_corners() {
    let (report, rgba) = render(
        r#"<div style="decorator:material-box(rim,24dp 24dp,0.5,border);"/><div style="width:60px;decorator:material-box(rim,24dp,0.5);"/>"#,
        "",
        catalog(),
        0,
    );
    assert_eq!(report["materialPreview"]["requiresUnreal"], true);
    assert_eq!(
        report["materialPreview"]["materials"]["rim"]["effect"],
        "box"
    );
    assert_eq!(pixel(&rgba, 60, 30)[3], 0);
    assert!(pixel(&rgba, 30, 90)[3] > 200);
    assert!(pixel(&rgba, 5, 30)[3] > 200);
    let edge = pixel(&rgba, 1, 30);
    assert!(
        edge[0] > edge[2] && edge[1] > edge[2] && edge[3] > 240,
        "missing gold trim {edge:?}"
    );
    assert_eq!(pixel(&rgba, 0, 0)[3], 0);
    for x in 0..12 {
        assert_eq!(pixel(&rgba, x, 1)[3], pixel(&rgba, x, 61)[3]);
    }
}

#[test]
fn catalog_and_script_changes_reach_the_draw() {
    let body = r#"<div style="decorator:shader(bar);"/>"#;
    let script = r#"const c = vacuus.materials();
if(c.version !== 1 || !c.materials.bar) throw Error("missing catalog");
if(!vacuus.setMaterialScalar("bar","Power",0.9)) throw Error("scalar");
if(!vacuus.setMaterialVector("bar","Tint",1,0,0,1)) throw Error("vector");
if(vacuus.setMaterialScalar("bar","Power",1e100) || vacuus.setMaterialScalar("rim","Power",0.9) || vacuus.setMaterialScalar("bar","Power",NaN) || vacuus.setMaterialVector("bar","Tint",0,0,0) || vacuus.setMaterialScalar("bar","Tint",1)) throw Error("invalid write");
"#;
    let (_, original) = render(body, "", catalog(), 0);
    let (report, changed) = render(body, script, catalog(), 0);
    assert_ne!(original, changed);
    assert_eq!(
        report["materialPreview"]["materials"]["bar"]["parameters"]["Tint"],
        json!([1.0, 0.0, 0.0, 1.0])
    );
    let color = pixel(&changed, 30, 35);
    assert!(
        color[0] > color[2] && color[0] > color[1] && color[3] > 200,
        "{color:?}"
    );
}

#[test]
fn filters_affect_both_layers_and_backdrops() {
    let (report, pixels) = render(
        r#"<div style="background-color:#ff1515;filter:material(lens);"/><div style="background-color:#ff1515;"/><div style="position:absolute;top:60px;left:0;backdrop-filter:material(lens);"/>"#,
        "",
        catalog(),
        0,
    );
    assert_eq!(
        report["materialPreview"]["materials"]["lens"]["filter"],
        true
    );
    for y in [30, 90] {
        let c = pixel(&pixels, 50, y);
        assert!(c[3] > 230 && (c[1] > 40 || c[2] > 40), "{c:?}");
    }
}

#[test]
fn unavailable_or_invalid_materials_are_diagnosed_in_strict_mode() {
    let (report, _) = render(
        r#"<div style="decorator:shader(typo);"/>"#,
        "",
        catalog(),
        1,
    );
    assert!(report["diagnostics"].to_string().contains("typo"));
    let (report, _) = render(
        r#"<div style="decorator:material-box(rim,0dp,0.5);"/>"#,
        "",
        catalog(),
        1,
    );
    assert!(
        report["diagnostics"]
            .to_string()
            .contains("positive image-size")
    );
    let (report, _) = render(
        r#"<div style="decorator:shader(bar);"/>"#,
        "",
        json!({"version":7,"materials":{}}),
        1,
    );
    assert!(report["diagnostics"].to_string().contains("materials.json"));
}

#[test]
fn project_catalog_is_isolated_and_effects_are_presets_only() {
    // A project cannot borrow the plugin's demo registration by accident.
    let (report, _) = render(
        r#"<div style="decorator:shader(lab-plasma);"/>"#,
        "",
        Value::Null,
        1,
    );
    assert!(report["diagnostics"].to_string().contains("lab-plasma"));
    let (report, _) = render(
        r#"<div style="filter:material(ghost);"/>"#,
        "",
        catalog(),
        1,
    );
    assert!(report["diagnostics"].to_string().contains("ghost"));
    let (report, _) = render(
        r#"<div style="decorator:shader(panel);"/>"#,
        "",
        json!({"version":1,"materials":{"panel":{"preview":{"effect":"../other.glsl"}}}}),
        1,
    );
    assert!(
        report["diagnostics"]
            .to_string()
            .contains("unknown preview effect")
    );
    assert_eq!(
        report["materialPreview"]["materials"]["panel"]["effect"],
        "gradient"
    );
}

#[test]
fn bundled_material_screens_have_a_complete_catalog() {
    let dir = tempfile::tempdir().unwrap();
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../Content/DevUI");
    let catalog: Value =
        serde_json::from_slice(&fs::read(root.join("materials.json")).unwrap()).unwrap();
    for (document, keys) in [
        ("Features/materials.rml", &["demo-box"][..]),
        (
            "m5_matspike.rml",
            &[
                "spike-translucent",
                "spike-opaque",
                "spike-mid",
                "spike-anim",
                "spike-additive",
            ][..],
        ),
        (
            "MaterialLab/lab.rml",
            &[
                "lab-plasma",
                "lab-shield",
                "lab-holo",
                "lab-loot",
                "lab-frost",
                "lab-liquid",
                "lab-prism",
            ][..],
        ),
    ] {
        let mut cmd = preview();
        cmd.current_dir(dir.path())
            .arg("preview")
            .arg(root.join(document))
            .args([
                "--size",
                "1920x1080",
                "--strict",
                "--out",
                "screen.png",
                "--frame",
                "45",
            ]);
        if document.ends_with("lab.rml") {
            cmd.args(["--click", "prism"]);
        }
        let output = cmd.output().unwrap();
        assert!(
            output.status.success(),
            "{document}: {} {}",
            String::from_utf8_lossy(&output.stdout),
            String::from_utf8_lossy(&output.stderr)
        );
        let report: Value = serde_json::from_slice(&output.stdout).unwrap();
        for key in keys {
            let item = &report["materialPreview"]["materials"][key];
            assert!(
                item["effect"].is_string(),
                "{document} failed to paint {key}"
            );
            assert_eq!(
                item["effect"],
                catalog["materials"][key]["preview"]["effect"]
            );
            if *key == "lab-prism" {
                assert_eq!(item["filter"], true);
            }
        }
    }
}

#[test]
fn prism_modulates_the_input_layer_and_preserves_coverage() {
    let body = r#"<div style="background-color:#ffffff80;filter:material(spectral);"/><div style="background-color:#ffffff80;"/><div style="position:absolute;top:60px;left:0;backdrop-filter:material(spectral);"/>"#;
    let (_, rgba) = render(body, "", catalog(), 0);
    // Backdrops composite over the original UI. Compare coverage with GL3's
    // identity filter so both pass through exactly the same layer operations.
    let (_, identity) = render(
        &body.replace("material(spectral)", "opacity(1)"),
        "",
        catalog(),
        0,
    );
    for y in [30, 90] {
        let a = pixel(&rgba, 15, y);
        let b = pixel(&rgba, 78, y);
        assert!(
            a[1].abs_diff(b[1]) > 20 || a[2].abs_diff(b[2]) > 20,
            "expected spectral modulation {a:?} {b:?}"
        );
        assert!(
            a[3].abs_diff(pixel(&identity, 15, y)[3]) <= 1
                && b[3].abs_diff(pixel(&identity, 78, y)[3]) <= 1,
            "alpha changed {a:?} {b:?}"
        );
    }
    assert_eq!(pixel(&rgba, 180, 30)[3], 0);
}
