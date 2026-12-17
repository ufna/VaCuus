// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::{Value, json};
use std::fs;
use std::path::Path;
use std::process::Command;

fn tool(root: &Path, argv: &[&str], expected: i32) -> Value {
    let path = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(std::path::PathBuf::from)
        .unwrap_or_else(|| {
            Path::new(env!("CARGO_MANIFEST_DIR"))
                .join("../../Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    let out = Command::new(path.canonicalize().unwrap())
        .args(argv)
        .current_dir(root)
        .output()
        .unwrap();
    assert_eq!(out.status.code(), Some(expected), "{out:?}");
    serde_json::from_slice(&out.stdout).unwrap()
}

fn read(path: impl AsRef<Path>) -> Value {
    serde_json::from_slice(&fs::read(path).unwrap()).unwrap()
}

#[test]
fn recorded_fields_change_together_and_generated_assertions_catch_regressions() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let write = |path: &str, text: &str| fs::write(root.join(path), text).unwrap();
    fs::create_dir(root.join("record")).unwrap();
    write(
        "record/capture.json",
        r#"{"format":"vacuus-1","document":"game.rml","width":320,"height":180,"dpi":1.0,"recording":true}"#,
    );
    write(
        "record/data.json",
        r#"{"hud":{"score":1,"player":{"nickname":"B"},"items":[{"name":"Q"}]},"status":{"phase":4}}"#,
    );
    let steps = json!([
        {"wait":2},
        {"model":{"name":"hud","values":{"score":42}}},
        {"model":{"name":"status","values":{"phase":5}}},
        {"model":{"name":"hud","values":{"player":{"nickname":"A"},"items":[{"name":"X"},{"name":"Y"}]}}},
        {"wait":2},
        {"expect":{"id":"list","text":"XY"}}
    ]);
    write("record/scenario.json", &steps.to_string());
    let doc = r#"<rml><head><style>body{font-family:LatoLatin;font-size:16px;}</style>
<script>
let calls=0;
vacuus.onModelChange('hud',()=> document.getElementById('copy').innerRML=String(++calls)+'-'+vacuus.model('hud').get('score')+'-'+vacuus.model('status').get('phase'));
</script></head><body data-model="hud">
<div id="score">{{score}}</div><div id="copy">1</div><div id="nested">{{player.nickname}}</div>
<div id="list"><span data-for="it : items">{{it.name}}</span></div>
<div data-record-ignore=""><div id="secret">{{score}}</div></div>
</body></rml>"#;
    write("game.rml", doc);
    let generate = ["expect", "record", "--root", ".", "--out", "candidate.json"];
    let result = tool(root, &generate, 0);
    assert_eq!(result["assertionsAdded"], 3);
    assert_eq!(result["verified"], true);
    let expected = read(root.join("candidate.json"));
    assert!(!expected.to_string().contains("secret"));
    let sequence = expected.as_array().unwrap();
    assert_eq!(&sequence[..4], &steps.as_array().unwrap()[..4]);
    assert!(sequence.iter().any(|e| e["expect"]["text"] == "1-42-5"));
    assert_eq!(read(root.join("record/scenario.json")), steps);
    tool(root, &generate, 2);
    tool(
        root,
        &[
            "expect",
            "record",
            "--root",
            ".",
            "--out",
            "deny.json",
            "--target",
            "secret",
        ],
        2,
    );
    assert!(!root.join("deny.json").exists());
    let replay = [
        "preview",
        "record",
        "--root",
        ".",
        "--scenario",
        "candidate.json",
        "--out",
        "final.png",
    ];
    write("game.rml", &doc.replace("{{player.nickname}}", "stale"));
    let bad = tool(root, &replay, 1);
    assert!(bad["issues"].to_string().contains("nested"), "{bad}");
    write("game.rml", doc);
    tool(root, &replay, 0);
    let refusal = tool(
        root,
        &[
            "verify-engine",
            "game.rml",
            "--editor",
            "missing",
            "--project",
            "missing.uproject",
            "--scenario",
            "candidate.json",
            "--out",
            "verify",
        ],
        2,
    );
    assert!(refusal["error"].as_str().unwrap().contains("model updates"));
    write(
        "record/scenario.json",
        r#"[{"model":{"name":"hud","values":{"score":[]}}}]"#,
    );
    let bad = tool(
        root,
        &["preview", "record", "--root", ".", "--out", "no.png"],
        1,
    );
    assert!(bad.to_string().contains("shape"), "{bad}");
    write(
        "record/scenario.json",
        r#"[{"model":{"name":"hud","values":{}}}]"#,
    );
    tool(
        root,
        &["preview", "record", "--root", ".", "--out", "no.png"],
        2,
    );
}

#[test]
fn explorer_distinguishes_closed_cycles_missing_links_and_incomplete_search() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let explore = |name: &str, script: &str, content: &str, extra: &[&str], code: i32| {
        let doc = format!(
            r#"<rml><head><style>body{{display:block;width:100%;height:100%;}}button{{display:block;width:100px;height:24px;tab-index:auto;}}</style>
            <script>{script}</script></head><body><div id="panel">{content}</div></body></rml>"#
        );
        fs::write(root.join("menu.rml"), doc).unwrap();
        let mut args = vec!["explore", "menu.rml", "--size", "320x180", "--out", name];
        args.extend_from_slice(extra);
        tool(root, &args, code)["cases"][0].clone()
    };
    let two = r#"<button id="go"/><button id="exit"/>"#;
    let open = r#"setTimeout(()=>{ document.getElementById('go').addEventListener('click',()=> {document.getElementById('panel').innerRML = '<button id="next"/>';}); },0);"#;
    let graph = explore("menu", open, two, &[], 0);
    assert_eq!(graph["screens"].as_array().unwrap().len(), 2);
    assert!(
        graph["states"]
            .as_array()
            .unwrap()
            .iter()
            .any(|s| s["focus"] == "next" && Path::new(s["scenario"].as_str().unwrap()).is_file())
    );
    let locked = "setTimeout(()=>{for(const id of ['go','exit'])document.getElementById(id).addEventListener('keydown',e=>e.preventDefault());},0);";
    assert_eq!(
        explore("trap", locked, two, &[], 1)["findings"][0]["code"],
        "focus-trap"
    );
    let broken = r#"<button id="go"/><button id="exit" style="tab-index:none;"/>"#;
    let issue = explore("lost", "", broken, &[], 1);
    assert_eq!(issue["findings"][0]["code"], "unreachable-control");
    assert_eq!(issue["findings"][0]["id"], "exit");
    explore("allowed", "", broken, &["--ignore", "exit"], 0);
    let incomplete = explore("limit", "", two, &["--max-states", "1"], 1);
    assert_eq!(incomplete["findings"][0]["code"], "exploration-incomplete");
    explore("restored", "", two, &[], 0);
}

#[test]
fn motion_evidence_and_per_id_budgets_are_actionable() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let write = |path: &str, text: &str| fs::write(root.join(path), text).unwrap();
    let doc = r#"<rml><head><style>#runner{position:absolute;width:24px;height:24px;left:8px;top:8px;background:#1ef;}</style>
<script>for (const [t,x] of [[12,12],[28,16],[44,20]]) setTimeout(()=>document.getElementById('runner').style.left=x+'px',t);</script></head>
<body><div id="runner"/></body></rml>"#;
    let audit = |name: &str, extra: &[&str], code: i32| {
        let mut args = vec![
            "audit", "run.rml", "--size", "320x180", "--frame", "5", "--out", name,
        ];
        args.extend_from_slice(extra);
        tool(root, &args, code)["cases"][0]["findings"].clone()
    };
    write("run.rml", doc);
    audit("base", &["--profile"], 0);
    write("run.rml", &doc.replace("28,16],[44,20", "28,68],[44,72"));
    let bad = audit("jump", &[], 1);
    let finding = &bad[0];
    assert_eq!(finding["code"], "motion-jerk");
    assert_eq!(finding["tick"], 2);
    assert_eq!(finding["screenshotTick"], 2);
    assert_eq!(finding["elements"][0]["location"]["line"], 3);
    assert!(Path::new(finding["crop"]["image"].as_str().unwrap()).is_file());
    assert_eq!(finding["evidence"]["velocities"], json!([4.0, 56.0, 4.0]));
    let explicit = audit(
        "limit",
        &["--max-acceleration", "25", "--max-jerk", "50"],
        1,
    );
    assert!(explicit.to_string().contains("motion-acceleration"));
    write(
        "budget.json",
        r#"{"defaults":{"writes":8},"baseline":"base","maxGrowthPercent":10}"#,
    );
    let budget = ["--budget", "budget.json"];
    write("run.rml", &doc.replace("[44,20]", "[44,20],[60,20]"));
    let slower = audit("regressed", &budget, 1);
    assert_eq!(slower[0]["code"], "profile-regression");
    assert_eq!(slower[0]["evidence"]["id"], "runner");
    assert!(
        slower[0]["evidence"]["violations"]
            .to_string()
            .contains("writes")
    );
    write("run.rml", doc);
    audit("restored", &budget, 0);
    write(
        "budget.json",
        r#"{"elements":{"runner":{"writes":2},"gone":{"geometryReads":1}}}"#,
    );
    let strict = audit("strict", &budget, 1);
    assert!(strict.to_string().contains("profile-regression"));
    assert!(strict.to_string().contains("profile-target-missing"));
    write("budget.json", r#"{"elements":{"runner":{"write":2}}}"#);
    tool(
        root,
        &[
            "audit",
            "run.rml",
            "--out",
            "invalid",
            "--budget",
            "budget.json",
        ],
        2,
    );
}

#[test]
fn locale_matrix_exercises_real_layout_and_direction() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let doc = r#"<rml><head><style>body{display:block;width:100%;height:100%;font-family:LatoLatin;font-size:16px;}#caption{display:block;width:78px;height:24px;overflow:hidden;white-space:nowrap;}</style></head>
<body><div id="caption">Start now</div><div id="unit" data-noloc="true">123</div></body></rml>"#;
    fs::write(root.join("shop.rml"), doc).unwrap();
    let report = tool(
        root,
        &[
            "audit",
            "shop.rml",
            "--out",
            "loc",
            "--size",
            "320x180",
            "--locale-matrix",
        ],
        1,
    );
    let cases = &report["cases"];
    assert_eq!(cases.as_array().unwrap().len(), 4);
    assert_eq!(cases[0]["ok"], true);
    assert_eq!(cases[1]["findings"][0]["code"], "clipped-content");
    assert_eq!(cases[2]["direction"], "rtl");
    assert_eq!(cases[3]["localeStress"], "cjk");
    assert!(cases[3]["findings"].to_string().contains("missing-glyph"));
    let fixture = r#"{"sizes":["320x180"],"screens":[{"name":"shop","document":"shop.rml"}]}"#;
    fs::write(root.join("matrix.json"), fixture).unwrap();
    fs::write(
        root.join("shop.rml"),
        doc.replace("id=\"caption\"", "id=\"caption\" data-noloc=\"true\""),
    )
    .unwrap();
    let batch = tool(
        root,
        &[
            "batch",
            "matrix.json",
            "--out",
            "restored",
            "--locale-matrix",
        ],
        0,
    );
    assert_eq!(batch["count"], 4);
}

#[test]
fn geometry_matches_unreal_after_write_transform_and_detach() {
    let dir = tempfile::tempdir().unwrap();
    let root = dir.path();
    let doc = r#"<rml><head><style>
body{font-family:LatoLatin;font-size:16px;}
#parent{position:absolute;left:12px;top:17px;transform:scale(0.5);}
#child{display:block;width:20px;height:30px;}
</style><script>
const el=document.getElementById('child');
el.style.width='48px';
const r=el.getBoundingClientRect();
el.remove();
const z=el.getBoundingClientRect();
document.getElementById('result').innerRML=[r.x,r.left,r.top,r.y,r.width,r.height,r.right,r.bottom,z.left,z.width].join(',');
</script></head><body><div id="parent"><div id="child"></div></div><div id="result">none</div></body></rml>"#;
    fs::write(root.join("box.rml"), doc).unwrap();
    fs::write(
        root.join("box.json"),
        r#"[{"expect":{"id":"result","text":"12,12,17,17,48,30,60,47,0,0"}}]"#,
    )
    .unwrap();
    tool(
        root,
        &[
            "preview",
            "box.rml",
            "--root",
            ".",
            "--scenario",
            "box.json",
            "--out",
            "view.png",
            "--strict",
        ],
        0,
    );
}
