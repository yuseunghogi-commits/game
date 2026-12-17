// A set of collision boxes as one primitive component, with no render proxy and nothing to cook.
//
// Region collision comes from the spatial core's solids (yr::mesh::Piece::collision), never from
// the render meshes. Boxes are analytic shapes: the physics body is created the moment the
// component is registered or its boxes change, so a region is solid in the same frame it is built
// (no asynchronous cook, no grace period). This replaces the 5.4 layer's cooked procedural-mesh
// collision and its sync/async bookkeeping.
#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Mesh/YRRegionMesh.h"
#include "YRCollisionSet.generated.h"

class UBodySetup;

UCLASS(ClassGroup = (YellowRooms), meta = (BlueprintSpawnableComponent))
class YELLOWROOMS_API UYRCollisionSet : public UPrimitiveComponent
{
	GENERATED_BODY()
public:
	UYRCollisionSet(const FObjectInitializer& ObjectInitializer);

	/** Replace all boxes (core frame, metres) and recreate the physics body now. */
	void SetBoxes(const std::vector<yr::mesh::Box>& Boxes);
	void ClearBoxes();
	int32 NumBoxes() const;
	/** Turn blocking on or off without discarding the boxes. */
	void SetSolid(bool bSolid);

	// UPrimitiveComponent
	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	UPROPERTY(Transient) TObjectPtr<UBodySetup> Setup;
	FBox LocalBounds = FBox(ForceInit);
};
