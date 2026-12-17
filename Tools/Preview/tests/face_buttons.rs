// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use serde_json::Value;
use std::{fs, path::PathBuf, process::Command};

#[test]
fn gamepad_faces_have_ink_smooth_edges_and_clear_labels() {
    let root = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..");
    let cli = std::env::var_os("VACUUS_PREVIEW_CLI")
        .map(PathBuf::from)
        .unwrap_or_else(|| {
            root.join("Intermediate/Preview")
                .join(format!("vacuus{}", std::env::consts::EXE_SUFFIX))
        });
    let out = tempfile::tempdir().unwrap();
    let data = fs::read_to_string(root.join("Web/apps/trail-console/models.json")).unwrap();
    for (doc, key, size) in [
        ("TrailConsole/bindings", "Bottom", "1280x720"),
        ("TrailConsole/bindings", "Right", "1600x900"),
        ("TrailConsole/bindings", "Left", "1920x1080"),
        ("TrailConsole/bindings", "Top", "1366x768"),
        ("RadioLog/radio", "Bottom", "1600x900"),
        ("TrailConsole/trail", "Bottom", "1280x720"),
        ("Basecamp/camp", "Bottom", "1600x900"),
    ] {
        let path = out.path().join(format!("{key}.png"));
        let mut cmd = Command::new(&cli);
        cmd.arg("preview")
            .arg(root.join(format!("Content/DevUI/{doc}.rml")))
            .args(["--input-device", "gamepad", "--size", size, "--out"])
            .arg(&path);
        if doc.ends_with("bindings") {
            let model = out.path().join("model.json");
            fs::write(
                &model,
                data.replace("FaceButton_Bottom", &format!("FaceButton_{key}")),
            )
            .unwrap();
            cmd.arg("--data").arg(&model);
        }
        let result = cmd.output().unwrap();
        assert!(
            result.status.success(),
            "{doc}: {} {}",
            String::from_utf8_lossy(&result.stdout),
            String::from_utf8_lossy(&result.stderr)
        );
        let report: Value =
            serde_json::from_slice(&fs::read(path.with_extension("json")).unwrap()).unwrap();
        let nodes = report["elements"].as_array().unwrap();
        let icon = nodes
            .iter()
            .find(|e| e["class"] == "vc-prompt-icon" && e["visible"] == true)
            .unwrap_or_else(|| panic!("{doc}: missing vector gamepad face"));
        let label = nodes
            .iter()
            .find(|e| e["class"] == "vc-prompt-label" && e["parent"] == icon["parent"])
            .unwrap();
        let [x, y, w, h] = ["x", "y", "width", "height"].map(|s| icon[s].as_f64().unwrap());
        assert!((w - h).abs() < 0.05 && w >= 22., "{doc}: {w}x{h}");
        assert!(
            label["x"].as_f64().unwrap() >= x + w + 2.,
            "{doc}: face overlaps label"
        );
        let decoder = png::Decoder::new(std::io::BufReader::new(fs::File::open(&path).unwrap()));
        let mut reader = decoder.read_info().unwrap();
        let mut bytes = vec![0; reader.output_buffer_size().unwrap()];
        let frame = reader.next_frame(&mut bytes).unwrap();
        assert_eq!(frame.color_type, png::ColorType::Rgba);
        // Sample only the top arc, away from the letter and lower bevel.
        // Count intermediate colours between the local backdrop and button face.
        let rgb = |u: i32, v: i32| {
            let start = (v as usize * frame.width as usize + u as usize) * 4;
            bytes[start..start + 3]
                .iter()
                .map(|&c| i32::from(c))
                .sum::<i32>()
        };
        let cx = (x + w / 2.).round() as i32;
        let y0 = y.floor() as i32;
        let bg = rgb(cx, y0 - 2);
        let fg = rgb(cx, y0 + (h * 0.15) as i32);
        let mut smooth = 0;
        for u in cx - (w * 0.29) as i32..=cx + (w * 0.29) as i32 {
            for v in y0 - 1..=y0 + (h * 0.20) as i32 {
                let c = rgb(u, v);
                if c > bg.min(fg) + 6 && c < bg.max(fg) - 6 {
                    smooth += 1;
                    break;
                }
            }
        }
        assert!(
            smooth >= 3,
            "{doc} {key} {size}: {smooth} blended columns (bg={bg}, face={fg})"
        );
    }
}
