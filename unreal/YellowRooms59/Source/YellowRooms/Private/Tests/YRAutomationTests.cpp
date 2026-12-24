// In-engine tests of the UE 5.9 game layer. They need the engine (a transient game world with a
// physics scene) and cannot run in the standalone builds under Tests/Core. Run:
//   UnrealEditor-Cmd YellowRooms.uproject -ExecCmds="Automation RunTests YellowRooms;Quit" -unattended -nullrhi
// or Session Frontend > Automation, filter "YellowRooms".
#include "Misc/AutomationTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectHash.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRDriftLevel.h"
#include "YRHotelLevel.h"
#include "YRMallLevel.h"
#include "YRSuburbLevel.h"
#include "YRPipeLevel.h"
#include "YRPoolsLevel.h"
#include "YRCourtLevel.h"
#include "YRSchoolLevel.h"
#include "YRRegionActor.h"
#include "YRSaveGame.h"
#include "YRSeamCorridor.h"
#include "YRStageLevel.h"
#include "Core/YRExit.h"
#include "Core/YRGenerate.h"
#include "Core/YRSeam.h"
#include "Mesh/YRHotelMesh.h"
#include "Mesh/YRMallMesh.h"
#include "Mesh/YRPoolsMesh.h"
#include "Mesh/YRCourtMesh.h"
#include "Mesh/YRSuburbMesh.h"
#include "Mesh/YRRegionMesh.h"
#include "Mesh/YRSchoolMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags kFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A transient game world (physics scene included), destroyed with the helper. */
	struct FYRTestWorld
	{
		UWorld* World = nullptr;
		FYRTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("YRAutomationWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
		}
		~FYRTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	const yr::World& StartWorld(yr::StartInfo* OutStart = nullptr)
	{
		static yr::World W;
		static yr::StartInfo S;
		static bool bBuilt = false;
		if (!bBuilt) bBuilt = yr::BuildStartingWorld(W, 20190513, S);
		if (OutStart) *OutStart = S;
		return W;
	}

	bool TraceHit(UWorld* World, const FVector& A, const FVector& B, FHitResult& Hit)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(YRAutomation), true);
		return World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q);
	}

	UYRMaterialLibrary* Library(UWorld* World, yr::Layout Layout = yr::Layout::Partitions)
	{
		UYRMaterialLibrary* L = NewObject<UYRMaterialLibrary>(World);
		L->Load(Layout); // stand-ins if the assets are not imported: the tests do not depend on them
		return L;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRRebuildLifecycleTest, "YellowRooms.Region.RebuildLifecycle", kFlags)
bool FYRRebuildLifecycleTest::RunTest(const FString& Parameters)
{
	// Rebuilding a region over and over (as commits do) keeps exactly the same components: nothing
	// is created, renamed or left pending kill.
	FYRTestWorld TW;
	yr::StartInfo S;
	const yr::World& W = StartWorld(&S);
	UYRMaterialLibrary* Lib = Library(TW.World);
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	const int32 Region = yr::RegionIndexAt(S.x, S.z);
	const int32 Owned = A->NumOwnedComponents();
	TSet<FName> First;
	{
		TInlineComponentArray<UActorComponent*> Comps(A);
		for (UActorComponent* C : Comps) First.Add(C->GetFName());
	}
	for (int32 K = 0; K < 30; ++K)
	{
		A->Build(W, (K % 3 == 2) ? (Region + 1) % (yr::kRN * yr::kRN) : Region, Lib);
		TInlineComponentArray<UActorComponent*> Comps(A);
		TestEqual(TEXT("component count fixed"), Comps.Num(), Owned);
		for (UActorComponent* C : Comps)
		{
			TestFalse(TEXT("no component being destroyed"), C->IsBeingDestroyed());
			TestTrue(*FString::Printf(TEXT("component %s existed from the start"), *C->GetName()), First.Contains(C->GetFName()));
		}
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	int32 Stray = 0;
	ForEachObjectWithOuter(A, [&](UObject* O) { if (O->IsA<UActorComponent>() && !First.Contains(O->GetFName())) ++Stray; }, false);
	TestEqual(TEXT("no stray components after GC"), Stray, 0);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRCollisionImmediateTest, "YellowRooms.Region.CollisionImmediate", kFlags)
bool FYRCollisionImmediateTest::RunTest(const FString& Parameters)
{
	// A built region blocks traces at once, without a tick or a cook: floor, a wall, the ceiling.
	FYRTestWorld TW;
	yr::StartInfo S;
	const yr::World& W = StartWorld(&S);
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	const int32 Region = yr::RegionIndexAt(S.x, S.z);
	A->Build(W, Region, Library(TW.World));
	FHitResult Hit;
	const FVector Over = YRConv::ToUE(S.x, S.z, 1.0);
	TestTrue(TEXT("floor under the start blocks"), TraceHit(TW.World, Over, Over - FVector(0, 0, 200), Hit));
	TestTrue(TEXT("floor hit at z = 0"), FMath::Abs(Hit.ImpactPoint.Z) < 1.0);
	TestTrue(TEXT("ceiling above the start blocks"), TraceHit(TW.World, Over, Over + FVector(0, 0, 300), Hit));
	bool bTried = false;
	for (const yr::Wall& Wl : W.Region(Region).content.walls)
	{
		if (Wl.Length() < 1.0) continue;
		const bool Hx = Wl.z0 == Wl.z1;
		const double Mx = (Wl.x0 + Wl.x1) / 2, Mz = (Wl.z0 + Wl.z1) / 2;
		const FVector P0 = Hx ? YRConv::ToUE(Mx, Mz - 0.5, 1.2) : YRConv::ToUE(Mx - 0.5, Mz, 1.2);
		const FVector P1 = Hx ? YRConv::ToUE(Mx, Mz + 0.5, 1.2) : YRConv::ToUE(Mx + 0.5, Mz, 1.2);
		TestTrue(TEXT("a wall blocks"), TraceHit(TW.World, P0, P1, Hit));
		bTried = true;
		break;
	}
	TestTrue(TEXT("the start region has a wall to test"), bTried);
	const yr::mesh::RegionBuild B = yr::mesh::BuildRegion(W, Region);
	TestEqual(TEXT("one physics box per core box"), A->NumCollisionBoxes() >= static_cast<int32>(B.main.collision.size()), true);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRLevelOneRegionTest, "YellowRooms.Region.LevelOne", kFlags)
bool FYRLevelOneRegionTest::RunTest(const FString& Parameters)
{
	// Level 1 through the same actors: floor and a higher slab block, and an actor that showed Level 0
	// can be reused for Level 1 (as after loading a save) without keeping anything of it.
	FYRTestWorld TW;
	yr::World W;
	yr::StartInfo S;
	if (!TestTrue(TEXT("Level 1 builds"), yr::BuildStartingWorld(W, 20190513, S, yr::Level1()))) return false;
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	yr::StartInfo Zero;
	const yr::World& W0 = StartWorld(&Zero);
	A->Build(W0, yr::RegionIndexAt(Zero.x, Zero.z), Library(TW.World));
	const int32 Region = W.RegionAt(S.x, S.z);
	A->Build(W, Region, Library(TW.World, yr::Layout::Bays));
	const yr::mesh::RegionBuild B = yr::mesh::BuildRegion(W, Region);
	UProceduralMeshComponent* Shown = nullptr;
	TInlineComponentArray<UProceduralMeshComponent*> Meshes(A);
	for (UProceduralMeshComponent* M : Meshes) if (M->GetName() == TEXT("Surfaces")) Shown = M;
	if (!TestNotNull(TEXT("surface mesh"), Shown)) return false;
	for (int32 K = 0; K < yr::mesh::kSurfaces; ++K)
	{
		const FProcMeshSection* Section = Shown->GetProcMeshSection(K);
		const int32 Have = Section ? Section->ProcVertexBuffer.Num() : 0;
		TestEqual(*FString::Printf(TEXT("vertices of %s"), UTF8_TO_TCHAR(yr::mesh::SurfaceName(static_cast<yr::mesh::Surface>(K)))), Have, static_cast<int32>(B.main.surf[static_cast<size_t>(K)].Verts()));
	}
	TArray<float> Dark;
	Dark.Init(0.f, static_cast<int32>(B.lenses.size()));
	A->SetFixtureBrightness(Dark); // the tubes' own section, not the troffers'
	if (const FProcMeshSection* Lens = Shown->GetProcMeshSection(static_cast<int32>(B.lens)); Lens && Lens->ProcVertexBuffer.Num() > 0)
		TestEqual(TEXT("tube switched off"), static_cast<int32>(Lens->ProcVertexBuffer[0].Color.R), 0);
	FHitResult Hit;
	const FVector Over = YRConv::ToUE(S.x, S.z, 1.0);
	TestTrue(TEXT("floor under the start blocks"), TraceHit(TW.World, Over, Over - FVector(0, 0, 200), Hit));
	TestTrue(TEXT("slab above the start blocks"), TraceHit(TW.World, Over, Over + FVector(0, 0, 400), Hit));
	TestTrue(TEXT("slab at the level's height"), FMath::Abs(Hit.ImpactPoint.Z - yr::LevelOf(W).height * YRConv::M) < 1.0);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRWayOutTest, "YellowRooms.Region.WayOut", kFlags)
bool FYRWayOutTest::RunTest(const FString& Parameters)
{
	// Level 1's way out: solid while shut and while its leaf still fills the doorway, then open as far
	// as the dark behind it; an actor used for another region afterwards keeps nothing of it.
	FYRTestWorld TW;
	yr::World W;
	yr::StartInfo S;
	if (!TestTrue(TEXT("Level 1 builds"), yr::BuildStartingWorld(W, 20190513, S, yr::Level1()) && yr::HasExit(W))) return false;
	UYRMaterialLibrary* Lib = Library(TW.World, yr::Layout::Bays);
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	const yr::ExitDoor E = yr::ExitDoorOf(W);
	const FVector Before = YRConv::ToUE(E.x + E.nx * 0.8, E.z, 1.2), Behind = YRConv::ToUE(E.x - E.nx * 1.8, E.z, 1.2);
	FHitResult Hit;
	const auto Depth = [&]() { return (E.x * YRConv::M - Hit.ImpactPoint.X) * E.nx; };
	A->Build(W, W.exit.region, Lib);
	TestTrue(TEXT("shut: blocks"), TraceHit(TW.World, Before, Behind, Hit));
	TestTrue(TEXT("shut: at the wall"), FMath::Abs(Depth()) < 1.0);
	for (const char Ch : yr::ColumnText(yr::ExitCode(W)))
		yr::PressExitKey(W, Ch >= 'A' ? Ch - 'A' : yr::exitpad::kDigit0 + Ch - '0');
	TestTrue(TEXT("the number opens it"), yr::PressExitKey(W, yr::exitpad::kEnterKey) == yr::PadReply::Open);
	A->Build(W, W.exit.region, Lib);
	A->SwingDoor(0.0);
	TestTrue(TEXT("leaf in the doorway: blocks"), TraceHit(TW.World, Before, Behind, Hit));
	TestTrue(TEXT("leaf in the doorway: at the wall"), FMath::Abs(Depth()) < 1.0);
	A->SwingDoor(1.0);
	TestTrue(TEXT("open: the back of the dark"), TraceHit(TW.World, Before, Behind, Hit));
	TestTrue(TEXT("open: as deep as built"), FMath::Abs(Depth() - yr::exitdoor::kDepth * YRConv::M) < 1.0);
	UProceduralMeshComponent* Leaf = nullptr;
	TInlineComponentArray<UProceduralMeshComponent*> Meshes(A);
	for (UProceduralMeshComponent* M : Meshes) if (M->GetName() == TEXT("Door")) Leaf = M;
	if (!TestNotNull(TEXT("door mesh"), Leaf)) return false;
	const int32 Steel = static_cast<int32>(yr::mesh::Surface::Metal);
	TestTrue(TEXT("the leaf is there"), Leaf->GetProcMeshSection(Steel) && Leaf->GetProcMeshSection(Steel)->ProcVertexBuffer.Num() > 0);
	A->Build(W, W.exit.region == 0 ? 1 : 0, Lib);
	TestTrue(TEXT("and gone from another region"), !Leaf->GetProcMeshSection(Steel) || Leaf->GetProcMeshSection(Steel)->ProcVertexBuffer.Num() == 0);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRPlanChunkTest, "YellowRooms.Plan.Chunk", kFlags)
bool FYRPlanChunkTest::RunTest(const FString& Parameters)
{
	// Each of the later levels: the chunk of its start is solid the moment it is shown, its walls stand where the
	// plan has them (at any angle), showing it again changes no component, and a parked chunk leaves nothing behind.
	FYRTestWorld T;
	for (const FYRPlanKind& Kind : YRPlanKinds())
	{
		if (Kind.Layout == yr::Layout::Drift || yr::mesh::OwnLight(Kind.Layout)) continue; // these have no plan: YellowRooms.Drift, YellowRooms.Stage
		const auto Say = [&Kind](const TCHAR* What) { return FString(Kind.Name) + TEXT(": ") + What; };
		const FYRMapPtr Made = Kind.LayOut(20190513);
		if (!TestTrue(Say(TEXT("laid out")), Made.IsValid())) return false;
		UYRPlanLevel* Level = NewObject<UYRPlanLevel>(T.World, Kind.Class());
		Level->Take(Made);
		const yr::plan::Plan& Map = *Level->GetMap();
		yr::plan::P2 Eye;
		YRConv::FromUE(Level->StartLocation(), Eye.x, Eye.z);
		const int32 Chunk = Map.ChunkOf(Map.FloorAt(Eye));
		AYRPlanChunk* A = T.World->SpawnActor<AYRPlanChunk>();
		A->Show(Level->BuildChunk(Chunk), Library(T.World, Kind.Layout));
		const int32 Components = A->NumOwnedComponents(), Boxes = A->NumCollisionBoxes();
		TestTrue(Say(TEXT("has collision")), Boxes > 4);

		int32 Asked = 0, Right = 0;
		for (int32 K = 0; K < 72; ++K)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * K / 72;
			const yr::plan::P2 Dir{FMath::Cos(Angle), FMath::Sin(Angle)};
			const double To = Map.Ray(Eye, Dir, 9.0);
			// only walls of this chunk; what stands before them may stop a trace sooner (the plan's rays do not see it)
			if (To >= 8.9 || Map.ChunkOf(Map.FloorAt(Eye + Dir * (To - 0.05))) != Chunk) continue;
			++Asked;
			FHitResult Hit;
			const FVector From = YRConv::ToUE(Eye.x, Eye.z, 1.9);
			if (!TraceHit(T.World, From, YRConv::ToUE(Eye.x + Dir.x * (To + 0.2), Eye.z + Dir.z * (To + 0.2), 1.9), Hit)) continue;
			if ((Hit.ImpactPoint - From).Size2D() < To * YRConv::M + 3.0) ++Right;
		}
		TestTrue(Say(TEXT("walls all round were asked for")), Asked > 15);
		TestEqual(Say(TEXT("every wall stops a trace no later than the plan says")), Right, Asked);

		A->Show(Level->BuildChunk(Chunk), Library(T.World, Kind.Layout));
		TestEqual(Say(TEXT("components after a rebuild")), A->NumOwnedComponents(), Components);
		TestEqual(Say(TEXT("boxes after a rebuild")), A->NumCollisionBoxes(), Boxes);
		A->Park();
		TestEqual(Say(TEXT("nothing solid once parked")), A->NumCollisionBoxes(), 0);
		A->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRDriftTest, "YellowRooms.Drift", kFlags)
bool FYRDriftTest::RunTest(const FString& Parameters)
{
	// Level 0.5: the pawn's eye is where the walker's is, whichever way is down; a save brings back the same stance.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRDriftLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 0.5 is laid out"), Made.IsValid())) return false;
	FYRDriftMap& Drift = UYRDriftLevel::In(Made);
	TestEqual(TEXT("a mesh for every cell"), static_cast<int32>(Drift.Built.size()), Drift.Cells.Count());
	yr::drift::Walker Walker;
	int32 Tried = 0;
	for (const yr::drift::Picture& P : Drift.Level.pictures)
	{
		// where it is whole from, as one stands there
		yr::drift::Pose3 Stand;
		Stand.down = yr::drift::Opposite(P.eye.y);
		Stand.feet = P.eye.o + yr::drift::DirOf(Stand.down) * yr::drift::kEye;
		Stand.yaw = 0.7;
		Walker.Put(Stand);
		for (int32 K = 0; K < 30; ++K) Walker.Step(Drift.Level, yr::drift::Wish(), 1.0 / 60.0);
		UYRSaveGame* Kept = NewObject<UYRSaveGame>(T.World);
		UYRDriftLevel::Pack(Drift.Level, Walker, *Kept);
		yr::drift::Walker Back;
		TestTrue(TEXT("a save of this map fits it"), UYRDriftLevel::Unpack(*Kept, Drift.Level, Back));
		TestTrue(TEXT("the eye is back where it was"), Length(Back.EyeAtRest() - Walker.EyeAtRest()) < 0.01);
		TestTrue(TEXT("it looks the same way"), Length(Back.LookAtRest() - Walker.LookAtRest()) < 0.001);
		const FVector F(Back.Forward().x, Back.Forward().z, Back.Forward().y), U(Back.Up().x, Back.Up().z, Back.Up().y);
		const FRotator R = FRotationMatrix::MakeFromXZ(F, U).Rotator();
		TestTrue(TEXT("the camera looks where the walker does"), R.Vector().Equals(F, 0.001));
		TestTrue(TEXT("and is the same way up"), R.RotateVector(FVector(0, 0, 1)).Equals(U, 0.001));
		Kept->MapPrint ^= 1;
		TestFalse(TEXT("a save of another map does not fit"), UYRDriftLevel::Unpack(*Kept, Drift.Level, Back));
		++Tried;
	}
	TestTrue(TEXT("there are several pictures"), Tried > 4);
	AYRDriftBlocks* Blocks = T.World->SpawnActor<AYRDriftBlocks>();
	Blocks->Begin(Drift.Cells.Count(), static_cast<int32>(Drift.Level.pictures.size()), Library(T.World, yr::Layout::Drift));
	Blocks->ShowCell(3, Drift.Built[3]);
	TestTrue(TEXT("a cell handed over is there"), Blocks->Has(3));
	TestEqual(TEXT("and only that one"), Blocks->NumShown(), 1);
	Blocks->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRSeamTest, "YellowRooms.Seam", kFlags)
bool FYRSeamTest::RunTest(const FString& Parameters)
{
	// Level 0's way out: one can walk in as far as it leads, and nowhere else.
	FYRTestWorld T;
	yr::World W = StartWorld();
	yr::ChooseSeam(W, 11);
	if (!TestTrue(TEXT("there is a way out"), yr::HasSeam(W))) return false;
	AYRSeamCorridor* Seam = T.World->SpawnActor<AYRSeamCorridor>();
	Seam->Build(W, Library(T.World));
	TestTrue(TEXT("has collision"), Seam->NumCollisionBoxes() > 3);
	const yr::SeamLine L = yr::SeamOf(W);
	const auto At = [&L](double Along, double Aside) { return YRConv::ToUE(L.x + L.dx * Along - L.dz * Aside, L.z + L.dz * Along + L.dx * Aside, 1.2); };
	FHitResult Hit;
	TestFalse(TEXT("open as far as one goes"), TraceHit(T.World, At(0.3, 0), At(yr::seam::kPast + 0.2, 0), Hit));
	for (double Along = 1.0; Along < yr::seam::kPast; Along += 1.5)
	{
		TestTrue(TEXT("closed on one side"), TraceHit(T.World, At(Along, 0), At(Along, 2.0), Hit));
		TestTrue(TEXT("closed on the other"), TraceHit(T.World, At(Along, 0), At(Along, -2.0), Hit));
	}
	Seam->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRInnDoorTest, "YellowRooms.Inn.Door", kFlags)
bool FYRInnDoorTest::RunTest(const FString& Parameters)
{
	// Level 3's dark door stops whoever comes while it is shut, and lets them through once it stands open.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRHotelLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 3 is laid out"), Made.IsValid())) return false;
	const yr::hotel::Level& Inn = UYRHotelLevel::In(Made);
	AYRPlanDoor* Door = T.World->SpawnActor<AYRPlanDoor>();
	Door->Build(yr::mesh::BuildHotelDoor(Inn), Library(T.World, yr::Layout::Inn));
	const yr::plan::P2 In{FMath::Cos(Inn.door.turn), FMath::Sin(Inn.door.turn)};
	const FVector P0 = YRConv::ToUE(Inn.door.x - In.x, Inn.door.z - In.z, 1.2), P1 = YRConv::ToUE(Inn.door.x + In.x, Inn.door.z + In.z, 1.2);
	FHitResult Hit;
	Door->Swing(0.0);
	TestTrue(TEXT("shut: blocks"), TraceHit(T.World, P0, P1, Hit));
	Door->Swing(1.0);
	TestFalse(TEXT("open: lets through"), TraceHit(T.World, P0, P1, Hit));
	Door->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRSchoolDoorTest, "YellowRooms.School.Door", kFlags)
bool FYRSchoolDoorTest::RunTest(const FString& Parameters)
{
	// Level 4's two shutters stop whoever comes while they are shut, and let them through once they stand open.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRSchoolLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 4 is laid out"), Made.IsValid())) return false;
	const yr::school::Level& School = UYRSchoolLevel::In(Made);
	AYRPlanDoor* Leaves[2];
	for (int32 K = 0; K < 2; ++K)
	{
		Leaves[K] = T.World->SpawnActor<AYRPlanDoor>();
		Leaves[K]->Build(yr::mesh::BuildSchoolDoor(School, K), Library(T.World, yr::Layout::School));
	}
	const yr::plan::P2 In{FMath::Cos(School.door.turn), FMath::Sin(School.door.turn)}, Across = yr::plan::Left(In);
	for (double Side : {-0.4, 0.4})
	{
		const FVector P0 = YRConv::ToUE(School.door.x - In.x + Across.x * Side, School.door.z - In.z + Across.z * Side, 1.2);
		const FVector P1 = YRConv::ToUE(School.door.x + In.x + Across.x * Side, School.door.z + In.z + Across.z * Side, 1.2);
		FHitResult Hit;
		for (AYRPlanDoor* Leaf : Leaves) Leaf->Swing(0.0);
		TestTrue(TEXT("shut: blocks"), TraceHit(T.World, P0, P1, Hit));
		for (AYRPlanDoor* Leaf : Leaves) Leaf->Swing(1.0);
		TestFalse(TEXT("open: lets through"), TraceHit(T.World, P0, P1, Hit));
	}
	for (AYRPlanDoor* Leaf : Leaves) Leaf->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRMallGateTest, "YellowRooms.Mall.Gate", kFlags)
bool FYRMallGateTest::RunTest(const FString& Parameters)
{
	// Level 5's gate stops whoever comes while it is bolted and lets them through once it stands open; what bars
	// the other ways stops them too, and not when it is hidden.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRMallLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 5 is laid out"), Made.IsValid())) return false;
	const yr::mall::Level& Mall = UYRMallLevel::In(Made);
	AYRPlanDoor* Leaves[2];
	for (int32 K = 0; K < 2; ++K)
	{
		Leaves[K] = T.World->SpawnActor<AYRPlanDoor>();
		Leaves[K]->Build(yr::mesh::BuildMallGate(Mall, K), Library(T.World, yr::Layout::Mall));
	}
	const yr::plan::P2 In{FMath::Cos(Mall.door.turn), FMath::Sin(Mall.door.turn)}, Across = yr::plan::Left(In);
	FHitResult Hit;
	for (double Side : {-0.5, 0.5})
	{
		const FVector P0 = YRConv::ToUE(Mall.door.x - In.x + Across.x * Side, Mall.door.z - In.z + Across.z * Side, 1.2);
		const FVector P1 = YRConv::ToUE(Mall.door.x + In.x + Across.x * Side, Mall.door.z + In.z + Across.z * Side, 1.2);
		for (AYRPlanDoor* Leaf : Leaves) Leaf->Swing(0.0);
		TestTrue(TEXT("bolted: blocks"), TraceHit(T.World, P0, P1, Hit));
		for (AYRPlanDoor* Leaf : Leaves) Leaf->Swing(1.0);
		TestFalse(TEXT("open: lets through"), TraceHit(T.World, P0, P1, Hit));
	}
	for (AYRPlanDoor* Leaf : Leaves) Leaf->Destroy();
	for (int32 K = 0; K < 3; ++K)
	{
		const yr::mesh::BarBuild Built = yr::mesh::BuildMallBar(Mall, static_cast<yr::mall::Bar>(K));
		yr::mesh::DoorLeaf Leaf;
		Leaf.piece = Built.piece;
		Leaf.shut = Built.solid;
		Leaf.x = Leaf.z = Leaf.swing = 0;
		AYRPlanDoor* Bar = T.World->SpawnActor<AYRPlanDoor>();
		Bar->Build(Leaf, Library(T.World, yr::Layout::Mall));
		const yr::mall::Opening& Way = K == 0 ? Mall.grille : Mall.shutOff[K - 1];
		const FVector P0 = YRConv::ToUE(Way.a.x - Way.n.x, Way.a.z - Way.n.z, 1.2), P1 = YRConv::ToUE(Way.b.x + Way.n.x, Way.b.z + Way.n.z, 1.2);
		TestTrue(TEXT("a bar blocks"), TraceHit(T.World, P0, P1, Hit));
		Bar->SetActorEnableCollision(false);
		TestFalse(TEXT("and not when it is gone"), TraceHit(T.World, P0, P1, Hit));
		Bar->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRSuburbDoorTest, "YellowRooms.Suburb.FrontDoors", kFlags)
bool FYRSuburbDoorTest::RunTest(const FString& Parameters)
{
	// Level 6's two front doors stop whoever comes while the latch is shut and let them through once they stand open.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRSuburbLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 6 is laid out"), Made.IsValid())) return false;
	const yr::suburb::Level& Estate = UYRSuburbLevel::In(Made);
	for (int32 K = 0; K < 2; ++K)
	{
		AYRPlanDoor* Door = T.World->SpawnActor<AYRPlanDoor>();
		Door->Build(yr::mesh::BuildSuburbDoor(Estate, K == 1), Library(T.World, yr::Layout::Suburb));
		const yr::suburb::DoorOut& At = K ? Estate.latch : Estate.door;
		const yr::plan::P2 In{FMath::Cos(At.turn), FMath::Sin(At.turn)};
		const FVector P0 = YRConv::ToUE(At.x - In.x, At.z - In.z, 1.2), P1 = YRConv::ToUE(At.x + In.x, At.z + In.z, 1.2);
		FHitResult Hit;
		Door->Swing(0.0);
		TestTrue(TEXT("shut: blocks"), TraceHit(T.World, P0, P1, Hit));
		Door->Swing(1.0);
		TestFalse(TEXT("open: lets through"), TraceHit(T.World, P0, P1, Hit));
		Door->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRPoolsGroundTest, "YellowRooms.Pools.Ground", kFlags)
bool FYRPoolsGroundTest::RunTest(const FString& Parameters)
{
	// Level 7's floors lie at different heights: what stops a fall is where the plan has them, under the water and down the steps that lead on.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRPoolsLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 7 is laid out"), Made.IsValid())) return false;
	const yr::pools::Level& Baths = UYRPoolsLevel::In(Made);
	const yr::plan::P2 Down{FMath::Cos(Baths.door.turn), FMath::Sin(Baths.door.turn)}, Door{Baths.door.x, Baths.door.z};
	AActor* Ground = T.World->SpawnActor<AActor>();
	UYRCollisionSet* Floor = NewObject<UYRCollisionSet>(Ground);
	Ground->SetRootComponent(Floor);
	Floor->RegisterComponent();
	Floor->SetTurnedBoxes(yr::mesh::PoolsGround(Baths));
	for (const yr::plan::P2 At : {yr::plan::P2{Baths.start.x, Baths.start.z}, Door - Down * 1.0, Door + Down * 1.0, Door + Down * 2.4})
	{
		const int32 Shape = Baths.map.FloorAt(At);
		if (!TestTrue(TEXT("there is floor"), Shape >= 0)) continue;
		AYRPlanChunk* Chunk = T.World->SpawnActor<AYRPlanChunk>();
		Chunk->Show(yr::mesh::BuildPoolsChunk(Baths, Baths.map.ChunkOf(Shape)), Library(T.World, yr::Layout::Pools));
		FHitResult Hit;
		TestTrue(TEXT("it carries"), TraceHit(T.World, YRConv::ToUE(At.x, At.z, 1.0), YRConv::ToUE(At.x, At.z, -4.0), Hit));
		TestTrue(TEXT("at its height"), FMath::Abs(Hit.ImpactPoint.Z - Baths.FloorHeight(At) * YRConv::M) < 1.0);
		Chunk->Destroy();
	}
	Ground->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRStageTest, "YellowRooms.Stage", kFlags)
bool FYRStageTest::RunTest(const FString& Parameters)
{
	// The levels that run by themselves: laid out with all that is seen at first; one stands where the stage says; a part
	// is shown once, moved without being made again, and taken down when nobody wants it; a save fits and brings it back.
	FYRTestWorld T;
	for (const FYRPlanKind& Kind : YRPlanKinds())
	{
		if (!yr::mesh::OwnLight(Kind.Layout)) continue;
		const auto Say = [&Kind](const TCHAR* What) { return FString(Kind.Name) + TEXT(": ") + What; };
		const FYRMapPtr Made = Kind.LayOut(20190513);
		if (!TestTrue(Say(TEXT("laid out")), Made.IsValid())) return false;
		FYRStageMap& Map = UYRStageLevel::In(Made);
		std::vector<yr::stage::Want> Wants;
		Map.Stage->Wanted(Wants);
		TestTrue(Say(TEXT("something is to be seen")), !Wants.empty());
		int32 Lacking = 0;
		for (const yr::stage::Want& W : Wants) Lacking += Map.Ready.count({W.part, Map.Stage->LookOf(W)}) == 0;
		TestEqual(Say(TEXT("all of it is ready")), Lacking, 0);

		UYRMaterialLibrary* Lib = Library(T.World, Kind.Layout);
		AYRStageParts* Parts = T.World->SpawnActor<AYRStageParts>();
		Parts->Begin(Lib);
		const yr::stage::Want First = Wants[0];
		const int32 Look = Map.Stage->LookOf(First);
		TestEqual(Say(TEXT("nothing is up")), Parts->LookOf(First.part, First.copy), -1);
		Parts->Show(First.part, First.copy, Look, FVector::ZeroVector, *Map.Ready[{First.part, Look}]);
		Parts->Place(First.part, First.copy, FVector(0, 0, 100), false, 1.0);
		TestEqual(Say(TEXT("now it is")), Parts->LookOf(First.part, First.copy), Look);
		Parts->Clear(1.0, 5.0);
		TestEqual(Say(TEXT("and stays while it is wanted")), Parts->NumShown(), 1);
		Parts->Clear(20.0, 5.0);
		TestEqual(Say(TEXT("no longer")), Parts->NumShown(), 0);
		Parts->Destroy();

		UYRStageLevel* Level = NewObject<UYRStageLevel>(T.World, Kind.Class());
		Level->Take(Made);
		const yr::stage::View V = Map.Stage->ViewNow();
		TestTrue(Say(TEXT("one begins where the stage says")), Level->StartLocation().Equals(YRConv::ToUE(V.eye.x, V.eye.z, V.eye.y), 0.1));
		UYRSaveGame* Save = NewObject<UYRSaveGame>(T.World);
		Level->Save(*Save);
		TestTrue(Say(TEXT("a save fits")), Level->Restore(*Save));
		Save->Kept.Pop();
		TestFalse(Say(TEXT("a broken one does not")), Level->Restore(*Save));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRCourtWindowsTest, "YellowRooms.Court.Windows", kFlags)
bool FYRCourtWindowsTest::RunTest(const FString& Parameters)
{
	// Level 13's windows come back from a save as they were, and nobody gets through one on foot: an open one stops what is as high as the player.
	FYRTestWorld T;
	const FYRMapPtr Made = UYRCourtLevel::LayOut(20190513);
	if (!TestTrue(TEXT("Level 13 is laid out"), Made.IsValid())) return false;
	const yr::court::Level& Court = UYRCourtLevel::In(Made);
	yr::court::Deeds Done;
	for (int32 K = 0; K < yr::court::kScenes; ++K) Done.how[static_cast<size_t>(K)] = yr::court::kHows[K] - 1;
	yr::court::State Now = yr::court::Begin(Court, Done), Back;
	TestTrue(TEXT("a save made before anything has stirred fits"), UYRCourtLevel::Unpack(Court, UYRCourtLevel::Pack(Now), Back) && !Back.stirred && Back.Right(Court) < 0);
	TestTrue(TEXT("the first climb stirs them"), yr::court::Stir(Court, Now));
	for (int32 K = 0; K < 3; ++K) for (int32 Yard = 0; Yard < static_cast<int32>(Court.yards.size()); ++Yard) yr::court::Draw(Court, Now, Yard);
	const TArray<int32> Kept = UYRCourtLevel::Pack(Now);
	TestTrue(TEXT("a save fits"), UYRCourtLevel::Unpack(Court, Kept, Back));
	TestTrue(TEXT("and says the same"), UYRCourtLevel::Pack(Back) == Kept && Back.Right(Court) == Now.Right(Court) && Back.lead == Now.lead);
	TArray<int32> Cut = Kept;
	Cut.Pop();
	TestFalse(TEXT("one of another map does not"), UYRCourtLevel::Unpack(Court, Cut, Back));

	const int32 Stage = Now.Right(Court);
	if (!TestTrue(TEXT("one leads out"), Stage >= 0)) return false;
	const yr::court::Bay& B = Court.bays[static_cast<size_t>(Court.stages[static_cast<size_t>(Stage)])];
	const yr::plan::P2 Before = B.at + B.n * 1.2, Behind = B.at - B.n * 1.2;
	const int32 Shape = Court.map.FloorAt(Before);
	if (!TestTrue(TEXT("there is floor before it"), Shape >= 0)) return false;
	for (int32 Chunk = 0; Chunk < static_cast<int32>(Court.map.chunks.size()); ++Chunk)
	{
		const yr::plan::Chunk& C = Court.map.chunks[static_cast<size_t>(Chunk)];
		if (B.at.x < C.x0 - 1.0 || B.at.x > C.x1 + 1.0 || B.at.z < C.z0 - 1.0 || B.at.z > C.z1 + 1.0) continue;
		T.World->SpawnActor<AYRPlanChunk>()->Show(yr::mesh::BuildCourtChunk(Court, Chunk), Library(T.World, yr::Layout::Court));
	}
	FHitResult Hit;
	TestTrue(TEXT("it stops a body"), TraceHit(T.World, YRConv::ToUE(Before.x, Before.z, 1.0), YRConv::ToUE(Behind.x, Behind.z, 1.0), Hit));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYREdgeStandInTest, "YellowRooms.Region.EdgeStandIn", kFlags)
bool FYREdgeStandInTest::RunTest(const FString& Parameters)
{
	// A region whose east neighbour is not built shows and collides with that neighbour's boundary
	// walls through its stand-in; switched off, the stand-in neither shows nor blocks.
	FYRTestWorld TW;
	const yr::World& W = StartWorld();
	int32 Region = -1;
	yr::Wall Probe;
	for (const yr::RegionState& R : W.regions)
	{
		for (const yr::Wall& Wl : yr::EdgeWalls(W, R.index, 0))
			if (Wl.Length() >= 1.0) { Region = R.index; Probe = Wl; break; }
		if (Region >= 0) break;
	}
	if (!TestTrue(TEXT("some region has an east boundary wall owned by its neighbour"), Region >= 0)) return false;
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	A->Build(W, Region, Library(TW.World));
	const double Mz = (Probe.z0 + Probe.z1) / 2;
	const FVector P0 = YRConv::ToUE(Probe.x0 - 0.5, Mz, 1.2), P1 = YRConv::ToUE(Probe.x0 + 0.5, Mz, 1.2);
	FHitResult Hit;
	A->SetEdgeActive(0, true);
	TestTrue(TEXT("active stand-in blocks"), TraceHit(TW.World, P0, P1, Hit));
	A->SetEdgeActive(0, false);
	TestFalse(TEXT("inactive stand-in does not block"), TraceHit(TW.World, P0, P1, Hit));
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRConvertTest, "YellowRooms.Core.Conversion", kFlags)
bool FYRConvertTest::RunTest(const FString& Parameters)
{
	// core yaw 0 faces -z; Unreal yaw -90 faces -Y (= core -z)
	TestTrue(TEXT("yaw 0 -> -90"), FMath::IsNearlyEqual(YRConv::YawToUE(0.0), -90.0, 1e-6));
	for (double Y = -3.0; Y <= 3.0; Y += 0.25)
	{
		const double Back = YRConv::YawFromUE(YRConv::YawToUE(Y));
		TestTrue(TEXT("yaw round trip"), FMath::IsNearlyEqual(FMath::Sin(Back), FMath::Sin(Y), 1e-9) && FMath::IsNearlyEqual(FMath::Cos(Back), FMath::Cos(Y), 1e-9));
	}
	double C[3], H[3];
	yr::mesh::EngineBox(yr::mesh::Box{1, 0, 2, 3, 2.75, 4}, C, H);
	const FVector Ctr(C[0], C[1], C[2]);
	TestTrue(TEXT("box centre matches ToUE"), Ctr.Equals(YRConv::ToUE(2, 3, 1.375), 1e-6));
	return true;
}

#endif
