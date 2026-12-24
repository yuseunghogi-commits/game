// Handing yr::mesh buffers to Unreal: shared by everything that shows a piece of a level.
#pragma once

#include "CoreMinimal.h"
#include "Engine/CollisionProfile.h"
#include "ProceduralMeshComponent.h"
#include "YRCollisionSet.h"
#include "YRMaterialLibrary.h"
#include "YRSettings.h"
#include "Mesh/YRRegionMesh.h"

namespace YRUpload
{
	struct FSection
	{
		TArray<FVector> V, N;
		TArray<int32> I;
		TArray<FVector2D> UV0, UV1;
		TArray<FVector2D> UV2, UV3; // how it lies to the windows of its room (yr::mesh::Buffer::sun); empty without
		TArray<FLinearColor> C;
		/** Which way its pictures run, for their relief. Where the light comes with the mesh: where that comes from (yr::mesh::Buffer::way), as a share of kWayMost. */
		TArray<FProcMeshTangent> T;
	};

	inline void Colours(const yr::mesh::Buffer& B, TArray<FLinearColor>& Out)
	{
		Out.SetNumUninitialized(static_cast<int32>(B.Verts()));
		for (int32 K = 0; K < Out.Num(); ++K) Out[K] = FLinearColor(B.col[K * 4], B.col[K * 4 + 1], B.col[K * 4 + 2], B.col[K * 4 + 3]);
	}

	/** A core-frame buffer as Unreal section arrays (centimetres, Unreal axes, winding reversed). bOwnLight: its light comes with it (yr::mesh::OwnLight). Touches nothing of the engine: may run on any thread. */
	inline void ToSection(const yr::mesh::Buffer& In, FSection& Out, bool bOwnLight = false, bool bFlip = UYRSettings::Get().bFlipWinding)
	{
		yr::mesh::Buffer B = yr::mesh::EngineFrame(In);
		yr::mesh::NearUv(B);
		const int32 Nv = static_cast<int32>(B.Verts());
		Out.V.SetNumUninitialized(Nv); Out.N.SetNumUninitialized(Nv);
		Out.UV0.SetNumUninitialized(Nv); Out.UV1.SetNumUninitialized(Nv);
		for (int32 K = 0; K < Nv; ++K)
		{
			Out.V[K] = FVector(B.pos[K * 3], B.pos[K * 3 + 1], B.pos[K * 3 + 2]);
			Out.N[K] = FVector(B.nrm[K * 3], B.nrm[K * 3 + 1], B.nrm[K * 3 + 2]);
			Out.UV0[K] = FVector2D(B.uv0[K * 2], B.uv0[K * 2 + 1]);
			Out.UV1[K] = FVector2D(B.uv1[K * 2], B.uv1[K * 2 + 1]);
		}
		if (B.sun.size() == B.Verts() * 4)
		{
			Out.UV2.SetNumUninitialized(Nv); Out.UV3.SetNumUninitialized(Nv);
			for (int32 K = 0; K < Nv; ++K)
			{
				Out.UV2[K] = FVector2D(B.sun[K * 4], B.sun[K * 4 + 1]);
				Out.UV3[K] = FVector2D(B.sun[K * 4 + 2], B.sun[K * 4 + 3]);
			}
		}
		Out.T.SetNumUninitialized(Nv);
		if (bOwnLight)
		{
			const bool bWay = B.way.size() == B.Verts() * 3;
			for (int32 K = 0; K < Nv; ++K) Out.T[K] = FProcMeshTangent(bWay ? FVector(B.way[K * 3], B.way[K * 3 + 1], B.way[K * 3 + 2]) : FVector::ZeroVector, false);
		}
		else
		{
			const std::vector<float> Along = yr::mesh::Tangents(B);
			for (int32 K = 0; K < Nv; ++K) Out.T[K] = FProcMeshTangent(FVector(Along[K * 4], Along[K * 4 + 1], Along[K * 4 + 2]), Along[K * 4 + 3] < 0);
		}
		Colours(B, Out.C);
		Out.I.SetNumUninitialized(static_cast<int32>(B.idx.size()));
		for (int32 K = 0; K < Out.I.Num(); ++K) Out.I[K] = static_cast<int32>(B.idx[static_cast<size_t>(K)]);
		if (bFlip)
			for (int32 K = 0; K + 2 < Out.I.Num(); K += 3) Swap(Out.I[K + 1], Out.I[K + 2]);
	}

	inline void ShowSection(UProceduralMeshComponent* Mesh, int32 S, const FSection& Sec, UMaterialInterface* Material)
	{
		Mesh->CreateMeshSection_LinearColor(S, Sec.V, Sec.I, Sec.N, Sec.UV0, Sec.UV1, Sec.UV2, Sec.UV3, Sec.C, Sec.T, false, false);
		Mesh->SetMaterial(S, Material);
	}

	/** A stain without its material is left out: it has no opaque stand-in. */
	inline bool CanShow(int32 S, const UMaterialInterface* Material) { return Material || static_cast<yr::mesh::Surface>(S) != yr::mesh::Surface::Stain; }

	/** One section per surface. */
	inline void ShowPiece(UProceduralMeshComponent* Mesh, const yr::mesh::Piece& Piece, const UYRMaterialLibrary* Library)
	{
		for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
		{
			const yr::mesh::Buffer& B = Piece.surf[static_cast<size_t>(S)];
			UMaterialInterface* Material = Library ? Library->Get(static_cast<yr::mesh::Surface>(S)) : nullptr;
			if (B.Empty() || !CanShow(S, Material)) { Mesh->ClearMeshSection(S); continue; }
			FSection Sec;
			ToSection(B, Sec, Library && Library->IsOwnLight());
			ShowSection(Mesh, S, Sec, Material);
		}
	}

	inline UProceduralMeshComponent* MakeMesh(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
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

	inline UYRCollisionSet* MakeCollision(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UYRCollisionSet* C = Owner->CreateDefaultSubobject<UYRCollisionSet>(Name);
		C->SetupAttachment(Parent);
		return C;
	}
}
