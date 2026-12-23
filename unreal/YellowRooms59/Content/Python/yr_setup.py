"""Yellow Rooms (UE 5.9): import the generated source art and build the materials.

Run once in the editor, after the first build (Tools > Execute Python Script..., or the Output Log's
Python console):

    import yr_setup; yr_setup.run()

It is idempotent: existing assets are updated in place. Source files come from
Content/SourceArt (written by Tools/AssetGen, see README). Creates, under /Game/YellowRooms:

    Textures/T_YR*         imported PNGs (sRGB except the masks: macro variation, puddles, column numbers)
    Audio/S_YRHumLoop      looping ballast hum; Audio/S_YRFlicker one-shot buzz
    Audio/S_YRGarageLoop   Level 1's looping ventilation; Audio/S_YRDrip one-shot drop
    Audio/S_YRExit*        the keypad and the door of Level 1's way out
    Audio/S_YRPipeLoop, S_YRMagnetLoop, S_YRPipeKnock, S_YRTubeTurn, S_YRIronDoor   Level 2
    Audio/S_YRInn*         Level 3: the waltz, the house at night, and what is put right in it
    Materials/M_YRSurface  master: BaseTex * Tint * vertex colour * macro variation (UV1)
    Materials/M_YRLens     master: lens texture, emissive scaled by vertex colour red and
                           per-instance custom data 0 (brightness, driven at runtime)
    Materials/M_YRConcrete master, Level 1: as M_YRSurface, plus paint worn off down to the bare
                           concrete, tones that drift over the length of the hall, and damp patches
                           and puddles where WetTex and vertex colour alpha are high
    Materials/M_YRMark     master, Level 1: a painted band (vertex colour) with a character on it,
                           flaking off the concrete
    Materials/M_YRStain    master, Level 1: oil, rust, soot and cracks; darkens what is behind it
    Materials/M_YRGlow     master, Level 1: lit characters on the keypad's black display and keys
    Materials/MI_YR<Surface> one instance per yr::mesh::Surface (names must match the C++)

The C++ falls back to flat engine materials when these are missing, so the game also runs without
this step, just without its textures and sounds.
"""
import os

import unreal

ROOT = "/Game/YellowRooms"
SRC = unreal.Paths.convert_relative_path_to_full(os.path.join(unreal.Paths.project_content_dir(), "SourceArt"))
WHITE = "/Engine/EngineResources/WhiteSquareTexture"

MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[yr_setup] " + msg)


# ---------------------------------------------------------------------------------------- import
def import_file(filename, dest):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SRC, filename)
    task.destination_path = dest
    task.replace_existing = True
    task.automated = True
    task.save = True
    if not os.path.exists(task.filename):
        raise RuntimeError("missing source file %s (run Tools/AssetGen first)" % task.filename)
    TOOLS.import_asset_tasks([task])
    path = "%s/%s" % (dest, os.path.splitext(filename)[0])
    asset = EAL.load_asset(path)
    if asset is None:
        raise RuntimeError("import failed: " + filename)
    return asset


def import_textures():
    tex = {}
    for name, srgb in (("T_YRWallpaper", True), ("T_YRCarpet", True), ("T_YRCeilingTile", True),
                       ("T_YRLens", True), ("T_YRMacro", False),
                       # Level 1
                       ("T_YRConcreteFloor", True), ("T_YRRoadPaint", True), ("T_YRConcreteWall", True),
                       ("T_YRConcreteCeiling", True), ("T_YRMetal", True), ("T_YRTimber", True),
                       ("T_YRBlockWall", True), ("T_YRStains", True), ("T_YRCarDust", True),
                       ("T_YRColumnMarks", False), ("T_YRWet", False),
                       # Level 2
                       ("T_YRPeelPaint", True), ("T_YRBrickWall", True), ("T_YRPipeWrap", True), ("T_YRRustMetal", True),
                       # Level 3
                       ("T_YRBellPaper", True), ("T_YRWovenCarpet", True), ("T_YRPanelling", True), ("T_YRWood", True),
                       ("T_YRParquet", True), ("T_YRPlaster", True), ("T_YRTile", True), ("T_YRCloth", True), ("T_YRPictures", True)):
        t = import_file(name + ".png", ROOT + "/Textures")
        t.set_editor_property("srgb", srgb)
        t.set_editor_property("compression_settings",
                              unreal.TextureCompressionSettings.TC_DEFAULT if srgb else unreal.TextureCompressionSettings.TC_MASKS)
        t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        EAL.save_loaded_asset(t)
        tex[name] = t
    return tex


def import_sounds():
    for name in ("S_YRHumLoop.wav", "S_YRGarageLoop.wav", "S_YRPipeLoop.wav", "S_YRMagnetLoop.wav",
                 "S_YRInnLoop.wav", "S_YRInnWaltz.wav"):
        loop = import_file(name, ROOT + "/Audio")
        loop.set_editor_property("looping", True)
        EAL.save_loaded_asset(loop)
    for name in ("S_YRFlicker.wav", "S_YRDrip.wav", "S_YRExitKey.wav", "S_YRExitDenied.wav", "S_YRExitOpen.wav",
                 "S_YRPipeKnock.wav", "S_YRTubeTurn.wav", "S_YRIronDoor.wav",
                 "S_YRInnTidy.wav", "S_YRInnSwitch.wav", "S_YRInnLever.wav", "S_YRInnBolt.wav"):
        import_file(name, ROOT + "/Audio")


# ------------------------------------------------------------------------------------- materials
def new_material(name):
    path = ROOT + "/Materials/" + name
    if EAL.does_asset_exist(path):
        mat = EAL.load_asset(path)
        MEL.delete_all_material_expressions(mat)
        return mat
    return TOOLS.create_asset(name, ROOT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())


def expr(mat, cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("could not connect %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def build_surface_master(white, macro):
    mat = new_material("M_YRSurface")
    mat.set_editor_property("used_with_instanced_static_meshes", True)  # Lumen proxies
    uv0 = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, -200, coordinate_index=0)
    uv1 = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 200, coordinate_index=1)
    base = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -950, -250, parameter_name="BaseTex", texture=white)
    link(uv0, "", base, "UVs")
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -950, 200, parameter_name="MacroTex", texture=macro,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)  # the macro texture imports as TC_MASKS
    link(uv1, "", mac, "UVs")
    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -950, -20, parameter_name="Tint",
                default_value=unreal.LinearColor(1, 1, 1, 1))
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -950, 80)
    amount = expr(mat, unreal.MaterialExpressionScalarParameter, -950, 420, parameter_name="MacroAmount", default_value=0.08)
    half = expr(mat, unreal.MaterialExpressionConstant, -700, 300, r=0.5)
    sub = expr(mat, unreal.MaterialExpressionSubtract, -550, 250)
    link(mac, "R", sub, "A")
    link(half, "", sub, "B")
    two = expr(mat, unreal.MaterialExpressionMultiply, -400, 300, const_b=2.0)
    link(sub, "", two, "A")
    scaled = expr(mat, unreal.MaterialExpressionMultiply, -250, 330)
    link(two, "", scaled, "A")
    link(amount, "", scaled, "B")
    one = expr(mat, unreal.MaterialExpressionAdd, -100, 330, const_b=1.0)
    link(scaled, "", one, "A")
    m1 = expr(mat, unreal.MaterialExpressionMultiply, -550, -150)
    link(base, "RGB", m1, "A")
    link(tint, "", m1, "B")
    m2 = expr(mat, unreal.MaterialExpressionMultiply, -350, -100)
    link(m1, "", m2, "A")
    link(vcol, "", m2, "B")
    m3 = expr(mat, unreal.MaterialExpressionMultiply, -100, -50)
    link(m2, "", m3, "A")
    link(one, "", m3, "B")
    MEL.connect_material_property(m3, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(mat, unreal.MaterialExpressionScalarParameter, -350, 500, parameter_name="Roughness", default_value=0.85)
    spec = expr(mat, unreal.MaterialExpressionScalarParameter, -350, 600, parameter_name="Specular", default_value=0.35)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_lens_master(lens_tex):
    mat = new_material("M_YRLens")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -100, parameter_name="LensTex", texture=lens_tex)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -900, 150)
    inst = expr(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 300, data_index=0, const_default_value=1.0)
    nits = expr(mat, unreal.MaterialExpressionScalarParameter, -900, 450, parameter_name="Luminance", default_value=1200.0)
    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -900, 0, parameter_name="Tint", default_value=unreal.LinearColor(1, 0.97, 0.9, 1))
    a = expr(mat, unreal.MaterialExpressionMultiply, -600, -50)
    link(tex, "RGB", a, "A")
    link(tint, "", a, "B")
    b = expr(mat, unreal.MaterialExpressionMultiply, -600, 200)
    link(vcol, "R", b, "A")
    link(inst, "", b, "B")
    c = expr(mat, unreal.MaterialExpressionMultiply, -400, 250)
    link(b, "", c, "A")
    link(nits, "", c, "B")
    e = expr(mat, unreal.MaterialExpressionMultiply, -200, 50)
    link(a, "", e, "A")
    link(c, "", e, "B")
    MEL.connect_material_property(e, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # switched off, the diffuser is a dull opal panel
    dull = expr(mat, unreal.MaterialExpressionMultiply, -200, -200, const_b=0.55)
    link(tex, "RGB", dull, "A")
    MEL.connect_material_property(dull, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(mat, unreal.MaterialExpressionConstant, -200, 400, r=0.35)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def macro_uv(mat, x, y, tiling=1.0):
    """UV1 times `tiling`. The engine keeps a procedural mesh's coordinates as 16 bit floats, so the C++ moves each
    piece's UV1 by whole steps of 25 (yr::mesh::NearUv): that may not show, so 25 x tiling must be a whole number."""
    assert abs(tiling * 25.0 - round(tiling * 25.0)) < 1e-6, tiling
    return expr(mat, unreal.MaterialExpressionTextureCoordinate, x, y, coordinate_index=1, u_tiling=tiling, v_tiling=tiling)


def math2(mat, cls, x, y, a, b, a_out="", b_out=""):
    """A two-input node; an input given as a number becomes the node's constant."""
    e = expr(mat, cls, x, y)
    for value, out, pin in ((a, a_out, "a"), (b, b_out, "b")):
        if isinstance(value, (int, float)):
            e.set_editor_property("const_" + pin, float(value))
        else:
            link(value, out, e, pin.upper())
    return e


def lerp(mat, x, y, a, b, alpha, alpha_out=""):
    e = expr(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    for value, pin in ((a, "a"), (b, "b")):
        if isinstance(value, (int, float)):
            e.set_editor_property("const_" + pin, float(value))
        else:
            link(value, "", e, pin.upper())
    link(alpha, alpha_out, e, "Alpha")
    return e


def saturate(mat, x, y, a):
    e = expr(mat, unreal.MaterialExpressionSaturate, x, y)
    link(a, "", e, "")
    return e


def scalar(mat, x, y, name, value):
    return expr(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def build_concrete_master(white, macro, wet):
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    mat = new_material("M_YRConcrete")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv1 = macro_uv(mat, -1500, 200)
    # UV1 counts in 4 m steps (yr::mesh::kMacroRepeat); the puddle map repeats every 25 m
    uvw = macro_uv(mat, -1500, 500, 4.0 / 25.0)
    base = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, -250, parameter_name="BaseTex", texture=white)
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 150, parameter_name="MacroTex", texture=macro, sampler_type=MASKS)
    pud = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 450, parameter_name="WetTex", texture=wet, sampler_type=MASKS)
    link(uv1, "", mac, "UVs")
    link(uvw, "", pud, "UVs")
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -1200, 0)
    # how far this spot is above the water line: the map, lowered where the mesh says it stays dry
    dry = math2(mat, MUL, -900, 600, math2(mat, SUB, -1050, 620, vcol, 1.0, "A"), 0.15)
    level = math2(mat, SUB, -600, 500, math2(mat, ADD, -750, 500, pud, dry, "R"), scalar(mat, -900, 750, "WaterLine", 0.62))
    damp = saturate(mat, -300, 400, math2(mat, MUL, -400, 400, math2(mat, ADD, -500, 400, level, 0.06), 14.0))
    water = math2(mat, MUL, -200, 560, saturate(mat, -300, 560, math2(mat, MUL, -400, 560, level, 30.0)), scalar(mat, -400, 700, "Puddles", 1.0))
    # the paint a surface was given (vertex colour) is worn off here and there, down to a paler, greyer tone;
    # PaintLine: how much of it is gone (0.43 a good deal, -10 none)
    worn = []
    for tiling, share, y in ((1.32, 0.68, -900), (6.12, 0.32, -700)):
        uvp = macro_uv(mat, -1800, y, tiling)
        tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1600, y, parameter_name="MacroTex", texture=macro, sampler_type=MASKS)
        link(uvp, "", tex, "UVs")
        worn.append(math2(mat, MUL, -1350, y, tex, share, "G"))
    left = math2(mat, SUB, -1050, -800, math2(mat, ADD, -1200, -800, worn[0], worn[1]), scalar(mat, -1200, -650, "PaintLine", 0.43))
    left = saturate(mat, -750, -800, math2(mat, MUL, -900, -800, left, 14.0))
    root = expr(mat, unreal.MaterialExpressionSquareRoot, -1050, -500)
    link(vcol, "", root, "")
    bare = math2(mat, ADD, -750, -500, math2(mat, MUL, -900, -500, root, 0.9 * 0.75), math2(mat, MUL, -900, -400, vcol, 0.25))
    paint = lerp(mat, -600, -600, bare, vcol, left)

    # base colour: mottled over a few metres, and lighter or darker from one part of the hall to the next
    def drift(sample, name, value, y):
        return math2(mat, ADD, -500, y, math2(mat, MUL, -650, y, math2(mat, SUB, -850, y, sample, 0.5, "R"),
                                              math2(mat, MUL, -850, y + 100, scalar(mat, -1000, y + 120, name, value), 2.0)), 1.0)
    uvb = math2(mat, ADD, -1650, 900, macro_uv(mat, -1800, 900, 0.2), 0.37)
    far = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1500, 900, parameter_name="MacroTex", texture=macro, sampler_type=MASKS)
    link(uvb, "", far, "UVs")
    mottle = math2(mat, MUL, -400, 200, drift(mac, "MacroAmount", 0.28, 200), drift(far, "Broad", 0.26, 900))
    colour = math2(mat, MUL, -300, -50, math2(mat, MUL, -450, -100, base, paint, "RGB"), mottle)
    darker = lerp(mat, -150, 300, 1.0, scalar(mat, -300, 250, "DampTone", 0.55), damp)
    MEL.connect_material_property(math2(mat, MUL, 0, 0, colour, darker), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(lerp(mat, 0, 550, scalar(mat, -150, 650, "Roughness", 0.88), scalar(mat, -150, 750, "WaterRoughness", 0.06), water),
                                  "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, 0, 850, "Specular", 0.28), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_mark_master(marks, concrete, macro):
    MUL, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionSubtract
    MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    mat = new_material("M_YRMark")
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uvc = macro_uv(mat, -1300, 150, 1.68)  # the concrete at about its own size
    uvf = macro_uv(mat, -1300, 400, 3.12)
    mark = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, -200, parameter_name="MarkTex", texture=marks, sampler_type=MASKS)
    conc = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 150, parameter_name="ConcreteTex", texture=concrete)
    flake = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 400, parameter_name="MacroTex", texture=macro, sampler_type=MASKS)
    link(uvc, "", conc, "UVs")
    link(uvf, "", flake, "UVs")
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -1000, 0)
    letter = expr(mat, unreal.MaterialExpressionVectorParameter, -1000, -400, parameter_name="LetterColour",
                  default_value=unreal.LinearColor(0.58, 0.565, 0.51, 1))
    paint = lerp(mat, -600, -50, vcol, letter, mark, "R")
    left = saturate(mat, -500, 400, math2(mat, MUL, -650, 400, math2(mat, SUB, -800, 400, flake, scalar(mat, -950, 550, "FlakeLine", 0.36), "G"), 9.0))
    whole = expr(mat, unreal.MaterialExpressionLinearInterpolate, -300, 100)
    link(conc, "RGB", whole, "A")
    link(paint, "", whole, "B")
    link(left, "", whole, "Alpha")
    MEL.connect_material_property(whole, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(scalar(mat, -300, 400, "Roughness", 0.7), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, -300, 500, "Specular", 0.3), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_stain_master(stains):
    """Multiplies what is behind it by the stain sheet: white leaves it alone, vertex colour red is how strong it is."""
    mat = new_material("M_YRStain")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MODULATE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try:
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    except Exception as e:  # only where it is drawn: no depth of field is used here
        log("stains keep the engine's default translucency pass (%s)" % e)
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, -100, parameter_name="StainTex", texture=stains)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -700, 200)
    out = expr(mat, unreal.MaterialExpressionLinearInterpolate, -300, 0, const_a=1.0)
    link(tex, "RGB", out, "B")
    link(vcol, "R", out, "Alpha")
    MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_glow_master(marks):
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRGlow")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mark = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -800, -100, parameter_name="MarkTex", texture=marks,
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -800, 200)
    lit = math2(mat, MUL, -500, 0, mark, scalar(mat, -800, 400, "Luminance", 60.0), "R")
    MEL.connect_material_property(math2(mat, MUL, -300, 50, vcol, lit), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def instance(name, parent, textures=None, scalars=None, vectors=None):
    path = ROOT + "/Materials/" + name
    mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        name, ROOT + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


def run():
    tex = import_textures()
    import_sounds()
    white = EAL.load_asset(WHITE)
    surface = build_surface_master(white, tex["T_YRMacro"])
    lens = build_lens_master(tex["T_YRLens"])
    # names: MI_YR + yr::mesh::SurfaceName()
    instance("MI_YRWallpaper", surface, {"BaseTex": tex["T_YRWallpaper"]}, {"Roughness": 0.82, "Specular": 0.35, "MacroAmount": 0.07})
    instance("MI_YRBaseboard", surface, {"BaseTex": white}, {"Roughness": 0.55, "Specular": 0.4, "MacroAmount": 0.05}, {"Tint": (0.50, 0.44, 0.32, 1)})
    instance("MI_YRCarpet", surface, {"BaseTex": tex["T_YRCarpet"]}, {"Roughness": 0.97, "Specular": 0.2, "MacroAmount": 0.14})
    instance("MI_YRCeilingTile", surface, {"BaseTex": tex["T_YRCeilingTile"]}, {"Roughness": 0.95, "Specular": 0.3, "MacroAmount": 0.06})
    instance("MI_YRCeilingGrid", surface, {"BaseTex": white}, {"Roughness": 0.45, "Specular": 0.45, "MacroAmount": 0.04}, {"Tint": (0.70, 0.67, 0.58, 1)})
    instance("MI_YRHoleDark", surface, {"BaseTex": white}, {"Roughness": 1.0, "Specular": 0.1, "MacroAmount": 0.0}, {"Tint": (0.012, 0.010, 0.008, 1)})
    instance("MI_YRTrofferHousing", surface, {"BaseTex": white}, {"Roughness": 0.42, "Specular": 0.5, "MacroAmount": 0.03}, {"Tint": (0.74, 0.72, 0.66, 1)})
    instance("MI_YRTrofferLens", lens, {"LensTex": tex["T_YRLens"]}, {"Luminance": 1200.0})
    # Level 1
    concrete = build_concrete_master(white, tex["T_YRMacro"], tex["T_YRWet"])
    mark = build_mark_master(tex["T_YRColumnMarks"], tex["T_YRConcreteWall"], tex["T_YRMacro"])
    instance("MI_YRConcreteFloor", concrete, {"BaseTex": tex["T_YRConcreteFloor"]})
    instance("MI_YRRoadPaint", concrete, {"BaseTex": tex["T_YRRoadPaint"]})
    # overhead a wet patch is only a stain
    instance("MI_YRConcreteCeiling", concrete, {"BaseTex": tex["T_YRConcreteCeiling"]},
             {"MacroAmount": 0.22, "Broad": 0.30, "PaintLine": -10.0, "WaterLine": 0.64, "DampTone": 0.62, "Puddles": 0.0, "Roughness": 0.92})
    # walls and columns stay dry
    for name in ("ConcreteWall", "BlockWall"):
        instance("MI_YR" + name, concrete, {"BaseTex": tex["T_YR" + name]},
                 {"MacroAmount": 0.20, "Broad": 0.24, "PaintLine": 0.395, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.9, "Specular": 0.3})
    instance("MI_YRStain", build_stain_master(tex["T_YRStains"]))
    instance("MI_YRColumnMark", mark)
    instance("MI_YRMetal", surface, {"BaseTex": tex["T_YRMetal"]}, {"Roughness": 0.5, "Specular": 0.45, "MacroAmount": 0.12})
    instance("MI_YRTimber", surface, {"BaseTex": tex["T_YRTimber"]}, {"Roughness": 0.85, "Specular": 0.3, "MacroAmount": 0.10})
    instance("MI_YRTubeLens", lens, {"LensTex": white}, {"Luminance": 1300.0}, {"Tint": (0.93, 1.0, 0.95, 1)})
    # the cars, under years of dust
    dust = {"BaseTex": tex["T_YRCarDust"]}
    instance("MI_YRCarPaint", surface, dust, {"Roughness": 0.42, "Specular": 0.45, "MacroAmount": 0.05}, {"Tint": (1.2, 1.2, 1.2, 1)})
    instance("MI_YRCarGlass", surface, dust, {"Roughness": 0.16, "Specular": 0.5, "MacroAmount": 0.0}, {"Tint": (1.2, 1.2, 1.2, 1)})
    instance("MI_YRCarTrim", surface, {"BaseTex": white}, {"Roughness": 0.75, "Specular": 0.3, "MacroAmount": 0.05})
    instance("MI_YRKeyGlow", build_glow_master(tex["T_YRColumnMarks"]), None, {"Luminance": 60.0})
    # Level 2: the paint of the walls comes with the mesh; where it has gone the plaster or brick shows
    instance("MI_YRPeelPaint", concrete, {"BaseTex": tex["T_YRPeelPaint"]},
             {"MacroAmount": 0.18, "Broad": 0.22, "PaintLine": 0.36, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.62, "Specular": 0.35})
    instance("MI_YRBrickWall", concrete, {"BaseTex": tex["T_YRBrickWall"]},
             {"MacroAmount": 0.22, "Broad": 0.26, "PaintLine": 0.30, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.92, "Specular": 0.25})
    instance("MI_YRPipeWrap", surface, {"BaseTex": tex["T_YRPipeWrap"]}, {"Roughness": 0.88, "Specular": 0.3, "MacroAmount": 0.14})
    instance("MI_YRRustMetal", surface, {"BaseTex": tex["T_YRRustMetal"]}, {"Roughness": 0.82, "Specular": 0.35, "MacroAmount": 0.14})
    instance("MI_YRWarmTube", lens, {"LensTex": white}, {"Luminance": 1300.0}, {"Tint": (1.0, 0.80, 0.46, 1)})
    # Level 3: papers, woods and cloths take their colour from the mesh. From Wood on, the later levels use them too
    for name, rough, spec, macro in (("BellPaper", 0.80, 0.30, 0.10), ("WovenCarpet", 0.96, 0.20, 0.14), ("Panelling", 0.46, 0.45, 0.08),
                                     ("Parquet", 0.38, 0.45, 0.10), ("Wood", 0.44, 0.45, 0.08), ("Plaster", 0.88, 0.30, 0.10),
                                     ("Tile", 0.24, 0.50, 0.05), ("Cloth", 0.95, 0.20, 0.06)):
        instance("MI_YR" + name, surface, {"BaseTex": tex["T_YR" + name]}, {"Roughness": rough, "Specular": spec, "MacroAmount": macro})
    instance("MI_YRPicture", surface, {"BaseTex": tex["T_YRPictures"]}, {"Roughness": 0.55, "Specular": 0.4, "MacroAmount": 0.05})
    instance("MI_YRGloss", surface, {"BaseTex": white}, {"Roughness": 0.28, "Specular": 0.5, "MacroAmount": 0.05})
    instance("MI_YRShadeGlass", lens, {"LensTex": white}, {"Luminance": 380.0}, {"Tint": (1.0, 0.82, 0.55, 1)})
    instance("MI_YRPlate", mark, None, {"FlakeLine": -10.0, "Roughness": 0.4}, {"LetterColour": (0.03, 0.025, 0.02, 1)})
    log("done: textures, sounds and materials under " + ROOT)


if __name__ == "__main__":
    run()
