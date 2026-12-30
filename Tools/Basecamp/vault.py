"""Rebuild the Northbound reward chest with python3 Tools/Basecamp/vault.py."""

import base64
import json
from math import cos, gcd, sin, pi
from pathlib import Path
from random import Random
import struct
import zlib

OUT = Path(__file__).resolve().parents[2] / "Content/DevUI/Features/vault.mesh.json"
# Keep the three material families separated by hue in linear RGB8, even in
# the darkest recesses. The cooked vertex-colour fallback uses the same palette.
GAP, WOOD, HONEY, END = 0x371813, 0xAB501D, 0xE28338, 0x8B3718
BLACK, IRON, STEEL, EDGE = 0x202533, 0x3C485B, 0x59657A, 0x86919D
PATINA, BRASS, GOLD, COIN = 0x915D26, 0xD99B43, 0xFFCE69, 0xFFE377
ICE, CYAN, BLUE, DEEP = 0xEDFFFF, 0x45F9FF, 0x1386EF, 0x27379C
pieces = []
data = bytearray()


def validate_surfaces():
    """Catch z-fighting on the quantized chest with the lid closed."""
    planes = {}
    for part in pieces:
        if part["name"] == "prize":
            continue
        raw = zlib.decompress(base64.b64decode(part["vertices"]))
        for offset in range(0, len(raw), 27):
            tri = [struct.unpack_from("<hhh", raw, offset+i*9) for i in range(3)]
            a, b, c = tri
            x, y, z = (u-v for u, v in zip(c, a))
            i, j, k = (u-v for u, v in zip(b, a))
            normal = (y*k-z*j, z*i-x*k, x*j-y*i)
            divisor = gcd(*normal)
            if not divisor:
                raise ValueError(f"Collapsed triangle {tri}")
            # Use integers throughout. Only faces pointing the same way can
            # compete for the same depth sample with backface culling on.
            n = tuple(v//divisor for v in normal)
            plane = (n, sum(u*v for u, v in zip(n, a)))
            drop = max(range(3), key=lambda index: abs(n[index]))
            flat = [p[:drop]+p[drop+1:] for p in tri]
            neighbours = planes.setdefault(plane, [])
            if any(overlap(flat, other) for other in neighbours):
                raise ValueError(f"Overlapping faces on plane {plane} at {tri}")
            neighbours.append(flat)


def overlap(a, b):
    # Separating axis test. Shared edges and corners are intentional.
    for tri in (a, b):
        for i, (x, y) in enumerate(tri):
            u, v = tri[i-1]
            left = [p*(v-y)+q*(x-u) for p, q in a]
            right = [p*(v-y)+q*(x-u) for p, q in b]
            if max(left) <= min(right) or max(right) <= min(left):
                return False
    return True


def finish(name, pivot=(0, 0, 0)):
    assert len(data) % 27 == 0 and 0 < len(data) <= 16384 * 27
    pieces.append(dict(name=name, pivot=pivot, faces=len(data) // 27,
                       vertices=base64.b64encode(zlib.compress(data, 9)).decode()))
    data.clear()


def face(points, colour, normal, gain=1):
    """Orient a convex polygon for Unreal and store the albedo as linear RGB8."""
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


def strip(a, b, colour, direction):
    for i in range(len(a)):
        face([a[i-1], a[i], b[i], b[i-1]], colour, direction(i))


def rect(w, h, cut):
    x, y = w/2, h/2
    return [(-x, -y+cut), (-x+cut, -y), (x-cut, -y), (x, -y+cut),
            (x, y-cut), (x-cut, y), (-x+cut, y), (-x, y-cut)]


def circle(r, n=12):
    return [(r*cos(2*pi*i/n), r*sin(2*pi*i/n)) for i in range(n)]


def cast(origin, axis, shape, profile, back=None):
    """Extrude a convex outline. Profile entries give depth, scale and finish."""
    x, y, z = origin
    a, b, c = axis
    # Basis vectors for horizontal rails, vertical faces or a tilted nail.
    def place(u, v, d):
        if b:
            return (x+u, y+b*d, z+v)
        return (x+a*d+c*v, y+u, z+c*d-a*v)

    prev = None
    for depth, scale, colour in profile:
        ring = [place(i*scale, j*scale, depth) for i, j in shape]
        if prev is None:
            if back:
                face(ring, back, (-a, -b, -c))
        else:
            def direction(i):
                u, v = shape[i-1]
                s, t = shape[i]
                return tuple(q-o for q, o in zip(place(t-v, u-s, 0), origin))
            strip(prev, ring, colour, direction)
        prev = ring
    face(ring, profile[-1][2], axis)


def rail(x, y, z, w, d, h, colour, highlight=EDGE, cut=2, lip=.6, back=BLACK):
    cast((x, y, z), (0, 0, 1), rect(w, d, cut),
         [(-h/2, .95, colour), (-h/2+lip, 1, colour), (h/2-lip, 1, colour),
          (h/2, .96, highlight)], back)


def stud(origin, axis, r=1.65):
    cast(origin, axis, circle(r, 10), [(-.28, 1, BLACK), (.15, 1, PATINA),
                                      (.87, .74, BRASS), (1.1, .52, GOLD)])


def hoop(s):
    # The handle hangs free, with a forged bronze bead at its lowest point.
    last = None
    for i in range(33):
        a = i*pi/16
        r = 2.45 if abs(i-24) <= 1 else 1.94
        ring = [((10.3+u)*cos(a), s*(58+v-1.6*sin(a)), -32.4+(10.3+u)*sin(a))
                for u, v in circle(r, 10)]
        if last:
            def normal(j):
                b = (j-.5)*pi/5
                t = a-pi/32
                return (cos(t)*cos(b), s*sin(b), sin(t)*cos(b))
            strip(last, ring, BRASS if 23 <= i <= 26 else STEEL, normal)
        last = ring


def star(center, axis, r):
    x, y, z = center
    a, b, c = axis
    def vertex(i, radius, depth):
        u, v = radius*cos(i*pi/8), radius*sin(i*pi/8)
        if c:
            return x+v, y+u, z+c*depth
        return x+a*depth+b*u, y+b*depth+a*u, z+v
    for i in range(16):
        def tip(j):
            return vertex(j, r*(.31 if j % 2 else .65 if j % 4 else 1), 0)
        face([tip(i), tip(i+1), vertex(0, 0, 1.6)], BRASS if i % 2 else GOLD, axis)


# Oak carcass, separate canted edges and deep shadow grooves between boards.
rail(0, 0, -32.4, 98, 59, 34, GAP, PATINA, 3)
for i, wood in enumerate((0xA74519, WOOD, 0xBE602A)):
    z = -41.7+10.55*i
    rail(0, 0, z, 102, 62, 10.36, wood, HONEY, 3, .92)
for z, w, d, h, colour, edge in [
        (-51, 108, 68, 7.6, IRON, EDGE), (-47.25, 105, 66, 1.6, PATINA, GOLD),
        (-17.45, 105, 65, 1.8, PATINA, GOLD), (-15.8, 107, 67, 2.45, STEEL, IRON)]:
    rail(0, 0, z, w, d, h, colour, edge, 3.9, min(.65, h*.24))

for s in (-1, 1):
    rail(30*s, 0, -13.1, 103, 8, 5.4, STEEL, EDGE, 2)
    rail(0, 50*s, -13.1, 8, 54, 5.4, IRON, STEEL, 2)
    rail(29*s, 0, -10.24, 98, 6, 1.15, PATINA, BRASS, 1, .32)
    rail(0, 49*s, -10.24, 6, 53, 1.15, PATINA, BRASS, 1, .32)
    front, side = (s, 0, 0), (0, s, 0)
    for t in (-1, 1):
        y = 46*t
        rail(25*s, 44*t, -56.2, 18.5, 16, 7.9, STEEL, EDGE, 3)
        rail(25*s, 44*t, -57.7, 20, 17, 2.4, PATINA, BRASS, 3)
        rail(28*s, y, -32, 14, 12, 32, IRON, STEEL, 3)
        rail(28*s, y, -50.2, 18, 15, 9.5, STEEL, EDGE, 3)
        rail(28*s, y, -14.3, 17, 14, 6.65, STEEL, EDGE, 3)
        for z, x, u in [(-14, 35, 54.5), (-50, 35.5, 55)]:
            stud((x*s, y, z), front, 2)
            stud((27*s, t*u, z), (0, t, 0), 1.8)
        star((34.14*s, y, -32), front, 5.3)
        # Tapered clasp and a smaller matching shoe on the bottom rail.
        for z, height, size, base in [(-20, 21, 8, 34.4), (-46.8, 15, 7.3, 34.65)]:
            cast((base*s, t*25, z), front, rect(size, height, 2.9),
                 [(-4, 1, BLACK), (.24, 1, IRON), (1.15, .83, STEEL)], BLACK)
            stud(((base+1.1)*s, t*25, z), front, 1.62)
        # Brass keepers on the clasps.
        rail(35*s, t*25, -14.4, 11, 5, 4.7, BRASS, GOLD, 1)
        for z in (-50.8, -14.6):
            stud((34*s, 14.5*t, z), front, 1.43)
    cast((0, s*50.3, -25), side, rect(17, 20, 5),
         [(0, 1, IRON), (3, 1, IRON), (4.4, .85, STEEL)])
    for x in (-5.5, 5.5):
        stud((x, s*54.7, -27), side, 1.32)
    rail(0, s*56, -22.5, 7.3, 10, 8.8, PATINA, GOLD, 1.5)
    hoop(s)

# Raised bed of doubloons. Keep every top below the hinge plane.
rail(0, 0, -14.31, 93, 53, 1.6, PATINA, BRASS, 4, .3)
rng = Random(31)
for row in range(-3, 4):
    for col in range(-5, 6):
        x = row*6.8 + rng.uniform(-1.4, 1.4)
        y = col*7.35 + rng.uniform(-1.4, 1.4) + (row % 2)*2
        a = rng.uniform(-.23, .23)
        z = -13.8 + rng.uniform(0, 1.16) - .09*abs(row)
        cast((x, y, z), (sin(a), 0, cos(a)), circle(rng.uniform(3.9, 5.1), 10),
             [(-2, 1, PATINA), (.46, 1, BRASS), (.75, .87, rng.choice((COIN, GOLD, COIN)))])
finish("chest")


def barrel(y, width, radius, start, end, steps, colour, side, bevel, lip):
    # Return the edges into the curved backing instead of layering flat
    # cutouts at the ends. Even the silhouette has a physical rounded rim.
    def arc(Y, R, a, b):
        return [(R*cos(t), Y, -5+.84*R*sin(t))
                for t in (a+(b-a)*i/steps for i in range(steps+1))]
    def connect(a, b, material, direction=None):
        for i in range(steps):
            face([a[i], a[i+1], b[i+1], b[i]], material, direction or (a[i][0], 0, a[i][2]+5))
    edges = []
    for s in (-1, 1):
        inside = arc(y+s*(width/2-lip), radius, start, end)
        outside = arc(y+s*width/2, radius-lip, start, end)
        connect(inside, outside, bevel, (0, s, 0))
        face(outside if end-start == pi else outside + [(0, y+s*width/2, -5)], side, (0, s, 0))
        edges.append(inside)
    connect(*edges, colour)
    if end-start == pi:
        return
    for i, t in [(0, start), (-1, end)]:
        sign = 1 if i else -1
        face([edges[0][i], edges[1][i], (0, y+width/2-lip, -5), (0, y-width/2+lip, -5)],
             side, (-sign*sin(t), 0, sign*cos(t)))


barrel(0, 98, 29, 0, pi, 36, GAP, END, END, .4)
for i, wood in enumerate([WOOD, 0xB8602A, 0xAE501C, HONEY, WOOD, HONEY, 0xB14C1C, 0xC95A19, WOOD]):
    barrel(0, 100, 31.7, (i+.04)*pi/9, (i+.96)*pi/9, 3, wood, END, HONEY, .66)
for s in (-1, 1):
    for y, w in [(46.8, 11.6), (25, 8.7)]:
        barrel(s*y, w+1.6, 32.35, 0, pi, 36, PATINA, PATINA, BRASS, .4)
        barrel(s*y, w, 34, 0, pi, 36, STEEL, IRON, EDGE, .9)
        for k in (3, 8, 14, 22, 28, 33):
            t = k*pi/36
            stud((34*cos(t), s*y, -5+28.56*sin(t)), (cos(t), 0, sin(t)), 1.93)
    for i, wood in enumerate([WOOD, 0xA0431B, 0xC05C20]):
        half = (27, 22, 13)[i]
        cast((0, s*52, -.65+7.25*i), (0, s, 0), rect(half*2, 7.08, .9),
             [(0, 1, GAP), (1.3, 1, GAP), (1.75, .93, wood)])
    # Arched iron end caps with a bronze inner lip.
    for r, R, depth, colour in [(25, 27, 54.28, BRASS), (27, 32, 54, STEEL), (32, 33.2, 53.2, EDGE)]:
        def curve(radius, offset):
            return [(radius*cos(i*pi/36), s*offset, -5+.84*radius*sin(i*pi/36)) for i in range(37)]
        for a, b, finish_colour in [(curve(r, depth), curve(R, depth), colour),
                                    (curve(R, depth), curve(R+.32, 52.3), IRON)]:
            for i in range(36):
                face([a[i], a[i+1], b[i+1], b[i]], finish_colour, (0, s, 0))
    star((0, 54*s, 4.7), (0, s, 0), 8)
    for i in (4, 12, 18, 24, 32):
        t = i*pi/36
        stud((29.4*cos(t), s*54, -5+24.7*sin(t)), (0, s, 0), 1.52)

rail(0, 0, -6.1, 109, 69, 6.1, IRON, EDGE, 3)
rail(0, 0, -8.78, 107, 67, 1.56, PATINA, GOLD, 3, .36)
# The interior is visible above the treasure during the reward reveal.
for j in range(-2, 3):
    rail(10.3*j, 0, -9.48, 91, 10.1, 1.15, WOOD, END, 1, .2, [END, WOOD, 0x9E401C][abs(j)])
for y in (-25, 25):
    rail(0, y, -10.16, 5, 54, 1.07, STEEL, EDGE, 1, .22, STEEL)
for size, depth, colour in [(17, -10.4, PATINA), (15.8, -10.64, BRASS), (14, -10.86, IRON)]:
    face([(x*size, y*size, depth) for x, y in [(0, 1), (1, 0), (0, -1), (-1, 0)]], colour, (0, 0, -1))
star((0, 0, -11), (0, 0, -1), 13)

# Layered, hand-shaped lock plate. Its keyway is recessed inside a rolled lip.
shield = [(0, -19), (11, -13), (13.7, 8), (9, 13), (0, 18),
          (-9, 13), (-13.7, 8), (-11, -13)]
axis = (-1, 0, 0)
lock = (-34, 0, -12.8)
cast(lock, axis, shield, [(-3, 1, BLACK), (1.9, 1, IRON), (3.3, .92, STEEL)], BLACK)
cast(lock, axis, shield, [(3, .85, PATINA), (4.1, .85, PATINA), (5.4, .76, GOLD)])
cast(lock, axis, shield, [(5, .69, PATINA), (5.9, .69, PATINA), (6.6, .61, BRASS)])
# Join the tips of the slot to an arc. Triangulate around a point inside
# the waist so the concave outline cannot fold back on itself.
key = [(3.2, -7), (1.7, -.52)] + [(3.9*cos(i*pi/12), 2.98+3.9*sin(i*pi/12))
                                 for i in range(-4, 17)] + [(-1.7, -.52), (-3.2, -7)]
outer, inner = [[(-34-d, y*r, -12+z*r) for y, z in key] for d, r in [(6.74, 1.24), (7.5, 1)]]
strip(outer, inner, GOLD, lambda i: axis)
for i in range(len(inner)):
    face([inner[i-1], inner[i], (-41.5, 0, -12)], BLACK, axis)
for y in (-8.6, 8.6):
    stud((-39.35, y, -8), axis, 1.25)
stud((-39.35, 0, -24.35), axis, 1.41)
for y in (-25, 25):
    for x in (-19, 0, 19):
        stud((x, y, -10.69), (0, 0, -1), 1.22)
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
validate_surfaces()
OUT.write_text(json.dumps({"format": "northbound-1", "pieces": pieces}, separators=(",", ":")) + "\n")
