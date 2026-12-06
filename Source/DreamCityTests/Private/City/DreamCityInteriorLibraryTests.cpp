// Copyright DreamMoon. All Rights Reserved.

// The library's towers, machiya and medieval houses marking their shops' rooms (City.md, Rooms): every lot and every building's
// pieces, points and polygons as they were without the marks, every room marked; and what cutting the rooms takes, what they take
// kept, how far the pieces reach into their walls and how many shop windows a tiling cut.

#include "Algo/Reverse.h"
#include "DreamCityConnections.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "DreamCityRooms.h"
#include "Engine/StaticMesh.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteriorLibraryTests
{
	/** The disk, the library's three grammars of buildings without the rooms they mark. */
	class FUnmarked final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			FString Full = FPaths::ConvertRelativePathToFull(File);
			FPaths::NormalizeFilename(Full);
			if (const FString* Found = Texts.Find(Full))
			{
				OutText = *Found;
				return true;
			}
			return FFileHelper::LoadFileToString(OutText, *File);
		}
	};

	double FromOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(Polygon[Index], 0.0), FVector(Polygon[(Index + 1) % Polygon.Num()], 0.0));
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, FVector(Point, 0.0)));
		}
		return Nearest;
	}
}

namespace DreamCityInteriorLibraryTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorLibraryTest, "DreamCity.Interior.Library.MarkingRoomsMovesNothingTheLibraryBuilds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorLibraryTest::RunTest(const FString& Parameters)
{
	// The library's grammars as they are and with their rooms taken out.
	FUnmarked Unmarked;
	const FDreamCityPackages Packages = FDreamCityPackages::Default();
	for (const TCHAR* Name : { TEXT("NY_Tower"), TEXT("Kyoto"), TEXT("Medieval") })
	{
		FString File;
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s is found"), Name), Packages.Resolve(FString::Printf(TEXT("@dreamcity/grammars/%s"), Name), TEXT(".dcg"), File) && FFileHelper::LoadFileToString(Text, *File)))
		{
			return false;
		}
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		FString Without;
		bool bMarked = false;
		for (const FString& Line : Lines)
		{
			// Each rule of a room a blank line, so that what the grammar says is said on the lines it was.
			const FString Trimmed = Line.TrimStartAndEnd();
			if (Trimmed.StartsWith(TEXT("Room ")))
			{
				bMarked = true;
				Without += TEXT("\n");
				continue;
			}
			Without += Line.Replace(TEXT("  Bottom: Room }"), TEXT(" }")) + TEXT("\n");
		}
		TestTrue(FString::Printf(TEXT("%s marks its shops' room"), Name), bMarked);
		FString Full = FPaths::ConvertRelativePathToFull(File);
		FPaths::NormalizeFilename(Full);
		Unmarked.Texts.Add(Full, Without);
	}

	// Each city built both ways: the same lots, every building its pieces, points and polygons to the bit; its shops' rooms
	// marked where it has shops, and guessed where its grammars mark none.
	for (const TCHAR* Name : { TEXT("Island"), TEXT("Medieval") })
	{
		FString File;
		Packages.Resolve(FString::Printf(TEXT("@dreamcity/cities/%s"), Name), TEXT(".dct"), File);
		FDreamCityProjectSources Marked;
		Marked.Meshes = &DreamCity::Project::AssetMeshes();
		FDreamCityProjectSources Plain = Marked;
		Plain.Files = &Unmarked;
		const FDreamCityCompiledCity MarkedCity = DreamCity::Project::CompileCity(File, Marked);
		const FDreamCityCompiledCity PlainCity = DreamCity::Project::CompileCity(File, Plain);
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Name), MarkedCity.HasErrors() || PlainCity.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity With = DreamCity::Project::BuildCity(MarkedCity);
		const FDreamCityBuiltCity Without = DreamCity::Project::BuildCity(PlainCity);
		bool bLots = With.Layout.Lots.Num() == Without.Layout.Lots.Num();
		for (int32 Index = 0; bLots && Index < With.Layout.Lots.Num(); ++Index)
		{
			bLots &= With.Layout.Lots[Index].Id == Without.Layout.Lots[Index].Id;
		}
		TestTrue(FString::Printf(TEXT("%s: the same lots"), Name), bLots && With.Buildings.Num() == Without.Buildings.Num());
		int32 Differ = 0;
		FString First;
		for (int32 Index = 0; Index < With.Buildings.Num() && Index < Without.Buildings.Num(); ++Index)
		{
			FString Difference;
			const bool bSame = DreamCityTests::Grammar::AreBitIdentical(With.Buildings[Index], Without.Buildings[Index], Difference)
				&& With.Buildings[Index].Points.Num() == Without.Buildings[Index].Points.Num();
			Differ += bSame ? 0 : 1;
			if (!bSame && First.IsEmpty())
			{
				First = FString::Printf(TEXT("%s: %s"), *With.Layout.Lots[Index].Id.ToString(), *Difference);
			}
		}
		TestEqual(FString::Printf(TEXT("%s: every building as it was (%s)"), Name, *First), Differ, 0);
		const int32 Guessed = With.Rooms.FilterByPredicate([](const FDreamCityRoom& Room) { return Room.bFallback; }).Num();
		const int32 Shops = With.Layout.Lots.FilterByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0; }).Num();
		AddInfo(FString::Printf(TEXT("%s: %d shops, %d rooms, %d of them guessed, %d without the marks"), Name, Shops, With.Rooms.Num(), Guessed, Without.Rooms.Num()));
		TestEqual(FString::Printf(TEXT("%s: every room marked"), Name), Guessed, 0);
		TestTrue(FString::Printf(TEXT("%s: unmarked, every room guessed"), Name), Without.Rooms.Num() == With.Rooms.Num()
			&& !Without.Rooms.ContainsByPredicate([](const FDreamCityRoom& Room) { return !Room.bFallback; }));
		if (FCString::Strcmp(Name, TEXT("Island")) == 0)
		{
			TestTrue(TEXT("the island's shops have rooms"), With.Rooms.Num() > 20);
			// The towers' shop fronts' glass, as their kit measured it from the mesh: between the piers, over the sill, under the band.
			const FDreamCityKit* Tower = MarkedCity.Kits.Find(TEXT("@dreamcity/kits/Tower"));
			const int32 Front = Tower ? Tower->FindSlot(TEXT("L00_Foundation_02")) : INDEX_NONE;
			if (TestTrue(TEXT("the towers' kit has its shop front"), Front != INDEX_NONE))
			{
				const FDreamCityKitSlot& Slot = Tower->Slots[Front];
				TestTrue(FString::Printf(TEXT("its glass measured, 25 to 275 cm along and 70 to 390 cm up (%s to %s)"), *Slot.GlassMin.ToString(), *Slot.GlassMax.ToString()),
					Slot.bGlass && FMath::IsNearlyEqual(Slot.GlassMin.X, 25.0, 1.0) && FMath::IsNearlyEqual(Slot.GlassMax.X, 275.0, 1.0)
					&& FMath::IsNearlyEqual(Slot.GlassMin.Y, 70.0, 1.0) && FMath::IsNearlyEqual(Slot.GlassMax.Y, 390.0, 1.0));
			}
			// Every room a front, its holes in it: its shop's glass and its doors, and its staff door in its back.
			int32 Holes = 0;
			int32 Windows = 0;
			int32 Fronted = 0;
			for (const FDreamCityRoom& Room : With.Rooms)
			{
				Fronted += Room.Walls.Contains(EDreamCityRoomWall::Front) && Room.Holes.ContainsByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Staff; }) ? 1 : 0;
				Holes += Room.Holes.Num();
				Windows += Room.Holes.FilterByPredicate([](const FDreamCityRoomHole& Hole) { return Hole.Kind == EDreamCityRoomOpening::Window; }).Num();
			}
			AddInfo(FString::Printf(TEXT("ROOMHOLES Island: %d rooms, %d holes, %d of them its shops' glass"), With.Rooms.Num(), Holes, Windows));
			TestEqual(TEXT("every room a front and a staff door"), Fronted, With.Rooms.Num());
			TestTrue(TEXT("and its shop's glass in it"), Windows >= With.Rooms.Num());
		}

		// What cutting its rooms takes, and what they take kept.
		const TMap<FDreamCityId, TArray<int32>> Doors = DreamCity::DoorsByLot(With.Layout.Network, With.Layout.Connections);
		int32 Cuts = 0;
		const double Start = FPlatformTime::Seconds();
		for (int32 Index = 0; Index < With.Layout.Lots.Num() && Index < With.Buildings.Num(); ++Index)
		{
			const FDreamCityLot& Lot = With.Layout.Lots[Index];
			const TArray<int32>* Own = Doors.Find(Lot.Id);
			FDreamCityRoom Room;
			Cuts += Own && Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0 && DreamCity::Rooms::Cut(Lot, With.Buildings[Index], nullptr, With.Layout.Connections, *Own, NAME_None, Room) ? 1 : 0;
		}
		const double Seconds = FPlatformTime::Seconds() - Start;

		// Kept small, kept true: each hole within a millimetre of where it was cut, each corner within half one.
		{
			double WorstHole = 0.0;
			double WorstCorner = 0.0;
			int32 Compared = 0;
			bool bSame = true;
			for (int32 Index = 0; Index < With.Layout.Lots.Num() && Index < With.Buildings.Num(); ++Index)
			{
				const FDreamCityLot& Lot = With.Layout.Lots[Index];
				const TArray<int32>* Own = Doors.Find(Lot.Id);
				FDreamCityRoom Room;
				FDreamCityRoomExact Exact;
				const FDreamCityGrammarIR* Grammar = MarkedCity.Grammars.Find(Lot.Grammar);
				const FDreamCityKit* Kit = Grammar ? MarkedCity.Kits.Find(Grammar->Kit) : nullptr;
				if (!Own || Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0
					|| !DreamCity::Rooms::Cut(Lot, With.Buildings[Index], Kit, With.Layout.Connections, *Own, NAME_None, Room, &Exact))
				{
					continue;
				}
				++Compared;
				bSame &= Exact.Holes.Num() == Room.Holes.Num() && Exact.Polygon.Num() == Room.Polygon.Num();
				for (int32 Hole = 0; Hole < Room.Holes.Num() && Hole < Exact.Holes.Num(); ++Hole)
				{
					const FVector4& Was = Exact.Holes[Hole];
					const FVector2f Along = Room.Holes[Hole].Along();
					const FVector2f Rise = Room.Holes[Hole].Rise();
					WorstHole = FMath::Max(WorstHole, FMath::Max(FMath::Max(FMath::Abs(Along.X - Was.X), FMath::Abs(Along.Y - Was.Y)),
						FMath::Max(FMath::Abs(Rise.X - Was.Z), FMath::Abs(Rise.Y - Was.W))));
				}
				for (int32 Corner = 0; Corner < Room.Polygon.Num() && Corner < Exact.Polygon.Num(); ++Corner)
				{
					WorstCorner = FMath::Max(WorstCorner, FVector2D::Distance(FVector2D(Room.Polygon[Corner]), Exact.Polygon[Corner]));
				}
			}
			AddInfo(FString::Printf(TEXT("ROOMPACK %s: %d rooms; holes kept within %.3f cm of where they were cut, corners within %.4f cm"), Name, Compared, WorstHole, WorstCorner));
			TestTrue(TEXT("every room's holes and corners kept, one for one"), bSame);
			TestTrue(*FString::Printf(TEXT("each hole within a millimetre of where it was cut (%.3f cm)"), WorstHole), WorstHole <= 0.1 + 1e-4);
			TestTrue(*FString::Printf(TEXT("each corner within half a millimetre (%.4f cm)"), WorstCorner), WorstCorner <= 0.05);
		}
		int64 Bytes = 0;
		for (const FDreamCityRoom& Room : With.Rooms)
		{
			Bytes += sizeof(FDreamCityRoom) + Room.Polygon.GetAllocatedSize() + Room.Doors.GetAllocatedSize() + Room.Walls.GetAllocatedSize() + Room.Holes.GetAllocatedSize();
		}
		AddInfo(FString::Printf(TEXT("ROOMMEASURE %s: %d rooms cut in %.3f ms, %.4f ms each; kept in %lld bytes, %.0f each; its buildings grown in %.2f s marked, %.2f s not"),
			Name, Cuts, Seconds * 1000.0, Cuts > 0 ? Seconds * 1000.0 / Cuts : 0.0, Bytes, With.Rooms.IsEmpty() ? 0.0 : static_cast<double>(Bytes) / With.Rooms.Num(),
			With.BuildingsSeconds, Without.BuildingsSeconds));

		// How far into its walls each grammar's pieces of the first 3 m reach: a room's walls are set in from them by Wall.
		TMap<FName, TPair<int32, double>> Behind;
		TMap<FName, int32> Pieces;
		// And how many of its shops' fronts' windows a tiling cut at its edge, which cannot be hidden for glass (DCI1011).
		int32 Fronts = 0;
		int32 CutFronts = 0;
		for (int32 Index = 0; Index < With.Layout.Lots.Num() && Index < With.Buildings.Num(); ++Index)
		{
			const FDreamCityLot& Lot = With.Layout.Lots[Index];
			const FDreamCityGrammarOutput& Building = With.Buildings[Index];
			const FDreamCityGrammarIR* Grammar = MarkedCity.Grammars.Find(Lot.Grammar);
			const FDreamCityKit* Kit = Grammar ? MarkedCity.Kits.Find(Grammar->Kit) : nullptr;
			if (!Kit || Building.Footprints.IsEmpty())
			{
				continue;
			}
			TArray<FVector2D> Footprint = Building.Footprints[0].Points;
			if (DreamCity::Polygon::SignedArea(Footprint) < 0.0)
			{
				Algo::Reverse(Footprint);
			}
			TPair<int32, double>& Reach = Behind.FindOrAdd(Lot.Grammar);
			for (const FDreamCityGrammarInstance& Instance : Building.Instances)
			{
				const int32 Slot = Kit->FindSlot(Instance.Slot);
				if (Slot == INDEX_NONE)
				{
					continue;
				}
				++Pieces.FindOrAdd(Lot.Grammar);
				if (Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0 && Kit->Slots[Slot].Tags.Contains(TEXT("window")) && Instance.Transform.GetLocation().Z < Lot.BaseZ + DreamCity::GrammarIR::RoomHeight)
				{
					++Fronts;
					CutFronts += Instance.Clip.IsEmpty() ? 0 : 1;
				}
				double Deepest = 0.0;
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FVector Local = Kit->Slots[Slot].Size * FVector(Corner & 1, (Corner >> 1) & 1, (Corner >> 2) & 1) - Kit->Slots[Slot].Pivot;
					const FVector World = Instance.Transform.TransformPosition(Local);
					if (World.Z > Lot.BaseZ + 10.0 && World.Z < Lot.BaseZ + 300.0 && DreamCity::Polygon::Contains(Footprint, FVector2D(World)))
					{
						Deepest = FMath::Max(Deepest, FromOutline(Footprint, FVector2D(World)));
					}
				}
				if (Deepest > 1.0)
				{
					++Reach.Key;
					Reach.Value = FMath::Max(Reach.Value, Deepest);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("ROOMFRONTS %s: %d windows of its shops' fronts, %d of them cut at a tiling's edge"), Name, Fronts, CutFronts));
		for (const TPair<FName, TPair<int32, double>>& Each : Behind)
		{
			AddInfo(FString::Printf(TEXT("ROOMWALLS %s %s: %d of %d pieces reach more than 1 cm into their walls in the first 3 m, the deepest %.1f cm"),
				Name, *Each.Key.ToString(), Each.Value.Key, Pieces.FindRef(Each.Key), Each.Value.Value));
		}
	}
	return true;
}
}

#endif
