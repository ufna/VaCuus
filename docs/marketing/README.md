# Marketing art: what exists, where it comes from, how to re-make it

Repo-only. Every image below is derived from something in this repository, and every one that
states a fact says where the fact lives — the rule the epic (VaCuus-gmv) set after the 227-test
badge outlived the number it showed.

## Brand — `docs/marketing/brand/`

| File | What | Made by |
| --- | --- | --- |
| `vacuus-wordmark-dark.svg` | "VaCuus" for dark backgrounds — ink `#e7edf5`, C `#ffb43c` | `Tools/gen_brand_svg.py` |
| `vacuus-wordmark-light.svg` | the same for light backgrounds — ink `#14181d`, C `#d98c14` | `Tools/gen_brand_svg.py` |
| `vacuus-mark.svg` | square "Vc" mark on the favicons' dark tile | `Tools/gen_brand_svg.py` |

All three are Archivo outlines, shaped with HarfBuzz from `site/public/fonts/archivo-latin.woff2`
at the settings the site's CSS uses for the live wordmark (`.vc-wordmark`: wght 800,
font-stretch 116%, letter-spacing −0.035em). The mark is set at wght 900 / wdth 75 to match the
favicons it was measured from. Why outlines rather than `<text>`: an `<img>`-loaded SVG cannot
fetch a web font, so live text would render in the viewer's fallback sans. The script's header
has the rest.

```bash
pip install fonttools brotli uharfbuzz     # once, in any venv
python3 Tools/gen_brand_svg.py
```

**Exported from the mark:** `Resources/Icon128.png`, the icon Edit → Plugins shows (it ships in
the package; replaced the older cyan "Va" circle on 2026-10-12):

```bash
rsvg-convert -w 128 -h 128 docs/marketing/brand/vacuus-mark.svg -o Resources/Icon128.png
# then TinyPNG, docs/dev/site-images.md
```

The site favicons (`site/public/favicon-*.png`, `apple-touch-icon.png`) are this same design,
rendered earlier from live text; they have not been re-exported from the SVG.

## Release announcements

[VaCuus 2.4.0 announcement drafts](2026-12-17-mit-launch.md) cover the MIT grant,
the playable WebGPU demo and optional support.

The [VaCuus 1.7.0 banner](releases/VaCuus-1.7.0-social.png) is a 1672 × 941 PNG
for social posts. ImageGen used the Northbound Fab cover and the
[showcase card](../../site/public/northbound/share.jpg) as references.
The [generation prompt](releases/VaCuus-1.7.0-social-prompt.txt) accompanies the image.

## Link previews

`docs/marketing/src/social-preview.html` renders the Northbound artwork from the site's
local fonts and game assets. The demo variant uses a frame of the cable car from UE 5.9.

| Destination | Image | Pixels |
| --- | --- | --- |
| VaCuus site and documentation | `site/public/og.jpg` | 1200 × 630 |
| `/showcase` | `site/public/northbound/share.jpg` | 1200 × 630 |
| GitHub repository | `docs/marketing/social-preview.png` | 1280 × 640 |

Run the generator from the repository root with Playwright and Chromium installed.
`PLAYWRIGHT_MODULE` and `CHROMIUM_EXECUTABLE` can select an existing installation.
The template runs offline.

```bash
node Tools/gen_site_card.mjs --all
```

Pass a file path in place of `--all` for a single preview of the main card. Before committing,
compress the generated images as described in [site-images.md](../dev/site-images.md).
Run `npm run --prefix site build` after compression. The production build derives the
Open Graph and Twitter image URLs from the final JPEG hashes. For the GitHub preview,
upload the PNG separately under Settings → General → Social preview.

## README images — `docs/marketing/readme/`

| File | What | Made by |
| --- | --- | --- |
| `threads.svg` | one UI frame across the three threads | hand-written; restates CLAUDE.md "Architecture Overview" |
| `vault.webp` | Niagara refraction over the reward strip | Frame at 3.53 seconds of `site/public/northbound/aurora-vault.mp4`, also used for the site poster |
| `refhud.webp` | the hero, full frame | `Tools/gen_readme_shots.sh` |
| `m2demo.webp`, `world.webp`, `glass.webp`, `deco.webp`, `vectors.webp` | full-frame previews | `Tools/gen_readme_shots.sh` |
| `material-box.webp` | full material lab with nine-slice comparison | `Tools/gen_readme_shots.sh` |

Sources are the site's 1920×1080 headless captures in `site/public/shots/`; the feature rows
link to those full frames. Keep each entire frame so the titles, controls and comparison panels remain visible.

**Relative paths, WebP.** README.md links every image by relative path, so it renders on any
branch with no deploy step. Rasters are WebP rather than PNG because `*.png` is a Git LFS
pattern here and LFS bills each download — and a README image is downloaded on every view;
`*.webp` stays an ordinary blob. The cost is in the package:
README.md ships there (`Config/FilterPlugin.ini`, `/README.md`) and `docs/marketing/` does not
(only `docs/buyer/` ships, `Tools/fab_inventory.sh`), so the packaged copy shows alt text.

The hero shows Northbound. The Shipping results in the README use the earlier
`vacuus.RefHud baseline` layout. Both runs are in `docs/buyer/perf-guide.md`. The status blockquote is the release-time edit, as before; the release badge
reads the latest GitHub release by itself, and the Unreal Engine badge carries the engine list,
so a new engine means editing the badge too.

## Repository metadata

Set with `gh repo edit`, not stored anywhere in the tree — so this is the record of what it
should say:

- **Description:** Game UI in HTML/CSS for Unreal Engine, rendered off the game thread —
  RmlUi + QuickJS on a dedicated UI thread. Windows, macOS, Linux, Android and iOS.
- **Website:** https://vacuus.ufna.dev/
- **Topics:** unreal-engine, ue5, unreal-engine-plugin, ue5-plugin, game-ui, hud, user-interface,
  webui, html, css, rmlui, quickjs, gamedev, game-development, cpp, multithreading, ai-coding

## Northbound captures

Run one command per offscreen game session with `-ForceRes -resx=1920 -resy=1080`.
Use the empty map `/Engine/Maps/Entry` for the two alpine variants to avoid
occlusion by level geometry. Their scenery is a second world panel. To see the
current level behind the UI, omit `alpine`. The two glass variants both pan the
camera. The material shaders need to finish compiling before capture.

| Image | Console commands for `-ExecCmds` |
| --- | --- |
| refhud | `vacuus.RefHud, vacuus.RefHud.Count 2, vacuus.M5Glass.Shot 9.35` |
| m2demo | `vacuus.M2Demo, vacuus.M5Glass.Shot 2.25` |
| world | `vacuus.M5World alpine, vacuus.WorldDemo.Shot 10.3` |
| glass | `vacuus.M5Glass alpine, vacuus.M5Glass.Shot 5.1` |
| deco | `vacuus.M5Deco, vacuus.M5Glass.Shot 2.25` |
| material-box | `vacuus.M5MatSpike, vacuus.M5Glass.Shot 4.25` |
| vectors | `vacuus.VectorDemo, vacuus.M5Glass.Shot 2.25` |

`vacuus.M5Glass.Shot` schedules a delayed UI capture for any of the screen
demos. Keep the uncompressed frames outside the repository. Run
`SHOTS_DIR=/path/to/frames bash Tools/gen_readme_shots.sh` for the full-frame
README WebPs. Compress the PNGs with TinyPNG before copying to
`site/public/shots` and publishing the matching Fab stills.

## Material Lab

The site uses an Unreal Engine 5.9 capture of `vacuus.Feature lab` at 1920×1080.
Record all six five-second samples, stepping both material Time and the UI clock
by 1/60 s per output frame. Encode 1,800 frames in H.264 with a one-second GOP,
YUV 4:2:0 and fast start. Keep the 1080p download and the 960×540 inline version
in `site/public/northbound` as `lab.mp4` and `lab-inline.mp4`. Check the six seek
buttons on the home page against the captured order after any edits to the tour.

Use a frame from the first second for `site/public/features/lab.webp` and
`docs/marketing/readme/lab.webp`. Capture `vacuus.Feature prism, vacuus.M5Glass.Shot 3.2`
for `site/public/features/prism.webp`. The two gallery thumbnails are 768×432.
Serve the repository root locally and capture `docs/fab/src/card-materials.html`
at 1920×1080 after the fonts load for the matching Fab card.
