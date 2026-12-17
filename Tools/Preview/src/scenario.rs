// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;

pub fn load(path: &Path) -> Result<(Value, u32)> {
    let source = fs::read(path)?;
    ensure!(source.len() <= 1024 * 1024, "scenario exceeds one MiB");
    let input: Value = serde_json::from_slice(&source)?;
    let steps = input.as_array().context("scenario must be an array")?;
    ensure!((1..=512).contains(&steps.len()), "expected 1 to 512 steps");
    let mut tick = 0;
    let mut actions = Vec::new();
    for (index, step) in steps.iter().enumerate() {
        let map = step.as_object().context("step must be an object")?;
        ensure!(map.len() == 1, "step {index}: expected one operation");
        let (op, arg) = map.iter().next().unwrap();
        let string = |v: &Value| {
            v.as_str()
                .is_some_and(|s| !s.is_empty() && !s.contains('\0'))
        };
        match op.as_str() {
            "wait" => {
                let n = arg.as_u64().context("wait needs a tick count")?;
                ensure!(n <= 3600 && tick + n <= 3600, "scenario exceeds 3600 ticks");
                tick += n;
                continue;
            }
            "click" | "activate" | "focus" | "text" | "key" | "hover" => {
                ensure!(string(arg), "step {index}: {op} needs a nonempty string");
            }
            "drag" => ensure!(
                arg.as_object().is_some_and(|o| o.len() == 2)
                    && string(&arg["from"])
                    && string(&arg["to"]),
                "step {index}: drag needs from and to element IDs"
            ),
            "device" => ensure!(
                matches!(arg.as_str(), Some("keyboard" | "gamepad" | "touch")),
                "step {index}: invalid device"
            ),
            "model" => {
                ensure!(
                    arg.as_object().is_some_and(|o| o.len() == 2)
                        && string(&arg["name"])
                        && arg["values"].as_object().is_some_and(|o| !o.is_empty()
                            && o.keys().all(|k| !k.is_empty() && !k.contains('\0'))),
                    "step {index}: model requires name and a nonempty values object"
                );
            }
            "expect" => {
                ensure!(string(&arg["id"]), "step {index}: expected an element id");
                for (key, value) in arg.as_object().unwrap() {
                    let valid = match key.as_str() {
                        "id" | "class" => string(value),
                        "visible" | "focused" | "disabled" => value.is_boolean(),
                        "text" | "contains" | "value" => value.is_string(),
                        _ => false,
                    };
                    ensure!(valid, "step {index}: invalid assertion {key}");
                }
            }
            _ => bail!("step {index}: unknown operation {op}"),
        }
        actions.push(json!({"step":index, "tick":tick, "op":op, "arg":arg}));
    }
    Ok((Value::Array(actions), tick as u32))
}

pub fn check(report: &Value, issues: &mut Vec<Value>) {
    for step in report["steps"].as_array().into_iter().flatten() {
        let Some(expected) = step["expect"].as_object() else {
            continue;
        };
        let got = &step["actual"];
        let mut bad = Vec::new();
        if got["exists"] != true
            && (expected.get("visible") != Some(&Value::Bool(false)) || expected.len() != 2)
        {
            bad.push("exists");
        } else if !expected.contains_key("visible") && got["visible"] != true {
            bad.push("visible");
        }
        for (key, value) in expected {
            let passed = match key.as_str() {
                "id" => true,
                "class" => got["class"].as_str().is_some_and(|s| {
                    s.split_ascii_whitespace()
                        .any(|v| v == value.as_str().unwrap())
                }),
                "contains" => got["text"]
                    .as_str()
                    .is_some_and(|s| s.contains(value.as_str().unwrap())),
                _ => got[key] == *value,
            };
            if !passed {
                bad.push(key.as_str());
            }
        }
        if !bad.is_empty() {
            issues.push(json!({"code":"scenario-assertion","step":step["step"],"tick":step["tick"],"id":expected["id"],"fields":bad,"expected":expected,"actual":got}));
        }
    }
}
