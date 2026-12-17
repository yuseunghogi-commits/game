#include "YRCollisionSet.h"

#include "Engine/CollisionProfile.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BoxElem.h"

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

void UYRCollisionSet::SetBoxes(const std::vector<yr::mesh::Box>& Boxes)
{
	// a fresh body setup each time: the old one may still be referenced by the physics scene
	Setup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
	Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	Setup->bNeverNeedsCookedCollisionData = true;
	LocalBounds = FBox(ForceInit);
	for (const yr::mesh::Box& B : Boxes)
	{
		double C[3], H[3];
		yr::mesh::EngineBox(B, C, H);
		FKBoxElem E(static_cast<float>(H[0] * 2), static_cast<float>(H[1] * 2), static_cast<float>(H[2] * 2));
		E.Center = FVector(C[0], C[1], C[2]);
		Setup->AggGeom.BoxElems.Add(E);
		LocalBounds += FBox(FVector(C[0] - H[0], C[1] - H[1], C[2] - H[2]), FVector(C[0] + H[0], C[1] + H[1], C[2] + H[2]));
	}
	UpdateBounds();
	if (IsRegistered()) RecreatePhysicsState();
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
