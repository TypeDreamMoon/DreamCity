// Copyright DreamMoon. All Rights Reserved.

// A city's ground looked down at (DreamCity::Ground): its layers over a point from its asset, a raised road's over the street,
// what is no ground left out; and, drawn in a game's world, whether it collides yet -- cooking as it is drawn, at once where
// the project says so -- a ray down on every channel finding it a metre apart everywhere, never a decal, and the asset's
// height under it to two centimetres.

#include "Components/DynamicMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityGround.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundTests
{
	/** A square of ground, its corners at Z, of Kind. */
	FDreamCitySurfaceMesh Square(const EDreamCitySurfaceKind Kind, const FVector2D& Min, const FVector2D& Max, const double Z)
	{
		FDreamCitySurfaceMesh Mesh;
		Mesh.Kind = Kind;
		Mesh.Positions = { FVector3f(Min.X, Min.Y, Z), FVector3f(Max.X, Min.Y, Z), FVector3f(Max.X, Max.Y, Z), FVector3f(Min.X, Max.Y, Z) };
		Mesh.Indices = { 0, 1, 2, 0, 2, 3 };
		return Mesh;
	}

	/** A world played as a game's, its physics stepped, with no floor: what is hit is the city's. */
	struct FGameWorld
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		FGameWorld()
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}

		~FGameWorld()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick()
		{
			World->Tick(LEVELTICK_All, 1.0f / 60.0f);
			++GFrameCounter;
		}
	};

	/** Where City's ground lies, in plan. */
	FBox2D GroundOf(const UDreamCityData& City)
	{
		FBox2D Box(ForceInit);
		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			if (DreamCity::Ground::IsGround(Surface.Kind))
			{
				for (const FVector3f& Point : Surface.Positions)
				{
					Box += FVector2D(Point.X, Point.Y);
				}
			}
		}
		return Box;
	}
}

namespace DreamCityGroundTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundLayersTest, "DreamCity.Ground.TheLayersOverAPointAreTheAssetsGroundHighestFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundLayersTest::RunTest(const FString& Parameters)
{
	// A sidewalk 20 m square at 0; a raised road's deck over half of it at 6 m; a building's face standing up through it; and
	// lettering over the deck, which is no ground.
	TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>());
	City->Surfaces.Add(Square(EDreamCitySurfaceKind::Sidewalk, FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0), 0.0));
	City->Surfaces.Add(Square(EDreamCitySurfaceKind::Carriageway, FVector2D(0.0, 0.0), FVector2D(1000.0, 2000.0), 600.0));
	FDreamCitySurfaceMesh Face;
	Face.Kind = EDreamCitySurfaceKind::Building;
	Face.Positions = { FVector3f(500.0, 0.0, 0.0), FVector3f(500.0, 2000.0, 0.0), FVector3f(500.0, 2000.0, 900.0), FVector3f(500.0, 0.0, 900.0) };
	Face.Indices = { 0, 1, 2, 0, 2, 3 };
	City->Surfaces.Add(Face);
	City->Surfaces.Add(Square(EDreamCitySurfaceKind::Lettering, FVector2D(0.0, 0.0), FVector2D(1000.0, 2000.0), 700.0));

	TArray<FDreamCityGroundLayer> Layers;
	DreamCity::Ground::HeightsAt(*City, FVector2D(300.0, 300.0), Layers);
	TestTrue(TEXT("under the deck: the deck, then the sidewalk"), Layers.Num() == 2 && FMath::IsNearlyEqual(Layers[0].Z, 600.0) && Layers[0].Kind == EDreamCitySurfaceKind::Carriageway
		&& FMath::IsNearlyEqual(Layers[1].Z, 0.0) && Layers[1].Kind == EDreamCitySurfaceKind::Sidewalk);
	double Z = 0.0;
	TestTrue(TEXT("looked at from above: the deck"), DreamCity::Ground::HeightAt(*City, FVector2D(300.0, 300.0), Z) && FMath::IsNearlyEqual(Z, 600.0));
	TestTrue(TEXT("from under the deck: the sidewalk"), DreamCity::Ground::HeightAt(*City, FVector2D(300.0, 300.0), Z, 500.0) && FMath::IsNearlyEqual(Z, 0.0));
	DreamCity::Ground::HeightsAt(*City, FVector2D(1500.0, 300.0), Layers);
	TestTrue(TEXT("past the deck: the sidewalk alone"), Layers.Num() == 1 && FMath::IsNearlyEqual(Layers[0].Z, 0.0));
	TestFalse(TEXT("off the city: nothing"), DreamCity::Ground::HeightAt(*City, FVector2D(-500.0, 300.0), Z));
	// Baked anew, its grid made again.
	City->Surfaces[0] = Square(EDreamCitySurfaceKind::Sidewalk, FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0), 15.0);
	City->Surfaces.Add(Square(EDreamCitySurfaceKind::Plaza, FVector2D(3000.0, 0.0), FVector2D(4000.0, 1000.0), 30.0));
	TestTrue(TEXT("a city baked again is asked of anew"), DreamCity::Ground::HeightAt(*City, FVector2D(3500.0, 500.0), Z) && FMath::IsNearlyEqual(Z, 30.0));
	return true;
}
}

namespace DreamCityGroundTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundDrawnTest, "DreamCity.Ground.ARayDownFindsTheDrawnGroundEverywhereOnEveryChannel",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundDrawnTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& City = *Town.Data;
	const FBox2D Ground = GroundOf(City);
	if (!TestTrue(TEXT("the town has ground"), Ground.bIsValid))
	{
		return false;
	}
	UDreamCityGroundSettings* Settings = GetMutableDefault<UDreamCityGroundSettings>();
	const bool bWas = Settings->bCollideAtOnce;
	ON_SCOPE_EXIT
	{
		Settings->bCollideAtOnce = bWas;
	};
	// A point of its ground, the middle of its first ground triangle.
	FVector2D Somewhere = Ground.GetCenter();
	for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
	{
		if (DreamCity::Ground::IsGround(Surface.Kind) && Surface.Indices.Num() >= 3)
		{
			const FVector3f Middle = (Surface.Positions[Surface.Indices[0]] + Surface.Positions[Surface.Indices[1]] + Surface.Positions[Surface.Indices[2]]) / 3.0f;
			Somewhere = FVector2D(Middle.X, Middle.Y);
			break;
		}
	}

	// Collided at once: drawn and found in the same frame.
	{
		Settings->bCollideAtOnce = true;
		FGameWorld Played;
		ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
		Actor->City = Town.Data.Get();
		Actor->Redraw();
		FHitResult Hit;
		TestEqual(TEXT("collided at once: its ground collides as it is drawn"), DreamCity::Ground::CollisionAt(*Played.World, Somewhere), EDreamCityGroundCollision::Ready);
		TestTrue(TEXT("and a ray down finds it in the same frame"), DreamCity::Ground::Trace(*Played.World, Somewhere, FDreamCityGroundTrace(), Hit));
	}

	// Cooked on another thread: drawn, not colliding yet, then colliding; and everywhere then.
	Settings->bCollideAtOnce = false;
	FGameWorld Played;
	ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
	Actor->City = Town.Data.Get();
	TestEqual(TEXT("before it is drawn: nothing drawn there"), DreamCity::Ground::CollisionAt(*Played.World, Somewhere), EDreamCityGroundCollision::NotDrawn);
	Actor->Redraw();
	TestNotEqual(TEXT("drawn: something drawn there"), DreamCity::Ground::CollisionAt(*Played.World, Somewhere), EDreamCityGroundCollision::NotDrawn);
	const FVector2D Off = Ground.Max + FVector2D(10000.0);
	TestEqual(TEXT("off the town: nothing drawn"), DreamCity::Ground::CollisionAt(*Played.World, Off), EDreamCityGroundCollision::NotDrawn);
	// Every cell's ground colliding within ten seconds of frames.
	bool bAll = false;
	for (int32 Frame = 0; Frame < 600 && !bAll; ++Frame)
	{
		Played.Tick();
		bAll = true;
		for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : Actor->GetPreviewCells())
		{
			bAll &= !Cell.Value.Surfaces || Cell.Value.Surfaces->BodyInstance.IsValidBodyInstance();
		}
	}
	if (!TestTrue(TEXT("its ground collides within ten seconds"), bAll))
	{
		return false;
	}
	TestEqual(TEXT("and is said to"), DreamCity::Ground::CollisionAt(*Played.World, Somewhere), EDreamCityGroundCollision::Ready);

	// A metre apart over all of it, wherever the asset has ground: a ray down on Visibility and on Camera hits, the city's
	// ground alone is found, never a decal, and the asset's height under it to two centimetres.
	TSet<const UPrimitiveComponent*> Decals;
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : Actor->GetPreviewCells())
	{
		if (Cell.Value.Decals)
		{
			Decals.Add(Cell.Value.Decals.Get());
		}
	}
	int32 Points = 0;
	int32 Missed = 0;
	int32 MissedChannels = 0;
	int32 OnDecals = 0;
	int32 Off2cm = 0;
	double Worst = 0.0;
	FVector2D WorstAt = FVector2D::ZeroVector;
	FVector2D FirstMiss = FVector2D::ZeroVector;
	for (double Y = FMath::CeilToDouble(Ground.Min.Y / 100.0) * 100.0 + 50.0; Y < Ground.Max.Y; Y += 100.0)
	{
		for (double X = FMath::CeilToDouble(Ground.Min.X / 100.0) * 100.0 + 50.0; X < Ground.Max.X; X += 100.0)
		{
			const FVector2D Point(X, Y);
			double Z = 0.0;
			if (!DreamCity::Ground::HeightAt(City, Point, Z))
			{
				continue;
			}
			++Points;
			FHitResult Hit;
			FDreamCityGroundTrace Down;
			Down.Top = Z + 1000.0;
			if (!DreamCity::Ground::Trace(*Played.World, Point, Down, Hit))
			{
				FirstMiss = Missed == 0 ? Point : FirstMiss;
				++Missed;
				continue;
			}
			const double Gap = FMath::Abs(Hit.ImpactPoint.Z - Z);
			if (Gap > 2.0)
			{
				++Off2cm;
			}
			if (Gap > Worst)
			{
				Worst = Gap;
				WorstAt = Point;
			}
			for (const ECollisionChannel Channel : { ECC_Visibility, ECC_Camera })
			{
				Down.bGroundOnly = false;
				Down.Channel = Channel;
				FHitResult Any;
				if (!DreamCity::Ground::Trace(*Played.World, Point, Down, Any))
				{
					++MissedChannels;
				}
				else if (Decals.Contains(Any.GetComponent()))
				{
					++OnDecals;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d points a metre apart: %d missed, %d missed on a channel, %d on a decal, %d more than 2 cm off the asset's height (worst %.2f cm at %s)"),
		Points, Missed, MissedChannels, OnDecals, Off2cm, Worst, *WorstAt.ToString()));
	TestTrue(TEXT("points looked at"), Points > 1000);
	TestEqual(FString::Printf(TEXT("the city's ground found at every point (first missed at %s)"), *FirstMiss.ToString()), Missed, 0);
	TestEqual(TEXT("on Visibility and Camera too"), MissedChannels, 0);
	TestEqual(TEXT("never a decal"), OnDecals, 0);
	TestEqual(TEXT("the asset's height under it to two centimetres"), Off2cm, 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
