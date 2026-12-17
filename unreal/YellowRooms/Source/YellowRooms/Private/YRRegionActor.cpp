#include "YRRegionActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UObjectGlobals.h"
#include "YRConvert.h"
#include "YRMaterials.h"
#include "Core/YRGeom.h"
#include "Core/YRPassage.h"

namespace
{
	constexpr double kBaseH = 0.10;   // baseboard height
	constexpr double kBaseT = 0.012;  // baseboard projection
	constexpr double kHoleDepth = 1.6;

	/** Mesh data in centimetres, UVs in "repeats" (metres / repeat size). */
	struct FMeshData
	{
		TArray<FVector> V;
		TArray<int32> I;
		TArray<FVector> N;
		TArray<FVector2D> UV;
		double Repeat = 1.0;

		FVector2D UVFor(const FVector& P, const FVector& Nrm) const
		{
			// world-aligned in metres: walls use (along, height), floors/ceilings use (x, y)
			const double S = 1.0 / (Repeat * YRConv::M);
			if (FMath::Abs(Nrm.Z) > 0.5) return FVector2D(P.X * S, P.Y * S);
			if (FMath::Abs(Nrm.X) > FMath::Abs(Nrm.Y)) return FVector2D(P.Y * S, -P.Z * S);
			return FVector2D(P.X * S, -P.Z * S);
		}
		/** Quad p0..p3 (any winding) facing Nrm. Front face = (B-A)^(C-A) along Nrm. */
		void Quad(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FVector& Nrm)
		{
			const int32 B = V.Num();
			for (const FVector& Pt : {P0, P1, P2, P3}) { V.Add(Pt); N.Add(Nrm); UV.Add(UVFor(Pt, Nrm)); }
			const bool Flip = FVector::DotProduct(FVector::CrossProduct(P1 - P0, P2 - P0), Nrm) < 0;
			if (!Flip) I.Append({B, B + 1, B + 2, B, B + 2, B + 3});
			else I.Append({B, B + 2, B + 1, B, B + 3, B + 2});
		}
		void Box(const FVector& Mn, const FVector& Mx, bool bTop = true, bool bBottom = true)
		{
			const FVector A(Mn.X, Mn.Y, Mn.Z), Bq(Mx.X, Mn.Y, Mn.Z), C(Mx.X, Mx.Y, Mn.Z), D(Mn.X, Mx.Y, Mn.Z);
			const FVector E(Mn.X, Mn.Y, Mx.Z), F(Mx.X, Mn.Y, Mx.Z), G(Mx.X, Mx.Y, Mx.Z), H(Mn.X, Mx.Y, Mx.Z);
			Quad(A, Bq, F, E, FVector(0, -1, 0));
			Quad(C, D, H, G, FVector(0, 1, 0));
			Quad(D, A, E, H, FVector(-1, 0, 0));
			Quad(Bq, C, G, F, FVector(1, 0, 0));
			if (bTop) Quad(E, F, G, H, FVector(0, 0, 1));
			if (bBottom) Quad(A, D, C, Bq, FVector(0, 0, -1));
		}
	};

	FVector P(double X, double Z, double H) { return YRConv::ToUE(X, Z, H); }

	void WallBox(FMeshData& M, FMeshData& Base, const yr::Wall& W, double T)
	{
		const double H = T / 2;
		const bool Hx = W.z0 == W.z1;
		const double X0 = Hx ? W.x0 : W.x0 - H, X1 = Hx ? W.x1 : W.x1 + H;
		const double Z0 = Hx ? W.z0 - H : W.z0, Z1 = Hx ? W.z1 + H : W.z1;
		// walls extend by half their thickness past their centreline ends, as solids do
		const double Ex = Hx ? H : 0, Ez = Hx ? 0 : H;
		M.Box(P(X0 - Ex, Z0 - Ez, 0), P(X1 + Ex, Z1 + Ez, yr::kCeil), false, false);
		Base.Box(P(X0 - Ex - (Hx ? 0 : kBaseT), Z0 - Ez - (Hx ? kBaseT : 0), 0), P(X1 + Ex + (Hx ? 0 : kBaseT), Z1 + Ez + (Hx ? kBaseT : 0), kBaseH), true, false);
	}

	/** An arch wall: piers as boxes, and above each opening a spandrel with a semicircular soffit. */
	void ArchWallMesh(FMeshData& M, FMeshData& Base, const yr::ArchWall& A)
	{
		const double H = A.t / 2;
		auto At = [&](double S, double Off, double Ht) { return A.alongX ? P(S, A.at + Off, Ht) : P(A.at + Off, S, Ht); };
		const FVector NPlus = A.alongX ? FVector(0, 1, 0) : FVector(1, 0, 0);
		for (const auto& Pq : yr::ArchPiers(A))
		{
			if (Pq.second - Pq.first < 1e-3) continue;
			yr::Wall W = A.alongX ? yr::Wall{Pq.first, A.at, Pq.second, A.at} : yr::Wall{A.at, Pq.first, A.at, Pq.second};
			const bool Hx = A.alongX;
			M.Box(Hx ? P(W.x0, W.z0 - H, 0) : P(W.x0 - H, W.z0, 0), Hx ? P(W.x1, W.z1 + H, yr::kCeil) : P(W.x1 + H, W.z1, yr::kCeil), false, false);
			Base.Box(Hx ? P(W.x0, W.z0 - H - kBaseT, 0) : P(W.x0 - H - kBaseT, W.z0, 0), Hx ? P(W.x1, W.z1 + H + kBaseT, kBaseH) : P(W.x1 + H + kBaseT, W.z1, kBaseH), true, false);
		}
		const int32 Seg = 16;
		for (const yr::Arch& Ar : A.arches)
		{
			const double R = Ar.w / 2;
			auto Hgt = [&](double U) { const double D = U - Ar.c; return Ar.spring + FMath::Sqrt(FMath::Max(0.0, R * R - D * D)); };
			for (int32 K = 0; K < Seg; ++K)
			{
				const double U0 = Ar.c - R + Ar.w * K / Seg, U1 = Ar.c - R + Ar.w * (K + 1) / Seg;
				const double H0 = FMath::Min(Hgt(U0), yr::kCeil), H1 = FMath::Min(Hgt(U1), yr::kCeil);
				for (double Side : {-H, H})
				{
					const FVector Nrm = NPlus * (Side > 0 ? 1 : -1);
					M.Quad(At(U0, Side, H0), At(U1, Side, H1), At(U1, Side, yr::kCeil), At(U0, Side, yr::kCeil), Nrm);
				}
				// soffit: faces down / inwards
				const double Um = (U0 + U1) / 2;
				const double Dx = (Um - Ar.c) / R;
				const FVector Nrm = (A.alongX ? FVector(-Dx, 0, 0) : FVector(0, -Dx, 0)) + FVector(0, 0, -FMath::Sqrt(FMath::Max(0.0, 1 - Dx * Dx)));
				M.Quad(At(U0, -H, H0), At(U1, -H, H1), At(U1, H, H1), At(U0, H, H0), Nrm.GetSafeNormal());
			}
			// jambs below the spring line are the piers' end faces: add them (the pier boxes skip no faces)
		}
	}

	TArray<yr::Rect> FloorPieces(const yr::Rect& R, const TArray<yr::Rect>& Holes)
	{
		TArray<yr::Rect> Out{R};
		for (const yr::Rect& H : Holes)
		{
			TArray<yr::Rect> Next;
			for (const yr::Rect& A : Out)
			{
				if (!yr::Overlaps(A, H)) { Next.Add(A); continue; }
				if (H.z0 > A.z0) Next.Add({A.x0, A.z0, A.x1, H.z0});
				if (H.z1 < A.z1) Next.Add({A.x0, H.z1, A.x1, A.z1});
				const double Z0 = FMath::Max(A.z0, H.z0), Z1 = FMath::Min(A.z1, H.z1);
				if (H.x0 > A.x0) Next.Add({A.x0, Z0, H.x0, Z1});
				if (H.x1 < A.x1) Next.Add({H.x1, Z0, A.x1, Z1});
			}
			Out = Next;
		}
		return Out;
	}
}

AYRRegionActor::AYRRegionActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

namespace
{
	/**
	 * A new component of this actor under a name unique within it: a component destroyed by the
	 * previous build is only pending kill and keeps its name until garbage collection.
	 */
	template <class T>
	T* NewComponent(AActor* Owner, const TCHAR* Base)
	{
		const FName Name = MakeUniqueObjectName(Owner, T::StaticClass(), FName(Base));
		T* C = NewObject<T>(Owner, Name);
		Owner->AddInstanceComponent(C);
		return C;
	}

	void ReleaseComponent(AActor* Owner, UActorComponent* C)
	{
		if (!C) return;
		Owner->RemoveInstanceComponent(C);
		C->DestroyComponent();
	}
}

UProceduralMeshComponent* AYRRegionActor::NewMesh(const TCHAR* Name, bool bCollision, bool bSync)
{
	UProceduralMeshComponent* C = NewComponent<UProceduralMeshComponent>(this, Name);
	C->SetupAttachment(Root);
	// near the player the collision must exist this frame; elsewhere it is cooked off the game thread
	C->bUseAsyncCooking = !bSync;
	C->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	C->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	C->RegisterComponent();
	Meshes.Add(C);
	return C;
}

void AYRRegionActor::DestroyBuiltComponents()
{
	for (UProceduralMeshComponent* C : Meshes) ReleaseComponent(this, C);
	Meshes.Reset();
	for (UInstancedStaticMeshComponent* C : TrofferSets) ReleaseComponent(this, C);
	TrofferSets.Reset();
	// the switch plates are in Meshes as well; the map only indexes them
	Switches.Reset();
	MovingWall = nullptr;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		ReleaseComponent(this, Edge[Side]);
		Edge[Side] = nullptr;
		EdgeOwnerIndex[Side] = -1;
		EdgeVersion[Side] = 0;
		bEdgeActive[Side] = false;
	}
	Fixtures.Reset();
}

int32 AYRRegionActor::LiveComponentCount() const
{
	int32 N = 0;
	for (const UProceduralMeshComponent* C : Meshes) N += C ? 1 : 0;
	for (const UInstancedStaticMeshComponent* C : TrofferSets) N += C ? 1 : 0;
	for (int32 Side = 0; Side < 2; ++Side) N += Edge[Side] ? 1 : 0;
	return N;
}

void AYRRegionActor::Build(const yr::World& World, int32 RegionIndex, UYRMaterials* Materials, bool bSync)
{
	DestroyBuiltComponents();
	++BuildCount;
	bSyncCollision = bSync;
	BuildTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	Region = RegionIndex;
	Mats = Materials;
	const yr::RegionState& Reg = World.Region(RegionIndex);
	BuiltVersion = Reg.version;
	const yr::RegionContent& C = Reg.content;
	MovingWallIndex = Reg.hasMotion ? Reg.motion.wall : -1;

	FMeshData Walls, Base, Floor, Ceil, Pillars, Dark, MoveW, MoveB, HoleLid;
	Walls.Repeat = UYRMaterials::RepeatMetres(EYRSurface::Wallpaper);
	Floor.Repeat = UYRMaterials::RepeatMetres(EYRSurface::Carpet);
	Ceil.Repeat = UYRMaterials::RepeatMetres(EYRSurface::Ceiling);
	Pillars.Repeat = Walls.Repeat;
	MoveW.Repeat = Walls.Repeat;

	for (int32 K = 0; K < C.walls.Num(); ++K)
	{
		if (K == MovingWallIndex) WallBox(MoveW, MoveB, C.walls[K], yr::kWallT);
		else WallBox(Walls, Base, C.walls[K], yr::kWallT);
	}
	for (const yr::Passage& Ps : C.passages)
		for (const yr::Wall& W : yr::PassageWalls(Ps)) WallBox(Walls, Base, W, yr::kWallT);
	for (const yr::ArchWall& A : C.archWalls) ArchWallMesh(Walls, Base, A);
	for (const yr::Pillar& Pl : C.pillars)
	{
		const double H = Pl.s / 2;
		Pillars.Box(P(Pl.x - H, Pl.z - H, 0), P(Pl.x + H, Pl.z + H, yr::kCeil), false, false);
		Base.Box(P(Pl.x - H - kBaseT, Pl.z - H - kBaseT, 0), P(Pl.x + H + kBaseT, Pl.z + H + kBaseT, kBaseH), true, false);
	}
	// floor (the carpet runs on across region seams: same world-aligned UVs everywhere)
	TArray<yr::Rect> Holes;
	for (const yr::Hole& H : C.holes) Holes.Add(H.r);
	for (const yr::Rect& R : FloorPieces(Reg.rect, Holes)) Floor.Box(P(R.x0, R.z0, -0.1), P(R.x1, R.z1, 0), true, false);
	for (const yr::Rect& H : Holes)
	{
		// a dark drop; an invisible lid 0.35 m down keeps the player from falling in for good
		Dark.Box(P(H.x0, H.z0, -kHoleDepth), P(H.x1, H.z1, -kHoleDepth + 0.05), true, false);
		Dark.Quad(P(H.x0, H.z0, -kHoleDepth), P(H.x1, H.z0, -kHoleDepth), P(H.x1, H.z0, 0), P(H.x0, H.z0, 0), FVector(0, 1, 0));
		Dark.Quad(P(H.x0, H.z1, -kHoleDepth), P(H.x1, H.z1, -kHoleDepth), P(H.x1, H.z1, 0), P(H.x0, H.z1, 0), FVector(0, -1, 0));
		Dark.Quad(P(H.x0, H.z0, -kHoleDepth), P(H.x0, H.z1, -kHoleDepth), P(H.x0, H.z1, 0), P(H.x0, H.z0, 0), FVector(1, 0, 0));
		Dark.Quad(P(H.x1, H.z0, -kHoleDepth), P(H.x1, H.z1, -kHoleDepth), P(H.x1, H.z1, 0), P(H.x1, H.z0, 0), FVector(-1, 0, 0));
		HoleLid.Box(P(H.x0, H.z0, -0.45), P(H.x1, H.z1, -0.35));
	}
	Ceil.Box(P(Reg.rect.x0, Reg.rect.z0, yr::kCeil), P(Reg.rect.x1, Reg.rect.z1, yr::kCeil + 0.05), false, true);

	auto Emit = [&](FMeshData& D, EYRSurface S, const TCHAR* Name, bool bCollision) -> UProceduralMeshComponent*
	{
		if (D.V.Num() == 0) return nullptr;
		UProceduralMeshComponent* Mc = NewMesh(Name, bCollision, bSync);
		Mc->CreateMeshSection_LinearColor(0, D.V, D.I, D.N, D.UV, {}, {}, bCollision);
		Mc->SetMaterial(0, Materials->Get(S));
		return Mc;
	};
	Emit(Walls, EYRSurface::Wallpaper, TEXT("Walls"), true);
	Emit(Base, EYRSurface::Baseboard, TEXT("Baseboards"), false);
	Emit(Pillars, EYRSurface::Pillar, TEXT("Pillars"), true);
	Emit(Floor, EYRSurface::Carpet, TEXT("Floor"), true);
	Emit(Ceil, EYRSurface::Ceiling, TEXT("Ceiling"), true);
	Emit(Dark, EYRSurface::HoleDark, TEXT("Holes"), false);
	if (UProceduralMeshComponent* Lid = Emit(HoleLid, EYRSurface::HoleDark, TEXT("HoleLid"), true)) Lid->SetMeshSectionVisible(0, false);
	if (MoveW.V.Num())
	{
		MoveW.V.Append(MoveB.V);
		const int32 Off = MoveW.N.Num();
		MoveW.N.Append(MoveB.N); MoveW.UV.Append(MoveB.UV);
		for (int32 Ix : MoveB.I) MoveW.I.Add(Ix + Off);
		MovingWall = Emit(MoveW, EYRSurface::Wallpaper, TEXT("MovingWall"), true);
		UpdateMotion(Reg);
	}

	// troffers: instanced boxes, recessed into the ceiling grid
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const std::vector<yr::Fixture> All = yr::AllFixtures(C);
	for (int32 K = 0; K < static_cast<int32>(All.size()); ++K)
	{
		const yr::Fixture& F = All[static_cast<size_t>(K)];
		FYRFixtureRef Ref;
		Ref.Index = K;
		Ref.Location = P(F.x, F.z, yr::kCeil - 0.03);
		Ref.bAlongX = F.alongX;
		Fixtures.Add(Ref);
	}
	if (Cube)
	{
		UInstancedStaticMeshComponent* Set = NewComponent<UInstancedStaticMeshComponent>(this, TEXT("Troffers"));
		Set->SetupAttachment(Root);
		Set->SetStaticMesh(Cube);
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetCastShadow(false);
		Set->NumCustomDataFloats = 1; // brightness (if the material reads PerInstanceCustomData)
		Set->RegisterComponent();
		for (const FYRFixtureRef& Ref : Fixtures)
		{
			const FVector Scale = Ref.bAlongX ? FVector(1.18, 0.58, 0.04) : FVector(0.58, 1.18, 0.04);
			Set->AddInstance(FTransform(FRotator::ZeroRotator, Ref.Location, Scale), true);
		}
		TrofferSets.Add(Set);
	}
	TArray<float> Bright;
	for (const yr::Fixture& F : All) Bright.Add(F.off ? 0.f : static_cast<float>(F.intensity));
	RefreshFixtures(World, Bright);

	// light switches: a small plate by the first suitable wall of each room
	for (int32 G = 0; G < static_cast<int32>(C.rooms.size()); ++G)
	{
		const yr::Rect& Rm = C.rooms[static_cast<size_t>(G)];
		for (const yr::Wall& W : C.walls)
		{
			if (W.Length() < 1.4) continue;
			const bool Hx = W.z0 == W.z1;
			const bool OnEdge = Hx ? (FMath::Abs(W.z0 - Rm.z0) < 0.02 || FMath::Abs(W.z0 - Rm.z1) < 0.02) && W.x0 < Rm.x1 - 1 && W.x1 > Rm.x0 + 1
			                       : (FMath::Abs(W.x0 - Rm.x0) < 0.02 || FMath::Abs(W.x0 - Rm.x1) < 0.02) && W.z0 < Rm.z1 - 1 && W.z1 > Rm.z0 + 1;
			if (!OnEdge) continue;
			const double Inward = Hx ? (FMath::Abs(W.z0 - Rm.z0) < 0.02 ? 1 : -1) : (FMath::Abs(W.x0 - Rm.x0) < 0.02 ? 1 : -1);
			const double Along = Hx ? FMath::Max(W.x0, Rm.x0) + 0.5 : FMath::Max(W.z0, Rm.z0) + 0.5;
			const double Face = yr::kWallT / 2 + 0.01;
			const double X = Hx ? Along : W.x0 + Inward * Face, Z = Hx ? W.z0 + Inward * Face : Along;
			FMeshData Plate;
			Plate.Box(P(X - (Hx ? 0.04 : 0.01), Z - (Hx ? 0.01 : 0.04), 1.15), P(X + (Hx ? 0.04 : 0.01), Z + (Hx ? 0.01 : 0.04), 1.27));
			UProceduralMeshComponent* Sw = NewMesh(*FString::Printf(TEXT("Switch%d"), G), true, bSync);
			Sw->CreateMeshSection_LinearColor(0, Plate.V, Plate.I, Plate.N, Plate.UV, {}, {}, true);
			Sw->SetMaterial(0, Materials->Get(EYRSurface::Baseboard));
			Sw->ComponentTags.Add(TEXT("YRSwitch"));
			Switches.Add(Sw, G);
			break;
		}
	}

	// stand-ins for the neighbours' boundary walls: built now, shown by the manager when needed
	for (int32 Side = 0; Side < 2; ++Side) BuildEdge(World, Side, bSync);
}

void AYRRegionActor::BuildEdge(const yr::World& World, int32 Side, bool bSync)
{
	if (Side < 0 || Side > 1 || !Mats) return;
	ReleaseComponent(this, Edge[Side]);
	Edge[Side] = nullptr;
	bEdgeActive[Side] = false;
	EdgeOwnerIndex[Side] = yr::EdgeOwner(Region, Side);
	EdgeVersion[Side] = EdgeOwnerIndex[Side] >= 0 ? World.Region(EdgeOwnerIndex[Side]).version : 0;
	if (EdgeOwnerIndex[Side] < 0) return;
	FMeshData W, B;
	W.Repeat = UYRMaterials::RepeatMetres(EYRSurface::Wallpaper);
	for (const yr::Wall& Wl : yr::EdgeWalls(World, Region, Side)) WallBox(W, B, Wl, yr::kWallT);
	if (W.V.Num() == 0) return;
	UProceduralMeshComponent* C = NewComponent<UProceduralMeshComponent>(this, Side == 0 ? TEXT("EdgeEast") : TEXT("EdgeSouth"));
	C->SetupAttachment(Root);
	C->bUseAsyncCooking = !bSync;
	C->SetCollisionProfileName(TEXT("BlockAll"));
	C->RegisterComponent();
	// the same geometry and materials the owner draws: walls (with collision), then baseboards
	C->CreateMeshSection_LinearColor(0, W.V, W.I, W.N, W.UV, {}, {}, true);
	C->SetMaterial(0, Mats->Get(EYRSurface::Wallpaper));
	if (B.V.Num())
	{
		C->CreateMeshSection_LinearColor(1, B.V, B.I, B.N, B.UV, {}, {}, false);
		C->SetMaterial(1, Mats->Get(EYRSurface::Baseboard));
	}
	Edge[Side] = C;
	SetEdgeActive(Side, false);
}

void AYRRegionActor::SetEdgeActive(int32 Side, bool bActive, bool bKeepCollision)
{
	if (Side < 0 || Side > 1) return;
	bEdgeActive[Side] = bActive;
	UProceduralMeshComponent* C = Edge[Side];
	if (!C) return;
	if (C->IsVisible() != bActive) C->SetVisibility(bActive);
	// collision may outlive visibility for a moment: the owner's async cook may not be done yet
	const ECollisionEnabled::Type Want = bActive || bKeepCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision;
	if (C->GetCollisionEnabled() != Want) C->SetCollisionEnabled(Want);
}

bool AYRRegionActor::EdgeStale(const yr::World& World, int32 Side) const
{
	if (Side < 0 || Side > 1) return false;
	const int32 Owner = yr::EdgeOwner(Region, Side);
	if (Owner != EdgeOwnerIndex[Side]) return true;
	return Owner >= 0 && World.Region(Owner).version != EdgeVersion[Side];
}

void AYRRegionActor::UpdateMotion(const yr::RegionState& Reg)
{
	if (!MovingWall || !Reg.hasMotion) return;
	MovingWall->SetRelativeLocation(FVector(Reg.motion.dx * Reg.motion.progress * YRConv::M, Reg.motion.dz * Reg.motion.progress * YRConv::M, 0));
}

void AYRRegionActor::RefreshFixtures(const yr::World& World, const TArray<float>& Brightness)
{
	(void)World;
	if (TrofferSets.Num() == 0 || !Mats) return;
	UInstancedStaticMeshComponent* Set = TrofferSets[0];
	// one material per component: use the median brightness; per-instance values go to custom data
	float Sum = 0;
	for (int32 K = 0; K < Brightness.Num(); ++K)
	{
		Set->SetCustomDataValue(K, 0, Brightness[K], false);
		Sum += Brightness[K];
	}
	Set->MarkRenderStateDirty();
	// M_YREmissive multiplies by PerInstanceCustomData[0], so one material serves every troffer;
	// the flat fallback material cannot, and shows the region's mean instead
	const float Mean = Brightness.Num() ? Sum / Brightness.Num() : 0.f;
	Set->SetMaterial(0, Mats->Troffer(Mats->HasTexturedParent() ? 1.f : Mean, 0.5f));
}
