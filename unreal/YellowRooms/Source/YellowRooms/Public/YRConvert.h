// Conversion between the spatial core (metres, plan in X/Z, yaw 0 = facing -z) and Unreal
// (centimetres, plan in X/Y, Z up, yaw in degrees with 0 = +X).
#pragma once

#include "CoreMinimal.h"
#include "Core/YRTypes.h"

namespace YRConv
{
	constexpr double M = 100.0; // cm per metre

	inline FVector ToUE(double X, double Z, double H = 0.0) { return FVector(X * M, Z * M, H * M); }
	inline void FromUE(const FVector& V, double& X, double& Z) { X = V.X / M; Z = V.Y / M; }

	/** Core yaw (radians, facing (-sin, -cos)) -> Unreal yaw (degrees). */
	inline double YawToUE(double Yaw) { return FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(Yaw), -FMath::Sin(Yaw))); }
	/** Unreal yaw (degrees) -> core yaw (radians). */
	inline double YawFromUE(double YawDeg)
	{
		const double R = FMath::DegreesToRadians(YawDeg);
		return FMath::Atan2(-FMath::Cos(R), -FMath::Sin(R));
	}
	inline FBox2D Rect(const yr::Rect& R) { return FBox2D(FVector2D(R.x0 * M, R.z0 * M), FVector2D(R.x1 * M, R.z1 * M)); }
}
