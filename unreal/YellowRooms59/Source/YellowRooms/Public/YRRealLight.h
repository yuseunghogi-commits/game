// Whether light is worked out for real: Lumen follows it from surface to surface with traced rays, every lamp casts
// shadows, and what is smooth mirrors the room. Where the graphics card cannot trace rays the lamps get the stand-ins the
// game was first built with instead: even light, and a cone from the floor for each lamp.
#pragma once

#include "CoreMinimal.h"

namespace YRRealLight
{
	/** Decided from the settings, the project and the graphics card; says why in the log the first time. Game thread, once a world runs. */
	bool Runs();
}

/** How a level's lamps are set when light is worked out for real, against what they are with the stand-ins. */
struct FYRRealLamps
{
	bool bOn = false;
	float Gain = 1.f;   // on a lamp's flux
	float Fill = 0.35f; // on the even light: what is left of it stands for the light that has met more than two surfaces
	float Reach = 1.6f; // on the radius: nothing leaks through walls now
	float Up = 0.45f;   // on the flux again: what a glass shade sends up besides
	float UpCm = 0.f;   // and how far above the light that shines down that comes from
};
