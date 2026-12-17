"""Crystal Memoria: shiny crystal material (/Game/Voxel/M_Crystal) for the Memory Crystal and the
guardian statue's gems.

Opaque and glossy (Lumen and screen-space reflections pick up the town), plus a sky cube map
reflected in it, a fresnel rim that brightens toward the edges, and an inner glow. Same
parameters as M_Voxel so the actors can swap it in: "BodyBrightness" (inner glow), "Flash" and
"FlashColor" (the pulse). Base color comes from the voxel vertex colors.
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_crystal.py" -unattended -nosplash -nullrhi
"""
import unreal

PATH = "/Game/Voxel/M_Crystal"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary
CUBES = [
    "/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap",
    "/Engine/MapTemplates/daylight.daylight",
    "/Engine/EngineMaterials/DefaultCubemap.DefaultCubemap",
]


def log(msg):
    unreal.log("[CrystalMemoria crystal] " + msg)


def scalar(mat, name, default, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", default)
    return p


def make():
    if assets.does_asset_exist(PATH):
        assets.delete_asset(PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Crystal", "/Game/Voxel", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_static_lighting", False)

    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1400, -200)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1400, 600)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 750)
    fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -1400, 0)
    fres.set_editor_property("exponent", 2.5)
    fres.set_editor_property("base_reflect_fraction", 0.08)
    body = scalar(mat, "BodyBrightness", 0.35, -1400, 150)
    flash = scalar(mat, "Flash", 0.0, -1400, 250)
    fcol = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1400, 350)
    fcol.set_editor_property("parameter_name", "FlashColor")
    fcol.set_editor_property("default_value", unreal.LinearColor(0.35, 0.85, 1.0, 1.0))

    cube_tex = None
    for p in CUBES:
        if unreal.EditorAssetLibrary.does_asset_exist(p.split(".")[0]):
            cube_tex = unreal.load_asset(p)
            if cube_tex:
                log("cube map: " + p)
                break
    cube = None
    if cube_tex:
        refl = mel.create_material_expression(mat, unreal.MaterialExpressionReflectionVectorWS, -1700, 450)
        cube = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1400, 450)
        cube.set_editor_property("texture", cube_tex)
        cube.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        mel.connect_material_expressions(refl, "", cube, "UVs")
    else:
        log("no cube map found; using a sky gradient")

    names = ["VC", "F", "B", "FL", "FC", "T", "WP", "CUBE", "D", "V"]
    code = """
float3 Tint = VC.rgb * VC.rgb;   // deepen the pale crystal colors
// Facets shimmer: a slow sparkle that steps across the voxel grid.
float3 Q = floor(WP / 12.5);
float S = frac(sin(dot(Q, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float Spark = step(0.95, frac(S + T * 0.35));
float3 Sky = CUBE * (0.1 + 0.9 * D);
float Rim = saturate(F);
// Facet banding: alternate voxels a touch darker so the faces read as cut glass.
float Band = 0.75 + 0.25 * frac(S * 7.0);
float3 E = Tint * (B * 0.9 + 0.08) * Band       // inner glow
         + float3(0.5, 0.9, 1.0) * Rim * 0.9    // fresnel rim
         + Sky * Tint * (0.15 + Rim * 0.7)      // reflected sky, tinted by the crystal
         + FC * FL * 2.0                        // pulse
         + float3(0.9, 0.97, 1.0) * Spark * (0.6 + B);
// v0.8.0 voxel look: fake depth instead of real see-through (which would fight the water and
// slimes for sorting). A second layer of sparkles lies "inside", shifted away from the camera,
// so it slides against the surface as you move; and light glows through the body face-on.
float3 Q2 = floor((WP - V * 30.0) / 12.5);
float S2 = frac(sin(dot(Q2, float3(41.31, 289.17, 17.73))) * 43758.5453);
float Inner = step(0.9, frac(S2 + T * 0.2)) * (1.0 - Rim);
E += Tint * Inner * (0.5 + B) + Tint * (1.0 - Rim) * 0.25 * B;
return E;
"""
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -900, 100)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    mel.connect_material_expressions(vc, "", c, "VC")
    mel.connect_material_expressions(fres, "", c, "F")
    mel.connect_material_expressions(body, "", c, "B")
    mel.connect_material_expressions(flash, "", c, "FL")
    mel.connect_material_expressions(fcol, "", c, "FC")
    mel.connect_material_expressions(tm, "", c, "T")
    mel.connect_material_expressions(wp, "", c, "WP")
    cv = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -1400, 1050)
    mel.connect_material_expressions(cv, "", c, "V")
    import cm_water
    mel.connect_material_expressions(cm_water.daylight_node(mat, -1400, 900), "", c, "D")
    if cube:
        mel.connect_material_expressions(cube, "RGB", c, "CUBE")
    else:
        sky = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -1400, 450)
        sky.set_editor_property("constant", unreal.LinearColor(0.55, 0.75, 1.0, 1.0))
        mel.connect_material_expressions(sky, "", c, "CUBE")

    basec = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, -200)
    basec.set_editor_property("const_b", 0.3)
    mel.connect_material_expressions(vc, "", basec, "A")
    mel.connect_material_property(basec, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    for prop, v, y in ((unreal.MaterialProperty.MP_METALLIC, 0.35, 300), (unreal.MaterialProperty.MP_ROUGHNESS, 0.06, 400), (unreal.MaterialProperty.MP_SPECULAR, 1.0, 500)):
        k = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, y)
        k.set_editor_property("r", v)
        mel.connect_material_property(k, "", prop)

    mel.recompile_material(mat)
    assets.save_asset(PATH, only_if_is_dirty=False)
    log("created " + PATH)


if __name__ == "__main__":
    make()
