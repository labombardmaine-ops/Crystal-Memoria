"""Crystal Memoria: stylized voxel water material (/Game/Voxel/M_VoxelWater).

Translucent, lit with forward shading so the sun glints off it. Base color comes from vertex
colors (deep in the middle, light near the banks, foam at the edge). A slow shimmer is computed
on the voxel grid (12.5 cm cells), so the ripples and glints move in blocky steps that match the
rest of the world. Called by cm_setup.py; can also be run on its own:
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_water.py" -unattended -nosplash -nullrhi
"""
import unreal

WATER_PATH = "/Game/Voxel/M_VoxelWater"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary

# Shared HLSL: R = ripple (-1..1), G = glint (0..1).
WAVES = """
float3 Q = floor(WP / 12.5);
float A = sin(Q.x * 0.55 + T * 1.3) * sin(Q.y * 0.47 - T * 1.05);
float B = sin((Q.x + Q.y) * 0.31 + T * 0.8) * 0.5 + sin((Q.x - Q.y) * 0.23 - T * 0.6) * 0.5;
float H = frac(sin(dot(Q.xy, float2(12.9898, 78.233))) * 43758.5453);
float Glint = saturate((A * 0.6 + B * 0.4) - 0.58) * 3.0 * step(0.45, H);
"""


def log(msg):
    unreal.log("[CrystalMemoria water] " + msg)


def custom(mat, code, out_type, x, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    ins = []
    for name in ("VC", "WP", "T"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


MPC_PATH = "/Game/Voxel/MPC_World"


def ensure_mpc():
    """The world parameter collection: "Daylight" (1 day .. 0 night), set by the day/night cycle,
    so reflected sky in the water and crystals dims at night."""
    if assets.does_asset_exist(MPC_PATH):
        return unreal.load_asset(MPC_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mpc = tools.create_asset("MPC_World", "/Game/Voxel", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    p = unreal.CollectionScalarParameter()
    p.set_editor_property("parameter_name", "Daylight")
    p.set_editor_property("default_value", 1.0)
    mpc.set_editor_property("scalar_parameters", [p])
    assets.save_asset(MPC_PATH, only_if_is_dirty=False)
    return mpc


def daylight_node(mat, x, y):
    n = mel.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    n.set_editor_property("collection", ensure_mpc())
    n.set_editor_property("parameter_name", "Daylight")
    return n


def make_water_material():
    if assets.does_asset_exist(WATER_PATH):
        assets.delete_asset(WATER_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_VoxelWater", "/Game/Voxel", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("used_with_static_lighting", False)
    # Reflections: Lumen front-layer translucency reflections (switched on by the hero camera's
    # post-process settings), with screen-space reflections as the fallback at low quality.
    for prop, val in (("allow_front_layer_translucency", True), ("screen_space_reflections", True)):
        try:
            mat.set_editor_property(prop, val)
        except Exception as e:
            log("could not set %s: %s" % (prop, e))

    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1200, -100)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1200, 100)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1200, 300)

    base = custom(mat, WAVES + "return VC.rgb * (0.92 + 0.12 * B) + Glint * 0.25;",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, -150)
    emis = custom(mat, WAVES + "return VC.rgb * 0.10 + Glint * float3(0.55, 0.85, 1.0) * 0.9;",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 100)
    # Mirror: the sky cube map reflected in the surface, strongest at grazing angles (fresnel),
    # rippled by the same blocky waves, on top of Lumen's reflections of the banks.
    refl = mel.create_material_expression(mat, unreal.MaterialExpressionReflectionVectorWS, -1500, 700)
    cube = None
    for cp in ("/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap",):
        tex = unreal.load_asset(cp)
        if tex:
            cube = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1200, 700)
            cube.set_editor_property("texture", tex)
            mel.connect_material_expressions(refl, "", cube, "UVs")
    mfres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -1200, 900)
    mfres.set_editor_property("exponent", 3.0)
    mfres.set_editor_property("base_reflect_fraction", 0.12)
    mirror = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 150)
    mirror.set_editor_property("code", "return (E + S * (0.03 + F * 0.5)) * (0.06 + 0.94 * D);")
    mirror.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mins = []
    for name in ("E", "S", "F", "D"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        mins.append(ci)
    mirror.set_editor_property("inputs", mins)
    mel.connect_material_expressions(emis, "", mirror, "E")
    if cube:
        mel.connect_material_expressions(cube, "RGB", mirror, "S")
    mel.connect_material_expressions(mfres, "", mirror, "F")
    mel.connect_material_expressions(daylight_node(mat, -1200, 1050), "", mirror, "D")
    # Foam (bright vertex colors) is nearly opaque, open water lets the stepped bed show through.
    opac = custom(mat, "float L = dot(VC.rgb, float3(0.3, 0.59, 0.11)); return saturate(0.62 + L * 0.35);",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1, -700, 350)
    # Fresnel: looking across the water (grazing angles) it turns more mirror-like and opaque, so
    # the banks, trees and sky reflect; looking straight down you see the bed.
    fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -700, 520)
    fres.set_editor_property("exponent", 4.0)
    fres.set_editor_property("base_reflect_fraction", 0.04)
    opac_mix = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 400)
    # v0.8.0 voxel look: how much water lies behind this pixel (scene depth minus the surface's
    # depth). Thin water at the banks fades out softly instead of ending in a hard line, the
    # stepped bed shows through the shallows, and deep water reads deep.
    opac_mix.set_editor_property("code", "float Th = max(SD - PD, 0.0); float Deep = saturate(Th / 110.0); "
                                         "return saturate(O * (0.3 + 0.7 * Deep) + F * 0.35 * saturate(Th / 25.0));")
    opac_mix.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for name in ("O", "F", "SD", "PD"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    opac_mix.set_editor_property("inputs", ins)
    mel.connect_material_expressions(opac, "", opac_mix, "O")
    mel.connect_material_expressions(fres, "", opac_mix, "F")
    sd = mel.create_material_expression(mat, unreal.MaterialExpressionSceneDepth, -700, 700)
    pd = mel.create_material_expression(mat, unreal.MaterialExpressionPixelDepth, -700, 800)
    mel.connect_material_expressions(sd, "", opac_mix, "SD")
    mel.connect_material_expressions(pd, "", opac_mix, "PD")
    for node in (base, emis, opac):
        mel.connect_material_expressions(vc, "", node, "VC")
        mel.connect_material_expressions(wp, "", node, "WP")
        mel.connect_material_expressions(tm, "", node, "T")

    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mirror, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opac_mix, "", unreal.MaterialProperty.MP_OPACITY)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 500)
    rough.set_editor_property("r", 0.04)  # near-mirror: crisp Lumen reflections
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 600)
    spec.set_editor_property("r", 0.5)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    mel.recompile_material(mat)
    assets.save_asset(WATER_PATH, only_if_is_dirty=False)
    log("created " + WATER_PATH)


if __name__ == "__main__":
    make_water_material()
