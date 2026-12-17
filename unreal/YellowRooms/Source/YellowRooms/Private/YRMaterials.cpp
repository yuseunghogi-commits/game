#include "YRMaterials.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Core/YRRng.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRMaterials, Log, All);

namespace
{
	// small deterministic value noise (tileable over Size)
	struct Noise
	{
		int32 N;
		TArray<float> V;
		Noise(int32 InN, uint32 Seed) : N(InN)
		{
			yr::Rng R(Seed);
			V.SetNum(N * N);
			for (float& X : V) X = static_cast<float>(R());
		}
		float At(int32 X, int32 Y) const { return V[((Y % N + N) % N) * N + ((X % N + N) % N)]; }
		float Sample(float X, float Y) const
		{
			const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
			const float Fx = X - X0, Fy = Y - Y0;
			const float Sx = Fx * Fx * (3 - 2 * Fx), Sy = Fy * Fy * (3 - 2 * Fy);
			return FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), Sx), FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), Sx), Sy);
		}
		/** fractal noise, period Size pixels (cells per octave double) */
		float Fbm(float U, float Vv, int32 Size, int32 Base, int32 Octaves) const
		{
			float Sum = 0, Amp = 0.5f, Norm = 0;
			int32 Cells = Base;
			for (int32 O = 0; O < Octaves && Cells <= N; ++O, Cells *= 2, Amp *= 0.5f)
			{
				Sum += Amp * Sample(U * Cells / Size, Vv * Cells / Size);
				Norm += Amp;
			}
			return Sum / Norm;
		}
	};

	FColor Col(float R, float G, float B)
	{
		return FColor(static_cast<uint8>(FMath::Clamp(R, 0.f, 1.f) * 255), static_cast<uint8>(FMath::Clamp(G, 0.f, 1.f) * 255), static_cast<uint8>(FMath::Clamp(B, 0.f, 1.f) * 255), 255);
	}

	// Wallpaper: pale aged yellow, faint vertical stripes and a small stepped motif of our own,
	// very low contrast, with broad uneven fading. One tile = 0.6 m.
	void Wallpaper(TArray<FColor>& P, int32 S, uint32 Seed)
	{
		Noise Nz(64, Seed);
		for (int32 Y = 0; Y < S; ++Y)
			for (int32 X = 0; X < S; ++X)
			{
				const float U = static_cast<float>(X) / S, V = static_cast<float>(Y) / S;
				float L = 0.78f + 0.05f * (Nz.Fbm(X, Y, S, 2, 3) - 0.5f);
				// stripes: 8 per tile, soft
				const float St = FMath::Abs(FMath::Frac(U * 8) - 0.5f);
				L -= 0.012f * FMath::SmoothStep(0.36f, 0.5f, St);
				// motif: small stepped lozenges on a half-drop grid (4 x 6 per tile)
				const float Mu = FMath::Frac(U * 4 + (FMath::FloorToInt(V * 6) % 2) * 0.5f) - 0.5f;
				const float Mv = FMath::Frac(V * 6) - 0.5f;
				const float D = FMath::Abs(Mu) * 1.6f + FMath::Abs(Mv);
				L -= 0.018f * (FMath::Abs(D - 0.26f) < 0.03f ? 1.f : 0.f);
				// fibre speckle
				L += 0.012f * (Nz.At(X * 7, Y * 13) - 0.5f);
				P[Y * S + X] = Col(L * 1.0f, L * 0.93f, L * 0.62f);
			}
	}

	// Carpet: brownish beige, tight loops (fine bright/dark grain), gentle large-scale mottling.
	void Carpet(TArray<FColor>& P, int32 S, uint32 Seed)
	{
		Noise Nz(128, Seed);
		for (int32 Y = 0; Y < S; ++Y)
			for (int32 X = 0; X < S; ++X)
			{
				const float Loops = 0.5f + 0.5f * FMath::Sin(X * 1.7f + FMath::Sin(Y * 0.9f) * 1.3f) * FMath::Sin(Y * 1.6f + FMath::Sin(X * 0.8f));
				const float Grain = Nz.At(X * 3 + 7, Y * 3 + 1);
				const float Mott = Nz.Fbm(X, Y, S, 2, 3);
				const float L = 0.50f + 0.07f * (Loops - 0.5f) + 0.08f * (Grain - 0.5f) + 0.06f * (Mott - 0.5f);
				P[Y * S + X] = Col(L * 1.0f, L * 0.86f, L * 0.62f);
			}
	}

	// Ceiling tile: off-white mineral fibre, pinholes and fissures; darker grid tee at the edge.
	void Ceiling(TArray<FColor>& P, int32 S, uint32 Seed)
	{
		Noise Nz(128, Seed);
		yr::Rng R(Seed ^ 0x55u);
		TArray<float> Holes;
		Holes.Init(0.f, S * S);
		for (int32 K = 0; K < S * S / 90; ++K) Holes[R.Int(S * S)] = 1.f;
		for (int32 Y = 0; Y < S; ++Y)
			for (int32 X = 0; X < S; ++X)
			{
				float L = 0.84f + 0.03f * (Nz.Fbm(X, Y, S, 4, 4) - 0.5f) - 0.10f * Holes[Y * S + X];
				const float Fis = Nz.Fbm(X * 1.0f, Y * 3.0f, S, 8, 2);
				L -= 0.04f * FMath::SmoothStep(0.62f, 0.7f, Fis);
				const int32 E = FMath::Min(FMath::Min(X, S - 1 - X), FMath::Min(Y, S - 1 - Y));
				if (E < 3) L = 0.72f + 0.02f * E; // grid tee
				P[Y * S + X] = Col(L, L * 0.985f, L * 0.93f);
			}
	}

	void Flat(TArray<FColor>& P, int32 S, uint32 Seed, FLinearColor C, float Var)
	{
		Noise Nz(32, Seed);
		for (int32 Y = 0; Y < S; ++Y)
			for (int32 X = 0; X < S; ++X)
			{
				const float K = 1.f + Var * (Nz.Fbm(X, Y, S, 2, 3) - 0.5f);
				P[Y * S + X] = Col(C.R * K, C.G * K, C.B * K);
			}
	}
}

float UYRMaterials::RepeatMetres(EYRSurface S)
{
	switch (S)
	{
	case EYRSurface::Wallpaper: case EYRSurface::PassageWall: return 0.6f;
	case EYRSurface::Carpet: return 0.5f;
	case EYRSurface::Ceiling: return 0.6f;
	default: return 1.0f;
	}
}

UTexture2D* UYRMaterials::MakeTexture(const TArray<FColor>& Pixels, int32 Size, bool bSRGB)
{
	UTexture2D* T = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!T) return nullptr;
	T->SRGB = bSRGB;
	T->Filter = TF_Trilinear;
	T->AddressX = TA_Wrap;
	T->AddressY = TA_Wrap;
	void* Data = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	Textures.Add(T);
	return T;
}

void UYRMaterials::Init(uint32 Seed)
{
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/YellowRooms/M_YRSurface.M_YRSurface"));
	EmissiveParent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/YellowRooms/M_YREmissive.M_YREmissive"));
	bTextured = Parent != nullptr;
	if (!Parent)
	{
		UE_LOG(LogYRMaterials, Warning, TEXT("M_YRSurface not found: run Content/Python/yr_setup.py in the editor. Using flat engine material."));
		Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!EmissiveParent) EmissiveParent = Parent;

	const int32 S = 256;
	struct Def { EYRSurface S; FLinearColor Tint; float Rough; };
	const Def Defs[] = {
		{EYRSurface::Wallpaper, FLinearColor(0.80f, 0.72f, 0.42f), 0.85f},
		{EYRSurface::Carpet, FLinearColor(0.42f, 0.34f, 0.22f), 0.97f},
		{EYRSurface::Ceiling, FLinearColor(0.80f, 0.78f, 0.70f), 0.93f},
		{EYRSurface::Baseboard, FLinearColor(0.62f, 0.55f, 0.38f), 0.6f},
		{EYRSurface::Pillar, FLinearColor(0.80f, 0.72f, 0.42f), 0.85f},
		{EYRSurface::PassageWall, FLinearColor(0.78f, 0.70f, 0.41f), 0.85f},
		{EYRSurface::HoleDark, FLinearColor(0.01f, 0.01f, 0.01f), 1.0f},
	};
	Surfaces.SetNum(static_cast<int32>(EYRSurface::Count));
	for (const Def& D : Defs)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, this);
		if (bTextured)
		{
			TArray<FColor> P;
			P.SetNumUninitialized(S * S);
			const uint32 TS = Seed + static_cast<uint32>(D.S) * 977u;
			switch (D.S)
			{
			case EYRSurface::Wallpaper: case EYRSurface::Pillar: case EYRSurface::PassageWall: Wallpaper(P, S, TS); break;
			case EYRSurface::Carpet: Carpet(P, S, TS); break;
			case EYRSurface::Ceiling: Ceiling(P, S, TS); break;
			default: Flat(P, S, TS, FLinearColor(0.9f, 0.9f, 0.9f), 0.06f); break;
			}
			M->SetTextureParameterValue(TEXT("BaseTex"), MakeTexture(P, S, true));
			// the texture carries the pattern; the tint carries the colour (kept desaturated)
			M->SetVectorParameterValue(TEXT("Tint"), D.S == EYRSurface::HoleDark ? D.Tint : FLinearColor(1.f, 1.f, 1.f));
			M->SetScalarParameterValue(TEXT("Roughness"), D.Rough);
		}
		else
		{
			M->SetVectorParameterValue(TEXT("Color"), D.Tint);
		}
		Surfaces[static_cast<int32>(D.S)] = M;
	}
}

UMaterialInterface* UYRMaterials::Get(EYRSurface S) const
{
	return Surfaces.IsValidIndex(static_cast<int32>(S)) ? Surfaces[static_cast<int32>(S)] : nullptr;
}

UMaterialInstanceDynamic* UYRMaterials::Troffer(float Brightness, float Warmth)
{
	const int32 B = FMath::Clamp(FMath::RoundToInt(Brightness * 10), 0, 15);
	const int32 W = FMath::Clamp(FMath::RoundToInt(Warmth * 4), 0, 4);
	const int32 Key = B * 8 + W;
	if (TObjectPtr<UMaterialInstanceDynamic>* Found = Troffers.Find(Key)) return *Found;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(EmissiveParent, this);
	// pale yellowish white; warmer tubes lean slightly amber
	const FLinearColor C = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.98f, 0.90f), FLinearColor(1.f, 0.90f, 0.70f), W / 4.f);
	M->SetVectorParameterValue(TEXT("Emissive"), C);
	M->SetScalarParameterValue(TEXT("Strength"), B / 10.f * 6.f);
	M->SetVectorParameterValue(TEXT("Color"), C * (B > 0 ? 1.f : 0.3f)); // fallback parent
	Troffers.Add(Key, M);
	return M;
}
