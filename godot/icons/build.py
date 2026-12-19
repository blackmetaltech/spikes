#!/usr/bin/env python3
"""Build every Spike icon from one geometry: python3 godot/icons/build.py
Needs: pip install cairosvg pillow. Writes the SVGs next to this file and the
PNG/ICO/ICNS files Godot's exporters and the site read. Edit the geometry here, not the outputs."""
import io
import math
import shutil
from pathlib import Path

import cairosvg
from PIL import Image

HERE = Path(__file__).resolve().parent
BRAND = HERE.parent / "assets" / "brand"
SITE = HERE.parent.parent / "site" / "assets"

BONE, CYAN = "#ece6da", "#39c6f0"
DEFS = f"""<defs>
<linearGradient id="bone" gradientUnits="userSpaceOnUse" x1="0" y1="90" x2="0" y2="760"><stop offset="0" stop-color="#f8f4ea"/><stop offset=".55" stop-color="#ddd6c8"/><stop offset="1" stop-color="#989287"/></linearGradient>
<linearGradient id="ion" gradientUnits="userSpaceOnUse" x1="0" y1="620" x2="0" y2="940"><stop offset="0" stop-color="#1f86b4"/><stop offset=".5" stop-color="{CYAN}"/><stop offset="1" stop-color="#8fe6ff"/></linearGradient>
<radialGradient id="bg" cx=".5" cy=".4" r=".78"><stop offset="0" stop-color="#17212a"/><stop offset=".6" stop-color="#090c10"/><stop offset="1" stop-color="#000"/></radialGradient>
<radialGradient id="glow" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="{CYAN}" stop-opacity=".5"/><stop offset="1" stop-color="{CYAN}" stop-opacity="0"/></radialGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#6f7780"/><stop offset="1" stop-color="#20252b"/></linearGradient>
</defs>"""
# All geometry is on a 1024 grid, motif centred on (512, 512).
TILE = ('<rect x="32" y="32" width="960" height="960" rx="216" fill="url(#bg)"/>'
        '<rect x="38" y="38" width="948" height="948" rx="210" fill="none" stroke="url(#rim)" stroke-width="12"/>')
GLOW = '<circle cx="512" cy="760" r="330" fill="url(#glow)"/>'
# Right-hand dendrites as (root, tip, root width); each tapers to a point and is mirrored about x=512.
LIMBS = [((512, 400), (752, 150), 78), ((640, 268), (836, 330), 40), ((512, 250), (628, 84), 46),  # apical tuft
         ((600, 590), (886, 664), 84), ((742, 628), (858, 498), 40), ((700, 630), (812, 800), 44)]  # basal skirt
BEAD_Y = 806  # the spike travelling down the axon


def thorn(p0, p1, w0, w1=0):
    """A straight limb from p0 to p1 that tapers from w0 to w1."""
    (x0, y0), (x1, y1) = p0, p1
    d = math.hypot(x1 - x0, y1 - y0)
    nx, ny = -(y1 - y0) / d, (x1 - x0) / d
    pts = [(x0 + nx * w0 / 2, y0 + ny * w0 / 2), (x1 + nx * w1 / 2, y1 + ny * w1 / 2),
           (x1 - nx * w1 / 2, y1 - ny * w1 / 2), (x0 - nx * w0 / 2, y0 - ny * w0 / 2)]
    return "M" + " ".join(f"{x:.1f} {y:.1f}" for x, y in pts) + "Z"


def neuron(fill):
    """The pyramidal cell: apical trunk, triangular soma, thorned dendrites."""
    ds = [thorn((512, 500), (512, 70), 116, 10), "M512 300 690 640H334Z"]
    for a, b, w in LIMBS:
        for s in (1, -1):
            ds.append(thorn((512 + s * (a[0] - 512), a[1]), (512 + s * (b[0] - 512), b[1]), w, 4))
    return "".join(f'<path d="{d}" fill="{fill}" stroke="{fill}" stroke-width="20" stroke-linejoin="round"/>' for d in ds)


def axon(fill, core="#eafaff"):
    """The axon with one spike on its way down."""
    return (f'<path d="M512 650V936" stroke="{fill}" stroke-width="56" stroke-linecap="round" fill="none"/>'
            f'<circle cx="512" cy="{BEAD_Y}" r="82" fill="{fill}"/><circle cx="512" cy="{BEAD_Y}" r="40" fill="{core}"/>')


def motif():
    return axon("url(#ion)") + neuron("url(#bone)")


def mono():
    """White-on-black luminance art; main() turns luminance into alpha (Android themed icons read alpha only)."""
    return '<rect width="1024" height="1024" fill="#000"/>' + axon("#fff", core="#000") + neuron("#fff")


def flat():
    """The favicon: no gradients, so it stays crisp at 16 px."""
    return ('<rect x="32" y="32" width="960" height="960" rx="216" fill="#0b0e12"/>'
            + axon(CYAN) + neuron(BONE))


def svg(body, size=1024, defs=True):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {size} {size}" width="{size}" height="{size}">'
            f'{DEFS if defs else ""}{body}</svg>\n')


def scaled(body, k, size=1024):
    """Scale a 1024-grid body by k about its centre and recentre it on a size x size canvas."""
    c = size / 2
    return f'<g transform="translate({c} {c}) scale({k}) translate(-512 -512)">{body}</g>'


# Adaptive layers are 432 px; launchers only guarantee the central 66% (a 285 px circle).
# The motif's farthest point (the axon's round end) is 452 grid units from centre; it is fitted
# to 62% so the dendrite tips and the axon keep clear air inside a circular mask.
SAFE = 0.62 * 432 / 2 / 452
FILES = {
    "icon.svg": svg(TILE + GLOW + motif()),
    "adaptive_foreground.svg": svg(scaled(motif(), SAFE, 432), 432),
    "adaptive_background.svg": svg('<rect width="432" height="432" fill="url(#bg)"/>' + scaled(GLOW, SAFE * 1.25, 432), 432),
    "adaptive_monochrome.svg": svg('<rect width="432" height="432" fill="#000"/>' + scaled(mono(), SAFE, 432), 432, defs=False),
    "favicon.svg": svg(flat(), defs=False),
}


def png(name, size):
    data = cairosvg.svg2png(bytestring=FILES[name].encode(), output_width=size, output_height=size)
    return Image.open(io.BytesIO(data)).convert("RGBA")


def main():
    for name, text in FILES.items():
        (HERE / name).write_text(text)
    for d in (HERE / "android", HERE / "png", BRAND, SITE):
        d.mkdir(parents=True, exist_ok=True)
    master = png("icon.svg", 1024)
    master.save(BRAND / "icon.png")
    master.save(BRAND / "icon.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    master.save(BRAND / "icon.icns")
    for s in (48, 96, 192, 256, 512):
        png("icon.svg", s).save(HERE / "png" / f"icon_{s}.png")
    png("icon.svg", 192).save(HERE / "android" / "main_192x192.png")
    png("adaptive_foreground.svg", 432).save(HERE / "android" / "adaptive_foreground_432x432.png")
    png("adaptive_background.svg", 432).convert("RGB").save(HERE / "android" / "adaptive_background_432x432.png")
    lum = png("adaptive_monochrome.svg", 432).convert("L")
    white = Image.new("RGBA", (432, 432), (255, 255, 255, 0))
    white.putalpha(lum)
    white.save(HERE / "android" / "adaptive_monochrome_432x432.png")
    shutil.copyfile(HERE / "favicon.svg", SITE / "favicon.svg")
    png("icon.svg", 180).save(SITE / "icon-180.png")


if __name__ == "__main__":
    main()
