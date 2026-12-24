#include "YRRealLight.h"

#include "HAL/IConsoleManager.h"
#include "RHIGlobals.h"
#include "YRSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRLight, Log, All);

namespace
{
	int32 ProjectSays(const TCHAR* Name)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetInt() : 0;
	}
	bool CardCan()
	{
#if defined(GRHISupportsRayTracing)
		return GRHISupportsRayTracing;
#else
		return GRHIGlobals.RayTracing.Supported;
#endif
	}
}

/** The project turns MegaLights on (Config/DefaultEngine.ini). It is made for real light; the stand-ins are lit the plain way. */
static void AllowMegaLights(bool bAllow)
{
	static bool bWeStoppedIt = false;
	if (bAllow && !bWeStoppedIt) return; // left as the player set it
	IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MegaLights.Allowed"));
	if (V) V->Set(bAllow ? 1 : 0, ECVF_SetByCode);
	bWeStoppedIt = !bAllow;
}

bool YRRealLight::Runs()
{
	static int32 Said = -1;
	const EYRRealLight Wanted = UYRSettings::Get().RealLight;
	const bool bProject = ProjectSays(TEXT("r.RayTracing")) != 0, bCard = CardCan();
	const bool bRuns = Wanted == EYRRealLight::Always || (Wanted == EYRRealLight::Auto && bProject && bCard);
	if (Said != static_cast<int32>(bRuns))
	{
		Said = static_cast<int32>(bRuns);
		AllowMegaLights(bRuns);
		UE_LOG(LogYRLight, Log, TEXT("Real light: %s (setting: %s; ray tracing in the project: %s; in the graphics card: %s)"), bRuns ? TEXT("on") : TEXT("off, stand-ins instead"),
			Wanted == EYRRealLight::Always ? TEXT("always") : Wanted == EYRRealLight::Never ? TEXT("never") : TEXT("where it can"), bProject ? TEXT("yes") : TEXT("no"), bCard ? TEXT("yes") : TEXT("no"));
	}
	return bRuns;
}
