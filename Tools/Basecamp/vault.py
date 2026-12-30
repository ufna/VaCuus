"""Rebuild the Northbound reward chest with python3 Tools/Basecamp/vault.py."""

import base64
import json
from math import cos, sin, pi
from pathlib import Path
import struct
import zlib

OUT = Path(__file__).resolve().parents[2] / "Content/DevUI/Features/vault.mesh.json"
INK, EDGE, NAVY, INDIGO = 0x14142D, 0x2B2647, 0x2C3871, 0x4259AE
DARK, BRONZE, GOLD, CREAM = 0x73384B, 0xC56730, 0xFFB63B, 0xFFF4AE
ICE, CYAN, BLUE, DEEP = 0xEDFFFF, 0x45F9FF, 0x1386EF, 0x27379C
pieces = []
data = bytearray()


def finish(name, pivot=(0, 0, 0)):
    assert len(data) % 27 == 0 and 0 < len(data) <= 4096 * 27
    pieces.append(dict(name=name, pivot=pivot, faces=len(data) // 27,
                       vertices=base64.b64encode(zlib.compress(data, 9)).decode()))
    data.clear()


def face(points, colour, normal, gain=1):
    """Orient the face for Unreal and bake the key light into linear RGB8."""
    a, b, c = points[:3]
    x, y, z = (u - v for u, v in zip(c, a))
    i, j, k = (u - v for u, v in zip(b, a))
    n = (y*k - z*j, z*i - x*k, x*j - y*i)
    if sum(u*v for u, v in zip(normal, n)) < 0:
        points = points[::-1]
    rgb = [min(255, round(255 * (((colour >> shift) & 255) / 255)**2.2 * gain))
           for shift in (16, 8, 0)]
    for idx in range(1, len(points) - 1):
        for p in (points[0], points[idx], points[idx + 1]):
            data.extend(struct.pack("<hhhBBB", *(round(v * 100) for v in p), *rgb))


def block(x, y, z, w, d, h, colour, bevel=0, top=None, lip=0):
    """Octagonal rails, feet and coins. Width is along Y."""
    u, v, r = d / 2, w / 2, bevel
    corners = [(-u, -v+r), (-u+r, -v), (u-r, -v), (u, -v+r),
               (u, v-r), (u-r, v), (-u+r, v), (-u, v-r)]
    if not bevel:
        corners = corners[::2]
    base = [(x+i, y+j, z-h/2) for i, j in corners]
    cap = [(x+i, y+j, z+h/2) for i, j in corners]
    if lip:
        # A true chamfer catches the key and the softboxes as the player turns the chest.
        for ring, sign in ((base, -1), (cap, 1)):
            rim = [(x+i*(1-lip/u), y+j*(1-lip/v), z+sign*h/2) for i, j in corners]
            ring[:] = [(px, py, pz-sign*lip) for px, py, pz in ring]
            for i, a in enumerate(ring):
                face([ring[i-1], a, rim[i], rim[i-1]], top or GOLD, (0, 0, sign))
            face(rim, (top or colour) if sign > 0 else BRONZE, (0, 0, sign))
    else:
        face(cap, top or colour, (0, 0, 1), 1.12)
        face(base, colour, (0, 0, -1), .35)
    for i, p in enumerate(cap):
        dx, dy = p[0] - cap[i-1][0], p[1] - cap[i-1][1]
        face([base[i-1], base[i], p, cap[i-1]], colour, (dy, -dx, 0),
             (.94 if dy < 0 else .7) if dx == 0 else (.55 if dy == 0 else 1.22))


def rivet(center, axis, radius=1.45):
    # Slightly domed brass nail with a broad foot, oriented along the curved strap.
    x, y, z = center
    a, _, b = axis
    def point(t, r, h):
        return (x + a*h - b*r*cos(t), y + r*sin(t), z + b*h + a*r*cos(t))
    foot = [point(i*pi/4, radius, 0) for i in range(8)]
    cap = [point(i*pi/4, radius*.68, .68) for i in range(8)]
    for i, tip in enumerate(cap):
        face([foot[i-1], foot[i], tip, cap[i-1]], GOLD, axis)
    face(cap, CREAM, axis)


def seal(x, y, z, size, forward=-1):
    """A faceted sapphire inside a layered diamond bezel."""
    rings = []
    for depth, radius in [(0, 1), (.18, .9), (.19, .69), (.25, .6), (.42, .38), (.52, 0)]:
        rings.append([(x + forward*depth*size, y + j*size*radius, z + k*size*radius)
                      for j, k in [(0, 1), (1, 0), (0, -1), (-1, 0)]])
    for outer, inner, palette in zip(rings, rings[1:], [
            [GOLD, CREAM, BRONZE, DARK], [CREAM, GOLD, GOLD, BRONZE],
            [INK]*4, [BLUE, DEEP, BLUE, CYAN], [ICE, CYAN, BLUE, CYAN]]):
        for i in range(4):
            q = [outer[i-1], outer[i], inner[i]]
            if inner[i] != inner[i-1]:
                q.append(inner[i-1])
            face(q, palette[i], (forward, 0, 0))


# Recess the treasure below an open rim so even a grazing view sees a hollow chest.
block(0, 0, -49, 103, 63, 9, INK, 4)
block(0, 0, -30, 95, 55, 30, DARK, 3, BRONZE)
for s in (-1, 1):
    for t in (-1, 1):
        block(s*24, t*42, -55, 18, 15, 8, BRONZE, 3, GOLD, .82)
        block(s*24, t*42, -58, 15, 13, 5, DARK, 2)
    for i in range(3):
        block(s*29, 0, -41+10*i, 100, 4, 9.3, [NAVY, 0x414493, INDIGO][i], 0, 0x718CEA)
        block(0, 49*s, -41+10*i, 4, 58, 9.3, INDIGO, 0, BLUE)
    for y in (-45, -27, 27, 45):
        block(s*31, y, -31, 8, 5, 35, BRONZE, 1)
        block(s*33, y, -31, 5.2, 2.5, 35, GOLD, 1)
        for z in (-22, -40):
            rivet((s*34.2, y, z), (s, 0, 0))
    block(0, s*51, -30, 4, 12, 14, GOLD, 1)
    block(0, s*53, -30, 2, 8, 10, INK)
    block(0, s*55, -29, 4, 26, 4, BRONZE, 1, CREAM)
    for t in (-1, 1):
        block(12*t, s*54, -34, 3, 3, 11, GOLD)
    block(0, s*54, -40, 3, 26, 3, BRONZE, 1, GOLD)
    for z, h, colour in [(-14, 6, GOLD), (-10.5, 1, CREAM), (-18, 2, BRONZE)]:
        block(30*s, 0, z, 106, 8, h, colour, 2, lip=min(h*.24, .6))
        block(0, 49*s, z, 8, 62, h, colour, 2, lip=min(h*.24, .6))
    # Inlaid brass sunbursts on the two outer boards.
    for y in (-36, 36):
        for i in range(8):
            def ray(t, r):
                return (s*31.14, y + r*cos(t), -31 + r*1.83*sin(t))
            face([ray((i-.5)*pi/4, 2), ray(i*pi/4, 5.2 if i%2 == 0 else 3.2),
                  ray((i+.5)*pi/4, 2), (s*31.9, y, -31)], GOLD, (s, 0, 0))
        rivet((s*31.8, y, -31), (s, 0, 0), 1.2)
block(0, 0, -49, 108, 68, 6, BRONZE, 5, GOLD, .7)
block(0, 0, -47, 109, 69, 2, GOLD, 5, CREAM, .46)
for row in range(-2, 3):
    for col in range(-4, 5):
        h = (row*37 + col*19) % 5
        block(9*row, 9.6*col+row % 2, -14+h*.6, 9, 8, 5, BRONZE, 2.4, [GOLD, CREAM, 0xF99421][h % 3])
finish("chest")


def arch(y, width, radius, palette, end=None):
    arc = [(radius*cos(i*pi/24), -7 + radius*.81*sin(i*pi/24)) for i in range(25)]
    lo, hi = [[(x, y + s*width/2, z) for x, z in arc] for s in (-1, 1)]
    for i in range(24):
        face([lo[i], lo[i+1], hi[i+1], hi[i]], palette[i//2], (arc[i][0], 0, arc[i][1]+7))
    for sign, edge in [(-1, lo), (1, hi)]:
        face(edge, end or palette[1], (0, sign, 0), .78)
    face([lo[0], lo[-1], hi[-1], hi[0]], EDGE, (0, 0, -1))


arch(0, 100, 30.5, [NAVY, INDIGO, NAVY, INDIGO, 0x5D6ECA, 0x7584DC,
                      0x80A0F1, 0x526BD6, INDIGO, 0x535DC2, INDIGO, NAVY])
for y in (-46, -27, 27, 46):
    arch(y, 9, 32, [BRONZE]*12)
    arch(y, 6.4, 33, [GOLD]*12)
    for k in (1, 4, 8, 12, 16, 20, 23):
        angle = k*pi/24
        rivet((32.92*cos(angle), y, -7+26.68*sin(angle)), (cos(angle), 0, sin(angle)), 1.36)
for s in (-1, 1):
    arch(s*50.6, .6, 28, [BRONZE]*12, GOLD)
    arch(s*51, .5, 25, [GOLD]*12, NAVY)
    arch(s*51.5, .6, 21, [BRONZE]*12, INDIGO)
    for r, depth, colour in [(10, 52, GOLD), (6.6, 52.3, CYAN)]:
        face([(x, s*depth, z+1) for x, z in [(0, r), (r, 0), (0, -r), (-r, 0)]], colour, (0, s, 0))
block(0, 0, -7, 106, 67, 5, GOLD, 4, CREAM, .78)
block(0, 0, -9.5, 103, 64, .8, CYAN, 4)
block(0, 0, -9.98, 91, 52, .5, NAVY, 3)
for y in (-32, -26, 26, 32):
    block(0, y, -10.5, 2, 51, 1, GOLD)
for size, depth, colour in [(17, -10.5, INDIGO), (14, -10.6, GOLD), (12, -10.7, NAVY), (6, -10.8, CYAN)]:
    face([(x*size, y*size, depth) for x, y in [(0, 1), (1, 0), (0, -1), (-1, 0)]], colour, (0, 0, -1))
for s in (-1, 1):
    block(s*32, 0, -13, 22, 6, 20, EDGE, 2, BRONZE)
    seal(s*34, 0, -14, 17, s)
finish("lid", (31, 0, -10))

# A cut ice shard with a star of smaller satellites.
for cx, cy, cz, scale in [(0, 0, 0, 1), (-3, -18, 3, .23), (2, 18, -3, .31), (13, 4, 18, .16)]:
    rows = []
    for r, z in [(0, 24), (10, 7), (11, 0), (8, -9), (0, -23)]:
        rows.append([(cx+r*scale*cos(i*pi/4), cy+r*scale*sin(i*pi/4), cz+scale*z) for i in range(8)])
    colours = [ICE, CYAN, BLUE, 0x72BAFF, BLUE, 0x38CFFF, DEEP, CYAN]
    for j, (a, b) in enumerate(zip(rows, rows[1:])):
        for i in range(8):
            n = (cos((i-.5)*pi/4), sin((i-.5)*pi/4), 0)
            if a[i] != a[i-1]:
                face([a[i-1], a[i], b[i]], colours[(i+j*3) % 8], n)
            if b[i] != b[i-1]:
                face([a[i-1], b[i-1], b[i]], colours[(i+2*j+1) % 8], n, 1.2 if j < 2 else .65)
finish("prize")
OUT.write_text(json.dumps({"format": "northbound-1", "pieces": pieces}, separators=(",", ":")) + "\n")
