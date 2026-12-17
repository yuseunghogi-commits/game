"""Yellow Rooms (UE 5.9): import the generated source art and build the materials.

Run once in the editor, after the first build (Tools > Execute Python Script..., or the Output Log's
Python console):

    import yr_setup; yr_setup.run()

It is idempotent: existing assets are updated in place. Source files come from
Content/SourceArt (written by Tools/AssetGen, see README). Creates, under /Game/YellowRooms:

    Textures/T_YR*         imported PNGs (sRGB except the macro-variation map)
    Audio/S_YRHumLoop      looping ballast hum; Audio/S_YRFlicker one-shot buzz
    Materials/M_YRSurface  master: BaseTex * Tint * vertex colour * macro variation (UV1)
    Materials/M_YRLens     master: lens texture, emissive scaled by vertex colour red and
                           per-instance custom data 0 (brightness, driven at runtime)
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
                       ("T_YRLens", True), ("T_YRMacro", False)):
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
    hum = import_file("S_YRHumLoop.wav", ROOT + "/Audio")
    hum.set_editor_property("looping", True)
    EAL.save_loaded_asset(hum)
    import_file("S_YRFlicker.wav", ROOT + "/Audio")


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
    log("done: textures, sounds and materials under " + ROOT)


if __name__ == "__main__":
    run()
