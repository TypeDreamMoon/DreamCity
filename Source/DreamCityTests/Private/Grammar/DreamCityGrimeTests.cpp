// Copyright DreamMoon. All Rights Reserved.

// Grime as a bake keeps it: a piece's grime and how high it stands over its ground run beside the transforms of its group,
// none for the pieces without, through gathering, appending and saving.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrimeGroupTest, "DreamCity.Grammar.Grime.AGroupKeepsItsPiecesGrimeBesideThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrimeGroupTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	const auto Piece = [](const double X, const float Grime, const float Rise)
	{
		FDreamCityPlacedPiece Out;
		Out.Mesh = TEXT("/Game/Kit/SM_Panel");
		Out.Transform = FTransform(FVector(X, 0, 0));
		Out.Grime = Grime;
		Out.Rise = Rise;
		return Out;
	};
	// Clean pieces carry no grime at all; once one is grimy, the others before and after are clean beside it.
	Target.AddPiece(Piece(0, 0.0f, 0.0f), FDreamCityId());
	TestTrue(TEXT("no grime, none kept"), Groups.Num() == 1 && Groups[0].Grimes.IsEmpty());
	Target.AddPiece(Piece(100, 0.6f, 300.0f), FDreamCityId());
	Target.AddPiece(Piece(200, 0.0f, 0.0f), FDreamCityId());
	const TArray<FVector2f> Expected = { FVector2f::ZeroVector, FVector2f(0.6f, 300.0f), FVector2f::ZeroVector };
	TestTrue(TEXT("grime and rise beside the transforms"), Groups[0].Grimes == Expected);

	// Gathered into another target after one without grime, and saved and read back.
	TArray<FDreamCitySurfaceMesh> MoreSurfaces;
	TArray<FDreamCityInstanceGroup> More;
	FDreamCityBuildingTarget Into(MoreSurfaces, More);
	Into.AddPiece(Piece(300, 0.0f, 0.0f), FDreamCityId());
	Into.Append(Surfaces, Groups);
	TestTrue(TEXT("appended, the clean piece before has none"), More.Num() == 1 && More[0].Grimes == TArray<FVector2f>({ FVector2f::ZeroVector, FVector2f::ZeroVector, FVector2f(0.6f, 300.0f), FVector2f::ZeroVector }));

	FDreamCityInstanceGroup Written = More[0];
	Written.bDecal = true;
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	Written.Serialize(Writer);
	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersions(Writer.GetCustomVersions());
	FDreamCityInstanceGroup Read;
	Read.Serialize(Reader);
	TestTrue(TEXT("grime and the decal saved and read back"), !Reader.IsError() && Reader.AtEnd() && Read.Grimes == Written.Grimes && Read.bDecal);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
