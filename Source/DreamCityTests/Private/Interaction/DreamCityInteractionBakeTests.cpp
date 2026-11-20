// Copyright DreamMoon. All Rights Reserved.

// How a city's pieces are used, as the bake keeps it (UDreamCityData::Interaction): every piece whose slot says how, where it
// is drawn, its points where they are as it stands -- stretched, mirrored -- its own lights; the points a grammar marked for
// someone to use, kept there and not among the places; the same baked again; found by cell, kind and distance as finding
// them one by one finds them; and written and read back.

#include "Interaction/DreamCityInteractionFixture.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectReader.h"
#include "Serialization/ObjectWriter.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBakeTest, "DreamCity.Interact.Bake.EveryPieceThatIsUsedIsKeptWhereItIsDrawn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractBakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Interaction;
	const TStrongObjectPtr<UDreamCityData> Data(BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	// Every bench and lamp drawn is an item, at the very transform it is drawn with; no post is.
	TMap<FDreamCityId, FTransform> Drawn;
	int32 Posts = 0;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
		{
			if (Group.Mesh == TEXT("/Game/Street/SM_Bench") || Group.Mesh == TEXT("/Game/Street/SM_Lamp"))
			{
				Drawn.Add(Group.Instances[Index], Group.Transforms[Index]);
			}
			Posts += Group.Mesh == TEXT("/Game/Street/SM_Post") ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("benches and lamps drawn (%d), and posts (%d)"), Drawn.Num(), Posts), Drawn.Num() > 20 && Posts > 4);
	int32 Pieces = 0;
	int32 Marked = 0;
	bool bWhereDrawn = true;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		if (Items.Flags[Item] & DreamCity::Interaction::ItemFlags::Marked)
		{
			++Marked;
			continue;
		}
		++Pieces;
		const FTransform* Transform = Drawn.Find(Items.Pieces[Item]);
		bWhereDrawn &= Transform && Items.TransformOf(Item).Equals(*Transform, 0.01);
	}
	TestEqual(TEXT("an item for every bench and lamp, none for a post"), Pieces, Drawn.Num());
	TestTrue(TEXT("each at the transform it is drawn with"), bWhereDrawn);

	// A bench's three seats and its lie, 46 cm over its foot, 60 cm apart, facing where it faces; one stretched to 3 m, five;
	// one mirrored facing the other way; the lie taking the seats.
	int32 Benches = 0;
	int32 Long = 0;
	bool bSeats = true;
	bool bFacing = true;
	bool bLies = true;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		const FDreamCityInteractionTemplate& Template = Data->Interaction.Templates[Items.Templates[Item]];
		if (Template.Slot != FName(TEXT("Bench")))
		{
			continue;
		}
		const TArray<FDreamCitySpot> Spots = SpotsOf(*Data, Item);
		const int32 Seats = CountOf(Spots, DreamCity::Interaction::Seat);
		const double Along = FVector(Items.Scales[Item]).GetAbsMax();
		Long += Seats == 5 ? 1 : 0;
		Benches += Seats == 3 ? 1 : 0;
		bSeats &= Seats == (Along > 1.2 ? 5 : 3);
		bLies &= CountOf(Spots, DreamCity::Interaction::Lie) == 1;
		const FTransform Piece = Items.TransformOf(Item);
		for (int32 Index = 0; Index + 1 < Seats; ++Index)
		{
			bSeats &= FMath::IsNearlyEqual(Spots[Index].Transform.GetLocation().Z - Piece.GetLocation().Z, 46.0, 0.01);
			bSeats &= Along > 1.2 || FMath::IsNearlyEqual(FVector::Dist(Spots[Index].Transform.GetLocation(), Spots[Index + 1].Transform.GetLocation()), 60.0, 0.01);
			// A seat faces out of the bench's front: the way its mesh's X turned, mirrored where it is.
			const FVector Front = FVector(Piece.TransformVector(FVector::XAxisVector).GetSafeNormal2D());
			bFacing &= Spots[Index].Transform.GetUnitAxis(EAxis::X).Equals(Front, 1e-3);
		}
		for (const FDreamCitySpot& Spot : Spots)
		{
			if (Spot.Kind == DreamCity::Interaction::Lie)
			{
				bLies &= Spot.Point->Blocks.Contains(FName(TEXT("Seat"))) && Spot.Enter.Num() == 1 && FMath::IsNearlyEqual(Spot.Length, 170.0);
			}
			if (Spot.Kind == DreamCity::Interaction::Seat)
			{
				bLies &= Spot.Enter.Num() == 1 && Spot.Enter[0].Equals(Spot.Transform.GetUnitAxis(EAxis::X), 1e-3) && FMath::IsNearlyEqual(Spot.Width, 55.0);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("benches of three seats (%d) and stretched of five (%d)"), Benches, Long), Benches > 4 && Long > 2);
	TestTrue(TEXT("three seats a bench, five a stretched one, 46 cm up and 60 cm apart"), bSeats);
	TestTrue(TEXT("each facing out of its bench's front, mirrored or not"), bFacing);
	TestTrue(TEXT("a lie a bench, taking its seats, its seats come to from their front, 55 cm wide"), bLies);

	// The two benches of a stretch, the one mirrored, face away from each other's fronts.
	// A lamp's light is the lamp's own; and still a light of the city's.
	bool bLit = true;
	int32 Lamps = 0;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		if (Data->Interaction.Templates[Items.Templates[Item]].Slot != FName(TEXT("Lamp")))
		{
			continue;
		}
		++Lamps;
		bLit &= Items.LinkCounts[Item] == 1;
		if (Items.LinkCounts[Item] == 1)
		{
			const FDreamCityId Light = Items.Links[Items.FirstLinks[Item]];
			const FDreamCityPoint* Point = Data->Points.FindByPredicate([&Light](const FDreamCityPoint& Each) { return Each.Id == Light; });
			bLit &= Point && Point->HasTag(DreamCity::PointTags::Light);
		}
	}
	TestTrue(FString::Printf(TEXT("each of the lamps (%d) has its light, one of the city's"), Lamps), Lamps > 4 && bLit);
	// And found by it, as a door is by its door point.
	const TMap<FDreamCityId, int32> ByLink = DreamCity::Interaction::ItemsByLink(Data->Interaction);
	bool bFound = ByLink.Num() == Lamps;
	for (const TPair<FDreamCityId, int32>& Each : ByLink)
	{
		bFound &= Items.LinkCounts[Each.Value] > 0 && Items.Links[Items.FirstLinks[Each.Value]] == Each.Key;
	}
	TestTrue(TEXT("each lamp found by its light"), bFound);

	// The ledges: three seats across each 2 m walk, items of their own, and no longer places among the points.
	TestTrue(FString::Printf(TEXT("ledge seats (%d), three a ledge"), Marked), Marked > 0 && Marked % 3 == 0);
	TestFalse(TEXT("no seat among the points"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Seat); }));

	// Sorted into cells, each item in its own.
	bool bSorted = Items.CellStarts.Num() == Items.Cells.Num() + 1 && Items.CellStarts.Last() == Items.Num();
	for (int32 Cell = 0; bSorted && Cell < Items.Cells.Num(); ++Cell)
	{
		for (int32 Item = Items.CellStarts[Cell]; Item < Items.CellStarts[Cell + 1]; ++Item)
		{
			bSorted &= UDreamCityData::CellOf(FVector(Items.Locations[Item]), Items.CellSize) == Items.Cells[Cell];
		}
	}
	TestTrue(TEXT("every item in the cell it stands in"), bSorted);

	// Baked again, the same items in the same order, each where it was.
	const TStrongObjectPtr<UDreamCityData> Again(BakeUsedTown(*this));
	if (Again)
	{
		const FDreamCityInteractionItems& Second = Again->Interaction.Items;
		bool bSame = Second.Num() == Items.Num();
		for (int32 Item = 0; bSame && Item < Items.Num(); ++Item)
		{
			bSame &= Second.Pieces[Item] == Items.Pieces[Item] && Second.Locations[Item] == Items.Locations[Item] && Second.Templates[Item] == Items.Templates[Item];
		}
		TestTrue(TEXT("baked again, the same items where they were"), bSame);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractIndexTest, "DreamCity.Interact.Index.FindingThemIsFindingEachOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractIndexTest::RunTest(const FString& Parameters)
{
	// Two kinds of item -- a seat alone, and three in a row along 2 m -- strewn over 400 m on three levels, as a city stacks them.
	const int32 Seed = 20261121;
	FRandomStream Random(Seed);
	FDreamCityInteractionData Data;
	FDreamCityInteractionTemplate& One = Data.Templates.AddDefaulted_GetRef();
	FDreamCityKitPoint& Alone = One.Interaction.Points.AddDefaulted_GetRef();
	Alone.Kind = DreamCity::Interaction::Seat;
	Alone.Tags = { TEXT("shade") };
	One.Box = FBox(FVector(-30.0), FVector(30.0));
	FDreamCityInteractionTemplate& Row = Data.Templates.AddDefaulted_GetRef();
	FDreamCityKitPoint& Rowed = Row.Interaction.Points.AddDefaulted_GetRef();
	Rowed.Kind = DreamCity::Interaction::Lean;
	Rowed.At = FVector(0.0, 0.0, 90.0);
	Rowed.Every = 60.0;
	Rowed.Along = FVector::YAxisVector;
	Row.Box = FBox(FVector(-10.0, -100.0, 0.0), FVector(10.0, 100.0, 100.0));
	FDreamCityInteractionItems& Items = Data.Items;
	for (int32 Index = 0; Index < 3000; ++Index)
	{
		const FVector At(Random.FRandRange(-20000.0, 20000.0), Random.FRandRange(-20000.0, 20000.0), 600.0 * Random.RandRange(-1, 1));
		Items.Pieces.Add(FDreamCityId(EDreamCityIdKind::Instance, static_cast<uint64>(Index) * 7919 + 13));
		Items.Locations.Add(FVector3f(At));
		Items.Rotations.Add(FQuat4f(FRotator3f(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f)));
		Items.Scales.Add(FVector3f(1.0f));
		Items.Templates.Add(Index % 2);
		Items.Flags.Add(DreamCity::Interaction::ItemFlags::Points);
		Items.Owners.Add(FDreamCityId());
		Items.FirstLinks.Add(INDEX_NONE);
		Items.LinkCounts.Add(0);
	}
	Items.Reach = 101.0;
	DreamCity::Interaction::SortIntoCells(Items);

	TArray<FDreamCitySpot> Every;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		DreamCity::Interaction::SpotsOf(Data, Item, Every);
	}
	TestEqual(TEXT("a seat and three leans, item after item"), Every.Num(), 1500 + 1500 * 3);
	bool bAll = true;
	for (int32 Query = 0; Query < 1000 && bAll; ++Query)
	{
		FDreamCitySpotQuery Asked;
		Asked.Location = FVector(Random.FRandRange(-21000.0, 21000.0), Random.FRandRange(-21000.0, 21000.0), 600.0 * Random.RandRange(-1, 1) + Random.FRandRange(-200.0, 200.0));
		Asked.Radius = Random.FRandRange(100.0, 6000.0);
		Asked.Below = 300.0;
		Asked.Above = 300.0;
		if (Query % 3 == 1)
		{
			Asked.Kinds = { DreamCity::Interaction::Lean };
		}
		if (Query % 5 == 2)
		{
			Asked.Tags = { TEXT("shade") };
		}
		Asked.Max = Query % 4 == 0 ? 5 : 0;
		TArray<FDreamCitySpot> Found;
		DreamCity::Interaction::FindSpots(Data, Asked, Found);
		// One by one: every point, kept as the query keeps it, nearest first as it orders them.
		TArray<const FDreamCitySpot*> Want;
		for (const FDreamCitySpot& Spot : Every)
		{
			const FVector At = Spot.Transform.GetLocation();
			if (FVector2D::Distance(FVector2D(At), FVector2D(Asked.Location)) <= Asked.Radius && At.Z >= Asked.Location.Z - Asked.Below && At.Z <= Asked.Location.Z + Asked.Above
				&& (Asked.Kinds.IsEmpty() || Asked.Kinds.Contains(Spot.Kind)) && (Asked.Tags.IsEmpty() || Spot.Point->Tags.Contains(TEXT("shade"))))
			{
				Want.Add(&Spot);
			}
		}
		Want.Sort([&Asked](const FDreamCitySpot& A, const FDreamCitySpot& B)
		{
			const double AcrossA = FVector2D::DistSquared(FVector2D(A.Transform.GetLocation()), FVector2D(Asked.Location));
			const double AcrossB = FVector2D::DistSquared(FVector2D(B.Transform.GetLocation()), FVector2D(Asked.Location));
			if (AcrossA != AcrossB)
			{
				return AcrossA < AcrossB;
			}
			const double UpA = FMath::Abs(A.Transform.GetLocation().Z - Asked.Location.Z);
			const double UpB = FMath::Abs(B.Transform.GetLocation().Z - Asked.Location.Z);
			return UpA != UpB ? UpA < UpB : A.Item != B.Item ? A.Item < B.Item : A.Index < B.Index;
		});
		if (Asked.Max > 0 && Want.Num() > Asked.Max)
		{
			Want.SetNum(Asked.Max);
		}
		bool bSame = Found.Num() == Want.Num();
		for (int32 Index = 0; bSame && Index < Found.Num(); ++Index)
		{
			bSame = Found[Index].Item == Want[Index]->Item && Found[Index].Index == Want[Index]->Index;
		}
		if (!bSame)
		{
			AddError(FString::Printf(TEXT("seed %d, query %d: at %s within %g (kinds %d, tags %d, at most %d) found %d, one by one %d"), Seed, Query, *Asked.Location.ToString(),
				Asked.Radius, Asked.Kinds.Num(), Asked.Tags.Num(), Asked.Max, Found.Num(), Want.Num()));
			bAll = false;
		}
		// Items, as finding them one by one finds them.
		TArray<int32> Near;
		DreamCity::Interaction::FindItems(Data, Asked.Location, Asked.Radius, Asked.Below, Asked.Above, [](const int32) { return true; }, 0, Near);
		int32 WantItems = 0;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			const FVector At(Items.Locations[Item]);
			WantItems += FVector2D::Distance(FVector2D(At), FVector2D(Asked.Location)) <= Asked.Radius && At.Z >= Asked.Location.Z - Asked.Below && At.Z <= Asked.Location.Z + Asked.Above ? 1 : 0;
		}
		if (Near.Num() != WantItems)
		{
			AddError(FString::Printf(TEXT("seed %d, query %d: at %s within %g found %d items, one by one %d"), Seed, Query, *Asked.Location.ToString(), Asked.Radius, Near.Num(), WantItems));
			bAll = false;
		}
	}
	TestTrue(TEXT("a thousand searches find what finding them one by one finds, in its order"), bAll);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDataTest, "DreamCity.Interact.Data.ItemsReadBackAsTheyWereWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDataTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Interaction;
	const TStrongObjectPtr<UDreamCityData> Data(BakeUsedTown(*this));
	if (!Data || !TestTrue(TEXT("items to write"), Data->Interaction.Items.Num() > 0))
	{
		return false;
	}
	// The whole city written and read back, as a package is.
	TArray<uint8> Bytes;
	FObjectWriter Writer(Data.Get(), Bytes);
	const TStrongObjectPtr<UDreamCityData> Read(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	{
		FObjectReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		Read->Serialize(Reader);
	}
	const FDreamCityInteractionItems& A = Data->Interaction.Items;
	const FDreamCityInteractionItems& B = Read->Interaction.Items;
	AddInfo(FString::Printf(TEXT("written %d items in %d cells, read %d in %d; %d bytes; version written %d"), A.Num(), A.Cells.Num(), B.Num(), B.Cells.Num(), Bytes.Num(),
		Writer.GetCustomVersions().GetVersion(FGuid(0x6D3C1A52, 0x4F0B4E8A, 0x9A6E21C7, 0x3B5D9F04)) ? Writer.GetCustomVersions().GetVersion(FGuid(0x6D3C1A52, 0x4F0B4E8A, 0x9A6E21C7, 0x3B5D9F04))->Version : -1));
	TestEqual(TEXT("its templates"), Read->Interaction.Templates.Num(), Data->Interaction.Templates.Num());
	TestTrue(TEXT("its items, column by column"), A.Pieces == B.Pieces && A.Locations == B.Locations && A.Rotations == B.Rotations && A.Scales == B.Scales
		&& A.Templates == B.Templates && A.Flags == B.Flags && A.Owners == B.Owners && A.FirstLinks == B.FirstLinks && A.LinkCounts == B.LinkCounts && A.Links == B.Links);
	TestTrue(TEXT("its cells"), A.Cells == B.Cells && A.CellStarts == B.CellStarts && A.CellSize == B.CellSize && A.Reach == B.Reach);
	if (Read->Interaction.Templates.Num() == Data->Interaction.Templates.Num())
	{
		bool bPoints = true;
		for (int32 Index = 0; Index < Data->Interaction.Templates.Num(); ++Index)
		{
			const FDreamCityInteractionTemplate& Was = Data->Interaction.Templates[Index];
			const FDreamCityInteractionTemplate& Is = Read->Interaction.Templates[Index];
			bPoints &= Was.Slot == Is.Slot && Was.Interaction.Points.Num() == Is.Interaction.Points.Num() && Was.Box == Is.Box;
		}
		TestTrue(TEXT("its templates as they were"), bPoints);
	}
	// What a city made before keeps reads as none.
	FDreamCityInteractionItems Older = A;
	{
		TArray<uint8> Written;
		FMemoryWriter OlderWriter(Written, true);
		OlderWriter.SetCustomVersion(FGuid(0x6D3C1A52, 0x4F0B4E8A, 0x9A6E21C7, 0x3B5D9F04), 47, TEXT("DreamCityData"));
		Older.Serialize(OlderWriter);
		FMemoryReader OlderReader(Written, true);
		OlderReader.SetCustomVersion(FGuid(0x6D3C1A52, 0x4F0B4E8A, 0x9A6E21C7, 0x3B5D9F04), 47, TEXT("DreamCityData"));
		Older.Serialize(OlderReader);
	}
	TestEqual(TEXT("an older city's are none"), Older.Num(), 0);
	return true;
}

#endif
