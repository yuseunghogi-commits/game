"""Yellow Rooms (UE 5.9): import the generated source art and build the materials.

Run once in the editor, after the first build (Tools > Execute Python Script..., or the Output Log's
Python console):

    import yr_setup; yr_setup.run()

It is idempotent: existing assets are updated in place. The pictures come from Content/SourceArt
(written by Tools/AssetGen, see README). Those of walls, floors and the like are drawn here, on this
computer, much finer than they are kept there, and each with its relief (UYRArtTools, into Saved/YRArt):
the first run takes a while. yr_setup.run(2048) is quicker and half as fine. Creates, under /Game/YellowRooms:

    Textures/T_YR*         imported PNGs (sRGB except the masks: macro variation, puddles, column numbers)
    Textures/T_YR*_N, _S   a surface's relief; how open to the light (R), how rough (G) and how high (B) it is
    Audio/S_YRHumLoop      looping ballast hum; Audio/S_YRFlicker one-shot buzz
    Audio/S_YRGarageLoop   Level 1's looping ventilation; Audio/S_YRDrip one-shot drop
    Audio/S_YRExit*        the keypad and the door of Level 1's way out
    Audio/S_YRPipeLoop, S_YRMagnetLoop, S_YRPipeKnock, S_YRTubeTurn, S_YRIronDoor   Level 2
    Audio/S_YRInn*         Level 3: the waltz, the house at night, and what is put right in it
    Audio/S_YRSchool*      Level 4: its corridors, far-off children, a reed organ, the clock, the bell, the shutters
    Audio/S_YRMall*        Level 5: the music, the air, the ruin, the turn of an age, the handles, the bolts, the gate
    Audio/S_YRNightLoop, S_YRMusicBox, S_YRBoxFlag, S_YRDoorRattle, S_YRDoorKnock, S_YRHouseLatch, S_YRHouseDoor   Level 6
    Audio/S_YRPool*, S_YRLapLoop, S_YRWade*   Level 7: its halls, moving water, steps in it, a drop, going under
    Audio/S_YRCourt*       Level 13: its yards, climbing in at a window, curtains drawn somewhere
    Audio/S_YRStair*, S_YRCan*, S_YRRingBreak, S_YRWindLoop   Level 8: the well, the can, the end of the ring, the open air at the bottom
    Audio/S_YRSeaLoop, S_YRTideLoop, S_YRUnderLoop, S_YRHornFar, S_YRHullCreak, S_YRSplash, S_YRMudStep*, S_YRPlankStep, S_YRHullStep   Level 9
    Audio/S_YRTrain*, S_YRStationLoop, S_YRRailBeat, S_YRBrakeHandle, S_YRLightsOut, S_YRTileStep   Level 10
    Audio/S_YRAirportLoop, S_YRBelt*, S_YRWalkLoop, S_YRShutterUp, S_YRReader*, S_YRCase*, S_YRFlapBrush, S_YRTagTear, S_YRCarpetStep   Level 11
    Audio/S_YRMuseumLoop, S_YRPicture*, S_YRPaintThrough, S_YRCanvasPaint, S_YRFarShift, S_YRBoardCreak   Level 12
    Audio/S_YRDrift*       Level 0.5: its air, a leap, a landing, the pieces of a picture that find their places
    Materials/M_YRSurface  master: BaseTex * Tint * vertex colour * macro variation (UV1), with the relief
                           and roughness of NormalTex and SurfTex where UseMaps is 1
    Materials/M_YRLens     master: lens texture, emissive scaled by vertex colour red (brightness, driven at runtime)
    Materials/M_YRConcrete master, Level 1: as M_YRSurface, plus paint worn off down to the bare
                           concrete, tones that drift over the length of the hall, and damp patches
                           and puddles where WetTex and vertex colour alpha are high
    Materials/M_YRPeel     master, Level 2: the same for paint on plaster, which comes off in flakes where it is damp: under it an
                           older coat, then T_YRBarePlaster. T_YRPeelPaint's fourth channel says what goes first
    Materials/M_YRPainted  master, Level 1: painted metal, with rust (T_YRRustMetal) coming through in the same way
    Materials/M_YRMark     master, Level 1: a painted band (vertex colour) with a character on it,
                           flaking off the concrete
    Materials/M_YRStain    master, Level 1: oil, rust, soot and cracks; darkens what is behind it
    Materials/M_YRGlow     master, Level 1: lit characters on the keypad's black display and keys
    Materials/M_YRSunlit, M_YRMarkSun  masters, Level 4: as M_YRSurface and M_YRMark, with the sun that falls in by
                           the windows drawn by the surface itself (UV2, UV3; the sun is set at runtime)
    Materials/M_YRChalk, M_YRChalkSun  masters, Level 4: strokes of chalk and crayon, cut out
    Materials/M_YRPane     master, Level 4: a window's glass, or the sky over a yard
    Materials/M_YRMoss     master, Level 5: moss, cut out where the texture's fourth channel and vertex alpha say it has grown
    Materials/M_YRLeaf     master, Level 5: cut-out plants; M_YRCrown the same for Level 6's trees, hedges and wire (M_YRLeafSun, M_YRCrownSun
                           for Level 4's yards); light comes through their leaves;
                           M_YRPaper, M_YRPaperSun for what is printed, and gaps in walls, in all the later levels
    Materials/M_YRLit      master, Level 5: signs and shop windows (Level 6: windows of houses, street signs; Level 13: curtains with a light behind them); vertex alpha is how brightly they are lit from inside
    Materials/M_YRPool     master, Level 7: as M_YRSunlit, with the light that moving water throws back up on it
    Materials/M_YRRipple   master, Level 7: the water; it works out itself what it mirrors
    Materials/M_YRDrift, M_YRDriftPaper  masters, Level 0.5: no lamp lights them; the light that falls on a surface comes with
                           the mesh (UV2, UV3, and in the tangent where it comes from, for the relief), and the mist between
                           it and the eye is worked out in the material. What is smooth mirrors the room where light is real
    Materials/M_YRMist     master, Level 0.5: the mist itself, where nothing stands before it
    Materials/MI_YR<Surface>Adrift  their instances
    Materials/M_YROwn, M_YROwnCut  masters, Levels 8 to 12: the same; MI_YR<Surface>Own their instances
    Materials/M_YROwnPeel, M_YROwnPainted  masters, Levels 8 to 12: as M_YRPeel and M_YRPainted
    Materials/M_YROwnMud, M_YROwnSea  masters, Level 9: mud that mirrors the sky where it is wet, with a picture of its own on its banks, and the sea
    Materials/MI_YR<Surface>Sun  their instances, one per yr::mesh::Sunlit surface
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
def import_file(filename, dest, folder=None):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(folder or SRC, filename)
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


# what UYRArtTools::WriteSurfaceMaps draws: these have their own relief
SURFACES = ("Wallpaper", "Carpet", "CeilingTile", "ConcreteFloor", "RoadPaint", "ConcreteWall", "ConcreteCeiling", "Metal", "Timber", "BlockWall", "CarDust",
            "PeelPaint", "BarePlaster", "BrickWall", "PipeWrap", "RustMetal", "BellPaper", "WovenCarpet", "Panelling", "Wood", "Parquet", "Plaster", "Tile", "Cloth",
            "FloorTile", "Louvre", "Books", "Ground", "Terrazzo", "Panels", "Moss", "Siding", "Shingle", "Asphalt", "Paving", "Lawn", "Hedge", "Bark",
            "PoolTile", "Mosaic", "PileCarpet", "Mud", "MudBank", "Rock", "Slab", "Damask", "Oil", "Skin", "Hair", "MossBed", "LimeWall", "Drape", "Foliage", "Crown")


def draw_surfaces(most):
    """The folder with the fine pictures and their relief, or None: then the pictures of Content/SourceArt do, without relief."""
    tools = getattr(unreal, "YRArtTools", None)
    if tools is None:
        log("no YRArtTools: build the project first. Going on with the small pictures, without relief")
        return None
    folder = unreal.Paths.convert_relative_path_to_full(os.path.join(unreal.Paths.project_saved_dir(), "YRArt"))
    log("drawing %d surfaces, up to %d x %d. This takes some minutes the first time ..." % (len(SURFACES), most, most))
    there = tools.write_surface_maps(folder, most)
    if there < len(SURFACES):
        log("only %d of %d surfaces could be drawn in %s: going on with the small pictures, without relief" % (there, len(SURFACES), folder))
        return None
    return folder


def finish_texture(t, srgb, compression, group):
    t.set_editor_property("srgb", srgb)
    t.set_editor_property("compression_settings", compression)
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    t.set_editor_property("lod_group", group)
    EAL.save_loaded_asset(t)
    return t


def import_textures(fine=None):
    """All of them by name. `fine`: the folder draw_surfaces has filled."""
    TC, GROUP = unreal.TextureCompressionSettings, unreal.TextureGroup
    tex = {}
    for name, folder in [("T_YRFlat", None)] + [("T_YR" + n, fine) for n in SURFACES if fine]:
        tex[name + "_N"] = finish_texture(import_file(name + "_N.png", ROOT + "/Textures", folder), False, TC.TC_NORMALMAP, GROUP.TEXTUREGROUP_WORLD_NORMAL_MAP)
        tex[name + "_S"] = finish_texture(import_file(name + "_S.png", ROOT + "/Textures", folder), False, TC.TC_MASKS, GROUP.TEXTUREGROUP_WORLD)
    for name, srgb in (("T_YRWallpaper", True), ("T_YRCarpet", True), ("T_YRCeilingTile", True),
                       ("T_YRLens", True), ("T_YRMacro", False),
                       # Level 1
                       ("T_YRConcreteFloor", True), ("T_YRRoadPaint", True), ("T_YRConcreteWall", True),
                       ("T_YRConcreteCeiling", True), ("T_YRMetal", True), ("T_YRTimber", True),
                       ("T_YRBlockWall", True), ("T_YRStains", True), ("T_YRCarDust", True),
                       ("T_YRColumnMarks", False), ("T_YRWet", False),
                       # Level 2
                       ("T_YRPeelPaint", True), ("T_YRBarePlaster", True), ("T_YRBrickWall", True), ("T_YRPipeWrap", True), ("T_YRRustMetal", True),
                       # Level 3
                       ("T_YRBellPaper", True), ("T_YRWovenCarpet", True), ("T_YRPanelling", True), ("T_YRWood", True),
                       ("T_YRParquet", True), ("T_YRPlaster", True), ("T_YRTile", True), ("T_YRCloth", True), ("T_YRPictures", True),
                       # Level 4
                       ("T_YRFloorTile", True), ("T_YRLouvre", True), ("T_YRBooks", True), ("T_YRGround", True),
                       ("T_YRChalk", False), ("T_YRWindowHaze", True),
                       # Level 5
                       ("T_YRTerrazzo", True), ("T_YRPanels", True), ("T_YRMoss", True), ("T_YRFoliage", True), ("T_YRGoods", True),
                       ("T_YRDisplays", True), ("T_YRSigns", True), ("T_YRInlays", False), ("T_YRPosters", True), ("T_YRWater", True),
                       # Level 6
                       ("T_YRSiding", True), ("T_YRShingle", True), ("T_YRAsphalt", True), ("T_YRPaving", True), ("T_YRLawn", True),
                       ("T_YRHedge", True), ("T_YRBark", True), ("T_YRCrown", True), ("T_YRPanes", True), ("T_YRWaysigns", True),
                       # Level 7
                       ("T_YRPoolTile", True), ("T_YRMosaic", True), ("T_YRWaterLight", False),
                       # Level 13
                       ("T_YRMossBed", True), ("T_YRLimeWall", True), ("T_YRDrape", True),
                       # Level 0.5
                       ("T_YRPileCarpet", True),
                       # Level 9
                       ("T_YRMud", True), ("T_YRMudBump", False), ("T_YRMudBank", True), ("T_YRRock", True), ("T_YRSeaBump", False),
                       # Level 11
                       ("T_YRSlab", True),
                       # Level 12
                       ("T_YRDamask", True), ("T_YROil", True),
                       # the creatures
                       ("T_YRSkin", True), ("T_YRHair", True),
                       # every later level
                       ("T_YRPapers", True)):
        t = import_file(name + ".png", ROOT + "/Textures", fine if name[4:] in SURFACES else None)
        if name in ("T_YRFoliage", "T_YRCrown", "T_YRMoss"):
            keep_cover(t)
        tex[name] = finish_texture(t, srgb, TC.TC_DEFAULT if srgb else TC.TC_MASKS, GROUP.TEXTUREGROUP_WORLD)
    return tex


def keep_cover(t):
    """Thin leaves must not melt away with distance: its smaller copies stay as full as the picture itself."""
    try:
        t.set_editor_property("do_scale_mips_for_alpha_coverage", True)
        t.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0.0, 0.0, 0.0, 0.3333))
    except Exception as e:
        log("%s: its leaves may get thinner with distance (%s)" % (t.get_name(), e))


def import_sounds():
    for name in ("S_YRHumLoop.wav", "S_YRGarageLoop.wav", "S_YRPipeLoop.wav", "S_YRMagnetLoop.wav",
                 "S_YRInnLoop.wav", "S_YRInnWaltz.wav",
                 "S_YRSchoolLoop.wav", "S_YRSchoolChildren.wav", "S_YRSchoolOrgan.wav",
                 "S_YRMallMusic.wav", "S_YRMallLoop.wav", "S_YRMallRuin.wav",
                 "S_YRNightLoop.wav", "S_YRMusicBox.wav",
                 "S_YRPoolLoop.wav", "S_YRLapLoop.wav", "S_YRCourtLoop.wav", "S_YRDriftLoop.wav",
                 "S_YRStairLoop.wav", "S_YRCanFallLoop.wav", "S_YRWindLoop.wav",
                 "S_YRSeaLoop.wav", "S_YRTideLoop.wav", "S_YRUnderLoop.wav",
                 "S_YRTrainLoop.wav", "S_YRTrainBrake.wav", "S_YRStationLoop.wav",
                 "S_YRAirportLoop.wav", "S_YRBeltLoop.wav", "S_YRWalkLoop.wav",
                 "S_YRMuseumLoop.wav"):
        loop = import_file(name, ROOT + "/Audio")
        loop.set_editor_property("looping", True)
        EAL.save_loaded_asset(loop)
    for name in ("S_YRFlicker.wav", "S_YRDrip.wav", "S_YRExitKey.wav", "S_YRExitDenied.wav", "S_YRExitOpen.wav",
                 "S_YRPipeKnock.wav", "S_YRTubeTurn.wav", "S_YRIronDoor.wav",
                 "S_YRInnTidy.wav", "S_YRInnSwitch.wav", "S_YRInnLever.wav", "S_YRInnBolt.wav",
                 "S_YRSchoolBell.wav", "S_YRSchoolStrike.wav", "S_YRSchoolWheel.wav", "S_YRSchoolDoors.wav",
                 "S_YRMallTurn.wav", "S_YRMallHandle.wav", "S_YRMallStuck.wav", "S_YRMallBolt.wav", "S_YRMallGate.wav",
                 "S_YRBoxFlag.wav", "S_YRDoorRattle.wav", "S_YRDoorKnock.wav", "S_YRHouseLatch.wav", "S_YRHouseDoor.wav",
                 "S_YRWadeA.wav", "S_YRWadeB.wav", "S_YRWadeC.wav", "S_YRPoolDrop.wav", "S_YRPoolUnder.wav",
                 "S_YRCourtClimb.wav", "S_YRCourtRail.wav",
                 "S_YRDriftLeap.wav", "S_YRDriftLand.wav", "S_YRDriftWhole.wav",
                 "S_YRStairStep.wav", "S_YRCanTake.wav", "S_YRCanLetGo.wav", "S_YRCanDown.wav", "S_YRCanTing.wav", "S_YRCanLand.wav", "S_YRCanClang.wav", "S_YRRingBreak.wav",
                 "S_YRHornFar.wav", "S_YRHullCreak.wav", "S_YRSplash.wav", "S_YRMudStepA.wav", "S_YRMudStepB.wav", "S_YRPlankStep.wav", "S_YRHullStep.wav",
                 "S_YRRailBeat.wav", "S_YRTrainDoors.wav", "S_YRTrainChime.wav", "S_YRBrakeHandle.wav", "S_YRLightsOut.wav", "S_YRTileStep.wav",
                 "S_YRBeltStart.wav", "S_YRShutterUp.wav", "S_YRReaderGood.wav", "S_YRReaderBad.wav", "S_YRCaseUp.wav", "S_YRCaseDown.wav", "S_YRFlapBrush.wav", "S_YRTagTear.wav", "S_YRCarpetStep.wav",
                 "S_YRPictureTake.wav", "S_YRPictureHang.wav", "S_YRPaintThrough.wav", "S_YRCanvasPaint.wav", "S_YRFarShift.wav", "S_YRBoardCreak.wav",
                 "S_YRBeastGrowl.wav", "S_YRBeastBark.wav", "S_YRBeastPant.wav", "S_YRBeastClaws.wav", "S_YRBeastMumble.wav", "S_YRBeastRip.wav",
                 "S_YRBeastShriek.wav", "S_YRBeastSteps.wav", "S_YRBeastGrin.wav", "S_YRBeastThump.wav", "S_YRBlackout.wav",
                 "S_YRBeastMoan.wav", "S_YRBeastScratch.wav", "S_YRBeastHorn.wav", "S_YRBeastSplash.wav", "S_YRBeastSkitter.wav", "S_YRBeastFlutter.wav"):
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


# How rough a surface is: what its picture says or, without one, a number; a little more or less of it from place to place.
ROUGH_CODE = "return clamp(lerp(Plain, Surf.g, Use) * (1.0 + (Macro - 0.5) * 0.20), 0.03, 1.0);"
# What light does not get into, in joints and between threads, is darker than the picture alone makes it
HOLLOW_CODE = "return 1.0 - (1.0 - Surf.r) * 0.6 * Use;"
RELIEF_CODE = "return normalize(float3(Slope.xy * (Relief * Use), max(Slope.z, 0.05)));"


class Feel:
    """What a surface has besides its colour: its relief, how rough it is and how deep its hollows are."""

    def __init__(self, mat, x, y, flat, uv=None):
        self.mat, self.x, self.y = mat, x, y
        normal = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name="NormalTex", texture=flat[0],
                      sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        surf = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y + 250, parameter_name="SurfTex", texture=flat[1],
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        if uv is not None:
            link(uv, "", normal, "UVs")
            link(uv, "", surf, "UVs")
        # what is asked of it: a node and which of its outputs
        self.normal, self.surf, self.deep = (normal, "RGB"), (surf, "RGB"), (surf, "R")
        self.use = scalar(mat, x, y + 500, "UseMaps", 0.0)
        self.stands_out = self.use  # whether it has a relief

    def replace(self, normal, surf):
        """Two float3 worked out from more than one picture take the place of the pictures. The first knows by itself whether there are any."""
        self.normal, self.surf, self.deep = (normal, ""), (surf, ""), (masked(self.mat, self.x + 250, self.y + 250, surf, "r"), "")
        self.stands_out = expr(self.mat, unreal.MaterialExpressionConstant, self.x + 250, self.y + 500, r=1.0)

    def slope(self, x, y):
        """Its relief, in its own frame."""
        return custom(self.mat, x, y, RELIEF_CODE, (("Slope",) + self.normal, ("Use", self.stands_out, ""), ("Relief", scalar(self.mat, self.x, self.y + 600, "Relief", 1.0), "")), 3)

    def rough(self, x, y, value, macro):
        return custom(self.mat, x, y, ROUGH_CODE, (("Plain", scalar(self.mat, self.x, self.y + 700, "Roughness", value), ""), ("Surf",) + self.surf, ("Use", self.use, ""),
                                                   ("Macro", macro, "R")))

    def hollow(self, x, y):
        return custom(self.mat, x, y, HOLLOW_CODE, (("Surf",) + self.surf, ("Use", self.use, "")))

    def finish(self, x, y, colour, macro, rough, spec):
        """Wires all of it and the colour. Returns the colour as it comes out."""
        out = math2(self.mat, unreal.MaterialExpressionMultiply, x, y, colour, self.hollow(x - 200, y + 100))
        MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(self.slope(x, y + 300), "", unreal.MaterialProperty.MP_NORMAL)
        MEL.connect_material_property(self.deep[0], self.deep[1], unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
        MEL.connect_material_property(self.rough(x, y + 450, rough, macro), "", unreal.MaterialProperty.MP_ROUGHNESS)
        MEL.connect_material_property(scalar(self.mat, x, y + 600, "Specular", spec), "", unreal.MaterialProperty.MP_SPECULAR)
        return out


# Two layers: a coat, and what comes to light where it has gone (UnderTex). The fourth channel of BaseTex says where it goes first (0) and
# where last (1); how far it has got depends on how damp a place is, on a little luck, and on the vertex colour's alpha: 0 keeps all of it.
# Between the two an older coat shows, which goes a little later. Go: what is gone where it is dry, how damp it is where the first and the
# last goes, how much later the older coat does; Body: luck, mm the coat is thick, the older one, how far rust runs down over it.
LOOSE_CODE = """
float wide = 0.0;
#if PIXELSHADER
wide = max(length(ddx(At)), length(ddy(At)));
#endif
float loose = Go.x + 0.92 * smoothstep(Go.y, Go.z, Wet) + (Fine - 0.5) * Body.x + (Stays - 1.0) * 1.1;
return float3(loose, 0.004 + 0.6 * (1.0 - exp(-28.0 * wide)), max(0.0004, wide));
"""
LAYERS_CODE = """
float4 a = (Loose.x - Loose.y).xxxx, b = (Loose.x + Loose.y).xxxx, beside = float4(Left, Right, Above, Below);
float4 high = Body.y * smoothstep(a, b, beside) + Body.z * smoothstep(a - Go.w, b - Go.w, beside);
float top = smoothstep(a.x, b.x, Order), old = smoothstep(a.x - Go.w, b.x - Go.w, Order), here = Body.y * top + Body.z * old;
"""
COAT_CODE = LAYERS_CODE + "return float3(top, old, 1.0 - 0.50 * saturate((high.z - here) / Body.y) - 0.25 * saturate((max(high.x, high.y) - here) / Body.y));"
# its edges stand off, and what is left of it curls up before it goes
LIP_CODE = LAYERS_CODE + """
float curl = 0.30 + 0.70 * (1.0 - smoothstep(0.02, 0.34, Order - Loose.x));
float2 lean = float2((high.y - high.x) / 2.0, (high.w - high.z) / 3.5) / (Long * Loose.z);
lean -= Slope.xy / max(Slope.z, 0.2) * (curl * top * Use) + Lower.xy / max(Lower.z, 0.2) * ((1.0 - top) * (1.0 - 0.6 * old) * Use);
return normalize(float3(-lean, 1.0));
"""
RUN_CODE = """
float3 gone = 1.0 - smoothstep((Loose.x - Loose.y).xxx, (Loose.x + Loose.y).xxx, float3(One, Two, Three));
return saturate((1.0 - smoothstep(0.0, 0.10, Order - Loose.x)) * 0.8 + dot(gone, float3(0.46, 0.30, 0.14))) * Body.w;
"""
COAT_LOOK_CODE = """
float lum = max(V.r, max(V.g, V.b));
float3 older = lerp(Dark, Pale, smoothstep(0.35, 0.62, lum)) * (Base.g * (0.55 + 0.50 * lum) * (0.80 + 0.49 * Under.r));
float3 whole = Base * V * (1.0 - Run * float3(0.10, 0.38, 0.60));
return lerp(lerp(Under * (Bare.x + Bare.y * lum), older, Coat.y), whole, Coat.x) * Coat.z;
"""
COAT_SURF_CODE = "return lerp(lerp(Low, float3(1.0, min(1.0, Surf.g + 0.12), 0.5), Coat.y), Surf, Coat.x) + float3(0.0, 0.18 * Run * Coat.x, 0.0);"
# yr::mesh and the previews know these numbers too: Go, Body, the older coat where the paint is dark and where it is pale, how bright what
# is below is by itself and by the paint over it, mm one repeat of the picture measures, how many of the lower one go into it
PAINT_COAT = ((-0.020, 0.53, 0.72, 0.34), (0.18, 1.1, 0.45, 0.0), (0.64, 0.60, 0.49, 1), (0.44, 0.56, 0.50, 1), (0.50, 0.62), 3600.0, 2.0)
RUST_COAT = ((-0.085, 0.53, 0.75, 0.05), (0.42, 0.16, 0.05, 0.55), (0.32, 0.15, 0.105, 1), (0.32, 0.15, 0.105, 1), (0.92, 0.0), 1500.0, 1.0)


def coated(mat, x, y, coat, base, paint, wet, white, flat, feel):
    """The two layers of `coat`: `base` samples BaseTex, `paint` is the colour it was given, `wet` samples WetTex over 25 m. Returns the
    colour that shows, and puts the relief of both into `feel`."""
    go, body, dark, pale, bare, long, times = coat
    MASKS, NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    at = expr(mat, unreal.MaterialExpressionTextureCoordinate, x, y, coordinate_index=0)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, x, y + 150)

    def four(names, values, row):
        return custom(mat, x + 250, row, "return float4(A, B, C, D);", tuple((k, scalar(mat, x, row + 90 * i, n, v), "") for i, (k, n, v) in enumerate(zip("ABCD", names, values))), 4)

    go = four(("CoatLeast", "CoatFrom", "CoatTo", "CoatRing"), go, y + 300)
    runs = body[3] > 0
    body = four(("CoatLuck", "CoatThick", "CoatThin", "CoatRuns"), body, y + 700)
    fine = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x + 250, y + 1100, parameter_name="WetTex", texture=wet[1], sampler_type=MASKS)
    link(macro_uv(mat, x, y + 1100, 2.0), "", fine, "UVs")
    loose = custom(mat, x + 500, y + 300, LOOSE_CODE, (("At", at, ""), ("Go", go, ""), ("Body", body, ""), ("Wet", wet[0], "R"), ("Fine", fine, "R"), ("Stays", vcol, "A")), 3)

    def order(du, dv, row, texels=True):
        """The order so many texels beside, or so far along the picture."""
        t = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x + 1000, row, parameter_name="BaseTex", texture=white)
        pins = (("At", at, ""), ("Loose", loose, "")) if texels else (("At", at, ""),)
        link(custom(mat, x + 750, row, "return At + float2(%s, %s)%s;" % (du, dv, " * Loose.z" if texels else ""), pins, 2), "", t, "UVs")
        return t

    known = [("Order", base, "A")] + [(name, order(du, dv, y + 300 + 250 * i), "A") for i, (name, du, dv) in enumerate((("Left", -1.0, 0.0), ("Right", 1.0, 0.0), ("Above", 0.0, -2.5), ("Below", 0.0, 1.0)))]
    known += [("Loose", loose, ""), ("Go", go, ""), ("Body", body, "")]
    layers = custom(mat, x + 1300, y + 300, COAT_CODE, known, 3)
    if runs:
        run = custom(mat, x + 1300, y + 900, RUN_CODE, [("Order", base, "A")] + [(name, order(0.0, -0.022 * (i + 1), y + 1300 + 250 * i, False), "A") for i, name in enumerate(("One", "Two", "Three"))]
                     + [("Loose", loose, ""), ("Body", body, "")])
    else:
        run = expr(mat, unreal.MaterialExpressionConstant, x + 1300, y + 900, r=0.0)
    more = math2(mat, unreal.MaterialExpressionMultiply, x + 250, y + 1500, at, scalar(mat, x, y + 1600, "UnderTimes", times))
    under, lower, low = (expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x + 500, y + 1500 + 260 * i, parameter_name=name, texture=blank, **kind) for i, (name, blank, kind) in enumerate((
        ("UnderTex", white, {}), ("UnderNormal", flat[0], {"sampler_type": NORMAL}), ("UnderSurf", flat[1], {"sampler_type": MASKS}))))
    for t in (under, lower, low):
        link(more, "", t, "UVs")
    lip = custom(mat, x + 1600, y + 600, LIP_CODE, known + [("Slope",) + feel.normal, ("Lower", lower, "RGB"), ("Use", feel.use, ""), ("Long", scalar(mat, x + 1300, y + 1200, "CoatLong", long), "")], 3)
    surf = custom(mat, x + 1600, y + 900, COAT_SURF_CODE, (("Surf",) + feel.surf, ("Low", low, "RGB"), ("Coat", layers, ""), ("Run", run, "")), 3)
    feel.replace(lip, surf)
    tone = custom(mat, x + 1300, y + 1400, "return float2(A, B);", (("A", scalar(mat, x + 1000, y + 2100, "BareTone", bare[0]), ""), ("B", scalar(mat, x + 1000, y + 2200, "BareByPaint", bare[1]), "")), 2)
    return custom(mat, x + 1600, y + 300, COAT_LOOK_CODE, (("Base", base, "RGB"), ("V", paint, ""), ("Under", under, "RGB"), ("Coat", layers, ""), ("Run", run, ""), ("Bare", tone, ""),
                                                           ("Dark", vector(mat, x + 1300, y + 1600, "OlderDark", dark), ""), ("Pale", vector(mat, x + 1300, y + 1800, "OlderPale", pale), "")), 3)


def build_surface_master(white, macro, flat, sun=False, ripples=None, rust=None, thin=False):
    """`rust`: the damp map, for painted metal that rusts where it is damp. `thin`: seen from both sides, as hair is."""
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    mat = new_material("M_YRThin" if thin else "M_YRPainted" if rust else "M_YRPool" if ripples else "M_YRSunlit" if sun else "M_YRSurface")
    if thin:
        mat.set_editor_property("two_sided", True)
    base = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -950, -250, parameter_name="BaseTex", texture=white)
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -950, 200, parameter_name="MacroTex", texture=macro,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)  # the macro texture imports as TC_MASKS
    link(macro_uv(mat, -1200, 200), "", mac, "UVs")
    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -950, -20, parameter_name="Tint",
                default_value=unreal.LinearColor(1, 1, 1, 1))
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -950, 80)
    feel = Feel(mat, -950, 600, flat)
    if rust:
        damp = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -3300, 200, parameter_name="WetTex", texture=rust, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        link(macro_uv(mat, -3550, 200, 4.0 / 25.0), "", damp, "UVs")
        colour = coated(mat, -3000, -300, RUST_COAT, base, math2(mat, MUL, -750, 0, tint, vcol), (damp, rust), white, flat, feel)
    else:
        colour = math2(mat, MUL, -350, -100, math2(mat, MUL, -550, -150, base, tint, "RGB"), vcol)
    much = math2(mat, MUL, -550, 420, scalar(mat, -750, 420, "MacroAmount", 0.08), 2.0)
    mottle = math2(mat, ADD, -200, 330, math2(mat, MUL, -350, 330, math2(mat, SUB, -550, 250, mac, 0.5, "R"), much), 1.0)
    out = feel.finish(0, 0, math2(mat, MUL, -150, -50, colour, mottle), mac, 0.85, 0.35)
    if sun:
        sunlight(mat, out, ripples)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_lens_master(lens_tex):
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRLens")
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -100, parameter_name="LensTex", texture=lens_tex)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -900, 150)
    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -900, 0, parameter_name="Tint", default_value=unreal.LinearColor(1, 0.97, 0.9, 1))
    bright = math2(mat, MUL, -400, 250, vcol, scalar(mat, -900, 450, "Luminance", 1200.0), "R")
    glow = math2(mat, MUL, -200, 50, math2(mat, MUL, -600, -50, tex, tint, "RGB"), bright)
    MEL.connect_material_property(seldom(mat, 0, 50, glow, 0.1), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # switched off, the diffuser is a dull opal panel
    MEL.connect_material_property(math2(mat, MUL, -200, -200, tex, 0.55, "RGB"), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, -200, 400, r=0.35), "", unreal.MaterialProperty.MP_ROUGHNESS)
    # the light that stands for the lamp may sit inside its glass, which must not hold it back
    see_through_for_shadows(mat, 0, 550)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_grin_master():
    """Eyes and teeth that shine by themselves, as much as the mesh says (vertex red, 0 to 1), and are otherwise black."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRGrin")
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -700, 0)
    glow = math2(mat, MUL, -200, 0, math2(mat, MUL, -450, 0, vcol, scalar(mat, -700, 200, "Luminance", 160.0), ""),
                 expr(mat, unreal.MaterialExpressionVectorParameter, -450, 200, parameter_name="Tint", default_value=unreal.LinearColor(1.0, 0.98, 0.90, 1)))
    MEL.connect_material_property(seldom(mat, 0, 0, glow, 0.2), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, -200, 300, r=0.01), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, -200, 400, r=0.6), "", unreal.MaterialProperty.MP_ROUGHNESS)
    no_traced_shadow(mat)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def no_traced_shadow(mat):
    """What is laid over a wall, or is clear, must not hold back the light of a traced lamp from what lies behind it."""
    try:
        mat.set_editor_property("cast_ray_traced_shadows", False)
    except Exception as e:
        log("%s may throw traced shadows (%s)" % (mat.get_name(), e))


def see_through_for_shadows(mat, x, y):
    """The surface throws no shadow: neither in shadow maps nor where shadows are traced."""
    try:
        mat.set_editor_property("cast_ray_traced_shadows", False)
        there = expr(mat, unreal.MaterialExpressionShadowReplace, x - 150, y)
    except Exception as e:
        log("the glass of lamps may throw shadows (%s)" % e)
        return
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    link(expr(mat, unreal.MaterialExpressionConstant, x - 300, y, r=1.0), "", there, "Default")
    link(expr(mat, unreal.MaterialExpressionConstant, x - 300, y + 100, r=0.0), "", there, "Shadow")
    MEL.connect_material_property(there, "", unreal.MaterialProperty.MP_OPACITY_MASK)


def seldom(mat, x, y, glow, share):
    """`glow` as the eye sees it, and `share` of it for the rays that gather light. Little where a lamp in the rig already gives off that light."""
    switch = getattr(unreal, "MaterialExpressionRayTracingQualitySwitch", None)
    if switch is None:
        log("no RayTracingQualitySwitch: with real light the lamps come out a little brighter than meant")
        return glow
    e = expr(mat, switch, x, y)
    link(glow, "", e, "Normal")
    link(math2(mat, unreal.MaterialExpressionMultiply, x - 150, y + 150, glow, share), "", e, "RayTraced")
    return e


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


# The same number as yr::drift::kMistPerM (C++).
MIST_PER_M = 0.0165

# How much of the sun gets to a point of a room through the row of windows it is in: 0 to 1. The same sum as
# yr::school::SunThrough (C++), which its tests check. P: metres along the windows' wall to the left of its normal,
# from the middle of the row, and metres from the wall. Q: the wall's normal times yr::mesh::SunCode, that is the
# number of windows, and in tenths which height they end at. Y: height. N: the surface's normal. To: towards the sun.
SUN_CODE = """
float code = max(length(Q), 0.001);
float count = floor(code);
float which = floor(frac(code) * 10.0);
float head = which < 0.5 ? 2.55 : which < 1.5 ? 2.75 : which < 2.5 ? 3.55 : which < 3.5 ? 4.25 : 5.25;
float2 wall = Q / code;
float into = -dot(To.xy, wall);
float t = max(P.y, 0.0) / max(into, 0.03);
float along = P.x + dot(To.xy, float2(-wall.y, wall.x)) * t;
float up = Y + To.z * t;
#if PIXELSHADER
float pixel = max(fwidth(along), fwidth(up));
#else
float pixel = 0.0;
#endif
float soft = 0.015 + 0.012 * t + 0.7 * min(0.5, pixel);
float place = along / 2.4 + count * 0.5;
float x = (frac(place) - 0.5) * 2.4;
float share = (up - 0.95) / (head - 0.95);
float open = saturate((0.70 - abs(x)) / soft + 0.5) * saturate((up - 0.95) / soft + 0.5) * saturate((head - up) / soft + 0.5);
open *= 1.0 - saturate((0.03 - abs(x)) / soft + 0.5) * min(1.0, 0.06 / soft);
open *= 1.0 - saturate((0.02 - abs((share - 0.36) * (head - 0.95))) / soft + 0.5) * min(1.0, 0.04 / soft);
open *= 1.0 - saturate((0.035 - abs((share - 0.70) * (head - 0.95))) / soft + 0.5) * min(1.0, 0.07 / soft);
float there = (code > 0.5 && into > 0.03 && P.y > -0.2 && place > 0.0 && place < count) ? 1.0 : 0.0;
return there * open * saturate(dot(N, To));
"""


def vector(mat, x, y, name, value):
    return expr(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*value))


def custom(mat, x, y, code, inputs, size=1):
    """A node of written shader code with `size` numbers as its result; `inputs`: name, node, output."""
    e = expr(mat, unreal.MaterialExpressionCustom, x, y)
    pins = []
    for name, _, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    e.set_editor_property("inputs", pins)
    e.set_editor_property("output_type", (unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT2,
                                          unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4)[size - 1])
    e.set_editor_property("code", code)
    for name, node, out in inputs:
        link(node, out, e, name)
    return e


def masked(mat, x, y, a, channels, a_out=""):
    e = expr(mat, unreal.MaterialExpressionComponentMask, x, y, r="r" in channels, g="g" in channels, b="b" in channels, a="a" in channels)
    link(a, a_out, e, "")
    return e


def sun_params(mat, x, y):
    """Set at runtime (UYRMaterialLibrary::SetSun); as they stand here, late in the afternoon."""
    return vector(mat, x, y, "SunTo", (-0.98, 0.09, 0.14, 0)), vector(mat, x, y + 150, "SunLight", (680.0, 245.0, 66.0, 0))


def moving(mat, x, y, ripples, lies, scale=1.0):
    """The net of light under ripples: two of them drifting over each other, and light where both are. 0.25 is as much as without ripples."""
    time = expr(mat, unreal.MaterialExpressionTime, x, y + 100)
    nets = []
    for k, (size, u, v) in enumerate(((scale, 0.031, 0.017), (scale * 0.9, -0.023, 0.029))):
        at = custom(mat, x + 200, y + 250 * k, "return Lies * %.4f + Time * float2(%.4f, %.4f);" % (size, u, v), (("Lies", lies, ""), ("Time", time, "")), 2)
        net = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x + 400, y + 250 * k, parameter_name="RippleTex", texture=ripples,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        link(at, "", net, "UVs")
        nets.append(net)
    return custom(mat, x + 700, y, "return min(A, B);", (("A", nets[0], "R"), ("B", nets[1], "R")))


def sunlight(mat, base, ripples=None):
    """Adds the sun that falls on the surface as light it gives off itself: base colour / pi x lux.
    `ripples`: also what the water sends on to it, as much as vertex alpha says; it comes from below, the way the sun went down."""
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    lies = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 1000, coordinate_index=2)
    windows = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 1100, coordinate_index=3)
    normal = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 1200)
    to, light = sun_params(mat, -1200, 1300)
    # low sun shows the grain of a wall; what is turned away from it as a whole gets none
    grain = custom(mat, -950, 1200, "return dot(N, To) > 0.0 ? W : -To;", (("N", normal, ""), ("W", expr(mat, unreal.MaterialExpressionPixelNormalWS, -1200, 1150), ""),
                                                                          ("To", masked(mat, -1050, 1300, to, "rgb"), "")), 3)
    # the height in metres. World positions are kept in two parts for large worlds; what comes out of a Frac is a plain number
    where = expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 1550)
    eighth = math2(mat, ADD, -1200, 1550, math2(mat, MUL, -1300, 1550, masked(mat, -1400, 1550, where, "b"), 1.0 / 800.0), 1.0 / 16.0)
    part = expr(mat, unreal.MaterialExpressionFrac, -1100, 1550)
    link(eighth, "", part, "")
    height = math2(mat, SUB, -900, 1550, math2(mat, MUL, -1000, 1550, part, 8.0), 0.5)
    share = custom(mat, -700, 1200, SUN_CODE, (("P", lies, ""), ("Q", windows, ""), ("Y", height, ""), ("N", grain, ""), ("To", masked(mat, -950, 1300, to, "rgb"), "")))
    sun = math2(mat, MUL, -450, 1100, light, math2(mat, MUL, -550, 1250, share, 1.0 / 3.14159265))
    # in a yard there is the sky instead, half of it hidden by the walls
    open_sky = custom(mat, -700, 1450, "float code = length(Q); return (code > 0.1 && code < 0.5) ? 0.17 * (1.0 + N.z) * (0.6 + 0.4 * saturate(Y / 7.0)) : 0.0;", (("Q", windows, ""), ("N", normal, ""), ("Y", height, "")))
    sky = math2(mat, MUL, -450, 1400, vector(mat, -700, 1600, "SkyLight", (200.0, 150.0, 108.0, 0)), open_sky)
    if ripples:
        net = moving(mat, -2100, 1900, ripples, macro_uv(mat, -2300, 1900), 2.4)
        thrown = custom(mat, -1100, 1900, "return length(Q) > 0.5 ? 0.0318 * Much * saturate(dot(N, To * float3(1, 1, -1))) * exp(-max(P.y, 0.0) / 10.0) * min(2.5, 7.0 * Net) : 0.0;",
                        (("P", lies, ""), ("Q", windows, ""), ("N", normal, ""), ("To", masked(mat, -1300, 2000, to, "rgb"), ""),
                         ("Much", expr(mat, unreal.MaterialExpressionVertexColor, -1300, 2100), "A"), ("Net", net, "")))
        sun = math2(mat, ADD, -350, 1050, sun, math2(mat, MUL, -900, 1900, light, thrown))
    lit = math2(mat, MUL, -200, 1100, base, math2(mat, ADD, -300, 1200, sun, sky))
    MEL.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


# How the water slopes (its normal, z up). Where: how far the ripples of each of two sets have come, in lengths of 2.4 m;
# Ways: which way each goes, times how high, 0.5 for none (yr::mesh::LayWater). Within a length there are waves of three
# sizes, whole numbers of each. Part: the place within 8 m, for the shiver that water never quite loses.
RIPPLE_CODE = """
float t0 = Time * 0.55 / 2.4;
float2 a = 6.2831853 * (Where - t0);
float2 high = 0.050 * cos(2.0 * a) + 0.055 * cos(3.0 * a + 1.7) + 0.040 * cos(5.0 * a + 4.1);
float2 slope = (First * 2.0 - 1.0) * high.x + (Second * 2.0 - 1.0) * high.y;
float2 q = 6.2831853 * Part;
slope.x += 0.0045 * (sin(6.0 * q.x + 3.0 * q.y + 1.1 * Time) + sin(-5.0 * q.x + 8.0 * q.y + 1.4 * Time));
slope.y += 0.0045 * (cos(4.0 * q.x - 6.0 * q.y + 1.2 * Time) + sin(8.0 * q.x + 4.0 * q.y - 0.9 * Time));
return normalize(float3(-slope, 1.0));
"""

# How much more light a ripple gathers on the bed under it: most where it is at its highest, less in its trough.
GATHER_CODE = """
float t0 = Time * 0.55 / 2.4;
float2 a = 6.2831853 * (Where - t0);
float2 bend = 2.618 * (0.050 * 2.0 * sin(2.0 * a) + 0.055 * 3.0 * sin(3.0 * a + 1.7) + 0.040 * 5.0 * sin(5.0 * a + 4.1));
return clamp(1.0 + 0.55 * (length(First * 2.0 - 1.0) * bend.x + length(Second * 2.0 - 1.0) * bend.y), 0.45, 1.9);
"""

# What comes up through the water. Tile: the tiles of the bed where the bent ray meets them; Lane: how far that is across
# the lanes, one dark line every 3.6 m; Shift: how far the ray went sideways under water, m. Red is lost first.
BED_CODE = """
float x = abs(frac(Lane + Shift.x / 3.6) - 0.5) * 3.6;
#if PIXELSHADER
float soft = clamp(fwidth(x), 0.004, 0.2);
#else
float soft = 0.05;
#endif
float on = 1.0 - smoothstep(0.15 - soft, 0.15 + soft, x);
float way = Depth + sqrt(Depth * Depth + dot(Shift, Shift));
float dark = 1.0 - 0.93 * smoothstep(0.45, 0.80, frac(Room.y + 0.01) / 0.9);
return Tile * lerp(float3(0.98, 1.0, 0.96), float3(0.10, 0.22, 0.25), 0.9 * on) * exp(-Loss * way) * (Gather * dark);
"""


def build_ripple_master(ripples, tiles):
    """Level 7's water. Where light is not real (Mirror 1, set by UYRMaterialLibrary) the surface works out what it mirrors: the row of
    windows of its hall, the sun in it, and for the rest an even light as bright as the hall is there (UV1). It is clear, and yet drawn
    as something solid, which costs no sorting and takes light like the floor it stands on: there is no bed under it, it works out
    where the bent ray would meet one and shows the tiles of that place."""
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    mat = new_material("M_YRRipple")
    mat.set_editor_property("tangent_space_normal", False)
    time = expr(mat, unreal.MaterialExpressionTime, -2400, -500)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -2400, -400)
    second = custom(mat, -2150, -300, "return float2(B, A);", (("B", vcol, "B"), ("A", vcol, "A")), 2)
    part = expr(mat, unreal.MaterialExpressionFrac, -2150, -150)
    link(math2(mat, MUL, -2300, -150, masked(mat, -2450, -150, expr(mat, unreal.MaterialExpressionWorldPosition, -2600, -150), "rg"), 1.0 / 800.0), "", part, "")
    normal = custom(mat, -1900, -400, RIPPLE_CODE, (("Where", expr(mat, unreal.MaterialExpressionTextureCoordinate, -2150, -600, coordinate_index=0), ""),
                                                    ("First", masked(mat, -2150, -400, vcol, "rg"), ""), ("Second", second, ""), ("Part", part, ""), ("Time", time, "")), 3)
    eye = expr(mat, unreal.MaterialExpressionCameraVectorWS, -1900, 0)
    lies = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 300, coordinate_index=2)
    windows = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 400, coordinate_index=3)
    room = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 200, coordinate_index=1)
    to_param, light = sun_params(mat, -1900, 600)
    to = masked(mat, -1700, 600, to_param, "rgb")
    sky = vector(mat, -1900, 900, "SkyLight", (300.0, 285.0, 252.0, 0))
    level = scalar(mat, -1900, 500, "Level", -0.46)
    ray = custom(mat, -1500, -100, "float3 r = reflect(-Eye, N); r.z = max(r.z, 0.01); return normalize(r);", (("Eye", eye, ""), ("N", normal, "")), 3)
    # what the ray meets: a window, or a wall, the paler the lower it goes
    opened = custom(mat, -1100, 100, SUN_CODE, (("P", lies, ""), ("Q", windows, ""), ("Y", level, ""), ("N", ray, ""), ("To", ray, "")))
    falls = custom(mat, -1100, 400, SUN_CODE, (("P", lies, ""), ("Q", windows, ""), ("Y", level, ""), ("N", expr(mat, unreal.MaterialExpressionVertexNormalWS, -1300, 500), ""), ("To", to, "")))
    pane = custom(mat, -1100, 700, "return Sky + Sun * (Share * saturate(-dot(To.xy, Q) / max(length(Q), 0.001)));",
                  (("Sky", masked(mat, -1300, 900, sky, "rgb"), ""), ("Sun", masked(mat, -1300, 750, light, "rgb"), ""), ("To", to, ""), ("Q", windows, ""),
                   ("Share", scalar(mat, -1300, 1000, "PaneShare", 0.3), "")), 3)
    seen = custom(mat, -700, 100,
                  "float3 wall = float3(1.0, 0.93, 0.80) * (frac(Room.x + 0.01) / 0.9 * Walls * (1.2 - 0.85 * saturate((R.z - 0.08) / 0.6)));\n"
                  "float3 all = lerp(wall, Pane, Open) + Sun * (24.0 * Falls / max(To.z, 0.05) * pow(max(dot(R, To), 0.0001), 260.0));\n"
                  "return all * (0.02 + 0.98 * pow(1.0 - saturate(dot(N, Eye)), 5.0));",
                  (("Room", room, ""), ("Walls", scalar(mat, -900, -100, "Walls", 95.0), ""), ("R", ray, ""), ("Pane", pane, ""), ("Open", opened, ""),
                   ("Sun", masked(mat, -900, 750, light, "rgb"), ""), ("Falls", falls, ""), ("To", to, ""), ("N", normal, ""), ("Eye", eye, "")), 3)
    # the bed: which way its tiles lie is in the digits of UV1 (yr::mesh::kBedTurns)
    lie = custom(mat, -2150, -900, "float a = (floor(Room.x + 0.01) * 10.0 + floor(Room.y + 0.01)) * 0.0157079633; return float2(cos(a), sin(a));", (("Room", room, ""),), 2)
    c, s = masked(mat, -1950, -950, lie, "r"), masked(mat, -1950, -850, lie, "g")
    where = expr(mat, unreal.MaterialExpressionWorldPosition, -2600, -1100)
    east, north = masked(mat, -2400, -1150, where, "r"), masked(mat, -2400, -1050, where, "g")
    across = math2(mat, ADD, -1600, -1150, math2(mat, MUL, -1750, -1200, east, c), math2(mat, MUL, -1750, -1100, north, s))
    along = math2(mat, SUB, -1600, -1000, math2(mat, MUL, -1750, -1000, north, c), math2(mat, MUL, -1750, -900, east, s))
    depth = scalar(mat, -1750, -750, "Depth", 0.34)
    shift = custom(mat, -1600, -800, "float3 r = refract(-Eye, N, 0.752); float2 m = r.xy * (Depth / max(-r.z, 0.3)); return float2(dot(m, Lie), dot(m, float2(-Lie.y, Lie.x)));",
                   (("Eye", eye, ""), ("N", normal, ""), ("Depth", depth, ""), ("Lie", lie, "")), 2)
    place = expr(mat, unreal.MaterialExpressionAppendVector, -1450, -1100)
    link(math2(mat, MUL, -1500, -1200, across, 1.0 / 120.0), "", place, "A")
    link(math2(mat, MUL, -1500, -1000, along, 1.0 / 120.0), "", place, "B")
    tile = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1150, -1000, parameter_name="BedTex", texture=tiles)
    link(math2(mat, ADD, -1300, -1050, place, math2(mat, MUL, -1400, -850, shift, 1.0 / 1.2)), "", tile, "UVs")
    lane = expr(mat, unreal.MaterialExpressionFrac, -1300, -1250)
    link(math2(mat, MUL, -1450, -1300, across, 1.0 / 360.0), "", lane, "")
    gather = custom(mat, -1150, -700, GATHER_CODE, (("Where", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1350, -700, coordinate_index=0), ""),
                                                    ("First", masked(mat, -2150, -400, vcol, "rg"), ""), ("Second", second, ""), ("Time", time, "")))
    body = custom(mat, -700, -500, BED_CODE,
                  (("Tile", tile, "RGB"), ("Lane", lane, ""), ("Shift", shift, ""), ("Depth", depth, ""), ("Room", room, ""),
                   ("Loss", masked(mat, -900, -450, vector(mat, -1100, -450, "Loss", (1.75, 0.36, 0.42, 0)), "rgb"), ""), ("Gather", gather, "")), 3)
    net = moving(mat, -1900, 1300, ripples, lies, 0.6)
    lit = custom(mat, -700, 500, "return Body * Sun * (Falls * 0.3183 * (0.5 + min(3.0, 8.0 * Net)));",
                 (("Body", body, ""), ("Sun", masked(mat, -900, 850, light, "rgb"), ""), ("Falls", falls, ""), ("Net", net, "")), 3)
    MEL.connect_material_property(body, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    mirror = scalar(mat, -700, 300, "Mirror", 1.0)
    MEL.connect_material_property(math2(mat, ADD, -300, 200, math2(mat, MUL, -500, 200, seen, mirror), lit), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(lerp(mat, -300, 400, 0.04, scalar(mat, -500, 400, "Roughness", 0.22), mirror), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, -300, 500, "Specular", 0.25), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_chalk_master(chalk, sun=False):
    """Strokes in the vertex colour and nothing between them. Cut out, not blended: it is lit like what it is drawn on and costs no sorting."""
    MUL, ADD = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd
    mat = new_material("M_YRChalkSun" if sun else "M_YRChalk")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 100, parameter_name="MarkTex", texture=chalk,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -900, -100)
    # little chalk is few grains: whether a pixel has one is decided by a fine even pattern
    grain = custom(mat, -900, 350, "return frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));", ())
    MEL.connect_material_property(math2(mat, ADD, -400, 200, math2(mat, MUL, -600, 100, tex, 1.15, "R"), math2(mat, MUL, -600, 350, grain, 0.45)),
                                  "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(vcol, "", unreal.MaterialProperty.MP_BASE_COLOR)
    if sun:
        sunlight(mat, vcol)
    MEL.connect_material_property(scalar(mat, -400, 450, "Roughness", 0.95), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, -400, 550, "Specular", 0.15), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_pane_master(haze):
    """A window: bright haze, brighter where the sun stands behind it (vertex alpha 1), or a glow of its own colour (alpha 0). A yard's sky too."""
    MUL, ADD = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd
    mat = new_material("M_YRPane")
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, -200, parameter_name="HazeTex", texture=haze)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -1000, 50)
    windows = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 250, coordinate_index=3)
    to, light = sun_params(mat, -1000, 350)
    sky = vector(mat, -1000, 650, "SkyLight", (200.0, 150.0, 108.0, 0))
    facing = custom(mat, -700, 300, "float code = length(Q); return code > 0.5 ? saturate(-dot(To.xy, Q) / code) : 0.0;",
                    (("Q", windows, ""), ("To", masked(mat, -850, 350, to, "rgb"), "")))
    glass = custom(mat, -700, 150, "return length(Q) > 0.5 ? 1.0 : 0.0;", (("Q", windows, ""),))
    day = math2(mat, ADD, -350, 400, math2(mat, MUL, -500, 350, light, math2(mat, MUL, -600, 450, facing, scalar(mat, -750, 500, "PaneShare", 0.3))), sky)
    own = math2(mat, MUL, -350, 150, vcol, scalar(mat, -550, 200, "Luminance", 150.0))
    glow = lerp(mat, -200, 250, own, math2(mat, MUL, -280, 420, day, vcol), vcol, "A")
    seen = expr(mat, unreal.MaterialExpressionLinearInterpolate, -350, -150, const_a=1.0)
    link(tex, "RGB", seen, "B")
    link(glass, "", seen, "Alpha")
    MEL.connect_material_property(math2(mat, MUL, -50, 100, glow, seen), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    # nothing of it is lit but for what it mirrors, as glass does
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, -50, 300, r=0.0), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, -50, 400, r=0.08), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


# Where a floor is wet: water stands in what lies low first, between the stones of asphalt and in the scratches of a slab.
# x: how damp it is, y: how far under water. Line: the water line of the map; Dry: vertex alpha, 0 where the mesh says it stays dry
POOLS_CODE = """
float level = Wet + (Dry - 1.0) * 0.15 + (0.5 - Surf.b) * 0.16 * Use - Line;
return float2(saturate((level + 0.06) * 14.0), saturate(level * 30.0) * Puddles);
"""
WET_SLOPE_CODE = "return normalize(float3(Slope.xy * (1.0 - 0.96 * Pools.y), Slope.z));"
WET_ROUGH_CODE = """
float rough = Rough * (1.0 + (Far - 0.5) * 0.12) * (Tone < 0.999 ? 1.0 - 0.45 * Pools.x : 1.0);
return clamp(lerp(rough, Water, Pools.y), 0.03, 1.0);
"""


def build_concrete_master(white, macro, wet, flat, peels=False):
    """`peels`: paint on plaster, which comes off in flakes where it is damp."""
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    mat = new_material("M_YRPeel" if peels else "M_YRConcrete")
    uv1 = macro_uv(mat, -1500, 200)
    # UV1 counts in 4 m steps (yr::mesh::kMacroRepeat); the puddle map repeats every 25 m
    uvw = macro_uv(mat, -1500, 500, 4.0 / 25.0)
    base = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, -250, parameter_name="BaseTex", texture=white)
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 150, parameter_name="MacroTex", texture=macro, sampler_type=MASKS)
    pud = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1200, 450, parameter_name="WetTex", texture=wet, sampler_type=MASKS)
    link(uv1, "", mac, "UVs")
    link(uvw, "", pud, "UVs")
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -1200, 0)
    feel = Feel(mat, -1200, 1300, flat)
    lies = feel.surf
    pools = custom(mat, -600, 500, POOLS_CODE, (("Wet", pud, "R"), ("Dry", vcol, "A"), ("Surf",) + lies, ("Use", feel.use, ""),
                                                ("Line", scalar(mat, -900, 750, "WaterLine", 0.62), ""), ("Puddles", scalar(mat, -900, 850, "Puddles", 1.0), "")), 2)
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
    painted = coated(mat, -4200, -300, PAINT_COAT, base, paint, (pud, wet), white, flat, feel) if peels else math2(mat, MUL, -450, -100, base, paint, "RGB")
    colour = math2(mat, MUL, -300, -50, painted, mottle)
    tone = scalar(mat, -300, 250, "DampTone", 0.55)
    darker = lerp(mat, -150, 300, 1.0, tone, masked(mat, -300, 400, pools, "r"))
    MEL.connect_material_property(math2(mat, MUL, 100, 0, math2(mat, MUL, 0, 0, colour, darker), feel.hollow(-50, 150)), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(custom(mat, 0, 1300, WET_SLOPE_CODE, (("Slope", feel.slope(-300, 1300), ""), ("Pools", pools, "")), 3), "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(feel.deep[0], feel.deep[1], unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(custom(mat, 0, 550, WET_ROUGH_CODE, (("Rough", feel.rough(-300, 1500, 0.88, mac), ""), ("Far", far, "R"), ("Pools", pools, ""), ("Tone", tone, ""),
                                                                       ("Water", scalar(mat, -150, 750, "WaterRoughness", 0.03), ""))), "", unreal.MaterialProperty.MP_ROUGHNESS)
    # water throws back a fiftieth of what falls straight on it
    MEL.connect_material_property(lerp(mat, 0, 850, scalar(mat, -150, 850, "Specular", 0.28), 0.25, masked(mat, -300, 950, pools, "g")), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_mark_master(marks, concrete, macro, sun=False):
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    mat = new_material("M_YRMarkSun" if sun else "M_YRMark")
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
    if sun:
        sunlight(mat, whole)
    # paint is smoother than the concrete under it
    MEL.connect_material_property(math2(mat, ADD, -100, 400, scalar(mat, -300, 400, "Roughness", 0.6), math2(mat, MUL, -200, 550, math2(mat, SUB, -300, 550, 1.0, left), 0.3)),
                                  "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, -300, 700, "Specular", 0.3), "", unreal.MaterialProperty.MP_SPECULAR)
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
    no_traced_shadow(mat)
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


# What comes through a leaf is greener than what it throws back, and the more the thinner it is (blue of its map)
THROUGH_CODE = "return Base * float3(1.05, 1.18, 0.42) * (0.62 * lerp(0.5, Surf.b, Use));"


def through_leaves(mat, colour, feel):
    try:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        through = custom(mat, 0, 900, THROUGH_CODE, (("Base", colour, ""), ("Surf",) + feel.surf, ("Use", feel.use, "")), 3)
        MEL.connect_material_property(through, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    except Exception as e:
        log("%s: no light comes through its leaves (%s)" % (mat.get_name(), e))


def build_cutout_master(name, picture, macro, flat, grows, sun=False, thin=False):
    """Plants, cut out by the picture's fourth channel. `grows`: moss, which vertex alpha lets come through from its cushions outwards.
    `thin`: leaves, which let some of the light through that falls on their other side."""
    MUL, ADD, SUB = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd, unreal.MaterialExpressionSubtract
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("opacity_mask_clip_value", 0.3333)
    base = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -100, parameter_name="BaseTex", texture=picture)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -900, 150)
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 350, parameter_name="MacroTex", texture=macro,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    link(macro_uv(mat, -1150, 350), "", mac, "UVs")
    drift = math2(mat, ADD, -450, 350, math2(mat, MUL, -600, 350, math2(mat, SUB, -750, 350, mac, 0.5, "R"), scalar(mat, -750, 500, "MacroAmount", 0.4)), 1.0)
    feel = Feel(mat, -900, 700, flat)
    colour = feel.finish(0, 0, math2(mat, MUL, -200, 0, math2(mat, MUL, -450, 0, base, vcol, "RGB"), drift), mac, 0.9, 0.2)
    if thin:
        through_leaves(mat, colour, feel)
    if sun:
        sunlight(mat, colour)
    if grows:
        MEL.connect_material_property(math2(mat, ADD, -200, 200, math2(mat, MUL, -450, 200, base, 0.5, "A"), math2(mat, SUB, -450, 250, vcol, 0.5, "A")),
                                      "", unreal.MaterialProperty.MP_OPACITY_MASK)
    else:
        MEL.connect_material_property(base, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_lit_master(picture, macro, flat):
    """A picture that may be lit from behind: vertex alpha times Luminance, on top of the light that falls on it."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRLit")
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -800, -100, parameter_name="BaseTex", texture=picture)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -800, 150)
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -800, 600, parameter_name="MacroTex", texture=macro,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    link(macro_uv(mat, -1050, 600), "", mac, "UVs")
    colour = Feel(mat, -800, 900, flat).finish(0, 700, math2(mat, MUL, -450, 0, tex, vcol, "RGB"), mac, 0.2, 0.5)
    lit = math2(mat, MUL, -450, 250, scalar(mat, -650, 300, "Luminance", 200.0), vcol, "", "A")
    glow = expr(mat, unreal.MaterialExpressionVectorParameter, -450, 450, parameter_name="Glow", default_value=unreal.LinearColor(1, 1, 1, 1))
    MEL.connect_material_property(math2(mat, MUL, -50, 150, math2(mat, MUL, -200, 150, colour, lit), glow), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


# How brightly the mist glows: yr::drift::Glow and MistColour (C++). High: how high up in it the eye is, m (set at runtime);
# V: from the pixel to the eye. What stands in the mist is lost in one tone of it; the mist itself is paler above and on one side.
MIST_CODE = """
float level = 0.86 + 0.34 * clamp((High - V.z * 20.0) / 60.0, -1.0, 1.0);
return Base * level;
"""
SKY_CODE = """
float level = 0.86 + 0.34 * clamp(High / 60.0, -1.0, 1.0);
return Base * level * (1.0 - dot(V, float3(0.13, -0.09, 0.34)));
"""


def mist_colour(mat, x, y, code):
    return custom(mat, x + 350, y, code, (("Base", masked(mat, x + 200, y, vector(mat, x, y, "MistColour", (13.16, 18.236, 21.808, 1)), "rgb"), ""),
                                          ("High", scalar(mat, x, y + 200, "EyeHigh", 0.0), ""), ("V", expr(mat, unreal.MaterialExpressionCameraVectorWS, x, y + 320), "")), 3)


# Relief on what no lamp lights. Its frame is worked out from the pixels beside this one: P the place, T the picture's coordinates.
# (The mesh's tangent is taken: it says where the light comes from.) For a traced ray there are none beside it, and no relief.
STANDS_CODE = """
float3 a = cross(Py, N), b = cross(N, Px);
float3 u = a * Tx.x + b * Ty.x, v = a * Tx.y + b * Ty.y;
float turn = dot(Px, a), lu = dot(u, u), lv = dot(v, v);
if (abs(turn) < 1e-12 || lu < 1e-20 || lv < 1e-20) return N;
u *= (turn < 0.0 ? -1.0 : 1.0) / sqrt(lu);
v *= (turn < 0.0 ? -1.0 : 1.0) / sqrt(lv);
return normalize(N * max(Slope.z, 0.05) + (u * Slope.x + v * Slope.y) * (Relief * Use));
"""
# More light on what leans towards where it comes from, less on what leans away: Way is how strongly, times yr::mesh::kWayMost
LEANS_CODE = "return clamp(1.0 + 3.0 * dot(Way, W - N), 0.35, 1.9);"
# What a surface throws straight on of the light that comes from lamps (Share of it all), against that light: from Way one knows
# about where they are. What is smooth shows an image of the lamp instead, which is left to traced reflections: "Sheen" 0 there.
SHEEN_CODE = """
float3 l = normalize(Way * (3.0 / max(Share, 0.2)) + N), h = normalize(l + Eye);
float nl = saturate(dot(W, l)), nv = max(abs(dot(W, Eye)), 0.02), nh = saturate(dot(W, h)), vh = saturate(dot(Eye, h));
float a = max(Rough * Rough, 0.09), a2 = a * a, d = (nh * a2 - nh) * nh + 1.0;
float v = 0.5 / max(0.0001, nl * (nv * (1.0 - a) + a) + nv * (nl * (1.0 - a) + a));
float f = lerp(0.08 * Much, saturate(4.0 * Much), pow(1.0 - vh, 5.0));
return min(a2 / (d * d) * v * f * nl / max(dot(N, l), 0.05), 8.0) * Share;
"""
# A clear pane, both faces of it: how much it mirrors grows the more one looks along it. x to z: what it adds itself, the grease on it
# in the light of the room, and where nothing is traced as much as a room of that light would show; w: how much it hides
GLASS_CODE = """
float clear = 1.0 - saturate(Thick), film = Film * (0.4 + 1.2 * Macro);
float f = 0.08 + 0.92 * pow(1.0 - saturate(abs(dot(N, Eye))), 5.0);
return float4(Light * ((film * 0.5 + f * Mirror * 0.3) * clear), (1.0 - (1.0 - f) * (1.0 - film) * 0.95) * clear);
"""
# The panes of a car, under dust: how much of it lies there comes with the mesh, how it lies from the picture. Where it lies one sees it in the
# light there is (what comes with the mesh here; the engine's lamps light it themselves), the rest is a pane as above
LIES_CODE = "return saturate(Share * (1.0 + 2.5 * (Dust - 0.80)));"
DUSTY_CODE = """
float clear = 1.0 - saturate(Thick), f = 0.08 + 0.92 * pow(1.0 - saturate(abs(dot(N, Eye))), 5.0);
return float4(Light * ((Tone * Lies + (1.0 - Lies) * f * Mirror * 0.3) * clear), (1.0 - (1.0 - f) * (1.0 - Lies) * 0.97) * clear);
"""


def nearby(mat, x, y, node):
    """How `node` changes to the next pixel across and down; nothing for a traced ray."""
    out = []
    for k, cls in enumerate((unreal.MaterialExpressionDDX, unreal.MaterialExpressionDDY)):
        e = expr(mat, cls, x, y + 120 * k)
        link(node, "", e, "")
        out.append(e)
    return out


def own_surface(mat, x, y, flat, macro, body, light, thick, rough, share, feel=None):
    """For a surface whose light comes with the mesh: relief in that light, the sheen of its lamps, and what stands round it mirrored
    where light is real. `body`: its colour; `thick`: how much of it the air hides; `share`: how much of the light comes straight from
    lamps. Returns the light it sends out."""
    MUL = unreal.MaterialExpressionMultiply
    mat.set_editor_property("tangent_space_normal", False)
    feel = feel or Feel(mat, x, y, flat)
    stands = expr(mat, unreal.MaterialExpressionVertexNormalWS, x, y + 900)
    place = expr(mat, unreal.MaterialExpressionWorldPosition, x, y + 1000)
    try:
        place.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    except Exception as e:
        log("the relief of the later levels is worked out from whole positions (%s)" % e)
    px, py = nearby(mat, x + 200, y + 1000, place)
    tx, ty = nearby(mat, x + 200, y + 1300, expr(mat, unreal.MaterialExpressionTextureCoordinate, x, y + 1300, coordinate_index=0))
    leans = custom(mat, x + 450, y + 900, STANDS_CODE, (("N", stands, ""), ("Px", px, ""), ("Py", py, ""), ("Tx", tx, ""), ("Ty", ty, ""), ("Slope",) + feel.normal,
                                                        ("Use", feel.stands_out, ""), ("Relief", scalar(mat, x, y + 1500, "Relief", 1.0), "")), 3)
    way = expr(mat, unreal.MaterialExpressionVertexTangentWS, x + 200, y + 1600)
    more = custom(mat, x + 700, y + 900, LEANS_CODE, (("Way", way, ""), ("W", leans, ""), ("N", stands, "")))
    MEL.connect_material_property(expr(mat, unreal.MaterialExpressionConstant, x + 900, y, r=0.0), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(leans, "", unreal.MaterialProperty.MP_NORMAL)
    smooth = feel.rough(x + 700, y + 300, rough, macro)
    MEL.connect_material_property(smooth, "", unreal.MaterialProperty.MP_ROUGHNESS)
    much = scalar(mat, x + 450, y + 500, "Specular", 0.35)
    # what the air hides shines no more
    MEL.connect_material_property(custom(mat, x + 700, y + 500, "return Much * (1.0 - saturate(Thick));", (("Much", much, ""), ("Thick", thick, ""))),
                                  "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.connect_material_property(feel.deep[0], feel.deep[1], unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    sheen = custom(mat, x + 900, y + 1100, SHEEN_CODE, (("Way", way, ""), ("N", stands, ""), ("W", leans, ""), ("Eye", expr(mat, unreal.MaterialExpressionCameraVectorWS, x + 700, y + 1250), ""),
                                                        ("Rough", smooth, ""), ("Much", much, ""), ("Share", share, "")))
    both = math2(mat, unreal.MaterialExpressionAdd, x + 1000, y + 700, body, sheen)
    return math2(mat, MUL, x + 1200, y + 700, math2(mat, MUL, x + 1100, y + 700, both, light), math2(mat, MUL, x + 1100, y + 800, more, feel.hollow(x + 500, y + 750)))


OWN_CODE = """
float3 c = Base * Tint.rgb * lerp(V.rgb, V.rrr, Lens) * (1.0 + (Macro - 0.5) * 2.0 * Much);
float damp = saturate((Wet + (Fine - 1.0) * 0.15 - 0.56) * 14.0) * Damp;
return c * (1.0 - 0.45 * damp);
"""


def build_drift_master(white, macro, flat, cutout=None):
    """Level 0.5. All of its light is worked out before one gets there and comes with the mesh, so that the thousands of lamps cost nothing."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRDriftPaper" if cutout else "M_YRDrift")
    if cutout:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("opacity_mask_clip_value", 0.3333)
        mat.set_editor_property("two_sided", True)
    tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, -200, parameter_name="BaseTex", texture=cutout or white)
    red_green = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 0, coordinate_index=2)
    blue = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 120, coordinate_index=3)
    light = custom(mat, -900, 50, "return float3(A.x, A.y, B.x);", (("A", red_green, ""), ("B", blue, "")), 3)
    # how much mist there is before it: none over the first MistClear metres
    way = expr(mat, unreal.MaterialExpressionDistance, -1100, 350)
    link(expr(mat, unreal.MaterialExpressionWorldPosition, -1300, 300), "", way, "A")
    link(expr(mat, unreal.MaterialExpressionCameraPositionWS, -1300, 420), "", way, "B")
    thick = custom(mat, -750, 450, "return (1.0 - exp(-Per * max(0.0, Way * 0.01 - Clear))) * B.y;",
                   (("Per", scalar(mat, -1000, 700, "MistPerM", MIST_PER_M), ""), ("Way", way, ""), ("Clear", scalar(mat, -1000, 560, "MistClear", 0.0), ""), ("B", blue, "")))
    mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 1300, parameter_name="MacroTex", texture=macro, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    link(macro_uv(mat, -1150, 1300), "", mac, "UVs")
    seen = own_surface(mat, -1200, 1700, flat, mac, masked(mat, -700, -150, tex, "rgb", "RGB"), light, thick, 0.85, math2(mat, MUL, -1100, 1600, scalar(mat, -1300, 1600, "Sheen", 1.0), 0.6))
    out = lerp(mat, -200, 0, seen, mist_colour(mat, -1200, 900, MIST_CODE), thick)
    MEL.connect_material_property(seldom(mat, 0, 0, out, scalar(mat, -200, 250, "Mirrored", 1.0)), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if cutout:
        MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


# The mist, or out of doors the sky, along a direction D away from the eye. The same sum as yr::stage::MistAlong (C++).
AIR_CODE = """
float up = pow(saturate(D.z), 0.7), to = pow(saturate(dot(D, SunWay)), 10.0);
return Mist + ((Over - Mist) * up + Glare * to) * Outside;
"""

# Mud: Bump is how it slopes and how high it stands; water stands where vertex alpha says so, first in what lies low.
MUD_CODE = """
float2 s = lerp((Bump.rg - 0.5) * 2.0, -Slope.xy / max(Slope.z, 0.2), Use);
float high = lerp(Bump.b, Surf.b * 0.776 - 0.023, Use), deep = (SurfX.b * Side.x + SurfY.b * Side.y) / max(Side.z, 0.001);
float stands = saturate((Fine + (Wet - 0.5) * 0.55 - (high - 0.42) * 0.55 - 0.60) * 7.0);
float runs = saturate((Fine + (Wet - 0.5) * 0.35 - (deep - 0.70) * 1.6 - 0.62) * 4.0);
float2 a = -SlopeX.xy / max(SlopeX.z, 0.2), b = -SlopeY.xy / max(SlopeY.z, 0.2);
float3 leans = float3(b.x * Side.y, a.x * Side.x, -a.y * Side.x - b.y * Side.y) * (1.0 - 0.6 * runs);
return float4(float3(s * (0.75 * (1.0 - stands * 0.96) * (1.0 - Side.z)), 0.0) + leans, lerp(stands, runs, Side.z));
"""
# Where the ground falls away, a picture laid on it from above would be drawn out: there another is laid on from two sides.
# x, y: how much of it from each of them; z: how much of it in all
SIDE_CODE = """
float2 k = N.xy * N.xy;
k *= k;
return float3(k / max(k.x + k.y, 0.000001), 1.0) * (smoothstep(0.22, 0.55, 1.0 - N.z) * Use);
"""
SIDES_CODE = "return Top * (1.0 - Side.z) + AtX * Side.x + AtY * Side.y;"
MUD_LOOK_CODE = """
float sunny = max(0.3, 1.0 + 0.62 * (dot(W, SunWay) - dot(N, SunWay))), hollow = 1.0 - (1.0 - Low.r) * 0.6 * Use;
return Base * V.rgb * (1.0 + (Macro - 0.5) * 2.0 * Much) * (hollow * (1.0 - 0.40 * min(1.0, max(Fine * 0.8, Film)))) * sunny;
"""
# What it mirrors: a sheen where it is wet, the sky itself where water stands. A bank has the ground before it rather than the sky
SHINE_CODE = """
float open = saturate(Light.y / max(1.0, (Over.y + Mist.y) * 0.5));
float f = 0.02 + 0.98 * pow(1.0 - saturate(dot(W, Eye)), 5.0);
float much = f * (0.30 * min(1.0, Fine + 0.25) * (1.0 - Film) * Smooth + Film);
float above = 1.0 - Side.z * (1.0 - smoothstep(-0.10, 0.50, reflect(-Eye, W).z));
return Body * Light * (1.0 - much) + Sky * ((0.35 + 0.65 * open) * much * above);
"""
WAVE_CODE = "return normalize(float3(-((A - 0.5) * 2.0 + (B - 0.5) * 1.3) * 0.16, 1.0));"


def build_own_master(white, macro, wet, flat, cutout=None, bump=None, sea=False, coat=None):
    """Levels 8 to 12. No lamp lights them either, for the same reason; over it, what makes a surface look worn: tones that drift, and damp.
    With `bump` it is mud, or with `sea` open water: both mirror the sky, which is worked out, not traced. `coat`: its two layers."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YROwnSea" if sea else "M_YROwnMud" if bump else "M_YROwnCut" if cutout else "M_YROwnPainted" if coat is RUST_COAT else "M_YROwnPeel" if coat else "M_YROwn")
    feel = None
    if bump:
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    if cutout:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("opacity_mask_clip_value", 0.3333)
        mat.set_editor_property("two_sided", True)
    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -1500, 0)
    masks = {"sampler_type": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}
    # the air: its colour, and out of doors the sky's
    over = vector(mat, -1900, 1300, "MistOver", (0, 0, 0, 0))
    air = [("Mist", vector(mat, -1900, 1100, "MistColour", (0.30, 0.33, 0.30, 1)), ""), ("Over", over, ""), ("Glare", vector(mat, -1900, 1500, "Glare", (0, 0, 0, 0)), ""),
           ("SunWay", vector(mat, -1900, 1700, "SunWay", (0, 0, 1, 0)), ""), ("Outside", over, "A")]
    eye = expr(mat, unreal.MaterialExpressionCameraVectorWS, -1900, 1900)
    ahead = custom(mat, -1650, 1900, "return -Eye;", (("Eye", eye, ""),), 3)
    every = scalar(mat, -1000, 1300, "Light", 1.0)
    light = custom(mat, -1000, 300, "return float3(A.x, A.y, B.x) * Here;", (
        ("A", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 300, coordinate_index=2), ""), ("B", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 400, coordinate_index=3), ""),
        ("Here", vector(mat, -1300, 1150, "Here", (1, 1, 1, 1)), "")), 3)
    if sea:
        where = masked(mat, -2500, -300, expr(mat, unreal.MaterialExpressionWorldPosition, -2700, -300), "rg")
        time = expr(mat, unreal.MaterialExpressionTime, -2700, 0)
        waves = []
        for k, (long, drift) in enumerate(((500.0, "float2(0.021, 0.013)"), (230.0, "float2(-0.030, 0.024)"))):
            at = expr(mat, unreal.MaterialExpressionAdd, -2100, -300 + 250 * k)
            link(math2(mat, MUL, -2300, -300 + 250 * k, where, 1.0 / long), "", at, "A")
            link(custom(mat, -2300, -200 + 250 * k, "return frac(T * %s);" % drift, (("T", time, ""),), 2), "", at, "B")
            t = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1900, -300 + 250 * k, parameter_name="BumpTex", texture=bump, **masks)
            link(at, "", t, "UVs")
            waves.append(masked(mat, -1700, -300 + 250 * k, t, "rg", "RGB"))
        way_up = custom(mat, -1500, -300, WAVE_CODE, (("A", waves[0], ""), ("B", waves[1], "")), 3)
        body = masked(mat, -1300, -100, vector(mat, -1500, -100, "Tint", (0.030, 0.036, 0.032, 1)), "rgb")
        film, fine = scalar(mat, -1300, 100, "Film", 1.0), (vcol, "A")
        smooth, side = expr(mat, unreal.MaterialExpressionConstant, -1300, 200, r=1.0), expr(mat, unreal.MaterialExpressionConstant3Vector, -1300, 250, constant=unreal.LinearColor(0, 0, 0, 0))
    else:
        tex = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1500, -300, parameter_name="BaseTex", texture=cutout or white)
        mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1500, 200, parameter_name="MacroTex", texture=macro, **masks)
        link(macro_uv(mat, -1750, 200), "", mac, "UVs")
        damp = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1500, 450, parameter_name="WetTex", texture=wet, **masks)
        link(macro_uv(mat, -1750, 450, 8.0 / 25.0 if bump else 4.0 / 25.0), "", damp, "UVs")
        much = scalar(mat, -1300, 850, "MacroAmount", 0.08)
        if bump:
            pebbly = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1500, -550, parameter_name="BumpTex", texture=bump, **masks)
            stands = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, -750)
            feel = Feel(mat, -2300, -1700, flat)
            side = custom(mat, -1700, -900, SIDE_CODE, (("N", stands, ""), ("Use", feel.use, "")), 3)
            where, bank = expr(mat, unreal.MaterialExpressionWorldPosition, -3100, -2600), []
            for k, plane in enumerate(("gb", "rb")): # seen along x, then along y; it repeats every 2.5 m and hangs down
                at = math2(mat, MUL, -2700, -2600 + 900 * k, masked(mat, -2900, -2600 + 900 * k, where, plane), expr(mat, unreal.MaterialExpressionConstant2Vector, -2900, -2450 + 900 * k, r=0.004, g=-0.004))
                look = [expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -2400, -2600 + 900 * k + 280 * i, parameter_name=what, texture=blank, **kind) for i, (what, blank, kind) in enumerate((
                    ("BankTex", white, {}), ("BankNormal", flat[0], {"sampler_type": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}), ("BankSurf", flat[1], masks)))]
                for t in look:
                    link(at, "", t, "UVs")
                bank.append(look)
            shown, low = (custom(mat, -1250, -1300 + 200 * i, SIDES_CODE, (("Top",) + top, ("AtX", bank[0][2 * i], "RGB"), ("AtY", bank[1][2 * i], "RGB"), ("Side", side, "")), 3) for i, top in enumerate(((tex, "RGB"), feel.surf)))
            slope = custom(mat, -1250, -550, MUD_CODE, (
                ("Bump", pebbly, "RGB"), ("Slope",) + feel.normal, ("Surf",) + feel.surf, ("Use", feel.use, ""), ("Fine", vcol, "A"), ("Wet", damp, "R"), ("Side", side, ""),
                ("SlopeX", bank[0][1], "RGB"), ("SurfX", bank[0][2], "RGB"), ("SlopeY", bank[1][1], "RGB"), ("SurfY", bank[1][2], "RGB")), 4)
            film, fine = masked(mat, -1050, -500, slope, "a"), (vcol, "A")
            way_up = custom(mat, -1050, -650, "return normalize(N - S.xyz);", (("N", stands, ""), ("S", slope, "")), 3)
            body = custom(mat, -850, -300, MUD_LOOK_CODE, (("Base", shown, ""), ("V", vcol, ""), ("Fine", vcol, "A"), ("Macro", mac, "R"), ("Much", much, ""), ("Film", film, ""),
                                                           ("Low", low, ""), ("Use", feel.use, ""), ("W", way_up, ""), ("N", stands, ""), air[3]), 3)
            smooth = custom(mat, -850, -500, "return lerp(1.0, min(1.5, 1.6 - Low.g), Use);", (("Low", low, ""), ("Use", feel.use, "")))
        else:
            # a lamp's glass is as bright as vertex red says (Lens 1), everything else has the vertex's colour
            shows, colour = (tex, "RGB"), (vcol, "")
            if coat:
                feel = Feel(mat, -1500, 2300, flat)
                shows = (coated(mat, -5000, -300, coat, tex, vcol, (damp, wet), white, flat, feel), "")
                colour = (expr(mat, unreal.MaterialExpressionConstant3Vector, -1300, -300, constant=unreal.LinearColor(1, 1, 1, 1)), "")
            body = custom(mat, -1000, -100, OWN_CODE, (
                ("Base",) + shows, ("V",) + colour, ("Fine", vcol, "A"), ("Macro", mac, "R"), ("Wet", damp, "R"), ("Tint", vector(mat, -1300, 650, "Tint", (1, 1, 1, 1)), ""),
                ("Much", much, ""), ("Damp", scalar(mat, -1300, 950, "DampAmount", 0.0), ""), ("Lens", scalar(mat, -1300, 1050, "Lens", 0.0), "")), 3)
    way = expr(mat, unreal.MaterialExpressionDistance, -1000, 700)
    link(expr(mat, unreal.MaterialExpressionWorldPosition, -1200, 1500), "", way, "A")
    link(expr(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 1600), "", way, "B")
    thick = custom(mat, -750, 700, "return 1.0 - exp(-Per * max(0.0, Way * 0.01 - Clear));",
                   (("Per", scalar(mat, -1000, 850, "MistPerM", 0.024), ""), ("Way", way, ""), ("Clear", scalar(mat, -1000, 950, "MistClear", 7.0), "")))
    if bump:
        back = custom(mat, -850, -700, "float3 r = reflect(-Eye, W); return normalize(float3(r.xy, abs(r.z)));", (("Eye", eye, ""), ("W", way_up, "")), 3)
        sky = custom(mat, -650, -700, AIR_CODE, [("D", back, "")] + air, 3)
        seen = custom(mat, -450, -300, SHINE_CODE, (("Body", body, ""), ("Light", light, ""), ("Sky", sky, ""), ("W", way_up, ""), ("Eye", eye, ""), ("Film", film, ""), ("Fine",) + fine,
                                                    ("Smooth", smooth, ""), ("Side", side, ""), air[0], air[1]), 3)
    else:
        share = math2(mat, MUL, -1000, 2200, masked(mat, -1200, 2200, expr(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 2200, coordinate_index=3), "g"), scalar(mat, -1200, 2350, "Sheen", 1.0))
        seen = own_surface(mat, -1500, 2300, flat, mac, body, light, thick, 0.85, share, feel)
    mist = custom(mat, -750, 1000, AIR_CODE, [("D", ahead, "")] + air, 3)
    out = math2(mat, MUL, -50, 0, lerp(mat, -200, 0, seen, mist, thick), every)
    if not bump: # a lamp is far brighter than its glass may look here: where it is mirrored, that shows
        out = seldom(mat, 150, 0, out, scalar(mat, -50, 250, "Mirrored", 1.0))
    MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if cutout:
        MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_own_glass_master(macro, dust=None):
    """Clear panes of the levels whose light comes with the mesh. No picture on them; what they mirror is the engine's: traced, or found on the screen.
    `dust`: those of cars, in any level, and what lies on them."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YRDustyGlass" if dust else "M_YROwnGlass")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    for name, value in (("translucency_lighting_mode", lambda: unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING), ("screen_space_reflections", lambda: True)):
        try:
            mat.set_editor_property(name, value())
        except Exception as e:
            log("glass keeps the engine's default for %s (%s)" % (name, e))
    no_traced_shadow(mat)
    if not dust:
        mac = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 200, parameter_name="MacroTex", texture=macro, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        link(macro_uv(mat, -1250, 200, 3.0), "", mac, "UVs")
    light = custom(mat, -1000, 0, "return float3(A.x, A.y, B.x) * Here * Every;", (
        ("A", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, -100, coordinate_index=2), ""), ("B", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 0, coordinate_index=3), ""),
        ("Here", vector(mat, -1300, 400, "Here", (1, 1, 1, 1)), ""), ("Every", scalar(mat, -1300, 600, "Light", 1.0), "")), 3)
    way = expr(mat, unreal.MaterialExpressionDistance, -1000, 700)
    link(expr(mat, unreal.MaterialExpressionWorldPosition, -1200, 700), "", way, "A")
    link(expr(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 800), "", way, "B")
    thick = custom(mat, -750, 700, "return 1.0 - exp(-Per * max(0.0, Way * 0.01 - Clear));",
                   (("Per", scalar(mat, -1000, 850, "MistPerM", 0.024), ""), ("Way", way, ""), ("Clear", scalar(mat, -1000, 950, "MistClear", 7.0), "")))
    faces = [("N", expr(mat, unreal.MaterialExpressionVertexNormalWS, -700, -200), ""), ("Eye", expr(mat, unreal.MaterialExpressionCameraVectorWS, -700, -100), ""), ("Light", light, "")]
    mirror = ("Mirror", scalar(mat, -700, 450, "Mirror", 1.0), "")
    if dust:
        tone = expr(mat, unreal.MaterialExpressionVertexColor, -1000, 250)
        lies = custom(mat, -700, 250, LIES_CODE, (("Share", tone, "A"), ("Dust", expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 400, parameter_name="BaseTex", texture=dust), "R")))
        colour = masked(mat, -850, 150, tone, "rgb")
        seen = custom(mat, -450, 100, DUSTY_CODE, faces + [("Tone", colour, ""), ("Lies", lies, ""), mirror, ("Thick", thick, "")], 4)
        body = math2(mat, MUL, -150, 300, math2(mat, MUL, -300, 300, colour, lies), scalar(mat, -450, 400, "Lit", 1.0)) # what is laid over a thing counts for as much as it covers of it
        rough = custom(mat, -150, 400, "return 0.04 + 0.30 * Lies;", (("Lies", lies, ""),))
        shine = custom(mat, -150, 500, "return (1.0 - saturate(Thick)) * (1.0 - 0.85 * Lies);", (("Thick", thick, ""), ("Lies", lies, "")))
    else:
        seen = custom(mat, -450, 100, GLASS_CODE, faces + [("Macro", mac, "R"), ("Film", scalar(mat, -700, 350, "Film", 0.02), ""), mirror, ("Thick", thick, "")], 4)
        body = expr(mat, unreal.MaterialExpressionConstant, -150, 300, r=0.0)
        rough = scalar(mat, -150, 400, "Roughness", 0.04)
        # one face of glass mirrors 4 % of what comes straight at it, a pane has two
        shine = custom(mat, -150, 500, "return 1.0 - saturate(Thick);", (("Thick", thick, ""),))
    MEL.connect_material_property(masked(mat, -150, 0, seen, "rgb"), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(masked(mat, -150, 150, seen, "a"), "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(body, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(shine, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


# A looking-glass. Sound: how good its silver still is, from the mesh: it goes from the edges first, in spots. Silver 1: the engine finds
# what stands before it (UYRMaterialLibrary); 0: it cannot, and the glass has gone blind. The fourth number is how much of a mirror it is
MIRROR_CODE = """
float holds = smoothstep(0.16, 0.34, Sound * 0.95 + (Spots - 0.5) * 1.3);
float3 blind = float3(0.36, 0.39, 0.38) * (0.80 + 0.40 * Film);
return float4(lerp(float3(0.045, 0.040, 0.034), lerp(blind, float3(0.82, 0.84, 0.81), Silver), holds), holds * Silver * (1.0 - 0.12 * saturate((Film - 0.40) * 3.0)));
"""


def build_mirror_master(macro, own=False):
    """`own`: for the levels whose light comes with the mesh."""
    MUL = unreal.MaterialExpressionMultiply
    mat = new_material("M_YROwnMirror" if own else "M_YRMirror")
    spots, film = (expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 200 * k, parameter_name="MacroTex", texture=macro, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS) for k in range(2))
    link(macro_uv(mat, -1250, 0, 10.0), "", spots, "UVs")
    link(macro_uv(mat, -1250, 200, 2.0), "", film, "UVs")
    silver = scalar(mat, -1000, 450, "Silver", 1.0)
    look = custom(mat, -700, 0, MIRROR_CODE, (("Sound", expr(mat, unreal.MaterialExpressionVertexColor, -1000, -200), "A"), ("Spots", spots, "R"), ("Film", film, "R"), ("Silver", silver, "")), 4)
    colour, mirrors = masked(mat, -450, 0, look, "rgb"), masked(mat, -450, 150, look, "a")
    MEL.connect_material_property(custom(mat, -450, 450, "return lerp(0.34, 0.03, Silver);", (("Silver", silver, ""),)), "", unreal.MaterialProperty.MP_ROUGHNESS)
    if own:
        light = custom(mat, -1000, 800, "return float3(A.x, A.y, B.x) * Here;", (
            ("A", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 700, coordinate_index=2), ""), ("B", expr(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 800, coordinate_index=3), ""),
            ("Here", vector(mat, -1300, 900, "Here", (1, 1, 1, 1)), "")), 3)
        way = expr(mat, unreal.MaterialExpressionDistance, -1000, 1200)
        link(expr(mat, unreal.MaterialExpressionWorldPosition, -1200, 1200), "", way, "A")
        link(expr(mat, unreal.MaterialExpressionCameraPositionWS, -1200, 1300), "", way, "B")
        clear = custom(mat, -750, 1200, "return exp(-Per * max(0.0, Way * 0.01 - Clear));",
                       (("Per", scalar(mat, -1000, 1350, "MistPerM", 0.024), ""), ("Way", way, ""), ("Clear", scalar(mat, -1000, 1450, "MistClear", 7.0), "")))
        seen = custom(mat, -200, 700, "return (Colour * (1.0 - Mirrors) * Light * Clear + Mist.rgb * (1.0 - Clear)) * Every;", (
            ("Colour", colour, ""), ("Mirrors", mirrors, ""), ("Light", light, ""), ("Clear", clear, ""), ("Mist", vector(mat, -450, 1000, "MistColour", (0.30, 0.33, 0.30, 1)), ""),
            ("Every", scalar(mat, -450, 1200, "Light", 1.0), "")), 3)
        MEL.connect_material_property(seen, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        # all that is left for the engine is what it mirrors
        colour = math2(mat, MUL, -200, 0, colour, math2(mat, MUL, -300, 150, mirrors, clear))
        mirrors = expr(mat, unreal.MaterialExpressionConstant, -200, 150, r=1.0)
    MEL.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(mirrors, "", unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_mist_master():
    mat = new_material("M_YRMist")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    MEL.connect_material_property(mist_colour(mat, -900, 0, SKY_CODE), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


NUMBERS = {}  # what the instances made so far were given


def instance(name, parent, textures=None, scalars=None, vectors=None):
    NUMBERS[name] = scalars or {}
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


def run(most=4096):
    """`most`: how many texels a side the pictures of surfaces two metres and more across may have; smaller ones get 2048 at most."""
    tex = import_textures(draw_surfaces(most))
    import_sounds()
    white = EAL.load_asset(WHITE)
    dapple, flat = tex["T_YRMacro"], (tex["T_YRFlat_N"], tex["T_YRFlat_S"])

    def dressed(name, parent, base, scalars=None, vectors=None, more=None):
        """An instance with the picture `base` and all that goes with it. `more`: other pictures."""
        sheets, numbers = dict({"BaseTex": tex[base]}, **(more or {})), dict(scalars or {})
        if base + "_N" in tex:
            sheets.update({"NormalTex": tex[base + "_N"], "SurfTex": tex[base + "_S"]})
            numbers["UseMaps"] = 1.0
        return instance(name, parent, sheets, numbers, vectors)

    def below(base):
        """What comes to light under a coat."""
        return {"UnderTex": tex[base], "UnderNormal": tex.get(base + "_N", flat[0]), "UnderSurf": tex.get(base + "_S", flat[1])}

    def as_lit(name, numbers):
        """The same surface without lamps is as smooth as with them."""
        known = NUMBERS["MI_YR" + name]
        rough = known.get("Roughness", 0.88)
        return dict({"Sheen": 1.0 if rough >= 0.4 else 0.0}, **dict(numbers, Roughness=rough, Specular=known.get("Specular", 0.28)))

    surface = build_surface_master(white, dapple, flat)
    lens = build_lens_master(tex["T_YRLens"])
    # names: MI_YR + yr::mesh::SurfaceName()
    dressed("MI_YRWallpaper", surface, "T_YRWallpaper", {"Roughness": 0.82, "Specular": 0.35, "MacroAmount": 0.07})
    instance("MI_YRBaseboard", surface, {"BaseTex": white}, {"Roughness": 0.55, "Specular": 0.4, "MacroAmount": 0.05}, {"Tint": (0.50, 0.44, 0.32, 1)})
    dressed("MI_YRCarpet", surface, "T_YRCarpet", {"Roughness": 0.97, "Specular": 0.2, "MacroAmount": 0.14})
    dressed("MI_YRCeilingTile", surface, "T_YRCeilingTile", {"Roughness": 0.95, "Specular": 0.3, "MacroAmount": 0.06})
    instance("MI_YRCeilingGrid", surface, {"BaseTex": white}, {"Roughness": 0.45, "Specular": 0.45, "MacroAmount": 0.04}, {"Tint": (0.70, 0.67, 0.58, 1)})
    instance("MI_YRHoleDark", surface, {"BaseTex": white}, {"Roughness": 1.0, "Specular": 0.1, "MacroAmount": 0.0}, {"Tint": (0.012, 0.010, 0.008, 1)})
    instance("MI_YRTrofferHousing", surface, {"BaseTex": white}, {"Roughness": 0.42, "Specular": 0.5, "MacroAmount": 0.03}, {"Tint": (0.74, 0.72, 0.66, 1)})
    instance("MI_YRTrofferLens", lens, {"LensTex": tex["T_YRLens"]}, {"Luminance": 1200.0})
    # Level 1
    concrete = build_concrete_master(white, dapple, tex["T_YRWet"], flat)
    mark = build_mark_master(tex["T_YRColumnMarks"], tex["T_YRConcreteWall"], dapple)
    dressed("MI_YRConcreteFloor", concrete, "T_YRConcreteFloor")
    dressed("MI_YRRoadPaint", concrete, "T_YRRoadPaint")
    # overhead a wet patch is only a stain
    dressed("MI_YRConcreteCeiling", concrete, "T_YRConcreteCeiling",
             {"MacroAmount": 0.22, "Broad": 0.30, "PaintLine": -10.0, "WaterLine": 0.64, "DampTone": 0.62, "Puddles": 0.0, "Roughness": 0.92})
    # walls and columns stay dry
    for name in ("ConcreteWall", "BlockWall"):
        dressed("MI_YR" + name, concrete, "T_YR" + name,
                 {"MacroAmount": 0.20, "Broad": 0.24, "PaintLine": 0.395, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.9, "Specular": 0.3})
    instance("MI_YRStain", build_stain_master(tex["T_YRStains"]))
    instance("MI_YRColumnMark", mark)
    dressed("MI_YRMetal", build_surface_master(white, dapple, flat, rust=tex["T_YRWet"]), "T_YRMetal", {"Roughness": 0.5, "Specular": 0.45, "MacroAmount": 0.12}, None, below("T_YRRustMetal"))
    dressed("MI_YRTimber", surface, "T_YRTimber", {"Roughness": 0.85, "Specular": 0.3, "MacroAmount": 0.10})
    instance("MI_YRTubeLens", lens, {"LensTex": white}, {"Luminance": 1300.0}, {"Tint": (0.93, 1.0, 0.95, 1)})
    # the cars, under years of dust
    dressed("MI_YRCarPaint", surface, "T_YRCarDust", {"Roughness": 0.38, "Specular": 0.45, "MacroAmount": 0.05}, {"Tint": (1.2, 1.2, 1.2, 1)})
    dusty = build_own_glass_master(dapple, tex["T_YRCarDust"])
    for name, lit in (("MI_YRCarGlass", 1.0), ("MI_YRCarGlassOwn", 0.0)): # Level 9: there the light comes with the mesh, not from lamps
        instance(name, dusty, {"BaseTex": tex["T_YRCarDust"]}, {"Lit": lit})
    instance("MI_YRCarTrim", surface, {"BaseTex": white}, {"Roughness": 0.75, "Specular": 0.3, "MacroAmount": 0.05})
    instance("MI_YRKeyGlow", build_glow_master(tex["T_YRColumnMarks"]), None, {"Luminance": 60.0})
    # Level 2: the paint of the walls comes with the mesh; where it has gone the plaster or brick shows
    dressed("MI_YRPeelPaint", build_concrete_master(white, dapple, tex["T_YRWet"], flat, peels=True), "T_YRPeelPaint",
             {"MacroAmount": 0.18, "Broad": 0.22, "PaintLine": 0.36, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.62, "Specular": 0.35}, None, below("T_YRBarePlaster"))
    dressed("MI_YRBrickWall", concrete, "T_YRBrickWall",
             {"MacroAmount": 0.22, "Broad": 0.26, "PaintLine": 0.30, "DampTone": 1.0, "Puddles": 0.0, "Roughness": 0.92, "Specular": 0.25})
    dressed("MI_YRPipeWrap", surface, "T_YRPipeWrap", {"Roughness": 0.88, "Specular": 0.3, "MacroAmount": 0.14})
    dressed("MI_YRRustMetal", surface, "T_YRRustMetal", {"Roughness": 0.82, "Specular": 0.35, "MacroAmount": 0.14})
    instance("MI_YRWarmTube", lens, {"LensTex": white}, {"Luminance": 1300.0}, {"Tint": (1.0, 0.80, 0.46, 1)})
    # Level 3: papers, woods and cloths take their colour from the mesh. From Wood on, the later levels use them too
    for name, rough, spec, macro in (("BellPaper", 0.80, 0.30, 0.10), ("WovenCarpet", 0.96, 0.20, 0.14), ("Panelling", 0.46, 0.45, 0.08),
                                     ("Parquet", 0.38, 0.45, 0.10), ("Wood", 0.44, 0.45, 0.08), ("Plaster", 0.88, 0.30, 0.10),
                                     ("Tile", 0.24, 0.50, 0.05), ("Cloth", 0.95, 0.20, 0.06)):
        dressed("MI_YR" + name, surface, "T_YR" + name, {"Roughness": rough, "Specular": spec, "MacroAmount": macro})
    dressed("MI_YRPicture", surface, "T_YRPictures", {"Roughness": 0.55, "Specular": 0.4, "MacroAmount": 0.05})
    instance("MI_YRGloss", surface, {"BaseTex": white}, {"Roughness": 0.28, "Specular": 0.5, "MacroAmount": 0.05})
    instance("MI_YRShadeGlass", lens, {"LensTex": white}, {"Luminance": 380.0}, {"Tint": (1.0, 0.82, 0.55, 1)})
    instance("MI_YRPlate", mark, None, {"FlakeLine": -10.0, "Roughness": 0.4}, {"LetterColour": (0.03, 0.025, 0.02, 1)})
    # Level 4: the same stock and its own, with the sun on it
    sunlit = build_surface_master(white, dapple, flat, sun=True)
    for name, base, rough, spec, macro in (("Timber", "T_YRTimber", 0.80, 0.32, 0.10), ("Panelling", "T_YRPanelling", 0.50, 0.42, 0.08),
                                           ("Parquet", "T_YRParquet", 0.40, 0.45, 0.10), ("Wood", "T_YRWood", 0.50, 0.42, 0.08),
                                           ("Plaster", "T_YRPlaster", 0.88, 0.30, 0.12), ("Cloth", "T_YRCloth", 0.95, 0.20, 0.06),
                                           ("FloorTile", "T_YRFloorTile", 0.46, 0.45, 0.12), ("Louvre", "T_YRLouvre", 0.66, 0.35, 0.08),
                                           ("Books", "T_YRBooks", 0.80, 0.30, 0.10), ("Ground", "T_YRGround", 0.97, 0.20, 0.20)):
        dressed("MI_YR%sSun" % name, sunlit, base, {"Roughness": rough, "Specular": spec, "MacroAmount": macro})
        if name in ("FloorTile", "Louvre", "Books", "Ground"):
            dressed("MI_YR" + name, surface, base, {"Roughness": rough, "Specular": spec, "MacroAmount": macro})
    instance("MI_YRGlossSun", sunlit, {"BaseTex": white}, {"Roughness": 0.34, "Specular": 0.5, "MacroAmount": 0.05})
    sunmark = build_mark_master(tex["T_YRColumnMarks"], tex["T_YRConcreteWall"], dapple, sun=True)
    chalk = build_chalk_master(tex["T_YRChalk"])
    instance("MI_YRChalk", chalk)
    instance("MI_YRChalkSun", build_chalk_master(tex["T_YRChalk"], sun=True))
    instance("MI_YRPlateSun", sunmark, None, {"FlakeLine": -10.0, "Roughness": 0.4}, {"LetterColour": (0.03, 0.025, 0.02, 1)})
    pane = build_pane_master(tex["T_YRWindowHaze"])
    instance("MI_YRWindowGlass", pane, None, None, {"SkyLight": (260.0, 285.0, 275.0, 1)})  # Level 5: an overcast morning over its torn roof
    instance("MI_YRWindowGlassSun", pane)
    # Level 5: the same in four ages, which are in the mesh and its colours
    for name, base, rough, spec, macro in (("Terrazzo", "T_YRTerrazzo", 0.26, 0.45, 0.10), ("Panels", "T_YRPanels", 0.94, 0.30, 0.08),
                                           ("Goods", "T_YRGoods", 0.55, 0.40, 0.06), ("Poster", "T_YRPosters", 0.42, 0.40, 0.05),
                                           ("Water", "T_YRWater", 0.05, 0.55, 0.0)):
        dressed("MI_YR" + name, surface, base, {"Roughness": rough, "Specular": spec, "MacroAmount": macro})
    dressed("MI_YRMoss", build_cutout_master("M_YRMoss", tex["T_YRMoss"], dapple, flat, True), "T_YRMoss")
    for sun in (False, True):  # with the sun on them: what lies and stands in the yards of Level 4
        name = "Sun" if sun else ""
        dressed("MI_YRFoliage" + name, build_cutout_master("M_YRLeaf" + name, tex["T_YRFoliage"], dapple, flat, False, sun, True), "T_YRFoliage", {"MacroAmount": 0.2, "Roughness": 0.6, "Specular": 0.3})
        dressed("MI_YRCrown" + name, build_cutout_master("M_YRCrown" + name, tex["T_YRCrown"], dapple, flat, False, sun, True), "T_YRCrown", {"MacroAmount": 0.15, "Roughness": 0.66, "Specular": 0.25})
    dressed("MI_YRBarkSun", sunlit, "T_YRBark", {"Roughness": 0.93, "Specular": 0.2, "MacroAmount": 0.14})
    lit = build_lit_master(tex["T_YRSigns"], dapple, flat)
    dressed("MI_YRSignBox", lit, "T_YRSigns", {"Luminance": 260.0, "Roughness": 0.34})
    dressed("MI_YRDisplay", lit, "T_YRDisplays", {"Luminance": 190.0, "Roughness": 0.12})
    instance("MI_YRInlay", chalk, {"MarkTex": tex["T_YRInlays"]}, {"Roughness": 0.3, "Specular": 0.6})
    # Level 6: a wet night out of doors
    for name, base, rough, spec, macro, broad in (("Siding", "T_YRSiding", 0.62, 0.36, 0.08, 0.18), ("Shingle", "T_YRShingle", 0.92, 0.25, 0.06, 0.22),
                                                  ("Lawn", "T_YRLawn", 0.90, 0.20, 0.20, 0.40), ("Hedge", "T_YRHedge", 0.72, 0.25, 0.16, 0.26),
                                                  ("Bark", "T_YRBark", 0.93, 0.20, 0.14, 0.22),
                                                  ("Asphalt", "T_YRAsphalt", 0.70, 0.36, 0.16, 0.24), ("Paving", "T_YRPaving", 0.82, 0.30, 0.10, 0.20)):
        # nothing here is painted concrete, so none of it wears off; only what is laid flat outdoors has puddles
        level = name in ("Asphalt", "Paving")
        dressed("MI_YR" + name, concrete, base,
                 {"MacroAmount": macro, "Broad": broad, "PaintLine": -10.0, "Roughness": rough, "Specular": spec,
                  "DampTone": 0.55 if level else 1.0, "Puddles": 1.0 if level else 0.0})
    dressed("MI_YRPanes", lit, "T_YRPanes", {"Luminance": 70.0, "Roughness": 0.10})
    dressed("MI_YRWaysign", lit, "T_YRWaysigns", {"Luminance": 60.0, "Roughness": 0.45})
    # Level 7: glazed tiles and the water they stand in
    pool = build_surface_master(white, dapple, flat, sun=True, ripples=tex["T_YRWaterLight"])
    for name in ("PoolTile", "Mosaic"):
        wet = {"Roughness": 0.20 if name == "PoolTile" else 0.24, "Specular": 0.5, "MacroAmount": 0.05}
        dressed("MI_YR" + name, surface, "T_YR" + name, wet)
        dressed("MI_YR%sSun" % name, pool, "T_YR" + name, wet)
    ripple = build_ripple_master(tex["T_YRWaterLight"], tex["T_YRPoolTile"])
    instance("MI_YRRipple", ripple)
    instance("MI_YRRippleSun", ripple)
    # Level 13: moss, old whitewash, and curtains, some with a light behind them
    for name, rough, spec, macro, broad in (("MossBed", 0.95, 0.20, 0.22, 0.42), ("LimeWall", 0.90, 0.28, 0.07, 0.09)):
        dressed("MI_YR" + name, concrete, "T_YR" + name,
                 {"MacroAmount": macro, "Broad": broad, "PaintLine": -10.0, "Roughness": rough, "Specular": spec, "DampTone": 1.0, "Puddles": 0.0})
    dressed("MI_YRDrape", lit, "T_YRDrape", {"Luminance": 150.0, "Roughness": 0.92, "Specular": 0.2}, {"Glow": (1.0, 0.80, 0.50, 1)})
    # Level 0.5, and the corridor in Level 0 that turns into it
    dressed("MI_YRPileCarpet", surface, "T_YRPileCarpet", {"Roughness": 0.97, "Specular": 0.2, "MacroAmount": 0.12})
    # Level 11's floor: only ever seen there, without lamps; this one stands in for it elsewhere
    dressed("MI_YRSlab", surface, "T_YRSlab", {"Roughness": 0.24, "Specular": 0.5, "MacroAmount": 0.05})
    # the creatures: skin and hair take their colour from the mesh; a smile gives light, but lights nothing
    dressed("MI_YRSkin", surface, "T_YRSkin", {"Roughness": 0.52, "Specular": 0.42, "MacroAmount": 0.05})
    dressed("MI_YRHair", build_surface_master(white, dapple, flat, thin=True), "T_YRHair", {"Roughness": 0.46, "Specular": 0.45, "MacroAmount": 0.0})
    instance("MI_YRGrin", build_grin_master())
    # as are the silk on Level 12's walls and the paint of its pictures
    dressed("MI_YRDamask", surface, "T_YRDamask", {"Roughness": 0.62, "Specular": 0.4, "MacroAmount": 0.06})
    dressed("MI_YROil", surface, "T_YROil", {"Roughness": 0.42, "Specular": 0.5, "MacroAmount": 0.0})
    # and the stones of Level 9
    dressed("MI_YRRock", surface, "T_YRRock", {"Roughness": 0.84, "Specular": 0.3, "MacroAmount": 0.08})
    drift = build_drift_master(white, dapple, flat)
    for name, base in (("Wallpaper", "T_YRWallpaper"), ("Carpet", "T_YRCarpet"), ("CeilingTile", "T_YRCeilingTile"), ("TrofferLens", "T_YRLens"),
                       ("ConcreteWall", "T_YRConcreteWall"), ("Wood", "T_YRWood"), ("Plaster", "T_YRPlaster"), ("PileCarpet", "T_YRPileCarpet")):
        dressed("MI_YR%sAdrift" % name, drift, base, {"Roughness": 0.35, "Specular": 0.5, "Sheen": 0.0, "Mirrored": 5.0} if name == "TrofferLens" else as_lit(name, {}))
    instance("MI_YRPaperAdrift", build_drift_master(white, dapple, flat, tex["T_YRPapers"]))
    instance("MI_YRMist", build_mist_master())
    # Levels 8 to 12: what the light comes to is in the mesh; every surface again, without lamps
    own = build_own_master(white, dapple, tex["T_YRWet"], flat)
    for name, coat, under, macro in (("PeelPaint", PAINT_COAT, "T_YRBarePlaster", 0.20), ("Metal", RUST_COAT, "T_YRRustMetal", 0.08)):
        dressed("MI_YR%sOwn" % name, build_own_master(white, dapple, tex["T_YRWet"], flat, coat=coat), "T_YR" + name, as_lit(name, {"MacroAmount": macro}), None, below(under))
    for name in ("Wallpaper", "Carpet", "CeilingTile", "ConcreteFloor", "RoadPaint", "ConcreteWall", "ConcreteCeiling", "Timber", "BlockWall", "BrickWall",
                 "PipeWrap", "RustMetal", "BellPaper", "WovenCarpet", "Panelling", "Parquet", "Wood", "Plaster", "Tile", "Cloth", "FloorTile", "Louvre", "Books", "Ground",
                 "Terrazzo", "Panels", "Goods", "Siding", "Shingle", "Lawn", "Hedge", "Bark", "Asphalt", "Paving", "PoolTile", "Mosaic", "MossBed", "LimeWall", "Drape", "PileCarpet", "Slab", "Damask", "Oil", "Rock"):
        rough = name in ("ConcreteFloor", "ConcreteWall", "ConcreteCeiling", "BlockWall", "BrickWall")
        dressed("MI_YR%sOwn" % name, own, "T_YR" + name, as_lit(name, {"MacroAmount": 0.20 if rough else 0.0 if name == "Oil" else 0.08, "DampAmount": 1.0 if name in ("ConcreteFloor", "ConcreteCeiling") else 0.0}))
    for name, base in (("Picture", "T_YRPictures"), ("Poster", "T_YRPosters"), ("Display", "T_YRDisplays"), ("SignBox", "T_YRSigns"), ("CarPaint", "T_YRCarDust")):
        dressed("MI_YR%sOwn" % name, own, base, as_lit(name, {"MacroAmount": 0.0}))
    for name, tint in (("Baseboard", (0.50, 0.44, 0.32, 1)), ("CeilingGrid", (0.70, 0.67, 0.58, 1)), ("HoleDark", (0.012, 0.010, 0.008, 1)), ("TrofferHousing", (0.74, 0.72, 0.66, 1)),
                       ("Gloss", (1, 1, 1, 1)), ("CarTrim", (1, 1, 1, 1)), ("WindowGlass", (1, 1, 1, 1))):
        instance("MI_YR%sOwn" % name, own, {"BaseTex": white}, {"MacroAmount": 0.0, "Roughness": 0.08, "Specular": 0.5, "Sheen": 0.0} if name == "WindowGlass" else as_lit(name, {"MacroAmount": 0.05}), {"Tint": tint})
    for name, tint in (("TubeLens", (0.88, 1.0, 0.95, 1)), ("TrofferLens", (1.0, 0.97, 0.90, 1)), ("WarmTube", (1.0, 0.80, 0.52, 1)), ("ShadeGlass", (1.0, 0.80, 0.52, 1))):
        instance("MI_YR%sOwn" % name, own, {"BaseTex": white}, {"MacroAmount": 0.0, "Lens": 1.0, "Roughness": 0.35, "Specular": 0.5, "Sheen": 0.0, "Mirrored": 5.0}, {"Tint": tint})
    for name, there in (("MI_YRMirror", False), ("MI_YRMirrorOwn", True)):
        instance(name, build_mirror_master(dapple, there))
    # Levels 10 to 12: clear panes. They are only ever seen there, so what stands in for them elsewhere is the same
    clear = build_own_glass_master(dapple)
    for name in ("MI_YRGlassOwn", "MI_YRGlass"):
        instance(name, clear)
    # Level 9: mud and water. The two are only ever seen there, so what stands in for them elsewhere is the same
    for name, mat in (("Mud", build_own_master(white, dapple, tex["T_YRWet"], flat, bump=tex["T_YRMudBump"])), ("Sea", build_own_master(white, dapple, tex["T_YRWet"], flat, bump=tex["T_YRSeaBump"], sea=True))):
        for own_name in ("MI_YR%sOwn" % name, "MI_YR" + name):
            if name == "Mud":
                bank = {"BankTex": tex["T_YRMudBank"], "BankNormal": tex.get("T_YRMudBank_N", flat[0]), "BankSurf": tex.get("T_YRMudBank_S", flat[1])}
                dressed(own_name, mat, "T_YRMud", {"MacroAmount": 0.14}, None, dict(bank, BumpTex=tex["T_YRMudBump"]))
            else:
                instance(own_name, mat, {"BumpTex": tex["T_YRSeaBump"]}, {})
    cut = build_own_master(white, dapple, tex["T_YRWet"], flat, tex["T_YRPapers"])
    for name, base in (("Paper", "T_YRPapers"), ("Moss", "T_YRMoss"), ("Foliage", "T_YRFoliage"), ("Crown", "T_YRCrown")):
        dressed("MI_YR%sOwn" % name, cut, base, {"Roughness": 0.9, "Specular": 0.2})
    # all the later levels: what is printed and written, and where walls have let go of their paper
    for sun in (False, True):
        name = "Sun" if sun else ""
        instance("MI_YRPaper" + name, build_cutout_master("M_YRPaper" + name, tex["T_YRPapers"], dapple, flat, False, sun), None,
                 {"MacroAmount": 0.08, "Roughness": 0.85, "Specular": 0.25})
    log("done: textures, sounds and materials under " + ROOT)


if __name__ == "__main__":
    run()
