// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
use super::*;
use std::ffi::OsString;

#[derive(clap::Args)]
struct Input {
    /// Trusted RML document or a capture directory
    input: PathBuf,
    #[arg(long)]
    root: Option<PathBuf>,
    #[arg(long)]
    scenario: Option<PathBuf>,
    #[arg(long)]
    data: Option<PathBuf>,
    #[arg(long)]
    font: Option<PathBuf>,
    #[arg(long)]
    locale: Option<PathBuf>,
    #[arg(long)]
    size: Option<String>,
    #[arg(long)]
    frame: Option<u32>,
    #[arg(long)]
    dpi: Option<f32>,
    #[arg(long)]
    input_device: Option<String>,
}

pub(super) fn expand(args: &[OsString]) -> Result<Preview> {
    let mut a = Preview::try_parse_from(args)?;
    live::expand(&mut a, args)?;
    Ok(a)
}

impl Input {
    fn args(&self, image: &Path) -> Vec<OsString> {
        let mut args = vec![
            "preview".into(),
            self.input.as_os_str().to_owned(),
            "--out".into(),
            image.as_os_str().to_owned(),
        ];
        for (flag, value) in [
            ("--root", &self.root),
            ("--scenario", &self.scenario),
            ("--data", &self.data),
            ("--font", &self.font),
            ("--locale", &self.locale),
        ] {
            if let Some(path) = value {
                args.extend([OsString::from(flag), path.as_os_str().to_owned()]);
            }
        }
        for (flag, value) in [
            ("--size", self.size.clone()),
            ("--frame", self.frame.map(|v| v.to_string())),
            ("--dpi", self.dpi.map(|v| v.to_string())),
            ("--input-device", self.input_device.clone()),
        ] {
            if let Some(value) = value {
                args.extend([OsString::from(flag), value.into()]);
            }
        }
        args
    }
}

fn capture(a: Preview, worker: &mut Option<server::Worker>) -> Result<Value> {
    let mut capture = Capture::new(a)?;
    let result = capture.render(Some(worker))?;
    ensure!(
        result["ok"] == true,
        "replay failed: issues {} diagnostics {}",
        result["issues"],
        result["diagnostics"]
    );
    Ok(serde_json::from_slice(&fs::read(
        capture.output.with_extension("json"),
    )?)?)
}

fn scenario_steps(path: &Path) -> Result<(Vec<Value>, u32)> {
    let (_, ticks) = scenario::load(path)?;
    Ok((serde_json::from_slice(&fs::read(path)?)?, ticks))
}

#[derive(Parser)]
#[command(
    about = "Generate scenario assertions from a trusted offline replay, then verify them on a fresh replay"
)]
pub(super) struct Expect {
    #[command(flatten)]
    input: Input,
    /// New scenario JSON. Existing files are never replaced.
    #[arg(long, short)]
    out: PathBuf,
    /// Limit observations to this public element ID (repeatable)
    #[arg(long)]
    target: Vec<String>,
    /// Generate assertions for the final state only
    #[arg(long)]
    final_only: bool,
}

impl Expect {
    fn augment(
        &self,
        script: Vec<Value>,
        ticks: u32,
        report: &Value,
    ) -> Result<(Vec<Value>, usize)> {
        let snapshots = report["observations"]
            .as_array()
            .context("missing observations, update both Preview binaries")?;
        ensure!(!snapshots.is_empty(), "no state snapshots");
        for id in &self.target {
            ensure!(
                snapshots
                    .iter()
                    .any(|frame| frame["state"].get(id).is_some()),
                "unavailable or protected target {id}"
            );
        }
        let mut result = Vec::new();
        let mut cursor = 0;
        let mut added = 0;
        let mut previous = &snapshots[0]["state"];
        for snapshot in snapshots {
            let at = snapshot["before"]
                .as_i64()
                .context("missing observation index")?;
            let end = at < 0;
            let position = if end { script.len() } else { at as usize };
            ensure!(
                position >= cursor && position <= script.len(),
                "invalid replay order"
            );
            result.extend_from_slice(&script[cursor..position]);
            cursor = position;
            let current = &snapshot["state"];
            if !end && self.final_only {
                continue;
            }
            if end {
                let frame = report["frame"].as_u64().unwrap_or_default();
                if frame > ticks.into() {
                    result.push(json!({"wait":frame-u64::from(ticks)}));
                }
            }
            let mut ids = std::collections::BTreeSet::new();
            for state in [previous, current] {
                ids.extend(state.as_object().context("bad observation state")?.keys());
            }
            for id in ids {
                if !self.target.is_empty() && !self.target.contains(id) {
                    continue;
                }
                let old = &previous[id];
                let new = &current[id];
                let explicit = end && !self.target.is_empty();
                let visible = new["visible"] == true;
                let mut expected = json!({"id":id,"visible":visible});
                if visible {
                    if new["focused"] == true && (explicit || old["focused"] != true) {
                        expected["focused"] = json!(true);
                    }
                    for key in ["text", "disabled"] {
                        if !new[key].is_null() && (explicit || new[key] != old[key]) {
                            expected[key] = new[key].clone();
                        }
                    }
                    if new["class"] != old["class"] {
                        let before = old["class"].as_str().unwrap_or("");
                        if let Some(token) = new["class"]
                            .as_str()
                            .unwrap_or("")
                            .split_ascii_whitespace()
                            .find(|token| !before.split_ascii_whitespace().any(|old| old == *token))
                        {
                            expected["class"] = json!(token);
                        }
                    }
                }
                if !explicit
                    && expected.as_object().unwrap().len() == 2
                    && (old["visible"] == true) == visible
                {
                    continue;
                }
                // Leave existing assertions intact. Never duplicate an assertion
                // already present at exactly this boundary.
                if script
                    .get(position)
                    .is_some_and(|s| s["expect"]["id"] == *id)
                {
                    continue;
                }
                result.push(json!({"expect":expected}));
                added += 1;
            }
            previous = current;
        }
        ensure!(
            added > 0,
            "no changed public controls. Choose an explicit --target for a stable final assertion"
        );
        ensure!(
            result.len() <= 512,
            "generated scenario exceeds 512 steps. Limit --target or use --final-only"
        );
        Ok((result, added))
    }

    pub(super) fn run(self) -> Result<bool> {
        ensure!(!self.out.exists(), "output already exists");
        let dir = tempfile::tempdir()?;
        let raw = self.input.args(&dir.path().join("candidate.png"));
        let mut a = expand(&raw)?;
        a.observe = true;
        let (script, ticks) = scenario_steps(
            a.scenario
                .as_deref()
                .context("provide a recording folder or --scenario")?,
        )?;
        let mut worker = None;
        let observed = capture(a, &mut worker)?;
        let (sequence, count) = self.augment(script, ticks, &observed)?;
        let parent = self
            .out
            .parent()
            .filter(|p| !p.as_os_str().is_empty())
            .unwrap_or(Path::new("."));
        fs::create_dir_all(parent)?;
        let mut candidate = NamedTempFile::new_in(parent)?;
        serde_json::to_writer(&mut candidate, &sequence)?;
        candidate.flush()?;
        let mut check = expand(&raw)?;
        check.scenario = Some(candidate.path().to_path_buf());
        let verified = capture(check, &mut worker)?;
        candidate.persist_noclobber(&self.out)?;
        println!(
            "{}",
            json!({"ok":true,"scenario":self.out,"assertionsAdded":count,"steps":sequence.len(),"frame":verified["frame"],"verified":true})
        );
        Ok(true)
    }
}

#[derive(Parser)]
#[command(about = "Explore focus and activation routes on trusted offline screens")]
pub(super) struct Explore {
    #[command(flatten)]
    input: Input,
    /// New or empty output directory
    #[arg(long, short)]
    out: PathBuf,
    /// Traversal keys. Default Tab and Shift+Tab or the four gamepad directions
    #[arg(long,value_delimiter=',',value_parser=["tab","shift+tab","left","right","up","down","escape","back","home","end"])]
    keys: Vec<String>,
    /// Maximum number of distinct focus states per case
    #[arg(long,default_value_t=48,value_parser=clap::value_parser!(u32).range(1..=256))]
    max_states: u32,
    /// Number of activation transitions to follow from the initial screen
    #[arg(long,default_value_t=1,value_parser=clap::value_parser!(u32).range(0..=8))]
    depth: u32,
    /// Follow only these controls for screen changes (repeatable)
    #[arg(long)]
    follow: Vec<String>,
    /// Exempt this control or subtree from navigation checks (repeatable)
    #[arg(long)]
    ignore: Vec<String>,
    /// Wait these many ticks after a traversal key or activation
    #[arg(long,default_value_t=2,value_parser=clap::value_parser!(u32).range(0..=120))]
    settle: u32,
}

#[derive(Clone, Eq, PartialEq, Ord, PartialOrd)]
struct Screen {
    controls: Vec<String>,
    focusable: Vec<String>,
    active: Vec<String>,
}

struct State {
    screen: usize,
    focus: String,
    sequence: Vec<Value>,
    depth: u32,
    image: PathBuf,
}

impl Explore {
    fn screen(&self, report: &Value) -> Result<(Screen, String)> {
        let nodes = report["elements"]
            .as_array()
            .context("missing element tree")?;
        let mut screen = Screen {
            controls: vec![],
            focusable: vec![],
            active: vec![],
        };
        let mut focus = String::new();
        let size = &report["size"];
        for (i, n) in nodes.iter().enumerate() {
            if n["focusable"] != true
                && !matches!(
                    n["tag"].as_str(),
                    Some("button" | "input" | "select" | "textarea" | "a")
                )
                && !matches!(
                    n["role"].as_str(),
                    Some(
                        "button"
                            | "tab"
                            | "link"
                            | "menuitem"
                            | "checkbox"
                            | "switch"
                            | "radio"
                            | "option"
                    )
                )
            {
                continue;
            }
            let edge = |v: &Value, key: &str| v[key].as_f64().unwrap_or_default();
            let x = edge(n, "x");
            let y = edge(n, "y");
            let mut l = x.max(0.);
            let mut t = y.max(0.);
            let mut r = (x + edge(n, "width")).min(size[0].as_f64().unwrap_or_default());
            let mut b = (y + edge(n, "height")).min(size[1].as_f64().unwrap_or_default());
            let mut skip = n["type"] == "hidden";
            let mut cursor = Some(i);
            while let Some(k) = cursor {
                let p = &nodes[k];
                if p["visible"] != true
                    || p["disabled"] == true
                    || p["aria-disabled"] == "true"
                    || p["aria-hidden"] == "true"
                    || p["exploreIgnore"] == true
                    || p["id"]
                        .as_str()
                        .is_some_and(|id| self.ignore.iter().any(|a| a == id))
                {
                    skip = true;
                    break;
                }
                if !p["clipX"].is_null() {
                    l = l.max(edge(p, "x"));
                    r = r.min(edge(p, "x") + edge(p, "width"));
                }
                if !p["clipY"].is_null() {
                    t = t.max(edge(p, "y"));
                    b = b.min(edge(p, "y") + edge(p, "height"));
                }
                cursor = p["parent"]
                    .as_f64()
                    .filter(|v| *v >= 0. && *v < k as f64)
                    .map(|v| v as usize);
            }
            if skip || r <= l || b <= t {
                continue;
            }
            let id = n["id"]
                .as_str()
                .map(str::to_string)
                .unwrap_or_else(|| format!("@element-{i}"));
            if n["ownsFocus"] == true {
                focus = id.clone();
            }
            if n["focusable"] == true {
                screen.focusable.push(id.clone());
            }
            if n["aria-pressed"] == "true" || n["aria-checked"] == "true" {
                screen.active.push(id.clone());
            }
            screen.controls.push(id);
        }
        Ok((screen, focus))
    }

    fn traverse(&self, job: &batch::Job, dir: &Path) -> Result<Value> {
        let raw = &job.args;
        let base = expand(raw)?;
        let keys = if !self.keys.is_empty() {
            self.keys.clone()
        } else if base.input_device == "gamepad" {
            ["up", "down", "left", "right"].map(str::to_owned).to_vec()
        } else {
            vec!["tab".into(), "shift+tab".into()]
        };
        let mut prefix = vec![];
        let mut ticks = 0;
        if let Some(path) = &base.scenario {
            (prefix, ticks) = scenario_steps(path)?;
        }
        if ticks < base.frame || prefix.is_empty() {
            prefix.push(json!({"wait":base.frame-ticks}));
        }
        let scratch = tempfile::tempdir_in(dir)?;
        let candidate = scratch.path().join("frame.png");
        let script = scratch.path().join("path.json");
        let mut worker = None;
        let mut screens: Vec<Screen> = vec![];
        let mut states: Vec<State> = vec![];
        let mut graph: Vec<Vec<usize>> = vec![];
        let mut edges = Vec::new();
        let mut findings = Vec::new();
        let mut incomplete = false;
        let mut pending =
            std::collections::VecDeque::from([(None::<usize>, Value::Null, prefix, 0)]);
        // Each branch starts from the same fixture in a fresh document and VM.
        // Reusing the renderer avoids creating a new GL context for every key.
        while let Some((from, action, sequence, depth)) = pending.pop_front() {
            let mut a = expand(raw)?;
            a.out = candidate.clone();
            a.explore = true;
            a.expect.clear();
            a.stable.clear();
            a.layout = false;
            a.a11y = false;
            a.locale = base.locale.clone();
            if !sequence.is_empty() {
                fs::write(&script, serde_json::to_vec(&sequence)?)?;
                a.scenario = Some(script.clone());
            }
            let report = capture(a, &mut worker)?;
            let (screen, focus) = self.screen(&report)?;
            let sid = screens
                .iter()
                .position(|old| *old == screen)
                .unwrap_or(screens.len());
            let index = states
                .iter()
                .position(|s| s.screen == sid && s.focus == focus)
                .unwrap_or(states.len());
            if index == states.len() {
                if index >= self.max_states as usize {
                    incomplete = true;
                    break;
                }
                if sid == screens.len() {
                    screens.push(screen);
                }
                let image = dir.join(format!("{}-state-{index}.png", job.key));
                fs::copy(&candidate, &image)?;
                fs::write(image.with_extension("json"), serde_json::to_vec(&sequence)?)?;
                states.push(State {
                    screen: sid,
                    focus: focus.clone(),
                    sequence: sequence.clone(),
                    depth,
                    image,
                });
                graph.push(vec![]);
                let mut next = keys
                    .iter()
                    .map(|k| (json!({"key":k}), depth))
                    .collect::<Vec<_>>();
                if depth < self.depth
                    && !focus.is_empty()
                    && !focus.starts_with("@element-")
                    && (self.follow.is_empty() || self.follow.contains(&focus))
                    && report["elements"].as_array().unwrap().iter().any(|n| {
                        n["id"] == focus
                            && (matches!(n["tag"].as_str(), Some("button" | "a"))
                                || matches!(
                                    n["role"].as_str(),
                                    Some("tab" | "button" | "menuitem" | "link")
                                )
                                || self.follow.contains(&focus))
                    })
                {
                    next.push((json!({"activate":focus}), depth + 1));
                }
                for (event, level) in next {
                    let mut path = sequence.clone();
                    path.push(event.clone());
                    if self.settle > 0 {
                        path.push(json!({"wait":self.settle}));
                    }
                    pending.push_back((Some(index), event, path, level));
                }
            }
            if let Some(source) = from {
                if action.get("key").is_some() {
                    graph[source].push(index);
                }
                edges.push(json!({"from":source,"to":index,"action":action}));
            }
        }
        if incomplete {
            findings.push(json!({"code":"exploration-incomplete","limit":self.max_states,"suggestion":"Increase --max-states or restrict activation with --follow or --depth."}));
        } else {
            for (sid, screen) in screens.iter().enumerate() {
                let visited = states
                    .iter()
                    .enumerate()
                    .filter(|(_, s)| s.screen == sid)
                    .collect::<Vec<_>>();
                let first = visited[0].1;
                for id in &screen.controls {
                    if !visited.iter().any(|(_, s)| s.focus == *id) {
                        findings.push(json!({"code":"unreachable-control","screen":sid,"id":id,"image":first.image,
                            "focusable":screen.focusable.contains(id),"suggestion":"Check tab-index, disabled ancestors and directional links for the selected input device."}));
                    }
                }
                // A trap is a closed navigation component that excludes another
                // eligible target. Activation is not a navigation escape route.
                let mut reported = HashSet::new();
                for &(origin, state) in &visited {
                    if state.focus.is_empty() {
                        continue;
                    }
                    let mut reached = std::collections::BTreeSet::new();
                    let mut stack = vec![origin];
                    while let Some(i) = stack.pop() {
                        if reached.insert(i) {
                            stack.extend(graph[i].iter().copied());
                        }
                    }
                    if reached.iter().any(|&i| states[i].screen != sid) {
                        continue;
                    }
                    let group = reached
                        .iter()
                        .map(|&i| states[i].focus.clone())
                        .filter(|s| !s.is_empty())
                        .collect::<Vec<_>>();
                    if !screen.focusable.iter().any(|id| !group.contains(id)) {
                        continue;
                    }
                    // Report the sink once, not every path leading into it.
                    if !reached.iter().all(|&i| {
                        let mut seen = HashSet::new();
                        let mut queue = vec![i];
                        while let Some(n) = queue.pop() {
                            if seen.insert(n) {
                                queue.extend(graph[n].iter().copied());
                            }
                        }
                        seen.contains(&origin)
                    }) {
                        continue;
                    }
                    if reported.insert(group.clone()) {
                        findings.push(json!({"code":"focus-trap","screen":sid,"ids":group,"image":state.image,"scenario":state.image.with_extension("json"),
                            "suggestion":"Provide an exit key or connect this focus group to the other visible controls."}));
                    }
                }
            }
        }
        let state_rows = states
            .iter()
            .enumerate()
            .map(|(i, s)| {
                json!({"state":i,"screen":s.screen,"focus":s.focus,"depth":s.depth,
            "steps":s.sequence.len(),"scenario":s.image.with_extension("json"),"image":s.image})
            })
            .collect::<Vec<_>>();
        let screen_rows = screens
            .iter()
            .enumerate()
            .map(|(i, s)| json!({"screen":i,"controls":s.controls,"active":s.active}))
            .collect::<Vec<_>>();
        Ok(
            json!({"case":job.key,"ok":findings.is_empty(),"keys":keys,"states":state_rows,"screens":screen_rows,"edges":edges,"findings":findings}),
        )
    }

    pub(super) fn run(self) -> Result<bool> {
        let dir = std::env::current_dir()?.join(&self.out);
        let image = dir.join("screen.png");
        let args = self.input.args(&image);
        let jobs = if self
            .input
            .input
            .extension()
            .is_some_and(|s| s.eq_ignore_ascii_case("json"))
        {
            ensure!(args.len() == 4, "set document options in the matrix");
            batch::Batch::try_parse_from([
                OsString::from("batch"),
                self.input.input.clone().into_os_string(),
                "--out".into(),
                dir.clone().into_os_string(),
            ])?
            .expand()?
        } else {
            vec![batch::Job {
                key: "screen".into(),
                size: expand(&args)?.size,
                args,
                image,
            }]
        };
        new_directory(&dir)?;
        let mut cases = Vec::new();
        for job in &jobs {
            cases.push(
                self.traverse(job, &dir).unwrap_or_else(
                    |e| json!({"case":job.key,"ok":false,"error":format!("{e:#}")}),
                ),
            );
        }
        let report = dir.join("explore.json");
        let ok = cases.iter().all(|s| s["ok"] == true);
        let result = json!({"ok":ok,"report":report,"cases":cases});
        fs::write(&report, serde_json::to_vec_pretty(&result)?)?;
        println!("{result}");
        Ok(ok)
    }
}
