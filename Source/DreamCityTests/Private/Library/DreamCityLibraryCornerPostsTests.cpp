// Copyright DreamMoon. All Rights Reserved.

// The library's corner profiles stand a row of short posts along the kerb round each corner of a junction where a road's class
// says CornerPosts: on the sidewalk just back from the kerb, a metre clear of either end of the corner, where the crossings
// start, and none round a dead end; none where no class says so.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreets.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryCornerPostsTests
{
	const TCHAR* const PostsCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city LibraryPosts(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Main  = line((-190m, 0m), (190m, 0m), Class = Avenue);
        Cross = line((0m, -190m), (0m, 190m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (2, 2); Corner = 6m; Crossing = 4m; Corners = CornerSignals; CornerPosts = {Posts}; }
    }
    district Town { Fill = none; Lots = whole; }
}
)DCT");

	/** Where each of the library's hazard posts stands, the city built and baked. */
	TArray<FVector> Posts(FAutomationTestBase& Test, const TCHAR* Say, FDreamCityLayout& OutLayout)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityTests"), TEXT("LibraryPosts.dct")));
		TArray<FVector> Out;
		if (!Test.TestTrue(TEXT("the city written"), FFileHelper::SaveStringToFile(FString(PostsCity).Replace(TEXT("{Posts}"), Say), *File)))
		{
			return Out;
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
		IFileManager::Get().Delete(*File);
		if (!Test.TestFalse(TEXT("compiles with the library"), City.HasErrors()))
		{
			for (const FDreamCityDiagnostic& Each : City.Diagnostics)
			{
				Test.AddInfo(Each.Message);
			}
			return Out;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		OutLayout = Built.Layout;
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
		// The posts by their mesh, the rest boxes.
		DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return Mesh.Contains(TEXT("SM_HazardPost")); });
		for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
		{
			if (Group.Mesh.Contains(TEXT("SM_HazardPost")))
			{
				for (const FTransform& Transform : Group.Transforms)
				{
					Out.Add(Transform.GetLocation());
				}
			}
		}
		return Out;
	}

	double FromLine(const FVector2D& Point, TConstArrayView<FVector2D> Line)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D Side = Line[Index + 1] - Line[Index];
			const double T = Side.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - Line[Index], Side) / Side.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, Line[Index] + Side * T));
		}
		return Nearest;
	}
}

using namespace DreamCityLibraryCornerPostsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryCornerPostsTest, "DreamCity.Library.PostsStandAlongTheKerbRoundACornerWhereItsClassSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryCornerPostsTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Layout;
	const TArray<FVector> Standing = Posts(*this, TEXT("true"), Layout);
	const int32 Node = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 4; });
	if (!TestTrue(TEXT("the avenues cross"), Node != INDEX_NONE && Layout.Streets.Junctions.IsValidIndex(Node)))
	{
		return false;
	}
	const FDreamCityJunction& Junction = Layout.Streets.Junctions[Node];

	// Round each of the crossroads' four corners, the kerb a quarter circle 6 m round: some 9.4 m of it, a metre clear at either
	// end, a post every 1.2 m or so.
	TArray<int32> ByCorner;
	ByCorner.SetNumZeroed(Junction.Kerbs.Num());
	int32 Astray = 0;
	for (const FVector& Post : Standing)
	{
		const FVector2D At(Post);
		int32 Nearest = INDEX_NONE;
		double Best = TNumericLimits<double>::Max();
		for (int32 Kerb = 0; Kerb < Junction.Kerbs.Num(); ++Kerb)
		{
			const double Distance = FromLine(At, Junction.Kerbs[Kerb]);
			if (Distance < Best)
			{
				Best = Distance;
				Nearest = Kerb;
			}
		}
		// Just back from the kerb -- its middle 22 cm from it -- and not by either end of the corner, where its crossings start.
		const TArray<FVector2D>* Kerb = Junction.Kerbs.IsValidIndex(Nearest) && !Junction.Kerbs[Nearest].IsEmpty() ? &Junction.Kerbs[Nearest] : nullptr;
		const double FromEnds = Kerb ? FMath::Min(FVector2D::Distance(At, (*Kerb)[0]), FVector2D::Distance(At, Kerb->Last())) : 0.0;
		if (!Kerb || Best < 18.0 || Best > 26.0 || FromEnds < 90.0)
		{
			++Astray;
			AddInfo(FString::Printf(TEXT("a post at %s, %.0f cm from the kerb, %.0f from its corner's nearer end"), *At.ToString(), Best, FromEnds));
			continue;
		}
		++ByCorner[Nearest];
	}
	TestEqual(TEXT("every post by a kerb of the crossroads, just back from it, clear of the corners' ends"), Astray, 0);
	TestEqual(TEXT("four corners"), ByCorner.Num(), 4);
	for (const int32 Count : ByCorner)
	{
		TestTrue(FString::Printf(TEXT("a row of posts round each (%d)"), Count), Count >= 5 && Count <= 7);
	}

	// None where no class says so.
	FDreamCityLayout Plain;
	TestEqual(TEXT("none where no class says CornerPosts"), Posts(*this, TEXT("false"), Plain).Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
