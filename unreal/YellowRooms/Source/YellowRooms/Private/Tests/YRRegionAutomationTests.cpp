// In-engine tests of the region actor's lifecycle, collision readiness and boundary stand-ins
// (Phase 2a). They need the engine (a transient game world with a physics scene); they cannot run
// in the standalone core build. Run: Session Frontend > Automation, filter "YellowRooms", or
//   UnrealEditor-Cmd YellowRooms.uproject -ExecCmds="Automation RunTests YellowRooms" -unattended -nullrhi
#include "Misc/AutomationTest.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UObject/UObjectHash.h"
#include "YRConvert.h"
#include "YRMaterials.h"
#include "YRRegionActor.h"
#include "ProceduralMeshComponent.h"
#include "Core/YRGenerate.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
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

	bool Trace(UWorld* World, const FVector& A, const FVector& B, FHitResult& Hit)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(YRAutomation), true);
		return World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRRegionRebuildLifecycleTest, "YellowRooms.Region.RebuildLifecycle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRRegionRebuildLifecycleTest::RunTest(const FString& Parameters)
{
	// Rebuilding the same region over and over (as commits do) must neither collide on component
	// names, nor leave components behind, nor leak them after garbage collection.
	FYRTestWorld TW;
	yr::StartInfo S;
	const yr::World& W = StartWorld(&S);
	UYRMaterials* Mats = NewObject<UYRMaterials>(TW.World);
	Mats->Init(1);
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	const int32 Region = yr::RegionIndexAt(S.x, S.z);
	int32 FirstCount = -1;
	for (int32 K = 0; K < 30; ++K)
	{
		A->Build(W, Region, Mats, (K % 2) == 0);
		TInlineComponentArray<UActorComponent*> Comps(A);
		TSet<FName> Names;
		for (UActorComponent* C : Comps)
		{
			TestFalse(TEXT("no component of the current build is being destroyed"), C->IsBeingDestroyed());
			bool bDup = false;
			Names.Add(C->GetFName(), &bDup);
			TestFalse(*FString::Printf(TEXT("component name %s unique"), *C->GetName()), bDup);
		}
		if (FirstCount < 0) FirstCount = A->LiveComponentCount();
		TestEqual(TEXT("same number of components after every rebuild"), A->LiveComponentCount(), FirstCount);
		TestEqual(TEXT("owned components = built ones + root"), Comps.Num(), A->LiveComponentCount() + 1);
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	int32 Remaining = 0;
	ForEachObjectWithOuter(A, [&](UObject* O) { if (O->IsA<UProceduralMeshComponent>() && IsValid(O)) ++Remaining; }, false);
	int32 Live = 0;
	TInlineComponentArray<UProceduralMeshComponent*> Pm(A);
	Live = Pm.Num();
	TestEqual(TEXT("no procedural mesh components outlive their build"), Remaining, Live);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRRegionSyncCollisionTest, "YellowRooms.Region.SyncCollisionReady", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRRegionSyncCollisionTest::RunTest(const FString& Parameters)
{
	// A region built with synchronous collision blocks a trace at once, without any tick: this is
	// what spawning, seam crossings and loads rely on.
	FYRTestWorld TW;
	yr::StartInfo S;
	const yr::World& W = StartWorld(&S);
	UYRMaterials* Mats = NewObject<UYRMaterials>(TW.World);
	Mats->Init(1);
	AYRRegionActor* A = TW.World->SpawnActor<AYRRegionActor>();
	const int32 Region = yr::RegionIndexAt(S.x, S.z);
	A->Build(W, Region, Mats, true);
	FHitResult Hit;
	const FVector Over = YRConv::ToUE(S.x, S.z, 1.0);
	TestTrue(TEXT("floor under the start blocks at once"), Trace(TW.World, Over, Over - FVector(0, 0, 200), Hit));
	// a wall of the region: cross it at mid length, 1.2 m up
	const yr::RegionContent& C = W.Region(Region).content;
	bool bTried = false;
	for (const yr::Wall& Wl : C.walls)
	{
		if (Wl.Length() < 1.0) continue;
		const bool Hx = Wl.z0 == Wl.z1;
		const double Mx = (Wl.x0 + Wl.x1) / 2, Mz = (Wl.z0 + Wl.z1) / 2;
		const FVector P0 = Hx ? YRConv::ToUE(Mx, Mz - 0.5, 1.2) : YRConv::ToUE(Mx - 0.5, Mz, 1.2);
		const FVector P1 = Hx ? YRConv::ToUE(Mx, Mz + 0.5, 1.2) : YRConv::ToUE(Mx + 0.5, Mz, 1.2);
		TestTrue(TEXT("a wall blocks at once"), Trace(TW.World, P0, P1, Hit));
		bTried = true;
		break;
	}
	TestTrue(TEXT("the start region has a wall to test"), bTried);
	A->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRRegionEdgeStandInTest, "YellowRooms.Region.EdgeStandIn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRRegionEdgeStandInTest::RunTest(const FString& Parameters)
{
	// A region whose east neighbour is not built shows and collides with that neighbour's boundary
	// walls through its stand-in; switched off, the stand-in neither shows nor blocks.
	FYRTestWorld TW;
	const yr::World& W = StartWorld();
	UYRMaterials* Mats = NewObject<UYRMaterials>(TW.World);
	Mats->Init(1);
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
	A->Build(W, Region, Mats, true);
	const double Mz = (Probe.z0 + Probe.z1) / 2;
	const FVector P0 = YRConv::ToUE(Probe.x0 - 0.5, Mz, 1.2), P1 = YRConv::ToUE(Probe.x0 + 0.5, Mz, 1.2);
	FHitResult Hit;
	A->SetEdgeActive(0, true);
	const bool bHit = Trace(TW.World, P0, P1, Hit);
	TestTrue(TEXT("stand-in blocks while the owner is not built"), bHit);
	if (bHit && Hit.GetComponent()) TestTrue(TEXT("the hit is the stand-in"), Hit.GetComponent()->GetName().StartsWith(TEXT("EdgeEast")));
	A->SetEdgeActive(0, false);
	TestFalse(TEXT("stand-in switched off does not block"), Trace(TW.World, P0, P1, Hit));
	A->Destroy();
	return true;
}

#endif
