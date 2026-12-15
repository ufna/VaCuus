# /// script
# dependencies = ["fonttools[woff]==4.69.1"]
# ///
"""Run with uv run site/scripts/subset-fonts.py when the source fonts change.

Vite inlines these WOFF2 files in the initial stylesheet. The normal site build
uses the checked-in subsets and needs neither Python nor a font service.
"""

from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

site = Path(__file__).resolve().parents[1]
output = site / ".vitepress/theme/fonts"
output.mkdir(exist_ok=True)
characters = "".join(map(chr, range(32, 127))) + "\u00a0§©«µ·»×èé–—‘’“”…›→−"

for source, name in [
    ("archivo-latin", "archivo"),
    ("barlow-condensed-black-italic", "barlow"),
    ("plexmono-400-latin", "mono-400"),
    ("plexmono-600-latin", "mono-600"),
]:
    font = TTFont(site / "public/fonts" / f"{source}.woff2", recalcTimestamp=False)
    if name == "archivo":
        # The docs also use 108% and 114% width for headings and navigation.
        instantiateVariableFont(font, {"wdth": (100, 114)}, inplace=True)
    options = subset.Options()
    options.hinting = False
    if name == "barlow":
        # Northbound's altimeter requests tabular-nums. FontTools drops the
        # equal-width alternates by default even though it keeps digits 0–9.
        options.layout_features.append("tnum")
    cutter = subset.Subsetter(options)
    cutter.populate(text=characters)
    cutter.subset(font)
    font.save(output / f"{name}.woff2")
