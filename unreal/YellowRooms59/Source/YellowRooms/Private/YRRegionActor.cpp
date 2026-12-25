#include "YRRegionActor.h"

#include "Async/ParallelFor.h"
#include "ProceduralMeshComponent.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRSettings.h"
#include "YRUpload.h"
#include "Core/YRExit.h"

namespace
{
	using yr::mesh::Surface;

	using namespace YRUpload;
}

AYRRegionActor::AYRRegionActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	Surfaces = MakeMesh(this, TEXT("Surfaces"), Root);
	Moving = MakeMesh(this, TEXT("Moving"), Root);
	EdgeEast = MakeMesh(this, TEXT("EdgeEast"), Root);
	EdgeSouth = MakeMesh(this, TEXT("EdgeSouth"), Root);
	Door = MakeMesh(this, TEXT("Door"), Root);
	Pad = MakeMesh(this, TEXT("Pad"), Root);
	Pad->SetCastShadow(false);
	Collision = MakeCollision(this, TEXT("Collision"), Root);
	MovingCollision = MakeCollision(this, TEXT("MovingCollision"), Moving);
	EdgeEastCollision = MakeCollision(this, TEXT("EdgeEastCollision"), Root);
	EdgeSouthCollision = MakeCollision(this, TEXT("EdgeSouthCollision"), Root);
	DoorCollision = MakeCollision(this, TEXT("DoorCollision"), Root);
}

int32 AYRRegionActor::NumCollisionBoxes() const
{
	return Collision->NumBoxes() + MovingCollision->NumBoxes() + EdgeEastCollision->NumBoxes() + EdgeSouthCollision->NumBoxes();
}

int32 AYRRegionActor::NumOwnedComponents() const
{
	TInlineComponentArray<UActorComponent*> Comps(this);
	return Comps.Num();
}

void AYRRegionActor::Upload(UProceduralMeshComponent* Mesh, const yr::mesh::Piece& Piece, UYRMaterialLibrary* Library, bool bKeepLens)
{
	TArray<int32> Shown;
	TArray<UMaterialInterface*> Materials;
	for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
	{
		UMaterialInterface* Material = Library ? Library->Get(static_cast<Surface>(S)) : nullptr;
		if (Piece.surf[static_cast<size_t>(S)].Empty() || !CanShow(S, Material)) { Mesh->ClearMeshSection(S); continue; }
		Shown.Add(S);
		Materials.Add(Material);
	}
	// a hall with cars in it has 90,000 corners: turned into the engine's form side by side
	TArray<FSection> Sections;
	Sections.SetNum(Shown.Num());
	const bool bFlip = UYRSettings::Get().bFlipWinding;
	ParallelFor(Shown.Num(), [&](int32 K) { ToSection(Piece.surf[static_cast<size_t>(Shown[K])], Sections[K], false, bFlip); });
	for (int32 K = 0; K < Shown.Num(); ++K)
	{
		const int32 S = Shown[K];
		FSection& Sec = Sections[K];
		ShowSection(Mesh, S, Sec, Materials[K]);
		if (bKeepLens && S == static_cast<int32>(LensSurface))
		{
			Lens = Piece.surf[static_cast<size_t>(S)];
			LensVerts = MoveTemp(Sec.V); LensNormals = MoveTemp(Sec.N);
			LensUV0 = MoveTemp(Sec.UV0); LensUV1 = MoveTemp(Sec.UV1);
		}
	}
}

void AYRRegionActor::Build(const yr::World& World, int32 InRegion, UYRMaterialLibrary* Library)
{
	++BuildCount;
	Region = InRegion;
	Lib = Library;
	const yr::mesh::RegionBuild B = yr::mesh::BuildRegion(World, Region);
	BuiltVersion = B.version;

	Lens.Clear();
	LensVerts.Reset(); LensNormals.Reset(); LensUV0.Reset(); LensUV1.Reset();
	LensSurface = B.lens;
	LensRefs = B.lenses;
	LastBrightness.Reset();
	Upload(Surfaces, B.main, Library, true);
	Collision->SetBoxes(B.main.collision);

	Upload(Moving, B.moving, Library, false);
	MovingCollision->SetBoxes(B.moving.collision);
	Moving->SetRelativeLocation(FVector::ZeroVector);
	if (World.Region(Region).hasMotion) UpdateMotion(World.Region(Region));

	Door->ClearAllMeshSections();
	Pad->ClearAllMeshSections();
	DoorCollision->ClearBoxes();
	if (yr::HasExit(World) && World.exit.region == Region)
	{
		ShowDoor(World);
		SwingDoor(World.exit.open ? 1.0 : 0.0);
		yr::mesh::PadLook Look;
		if (World.exit.open) Look.lamp = yr::mesh::PadLamp::Open;
		ShowPad(World, Look);
	}

	// stand-ins are rebuilt against the neighbours' current walls; the manager decides visibility
	for (int32 Side = 0; Side < 2; ++Side)
	{
		EdgeOwnerIndex[Side] = -2; // force
		BuildEdge(World, Side);
	}
}

void AYRRegionActor::UpdateMotion(const yr::RegionState& Reg)
{
	if (!Reg.hasMotion) return;
	Moving->SetRelativeLocation(FVector(Reg.motion.dx * Reg.motion.progress * YRConv::M, Reg.motion.dz * Reg.motion.progress * YRConv::M, 0));
}

void AYRRegionActor::ShowDoor(const yr::World& World)
{
	const yr::mesh::ExitLeaf Leaf = yr::mesh::BuildExitLeaf(World);
	Upload(Door, Leaf.piece, Lib, false);
	Door->SetRelativeLocation(YRConv::ToUE(Leaf.x, Leaf.z));
	DoorTurn = Leaf.swing * yr::mesh::kExitSwingDeg; // from +x towards +z is from X towards Y: a positive yaw
	DoorCollision->SetBoxes({Leaf.shut});
}

void AYRRegionActor::ShowPad(const yr::World& World, const yr::mesh::PadLook& Look)
{
	Upload(Pad, yr::mesh::BuildExitPad(World, Look), Lib, false);
}

void AYRRegionActor::SwingDoor(double Open)
{
	Door->SetRelativeRotation(FRotator(0.0, DoorTurn * Open, 0.0));
	// it cannot be walked through while it is still in the way
	DoorCollision->SetSolid(Open < 0.7);
}

void AYRRegionActor::SetFixtureBrightness(const TArray<float>& Brightness)
{
	if (LensRefs.empty() || Lens.Empty()) return;
	if (Brightness == LastBrightness) return;
	LastBrightness = Brightness;
	std::vector<float> V(Brightness.GetData(), Brightness.GetData() + Brightness.Num());
	yr::mesh::SetLensBrightness(Lens, LensRefs, V);
	TArray<FLinearColor> Now;
	Colours(Lens, Now);
	Surfaces->UpdateMeshSection_LinearColor(static_cast<int32>(LensSurface), LensVerts, LensNormals, LensUV0, LensUV1, TArray<FVector2D>(), TArray<FVector2D>(), Now, TArray<FProcMeshTangent>(), false);
}

void AYRRegionActor::BuildEdge(const yr::World& World, int32 Side)
{
	if (Side < 0 || Side > 1 || Region < 0) return;
	const int32 OwnerRegion = yr::EdgeOwner(World, Region, Side);
	EdgeOwnerIndex[Side] = OwnerRegion;
	EdgeVersion[Side] = OwnerRegion >= 0 ? World.Region(OwnerRegion).version : 0;
	const yr::mesh::Piece P = OwnerRegion >= 0 ? yr::mesh::BuildEdge(World, Region, Side) : yr::mesh::Piece();
	Upload(EdgeMesh(Side), P, Lib, false);
	EdgeCollision(Side)->SetBoxes(P.collision);
	SetEdgeActive(Side, bEdgeActive[Side]);
}

void AYRRegionActor::SetEdgeActive(int32 Side, bool bActive)
{
	if (Side < 0 || Side > 1) return;
	bEdgeActive[Side] = bActive;
	UProceduralMeshComponent* M = EdgeMesh(Side);
	if (M->IsVisible() != bActive) M->SetVisibility(bActive);
	// box collision exists the moment it is created, so the stand-in can hand over to its owner in
	// the same frame: never both solid, never neither
	EdgeCollision(Side)->SetSolid(bActive);
}

bool AYRRegionActor::EdgeStale(const yr::World& World, int32 Side) const
{
	if (Side < 0 || Side > 1) return false;
	const int32 OwnerRegion = yr::EdgeOwner(World, Region, Side);
	if (OwnerRegion != EdgeOwnerIndex[Side]) return true;
	return OwnerRegion >= 0 && World.Region(OwnerRegion).version != EdgeVersion[Side];
}

void AYRRegionActor::Park()
{
	// a stale shape must never block the player
	for (UYRCollisionSet* C : {Collision.Get(), MovingCollision.Get(), EdgeEastCollision.Get(), EdgeSouthCollision.Get(), DoorCollision.Get()})
		if (C) C->ClearBoxes();
	if (Door) Door->ClearAllMeshSections();
	if (Pad) Pad->ClearAllMeshSections();
	BuiltVersion = 0;
	Region = -1;
}
