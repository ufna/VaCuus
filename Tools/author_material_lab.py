# Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
"""Author the Material Lab library with the project's Unreal Editor.

    UnrealEditor-Cmd MyGame.uproject -run=pythonscript -EnablePlugins=PythonScriptPlugin \
        -script=<absolute-path-to>/author_material_lab.py -unattended -nullrhi

Run with the oldest engine you intend to support. Existing files are
preserved. To regenerate, close Unreal and move the original M_Lab_*.uasset
files out of plugin Content/Materials before running the script.
"""
import os

import unreal


# Each Custom node is self-contained so a material can be migrated to another
# project without any noise textures, include files or Material Functions.
HEADER = """
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float aa = max(fwidth(p.x), fwidth(p.y));
float v = saturate(Amount);
float t = Seconds;
float3 dye = saturate(Pigment);
"""

PLASMA = """
// Six curling magnetic filaments over a blue corona.
float rimR = .56 + .09 * v + .011 * sin(2.4 * t);
float2 z = p * 3.2;
float field = 0.;
[unroll] for (int i = 0; i < 4; ++i) {
    z += .58 * sin(z.yx * float2(1.7,-1.3) + t * float2(.94,-.77));
    z = float2(.82*z.x-.57*z.y,.57*z.x+.82*z.y);
    field += .25 * cos(z.x * 2. + sin(z.y * 1.3 + .8 * t));
}
float d = r - rimR;
float edge = d + .055 * field;
// Domain-warped turbulence bends each filament into a fan of fine strands.
// Fade the smallest ripples once their projected width falls below a pixel.
float2 vortex = p*16. + field*3. + float2(1.7,-1.3)*t;
vortex += 1.4*sin(vortex.yx*float2(.7,-.9) + t*.6);
float curl = sin(vortex.x) * cos(vortex.y);
curl += .39*sin(2.6*vortex.y + 3.*curl + t) * (1.-smoothstep(.01,.04,aa));
curl += .14*sin(6.7*vortex.x + 5.*curl - t) * (1.-smoothstep(.004,.016,aa));
float thread = edge + .025*curl;
float ripples = abs(frac(5.*thread + 1.7*field + .32*curl - .23*t) - .5);
float flux = exp(-ripples*14.) * (1.-smoothstep(.006,.026,aa));
float beam = 0.;
[unroll] for (int i = 0; i < 6; ++i) {
    float a = i * 1.0472 + .49 * t - r * 2.1 + .21 * sin(i * 7. + t * 1.3);
    float2 n = float2(cos(a), sin(a));
    float path = dot(p, float2(-n.y,n.x)) + .065 * field + .023 * curl;
    float filament = exp(-abs(path) * 18.) + 2.2 * exp(-abs(path) / max(.004, aa));
    filament += .94 * exp(-abs(path-.028*(1.+curl)) / max(.002, aa));
    filament += .62 * exp(-abs(path+.053*(1.-field)) / max(.002, aa));
    beam += filament * smoothstep(0.,.21,dot(p,n));
}
float core = exp(-r * r * 48.);
float ring = exp(-abs(edge) * 37.) + .42 * exp(-abs(thread) * 180.);
float rays = exp(-abs(edge) * 8.) * (.35 + field * .23 + curl * .21);
float fill = 1. - smoothstep(-.02,.04,edge);
float storms = flux * (.25 + .15*curl + .1*field);
float corona = exp(-abs(thread - .044) * 98.) * (.6+.5*curl);
float lit = core * 3.7 + ring * 1.3 + rays + fill * (beam * .53 + .06 + field * .07 + storms) + corona;
float heat = .3 + v * .92;
float3 rgb = dye * lit * heat + float3(.018,.006,.12) * (fill * (.68 + .24*curl) + rays * 2.);
rgb += (.9 * core + .44 * ring * ring + beam * .063 * fill + corona*.16) * heat;
float a = saturate(fill * .99 + ring + rays * 1.5 + .72 * exp(-abs(edge)*7.) + corona);
return float4(rgb, a * (1.-smoothstep(.88,1.,r)) * Coverage);
"""

HOLO = """
// Orthographic projection of a turning octahedron. Its facets and the
// projector rings use different phases to keep the silhouette readable.
p.y += .10 + sin(1.7*t) * .045;
p.x += .007 * sin(t*18.) * exp(-abs(frac(p.y*.54-t*.18)-.45)*65.);
float s = abs(sin(t * .63));
float c = abs(cos(t * .63));
float w = max(s,c);
float h = .60;
float crossSection = saturate(1.-abs(p.y)/h);
float oblique = sin(t*1.26) * .28 * crossSection;
float shape = abs(p.x) - crossSection * w * .57;
shape = max(shape, abs(p.y)-h);
float facet = abs(p.x - oblique);
float equator = abs(p.y - .095 + .15 * abs(p.x-oblique));
float lines = min(facet,equator);
float body = 1.-smoothstep(-aa,aa,shape);
float edge = exp(-abs(shape)*51.);
float prism = saturate(.35 + .44 * sign(p.x-oblique)*sin(t*1.26) - p.y*.4);
float pattern = .65+.35*sin(p.y*232.+t*9.);
float sweep = exp(-abs(p.y-.52*sin(1.6*t))*24.);
float grid = exp(-lines*120.);
float arc = length(float2(p.x,(p.y-.78)*5.));
float rings = exp(-abs(arc-.56)*54.) + exp(-abs(arc-.43)*36.);
float light = pattern * (prism * body + grid * body + sweep * body) + edge + rings;
float3 rgb = dye * (.32+v) * (light*1.8 + .14) + .62*(edge*edge + grid*body + rings*sweep);
float halo = exp(-r*r*3.1);
return float4(rgb,saturate(.38*halo + body*.52 + light) * Coverage);
"""

FROST = """
// A travelling freeze front, with ice facets formed by the gap between
// the two closest jittered crystal centres.
float2 q = p * 5.2;
float2 tile = floor(q);
float2 st = frac(q);
float nearD = 10.;
float nextD = 10.;
float facet = 0.;
[unroll] for(int j=-1; j<=1; ++j) {
    [unroll] for(int i=-1; i<=1; ++i) {
        float2 n = float2(i,j);
        float2 h = frac((tile+n)*float2(.3183099,.3678794));
        h = frac((h + dot(h, h.yx+19.19)) * 37.17);
        float2 offset = n + .15 + .7*h - st;
        float dst = dot(offset,offset);
        nextD = min(nextD, max(nearD,dst));
        facet = dst < nearD ? h.x : facet;
        nearD = min(nearD,dst);
    }
}
float vein = exp(-(nextD - nearD)*21.);
float ring = r + .068*sin(p.x*13. + p.y*7.) + .085*facet;
float freezeAt = .82 - .68*v + .055*sin(t*1.8);
float frozen = smoothstep(freezeAt-.12,freezeAt+.06,ring);
float snow = exp(-abs(ring-freezeAt)*15.);
float shine = pow(saturate(cos(21.*facet+t*1.9)),10.);
float3 rgb = dye * (.18 + .52*facet + .65*vein + .21*shine);
rgb += snow*.55 + vein*.31 + .12*shine;
float mask = smoothstep(0.,.18,frozen + snow*.25) * (1.-smoothstep(.80,.92,r));
return float4(rgb, mask * saturate(.39 + vein + facet*.58 + snow) * Coverage);
"""

SHIELD = """
// A spherical hex mesh and a wave refracting from the impact site.
float radius = .76;
float curvature = sqrt(saturate(1.-r*r/(radius*radius)));
float2 q = p * (7.2 - curvature * 2.2) + float2(t*.08,-t*.11);
float2 f = float2(1.,1.73205);
float2 a = (frac(q/f)-.5)*f;
float2 b = (frac(q/f+.5)-.5)*f;
float2 cell = abs(dot(a,a) < dot(b,b) ? a : b);
float edge = .5 - max(cell.x,dot(cell,float2(.5,.866025)));
float hexLine = 1.-smoothstep(.012,.024+aa*3.0,abs(edge));
float phase = frac(t*.45);
float impact = length(p - float2(-.18,-.21));
float wave = exp(-abs(impact-phase*1.32)*17.)*(1.-phase);
float shell = pow(1.-curvature,2.);
float hit = (2.4*wave+exp(-phase*13.-impact*6.))*v;
float body = 1.-smoothstep(radius-aa,radius+aa,r);
float rim = exp(-abs(r-radius)*42.);
float3 rgb = dye * (.21 + hexLine*.61 + shell + rim + hit)*(.61+v) + hit*hit*.32 + .3*rim;
float mask = body*(.34+hexLine*.45+shell*.48+hit) + rim;
return float4(rgb, saturate(mask) * Coverage);
"""

LOOT = """
// Bevelled chamfered frame. A glint follows each edge, and motes
// rise at several speeds around the collectible inside it.
float2 q = abs(p);
float d = max(max(q.x,q.y)-.70,(q.x+q.y-1.19)*.7071);
float edge = min(abs(d), abs(d+.064));
float band = exp(-edge*56.);
float rim = exp(-edge*12.);
float glyph = (1.-smoothstep(.009,.02,abs(d-.062))) * step(0., sin(28.*(p.x+p.y)));
float streak = exp(-abs(p.x + p.y*.66 - 1.45*sin(t*1.32)) * 17.);
float sparks = 0.;
[unroll] for (int i=0;i<3;++i) {
    float2 x = (p+float2(7.23*i,t*(.23+.085*i))) * (5. + i);
    float n = frac(dot(floor(x),float2(.3183099,.3678794)));
    float2 h = abs(frac(x)-.5);
    float k = exp(-length(h) * (18.+i*5.));
    sparks += k * smoothstep(.5,.86,n) * (1.+sin(t*4.+n*31.));
}
float fire = rim * (.38 + .29 * sin(23.*p.x + t*1.7) * cos(29.*p.y - t*1.5));
float glow = band + fire + glyph*.79 + 2.*sparks + rim*streak*2.;
float3 rgb = dye * (.22 + 1.8 * glow) * (.36+v) + glow*glow*.23;
float inside = (1.-smoothstep(-.09,.0,d))*.16;
float a = saturate(inside + glow + .38 * rim) * (1.-smoothstep(.12,.25,d));
return float4(rgb, a * Coverage);
"""

LIQUID = """
// A glass gauge with a meniscus, two moving wave crests and trapped air.
float wave = (sin(7.*p.x + t*2.7) + .6*sin(13.*p.x-t*3.9)) * .046;
float level = (.50-v)*1.62;
float depth = p.y-wave-level;
float fill = smoothstep(-aa,aa,depth);
float rear = smoothstep(-aa,aa,p.y+wave*.74-level+.04);
float meniscus = exp(-abs(depth)*82.);
float2 q = (p+float2(0.,t*.19)) * 7.;
float jitter = frac(floor(q.x)*.3347);
q.y += jitter*7.;
float2 local = frac(q)-.5;
float bubble = exp(-abs(length(local)-(.03+.08*jitter))*48.)*smoothstep(.31,.41,frac(floor(q.y)*.413+jitter));
float radius = .75;
float glow = exp(-abs(r-radius)*45.);
float highlight = exp(-abs(r-.66)*76.) * smoothstep(.48,.82,-p.x-p.y) * smoothstep(.17,.55,-p.x);
float visible = 1.-smoothstep(radius-aa,radius+aa,r);
float3 rgb = dye * (.11 + rear*.32 + fill*(.61 - .35*p.y + .36*bubble) + .68*glow);
rgb += glow*.49 + highlight*.89 + .58*meniscus + fill*bubble*.32;
float alpha = visible * (.19 + .52*rear + fill*.4 + meniscus + highlight) + glow;
return float4(rgb, saturate(alpha)*Coverage);
"""

PRISM = """
// Vertex Color comes from the current input layer in the VaCuus filter pass.
float phase = UV.x * 5.8 + UV.y * 2.8 - t;
float3 spectral = .54 + .46*cos(phase+float3(.0,2.1,4.2));
float3 color = LayerRGB * lerp(float3(1.,1.,1.), .27+dye*spectral, v);
return float4(color, 1.0);
"""

EFFECTS = {
    "Plasma": (PLASMA, (1., .113, .018)),
    "Holo": (HOLO, (.03, .86, 1.)),
    "Frost": (FROST, (.11, .56, 1.)),
    "Shield": (SHIELD, (.32, .06, 1.)),
    "Loot": (LOOT, (1., .54, .02)),
    "Liquid": (LIQUID, (.025, .94, .42)),
    "Prism": (PRISM, (1., 1., 1.)),
}
ROOT = "/VaCuus/Materials"
lib = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
# At commandlet startup the Asset Registry can still be empty. Check the
# filesystem too, including packages from an unreadable newer UE version.
content_dir = unreal.PluginBlueprintLibrary.get_plugin_content_dir("VaCuus")
if not content_dir:
    raise RuntimeError("Enable the VaCuus plugin in the target project")
directory = os.path.join(unreal.Paths.convert_relative_path_to_full(content_dir), "Materials")


def author(key, code, tint):
    name = "M_Lab_" + key
    path = ROOT + "/" + name
    if os.path.isfile(os.path.join(directory, name + ".uasset")) or assets.does_asset_exist(path):
        unreal.log("Keeping " + path)
        return
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, ROOT, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("Could not create " + path)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -910, -340)
    time = lib.create_material_expression(mat, unreal.MaterialExpressionTime, -910, -155)
    power = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -910, 8)
    power.set_editor_property("parameter_name", "Power")
    power.set_editor_property("default_value", .72)
    color = lib.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -910, 210)
    color.set_editor_property("parameter_name", "Tint")
    color.set_editor_property("default_value", unreal.LinearColor(*tint, 1.))
    inputs = [("UV", uv, ""), ("Seconds", time, ""), ("Amount", power, ""), ("Pigment", color, "RGB")]
    if key == "Prism":
        vertex = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -910, 510)
        inputs.append(("LayerRGB", vertex, ""))
    else:
        inputs.append(("Coverage", color, "A"))
    shader = lib.create_material_expression(mat, unreal.MaterialExpressionCustom, -520, -45)
    shader.set_editor_property("description", "Lab " + key)
    shader.set_editor_property("code", HEADER + code)
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    sockets = []
    for pin_name, _, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        sockets.append(pin)
    shader.set_editor_property("inputs", sockets)
    for pin_name, node, output in inputs:
        if not lib.connect_material_expressions(node, output, shader, pin_name):
            raise RuntimeError("Could not connect " + path + " input " + pin_name)
    for i, prop in enumerate((unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_OPACITY)):
        mask = lib.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -185, -60+185*i)
        for channel in "rgba":
            mask.set_editor_property(channel, (channel == "a") == bool(i))
        if not (lib.connect_material_expressions(shader, "", mask, "") and
                lib.connect_material_property(mask, "", prop)):
            raise RuntimeError("Could not connect " + path + " output " + str(i))
    # The null RHI authoring commandlet has no renderer. Save for compilation at load or cook.
    if not assets.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Could not save " + path)
    unreal.log("Authored " + path)


for effect_name, (effect_code, effect_tint) in EFFECTS.items():
    author(effect_name, effect_code, effect_tint)
