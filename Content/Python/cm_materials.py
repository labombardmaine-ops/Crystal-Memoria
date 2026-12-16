"""Crystal Memoria: extra voxel materials added in v0.5.

  /Game/Voxel/M_VoxelFade   - vertex-colored and masked; the scalar "Fade" (0 solid .. 1 gone) dithers it
                              away. House roofs and walls fade with it when the hero walks inside.
  /Game/Voxel/M_VoxelSlime  - translucent jelly: vertex color, a fresnel rim, a glossy highlight and a
                              "Flash" hit glow (FlashColor). "Opacity" sets how see-through it is.
  /Game/Voxel/M_SlimeResidue - a wet, glossy puddle that fades out with the scalar "Fade".

Called by cm_setup.py; can also be run on its own:
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_materials.py" -unattended -nosplash -nullrhi
"""
import unreal

FADE_PATH = "/Game/Voxel/M_VoxelFade"
SLIME_PATH = "/Game/Voxel/M_VoxelSlime"
RESIDUE_PATH = "/Game/Voxel/M_SlimeResidue"
SWAY_PATH = "/Game/Voxel/M_VoxelSway"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[CrystalMemoria materials] " + msg)


def fresh(path):
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    return tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def scalar(mat, name, default, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", default)
    return p


def const(mat, v, x, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    c.set_editor_property("r", v)
    return c


def custom(mat, code, out_type, inputs, x, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    ins = []
    for name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def dither(mat, x, y):
    d = mel.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, x, y)
    d.set_editor_property("material_function", unreal.load_asset(
        "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    return d


def make_fade_material():
    mat = fresh(FADE_PATH)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("used_with_static_lighting", False)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, -100)
    mel.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(const(mat, 0.85, -500, 50), "", unreal.MaterialProperty.MP_ROUGHNESS)
    fade = scalar(mat, "Fade", 0.0, -1100, 300)
    inv = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -850, 300)
    mel.connect_material_expressions(fade, "", inv, "")
    d = dither(mat, -600, 300)
    if not mel.connect_material_expressions(inv, "", d, "Alpha Threshold"):
        log("could not wire the fade dither")
    mel.connect_material_property(d, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    mel.recompile_material(mat)
    assets.save_asset(FADE_PATH, only_if_is_dirty=False)
    log("created " + FADE_PATH)


def make_slime_material():
    mat = fresh(SLIME_PATH)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("used_with_static_lighting", False)
    mat.set_editor_property("two_sided", False)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1200, -200)
    fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -1200, 100)
    fres.set_editor_property("exponent", 2.5)
    fres.set_editor_property("base_reflect_fraction", 0.05)
    flash = scalar(mat, "Flash", 0.0, -1200, 300)
    fcol = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1200, 420)
    fcol.set_editor_property("parameter_name", "FlashColor")
    fcol.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    opac = scalar(mat, "Opacity", 0.66, -1200, 560)

    base = custom(mat, "return VC.rgb * (0.8 + 0.15 * F);", unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  ["VC", "F"], -800, -200)
    # A cool rim glow, the slime's own color a little self-lit, plus the hit flash.
    emis = custom(mat, "return VC.rgb * 0.12 + float3(0.55, 0.85, 1.0) * F * 0.18 + FC.rgb * Fl * 4.0;",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["VC", "F", "FC", "Fl"], -800, 50)
    # Opaque-looking where the vertex color is dark (the core and the eyes), clearer at the rim.
    alpha = custom(mat, "float L = dot(VC.rgb, float3(0.3, 0.59, 0.11)); return saturate(Op + (0.45 - L) * 0.9 + F * 0.25 + Fl);",
                   unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["VC", "F", "Op", "Fl"], -800, 300)
    for node, pins in ((base, ("VC", "F")), (emis, ("VC", "F", "FC", "Fl")), (alpha, ("VC", "F", "Op", "Fl"))):
        src = {"VC": vc, "F": fres, "FC": fcol, "Fl": flash, "Op": opac}
        for p in pins:
            mel.connect_material_expressions(src[p], "", node, p)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(const(mat, 0.08, -500, 500), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(mat, 0.9, -500, 600), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    assets.save_asset(SLIME_PATH, only_if_is_dirty=False)
    log("created " + SLIME_PATH)


def make_residue_material():
    mat = fresh(RESIDUE_PATH)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("used_with_static_lighting", False)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, -100)
    fade = scalar(mat, "Fade", 0.0, -900, 200)
    mel.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    alpha = custom(mat, "return saturate((1.0 - Fade) * 0.75);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                   ["Fade"], -600, 200)
    mel.connect_material_expressions(fade, "", alpha, "Fade")
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(const(mat, 0.04, -500, 400), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(const(mat, 1.0, -500, 500), "", unreal.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    assets.save_asset(RESIDUE_PATH, only_if_is_dirty=False)
    log("created " + RESIDUE_PATH)


SWOOSH_PATH = "/Game/Voxel/M_Swoosh"


def make_swoosh_material():
    """Unlit, two-sided, additive-looking translucent ribbon for blade swooshes and flame trails:
    emissive = vertex color * Glow, opacity = vertex alpha * (1 - Fade)."""
    mat = fresh(SWOOSH_PATH)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_static_lighting", False)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, -100)
    glow = scalar(mat, "Glow", 2.0, -900, 150)
    fade = scalar(mat, "Fade", 0.0, -900, 300)
    emis = custom(mat, "return VC.rgb * G;", unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["VC", "G"], -500, -50)
    mel.connect_material_expressions(vc, "", emis, "VC")
    mel.connect_material_expressions(glow, "", emis, "G")
    alpha = custom(mat, "return saturate(A * (1.0 - F));", unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["A", "F"], -500, 250)
    mel.connect_material_expressions(vc, "A", alpha, "A")
    mel.connect_material_expressions(fade, "", alpha, "F")
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    assets.save_asset(SWOOSH_PATH, only_if_is_dirty=False)
    log("created " + SWOOSH_PATH)


OUTLINE_PATH = "/Game/Voxel/M_HeroOutline"
OUTLINE_HLSL = """
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float3 col = SceneTextureLookup(uv, 14, false).rgb;
float sd = SceneTextureLookup(uv, 1, false).r;
float cd = SceneTextureLookup(uv, 13, false).r;
// The hero writes custom depth; where it lies behind the scene, he is hidden.
bool hero = cd < 1e6;
bool hidden = hero && cd > sd + 8.0;
if (!hidden) return col;
// Rim: a neighbor without the hero means this is his outline.
float2 px = View.BufferSizeAndInvSize.zw * max(1.0, View.BufferSizeAndInvSize.y / 720.0) * 1.5;
float edge = 0;
edge += SceneTextureLookup(uv + float2(px.x, 0), 13, false).r > 1e6 ? 1 : 0;
edge += SceneTextureLookup(uv - float2(px.x, 0), 13, false).r > 1e6 ? 1 : 0;
edge += SceneTextureLookup(uv + float2(0, px.y), 13, false).r > 1e6 ? 1 : 0;
edge += SceneTextureLookup(uv - float2(0, px.y), 13, false).r > 1e6 ? 1 : 0;
float3 tint = Tint.rgb * max(dot(col, float3(0.3, 0.59, 0.11)), 0.05) * 0.6 + Tint.rgb * 0.25;
float3 fill = lerp(col, tint, 0.55 * Amount);
return edge > 0 ? lerp(fill, Tint.rgb * 2.2, Amount) : fill;
"""


def make_outline_material():
    """Post-process: where the hero (custom depth) is hidden behind a house, cliff or tree,
    draw his silhouette tinted with a bright rim so he is never lost."""
    mat = fresh(OUTLINE_PATH)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    loc = unreal.BlendableLocation
    mat.set_editor_property("blendable_location", getattr(loc, "BL_SCENE_COLOR_BEFORE_DOF", None) or getattr(loc, "BL_BEFORE_TRANSLUCENCY"))
    ids = []
    for k, tid in enumerate((unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, unreal.SceneTextureId.PPI_SCENE_DEPTH, unreal.SceneTextureId.PPI_CUSTOM_DEPTH)):
        t = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -1100, k * 160)
        t.set_editor_property("scene_texture_id", tid)
        ids.append(t)
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1100, 520)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.45, 0.85, 1.0, 1.0))
    amount = scalar(mat, "Amount", 1.0, -1100, 700)
    c = custom(mat, OUTLINE_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ["S0", "S1", "S2", "Tint", "Amount"], -600, 200)
    mel.connect_material_expressions(ids[0], "Color", c, "S0")
    mel.connect_material_expressions(ids[1], "Color", c, "S1")
    mel.connect_material_expressions(ids[2], "Color", c, "S2")
    mel.connect_material_expressions(tint, "", c, "Tint")
    mel.connect_material_expressions(amount, "", c, "Amount")
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    assets.save_asset(OUTLINE_PATH, only_if_is_dirty=False)
    log("created " + OUTLINE_PATH)


SWAY_CODE = r"""
// v0.8.0: plants lean away from up to three pushers (xyz = feet, w = reach in cm) and stir in a light breeze.
// W (vertex alpha) is 0 at the plant's foot and 1 from about half a metre up.
float3 Off = 0;
// Vector parameters reach a Custom node as float3, so the reach (w) comes in on its own pins R0..R2.
float3 Ps[3] = { P0, P1, P2 };
float Rs[3] = { R0, R1, R2 };
for (int i = 0; i < 3; ++i)
{
    float4 P = float4(Ps[i], Rs[i]);
    float2 D = WP.xy - P.xy;
    float L = length(D);
    float Near = saturate(1 - L / max(P.w, 1)) * saturate(1 - abs(WP.z - P.z - 30) / 160);
    float2 Dir = L > 1 ? D / L : float2(1, 0);
    Off.xy += Dir * Near * Push;
    Off.z -= Near * Push * 0.35;
}
float Ph = Time * 1.7 + WP.x * 0.011 + WP.y * 0.013;
Off.xy += float2(sin(Ph), cos(Ph * 0.8)) * Breeze;
return Off * W * W;
"""


def make_sway_material():
    """M_VoxelSway: vertex-colored like M_Voxel, with a World Position Offset bend for brush-by plants."""
    mat = fresh(SWAY_PATH)
    mat.set_editor_property("used_with_static_lighting", False)
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, -200)
    mel.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(const(mat, 0.85, -500, 0), "", unreal.MaterialProperty.MP_ROUGHNESS)
    c = custom(mat, SWAY_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
               ["WP", "W", "P0", "P1", "P2", "R0", "R1", "R2", "Time", "Push", "Breeze"], -400, 300)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, 200)
    mel.connect_material_expressions(wp, "", c, "WP")
    mel.connect_material_expressions(vc, "A", c, "W")
    for i, y in ((0, 300), (1, 400), (2, 500)):
        v = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
        v.set_editor_property("parameter_name", "Pusher%d" % i)
        v.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, -10000000.0, 0.0))
        mel.connect_material_expressions(v, "", c, "P%d" % i)
        mel.connect_material_expressions(v, "A", c, "R%d" % i)
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -900, 600)
    mel.connect_material_expressions(t, "", c, "Time")
    mel.connect_material_expressions(scalar(mat, "Push", 16.0, -900, 700), "", c, "Push")
    mel.connect_material_expressions(scalar(mat, "Breeze", 1.2, -900, 800), "", c, "Breeze")
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(mat)
    assets.save_asset(SWAY_PATH, only_if_is_dirty=False)
    log("created " + SWAY_PATH)


def make_all():
    make_sway_material()
    make_fade_material()
    make_slime_material()
    make_residue_material()
    make_swoosh_material()
    make_outline_material()


if __name__ == "__main__":
    make_all()
