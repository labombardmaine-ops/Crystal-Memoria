"""Crystal Memoria project setup. Creates the voxel materials and the levels.

Run from the editor: Tools > Execute Python Script... and pick this file, or headless:
  UnrealEditor-Cmd.exe "<path>\\CrystalMemoria.uproject" -ExecutePythonScript="<path>\\Content\\Python\\cm_setup.py" -unattended -nosplash
Safe to run more than once: existing assets are updated, not duplicated.
"""
import unreal
import os, sys
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from cm_water import make_water_material
import cm_materials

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


UI_DIR = "/Game/UI"
BLUR_PATH = UI_DIR + "/M_MenuBlur"
BLUR_HLSL = """
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float2 px = View.BufferSizeAndInvSize.zw * Radius;
float3 acc = 0;
float wsum = 0;
for (int x = -5; x <= 5; x++)
{
    for (int y = -5; y <= 5; y++)
    {
        float w = exp(-(x * x + y * y) / 12.0);
        acc += SceneTextureLookup(uv + float2(x, y) * px, 14, true).rgb * w;
        wsum += w;
    }
}
return lerp(Base, acc / wsum * 0.9, Amount);
"""


def enum_value(enum_cls, *names):
    for n in names:
        if hasattr(enum_cls, n):
            return getattr(enum_cls, n)
    raise AttributeError("none of %s in %s" % (names, enum_cls))


def make_menu_blur():
    """Post-process material that blurs the game behind menus. Scalar 'Amount' 0..1."""
    if assets.does_asset_exist(BLUR_PATH):
        log(BLUR_PATH + " exists")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_MenuBlur", UI_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", enum_value(unreal.BlendableLocation,
        "BL_SCENE_COLOR_AFTER_TONEMAPPING", "BL_AFTER_TONEMAPPING"))

    scene = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -900, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -650, 0)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", True)
    mel.connect_material_expressions(scene, "Color", mask, "")
    amount = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -650, 200)
    amount.set_editor_property("parameter_name", "Amount")
    amount.set_editor_property("default_value", 1.0)
    radius = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -650, 350)
    radius.set_editor_property("parameter_name", "Radius")
    radius.set_editor_property("default_value", 2.6)

    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, 100)
    custom.set_editor_property("code", BLUR_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "MenuBlur")
    inputs = []
    for name in ("Base", "Amount", "Radius"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)
    mel.connect_material_expressions(mask, "", custom, "Base")
    mel.connect_material_expressions(amount, "", custom, "Amount")
    mel.connect_material_expressions(radius, "", custom, "Radius")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    assets.save_asset(BLUR_PATH, only_if_is_dirty=False)
    log("created " + BLUR_PATH)


def make_audio():
    """Sound classes for the Music and Sound volume options, and the mix that scales them."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name in ("SC_Music", "SC_SFX"):
        if not assets.does_asset_exist("/Game/Audio/" + name):
            tools.create_asset(name, "/Game/Audio", unreal.SoundClass, unreal.SoundClassFactory())
            assets.save_asset("/Game/Audio/" + name, only_if_is_dirty=False)
            log("created /Game/Audio/" + name)
    if not assets.does_asset_exist("/Game/Audio/SM_CMVolume"):
        tools.create_asset("SM_CMVolume", "/Game/Audio", unreal.SoundMix, unreal.SoundMixFactory())
        assets.save_asset("/Game/Audio/SM_CMVolume", only_if_is_dirty=False)
        log("created /Game/Audio/SM_CMVolume")


def import_logo():
    """The game logo with a transparent background as /Game/UI/T_Logo (title fallback, About / Credits).

    Docs/Images/logo_transparent.tga (Matt's painted logo) when it exists, otherwise the logo cut out of
    its background by Tools/make_title_logo.py."""
    src = unreal.Paths.combine([unreal.Paths.project_dir(), "Docs/Images/logo_transparent.tga"])
    if not unreal.Paths.file_exists(src):
        src = unreal.Paths.combine([unreal.Paths.project_dir(), "Docs/Images/logo_title.png"])
    if not unreal.Paths.file_exists(src):
        log("no Docs/Images/logo_title.png yet, title shows the pixel-font name")
        return
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", UI_DIR)
    task.set_editor_property("destination_name", "T_Logo")
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(UI_DIR + "/T_Logo")
    if tex:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        assets.save_asset(UI_DIR + "/T_Logo", only_if_is_dirty=False)
        log("imported " + UI_DIR + "/T_Logo")


def import_title_art():
    """The start screen painting (the logo, the world map, the hero, two empty flags) as /Game/UI/T_TitleArt.

    When it exists the title screen draws it full screen, the version in the top flag and the menu
    in the bottom flag, in place of the logo texture and the title video."""
    src = unreal.Paths.combine([unreal.Paths.project_dir(), "Docs/Images/title_screen.jpg"])
    if not unreal.Paths.file_exists(src):
        log("no Docs/Images/title_screen.jpg, the title shows the logo over the town")
        return
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", UI_DIR)
    task.set_editor_property("destination_name", "T_TitleArt")
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(UI_DIR + "/T_TitleArt")
    if tex:
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property("never_stream", True)
        assets.save_asset(UI_DIR + "/T_TitleArt", only_if_is_dirty=False)
        log("imported " + UI_DIR + "/T_TitleArt")


def make_title_video():
    """Looping title background from Content/Movies/title_loop.mp4, if it exists."""
    src = unreal.Paths.combine([unreal.Paths.project_content_dir(), "Movies/title_loop.mp4"])
    if not unreal.Paths.file_exists(src):
        log("no Content/Movies/title_loop.mp4 yet, the title shows the town instead")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    d = UI_DIR + "/Title"
    if not assets.does_asset_exist(d + "/MS_TitleLoop"):
        tools.create_asset("MS_TitleLoop", d, unreal.FileMediaSource, unreal.FileMediaSourceFactoryNew())
    ms = unreal.load_asset(d + "/MS_TitleLoop")
    ms.set_editor_property("file_path", "./Movies/title_loop.mp4")
    if not assets.does_asset_exist(d + "/MP_TitleLoop"):
        tools.create_asset("MP_TitleLoop", d, unreal.MediaPlayer, unreal.MediaPlayerFactoryNew())
    mp = unreal.load_asset(d + "/MP_TitleLoop")
    mp.set_editor_property("loop", True)
    mp.set_editor_property("play_on_open", True)
    if not assets.does_asset_exist(d + "/MT_TitleLoop"):
        tools.create_asset("MT_TitleLoop", d, unreal.MediaTexture, unreal.MediaTextureFactoryNew())
    mt = unreal.load_asset(d + "/MT_TitleLoop")
    mt.set_editor_property("media_player", mp)
    for n in ("MS_TitleLoop", "MP_TitleLoop", "MT_TitleLoop"):
        assets.save_asset(d + "/" + n, only_if_is_dirty=False)
    log("title video assets ready in " + d)


make_voxel_material()
make_debris_material()
make_water_material()
cm_materials.make_all()
make_menu_blur()
make_audio()
import_logo()
import_title_art()
make_title_video()
for path, map_name, display in MAPS:
    make_level(path, map_name, display)
log("done")

if "-unattended" in unreal.SystemLibrary.get_command_line().lower():
    unreal.SystemLibrary.quit_editor()
