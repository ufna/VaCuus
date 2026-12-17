"""Install the public UE game and its link preview after the VitePress build."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile

site = Path(__file__).resolve().parents[1]
dist = site / ".vitepress/dist"
with ZipFile(site / "expedition.zip") as game:
    game.extractall(dist)

# UE scales decoded progress by the wire size. Pages serves the executable as
# gzip parts, so the usual Brotli-or-decoded calculation counts it unpacked.
loader = dist / "play/wasm-loader.js"
script = loader.read_text(encoding="utf-8")
wire = "const wire = f => f.br || f.size;"
if script.count(wire) != 1:
    raise ValueError("Check the Unreal download progress calculation")
script = script.replace(wire, """const wire = f => f.parts?.[0]?.gzip
    ? f.parts.reduce((sum, part) => sum + part.size, 0)
    : f.br || f.size;""")
loader.write_text(script, encoding="utf-8")

page = dist / "play/index.html"
html = page.read_text(encoding="utf-8")
card = "northbound/expedition.jpg"
version = sha256((dist / card).read_bytes()).hexdigest()[:12]
image = f"https://vacuus.ufna.dev/{card}?v={version}"
title = "Northbound Expedition / VaCuus UI demo"
description = "Try the VaCuus UI plugin in Unreal Engine 5 on the web. Turn the crew, pick a route and time your boosts. Requires WebGPU."
alt = "The Northbound Expedition crew in the VaCuus Unreal Engine 5 demo."
url = "https://vacuus.ufna.dev/play/"
head = f"""
<link rel="canonical" href="{url}">
<meta name="description" content="{description}">
<meta property="og:url" content="{url}">
<meta property="og:type" content="website">
<meta property="og:site_name" content="VaCuus">
<meta property="og:title" content="{title}">
<meta property="og:description" content="{description}">
<meta property="og:image" content="{image}">
<meta property="og:image:type" content="image/jpeg">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="{alt}">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:title" content="{title}">
<meta name="twitter:description" content="{description}">
<meta name="twitter:image" content="{image}">
<meta name="twitter:image:alt" content="{alt}">
<meta name="ue-orientation" content="any">
"""
if 'name="ue-texture-sets" content="bc=texture-compression-bc;astc=texture-compression-astc"' not in html:
    raise ValueError("Publish a combined BC and ASTC stage")
html = html.replace('<meta charset="utf-8">', '<meta charset="utf-8">' + head, 1)
html = html.replace('viewport-fit=cover', 'viewport-fit=contain', 1)
html = html.replace('name="ue-mobile" content="warn"', 'name="ue-mobile" content="allow"')
html = html.replace('name="ue-browser-advice" content=""', 'name="ue-browser-advice" content="none"')
html = html.replace('href="data:,"', 'href="/mark.svg"', 1)
html = html.replace('</head>', '''<style>
:root {
  --bg: #041022; --cover-top: #102e57; --cover-bottom: #041022; --title: #f5f8ff;
  --paint: #ffd52f; --accent: #ffd52f; --done: #87fff3;
}
#cover.unsupported #art .title { top: 50%; transform: translateY(-50%); }
#cover.unsupported #cover-title { display: none; }
#cover.unsupported #error { margin: 0 auto; max-height: 83cqh; background: #071932; }
#cover.unsupported #error-text { color: #d3e2f5; }
</style>
</head>''', 1)
html = html.replace('<div class="row" id="error-fix"', '''<div class="row"><a class="button primary" href="/showcase">Explore the VaCuus showcase</a></div>
    <div class="row" id="error-fix"''', 1)
if (head not in html or 'name="ue-mobile" content="allow"' not in html or
        'viewport-fit=contain' not in html or 'href="/showcase"' not in html):
    raise ValueError("Check the Unreal page template before publishing")
page.write_text(html, encoding="utf-8")
