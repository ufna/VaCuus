// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

pub fn locale(path: &Path) -> Result<Value> {
    ensure!(path.metadata()?.len() <= 4 << 20, "locale exceeds four MiB");
    let spec: Value = serde_json::from_slice(&fs::read(path)?)?;
    ensure!(
        spec["lang"].as_str().is_some_and(|s| !s.is_empty()
            && s.len() <= 48
            && s.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'-')),
        "invalid language tag"
    );
    ensure!(
        matches!(spec["dir"].as_str(), Some("ltr" | "rtl" | "auto")),
        "locale dir must be ltr, rtl or auto"
    );
    let strings = spec["strings"]
        .as_object()
        .context("missing locale strings")?;
    ensure!(
        strings
            .iter()
            .all(|(k, v)| !k.contains('\0') && v.as_str().is_some_and(|s| !s.contains('\0'))),
        "expected a translation map"
    );
    Ok(spec)
}

fn glyphs(report: &Value, issues: &mut Vec<Value>) -> Result<()> {
    let files = report["dependencies"]
        .as_array()
        .into_iter()
        .flatten()
        .filter_map(Value::as_str)
        .map(Path::new)
        .filter(|p| {
            p.is_file()
                && p.extension()
                    .and_then(|s| s.to_str())
                    .is_some_and(|s| s.eq_ignore_ascii_case("ttf") || s.eq_ignore_ascii_case("otf"))
        })
        .map(fs::read)
        .collect::<std::io::Result<Vec<_>>>()?;
    let faces = files
        .iter()
        .filter_map(|bytes| ttf_parser::Face::parse(bytes, 0).ok())
        .collect::<Vec<_>>();
    ensure!(!faces.is_empty(), "no readable fonts for glyph audit");
    let mut checked = HashSet::new();
    let nodes = report["elements"].as_array().context("no elements")?;
    for (index, n) in nodes.iter().enumerate() {
        if n["visible"] != true {
            continue;
        }
        for c in n["text"].as_str().unwrap_or("").chars() {
            if c.is_control()
                || c.is_whitespace()
                || matches!(c,'\u{200b}'..='\u{200f}'|'\u{202a}'..='\u{202e}'|'\u{2066}'..='\u{2069}'|'\u{fe00}'..='\u{fe0f}')
                || !checked.insert(c)
            {
                continue;
            }
            if !faces.iter().any(|f| f.glyph_index(c).is_some()) {
                let mut owner = index;
                while nodes[owner]["id"].is_null() {
                    let Some(parent) = nodes[owner]["parent"].as_f64() else {
                        break;
                    };
                    if parent < 0. || parent >= owner as f64 {
                        break;
                    }
                    owner = parent as usize;
                }
                issues.push(json!({"code":"missing-glyph","id":nodes[owner]["id"],"index":index,"character":c,"unicode":format!("U+{:04X}",c as u32)}));
                if issues.len() >= 512 {
                    break;
                }
            }
        }
        if issues.len() >= 512 {
            break;
        }
    }
    Ok(())
}

pub fn analyze(
    report: &mut Value,
    a: &Preview,
    frame: u32,
    language: Option<&Value>,
    issues: &mut Vec<Value>,
) -> Result<()> {
    if let Some(stress) = &a.stress_locale {
        ensure!(
            report["localeStress"] == *stress,
            "update both Preview binaries to enable locale stress"
        );
        if report["elements"].is_array() {
            glyphs(report, issues)?;
        }
        if stress == "rtl" && report["direction"] != "rtl" {
            issues.push(json!({"code":"rtl-direction","actual":report["direction"]}));
        }
        if let Some(locale) = language {
            report["locale"] = json!({"lang":locale["lang"],"dir":locale["dir"]});
        }
    } else if let Some(locale) = language {
        if report["elements"].is_array() {
            glyphs(report, issues)?;
        }
        report["locale"] = json!({"lang":locale["lang"],"dir":locale["dir"]});
        if locale["dir"] == "rtl" && report["direction"] != "rtl" {
            issues.push(json!({"code":"rtl-direction","actual":report["direction"]}));
        }
    }
    let Some(rows) = report["motion"].as_array() else {
        return Ok(());
    };
    let mut top = Vec::new();
    let mut moved = 0;
    for row in rows {
        if row["boxChanges"].as_f64().unwrap_or(0.) > 0. {
            moved += 1;
        }
        if a.profile {
            top.push(row);
        }
    }
    for id in &a.stable {
        let Some(row) = rows.iter().find(|r| r["id"] == *id) else {
            issues.push(json!({"code":"missing-motion-target","id":id}));
            continue;
        };
        if row["samples"].as_f64() != Some(f64::from(frame + 1 - a.motion_from)) {
            issues.push(
                json!({"code":"motion-hidden","id":id,"samples":row["samples"],"expected":frame+1-a.motion_from}),
            );
        }
        if row["range"]
            .as_array()
            .into_iter()
            .flatten()
            .any(|v| v.as_f64().unwrap_or(0.) > a.max_shift)
        {
            issues.push(json!({"code":"layout-shift","id":id,"range":row["range"],"peakTick":row["peakTick"],"allowed":a.max_shift}));
        }
    }
    let mut summary = json!({"tracked":rows.len(),"moving":moved,"ticks":frame+1-a.motion_from,"start":a.motion_from});
    if a.profile {
        for field in [
            "writes",
            "redundantWrites",
            "geometryReads",
            "peakSubtreeNodes",
            "peakTextBytes",
            "boxChanges",
        ] {
            let get = |v: &Value| v[field].as_f64().unwrap_or_default() as u64;
            top.sort_by_key(|r| std::cmp::Reverse(get(r)));
            summary[field] = Value::Array(
                top.iter()
                    .take(5)
                    .filter(|r| get(r) > 0)
                    .map(|r| json!({"id":r["id"],"count":get(r)}))
                    .collect(),
            );
        }
    }
    report["motionSummary"] = summary;
    Ok(())
}
