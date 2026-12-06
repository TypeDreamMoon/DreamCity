// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFurnishing.h"

#include "DreamCityPolygon.h"
#include "DreamCityRandom.h"

namespace DreamCity::Rooms
{
	FDreamCityRoomFloor FloorOf(const FDreamCityRoom& Room, const FDreamCityLot& Shop)
	{
		FDreamCityRoomFloor Out;
		const TArray<FVector2D> Polygon = Room.Outline();
		const int32 Count = Polygon.Num();
		const auto WallOf = [&Room](const int32 Edge)
		{
			return Room.Walls.IsValidIndex(Edge) ? Room.Walls[Edge] : EDreamCityRoomWall::Side;
		};
		const auto LengthOf = [&Polygon, Count](const int32 Edge)
		{
			return FVector2D::Distance(Polygon[Edge], Polygon[(Edge + 1) % Count]);
		};

		// Its main door: its first door's hole, else the middle of its first front wall, else of its first wall.
		int32 First = INDEX_NONE;
		double DoorAlong = 0.0;
		double DoorWidth = 0.0;
		for (const FDreamCityRoomHole& Hole : Room.Holes)
		{
			if (Hole.Kind == EDreamCityRoomOpening::Door && Polygon.IsValidIndex(Hole.Wall))
			{
				First = Hole.Wall;
				DoorAlong = (double(Hole.Along().X) + double(Hole.Along().Y)) * 0.5;
				DoorWidth = double(Hole.Along().Y) - double(Hole.Along().X);
				break;
			}
		}
		for (int32 Edge = 0; Edge < Count && First == INDEX_NONE; ++Edge)
		{
			First = WallOf(Edge) == EDreamCityRoomWall::Front ? Edge : INDEX_NONE;
		}
		if (Count < 3)
		{
			return Out;
		}
		if (First == INDEX_NONE)
		{
			First = 0;
		}
		if (DoorAlong <= 0.0)
		{
			DoorAlong = LengthOf(First) * 0.5;
		}

		// The floor as a lot, from the main door's wall on.
		FDreamCityLot& Lot = Out.Lot;
		Lot.Id = Room.Id;
		Lot.District = Shop.District;
		Lot.Values = Shop.Values;
		Lot.Fields = Shop.Fields;
		Lot.Use = Shop.Use;
		Lot.Seed = DreamCity::SeedFor(Room.Id.Value, TEXT("room"));
		Lot.BaseZ = Room.Base;
		Lot.Grammar = Room.Grammar;
		Out.Space.Id = Room.Id;
		double Width = 0.0;
		double Back = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Edge = (Index + First) % Count;
			Lot.Polygon.Add(Polygon[Edge]);
			FDreamCityLotEdge& Side = Lot.Edges.AddDefaulted_GetRef();
			const EDreamCityRoomWall Wall = WallOf(Edge);
			Side.Category = Wall == EDreamCityRoomWall::Front ? EDreamCityEdgeCategory::Front : Wall == EDreamCityRoomWall::Back ? EDreamCityEdgeCategory::Back : EDreamCityEdgeCategory::Side;
			// Every wall's lining as deep behind it as a front wall's reaches back to its facade.
			Out.Space.Behind.Add(FrontInset);
			Width += Wall == EDreamCityRoomWall::Front ? LengthOf(Edge) : 0.0;
			Back = Wall == EDreamCityRoomWall::Back ? FMath::Max(Back, LengthOf(Edge)) : Back;
		}
		for (const FDreamCityRoomHole& Hole : Room.Holes)
		{
			if (!Polygon.IsValidIndex(Hole.Wall))
			{
				continue;
			}
			FDreamCityGrammarHole& Into = Out.Space.Holes.AddDefaulted_GetRef();
			Into.Edge = (Hole.Wall - First + Count) % Count;
			Into.Along = FVector2D(Hole.Along());
			Into.Rise = FVector2D(Hole.Rise());
			Into.Kind = Hole.Kind == EDreamCityRoomOpening::Door ? EDreamCityGrammarHoleKind::Door
				: Hole.Kind == EDreamCityRoomOpening::Staff ? EDreamCityGrammarHoleKind::Staff : EDreamCityGrammarHoleKind::Window;
		}
		const FVector2D Start = Lot.Polygon[0];
		const FVector2D Way = (Lot.Polygon[1] - Start).GetSafeNormal();
		const FVector2D In(-Way.Y, Way.X);
		Out.Space.Door = Start + Way * DoorAlong;
		Out.Space.Inward = In;
		Out.Space.Middle = DreamCity::Polygon::Centroid(Lot.Polygon);

		// room.*: how deep it runs as it starts, Y into it from its main door's wall.
		FVector2D Deep(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
		for (const FVector2D& Point : Lot.Polygon)
		{
			const double Y = FVector2D::DotProduct(Point - Start, In);
			Deep = FVector2D(FMath::Min(Deep.X, Y), FMath::Max(Deep.Y, Y));
		}
		Out.Values.Add(RoomValues::Height, Room.Height);
		Out.Values.Add(RoomValues::Width, Width);
		Out.Values.Add(RoomValues::Depth, Deep.Y - Deep.X);
		// Its door along the face of its wall, which runs from the wall's end as the room's faces run, left to right seen from inside.
		Out.Values.Add(RoomValues::DoorX, LengthOf(First) - DoorAlong);
		Out.Values.Add(RoomValues::DoorWidth, DoorWidth);
		Out.Values.Add(RoomValues::Doors, Room.Doors.Num());
		Out.Values.Add(RoomValues::Back, Back);
		return Out;
	}

	FDreamCityGrammarOutput Furnish(const FDreamCityRoom& Room, const FDreamCityLot& Shop, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, const bool bRecordPaths)
	{
		const FDreamCityRoomFloor Floor = FloorOf(Room, Shop);
		FDreamCityExpandOptions Options;
		Options.Room = &Floor.Space;
		Options.Values = &Floor.Values;
		Options.bRecordPaths = bRecordPaths;
		return DreamCity::Grammar::Expand(Floor.Lot, Grammar, Kit, Options);
	}

	FDreamCityFurnishing Grow(const FDreamCityRoom& Room, const FDreamCityLot& Shop, const FDreamCityExpansion& Expansion)
	{
		static const FDreamCityKit NoKit;
		FDreamCityFurnishing Out;
		Out.Room = Room.Id;
		const FDreamCityGrammarIR* Grammar = Room.Grammar.IsNone() ? nullptr : Expansion.FindGrammar(Room.Grammar);
		if (!Grammar || !Grammar->bRoom)
		{
			return Out;
		}
		const FDreamCityKit* Kit = Expansion.FindKit(Grammar->Kit);
		FDreamCityGrammarOutput Expanded = Furnish(Room, Shop, *Grammar, Kit ? *Kit : NoKit);
		Out.Pieces = PlacePieces(Expanded.Instances, Kit, [&Expansion](const FDreamCityId& Instance) { return Expansion.FindPiece(Instance); },
			[&Expansion](const FString& Mesh) { return Expansion.MeshExists(Mesh); });
		Out.Polygons = MoveTemp(Expanded.Polygons);
		Out.Points = MoveTemp(Expanded.Points);
		Out.Diagnostics = MoveTemp(Expanded.Diagnostics);
		Out.KeptOff = Expanded.KeptOff;
		return Out;
	}
}
