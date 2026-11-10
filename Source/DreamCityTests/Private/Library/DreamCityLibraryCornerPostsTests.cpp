// Copyright DreamMoon. All Rights Reserved.

// The library's corner profiles stand a row of short posts along the kerb round each corner of a junction where a road's class
// says CornerPosts: on the sidewalk just back from the kerb, 1.2 m or so apart and as far from either end of the corner, where
// the crossings start; round the corners traffic turns round, not along the straight kerb across from a road that ends on
// another, and none round a dead end; none where no class says so.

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
	/** Two avenues crossing at the origin, and a third ending on the first 80 m east of it, from the north: a T. */
	const TCHAR* const PostsCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city LibraryPosts(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Main  = line((-190m, 0m), (190m, 0m), Class = Avenue);
        Cross = line((0m, -190m), (0m, 190m), Class = Avenue);
        Side  = line((80m, 0m), (80m, 120m), Class = Avenue);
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
	const int32 Crossroads = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 4; });
	const int32 Tee = Layout.Network.Nodes.IndexOfByPredicate([](const FDreamCityNode& Each) { return Each.Links.Num() == 3; });
	if (!TestTrue(TEXT("the avenues cross, and the third ends on the first"), Crossroads != INDEX_NONE && Tee != INDEX_NONE
		&& Layout.Streets.Junctions.IsValidIndex(Crossroads) && Layout.Streets.Junctions.IsValidIndex(Tee)))
	{
		return false;
	}

	// Each post by the nearest kerb of the crossroads or the T: just back from it -- its middle 22 cm from it -- and not by
	// either end of the corner, where its crossings start: 1.2 m from it or more.
	TMap<TPair<int32, int32>, int32> ByCorner;
	int32 Astray = 0;
	for (const FVector& Post : Standing)
	{
		const FVector2D At(Post);
		TPair<int32, int32> Nearest(INDEX_NONE, INDEX_NONE);
		double Best = TNumericLimits<double>::Max();
		for (const int32 Node : { Crossroads, Tee })
		{
			const TArray<TArray<FVector2D>>& Kerbs = Layout.Streets.Junctions[Node].Kerbs;
			for (int32 Kerb = 0; Kerb < Kerbs.Num(); ++Kerb)
			{
				const double Distance = FromLine(At, Kerbs[Kerb]);
				if (Distance < Best)
				{
					Best = Distance;
					Nearest = TPair<int32, int32>(Node, Kerb);
				}
			}
		}
		const TArray<FVector2D>* Kerb = Nearest.Key != INDEX_NONE && !Layout.Streets.Junctions[Nearest.Key].Kerbs[Nearest.Value].IsEmpty()
			? &Layout.Streets.Junctions[Nearest.Key].Kerbs[Nearest.Value] : nullptr;
		const double FromEnds = Kerb ? FMath::Min(FVector2D::Distance(At, (*Kerb)[0]), FVector2D::Distance(At, Kerb->Last())) : 0.0;
		if (!Kerb || Best < 18.0 || Best > 26.0 || FromEnds < 110.0)
		{
			++Astray;
			AddInfo(FString::Printf(TEXT("a post at %s, %.0f cm from the kerb, %.0f from its corner's nearer end"), *At.ToString(), Best, FromEnds));
			continue;
		}
		++ByCorner.FindOrAdd(Nearest);
	}
	TestEqual(TEXT("every post by a kerb of a junction, just back from it, clear of the corners' ends"), Astray, 0);

	// Round each of the crossroads' four corners, the kerb a quarter circle 6 m round: some 9.4 m of it, a metre clear at either
	// end, a post every 1.2 m or so.
	for (int32 Kerb = 0; Kerb < Layout.Streets.Junctions[Crossroads].Kerbs.Num(); ++Kerb)
	{
		const int32 Count = ByCorner.FindRef(TPair<int32, int32>(Crossroads, Kerb));
		TestTrue(FString::Printf(TEXT("a row of posts round each corner of the crossroads (%d)"), Count), Count >= 5 && Count <= 7);
	}
	// Round the T's two corners by the road that ends there, and none along the kerb across from it, which runs straight on.
	int32 Turned = 0;
	int32 Straight = 0;
	for (int32 Kerb = 0; Kerb < Layout.Streets.Junctions[Tee].Kerbs.Num(); ++Kerb)
	{
		const TArray<FVector2D>& Line = Layout.Streets.Junctions[Tee].Kerbs[Kerb];
		const bool bAcross = !Line.IsEmpty() && Line[Line.Num() / 2].Y < Layout.Streets.NodeCenters[Tee].Y;
		(bAcross ? Straight : Turned) += ByCorner.FindRef(TPair<int32, int32>(Tee, Kerb)) > 0 ? 1 : 0;
	}
	TestEqual(TEXT("posts round both of the T's corners"), Turned, 2);
	TestEqual(TEXT("none along the kerb across from the road that ends there"), Straight, 0);

	// None where no class says so.
	FDreamCityLayout Plain;
	TestEqual(TEXT("none where no class says CornerPosts"), Posts(*this, TEXT("false"), Plain).Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
