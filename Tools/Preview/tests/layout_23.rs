// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::Value;
use std::fs;
use std::path::PathBuf;
use std::process::Command;

fn render(doc: &str, frame: u32, code: i32) -> Value {
    let dir = tempfile::tempdir().unwrap();
    fs::write(dir.path().join("scene.rml"), doc).unwrap();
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
            "400x270",
            "--strict",
            "--styles",
            "--out",
            "view.png",
        ])
        .args(["--frame", &frame.to_string()])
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

fn position(report: &Value, id: &str, field: &str, target: f64) {
    let value = element(report, id)[field].as_f64().unwrap();
    assert!(
        (value - target).abs() < 0.03,
        "{id}.{field} was {value}, expected {target}"
    );
}

#[test]
fn intrinsic_tracks_wrap_at_break_opportunities_and_flow_is_transposed() {
    let doc = r##"<rml><head><style>body{display:block;width:100%;height:100%;font-family:LatoLatin;font-size:16px;}
#grid {display:grid;grid-template-columns:min-content max-content 1fr;grid-template-rows:min-content;gap:4px;width:350px;height:60px;}
#columns {display:grid;grid:20px 24px / auto-flow dense 50px 60px;gap:2px;}
#rows {display:grid;grid:dense auto-flow 16px 21px / 60px 1fr;gap:3px;}
#floor {display:grid;grid-template-columns:minmax(max-content,1fr) 1fr;width:90px;grid-template-rows:24px;}
</style></head>
<body><div id="grid"><div id="min">LABEL LABEL</div><div id="max">LABEL LABEL</div><div id="fill"/></div>
<div id="columns"><div id="c1"/><div id="c2"/><div id="c3"/></div>
<div id="rows"><div id="r1"/><div id="r2"/><div id="r3"/></div>
<div id="floor"><div id="bound">LABEL LABEL</div><div id="other"/></div>
</body></rml>"##;
    let r = render(doc, 1, 0);
    let min = element(&r, "min")["width"].as_f64().unwrap();
    let max = element(&r, "max")["width"].as_f64().unwrap();
    assert!(min > 20. && max > 1.8 * min && max < 2.5 * min);
    position(&r, "max", "x", min + 4.);
    position(&r, "fill", "width", 350. - min - max - 8.);
    assert!(element(&r, "min")["height"].as_f64().unwrap() > 30.);
    position(&r, "c2", "x", 0.);
    position(&r, "c2", "y", 82.);
    position(&r, "c3", "x", 52.);
    position(&r, "c3", "width", 60.);
    position(&r, "r2", "x", 63.);
    position(&r, "r3", "height", 21.);
    position(&r, "bound", "width", max);
    position(&r, "other", "width", (90. - max).max(0.));
    let one = doc
        .replace("min-content max-content 1fr", "max-content")
        .replace(
            r#"LABEL LABEL</div><div id="max">LABEL LABEL</div><div id="fill"/>"#,
            "LABEL LABEL</div>",
        );
    position(&render(&one, 1, 0), "min", "width", max);
}

#[test]
fn transform_arguments_resolve_against_their_own_axis_and_font() {
    let doc = r##"<rml><head><style>body{display:block;width:100%;height:100%;--space:6px;--ratio:2;--phase:90deg;font-size:16px;}
div{position:absolute;width:60px;height:20px;left:40px;top:20px;background:#1ed;}
#slide{transform:translate(calc(50% - var(--space)), calc(100% + 1em));}
#nested{top:80px;transform:translateY(calc(-50% + 3px)) translateX(calc(50% + calc(1vw * 2)));}
#spin{top:140px;transform:rotate(calc(.5turn - var(--phase))) scale(calc(var(--ratio) / 2));}
#anchor{top:200px;transform-origin:calc(50% + 5px) calc(10% + 1px);transform:scale(calc(var(--ratio)));}
#outside{left:210px;transform-origin:calc(10% - 16px) 0px;transform:scale(2);}
</style></head>
<body><div id="slide"/><div id="nested"/><div id="spin"/><div id="anchor"/><div id="outside"/></body></rml>"##;
    let r = render(doc, 1, 0);
    position(&r, "slide", "x", 64.);
    position(&r, "slide", "y", 56.);
    position(&r, "nested", "x", 78.);
    position(&r, "nested", "y", 73.);
    position(&r, "spin", "width", 20.);
    position(&r, "spin", "height", 60.);
    position(&r, "anchor", "x", 5.);
    position(&r, "anchor", "y", 197.);
    position(&r, "outside", "x", 220.);
    let resized = doc
        .replace("width:60px", "width:80px")
        .replace("--space:6px", "--space:10px");
    position(&render(&resized, 1, 0), "slide", "x", 70.);
}

#[test]
fn time_units_variables_easing_and_calculated_endpoints_interpolate() {
    let doc = r##"<rml><head><style>body{display:block;width:100%;height:100%;--travel:40px;--duration:100ms;--lag:0.1s;}
div{position:absolute;width:60px;height:20px;left:10px;top:20px;background:#1ed;}
#slide{transform:translateX(0px);transition:transform calc(2 * var(--duration)) linear;}
#slide.go{transform:translateX(calc(50% + var(--travel)));}
#stretch{top:80px;width:calc(10% + 20px);transition:width calc(0.1s + var(--duration)) ease-in-out;}
#stretch.go{width:calc(25% + 20px);}
#ease{top:140px;transition:left 200ms ease calc(10ms * 0);}
#ease.go{left:110px;}
#start{top:200px;animation:slide calc(200ms + var(--lag) * 0) linear;}
@keyframes slide { from {left:calc(0% + 20px);} to {left:calc(25% + 20px);} }
</style>
<script>setTimeout(()=>{for (const id of ['slide','stretch','ease']) document.getElementById(id).classList.add('go');},10);</script>
</head><body><div id="slide"/><div id="stretch"/><div id="ease"/><div id="start"/></body></rml>"##;
    let first = render(doc, 1, 0);
    for (id, curve) in [("stretch", "ease-in-out"), ("ease", "ease")] {
        let transition = element(&first, id)["styles"]
            .as_array()
            .unwrap()
            .iter()
            .find(|style| style["property"] == "transition")
            .unwrap();
        assert!(
            transition["value"]
                .as_str()
                .unwrap()
                .split_whitespace()
                .any(|token| token == curve),
            "{transition}"
        );
    }
    position(&first, "slide", "x", 10.);
    position(&first, "stretch", "width", 60.);
    let mid = render(doc, 7, 0);
    position(&mid, "slide", "x", 45.);
    position(&mid, "stretch", "width", 90.);
    position(&mid, "ease", "x", 90.24);
    position(&mid, "start", "x", 78.333);
    let last = render(doc, 14, 0);
    position(&last, "slide", "x", 80.);
    position(&last, "stretch", "width", 120.);
    position(&last, "ease", "x", 110.);
    let delayed = doc.replace("ease calc(10ms * 0)", "linear calc(20ms * 2.5)");
    position(&render(&delayed, 7, 0), "ease", "x", 35.);
}

#[test]
fn rejected_values_keep_prior_rules_and_explain_the_supported_subset() {
    let doc = r##"<rml><head><style>
    body{display:grid;grid:20px / 70px 1fr;grid-template-columns:subgrid;grid-template-rows:minmax(10px, 20%);
         grid:auto-flow 20px / auto-flow 30px;}
    #first{transform:translateX(10px);transform:translateZ(calc(50% + 1px));
           transition:opacity 1s steps(3); animation:fade calc(20ms + 3px);
           opacity:calc(1 - 0.25);}
    #last{transform:scale(calc(1 / 0));}
    </style></head><body><div id="first"/><div id="last"/></body></rml>"##;
    let r = render(doc, 1, 1);
    let log = r["diagnostics"].to_string();
    for message in [
        "Unsupported Grid mode",
        "Use grid: auto-flow",
        "Check transform arguments",
        "Unsupported timing function",
        "positive duration",
        "scene.rml",
    ] {
        assert!(log.contains(message), "expected {message}, got {log}");
    }
    assert_eq!(r["warnings"], 7.);
    position(&r, "first", "x", 10.);
    position(&r, "first", "width", 70.);
    position(&r, "last", "x", 70.);
}

#[test]
fn intrinsic_limits_use_available_space_and_dont_stretch_past_content() {
    let doc = r#"<rml><head><style>
    body{font-family:LatoLatin;font-size:16px;}
    .test{display:grid;grid-template-columns:minmax(min-content,max-content);grid-auto-rows:min-content;}
    #compact{width:3px;}#normal{width:75px;}#wide{width:180px;}
    </style></head><body>
    <div id="compact" class="test"><div id="low">LABEL LABEL</div></div>
    <div id="normal" class="test"><div id="middle">LABEL LABEL</div></div>
    <div id="wide" class="test"><div id="high">LABEL LABEL</div></div>
    </body></rml>"#;
    let r = render(doc, 1, 0);
    let min = element(&r, "low")["width"].as_f64().unwrap();
    let max = element(&r, "high")["width"].as_f64().unwrap();
    assert!(min > 20. && min < 75. && max > 75. && max < 180.);
    position(&r, "middle", "width", 75.);
    assert!(
        element(&r, "high")["height"].as_f64().unwrap()
            < element(&r, "middle")["height"].as_f64().unwrap()
    );
}

#[test]
fn mixed_units_recompute_on_class_change_and_invalid_substitutions_report_the_property() {
    let doc = r#"<rml><head><style>
    body{--scale:2;--offset:1em;font-size:15px;}
    #badge{display:block;width:40px;height:20px;transform:translateX(calc(50% + var(--offset))) scale(calc(var(--scale) / 2));}
    #badge.large{width:60px;font-size:22px;}
    </style><script>setTimeout(()=>document.getElementById('badge').classList.add('large'),10);</script></head>
    <body><div id="badge"/></body></rml>"#;
    position(&render(doc, 0, 0), "badge", "x", 35.);
    position(&render(doc, 2, 0), "badge", "x", 52.);
    let bad = render(&doc.replace("--offset:1em", "--offset:1s"), 2, 1);
    let diagnostics = bad["diagnostics"].to_string();
    assert!(
        diagnostics.contains("Invalid substitution")
            && diagnostics.contains("transform")
            && diagnostics.contains("Translate X/Y"),
        "{diagnostics}"
    );
}
