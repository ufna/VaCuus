# Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
"""Create a Niagara sprite and matching UI filter in /Game/VaCuusRefraction.

    UnrealEditor-Cmd MyGame.uproject -run=pythonscript -EnablePlugins=PythonScriptPlugin \
        -script=<absolute-path-to>/author_preview_refraction.py -unattended -nullrhi

Re-running preserves existing assets. Use your project's editor to author
the graphs and reference both materials in the cook.
"""
import os

import unreal as ue


ROOT = "/Game/VaCuusRefraction"
INCLUDE = "/Plugin/VaCuus/Public/VaCuusRefraction.ush"
lib = ue.MaterialEditingLibrary


def node(mat, expression, x, y, **settings):
    result = lib.create_material_expression(mat, expression, x, y)
    for name, value in settings.items():
        result.set_editor_property(name, value)
    return result


def custom(mat, name, code, inputs, sprite=False):
    pins = []
    for pin_name in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        pins.append(pin)
    kind = ue.CustomMaterialOutputType
    shader = node(mat, ue.MaterialExpressionCustom, -520, -150, description=name,
                  include_file_paths=[INCLUDE], code=code, inputs=pins,
                  output_type=kind.CMOT_FLOAT4 if sprite else kind.CMOT_FLOAT3)
    if sprite:
        offset = ue.CustomOutput()
        offset.set_editor_property("output_name", "RefractionUV")
        offset.set_editor_property("output_type", kind.CMOT_FLOAT2)
        shader.set_editor_property("additional_outputs", [offset])
    for pin_name, (source, output) in inputs.items():
        if not lib.connect_material_expressions(source, output, shader, pin_name):
            raise RuntimeError(f"Cannot connect {name} input {pin_name}")
    return shader


def connect(source, output, prop):
    if not lib.connect_material_property(source, output, prop):
        raise RuntimeError(f"Cannot connect {source.get_name()} to {prop}")


def sprite(mat):
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ALPHA_COMPOSITE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("translucency_pass", ue.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    mat.set_editor_property("refraction_method", ue.RefractionMode.RM_2D_OFFSET)
    mat.set_editor_property("used_with_niagara_sprites", True)
    shader = custom(mat, "Refracting pulse", """
float2 p = Coords * 2. - 1.;
float d = length(p) - lerp(.12, .84, Life);
float a = saturate(Tint.a) * sin(3.14159265 * saturate(Life));
float band = exp(-95. * d*d) * (1.-smoothstep(.88,1.,length(p)));
float2 delta = -p * (a * band * Strength);
return VaCuusRefractingSprite(Tint.rgb, .36*a*band, delta, RefractionUV);
""", {
        "Coords": (node(mat, ue.MaterialExpressionTextureCoordinate, -970, -480), ""),
        "Life": (node(mat, ue.MaterialExpressionParticleRelativeTime, -970, -290), ""),
        "Tint": (node(mat, ue.MaterialExpressionParticleColor, -970, -80), "RGBA"),
        "Strength": (node(mat, ue.MaterialExpressionScalarParameter, -970, 215,
                          parameter_name="Strength", default_value=.035), ""),
    }, sprite=True)
    for i, prop in enumerate((ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY)):
        mask = node(mat, ue.MaterialExpressionComponentMask, -185, -240 + 180*i,
                    r=not i, g=not i, b=not i, a=bool(i))
        if not lib.connect_material_expressions(shader, "return", mask, ""):
            raise RuntimeError("Cannot connect pulse colour and opacity")
        connect(mask, "", prop)
    connect(shader, "RefractionUV", ue.MaterialProperty.MP_REFRACTION)


def background(mat):
    mat.set_editor_property("material_domain", ue.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    # The scene component overrides this neutral texture at registration.
    black = ue.EditorAssetLibrary.load_asset("/Engine/EngineResources/Black")
    shader = custom(mat, "Refract the background", """
return VaCuusRefractLayer(Coords, BaseRGB, Offsets, OffsetsSampler,
                          float4(Origin.xy, Extent.xy), Feather);
""", {
        "Coords": (node(mat, ue.MaterialExpressionTextureCoordinate, -1030, -690), ""),
        "BaseRGB": (node(mat, ue.MaterialExpressionVertexColor, -1030, -520), "RGB"),
        "Offsets": (node(mat, ue.MaterialExpressionTextureObjectParameter, -1030, -250,
                         parameter_name="NiagaraOffsets", texture=black), ""),
        "Origin": (node(mat, ue.MaterialExpressionVectorParameter, -1030, 60,
                        parameter_name="Origin", default_value=ue.LinearColor(0, 0, 0, 0)), ""),
        "Extent": (node(mat, ue.MaterialExpressionVectorParameter, -1030, 310,
                        parameter_name="Extent", default_value=ue.LinearColor(1, 1, 0, 0)), ""),
        "Feather": (node(mat, ue.MaterialExpressionScalarParameter, -1030, 560,
                         parameter_name="Feather", default_value=12.), ""),
    })
    connect(shader, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)


def author(name, build):
    path = ROOT + "/" + name
    content = ue.Paths.convert_relative_path_to_full(ue.Paths.project_content_dir())
    file = os.path.join(content, ROOT[len("/Game/"):], name + ".uasset")
    if os.path.exists(file) or ue.EditorAssetLibrary.does_asset_exist(path):
        ue.log("Keeping " + path)
        return
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, ue.Material, ue.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("Cannot create " + path)
    build(mat)
    if not ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("Cannot save " + path)
    ue.log("Authored " + path)


if not ue.PluginBlueprintLibrary.get_plugin_content_dir("VaCuus"):
    raise RuntimeError("Enable VaCuus before generating the refraction materials")
author("M_VaCuusPulse", sprite)
author("M_VaCuusRefract", background)
