// Writes the source art into a folder (default: Content/SourceArt next to this project).
//   yr_assetgen <out-dir>
// or draws the large surfaces with their relief, as the editor does while the project is set up (YRRelief.h):
//   yr_assetgen <out-dir> surfaces [most texels] [first] [step]
#include "YRRelief.h"

#include <cstdio>
#include <cstdlib>
#include <string>

static bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "Content/SourceArt";
  using namespace yrart;
  if (argc > 2) {
    const int most = argc > 3 ? std::atoi(argv[3]) : 4096, step = argc > 5 ? std::atoi(argv[5]) : 1;
    for (int k = argc > 4 ? std::atoi(argv[4]) : 0; k < static_cast<int>(Fine().size()); k += step) {
      const std::vector<SurfaceFile> files = SurfaceFiles(k, most);
      bool ok = !files.empty();
      for (const SurfaceFile& f : files) ok = ok && WriteFile(dir + "/" + f.name, f.bytes);
      std::printf("%s %s\n", ok ? "wrote" : "FAILED", Fine()[static_cast<size_t>(k)].name);
      if (!ok) return 1;
    }
    return 0;
  }
  struct T { const char* name; Image (*fn)(); } tex[] = {
      {"T_YRWallpaper.png", Wallpaper}, {"T_YRCarpet.png", Carpet}, {"T_YRCeilingTile.png", CeilingTile},
      {"T_YRLens.png", Lens}, {"T_YRMacro.png", Macro},
      {"T_YRConcreteFloor.png", ConcreteFloor}, {"T_YRRoadPaint.png", RoadPaint}, {"T_YRConcreteWall.png", ConcreteWall},
      {"T_YRConcreteCeiling.png", ConcreteCeiling}, {"T_YRColumnMarks.png", ColumnMarks}, {"T_YRMetal.png", Metal},
      {"T_YRTimber.png", Timber}, {"T_YRWet.png", Wet},
      {"T_YRBlockWall.png", BlockWall}, {"T_YRStains.png", Stains}, {"T_YRCarDust.png", CarDust},
      {"T_YRPeelPaint.png", PeelPaint}, {"T_YRBarePlaster.png", BarePlaster}, {"T_YRBrickWall.png", BrickWall}, {"T_YRPipeWrap.png", PipeWrap}, {"T_YRRustMetal.png", RustMetal},
      {"T_YRBellPaper.png", BellPaper}, {"T_YRWovenCarpet.png", WovenCarpet}, {"T_YRPanelling.png", Panelling}, {"T_YRWood.png", Wood},
      {"T_YRParquet.png", Parquet}, {"T_YRPlaster.png", Plaster}, {"T_YRTile.png", Tile}, {"T_YRCloth.png", Cloth}, {"T_YRPictures.png", Pictures},
      {"T_YRFloorTile.png", FloorTile}, {"T_YRLouvre.png", Louvre}, {"T_YRBooks.png", Books}, {"T_YRGround.png", Ground}, {"T_YRChalk.png", ChalkSheet},
      {"T_YRWindowHaze.png", WindowHaze},
      {"T_YRTerrazzo.png", Terrazzo}, {"T_YRPanels.png", Panels}, {"T_YRMoss.png", Moss}, {"T_YRFoliage.png", Foliage}, {"T_YRGoods.png", Goods},
      {"T_YRDisplays.png", Displays}, {"T_YRSigns.png", SignBoxes}, {"T_YRInlays.png", Inlays}, {"T_YRPosters.png", Posters}, {"T_YRWater.png", Water},
      {"T_YRSiding.png", Siding}, {"T_YRShingle.png", Shingle}, {"T_YRAsphalt.png", Asphalt}, {"T_YRPaving.png", Paving}, {"T_YRLawn.png", Lawn}, {"T_YRHedge.png", Hedge}, {"T_YRBark.png", Bark}, {"T_YRSkin.png", Skin}, {"T_YRHair.png", Mane}, {"T_YRMudBank.png", MudBank}, {"T_YRRock.png", Rock},
      {"T_YRCrown.png", Crown}, {"T_YRPanes.png", Panes}, {"T_YRWaysigns.png", Waysigns},
      {"T_YRPoolTile.png", PoolTile}, {"T_YRMosaic.png", Mosaic}, {"T_YRWaterLight.png", WaterLight},
      {"T_YRMossBed.png", MossBed}, {"T_YRLimeWall.png", LimeWall}, {"T_YRDrape.png", Drape},
      {"T_YRPapers.png", Papers}, {"T_YRPileCarpet.png", PileCarpet},
      {"T_YRMud.png", Mud}, {"T_YRMudBump.png", MudBump}, {"T_YRSeaBump.png", SeaBump},
      {"T_YRSlab.png", Slab}, {"T_YRDamask.png", Damask}, {"T_YROil.png", Oil},
      {"T_YRFlat_N.png", FlatNormal}, {"T_YRFlat_S.png", FlatLie}};
  struct S { const char* name; Sound (*fn)(); } snd[] = {{"S_YRHumLoop.wav", HumLoop}, {"S_YRFlicker.wav", FlickerBuzz},
             {"S_YRGarageLoop.wav", GarageLoop}, {"S_YRDrip.wav", Drip},
             {"S_YRExitKey.wav", ExitKey}, {"S_YRExitDenied.wav", ExitDenied}, {"S_YRExitOpen.wav", ExitOpen},
             {"S_YRPipeLoop.wav", PipeLoop}, {"S_YRMagnetLoop.wav", MagnetLoop}, {"S_YRPipeKnock.wav", PipeKnock},
             {"S_YRTubeTurn.wav", TubeTurn}, {"S_YRIronDoor.wav", IronDoor},
             {"S_YRInnWaltz.wav", InnWaltz}, {"S_YRInnLoop.wav", InnLoop}, {"S_YRInnTidy.wav", InnTidy}, {"S_YRInnSwitch.wav", InnSwitch},
             {"S_YRInnLever.wav", InnLever}, {"S_YRInnBolt.wav", InnBolt},
             {"S_YRSchoolLoop.wav", SchoolLoop}, {"S_YRSchoolChildren.wav", SchoolChildren}, {"S_YRSchoolOrgan.wav", SchoolOrgan}, {"S_YRSchoolBell.wav", SchoolBell},
             {"S_YRSchoolStrike.wav", SchoolStrike}, {"S_YRSchoolWheel.wav", SchoolWheel}, {"S_YRSchoolDoors.wav", SchoolDoors},
             {"S_YRMallMusic.wav", MallMusic}, {"S_YRMallLoop.wav", MallLoop}, {"S_YRMallRuin.wav", MallRuin}, {"S_YRMallTurn.wav", MallTurn},
             {"S_YRMallHandle.wav", MallHandle}, {"S_YRMallStuck.wav", MallStuck}, {"S_YRMallBolt.wav", MallBolt}, {"S_YRMallGate.wav", MallGate},
             {"S_YRNightLoop.wav", NightLoop}, {"S_YRMusicBox.wav", MusicBox}, {"S_YRBoxFlag.wav", BoxFlag}, {"S_YRDoorRattle.wav", DoorRattle},
             {"S_YRDoorKnock.wav", DoorKnock}, {"S_YRHouseLatch.wav", HouseLatch}, {"S_YRHouseDoor.wav", HouseDoor},
             {"S_YRPoolLoop.wav", PoolLoop}, {"S_YRLapLoop.wav", LapLoop}, {"S_YRWadeA.wav", WadeA}, {"S_YRWadeB.wav", WadeB}, {"S_YRWadeC.wav", WadeC},
             {"S_YRPoolDrop.wav", PoolDrop}, {"S_YRPoolUnder.wav", PoolUnder},
             {"S_YRCourtLoop.wav", CourtLoop}, {"S_YRCourtClimb.wav", CourtClimb}, {"S_YRCourtRail.wav", CourtRail},
             {"S_YRDriftLoop.wav", DriftLoop}, {"S_YRDriftLeap.wav", DriftLeap}, {"S_YRDriftLand.wav", DriftLand}, {"S_YRDriftWhole.wav", DriftWhole},
             {"S_YRStairLoop.wav", StairLoop}, {"S_YRCanFallLoop.wav", CanFallLoop}, {"S_YRWindLoop.wav", WindLoop}, {"S_YRStairStep.wav", StairStep}, {"S_YRCanTake.wav", CanTake},
             {"S_YRCanLetGo.wav", CanLetGo}, {"S_YRCanDown.wav", CanDown}, {"S_YRCanTing.wav", CanTing}, {"S_YRCanLand.wav", CanLand}, {"S_YRCanClang.wav", CanClang}, {"S_YRRingBreak.wav", RingBreak},
             {"S_YRSeaLoop.wav", SeaLoop}, {"S_YRTideLoop.wav", TideLoop}, {"S_YRUnderLoop.wav", UnderLoop}, {"S_YRHornFar.wav", HornFar}, {"S_YRHullCreak.wav", HullCreak},
             {"S_YRSplash.wav", Splash}, {"S_YRMudStepA.wav", MudStepA}, {"S_YRMudStepB.wav", MudStepB}, {"S_YRPlankStep.wav", PlankStep}, {"S_YRHullStep.wav", HullStep},
             {"S_YRTrainLoop.wav", TrainLoop}, {"S_YRTrainBrake.wav", TrainBrake}, {"S_YRStationLoop.wav", StationLoop}, {"S_YRRailBeat.wav", RailBeat}, {"S_YRTrainDoors.wav", TrainDoors},
             {"S_YRTrainChime.wav", TrainChime}, {"S_YRBrakeHandle.wav", BrakeHandle}, {"S_YRLightsOut.wav", LightsOut}, {"S_YRTileStep.wav", TileStep},
             {"S_YRAirportLoop.wav", AirportLoop}, {"S_YRBeltLoop.wav", BeltLoop}, {"S_YRWalkLoop.wav", WalkLoop}, {"S_YRBeltStart.wav", BeltStart}, {"S_YRShutterUp.wav", ShutterUp},
             {"S_YRReaderGood.wav", ReaderGood}, {"S_YRReaderBad.wav", ReaderBad}, {"S_YRCaseUp.wav", CaseUp}, {"S_YRCaseDown.wav", CaseDown}, {"S_YRFlapBrush.wav", FlapBrush},
             {"S_YRTagTear.wav", TagTear}, {"S_YRCarpetStep.wav", CarpetStep},
             {"S_YRMuseumLoop.wav", MuseumLoop}, {"S_YRPictureTake.wav", PictureTake}, {"S_YRPictureHang.wav", PictureHang}, {"S_YRPaintThrough.wav", PaintThrough}, {"S_YRCanvasPaint.wav", CanvasPaint},
             {"S_YRFarShift.wav", FarShift}, {"S_YRBoardCreak.wav", BoardCreak},
             {"S_YRBeastGrowl.wav", HoundGrowl}, {"S_YRBeastBark.wav", HoundBark}, {"S_YRBeastPant.wav", BeastPant}, {"S_YRBeastClaws.wav", ClawStep}, {"S_YRBeastMumble.wav", StealerMumble},
             {"S_YRBeastRip.wav", StealerShed}, {"S_YRBeastShriek.wav", BeastShriek}, {"S_YRBeastSteps.wav", SoleStep}, {"S_YRBeastGrin.wav", SmilerGrin}, {"S_YRBeastThump.wav", BodyThump}, {"S_YRBlackout.wav", Blackout},
             {"S_YRBeastMoan.wav", WretchMoan}, {"S_YRBeastScratch.wav", WallScratch}, {"S_YRBeastHorn.wav", PartyHorn}, {"S_YRBeastSplash.wav", RiseSplash}, {"S_YRBeastSkitter.wav", ClumpSkitter}, {"S_YRBeastFlutter.wav", MothFlutter}};
  int failed = 0;
  for (const T& t : tex) {
    const std::string p = dir + "/" + t.name;
    const bool ok = WriteFile(p, EncodePng(t.fn()));
    std::printf("%s %s\n", ok ? "wrote" : "FAILED", p.c_str());
    failed += !ok;
  }
  for (const S& s : snd) {
    const std::string p = dir + "/" + s.name;
    const bool ok = WriteFile(p, EncodeWav(s.fn()));
    std::printf("%s %s\n", ok ? "wrote" : "FAILED", p.c_str());
    failed += !ok;
  }
  return failed ? 1 : 0;
}
