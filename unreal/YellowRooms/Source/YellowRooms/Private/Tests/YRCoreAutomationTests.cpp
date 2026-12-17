// In-engine automation tests (Session Frontend > Automation, or
//   UnrealEditor-Cmd YellowRooms.uproject -ExecCmds="Automation RunTests YellowRooms" -unattended -nullrhi)
// They run the spatial core inside the engine build (same compiler settings as the game) and check
// the invariants the game layer relies on. The full logic suite is Tests/Core (standalone).
#include "Misc/AutomationTest.h"
#include "Core/YRDirector.h"
#include "YRConvert.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRWorldBuildTest, "YellowRooms.Core.WorldBuild", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRWorldBuildTest::RunTest(const FString& Parameters)
{
	yr::World A, B;
	yr::StartInfo SA, SB;
	TestTrue(TEXT("builds"), yr::BuildStartingWorld(A, 20190513, SA) && yr::BuildStartingWorld(B, 20190513, SB));
	TestEqual(TEXT("deterministic"), static_cast<uint64>(A.Digest()), static_cast<uint64>(B.Digest()));
	const std::vector<yr::Solid> All = A.Solids();
	const auto Defects = yr::FindDefects(All, {}, [&](int O) -> const yr::Rect* { return O >= 0 ? &A.Region(O).rect : nullptr; });
	TestEqual(TEXT("no geometry defects"), static_cast<int32>(Defects.size()), 0);
	TestFalse(TEXT("start is free"), A.occ.SolidAt(SA.x, SA.z));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRConvertTest, "YellowRooms.Core.Convert", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRConvertTest::RunTest(const FString& Parameters)
{
	for (double Yaw : {0.0, 0.7, -2.1, 3.0})
	{
		const double Back = YRConv::YawFromUE(YRConv::YawToUE(Yaw));
		TestTrue(TEXT("yaw round trip"), FMath::Abs(FMath::Sin(Back - Yaw)) < 1e-9 && FMath::Cos(Back - Yaw) > 0);
		// the core's facing direction and Unreal's forward vector agree
		const FVector F = FRotator(0.f, static_cast<float>(YRConv::YawToUE(Yaw)), 0.f).Vector();
		TestTrue(TEXT("forward agrees"), FMath::Abs(F.X - (-FMath::Sin(Yaw))) < 1e-5 && FMath::Abs(F.Y - (-FMath::Cos(Yaw))) < 1e-5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FYRExploreTest, "YellowRooms.Core.Explore", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FYRExploreTest::RunTest(const FString& Parameters)
{
	yr::World W;
	yr::StartInfo S;
	yr::BuildStartingWorld(W, 4242, S);
	yr::Director D(W, 9);
	int32 Visible = 0;
	D.onCommit = [&](const std::vector<int>& Regs) { for (int R : Regs) if (D.visible[static_cast<size_t>(R)] && !D.lastCommitGradual) ++Visible; };
	double X = S.x, Z = S.z, Yaw = S.yaw;
	yr::Rng R(3);
	for (int32 F = 0; F < 60 * 120; ++F)
	{
		if (R() < 0.02) Yaw += R.Range(-1.5, 1.5);
		const double Nx = X - FMath::Sin(Yaw) * 0.025, Nz = Z - FMath::Cos(Yaw) * 0.025;
		if (W.occ.SolidAt(Nx, Nz) || W.occ.SolidAt(Nx + 0.25, Nz) || W.occ.SolidAt(Nx - 0.25, Nz) || W.occ.SolidAt(Nx, Nz + 0.25) || W.occ.SolidAt(Nx, Nz - 0.25)) Yaw += 2.0;
		else { X = Nx; Z = Nz; }
		D.Update(1.0 / 60, yr::Camera2D{X, Z, Yaw, 1.6}, true);
	}
	TestEqual(TEXT("nothing committed in view"), Visible, 0);
	TestTrue(TEXT("topology valid"), W.topology.Valid());
	return true;
}

#endif
