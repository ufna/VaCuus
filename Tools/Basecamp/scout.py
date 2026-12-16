"""Generate the original Northbound scout, its articulated meshes and transparent fallback views.

From the plugin root run blender -b --factory-startup --python Tools/Basecamp/scout.py
Pass -- 0 to rebuild just the Sunburst outfit, or -- 0 front for a single view.
"""

import base64
import collections
import json
import math
from math import cos, sin, pi
from pathlib import Path
import struct
import sys
import zlib

import bpy
from mathutils import Vector as V, Euler
from mathutils.bvhtree import BVHTree

OUT = Path(__file__).resolve().parents[2] / "Content/DevUI/Basecamp/character"
OUT.mkdir(exist_ok=True, parents=True)
W = 0xfff8d7
DARK, NAVY, INK, SLATE, METAL = 0x191932, 0x293860, 0x101427, 0x455b80, 0x9eb7cd
GOLD, CREAM, TEAL = 0xffb33e, 0xffdda1, 0x39e4e6
HAIR, STRAND, HAIRLIGHT = 0x241933, 0x382039, 0x60303d
SKIN, ROSE = 0xfda079, 0xf07163
PALETTES = [
    (0xff5616, 0xb72917, 0xffa718, 0xfc2f16, 0xf9bd29, 0x295a95, 0xff8c12),
    (0x03b3cf, 0x1956b9, 0x69f5e1, 0x3556ee, 0x8bf6ff, 0xf5fbff, 0x1af6e6),
    (0xf41662, 0x8d165c, 0xff7461, 0xbc1852, 0xff8b4b, 0x713991, 0xfe55a4),
]

# The mesh uses centimetres, +Z up and -Y forward. The exporter maps this to Unreal +X depth.
parts = collections.defaultdict(list)
joint = "torso"
pivots = {
    "boots": (0, 0, 0), "torso": (0, 0, 76), "head": (0, 0, 124),
    "eyes": (0, -17, 143.5), "hair": (-8, 11, 155), "goggles": (0, 0, 157),
    "pack": (0, 4, 102), "left": (-23, 0, 115), "right": (23, 0, 115),
    "scarf": (-15, 2, 125), "trim": (20, 1, 82),
}


def group(name):
    global joint
    joint = name


def triangle(a, b, c, color):
    if (b-a).cross(c-a).length_squared > 1e-10:
        parts[joint].append(((a, b, c), color))


def shell(rings, color, cap=True):
    n = len(rings[0])
    for level, (row, next_row) in enumerate(zip(rings, rings[1:])):
        for i in range(n):
            j = (i+1) % n
            a, b, c, d = row[i], row[j], next_row[j], next_row[i]
            tone = color(level, i) if callable(color) else color
            triangle(a, b, c, tone)
            triangle(a, c, d, tone)
    if cap:
        for index, direction in ((0,-1), (-1,1)):
            rim = rings[index]
            center = sum(rim, V()) / n
            for i in range(n):
                tone = color(0 if index == 0 else len(rings)-2, i) if callable(color) else color
                triangle(center, rim[i], rim[(i+direction) % n], tone)


def power(x, exponent):
    return math.copysign(abs(x)**exponent, x)


def loft(origin, rows, color, n=12, exponent=1, rot=(0,0,0), offset=0):
    rotation = Euler(tuple(math.radians(a) for a in rot)).to_matrix()
    rings = []
    for z, rx, ry, *d in rows:
        center = V((d[0] if d else 0, d[1] if len(d)>1 else 0, z))
        row = []
        for i in range(n):
            a = (i+offset)*2*pi/n
            p = V((rx*power(sin(a), exponent), -ry*power(cos(a), exponent), 0))
            row.append(V(origin) + rotation @ (center+p))
        rings.append(row)
    shell(rings, color)


def oval(origin, size, color, n=10, steps=6, rot=(0,0,0), exp=1):
    x, y, z = size
    rows = []
    for k in range(steps+1):
        a = (k / steps - .5) * pi
        r = power(cos(a), exp)
        rows.append((z * power(sin(a), exp), x*r, y*r))
    loft(origin, rows, color, n, exp, rot)


def pad(origin, size, color, rot=(0,0,0), bevel=.18):
    x, y, z = size
    loft(origin, [(-z,x*(1-bevel),y*(1-bevel)), (-z*(1-bevel),x,y),
                  (z*(1-bevel),x,y), (z,x*(1-bevel),y*(1-bevel))], color, 8, .26, rot, .5)


def cord(points, radius, color, n=7):
    points = list(map(V,points))
    radii = [radius]*len(points) if isinstance(radius,(int,float)) else radius
    rings = []
    u = None
    for i, p in enumerate(points):
        tangent = (points[min(i+1,len(points)-1)] - points[max(i-1,0)]).normalized()
        if u is None:
            u = tangent.orthogonal().normalized()
        v = tangent.cross(u).normalized()
        u = v.cross(tangent).normalized()
        rings.append([p + radii[i]*(u*cos(j*2*pi/n)+v*sin(j*2*pi/n)) for j in range(n)])
    shell(rings, color)


def ring(origin, radius, width, color, rot=(0,0,0), n=16):
    x,z = radius
    q = Euler(tuple(math.radians(a) for a in rot)).to_matrix()
    cord([V(origin)+q @ V((x*cos(i*2*pi/n),0,z*sin(i*2*pi/n))) for i in range(n+1)], width, color, 5)


def face():
    group("head")
    # Tapered cheeks, small pointed chin and rounded temples.
    loft((0,0,0), [(124,4,5,0,-6), (126,8.5,9,0,-5), (130,13,12.7,0,-3),
                     (136,17,15.2,0,-2), (143,18,16,0,-1), (152,18,15),
                     (160,15,13), (165,9,9), (168,2,2)], SKIN, 20, .87)
    for s in (-1,1):
        oval((s*17,-1,138),(3.4,2.4,5.1),SKIN)
        oval((s*18,-3,138),(1.6,.6,3),ROSE)
        ring((s*18,-3.3,133.7),(1.3,1.8),.54,GOLD)
        # Freckles and blush on the cheeks.
        oval((s*10.4,-14.5,138.3),(3.1,.42,1.28),0xff8069,10,4,(3,0,s*27))
        for x,z in [(8,138.6),(10,139.4),(12,138.8)]:
            oval((s*x,-15.86+(x-8)*.46,z),(.32,.33,.31),0x9f433a,5,3)
        cord([(s*3,-17,149.5),(s*6,-16.65,151.1),(s*9.4,-15.65,151.6),
              (s*12.7,-13.7,150.5)],[.55,1.18,.92,.16], HAIR, 6)
    oval((0,-17.35,137.6),(1.55,1.35,1.2),0xff986a,8,4)
    cord([(-3.55,-17.05,133.2),(-2,-17.24,132.5),(.1,-17.55,132.3),
          (2.1,-17.23,132.7),(3.8,-16.97,133.9)],[.2,.53,.49,.5,.18],0x913942,6)
    group("eyes")
    for s in (-1,1):
        tilt = (0,0,s*19)
        oval((s*7.9,-15.99,143.5),(4.45,1.16,4.35),0x381c34,14,7,tilt,.9)
        oval((s*7.9,-16.13,143.1),(4.2,1.18,3.98),0xfff9dd,14,7,tilt,.9)
        oval((s*7.62,-16.77,143.37),(3.2,1.07,3.89),0x321f33,12,7,tilt)
        oval((s*7.53,-17.17,142.58),(2.78,.78,2.85),0xbf5423,12,6,tilt)
        oval((s*7.55,-17.52,143.9),(2.39,.75,2.95),0x1a1224,12,6,tilt)
        oval((s*7.55-1.0,-18.48,145.5),(.95,.49,.98),0xffffff,9,5)
        oval((s*7.65+.78,-18.21,142.16),(.44,.27,.39),W,7,4)
        cord([(s*4,-17.03,146.5),(s*7.8,-16.82,147.45),
              (s*11.4,-15.6,146.7),(s*13.85,-14.41,148.2)],[.28,.83,.76,.10],0x201321,6)


def hair(index):
    group("head")
    oval((0,5,150),(20.3,15.8,20.2),HAIR,16,10)
    oval((-.4,.2,161),(19.9,17.4,12.6),STRAND,16,8)
    for s in (-1,1):
        cord([(s*11,-11,159),(s*16,-9,152),(s*16.5,-9,145),
              (s*16.6,-7.7,138),(s*15.3,-9.6,134)],[4.4,4.9,3.8,1.93,.18],STRAND,7)
        cord([(s*14,-12.7,154),(s*16.8,-13.2,148),(s*17.9,-11.2,142),
              (s*16.9,-10,139)],[.6,1.43,.93,.1],HAIRLIGHT,5)
        for i in range(3):
            x=s*(16+i*.7)
            cord([(x,2+i*4,153),(x,4+i*3,144),(s*(19+i),i*4,138),
                  (s*(17+i*3),3+i*5,130+i*1.5)],[3.3,4,3.5,.1],HAIR if i%2 else STRAND)
    for i in range(5):
        h = i*1.65
        cord([(10-h,-7,164), (3-h*1.7,-14+h*.25,157),(-7-h,-15+h*.35,154),
              (-13-h*.56,-14+h*.69,148+h*.5)], [3.4,3.3,2.45,.12],STRAND if i%2 else HAIR)
    group("hair")
    cord([(-8,12,155),(-16,17,160),(-26,18,157),(-30,16,148),(-29,14,139),
          (-34,13,132)],[4.5,7.8,8.2,6.6,4,.3],STRAND,10)
    for i in range(4):
        cord([(-17,13,159-i*2),(-24,11.9,156-i),(-28-i*1.8,10.7,147+i*1.4),
              (-29-i*2.6,8+i,140-i),(-34-i*2.6,10,136+i*2)],
             [2.4,3,2.7,1.7,.16], HAIRLIGHT if i==0 else HAIR if i==1 else STRAND)
    cord([(-14,14.4,157),(-17,16.3,158)],[6,6.5],GOLD,10)
    group("goggles")
    # The band follows the cranium. Each lens has a separate frame, coating and reflection.
    loft((0,0,159), [(-4.3,20,16.1),(-3.5,21.5,17),(3.6,21,17.2),(4.3,20,16)],DARK,16)
    loft((0,0,159), [(-.85,21.73,17.5),(.85,21.75,17.4)], Accent,16)
    for s in (-1,1):
        pad((s*19,-8,158),(2.2,3.1,4.05),METAL,(0,0,s*16))
        pad((s*19.4,-9,158),(2.18,1.34,2.25),NAVY,(0,0,s*16))
        rot = (4,-s*5,s*17)
        tint = [0xff7022,0x1ddcf4,0xfd376e][index]
        oval((s*8.15,-15.86,159.1),(9.51,3.29,7.12),INK,14,8,rot,.63)
        oval((s*8.12,-16.84,159.2),(9.04,3.11,6.64),Metal,14,8,rot,.63)
        oval((s*8.08,-17.53,159.17),(8.64,2.94,6.19),DARK,14,8,rot,.65)
        oval((s*8.04,-18.48,159.03),(7.94,2.57,5.51),
             lambda k,i: [0xffd770,Accent,tint,tint,0x933284,0x3c2688,0x202657,0x4ea0bb][k],16,8,rot,.7)
        cord([(s*4.3,-21.6,156.4),(s*8,-21.3,159.6),(s*12,-20.4,156.4)],[.1,1.1,.1],CREAM,5)
        cord([(s*8.4,-21.4,162.6),(s*10.8,-20.6,162.3),(s*13,-19.6,160.8)],[.5,.91,.32],W,5)
    pad((0,-20.5,157.5),(2.18,1.3,1.1),DARK)
    if index == 1:
        loft((0,0,161),[(0,20,16),(3,21,17),(9,17,14),(12,10,10),(13,4,5)],Coat,14)
        loft((0,0,165),[(0,20,16),(1,20.5,16),(2.3,19.5,16)],W,14)
        oval((-1,1,175),(4.1,4.1,4.1),W,9,6)
    if index == 2:
        for s in (-1,1):
            cord([(s*18.6,-.6,148),(s*22.4,-.6,148)],7.05,DARK,12)
            cord([(s*22,-.6,148),(s*23,-.6,148)],5.65,Accent,12)
            cord([(s*23,-.6,148),(s*24,-.6,148)],3.35,W,8)


def coat():
    group("torso")
    oval((0,5,120),(25,20,13),Shade,14,7)
    loft((0,0,0), [(62,18,11),(64,22,14),(70,23,14),(80,20,13),(87,19,12),(104,24,16),
                    (114,24,15),(120,16,12),(122,11,10)],Coat,14,.77)
    for z,rx,ry in [(70,22,14),(88,20,13),(99,23,15),(110,24,16)]:
        loft((0,0,z), [(-5,rx*.97,ry*.95),(-3,rx+1,ry+1),(2,rx+1.4,ry+1.3),(6,rx*.96,ry*.98)],
             lambda k,i: Shade if k==0 else Coat,14,.83)
    loft((0,0,65),[(0,22.4,14.4),(2.3,23.2,15)],Shade,14,.8)
    cord([(0,-15,66),(0,-16,75),(0,-15,86),(0,-17.8,100),(0,-18.2,113),(0,-17.5,122)],1.45,DARK)
    cord([(0,-16.3,66),(0,-17.1,75),(0,-16,86),(0,-19.05,100),(0,-19.46,113),(0,-18.8,122)],.48,Metal)
    pad((0,-20.3,109),(1.2,.7,2.4),GOLD)
    for s in (-1,1):
        cord([(s*17,-10,78),(s*16,-12,94),(s*14,-15.3,108),(s*15,-11.5,117),(s*16,-3,122),(s*16,10,120)],
             [1.6,2.1,3.55,3.9,3.2,2.4],NAVY,8)
        cord([(s*13.9,-13,94),(s*11.1,-15.99,108),(s*12,-12,118),(s*13,-4,122)],
             0.6,Metal,5)
        pad((s*14.5,-17.3,102),(3.3,1.8,2.35),DARK,(0,s*7,s*8))
        pad((s*14.5,-19.13,102),(2.79,.4,1.87),METAL,(0,s*7,s*8))
        pad((s*14.5,-19.65,102),(2.08,.24,1.15),DARK,(0,s*7,s*8))
        cord([(s*8,-16.85,87),(s*16,-13,94)],1.1,Shade,6)
    pad((.2,-19,101),(12,.7,1.65),NAVY)
    pad((0,-20,101),(3.75,.8,2.25),INK)
    pad((0,-20.75,101),(2.6,.5,1.3),METAL)
    # Rescue badge and alpine chevron.
    pad((7.7,-17.18,110),(3.72,1.1,3.7),DARK,(0,0,12))
    cord([(4.9,-18.9,108.65),(7.7,-18.8,111.96),(10.5,-18.1,108.65)],.83,Accent,5)
    loft((0,0,78),[(-4.3,22.25,15.3),(-3.2,23.15,16.3),(3.2,23.1,16.2),(4.1,21,14.9)],NAVY,14,.74)
    pad((-1,-17.5,78),(6.1,1.1,3.4),METAL)
    pad((-1,-18.7,78),(4.5,.7,2.35),INK)
    pad((-1,-19.1,78),(3.1,.55,1.15),GOLD)
    for x in [-15,13,19]:
        pad((x,-15.9+max(abs(x)-13,0)*.35,77),(3.5,2.35,4.6),DARK,(0,0,x*1.6))
        pad((x,-18.1+max(abs(x)-13,0)*.35,79.7),(3.4,.74,1.55),SLATE,(0,0,x*1.6))
    # Layered scarf and windblown tail.
    loft((0,0,119),[(-5,18,15),(-1,21,18),(3,21,19),(8,17,14)],Scarf,14,.8,(0,-6,0))
    loft((0,-1.7,122),[(-3,18,17),(0,21,18),(3,20,16),(5,17,14)],Highlight,14,.82,(0,8,0))
    group("scarf")
    for strip in [0,1]:
        path = [(-13,4,123),(-27,4,126),(-43,6,123),(-55,9,129),(-67,6,125)]
        sets = []
        for i,(x,y,z) in enumerate(path):
            h = 4.7 - .35*i
            x += strip*i*1.8
            y += strip*3.1
            z -= strip*(i*2.7+1)
            sets.append([V((x,y-.91,z-h)),V((x-.9,y-.87,z+h)),V((x,y+.83,z+h)),V((x+.7,y+.7,z-h))])
        shell(sets, lambda k,i: (Shade if strip else Scarf) if k%2 else Highlight)


def arms():
    for s in (-1,1):
        group("left" if s<0 else "right")
        elbow = (s*31,-2 if s<0 else 4,91)
        wrist = (s*22,-19,106) if s<0 else (s*32,-9,73)
        hand = (s*17,-21,110) if s<0 else (s*31,-12,67)
        start = (s*21,0,114)
        axis = V(elbow)-V(start)
        for k in range(3):
            p = V(start)+axis*(k*.31)
            cord([p-axis*.18,p,p+axis*.25,p+axis*.39],[7.6,11.3-k*.3,11.1-k*.38,8.5],
                 lambda j,i: Coat if j==1 else (Highlight if j==0 else Shade),10)
        oval((s*23,-1,113),(11.3,11.3,10.5),Coat,10,6)
        oval(elbow,(10,10,9.3),Shade,10,6)
        v = V(wrist)-V(elbow)
        cord([elbow,V(elbow)+v*.29,V(elbow)+v*.72,wrist],[9.3,10.9,9.65,7],Coat,10)
        cord([V(wrist)-v*.17,wrist],[9,8.2],Accent,10)
        cord([wrist,V(wrist)+v*.16],[8.2,7.3],DARK,9)
        oval(hand,(6.8,6.1,8.4),NAVY,10,6,(0,15,0),.7)
        for k in range(3):
            x,y,z = hand
            pad((x+1.35*(k-1),y-5.3,z+2.4*(k-1)),(4.6,1.6,1.22),DARK,(0,-14,0))
        oval((hand[0]-s*4.77,hand[1]-3.4,hand[2]+2.7),(3,3.1,5),SLATE,8,4,(0,s*28,0))
        if s>0:
            pad((30,-10,106),(6.15,1.3,5.5),NAVY,(0,-9,12))
            pad((30,-11.4,106),(4.9,.61,1.2),W,(0,-9,12))
            pad((30,-11.5,106),(1.05,.63,4.3),W,(0,-9,12))
    group("trim")
    ring((21,-13,68),(3.2,5.4),.84,GOLD,(0,-29,0))
    pad((18,-16,65),(2.9,1.7,4.2),DARK,(0,13,0))
    oval((18,-18.1,65),(2.3,.65,2.28),TEAL,8,4)


def trousers():
    group("boots")
    oval((0,1,65),(20.5,12,11),DARK,12,6)
    for s in (-1,1):
        x,y = s*15, s*4
        hip = (s*9,0,68)
        knee = (s*14,y-3,40)
        ankle = (x,y,17)
        cord([hip,(s*11,y,56),(s*12,y-2,47),knee,ankle],
             [11,11.3,10.6,10.15,7],NAVY,10)
        pad((s*19.5,y-3,53),(4,5.2,6.1),SLATE,(0,-s*6,0))
        pad((s*20,y-5.9,55.8),(4.3,3,1.5),INK)
        pad((s*14,y-10.7,39),(7.4,3.48,8.35),INK,(-7,0,0),.3)
        pad((s*14,y-13,39),(6.2,1.9,6.53),SLATE,(-7,0,0),.34)
        for i in [0,1]:
            pad((s*14,y-15,37+i*3),(4.45,.32,.49),NAVY)
        loft((x,y,21),[(-4,8.1,8),(2,10.4,10.3),(5.5,9.7,9.9),(11,9,9)],SLATE,10)
        loft((x,y,22),[(-1,10.6,10.6),(1.3,10.7,10.7)],Highlight,10)
        loft((x,y,17),[(-3,9,9),(0,10.8,10.79),(3,10.2,10.6)],DARK,10)
        rot = (0,0,s*10)
        pad((x+s*1.35,y-4.4,4),(10.8,16.4,3.2),INK,rot,.16)
        pad((x+s*1.35,y-4.4,6.1),(10.9,16.2,1.14),METAL,rot,.18)
        pad((x+s*1.35,y-4.4,9.8),(10.1,15.91,4.6),DARK,rot,.24)
        pad((x+s*2.55,y-14.7,10.1),(9.05,6.8,3.4),SLATE,rot,.24)
        pad((x+s*.2,y-2.65,14.5),(9.65,9.2,5.5),Shade,rot,.2)
        for h in range(3):
            cord([(x-5,y-13+h,13+h*2),(x,y-14+h,12+h*2),(x+5,y-13+h,13+h*2)],.84,GOLD,5)


def backpack(index):
    group("pack")
    pad((0,17,103),(25.5,13,28.5),Pack,bevel=.22)
    pad((0,29,101),(20,6.3,18),NAVY,bevel=.22)
    pad((0,28,119),(24,7.5,8),Pack)
    for s in (-1,1):
        pad((s*24,16,103),(7.5,9.4,19),NAVY)
        pad((s*24,16,116),(7.65,9.7,4.61),Accent)
        pad((s*14.3,34.4,102),(2.5,2.7,21),DARK)
        pad((s*14.3,36.72,103),(3,1.83,2.7),METAL)
    if index == 0:
        for i in range(4):
            ring((-30-i*1.27,8+i,105),(9,18),1.48,GOLD if i%2==0 else 0xff8120,(0,14,19))
        pad((-33,6,122),(5.8,4.5,3.2),DARK)
        cord([(29,17,107),(29,17,131)],5.4,METAL,9)
        cord([(29,17,130),(29,17,134)],4.7,INK,9)
    elif index == 1:
        cord([(-36,23,127),(36,23,127)],9.45,Highlight,13)
        for s in [-1,1]:
            cord([(s*22,23,127),(s*27,23,127)],10.2,NAVY,13)
            cord([(s*36,23,127),(s*37,23,127)],6.9,Coat,12)
        for s in [-1,1]:
            pad((s*30,14,100),(4.72,10,10),W)
            pad((s*30,4,100),(3.71,1.36,5.1),Highlight)
    else:
        cord([(-27,16,118),(-32,14,158)],1.1,INK)
        oval((-32,14,158),(2.56,2,2.56),TEAL)
        pad((-28,16,122),(6,6,10),NAVY)
        pad((-29,9.8,125),(4,.9,3),TEAL)
        cord([(32,12,91),(32,12,133)],5.6,GoldPink,9)
        cord([(32,12,131),(32,12,137)],5.9,DARK,9)
        ring((32,8,138),(3,4),.85,GOLD)


def channels(color):
    def linear(channel):
        v = (channel & 255) / 255
        return (v/12.92 if v <= .04045 else ((v+.055)/1.055)**2.4)
    return V((linear(color >> 16), linear(color >> 8), linear(color)))


def shade():
    # Precompute a simple warm key, icy rim and short-range contact shadows for
    # each rigid piece. This keeps the sample independent of level lighting.
    key = V((-.56,-.56,.74)).normalized()
    rim = V((.72,.21,.56)).normalized()
    gold = V((-.8,.5,.21)).normalized()
    up = V((.1,-.28,.96)).normalized()
    corners = [p for faces in parts.values() for tri,_ in faces for p in tri]
    tree = BVHTree.FromPolygons(corners, [(i,i+1,i+2) for i in range(0,len(corners),3)], all_triangles=True)
    for name, faces in parts.items():
        for i,(tri, color) in enumerate(faces):
            a,b,c = tri
            mid = (a+b+c)/3
            normal = (b-a).cross(c-a).normalized()
            base = channels(color)
            light = max(0,normal.dot(key))
            blue = max(0,normal.dot(rim))**2.5
            edge = max(0,normal.dot(gold))**3
            warm = V((1,.78,.62))
            cold = V((.44,.75,1))
            ambient = V((.48,.57,.79)) * (.84+.28*normal.z)
            if name in ("eyes","goggles"):
                ambient = V((.84,.85,.85))
            colors = []
            for v in tri:
                start = v.lerp(mid,.12) + .075*normal
                shadow = .45 if light>0 and tree.ray_cast(start,key,32)[0] else 1
                occlusion = 1
                for direction in (normal,normal+up,normal+key,normal+rim):
                    hit = tree.ray_cast(start,direction.normalized(),6)
                    if hit[0]:
                        occlusion -= .10 * (1-hit[-1]/6)
                lit = ambient + warm*(light*shadow*.85) + cold*(blue*.95)
                out = V([value*factor for value,factor in zip(base,lit)])
                out += V((.13,.53,1.0))*blue*.44 + V((1,.49,.21))*edge*.59
                out *= occlusion if name not in ("eyes","goggles") else 1
                colors.append([min(255,max(0,round(channel*255))) for channel in out])
            faces[i] = (tri, colors)


def export_mesh(index):
    pieces = []
    for name, faces in parts.items():
        raw = bytearray()
        for tri, colors in faces:
            for (x,y,z), tint in zip(tri,colors):
                raw.extend(struct.pack('<hhhBBB',round(y*100),round(x*100),round((z-86)*100),*tint))
        x,y,z = pivots[name]
        pieces.append(dict(name=name,pivot=[y,x,z-86],faces=len(faces),
                           vertices=base64.b64encode(zlib.compress(raw, 9)).decode('ascii')))
    data = dict(format="northbound-1",pieces=pieces)
    (OUT/f"scout-{index}.mesh.json").write_text(json.dumps(data, separators=(',',':'))+'\n')


def render(index, angles):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 8
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 0
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 1024
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.dither_intensity = 0.0
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.view_settings.view_transform = 'Standard'
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = 8

    points = []
    colors = []
    for part in parts.values():
        for tri, tint in part:
            points.extend([v-V((0,0,86)) for v in tri])
            colors.extend(tint)
    geometry = bpy.data.meshes.new("Scout")
    geometry.from_pydata(points,[],[(i,i+1,i+2) for i in range(0,len(points),3)])
    geometry.update()
    paint = geometry.color_attributes.new(name="Facet",type="FLOAT_COLOR",domain="POINT")
    paint.data.foreach_set("color",[c/255 for rgb in colors for c in (*rgb,255)])
    material = bpy.data.materials.new("Summit")
    if bpy.app.version < (5, 0, 0):
        material.use_nodes = True
    nodes = material.node_tree.nodes
    nodes.clear()
    surface = nodes.new("ShaderNodeOutputMaterial")
    vertex = nodes.new("ShaderNodeVertexColor")
    vertex.layer_name = "Facet"
    emission = nodes.new("ShaderNodeEmission")
    material.node_tree.links.new(vertex.outputs['Color'],emission.inputs['Color'])
    material.node_tree.links.new(emission.outputs[0],surface.inputs['Surface'])
    geometry.materials.append(material)
    scout = bpy.data.objects.new("Scout",geometry)
    scene.collection.objects.link(scout)
    camera_data = bpy.data.cameras.new("Portrait")
    camera_data.lens = 54
    camera_data.sensor_width = 36
    camera_data.clip_end = 2000
    camera = bpy.data.objects.new("Portrait",camera_data)
    scene.collection.objects.link(camera)
    camera.location = (0,-300,0)
    camera.rotation_euler = (pi/2,0,0)
    scene.camera = camera
    for name,yaw in angles:
        scout.rotation_euler = (0,0,math.radians(yaw))
        scene.render.filepath = str(OUT / f"scout-{index}{name}.png")
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    args = sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    outfits = [int(args[0])] if args else [0,1,2]
    angles = [("",12),("-left",-30),("-right",54)]
    if 'front' in args:
        angles = angles[:1]
    for outfit in outfits:
        parts.clear()
        Coat,Shade,Highlight,Scarf,Accent,Pack,GoldPink = PALETTES[outfit]
        Metal = W if outfit==1 else GOLD if outfit==2 else METAL
        trousers()
        coat()
        arms()
        backpack(outfit)
        face()
        hair(outfit)
        shade()
        export_mesh(outfit)
        render(outfit,angles)
