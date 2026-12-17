// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::Value;
use std::fs;
use std::path::PathBuf;
use std::process::Command;

fn render(body: &str, css: &str, args: &[&str], code: i32) -> Value {
    let dir = tempfile::tempdir().unwrap();
    let scene =
        format!(r#"<rml><head><link type="text/rcss" href="theme.rcss"/></head>{body}</rml>"#);
    fs::write(dir.path().join("scene.rml"), scene).unwrap();
    fs::write(dir.path().join("theme.rcss"), css).unwrap();
    let exe = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            PathBuf::from(env!("CARGO_MANIFEST_DIR"))
                .join("../../Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    let output = Command::new(exe.canonicalize().unwrap())
        .current_dir(dir.path())
        .args([
            "preview",
            "scene.rml",
            "--size",
            "400x180",
            "--strict",
            "--out",
            "view.png",
        ])
        .args(args)
        .output()
        .unwrap();
    assert_eq!(output.status.code(), Some(code), "{output:?}");
    serde_json::from_slice(&fs::read(dir.path().join("view.json")).unwrap()).unwrap()
}

fn element<'a>(report: &'a Value, id: &str) -> &'a Value {
    report["elements"]
        .as_array()
        .unwrap()
        .iter()
        .find(|e| e["id"] == id)
        .unwrap()
}

fn style<'a>(element: &'a Value, name: &str) -> &'a Value {
    element["styles"]
        .as_array()
        .unwrap()
        .iter()
        .find(|s| s["property"] == name)
        .unwrap_or_else(|| panic!("Missing {name} in {element}"))
}

#[test]
fn provenance_tracks_the_winning_rule_inheritance_and_partial_overrides() {
    let body =
        r#"<body id="parent"><div id="child" style="height:25px; padding-left:3px;"/></body>"#;
    let css = r#"body { display:block; width:100%; --edge:7px; --lazy:var(--undefined); color:#aa11bb; font-size:15px; }
div { width:100px; }
#child { display:block; padding:var(--edge); width:calc(50% - var(--edge)); }"#;
    let plain = render(body, css, &[], 0);
    assert!(element(&plain, "child").get("styles").is_none());
    let report = render(body, css, &["--styles"], 0);
    let child = element(&report, "child");
    let styles = child["styles"].as_array().unwrap();
    assert!(
        styles
            .windows(2)
            .all(|p| p[0]["property"].as_str() < p[1]["property"].as_str())
    );
    assert_eq!(style(child, "--lazy")["value"], "var(--undefined)");
    assert_eq!(child["width"], element(&plain, "child")["width"]);
    assert_eq!(child["width"], 203.);
    let width = style(child, "width");
    assert_eq!(width["value"], "calc(50% - 7px)");
    assert_eq!(width["specified"], "calc(50% - var(--edge))");
    assert_eq!(width["computed"], "193px");
    assert_eq!(width["selector"], "#child");
    assert_eq!(width["line"], 3);
    assert_eq!(width["source"], "theme.rcss");
    assert_eq!(width["origin"], "rule");
    assert_eq!(width["inherited"], false);
    let color = style(child, "color");
    assert_eq!(color["computed"], "#aa11bbff");
    assert_eq!(color["inheritedFrom"], "parent");
    assert_eq!(color["line"], 1);
    assert_eq!(color["inherited"], true);
    assert_eq!(style(child, "--edge")["inherited"], true);
    assert_eq!(style(child, "padding-top")["shorthand"], "padding");
    assert_eq!(style(child, "padding-top")["value"], "7px");
    let left = style(child, "padding-left");
    assert_eq!(left["origin"], "inline");
    assert_eq!(left["value"], "3px");
    assert!(left.get("source").is_none() && left.get("line").is_none());
}

#[test]
fn named_areas_and_font_calculations_follow_longhand_overrides() {
    let body = r#"<body><div id="view"><div id="label"/></div><div id="title"/><div id="rail"/><div id="badge"/></body>"#;
    let css = r#"body { display:grid; width:100%; gap:4px 10px; font-size:16px; --boost:2dp;
    grid: "title title title" 24px "rail view view" 40px "rail view view" 32px / [edge] 80px [middle] repeat(2, 1fr) [finish]; }
#title { grid-area:title; }
#rail { grid-area:rail; }
#view { grid-area:view; font-size:calc(125% + var(--boost)); line-height:calc(150% + 1px);
        letter-spacing:calc(1em - 20px); border-width:calc(1dp + 2px); }
#label { display:block; font-size:10px; width:100%; }
#badge { grid-area:2/1/4/4; grid-column-start:middle; grid-column-end:finish;
         place-self:center start; width:12px; height:12px; }"#;
    let report = render(body, css, &["--styles", "--dpi", "2"], 0);
    let view = element(&report, "view");
    assert_eq!(view["x"], 90.);
    assert_eq!(view["y"], 28.);
    assert_eq!(view["width"], 310.);
    assert_eq!(view["height"], 76.);
    assert_eq!(style(view, "font-size")["computed"], "24px");
    let label = element(&report, "label");
    assert_eq!(label["width"], 302.);
    assert_eq!(style(label, "font-size")["computed"], "10px");
    assert_eq!(style(label, "letter-spacing")["computed"], "4px");
    assert_eq!(style(label, "line-height")["computed"], "37px");
    assert!(
        label["styles"]
            .as_array()
            .unwrap()
            .iter()
            .all(|s| s["property"] != "grid-row-start")
    );
    assert_eq!(element(&report, "badge")["x"], 90.);
    assert_eq!(element(&report, "badge")["y"], 60.);

    // The area matrix alone defines the explicit grid. Its sizes come from the auto tracks.
    let areas = r#"body { display:grid; width:100%; --region:foot;
        grid-template-areas:"rail view" "rail foot";
        grid-auto-columns:80px 120px; grid-auto-rows:35px; }
        #view { grid-area:var(--region); }"#;
    let report = render(r#"<body><div id="view"/></body>"#, areas, &["--styles"], 0);
    let view = element(&report, "view");
    assert_eq!(view["x"], 80.);
    assert_eq!(view["y"], 35.);
    assert_eq!(view["width"], 120.);
    assert_eq!(style(view, "grid-row-start")["shorthand"], "grid-area");
    assert_eq!(style(view, "grid-row-start")["value"], "foot");
}

#[test]
fn invalid_templates_and_dimensionally_wrong_lengths_are_rejected() {
    let body = r#"<body><div id="view"/></body>"#;
    let css = r#"body { display:grid; width:100%; grid-template:"side view" 36px / 60px 1fr;
    grid-template-areas:"hole hole" "hole .";
    grid-template-areas:"bad row" "short";
    grid-template: 80px / invalid; }
#view { grid-area:view; grid-area:1/1/1/1/1; border-width:calc(20% - 20% + 1px); }"#;
    let report = render(body, css, &["--styles"], 1);
    assert_eq!(report["warnings"], 5.);
    assert_eq!(element(&report, "view")["x"], 60.);
    assert_eq!(element(&report, "view")["height"], 36.);
}
