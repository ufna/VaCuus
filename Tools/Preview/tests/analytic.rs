// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

use std::{fs, io::BufReader, path::PathBuf, process::Command};

fn render(link: &str, css: &str, body: &str) -> Vec<u8> {
    let dir = tempfile::tempdir().unwrap();
    let scene = format!(r#"<rml><head>{link}</head><body>{body}</body></rml>"#);
    fs::write(dir.path().join("scene.rml"), scene).unwrap();
    fs::write(dir.path().join("theme.css"), css).unwrap();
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
            "320x80",
            "--out",
            "probe.png",
            "--strict",
        ])
        .output()
        .unwrap();
    assert!(
        output.status.success(),
        "{} {}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
    let file = BufReader::new(fs::File::open(dir.path().join("probe.png")).unwrap());
    let mut reader = png::Decoder::new(file).read_info().unwrap();
    let mut rgba = vec![0; reader.output_buffer_size().unwrap()];
    let frame = reader.next_frame(&mut rgba).unwrap();
    assert_eq!(frame.color_type, png::ColorType::Rgba);
    assert_eq!((frame.width, frame.height), (320, 80));
    rgba
}

const STYLE: &str = r#"
div { position: absolute; top: 8px; width: 64px; height: 64px; box-sizing: border-box;
    background-color: #fff; border-radius: 32px; }
#ring { border: 3px #fff; background-color: transparent; }
#filled { border: 3px #f00; background-color: #00f; }
#sharp { border-radius: 0px; }
"#;
const BODY: &str = r#"<div style="left:8px"/><div id="ring" style="left:88px"/>
    <div id="filled" style="left:168px"/><div id="sharp" style="left:248px"/>"#;

#[test]
fn one_sample_circles_and_frames_match_pixel_area() {
    let rgba = render(&format!("<style>{STYLE}</style>"), "", BODY);
    // Compare every pixel to the area of its intersection with two disks.
    // The white disk, hollow border and two-color disk share an outer radius.
    for y in 0..80 {
        for x in 0..80 {
            let mut outer = 0;
            let mut inner = 0;
            for v in 0..32 {
                for u in 0..32 {
                    let dx = (x as i32 - 40) * 64 + 2 * u + 1;
                    let dy = (y as i32 - 40) * 64 + 2 * v + 1;
                    let d2 = dx * dx + dy * dy;
                    outer += i32::from(d2 <= (32_i32 * 64).pow(2));
                    inner += i32::from(d2 <= (29_i32 * 64).pow(2));
                }
            }
            let pixel = |index: usize| {
                let pos = (y * 320 + x + index * 80) * 4;
                &rgba[pos..pos + 4]
            };
            for (index, samples) in [outer, outer - inner, outer].into_iter().enumerate() {
                let expected = (samples * 255 + 512) / 1024;
                let actual = i32::from(pixel(index)[3]);
                assert!(
                    (expected - actual).abs() <= 5,
                    "shape {index}, ({x},{y}) expected {expected} got {actual}"
                );
            }
            let sharp = (8..72).contains(&x) && (8..72).contains(&y);
            assert_eq!(pixel(3)[3], if sharp { 255 } else { 0 });
        }
    }
}

#[test]
fn stylesheet_link_and_css_border_match_existing_rcss() {
    let reference = render(&format!("<style>{STYLE}</style>"), "", BODY);
    let css = STYLE
        .replace("32px", "50%")
        .replace("3px #fff", "3px solid #fff")
        .replace("3px #f00", "#f00 solid 3px")
        .replace(
            "#sharp {",
            "#filled { border-radius: calc(60% - 6.4px); } #sharp { border: 3px solid red; border: none;",
        );
    let rgba = render(r#"<link rel="stylesheet" href="theme.css"/>"#, &css, BODY);
    for (i, (a, b)) in reference.iter().zip(&rgba).enumerate() {
        assert!(a.abs_diff(*b) <= 1, "byte {i} expected {a} got {b}");
    }
}

#[test]
fn css_flex_alignment_and_asymmetric_corners() {
    let css = r#"
        section { display: flex; width: 320px; height: 80px; place-content: start end; }
        div { width: 64px; height: 64px; background: #fff; border-radius: 60px 0px 0px 0px; }
    "#;
    let rgba = render(
        r#"<link type="text/css" href="theme.css"/>"#,
        css,
        "<section><div/></section>",
    );
    let alpha = |x: usize, y: usize| rgba[(y * 320 + x) * 4 + 3];
    assert_eq!(alpha(0, 63), 0);
    assert_eq!(alpha(256, 63), 255);
    assert_eq!(alpha(319, 0), 255);
    // A single large radius may cross the centre of its box.
    assert_eq!(alpha(290, 1), 0);
    assert_eq!(alpha(290, 12), 255);
    assert!((1..255).contains(&alpha(290, 5)));
}
