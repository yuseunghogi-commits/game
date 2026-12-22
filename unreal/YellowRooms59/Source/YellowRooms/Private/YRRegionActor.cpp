#include "YRRegionActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRSettings.h"
#include "Core/YRExit.h"
#include "Engine/CollisionProfile.h"

bool AYRRegionActor::bUseLumenProxies = true;

namespace
{
	using yr::mesh::Surface;

	struct FSection
	{
		TArray<FVector> V, N;
		TArray<int32> I;
		TArray<FVector2D> UV0, UV1;
		TArray<FLinearColor> C;
	};

	/** A core-frame buffer as Unreal section arrays (centimetres, Unreal axes, winding reversed). */
	void ToSection(const yr::mesh::Buffer& In, FSection& Out)
	{
		const yr::mesh::Buffer B = yr::mesh::EngineFrame(In);
		const int32 Nv = static_cast<int32>(B.Verts());
		Out.V.SetNumUninitialized(Nv); Out.N.SetNumUninitialized(Nv);
		Out.UV0.SetNumUninitialized(Nv); Out.UV1.SetNumUninitialized(Nv); Out.C.SetNumUninitialized(Nv);
		for (int32 K = 0; K < Nv; ++K)
		{
			Out.V[K] = FVector(B.pos[K * 3], B.pos[K * 3 + 1], B.pos[K * 3 + 2]);
			Out.N[K] = FVector(B.nrm[K * 3], B.nrm[K * 3 + 1], B.nrm[K * 3 + 2]);
			Out.UV0[K] = FVector2D(B.uv0[K * 2], B.uv0[K * 2 + 1]);
			Out.UV1[K] = FVector2D(B.uv1[K * 2], B.uv1[K * 2 + 1]);
			Out.C[K] = FLinearColor(B.col[K * 4], B.col[K * 4 + 1], B.col[K * 4 + 2], B.col[K * 4 + 3]);
		}
		Out.I.SetNumUninitialized(static_cast<int32>(B.idx.size()));
		for (int32 K = 0; K < Out.I.Num(); ++K) Out.I[K] = static_cast<int32>(B.idx[static_cast<size_t>(K)]);
		if (UYRSettings::Get().bFlipWinding)
			for (int32 K = 0; K + 2 < Out.I.Num(); K += 3) Swap(Out.I[K + 1], Out.I[K + 2]);
	}

	UProceduralMeshComponent* MakeMesh(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UProceduralMeshComponent* C = Owner->CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		C->SetupAttachment(Parent);
		// render only: collision comes from the box sets
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		C->bUseComplexAsSimpleCollision = false;
		C->SetCanEverAffectNavigation(false);
		C->SetMobility(EComponentMobility::Movable);
		return C;
	}

	UYRCollisionSet* MakeCollision(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UYRCollisionSet* C = Owner->CreateDefaultSubobject<UYRCollisionSet>(Name);
		C->SetupAttachment(Parent);
		return C;
	}

	UInstancedStaticMeshComponent* MakeProxy(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UInstancedStaticMeshComponent* C = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->SetMobility(EComponentMobility::Movable);
		// not drawn, but part of the Lumen scene (distance fields and surface cache)
		C->SetHiddenInGame(true);
		C->bAffectIndirectLightingWhileHidden = true;
		C->bAffectDistanceFieldLighting = true;
		C->SetNumCustomDataFloats(1);
		return C;
	}

	void SetBoxInstance(TArray<FTransform>& Out, double X0, double Y0, double Z0, double X1, double Y1, double Z1)
	{
		// /Engine/BasicShapes/Cube: 100 cm, centred on its origin
		const yr::mesh::Box B{X0, Y0, Z0, X1, Y1, Z1};
		double C[3], H[3];
		yr::mesh::EngineBox(B, C, H);
		Out.Add(FTransform(FQuat::Identity, FVector(C[0], C[1], C[2]), FVector(H[0] / 50.0, H[1] / 50.0, FMath::Max(H[2] / 50.0, 0.01))));
	}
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
	ProxyWalls = MakeProxy(this, TEXT("LumenWalls"), Root);
	ProxyFloor = MakeProxy(this, TEXT("LumenFloor"), Root);
	ProxyCeiling = MakeProxy(this, TEXT("LumenCeiling"), Root);
	ProxyLenses = MakeProxy(this, TEXT("LumenLenses"), Root);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
		for (UInstancedStaticMeshComponent* P : {ProxyWalls.Get(), ProxyFloor.Get(), ProxyCeiling.Get(), ProxyLenses.Get()}) P->SetStaticMesh(Cube.Object);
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
	for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
	{
		const yr::mesh::Buffer& B = Piece.surf[static_cast<size_t>(S)];
		UMaterialInterface* Material = Library ? Library->Get(static_cast<Surface>(S)) : nullptr;
		if (B.Empty() || (!Material && static_cast<Surface>(S) == Surface::Stain)) { Mesh->ClearMeshSection(S); continue; }
		FSection Sec;
		ToSection(B, Sec);
		Mesh->CreateMeshSection_LinearColor(S, Sec.V, Sec.I, Sec.N, Sec.UV0, Sec.UV1, TArray<FVector2D>(), TArray<FVector2D>(), Sec.C, TArray<FProcMeshTangent>(), false, false);
		Mesh->SetMaterial(S, Material);
		if (bKeepLens && S == static_cast<int32>(LensSurface))
		{
			Lens = B;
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

	BuildProxies(World, B, Library);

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

void AYRRegionActor::BuildProxies(const yr::World& World, const yr::mesh::RegionBuild& B, UYRMaterialLibrary* Library)
{
	for (UInstancedStaticMeshComponent* P : {ProxyWalls.Get(), ProxyFloor.Get(), ProxyCeiling.Get(), ProxyLenses.Get()}) P->ClearInstances();
	if (!bUseLumenProxies) return;
	const yr::LevelProfile& Profile = yr::LevelOf(World);
	const bool bTubes = Profile.layout == yr::Layout::Bays;
	TArray<FTransform> Walls, Floor, Ceiling, Lenses;
	for (const yr::mesh::Box& X : B.main.collision)
	{
		if (X.y0 >= Profile.height - 1e-6) SetBoxInstance(Ceiling, X.x0, X.y0, X.z0, X.x1, X.y1, X.z1);
		else if (X.y1 <= 1e-6 && X.y0 >= -yr::mesh::kFloorDepth - 1e-6) SetBoxInstance(Floor, X.x0, X.y0, X.z0, X.x1, X.y1, X.z1);
		else if (X.y1 <= yr::mesh::kLidTop + 1e-6) continue; // hole lids: under the floor, not lit
		else SetBoxInstance(Walls, X.x0, X.y0, X.z0, X.x1, X.y1, X.z1);
	}
	const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(Region).content);
	for (const yr::Fixture& F : All)
	{
		const double Long = 0.57, Short = bTubes ? 0.02 : 0.27, Hx = F.alongX ? Long : Short, Hz = F.alongX ? Short : Long;
		const double Y = yr::mesh::LampHeight(World, Region), Y0 = bTubes ? Y : Y - 0.02, Y1 = bTubes ? Y + 0.04 : Y - 0.012;
		SetBoxInstance(Lenses, F.x - Hx, Y0, F.z - Hz, F.x + Hx, Y1, F.z + Hz);
	}
	auto Fill = [&](UInstancedStaticMeshComponent* P, const TArray<FTransform>& T, Surface S)
	{
		if (Library) P->SetMaterial(0, Library->Get(S));
		if (T.Num()) P->AddInstances(T, false, false);
	};
	Fill(ProxyWalls, Walls, bTubes ? Surface::ConcreteWall : Surface::Wallpaper);
	Fill(ProxyFloor, Floor, bTubes ? Surface::ConcreteFloor : Surface::Carpet);
	Fill(ProxyCeiling, Ceiling, bTubes ? Surface::ConcreteCeiling : Surface::CeilingTile);
	Fill(ProxyLenses, Lenses, B.lens);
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
	TArray<FLinearColor> Colours;
	Colours.SetNumUninitialized(static_cast<int32>(Lens.Verts()));
	for (int32 K = 0; K < Colours.Num(); ++K) Colours[K] = FLinearColor(Lens.col[K * 4], Lens.col[K * 4 + 1], Lens.col[K * 4 + 2], Lens.col[K * 4 + 3]);
	Surfaces->UpdateMeshSection_LinearColor(static_cast<int32>(LensSurface), LensVerts, LensNormals, LensUV0, LensUV1, TArray<FVector2D>(), TArray<FVector2D>(), Colours, TArray<FProcMeshTangent>(), false);
	// the GI proxies follow (instance custom data 0 = brightness)
	const int32 N = FMath::Min(ProxyLenses->GetInstanceCount(), Brightness.Num());
	for (int32 K = 0; K < N; ++K) ProxyLenses->SetCustomDataValue(K, 0, Brightness[K], K == N - 1);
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
	// hidden-in-game does not stop the proxies feeding Lumen (they are hidden on purpose), so a pooled
	// actor must hold none. Collision goes too, so a stale shape can never block the player.
	for (UInstancedStaticMeshComponent* P : {ProxyWalls.Get(), ProxyFloor.Get(), ProxyCeiling.Get(), ProxyLenses.Get()})
		if (P) P->ClearInstances();
	for (UYRCollisionSet* C : {Collision.Get(), MovingCollision.Get(), EdgeEastCollision.Get(), EdgeSouthCollision.Get(), DoorCollision.Get()})
		if (C) C->ClearBoxes();
	if (Door) Door->ClearAllMeshSections();
	if (Pad) Pad->ClearAllMeshSections();
	BuiltVersion = 0;
	Region = -1;
}
