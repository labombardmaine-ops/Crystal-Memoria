"""Crystal Memoria v0.8.0: the voxel look, shared by M_Voxel, M_VoxelFade and M_VoxelSway.

The greedy mesher (CMVoxelMesher) writes per-voxel surface data into the mesh's extra UV channels:
  TexCoord0 = position across the quad in voxels (0..W, 0..H)
  TexCoord1 = the quad's size in voxels (W, H)
  TexCoord2 = (outer-edge bits, glow)   bit 0 = -U side, 1 = +U, 2 = -V, 3 = +V
              glow > 0 glows in the voxel's own colour; < 0 glows warm lamp light at night only
  TexCoord3 = (shine, metal)            shine 0 = matte (roughness 0.85) .. 1 = glossy (0.1)
All zero (hand-built meshes, sea, sky) is the old matte vertex-colour look.
The scalar VoxelData (default 1) gates all of it: meshes that don't come from the mesher and
don't carry zeros in those channels (the skinned hero and villagers have only UV0, which the
engine hands back for UV1..3) use an instance with VoxelData 0 for the plain vertex-colour look.

From that the material draws:
  - a crisp highlight along outer cube edges (replaces the flat, edge-less look; no baked AO)
  - subtle blocky detail noise in local space (fine 3 cm cells up close, 50 cm patches on big flats)
  - roughness, specular and metallic per palette colour (metal, glass, wet, crystal)
  - emissive glow per palette colour (crystals, fire, windows at night), plus the old Flash /
    FlashColor hit glow and BodyBrightness; GlowShape 1 makes the Flash follow the voxels' own
    brightness (the Snapper's crystals, in his blue and red charge colours)

Quality: MPC_World's VoxelEdges, VoxelDetail and VoxelGlow (0..1), set from the cm.VoxelEdges /
cm.VoxelDetail / cm.VoxelGlow console variables (the Graphics tab) every frame.
No Substrate-only nodes: the classic inputs work whether or not the project turns Substrate on.
"""
import unreal

assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
mel = unreal.MaterialEditingLibrary
MPC_PATH = "/Game/Voxel/MPC_World"
LOOK_PARAMS = (("Daylight", 1.0), ("VoxelEdges", 1.0), ("VoxelDetail", 1.0), ("VoxelGlow", 1.0))
# Bump when the graph changes, so cm_setup rebuilds M_Voxel (it looks for this scalar's default).
LOOK_VERSION = 2.0   # 2: VoxelData switch for the skinned bodies


def log(msg):
    unreal.log("[CrystalMemoria voxel look] " + msg)


def ensure_look_mpc():
    """MPC_World with Daylight plus the voxel-look switches (adds any that are missing)."""
    if assets.does_asset_exist(MPC_PATH):
        mpc = unreal.load_asset(MPC_PATH)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mpc = tools.create_asset("MPC_World", "/Game/Voxel", unreal.MaterialParameterCollection,
                                 unreal.MaterialParameterCollectionFactoryNew())
    params = list(mpc.get_editor_property("scalar_parameters"))
    have = [str(p.get_editor_property("parameter_name")) for p in params]
    added = []
    for name, default in LOOK_PARAMS:
        if name in have:
            continue
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", default)
        params.append(p)
        added.append(name)
    if added or not assets.does_asset_exist(MPC_PATH):
        mpc.set_editor_property("scalar_parameters", params)
        assets.save_asset(MPC_PATH, only_if_is_dirty=False)
        log("MPC_World: added " + ", ".join(added))
    return mpc


def _mpc_node(mat, mpc, name, x, y):
    n = mel.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    n.set_editor_property("collection", mpc)
    n.set_editor_property("parameter_name", name)
    return n


def _scalar(mat, name, default, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", default)
    return p


def _uv(mat, index, x, y):
    t = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, x, y)
    t.set_editor_property("coordinate_index", index)
    return t


def _custom(mat, code, out_type, inputs, x, y):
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


def _wire(src, node, pin, src_pin=""):
    if not mel.connect_material_expressions(src, src_pin, node, pin):
        log("could not wire %s" % pin)


BASE_CODE = r"""
// Outer cube edges: a thin bright line along each side of the quad flagged in UV2.x.
float Bits = round(UV2.x * VD);
float2 Fw = max(FW, 0.0001);
// Fade the line out once a voxel is only a few pixels across (it would turn to noise).
float Near = saturate(2.0 - max(Fw.x, Fw.y) * 5.0);
float Dist[4] = { UV0.x, UV1.x - UV0.x, UV0.y, UV1.y - UV0.y };
float Px[4] = { Fw.x, Fw.x, Fw.y, Fw.y };
float Hi = 0;
[unroll] for (int i = 0; i < 4; ++i)
{
    float On = fmod(floor(Bits / exp2((float)i) + 0.001), 2.0);
    float W = max(0.085, Px[i] * 1.5);   // about a twelfth of a voxel, never under 1.5 px
    Hi = max(Hi, On * (1.0 - smoothstep(W * 0.45, W, Dist[i])));
}
Hi *= Near * Edges * VD;
float3 C = VC * (1.0 + Hi * 0.32) + Hi * 0.025;
// Detail: blocky value noise in the mesh's own space (so it never swims on moving characters).
// Offset by a fraction of a cell so face planes never sit exactly on a cell boundary.
float3 Q1 = floor((LP + 0.37) / 3.125);
float3 Q2 = floor((LP + 0.37) / 50.0);
float3 H1 = frac(Q1 * 0.1031); H1 += dot(H1, H1.yzx + 33.33);
float3 H2 = frac(Q2 * 0.1031 + 0.5); H2 += dot(H2, H2.yzx + 33.33);
float N1 = frac((H1.x + H1.y) * H1.z) - 0.5;
float N2 = frac((H2.x + H2.y) * H2.z) - 0.5;
float Fine = saturate(1.5 - max(Fw.x, Fw.y) * 6.0);   // the fine grain only up close
C *= 1.0 + Detail * VD * (N1 * 0.06 * Fine + N2 * 0.07);
return saturate(C);
"""

EMISSIVE_CODE = r"""
float G = UV2.y * VD;
float3 E = VC * max(G, 0.0);
// Windows and lamps: warm light, faint by day, full at night.
float Night = 1.0 - saturate(D);
E += float3(1.0, 0.62, 0.28) * max(-G, 0.0) * (0.06 + 0.94 * Night * Night);
E *= Glow;
// Hit flash / charge glow. GlowShape 1: lighter voxels burn brighter, so a glowing crystal keeps its facets.
float L = dot(VC, float3(0.3, 0.59, 0.11));
float Shape = lerp(1.0, 0.35 + L, GS);
return E + FC * FL * 4.0 * Shape + VC * BB;
"""


def add_voxel_surface(mat, x=-1400, y=-300, flash=True):
    """Wires base colour, emissive, roughness, specular and metallic of a vertex-coloured voxel
    material. Returns the vertex colour node (for callers that need its alpha)."""
    mpc = ensure_look_mpc()
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, x, y)
    uv0, uv1, uv2, uv3 = (_uv(mat, i, x, y + 150 + i * 110) for i in range(4))
    # Screen-space size of a voxel, via the engine's DDX/DDY (safe in every shader pass).
    ddx = mel.create_material_expression(mat, unreal.MaterialExpressionDDX, x + 200, y + 150)
    ddy = mel.create_material_expression(mat, unreal.MaterialExpressionDDY, x + 200, y + 230)
    _wire(uv0, ddx, "Value")
    _wire(uv0, ddy, "Value")
    ax = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, x + 380, y + 150)
    ay = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, x + 380, y + 230)
    _wire(ddx, ax, "")
    _wire(ddy, ay, "")
    fw = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, x + 520, y + 190)
    _wire(ax, fw, "A")
    _wire(ay, fw, "B")
    lp_cls = getattr(unreal, "MaterialExpressionLocalPosition", None)
    if lp_cls is None:
        log("no LocalPosition node in this engine: detail noise uses world position")
        lp_cls = unreal.MaterialExpressionWorldPosition
    lp = mel.create_material_expression(mat, lp_cls, x, y + 620)

    # 1 for mesher geometry; 0 turns off everything read from UV1..UV3 (see the module notes).
    vd = _scalar(mat, "VoxelData", 1.0, x + 500, y + 620)
    base = _custom(mat, BASE_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                   ["VC", "UV0", "UV1", "UV2", "FW", "LP", "Edges", "Detail", "VD"], x + 800, y)
    _wire(vc, base, "VC")
    _wire(uv0, base, "UV0")
    _wire(uv1, base, "UV1")
    _wire(uv2, base, "UV2")
    _wire(fw, base, "FW")
    _wire(lp, base, "LP")
    _wire(_mpc_node(mat, mpc, "VoxelEdges", x + 500, y + 700), base, "Edges")
    _wire(_mpc_node(mat, mpc, "VoxelDetail", x + 500, y + 780), base, "Detail")
    _wire(vd, base, "VD")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    emis = _custom(mat, EMISSIVE_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                   ["VC", "UV2", "D", "Glow", "FL", "FC", "BB", "GS", "VD"], x + 800, y + 400)
    _wire(vc, emis, "VC")
    _wire(vd, emis, "VD")
    _wire(uv2, emis, "UV2")
    _wire(_mpc_node(mat, mpc, "Daylight", x + 500, y + 860), emis, "D")
    _wire(_mpc_node(mat, mpc, "VoxelGlow", x + 500, y + 940), emis, "Glow")
    if flash:
        fl = _scalar(mat, "Flash", 0.0, x + 500, y + 1020)
        fc = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x + 500, y + 1100)
        fc.set_editor_property("parameter_name", "FlashColor")
        fc.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
        bb = _scalar(mat, "BodyBrightness", 0.0, x + 500, y + 1200)
        gs = _scalar(mat, "GlowShape", 0.0, x + 500, y + 1280)
        _wire(fl, emis, "FL")
        _wire(fc, emis, "FC")
        _wire(bb, emis, "BB")
        _wire(gs, emis, "GS")
    else:
        zero = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x + 500, y + 1020)
        for pin in ("FL", "FC", "BB", "GS"):
            _wire(zero, emis, pin)
    mel.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    rough = _custom(mat, "return lerp(0.85, 0.1, saturate(S.x * VD));", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                    ["S", "VD"], x + 800, y + 700)
    spec = _custom(mat, "return 0.5 + 0.35 * saturate(S.x * VD);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                   ["S", "VD"], x + 800, y + 800)
    metal = _custom(mat, "return saturate(S.y * VD);", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                    ["S", "VD"], x + 800, y + 900)
    for node in (rough, spec, metal):
        _wire(uv3, node, "S")
        _wire(vd, node, "VD")
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    # Version marker (unused by the graph): lets cm_setup tell an up-to-date M_Voxel from an old one.
    _scalar(mat, "VoxelLookVersion", LOOK_VERSION, x, y - 150)
    return vc


def is_current(mat):
    """True when the material already has this version of the voxel look."""
    try:
        names = [str(n) for n in mel.get_scalar_parameter_names(mat)]
        if "VoxelLookVersion" not in names:
            return False
        return abs(mel.get_material_default_scalar_parameter_value(mat, "VoxelLookVersion") - LOOK_VERSION) < 0.001
    except Exception:
        return False
