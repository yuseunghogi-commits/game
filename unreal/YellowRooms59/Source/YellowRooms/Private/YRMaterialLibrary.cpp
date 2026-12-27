#include "YRMaterialLibrary.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "YRRealLight.h"
#include "YRSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRMaterials, Log, All);

namespace
{
	/** Stand-in colours (linear) close to the generated textures' averages. */
	FLinearColor FallbackColour(yr::mesh::Surface S)
	{
		using yr::mesh::Surface;
		switch (S)
		{
		case Surface::Wallpaper: return FLinearColor(0.43f, 0.37f, 0.20f);
		case Surface::Baseboard: return FLinearColor(0.55f, 0.50f, 0.40f);
		case Surface::Carpet: return FLinearColor(0.11f, 0.08f, 0.045f);
		case Surface::CeilingTile: return FLinearColor(0.62f, 0.57f, 0.43f);
		case Surface::CeilingGrid: return FLinearColor(0.70f, 0.67f, 0.58f);
		case Surface::HoleDark: return FLinearColor(0.004f, 0.004f, 0.003f);
		case Surface::TrofferHousing: return FLinearColor(0.72f, 0.70f, 0.64f);
		case Surface::TrofferLens: return FLinearColor(1.f, 0.97f, 0.88f);
		case Surface::ConcreteFloor: return FLinearColor(0.25f, 0.24f, 0.22f);
		case Surface::RoadPaint: return FLinearColor(0.38f, 0.37f, 0.33f);
		case Surface::ConcreteWall: return FLinearColor(0.38f, 0.37f, 0.34f);
		case Surface::ConcreteCeiling: return FLinearColor(0.38f, 0.37f, 0.34f);
		case Surface::ColumnMark: return FLinearColor(0.25f, 0.25f, 0.24f);
		case Surface::Metal: return FLinearColor(0.42f, 0.43f, 0.41f);
		case Surface::Timber: return FLinearColor(0.30f, 0.22f, 0.13f);
		case Surface::TubeLens: return FLinearColor(0.93f, 1.f, 0.95f);
		case Surface::BlockWall: return FLinearColor(0.40f, 0.39f, 0.36f);
		case Surface::CarPaint: return FLinearColor(0.20f, 0.21f, 0.22f);
		case Surface::CarGlass: return FLinearColor(0.02f, 0.025f, 0.025f);
		case Surface::CarTrim: return FLinearColor(0.02f, 0.02f, 0.02f);
		case Surface::KeyGlow: return FLinearColor(0.05f, 0.06f, 0.05f);
		case Surface::PeelPaint: return FLinearColor(0.36f, 0.37f, 0.31f);
		case Surface::BrickWall: return FLinearColor(0.22f, 0.11f, 0.08f);
		case Surface::PipeWrap: return FLinearColor(0.45f, 0.43f, 0.37f);
		case Surface::RustMetal: return FLinearColor(0.17f, 0.085f, 0.045f);
		case Surface::WarmTube: return FLinearColor(1.f, 0.80f, 0.46f);
		case Surface::BellPaper: return FLinearColor(0.40f, 0.32f, 0.26f);
		case Surface::WovenCarpet: return FLinearColor(0.12f, 0.09f, 0.07f);
		case Surface::Panelling:
		case Surface::Parquet:
		case Surface::Wood: return FLinearColor(0.16f, 0.08f, 0.045f);
		case Surface::Picture: return FLinearColor(0.14f, 0.12f, 0.09f);
		case Surface::Plaster: return FLinearColor(0.60f, 0.57f, 0.50f);
		case Surface::Tile: return FLinearColor(0.66f, 0.68f, 0.64f);
		case Surface::Cloth: return FLinearColor(0.40f, 0.36f, 0.30f);
		case Surface::Gloss: return FLinearColor(0.55f, 0.50f, 0.40f);
		case Surface::ShadeGlass: return FLinearColor(1.f, 0.82f, 0.55f);
		case Surface::Plate: return FLinearColor(0.45f, 0.32f, 0.13f);
		case Surface::FloorTile: return FLinearColor(0.30f, 0.27f, 0.21f);
		case Surface::Louvre: return FLinearColor(0.30f, 0.33f, 0.27f);
		case Surface::Books: return FLinearColor(0.06f, 0.035f, 0.025f);
		case Surface::Ground: return FLinearColor(0.14f, 0.11f, 0.075f);
		case Surface::Chalk: return FLinearColor(0.05f, 0.065f, 0.055f);
		case Surface::WindowGlass: return FLinearColor(1.f, 0.72f, 0.48f);
		case Surface::Terrazzo: return FLinearColor(0.60f, 0.56f, 0.49f);
		case Surface::Panels: return FLinearColor(0.68f, 0.67f, 0.62f);
		case Surface::Moss: return FLinearColor(0.09f, 0.14f, 0.045f);
		case Surface::Foliage: return FLinearColor(0.07f, 0.13f, 0.04f);
		case Surface::Goods: return FLinearColor(0.35f, 0.27f, 0.20f);
		case Surface::Display: return FLinearColor(0.32f, 0.29f, 0.24f);
		case Surface::SignBox: return FLinearColor(0.62f, 0.56f, 0.44f);
		case Surface::Inlay: return FLinearColor(0.22f, 0.15f, 0.08f);
		case Surface::Poster: return FLinearColor(0.35f, 0.32f, 0.28f);
		case Surface::Water: return FLinearColor(0.03f, 0.05f, 0.045f);
		case Surface::Siding: return FLinearColor(0.55f, 0.54f, 0.50f);
		case Surface::Shingle: return FLinearColor(0.10f, 0.095f, 0.09f);
		case Surface::Asphalt: return FLinearColor(0.06f, 0.06f, 0.058f);
		case Surface::Paving: return FLinearColor(0.27f, 0.26f, 0.23f);
		case Surface::Lawn: return FLinearColor(0.045f, 0.06f, 0.02f);
		case Surface::Hedge: return FLinearColor(0.035f, 0.055f, 0.018f);
		case Surface::Bark: return FLinearColor(0.07f, 0.055f, 0.04f);
		case Surface::Rock: return FLinearColor(0.16f, 0.16f, 0.14f);
		case Surface::Crown: return FLinearColor(0.07f, 0.11f, 0.035f);
		case Surface::Panes: return FLinearColor(0.10f, 0.10f, 0.11f);
		case Surface::Waysign: return FLinearColor(0.35f, 0.38f, 0.32f);
		case Surface::PoolTile: return FLinearColor(0.78f, 0.76f, 0.70f);
		case Surface::Mosaic: return FLinearColor(0.12f, 0.24f, 0.21f);
		case Surface::Ripple: return FLinearColor(0.12f, 0.34f, 0.31f);
		case Surface::MossBed: return FLinearColor(0.10f, 0.12f, 0.04f);
		case Surface::LimeWall: return FLinearColor(0.52f, 0.54f, 0.51f);
		case Surface::Drape: return FLinearColor(0.27f, 0.36f, 0.28f);
		case Surface::Paper: return FLinearColor(0.60f, 0.54f, 0.42f);
		case Surface::PileCarpet: return FLinearColor(0.06f, 0.16f, 0.26f);
		case Surface::Mud: return FLinearColor(0.13f, 0.11f, 0.08f);
		case Surface::Sea: return FLinearColor(0.05f, 0.06f, 0.055f);
		case Surface::Slab: return FLinearColor(0.74f, 0.73f, 0.69f);
		case Surface::Damask: return FLinearColor(0.57f, 0.56f, 0.53f);
		case Surface::Oil: return FLinearColor(0.75f, 0.735f, 0.70f);
		case Surface::Glass: return FLinearColor(0.6f, 0.66f, 0.63f);
		case Surface::Mirror: return FLinearColor(0.36f, 0.39f, 0.38f);
		case Surface::Skin: return FLinearColor(0.46f, 0.33f, 0.26f);
		case Surface::Hair: return FLinearColor(0.03f, 0.025f, 0.02f);
		case Surface::Grin: return FLinearColor(1.f, 0.98f, 0.9f);
		default: return FLinearColor::Gray;
		}
	}
}

FString UYRMaterialLibrary::MaterialName(yr::mesh::Surface S) { return FString(TEXT("MI_YR")) + UTF8_TO_TCHAR(yr::mesh::SurfaceName(S)); }

void UYRMaterialLibrary::Load(yr::Layout Layout)
{
	const FString Root = UYRSettings::Get().AssetRoot;
	Surfaces.Reset();
	Sunlit.Reset();
	Adrift.Reset();
	Own.Reset();
	OwnFrom.Reset();
	MistMaterial = nullptr;
	const bool bAdrift = Layout == yr::Layout::Drift;
	const bool bOwn = yr::mesh::OwnLight(Layout);
	bOwnLight = bOwn || bAdrift;
	OwnFrom.SetNum(yr::mesh::kSurfaces);
	const bool bSun = Layout == yr::Layout::School || Layout == yr::Layout::Pools;
	Surfaces.SetNum(yr::mesh::kSurfaces);
	bComplete = true;
	UMaterialInterface* Basic = nullptr;
	for (int32 K = 0; K < yr::mesh::kSurfaces; ++K)
	{
		const yr::mesh::Surface S = static_cast<yr::mesh::Surface>(K);
		if (!yr::mesh::Used(S, Layout)) continue;
		const bool bLit = bSun && yr::mesh::Sunlit(S);
		const FString Name = MaterialName(S) + (bLit ? TEXT("Sun") : bAdrift ? TEXT("Adrift") : bOwn && S != yr::mesh::Surface::Stain ? TEXT("Own") : TEXT(""));
		const FString Path = FString::Printf(TEXT("%s/Materials/%s.%s"), *Root, *Name, *Name);
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_Quiet);
		if (!M)
		{
			bComplete = false;
			// these only darken, or are cut out of, what is behind them: no opaque stand-in
			if (S == yr::mesh::Surface::Stain || S == yr::mesh::Surface::Glass || S == yr::mesh::Surface::Moss || S == yr::mesh::Surface::Foliage || S == yr::mesh::Surface::Crown || S == yr::mesh::Surface::Inlay || S == yr::mesh::Surface::Paper) continue;
			if (!Basic) Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (Basic)
			{
				UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Basic, this);
				D->SetVectorParameterValue(TEXT("Color"), FallbackColour(S));
				M = D;
			}
		}
		else if ((S == yr::mesh::Surface::Glass || S == yr::mesh::Surface::CarGlass) && !bOwn) // among the engine's own lamps: it mirrors what the engine finds, and no light or mist comes with its mesh
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
			D->SetScalarParameterValue(TEXT("Mirror"), 0.f);
			D->SetScalarParameterValue(TEXT("MistPerM"), 0.f);
			M = D;
		}
		else if (S == yr::mesh::Surface::Mirror && !bOwn)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
			D->SetScalarParameterValue(TEXT("Silver"), YRRealLight::Runs() ? 1.f : 0.f); // where nothing finds what stands before it, the glass is blind
			M = D;
		}
		else if (bLit || bAdrift)
		{
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
			if (S == yr::mesh::Surface::Ripple) D->SetScalarParameterValue(TEXT("Mirror"), YRRealLight::Runs() ? 0.f : 1.f); // else it works out itself what it mirrors
			(bLit ? Sunlit : Adrift).Add(D);
			M = D;
		}
		else if (bOwn && S != yr::mesh::Surface::Stain) // that one only darkens what is behind it, in every level alike
		{
			OwnFrom[K] = M;
			M = NewOwn(S);
		}
		Surfaces[K] = M;
	}
	if (bAdrift || Layout == yr::Layout::Partitions)
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/MI_YRMist.MI_YRMist"), *Root), nullptr, LOAD_Quiet);
		if (M) MistMaterial = UMaterialInstanceDynamic::Create(M, this);
		else bComplete = false;
	}
	if (!bComplete)
		UE_LOG(LogYRMaterials, Warning, TEXT("Yellow Rooms materials not found under %s/Materials: using flat stand-ins. Run Content/Python/yr_setup.py in the editor (see README)."), *Root);
	auto Sound = [&Root](const TCHAR* Name) { return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/Audio/%s.%s"), *Root, Name, Name), nullptr, LOAD_Quiet); };
	Hum = Sound(TEXT("S_YRHumLoop"));
	FlickerSound = Sound(TEXT("S_YRFlicker"));
	const bool bHall = Layout == yr::Layout::Bays;
	const bool bPipes = Layout == yr::Layout::Pipes;
	Room = bHall ? Sound(TEXT("S_YRGarageLoop")) : bPipes ? Sound(TEXT("S_YRPipeLoop")) : Layout == yr::Layout::Partitions ? Sound(TEXT("S_YRRoomLoop")) : nullptr;
	ExitKeySound = bHall ? Sound(TEXT("S_YRExitKey")) : nullptr;
	ExitDeniedSound = bHall ? Sound(TEXT("S_YRExitDenied")) : nullptr;
	ExitOpenSound = bHall ? Sound(TEXT("S_YRExitOpen")) : nullptr;
	TubeTurnSound = bPipes ? Sound(TEXT("S_YRTubeTurn")) : nullptr;
	MagnetSound = bPipes ? Sound(TEXT("S_YRMagnetLoop")) : nullptr;
	IronDoorSound = bPipes ? Sound(TEXT("S_YRIronDoor")) : nullptr;
	Named.Reset();
	for (const TCHAR* Name : {TEXT("S_YRLampLoop"), TEXT("S_YRFar"), TEXT("S_YRStepCarpet"), TEXT("S_YRStepConcrete"), TEXT("S_YRStepTile"), TEXT("S_YRPlankStep")}) Named.Add(Name, Sound(Name));
	if (bHall || bPipes) Named.Add(TEXT("S_YRDrip"), Sound(TEXT("S_YRDrip")));
	if (bPipes) Named.Add(TEXT("S_YRPipeKnock"), Sound(TEXT("S_YRPipeKnock")));
	if (Layout == yr::Layout::Inn)
	{
		Room = Sound(TEXT("S_YRInnLoop"));
		for (const TCHAR* Name : {TEXT("S_YRInnWaltz"), TEXT("S_YRInnTidy"), TEXT("S_YRInnSwitch"), TEXT("S_YRInnLever"), TEXT("S_YRInnBolt")}) Named.Add(Name, Sound(Name));
	}
	if (Layout == yr::Layout::School)
	{
		Room = Sound(TEXT("S_YRSchoolLoop"));
		for (const TCHAR* Name : {TEXT("S_YRSchoolChildren"), TEXT("S_YRSchoolOrgan"), TEXT("S_YRSchoolBell"), TEXT("S_YRSchoolStrike"), TEXT("S_YRSchoolWheel"), TEXT("S_YRSchoolDoors")}) Named.Add(Name, Sound(Name));
	}
	if (Layout == yr::Layout::Mall)
		for (const TCHAR* Name : {TEXT("S_YRMallMusic"), TEXT("S_YRMallLoop"), TEXT("S_YRMallRuin"), TEXT("S_YRMallTurn"), TEXT("S_YRMallHandle"), TEXT("S_YRMallStuck"), TEXT("S_YRMallBolt"), TEXT("S_YRMallGate")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Suburb)
		for (const TCHAR* Name : {TEXT("S_YRNightLoop"), TEXT("S_YRMusicBox"), TEXT("S_YRBoxFlag"), TEXT("S_YRDoorRattle"), TEXT("S_YRDoorKnock"), TEXT("S_YRHouseLatch"), TEXT("S_YRHouseDoor")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Pools)
	{
		Room = Sound(TEXT("S_YRPoolLoop"));
		for (const TCHAR* Name : {TEXT("S_YRLapLoop"), TEXT("S_YRWadeA"), TEXT("S_YRWadeB"), TEXT("S_YRWadeC"), TEXT("S_YRPoolDrop"), TEXT("S_YRPoolUnder")}) Named.Add(Name, Sound(Name));
	}
	if (Layout == yr::Layout::Court)
	{
		Room = Sound(TEXT("S_YRCourtLoop"));
		// and what is heard at the windows: the places behind them
		for (const TCHAR* Name : {TEXT("S_YRCourtClimb"), TEXT("S_YRCourtRail"), TEXT("S_YRHumLoop"), TEXT("S_YRGarageLoop"), TEXT("S_YRPipeLoop"), TEXT("S_YRInnLoop"), TEXT("S_YRSchoolLoop"), TEXT("S_YRMallLoop"), TEXT("S_YRNightLoop"), TEXT("S_YRPoolLoop"),
			TEXT("S_YRStairLoop"), TEXT("S_YRSeaLoop"), TEXT("S_YRTrainLoop"), TEXT("S_YRAirportLoop"), TEXT("S_YRMuseumLoop")}) Named.Add(Name, Sound(Name));
	}
	if (Layout == yr::Layout::Stairs)
		for (const TCHAR* Name : {TEXT("S_YRHumLoop"), TEXT("S_YRStairLoop"), TEXT("S_YRCanFallLoop"), TEXT("S_YRWindLoop"), TEXT("S_YRStairStep"), TEXT("S_YRCanTake"), TEXT("S_YRCanLetGo"), TEXT("S_YRCanDown"),
			TEXT("S_YRCanTing"), TEXT("S_YRCanLand"), TEXT("S_YRCanClang"), TEXT("S_YRRingBreak")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Sea)
		for (const TCHAR* Name : {TEXT("S_YRSeaLoop"), TEXT("S_YRWindLoop"), TEXT("S_YRTideLoop"), TEXT("S_YRUnderLoop"), TEXT("S_YRHornFar"), TEXT("S_YRHullCreak"), TEXT("S_YRSplash"), TEXT("S_YRMudStepA"),
			TEXT("S_YRMudStepB"), TEXT("S_YRPlankStep"), TEXT("S_YRHullStep"), TEXT("S_YRStairStep")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Metro)
		for (const TCHAR* Name : {TEXT("S_YRHumLoop"), TEXT("S_YRTrainLoop"), TEXT("S_YRTrainBrake"), TEXT("S_YRStationLoop"), TEXT("S_YRRailBeat"), TEXT("S_YRTrainChime"), TEXT("S_YRTrainDoors"),
			TEXT("S_YRBrakeHandle"), TEXT("S_YRLightsOut"), TEXT("S_YRTileStep")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Port)
		for (const TCHAR* Name : {TEXT("S_YRHumLoop"), TEXT("S_YRAirportLoop"), TEXT("S_YRBeltLoop"), TEXT("S_YRWalkLoop"), TEXT("S_YRBeltStart"), TEXT("S_YRShutterUp"), TEXT("S_YRReaderGood"), TEXT("S_YRReaderBad"),
			TEXT("S_YRCaseUp"), TEXT("S_YRCaseDown"), TEXT("S_YRFlapBrush"), TEXT("S_YRTagTear"), TEXT("S_YRCarpetStep"), TEXT("S_YRTileStep"), TEXT("S_YRHullStep")}) Named.Add(Name, Sound(Name));
	if (Layout == yr::Layout::Museum)
		for (const TCHAR* Name : {TEXT("S_YRHumLoop"), TEXT("S_YRMuseumLoop"), TEXT("S_YRWindLoop"), TEXT("S_YRPaintThrough"), TEXT("S_YRCanvasPaint"), TEXT("S_YRPictureHang"), TEXT("S_YRPictureTake"), TEXT("S_YRFarShift"),
			TEXT("S_YRBoardCreak"), TEXT("S_YRPlankStep"), TEXT("S_YRTileStep"), TEXT("S_YRCarpetStep"), TEXT("S_YRHullStep")}) Named.Add(Name, Sound(Name));
	if (bAdrift)
	{
		Room = Sound(TEXT("S_YRDriftLoop"));
		for (const TCHAR* Name : {TEXT("S_YRDriftLeap"), TEXT("S_YRDriftLand"), TEXT("S_YRDriftWhole")}) Named.Add(Name, Sound(Name));
	}
	Several();
	if (!Hum) UE_LOG(LogYRMaterials, Warning, TEXT("Hum loop not found under %s/Audio: the world will be silent."), *Root);
}

void UYRMaterialLibrary::SetSun(const FVector& Towards, const FLinearColor& Lux, const FLinearColor& Sky)
{
	for (UMaterialInstanceDynamic* M : Sunlit)
	{
		if (!M) continue;
		M->SetVectorParameterValue(TEXT("SunTo"), FLinearColor(static_cast<float>(Towards.X), static_cast<float>(Towards.Y), static_cast<float>(Towards.Z), 0.f));
		M->SetVectorParameterValue(TEXT("SunLight"), Lux);
		M->SetVectorParameterValue(TEXT("SkyLight"), Sky);
	}
}

void UYRMaterialLibrary::SetMist(double EyeHigh, double Clear)
{
	for (UMaterialInstanceDynamic* M : Adrift)
	{
		if (!M) continue;
		M->SetScalarParameterValue(TEXT("EyeHigh"), static_cast<float>(EyeHigh));
		M->SetScalarParameterValue(TEXT("MistClear"), static_cast<float>(Clear));
	}
	if (MistMaterial) MistMaterial->SetScalarParameterValue(TEXT("EyeHigh"), static_cast<float>(EyeHigh));
}

void UYRMaterialLibrary::Breathe(UMaterialInstanceDynamic* M) const
{
	M->SetVectorParameterValue(TEXT("MistColour"), AirMist);
	M->SetScalarParameterValue(TEXT("MistPerM"), static_cast<float>(AirPer));
	M->SetScalarParameterValue(TEXT("MistClear"), static_cast<float>(AirClear));
	M->SetScalarParameterValue(TEXT("Light"), static_cast<float>(AirLight));
	M->SetVectorParameterValue(TEXT("MistOver"), AirOver);
	M->SetVectorParameterValue(TEXT("Glare"), AirGlare);
	M->SetVectorParameterValue(TEXT("SunWay"), FLinearColor(static_cast<float>(AirSun.X), static_cast<float>(AirSun.Y), static_cast<float>(AirSun.Z), 0.f));
}

void UYRMaterialLibrary::SetAir(const FLinearColor& Mist, double PerM, double Clear, double Light, const FLinearColor& Over, const FLinearColor& Glare, const FVector& SunWay)
{
	if (Mist.Equals(AirMist, 1e-4f) && PerM == AirPer && Clear == AirClear && Light == AirLight && Over.Equals(AirOver, 1e-4f) && Glare.Equals(AirGlare, 1e-4f) && SunWay.Equals(AirSun, 1e-6)) return;
	AirOver = Over;
	AirGlare = Glare;
	AirSun = SunWay;
	AirMist = Mist;
	AirPer = PerM;
	AirClear = Clear;
	AirLight = Light;
	for (UMaterialInstanceDynamic* M : Own) if (M) Breathe(M);
}

UMaterialInstanceDynamic* UYRMaterialLibrary::NewOwn(yr::mesh::Surface S)
{
	const int32 K = static_cast<int32>(S);
	if (!OwnFrom.IsValidIndex(K) || !OwnFrom[K]) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(OwnFrom[K], this);
	if (S == yr::mesh::Surface::Glass || S == yr::mesh::Surface::CarGlass) M->SetScalarParameterValue(TEXT("Mirror"), YRRealLight::Runs() ? 0.f : 1.f); // else it works out itself how bright what it mirrors is
	if (S == yr::mesh::Surface::Mirror) M->SetScalarParameterValue(TEXT("Silver"), YRRealLight::Runs() ? 1.f : 0.f);
	Breathe(M);
	Own.Add(M);
	return M;
}

USoundBase* UYRMaterialLibrary::Find(const TCHAR* Name) const
{
	const TObjectPtr<USoundBase>* S = Named.Find(Name);
	if (!S || !*S) return nullptr;
	int32 Of = 1;
	while (Named.Contains(FString::Printf(TEXT("%s%d"), Name, Of + 1))) ++Of;
	if (Of == 1) return S->Get();
	int32& Was = Last.FindOrAdd(Name);
	Was = (Was + 1 + FMath::RandRange(0, Of - 2)) % Of; // never the same twice running
	return Was ? Named[FString::Printf(TEXT("%s%d"), Name, Was + 1)].Get() : S->Get();
}

void UYRMaterialLibrary::Several()
{
	// what is heard again and again was recorded several times: S_YRDrip, S_YRDrip2, S_YRDrip3 (Tools/Sounds)
	const FString Root = UYRSettings::Get().AssetRoot;
	static const struct { const TCHAR* Name; int32 Of; } Sets[] = {
		{TEXT("S_YRFar"), 5}, {TEXT("S_YRStepCarpet"), 4}, {TEXT("S_YRStepConcrete"), 4}, {TEXT("S_YRStepTile"), 4}, {TEXT("S_YRDrip"), 3}, {TEXT("S_YRPipeKnock"), 2}, {TEXT("S_YRPoolDrop"), 2},
		{TEXT("S_YRTileStep"), 4}, {TEXT("S_YRCarpetStep"), 3}, {TEXT("S_YRPlankStep"), 3}, {TEXT("S_YRHullStep"), 3}, {TEXT("S_YRStairStep"), 3}, {TEXT("S_YRMudStepA"), 2}, {TEXT("S_YRMudStepB"), 2}, {TEXT("S_YRBoardCreak"), 2},
		{TEXT("S_YRBeastGrowl"), 3}, {TEXT("S_YRBeastBark"), 3}, {TEXT("S_YRBeastPant"), 2}, {TEXT("S_YRBeastClaws"), 4}, {TEXT("S_YRBeastSteps"), 4}, {TEXT("S_YRBeastMumble"), 3}, {TEXT("S_YRBeastShriek"), 2},
		{TEXT("S_YRBeastGrin"), 2}, {TEXT("S_YRBeastThump"), 2}, {TEXT("S_YRBeastMoan"), 3}, {TEXT("S_YRBeastScratch"), 2}, {TEXT("S_YRBeastHorn"), 2}, {TEXT("S_YRBeastSplash"), 2}, {TEXT("S_YRBeastSkitter"), 3}, {TEXT("S_YRBeastFlutter"), 2}};
	for (const auto& S : Sets)
	{
		if (!Named.Contains(S.Name)) continue;
		for (int32 K = 2; K <= S.Of; ++K)
		{
			const FString Name = FString::Printf(TEXT("%s%d"), S.Name, K);
			if (Named.Contains(Name)) continue;
			USoundBase* More = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/Audio/%s.%s"), *Root, *Name, *Name), nullptr, LOAD_Quiet);
			if (!More) break; // an older import: there is only the one
			Named.Add(Name, More);
		}
	}
}

void UYRMaterialLibrary::LoadBodies()
{
	const FString Root = UYRSettings::Get().AssetRoot;
	using yr::mesh::Surface;
	for (const Surface S : {Surface::Skin, Surface::Hair, Surface::Grin, Surface::Cloth, Surface::Gloss})
	{
		const FString Name = MaterialName(S);
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/Materials/%s.%s"), *Root, *Name, *Name), nullptr, LOAD_Quiet);
		if (!M)
		{
			UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (!Basic) continue;
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Basic, this);
			D->SetVectorParameterValue(TEXT("Color"), FallbackColour(S));
			M = D;
		}
		Bodies.Add(static_cast<int32>(S), M);
	}
	for (const TCHAR* Name : {TEXT("S_YRBeastGrowl"), TEXT("S_YRBeastBark"), TEXT("S_YRBeastPant"), TEXT("S_YRBeastClaws"), TEXT("S_YRBeastMumble"), TEXT("S_YRBeastRip"),
		TEXT("S_YRBeastShriek"), TEXT("S_YRBeastSteps"), TEXT("S_YRBeastGrin"), TEXT("S_YRBeastThump"), TEXT("S_YRBlackout"),
		TEXT("S_YRBeastMoan"), TEXT("S_YRBeastScratch"), TEXT("S_YRBeastHorn"), TEXT("S_YRBeastSplash"), TEXT("S_YRBeastSkitter"), TEXT("S_YRBeastFlutter")})
		Named.Add(Name, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/Audio/%s.%s"), *Root, Name, Name), nullptr, LOAD_Quiet));
	Several();
}

UMaterialInterface* UYRMaterialLibrary::Body(yr::mesh::Surface S) const
{
	const TObjectPtr<UMaterialInterface>* M = Bodies.Find(static_cast<int32>(S));
	return M ? M->Get() : nullptr;
}

UMaterialInterface* UYRMaterialLibrary::Get(yr::mesh::Surface S) const
{
	const int32 K = static_cast<int32>(S);
	return Surfaces.IsValidIndex(K) ? Surfaces[K].Get() : nullptr;
}
