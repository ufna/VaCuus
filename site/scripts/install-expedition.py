"""Install the public UE game and its link preview after the VitePress build."""
from hashlib import sha256
from pathlib import Path
import re
from zipfile import ZipFile

site = Path(__file__).resolve().parents[1]
dist = site / ".vitepress/dist"
with ZipFile(site / "expedition.zip") as game:
    game.extractall(dist)

play = dist / "play"


def patch(name, before, after, count=1):
    """Refuse a new UE template until its integration points have been checked."""
    path = play / name
    script = path.read_text(encoding="utf-8")
    if script.count(before) != count:
        raise ValueError(f"Check the Unreal template in {name}: {before}")
    path.write_text(script.replace(before, after), encoding="utf-8")


# GitHub Pages assigns the same HTTP lifetime to HTML and game data. A controlled
# visit must get the latest shell. A stale 304 for a small file list can pair
# that shell with the previous executable. Leave UE's SHA-1 data cache intact.
patch("sw.js", "event.respondWith(fetch(request).then((r) => isolated(r, request)))",
      "event.respondWith(fetch(request, { cache: 'no-store' }).then((r) => isolated(r, request)))")
patch("sw.js", "const h = new Headers(response.headers);",
      """const h = new Headers(response.headers);
  if (request?.mode === 'navigate') h.set('Cache-Control', 'no-store');""")
for name, count in (("sw.js", 1), ("wasm-prewarm.js", 1), ("wasm-compat.js", 1), ("wasm-loader.js", 4)):
    patch(name, "{ cache: 'no-cache' }", "{ cache: 'no-store' }", count=count)
worker_version = sha256((play / "sw.js").read_bytes()).hexdigest()[:16]
patch("wasm-loader.js", "function swUrl() {\n  const p = new URLSearchParams();",
      f"function swUrl() {{\n  const p = new URLSearchParams();\n  p.set('v', '{worker_version}');")
patch("wasm-loader.js", "navigator.serviceWorker.register(swUrl())",
      "navigator.serviceWorker.register(swUrl(), { updateViaCache: 'none' })", count=2)
# register() can resolve with an installed worker still waiting. Binding and
# prefetching through its predecessor then racing clients.claim() can stall
# the next navigation. The engine already handles the first, uncontrolled load.
patch("wasm-loader.js", "swScope = registration.scope;", """swScope = registration.scope;
        const workers = navigator.serviceWorker;
        const expected = new URL(swUrl(), location.href).href;
        if (workers.controller && workers.controller.scriptURL !== expected) {
          await new Promise(resolve => {
            const finish = () => {
              clearTimeout(timer);
              workers.removeEventListener('controllerchange', check);
              resolve();
            };
            const check = () => { if (workers.controller?.scriptURL === expected) finish(); };
            const timer = setTimeout(finish, 15000);
            workers.addEventListener('controllerchange', check);
            check();
          });
          if (workers.controller?.scriptURL !== expected) {
            fail('The browser is still updating Expedition. Reload to try again.');
            return;
          }
        }""")

# Never uncover the empty Entry map if the engine finished but the menu failed.
patch("wasm-play.js", """          readyNow();
        }, waitMs);""", """          fail('The Expedition menu did not start. Reload to try again or explore the showcase.');
        }, waitMs);""")

# UE scales decoded progress by the wire size. Pages serves the executable as
# gzip parts, so the usual Brotli-or-decoded calculation counts it unpacked.
patch("wasm-loader.js", "const wire = f => f.br || f.size;", """const wire = f => f.parts?.[0]?.gzip
    ? f.parts.reduce((sum, part) => sum + part.size, 0)
    : f.br || f.size;""")

# Record a playable menu only after the engine has actually lifted its cover.
patch("wasm-play.js", "  lifted = true;\n  coverTo('lifted');", """  lifted = true;
  coverTo('lifted');
  window.dispatchEvent(new Event('vacuus-playable'));""")
analytics_hash = sha256((dist / "vacuus-analytics.js").read_bytes()).hexdigest()[:16]
page = play / "index.html"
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
<script type="module" src="/vacuus-analytics.js?v={analytics_hash}"></script>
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
if '-joystick' not in html:
    raise ValueError("Use -joystick to disable the default touch controls for this UI demo")


# Fingerprint the actual patched scripts, including the optional debug loader.
def script_url(match):
    name = match[1]
    return name + "?v=" + sha256((play / name).read_bytes()).hexdigest()[:16]


html = re.sub(r"""(?<=["'])(wasm-[a-z-]+\.js)(?=["'])""", script_url, html)
html = html.replace('name="ue-ready" content="engine"', 'name="ue-ready" content="game"')
html = html.replace('name="ue-ready-wait" content="60"', 'name="ue-ready-wait" content="24"')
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
        'name="ue-ready" content="game"' not in html or 'wasm-loader.js?v=' not in html or
        'viewport-fit=contain' not in html or 'href="/showcase"' not in html):
    raise ValueError("Check the Unreal page template before publishing")
page.write_text(html, encoding="utf-8")
