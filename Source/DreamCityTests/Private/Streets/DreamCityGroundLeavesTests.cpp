// Copyright DreamMoon. All Rights Reserved.

// Where the ground's fallen leaves lie and how high the ground is there, a metre a pixel, a map a cell (DreamCityGroundLeaves.h),
// and the city keeping them apart from the rest of it, each read when asked for (UDreamCityData::GroundLeaves).

#include "DreamCityData.h"
#include "DreamCityGroundLeaves.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundLeavesTests
{
	/** A rectangle of a kind, X0 to X1 and Y0 to Y1 at Z, facing up -- or an upright face along Y = Y0 from Z to Z1. */
	void AddQuad(FDreamCitySurfaceMesh& Mesh, const double X0, const double X1, const double Y0, const double Y1, const double Z)
	{
		const int32 First = Mesh.Positions.Num();
		Mesh.Positions.Append({ FVector3f(X0, Y0, Z), FVector3f(X1, Y0, Z), FVector3f(X1, Y1, Z), FVector3f(X0, Y1, Z) });
		Mesh.UVs.Append({ FVector2f(0, 0), FVector2f(0, 0), FVector2f(0, 0), FVector2f(0, 0) });
		Mesh.Indices.Append({ First, First + 1, First + 2, First, First + 2, First + 3 });
	}

	void AddFace(FDreamCitySurfaceMesh& Mesh, const double X0, const double X1, const double Y, const double Z0, const double Z1)
	{
		const int32 First = Mesh.Positions.Num();
		Mesh.Positions.Append({ FVector3f(X0, Y, Z0), FVector3f(X1, Y, Z0), FVector3f(X1, Y, Z1), FVector3f(X0, Y, Z1) });
		Mesh.UVs.Append({ FVector2f(0, 0), FVector2f(0, 0), FVector2f(0, 0), FVector2f(0, 0) });
		Mesh.Indices.Append({ First, First + 2, First + 1, First, First + 3, First + 2 });
	}

	FDreamCitySurfaceMesh& Surface(TArray<FDreamCitySurfaceMesh>& Surfaces, const EDreamCitySurfaceKind Kind)
	{
		FDreamCitySurfaceMesh& Mesh = Surfaces.AddDefaulted_GetRef();
		Mesh.Kind = Kind;
		return Mesh;
	}

	/** A street across the first cell: its carriageway 20 to 30 m, a kerb along it at 30 m (its face and a 15 cm top), its
	 *  sidewalk 15 cm up to 50 m, a lot beyond; a roof over the sidewalk; and water alone in the next cell. */
	TArray<FDreamCitySurfaceMesh> Street(TArray<FDreamCityLot>& OutLots)
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		AddQuad(Surface(Surfaces, EDreamCitySurfaceKind::Carriageway), 0, 12800, 2000, 3000, 0);
		FDreamCitySurfaceMesh& Kerb = Surface(Surfaces, EDreamCitySurfaceKind::Kerb);
		AddFace(Kerb, 0, 12800, 3000, -5, 15);
		AddQuad(Kerb, 0, 12800, 3000, 3015, 15);
		AddQuad(Surface(Surfaces, EDreamCitySurfaceKind::Sidewalk), 0, 12800, 3015, 5000, 15);
		AddQuad(Surface(Surfaces, EDreamCitySurfaceKind::Building), 6400, 7000, 3500, 4500, 1000);
		AddQuad(Surface(Surfaces, EDreamCitySurfaceKind::Water), 12900, 25000, 100, 12000, -50);
		FDreamCityLot& Lot = OutLots.AddDefaulted_GetRef();
		Lot.Polygon = { FVector2D(0, 5000), FVector2D(12800, 5000), FVector2D(12800, 8000), FVector2D(0, 8000) };
		return Surfaces;
	}

	int32 PixelAt(const double X, const double Y)
	{
		using namespace DreamCity::GroundLeaves;
		return FMath::FloorToInt32(Y / PixelSize) * Pixels + FMath::FloorToInt32(X / PixelSize);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundLeavesMapTest, "DreamCity.Streets.Leaves.TheGroundsLeavesAreMappedWhereTheyGather",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundLeavesMapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityGroundLeavesTests;
	TArray<FDreamCityLot> Lots;
	const TArray<FDreamCitySurfaceMesh> Surfaces = Street(Lots);
	const TArray<FDreamCityGroundLeavesMap> Maps = DreamCity::GroundLeaves::Make(Surfaces, Lots);
	if (!TestEqual(TEXT("a map of the street's cell, none of the water's"), Maps.Num(), 1) || !TestTrue(TEXT("the street's"), Maps[0].Cell == FIntPoint(0, 0)))
	{
		return false;
	}
	const FDreamCityGroundLeavesMap& Map = Maps[0];
	const auto Litter = [&Map](const double X, const double Y) { return Map.LitterAt(PixelAt(X, Y)); };
	const auto Height = [&Map](const double X, const double Y) { return Map.HeightAt(PixelAt(X, Y)); };
	TestEqual(TEXT("none in the carriageway's middle"), Litter(500, 2550), 0.0f);
	TestEqual(TEXT("none a metre and more from its kerb"), Litter(500, 2850), 0.0f);
	TestEqual(TEXT("all in its gutter, the last metre to the kerb"), Litter(500, 2950), 1.0f, 0.01f);
	TestEqual(TEXT("and on the road there"), Height(500, 2950), 0.0f, 0.2f);
	TestEqual(TEXT("all on the sidewalk"), Litter(500, 4050), 1.0f, 0.01f);
	TestEqual(TEXT("its height the sidewalk's, a kerb up"), Height(500, 4050), 15.0f, 0.2f);
	TestEqual(TEXT("half again at the lot's edge, a wall's foot"), Litter(500, 4950), 1.5f, 0.01f);
	TestEqual(TEXT("under a roof as on the sidewalk: no roof in the map"), Litter(6650, 4050), 1.0f, 0.01f);
	TestEqual(TEXT("and as high as the sidewalk"), Height(6650, 4050), 15.0f, 0.2f);
	TestEqual(TEXT("none in the lot, nothing laid there"), Litter(500, 6050), 0.0f);

	// Kept as they are, a row's heights as differences.
	FDreamCityGroundLeavesMap Read;
	TestTrue(TEXT("read back from its bytes"), Read.Decode(Map.Encode()) && Read.Heights == Map.Heights && Read.Litter == Map.Litter);
	TestFalse(TEXT("not from bytes that are no map's"), Read.Decode(TArray<uint8>({ 1, 2, 3 })));

	// The city keeps them apart, each read when asked for -- and as they were, once copied.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	Data->SetGroundLeaves(Maps);
	TestNotNull(TEXT("the street's cell's record"), Data->FindGroundLeaves(FIntPoint(0, 0)));
	TestNull(TEXT("none for the water's"), Data->FindGroundLeaves(FIntPoint(1, 0)));
	FDreamCityGroundLeavesMap Kept;
	TestTrue(TEXT("read when asked for, as it was made"), Data->ReadGroundLeaves(FIntPoint(0, 0), Kept) && Kept.Heights == Map.Heights && Kept.Litter == Map.Litter
		&& Kept.Base == Map.Base && Kept.Step == Map.Step);
	UDreamCityData* Copy = DuplicateObject<UDreamCityData>(Data.Get(), GetTransientPackage());
	FDreamCityGroundLeavesMap Copied;
	TestTrue(TEXT("and once the city is copied"), Copy && Copy->ReadGroundLeaves(FIntPoint(0, 0), Copied) && Copied.Litter == Map.Litter && Copied.Heights == Map.Heights);
	return true;
}

#endif
