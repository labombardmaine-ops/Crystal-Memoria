"""Crystal Memoria v0.7.1: the swelling sea (/Game/Voxel/M_SeaSwell).

The same look as M_VoxelWater (vertex colours, blocky glints, sky mirror and fresnel), on a
tessellated sheet that ACMSea builds over the sea. World position offset lifts the sheet into
slow swells over open water; toward the shore they rise, tighten and steepen, break, wash a little
way up the beach (the sheet's edge sits just under the sand) and leave foam that lingers and
dissolves voxel by voxel. UV0.x = signed distance to the shoreline in tiles (negative on the
beach), UV0.y = edge fade (0 where the sheet meets the flat far sea).

The swell must match CMSea::SwellOffset in Source/CrystalMemoria/World/CMSea.cpp (bobbers and
boats ride it).
"""
import unreal
import cm_water

SEA_PATH = "/Game/Voxel/M_SeaSwell"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary

SWELL = """
float d = U.x; float fade = U.y;
float dp = max(d, 0.0);
float ph = 0.9 * (d - 4.0 * exp(-dp / 3.0)) + T * 1.1;
float s = 0.5 + 0.5 * sin(ph);
float crest = pow(s, lerp(1.0, 3.0, exp(-dp / 2.0)));
float irr = 0.75 + 0.25 * sin(WP.x * 0.0021 + T * 0.37) * sin(WP.y * 0.0017 - T * 0.29 + 1.3);
float Amp = d >= 0.0 ? (6.0 + 16.0 * exp(-dp / 2.5)) * irr : 34.0 * exp(d * 1.5) * irr;
float cross = 3.0 * sin(WP.x * 0.0011 + WP.y * 0.0007 + T * 0.7) * saturate(d / 4.0);
float h = (Amp * (crest - (d >= 0.0 ? 0.35 : 0.0)) + cross) * fade;
"""

FOAM = SWELL + """
float u = frac((ph - 1.5708) / 6.2831853);
float linger = saturate(1.0 - u / 0.45);
float nearS = d >= 0.0 ? exp(-dp / 1.2) : 1.0;
float2 q = floor(WP.xy / 12.5);
float n = frac(sin(dot(q, float2(12.9898, 78.233))) * 43758.5453);
float foam = step(n, linger * nearS * 1.15 * irr);
foam = max(foam, smoothstep(0.86, 1.0, s) * nearS * step(0.3, n));
"""


def custom(mat, code, out_type, x, y, names=("VC", "WP", "T", "U")):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    ins = []
    for name in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def make_sea_material():
    if assets.does_asset_exist(SEA_PATH):
        assets.delete_asset(SEA_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_SeaSwell", "/Game/Voxel", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("used_with_static_lighting", False)
    for prop, val in (("allow_front_layer_translucency", True), ("screen_space_reflections", True)):
        try:
            mat.set_editor_property(prop, val)
        except Exception as e:
            unreal.log("could not set %s: %s" % (prop, e))

    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1400, -100)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 100)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1400, 300)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 450)

    W = cm_water.WAVES
    # Swell bands: troughs a little darker, crests catching the light (WPO doesn't relight the
    # surface, so this is what makes the swells read from above).
    band = "float band = 0.8 + 0.42 * crest * saturate(Amp / 10.0) * fade;"
    base = custom(mat, W + FOAM + band + "return lerp(VC.rgb * band * (0.92 + 0.12 * B) + Glint * 0.08, float3(0.93, 0.97, 1.0), foam);",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, -800, -150)
    emis = custom(mat, W + FOAM + band + "return VC.rgb * band * 0.10 + Glint * float3(0.55, 0.85, 1.0) * 0.3 * (1.0 - foam) + foam * 0.12;",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT3, -800, 100)
    opac = custom(mat, FOAM + "float L = dot(VC.rgb, float3(0.3, 0.59, 0.11)); return max(saturate(0.62 + L * 0.35), foam * 0.97);",
                  unreal.CustomMaterialOutputType.CMOT_FLOAT1, -800, 350)
    wpo = custom(mat, SWELL + "return float3(0, 0, h);", unreal.CustomMaterialOutputType.CMOT_FLOAT3, -800, 600)

    refl = mel.create_material_expression(mat, unreal.MaterialExpressionReflectionVectorWS, -1500, 800)
    cube = None
    tex = unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap")
    if tex:
        cube = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1200, 800)
        cube.set_editor_property("texture", tex)
        mel.connect_material_expressions(refl, "", cube, "UVs")
    mfres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -1200, 1000)
    mfres.set_editor_property("exponent", 3.0)
    mfres.set_editor_property("base_reflect_fraction", 0.12)
    mirror = custom(mat, "return (E + S * (0.03 + F * 0.5)) * (0.06 + 0.94 * D);",
                    unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 150, names=("E", "S", "F", "D"))
    mel.connect_material_expressions(emis, "", mirror, "E")
    if cube:
        mel.connect_material_expressions(cube, "RGB", mirror, "S")
    mel.connect_material_expressions(mfres, "", mirror, "F")
    mel.connect_material_expressions(cm_water.daylight_node(mat, -1200, 1150), "", mirror, "D")

    fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -800, 520)
    fres.set_editor_property("exponent", 4.0)
    fres.set_editor_property("base_reflect_fraction", 0.04)
    opac_mix = custom(mat, "return saturate(O + F * 0.35);", unreal.CustomMaterialOutputType.CMOT_FLOAT1, -400, 400, names=("O", "F"))
    mel.connect_material_expressions(opac, "", opac_mix, "O")
    mel.connect_material_expressions(fres, "", opac_mix, "F")

    for node in (base, emis, opac, wpo):
        mel.connect_material_expressions(vc, "", node, "VC")
        mel.connect_material_expressions(wp, "", node, "WP")
        mel.connect_material_expressions(tm, "", node, "T")
        mel.connect_material_expressions(uv, "", node, "U")

    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mirror, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opac_mix, "", unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 550)
    rough.set_editor_property("r", 0.04)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 650)
    spec.set_editor_property("r", 0.5)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    mel.recompile_material(mat)
    assets.save_asset(SEA_PATH, only_if_is_dirty=False)
    unreal.log("[CrystalMemoria sea] created " + SEA_PATH)


if __name__ == "__main__":
    make_sea_material()
