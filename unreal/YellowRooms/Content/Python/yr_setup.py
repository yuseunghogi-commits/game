"""Create the two parent materials Yellow Rooms uses (run once in the editor:
Tools > Execute Python Script..., or `py Content/Python/yr_setup.py` in the Output Log).

M_YRSurface : BaseColor = BaseTex(UV0) * Tint, Roughness param, Specular 0.3, two-sided.
M_YREmissive: Emissive = Emissive * Strength * PerInstanceCustomData[0], dark base colour.
UVs come from the mesh (world-aligned metres / repeat, built in C++), so no projection is needed.
"""
import unreal

PATH = "/Game/YellowRooms"
lib = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def make(name):
    full = f"{PATH}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    return tools.create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())


def surface():
    m = make("M_YRSurface")
    m.set_editor_property("two_sided", True)
    tex = lib.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0)
    tex.set_editor_property("parameter_name", "BaseTex")
    tex.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
    tint = lib.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, 250)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = lib.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 100)
    lib.connect_material_expressions(tex, "RGB", mul, "A")
    lib.connect_material_expressions(tint, "", mul, "B")
    lib.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = lib.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -300, 300)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.85)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = lib.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 400)
    spec.set_editor_property("r", 0.3)
    lib.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    lib.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)


def emissive():
    m = make("M_YREmissive")
    col = lib.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, 0)
    col.set_editor_property("parameter_name", "Emissive")
    col.set_editor_property("default_value", unreal.LinearColor(1, 0.97, 0.88, 1))
    strength = lib.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, 200)
    strength.set_editor_property("parameter_name", "Strength")
    strength.set_editor_property("default_value", 6.0)
    per = lib.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, -700, 350)
    per.set_editor_property("data_index", 0)
    per.set_editor_property("const_default_value", 1.0)
    m1 = lib.create_material_expression(m, unreal.MaterialExpressionMultiply, -450, 100)
    lib.connect_material_expressions(col, "", m1, "A")
    lib.connect_material_expressions(strength, "", m1, "B")
    m2 = lib.create_material_expression(m, unreal.MaterialExpressionMultiply, -250, 150)
    lib.connect_material_expressions(m1, "", m2, "A")
    lib.connect_material_expressions(per, "", m2, "B")
    lib.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    base = lib.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -250, 350)
    base.set_editor_property("constant", unreal.LinearColor(0.85, 0.84, 0.8, 1))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)


unreal.EditorAssetLibrary.make_directory(PATH)
surface()
emissive()
unreal.log("Yellow Rooms materials created in " + PATH)
