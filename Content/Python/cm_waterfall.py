"""Crystal Memoria v0.8: the falling-water sheet of waterfalls (/Game/Voxel/M_Waterfall).

ACMWaterfalls (Source/CrystalMemoria/World/CMWaterfall.cpp) builds a curved sheet in front of the
rock face of each fall, a second fainter sheet behind it, and a flat patch of foam on the pool
where the water lands. All three use this one material:
  UV0          = (across, down) in cm; on the pool patch (across, distance from the fall)
  VertexColor  R = unused, G = fraction of the drop (0 at the lip, 1 at the pool) or, on the pool,
               the patch depth / 1000 cm; B = layer (0 front sheet, 0.5 back sheet, 1 pool foam);
               A = width of the fall / 1000 cm
Streaks are drawn in half-voxel columns (6.25 cm) and scroll down at their own speeds, broad bright
bands sweep down over them, and between the streaks the sheet is thin enough to see the wet rock
behind. The foot of the fall churns white; on the pool, broken rings of foam drift away from it.
Cheap: one custom node, no textures. Run on its own:
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_waterfall.py" -unattended -nosplash -nullrhi
"""
import unreal
import cm_water

FALL_PATH = "/Game/Voxel/M_Waterfall"
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary

# Returns float4: rgb colour, a opacity.
FALL = """
float2 P = UV;
float mode = VC.b;
float W = max(VA * 1000.0, 1.0);
float3 Deep = float3(0.10, 0.34, 0.46);
float3 Light = float3(0.42, 0.74, 0.86);
float3 White = float3(0.93, 0.97, 1.0);
float3 col; float alpha;
if (mode < 0.75)
{
    float back = step(0.25, mode);
    float c = floor(P.x / 6.25);
    float h1 = frac(sin(c * 12.9898 + back * 3.1) * 43758.5453);
    float h2 = frac(sin(c * 78.233 + 1.7 + back * 5.3) * 43758.5453);
    float h3 = frac(sin(c * 39.425 + 4.1 + back * 2.2) * 43758.5453);
    float spd = (back > 0.5 ? 150.0 : 230.0) * (0.8 + 0.4 * h1);
    float y = P.y - T * spd;
    float L = 22.0 + 60.0 * h2;
    float seg = floor(y / L);
    float r = frac(sin(seg * 91.7 + c * 17.3) * 43758.5453);
    float cell = frac(sin(floor(y / 6.25) * 33.1 + c * 5.7) * 43758.5453);
    float streak = step(0.56 + 0.2 * h3, r) * (0.55 + 0.45 * cell);
    float band = smoothstep(0.45, 1.0, sin((P.y - T * 300.0) * 0.032 + sin(P.x * 0.017 + 1.3) * 1.8));
    float down = VC.g;
    float lip = 1.0 - saturate(P.y / 40.0);
    float foot = smoothstep(0.72, 1.0, down);
    float n2 = frac(sin(dot(floor(float2(P.x, y * 0.7) / 6.25), float2(12.9898, 78.233))) * 43758.5453);
    float foam = saturate(streak * 0.85 + band * 0.38 * (0.4 + 0.6 * cell));
    foam *= 1.0 - lip * 0.55;
    foam = max(foam, foot * step(0.35 - 0.3 * foot, n2));
    float ed = min(P.x, W - P.x);
    float edge = saturate(ed / 7.0) * step(h1 * 9.0, ed + 4.0);
    float glass = lerp(0.20, 0.42, lip);
    col = lerp(lerp(Deep, Light, 0.3 + 0.5 * h2 + 0.3 * lip), White, foam);
    alpha = lerp(back > 0.5 ? 0.08 : glass, back > 0.5 ? 0.45 : 0.88, foam) * edge;
}
else
{
    float d = P.y;
    float depth = max(VC.g * 1000.0, 1.0);
    float2 q = floor(P / 6.25);
    float n = frac(sin(dot(q, float2(12.9898, 78.233))) * 43758.5453);
    float n3 = frac(sin(dot(q, float2(26.651, 9.173)) + floor(T * 6.0) * 0.37) * 43758.5453);
    float wob = sin(P.x * 0.045 + T * 0.9) * 6.0;
    float ring = frac((d + wob - T * 42.0) / 34.0);
    float fade = saturate(1.0 - d / depth);
    float side = saturate(min(P.x, W - P.x) / 45.0);
    float churn = saturate(1.0 - d / 30.0);
    float p = (smoothstep(0.45, 0.9, ring) * 0.75 + 0.18) * fade * fade + churn * 0.9;
    float foam = step(n, p * side) * step(0.12, n3 + churn);
    col = lerp(Light, White, 0.85);
    alpha = foam * 0.9;
}
return float4(col, alpha);
"""


def log(msg):
    unreal.log("[CrystalMemoria waterfall] " + msg)


def make_waterfall_material():
    if assets.does_asset_exist(FALL_PATH):
        assets.delete_asset(FALL_PATH)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Waterfall", "/Game/Voxel", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_static_lighting", False)

    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -1200, -100)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 100)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1200, 300)

    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -800, 0)
    c.set_editor_property("code", FALL)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for name in ("VC", "VA", "UV", "T"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    mel.connect_material_expressions(vc, "", c, "VC")
    mel.connect_material_expressions(vc, "A", c, "VA")
    mel.connect_material_expressions(uv, "", c, "UV")
    mel.connect_material_expressions(tm, "", c, "T")

    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -500, -100)
    for ch, on in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(ch, on)
    mel.connect_material_expressions(c, "", rgb, "")
    alp = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -500, 150)
    for ch, on in (("r", False), ("g", False), ("b", False), ("a", True)):
        alp.set_editor_property(ch, on)
    mel.connect_material_expressions(c, "", alp, "")

    # White water glows a little on its own so it stays bright in the cliff's shade; dims at night.
    emis = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 0)
    emis.set_editor_property("code", "return C * (0.18 + 0.22 * saturate(dot(C, float3(0.3, 0.59, 0.11)) * 1.6 - 0.6)) * (0.12 + 0.88 * D);")
    emis.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    eins = []
    for name in ("C", "D"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        eins.append(ci)
    emis.set_editor_property("inputs", eins)
    mel.connect_material_expressions(rgb, "", emis, "C")
    mel.connect_material_expressions(cm_water.daylight_node(mat, -700, 400), "", emis, "D")

    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alp, "", unreal.MaterialProperty.MP_OPACITY)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 300)
    rough.set_editor_property("r", 0.35)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    assets.save_asset(FALL_PATH, only_if_is_dirty=False)
    log("created " + FALL_PATH)


if __name__ == "__main__":
    make_waterfall_material()
