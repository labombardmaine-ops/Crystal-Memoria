"""Crystal Memoria project setup. Creates the voxel materials and the levels.

Run from the editor: Tools > Execute Python Script... and pick this file, or headless:
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_setup.py" -unattended -nosplash
Safe to run more than once: existing assets are updated, not duplicated.
"""
import unreal

MAT_DIR = "/Game/Voxel"
MAT_PATH = MAT_DIR + "/M_Voxel"
MAPS = [("/Game/Maps/L_Meadow", "Meadow", "Brackenfold Meadow"),
        ("/Game/Maps/L_Tidewell", "Tidewell", "Tidewell")]

assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[CrystalMemoria setup] " + msg)


def add_body_brightness(mat, vc, emissive_src):
    """Emissive = emissive_src + VertexColor * BodyBrightness (subtle self-lit brighten, used by the hero)."""
    bright = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 550)
    bright.set_editor_property("parameter_name", "BodyBrightness")
    bright.set_editor_property("default_value", 0.0)
    vc_bright = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, 500)
    mel.connect_material_expressions(vc, "", vc_bright, "A")
    mel.connect_material_expressions(bright, "", vc_bright, "B")
    emissive = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -250, 350)
    mel.connect_material_expressions(emissive_src, "", emissive, "A")
    mel.connect_material_expressions(vc_bright, "", emissive, "B")
    mel.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def finish_material(mat):
    mat.set_editor_property("used_with_static_lighting", False)
    mel.recompile_material(mat)
    assets.save_asset(MAT_PATH, only_if_is_dirty=False)


def make_voxel_material():
    if assets.does_asset_exist(MAT_PATH):
        # Migrate the existing graph in place. (Deleting all expressions of a material that is
        # already loaded asserts in UE 5.9: "!IsRooted()" in DeleteAllMaterialExpressions.)
        mat = assets.load_asset(MAT_PATH)
        if "BodyBrightness" in [str(n) for n in mel.get_scalar_parameter_names(mat)]:
            log(MAT_PATH + " is up to date")
            return
        vc = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        em = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        add_body_brightness(mat, vc, em)
        finish_material(mat)
        log("updated " + MAT_PATH + " (added BodyBrightness)")
        return

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Voxel", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    log("created " + MAT_PATH)

    # Base color from vertex colors.
    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -700, -100)
    mel.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Hit flash / glow: FlashColor * Flash * 4
    flash = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 250)
    flash.set_editor_property("parameter_name", "Flash")
    flash.set_editor_property("default_value", 0.0)
    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, 400)
    color.set_editor_property("parameter_name", "FlashColor")
    color.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -600, 300)
    mel.connect_material_expressions(color, "", mul, "A")
    mel.connect_material_expressions(flash, "", mul, "B")
    boost = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 300)
    boost.set_editor_property("const_b", 4.0)
    mel.connect_material_expressions(mul, "", boost, "A")

    add_body_brightness(mat, vc, boost)

    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 100)
    rough.set_editor_property("r", 0.85)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    finish_material(mat)


DEBRIS_PATH = MAT_DIR + "/M_VoxelDebris"


def make_debris_material():
    """Material for voxel debris and dust: instanced cubes colored per instance.

    Per-instance custom data: 0-2 = RGB, 3 = fade (0 solid .. 1 gone, dithered), 4 = glow.
    """
    if assets.does_asset_exist(DEBRIS_PATH):
        log(DEBRIS_PATH + " exists")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_VoxelDebris", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_static_lighting", False)

    def data(index, x, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionPerInstanceCustomData, x, y)
        e.set_editor_property("data_index", index)
        return e

    r, g, b = data(0, -1100, -200), data(1, -1100, -80), data(2, -1100, 40)
    rg = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -850, -150)
    mel.connect_material_expressions(r, "", rg, "A")
    mel.connect_material_expressions(g, "", rg, "B")
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -650, -100)
    mel.connect_material_expressions(rg, "", rgb, "A")
    mel.connect_material_expressions(b, "", rgb, "B")
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Emissive = (color + 0.25) * glow * 4: white-hot on the killing hit, crystal shards keep a glow.
    glow = data(4, -1100, 300)
    lift = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -650, 150)
    lift.set_editor_property("const_b", 0.25)
    mel.connect_material_expressions(rgb, "", lift, "A")
    em = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, 200)
    mel.connect_material_expressions(lift, "", em, "A")
    mel.connect_material_expressions(glow, "", em, "B")
    em4 = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 200)
    em4.set_editor_property("const_b", 4.0)
    mel.connect_material_expressions(em, "", em4, "A")
    mel.connect_material_property(em4, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    # Opacity mask = dither(1 - fade).
    fade = data(3, -1100, 500)
    inv = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -850, 500)
    mel.connect_material_expressions(fade, "", inv, "")
    dither = mel.create_material_expression(mat, unreal.MaterialExpressionMaterialFunctionCall, -600, 500)
    dither.set_editor_property("material_function", unreal.load_asset(
        "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    if not mel.connect_material_expressions(inv, "", dither, "Alpha Threshold"):
        log("could not wire the dither input")
    mel.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)

    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 0)
    rough.set_editor_property("r", 0.85)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    assets.save_asset(DEBRIS_PATH, only_if_is_dirty=False)
    log("created " + DEBRIS_PATH)


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0)):
    return actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))


def make_level(path, map_name, display):
    if assets.does_asset_exist(path):
        levels.load_level(path)
        for a in actors.get_all_level_actors():
            if a.get_class().get_name() == "CMArea":
                actors.destroy_actor(a)
        log("updating " + path)
    else:
        levels.new_level(path)
        log("created " + path)

    area_cls = unreal.load_class(None, "/Script/CrystalMemoria.CMArea")
    area = spawn(area_cls)
    area.set_editor_property("map_name", map_name)
    area.set_editor_property("display_name", unreal.Text(display))
    area.set_actor_label("VoxelArea_" + map_name)

    have_sun = any(isinstance(a, unreal.DirectionalLight) for a in actors.get_all_level_actors())
    if not have_sun:
        # Pitch, yaw, roll order for unreal.Rotator is (roll, pitch, yaw) in Python.
        sun = spawn(unreal.DirectionalLight, (0, 0, 2000), (0, -38, -35))
        sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
        sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        sc.set_editor_property("intensity", 7.0)
        sc.set_editor_property("light_color", unreal.Color(255, 230, 194, 255))
        sc.set_editor_property("atmosphere_sun_light", True)
        spawn(unreal.SkyAtmosphere)
        sky = spawn(unreal.SkyLight, (0, 0, 1000))
        skc = sky.get_component_by_class(unreal.SkyLightComponent)
        skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        skc.set_editor_property("real_time_capture", True)
        skc.set_editor_property("intensity", 1.2)
        fog = spawn(unreal.ExponentialHeightFog, (0, 0, -200))
        fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        fc.set_editor_property("fog_density", 0.004)
        ppv = spawn(unreal.PostProcessVolume)
        ppv.set_editor_property("unbound", True)
        s = ppv.get_editor_property("settings")
        s.set_editor_property("override_auto_exposure_min_brightness", True)
        s.set_editor_property("auto_exposure_min_brightness", 1.0)
        s.set_editor_property("override_auto_exposure_max_brightness", True)
        s.set_editor_property("auto_exposure_max_brightness", 1.0)
        s.set_editor_property("override_auto_exposure_bias", True)
        s.set_editor_property("auto_exposure_bias", 0.6)
        ppv.set_editor_property("settings", s)

    levels.save_current_level()


make_voxel_material()
make_debris_material()
for path, map_name, display in MAPS:
    make_level(path, map_name, display)
log("done")

if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
