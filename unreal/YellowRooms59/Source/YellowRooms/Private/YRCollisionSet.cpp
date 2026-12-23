#include "YRCollisionSet.h"

#include "Engine/CollisionProfile.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BoxElem.h"
#include "YRConvert.h"

UYRCollisionSet::UYRCollisionSet(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bHiddenInGame = true;
	SetCastShadow(false);
	SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SetMobility(EComponentMobility::Movable);
}

void UYRCollisionSet::Start()
{
	// a fresh body setup each time: the old one may still be referenced by the physics scene
	Setup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
	Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	Setup->bNeverNeedsCookedCollisionData = true;
	LocalBounds = FBox(ForceInit);
}

void UYRCollisionSet::AddBox(const FVector& Centre, const FVector& Half, double YawDeg)
{
	FKBoxElem E(static_cast<float>(Half.X * 2), static_cast<float>(Half.Y * 2), static_cast<float>(Half.Z * 2));
	E.Center = Centre;
	E.Rotation = FRotator(0.0, YawDeg, 0.0);
	Setup->AggGeom.BoxElems.Add(E);
	const double C = FMath::Abs(FMath::Cos(FMath::DegreesToRadians(YawDeg))), S = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(YawDeg)));
	const FVector Reach(Half.X * C + Half.Y * S, Half.X * S + Half.Y * C, Half.Z);
	LocalBounds += FBox(Centre - Reach, Centre + Reach);
}

void UYRCollisionSet::Finish()
{
	UpdateBounds();
	if (IsRegistered()) RecreatePhysicsState();
}

void UYRCollisionSet::SetBoxes(const std::vector<yr::mesh::Box>& Boxes)
{
	Start();
	for (const yr::mesh::Box& B : Boxes)
	{
		double C[3], H[3];
		yr::mesh::EngineBox(B, C, H);
		AddBox(FVector(C[0], C[1], C[2]), FVector(H[0], H[1], H[2]), 0.0);
	}
	Finish();
}

void UYRCollisionSet::SetTurnedBoxes(const std::vector<yr::mesh::TurnedBox>& Boxes)
{
	Start();
	for (const yr::mesh::TurnedBox& B : Boxes)
		AddBox(YRConv::ToUE(B.x, B.z, (B.y0 + B.y1) / 2), FVector(B.hx, B.hz, (B.y1 - B.y0) / 2) * YRConv::M, FMath::RadiansToDegrees(B.turn)); // from +x towards +z is from X towards Y
	Finish();
}

void UYRCollisionSet::ClearBoxes() { SetBoxes({}); }

int32 UYRCollisionSet::NumBoxes() const { return Setup ? Setup->AggGeom.BoxElems.Num() : 0; }

void UYRCollisionSet::SetSolid(bool bSolid)
{
	const ECollisionEnabled::Type Want = bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision;
	if (GetCollisionEnabled() != Want) SetCollisionEnabled(Want);
}

// no shapes, no body: the physics scene gets nothing rather than an empty actor
UBodySetup* UYRCollisionSet::GetBodySetup() { return Setup && Setup->AggGeom.BoxElems.Num() ? Setup.Get() : nullptr; }

FBoxSphereBounds UYRCollisionSet::CalcBounds(const FTransform& LocalToWorld) const
{
	if (!LocalBounds.IsValid) return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
	return FBoxSphereBounds(LocalBounds).TransformBy(LocalToWorld);
}
