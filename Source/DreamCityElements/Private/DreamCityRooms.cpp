// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRooms.h"

#include "Algo/Reverse.h"
#include "DreamCityConnections.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityLot.h"
#include "DreamCityPolygon.h"
#include "DreamCityRandom.h"

namespace DreamCityRoomsPrivate
{
	/** The tag the cut gives the edges of a room's back wall. */
	constexpr int32 BackWall = -2;

	/** How near a door's foot stands to a floor's outline and still stands on its wall, cm. */
	constexpr double OnWall = 50.0;

	/** How far a point is from a polygon's outline. */
	double FromOutline(const TConstArrayView<FVector2D> Polygon, const FVector2D& Point)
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

namespace DreamCity::Rooms
{
	FDreamCityId RoomId(const FDreamCityId& Lot, const int32 Index)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Room).Id(Lot).Int(Index).Build();
	}

	FVector2D DepthRange(const FName Category)
	{
		static const TPair<FName, FVector2D> Depths[] = {
			{ TEXT("Cafe"), FVector2D(800.0, 1200.0) },
			{ TEXT("Bakery"), FVector2D(800.0, 1200.0) },
			{ TEXT("Noodles"), FVector2D(800.0, 1200.0) },
			{ TEXT("Bar"), FVector2D(800.0, 1200.0) },
			{ TEXT("Convenience"), FVector2D(1000.0, 1500.0) },
			{ TEXT("Grocer"), FVector2D(1000.0, 1500.0) },
			{ TEXT("Pharmacy"), FVector2D(1000.0, 1500.0) },
			{ TEXT("Books"), FVector2D(600.0, 1000.0) },
			{ TEXT("Florist"), FVector2D(600.0, 1000.0) },
		};
		for (const TPair<FName, FVector2D>& Each : Depths)
		{
			if (Each.Key == Category)
			{
				return Each.Value;
			}
		}
		return FVector2D(800.0, 1200.0);
	}

	double DepthOf(const FDreamCityId& Room, const FName Category)
	{
		const FVector2D Range = DepthRange(Category);
		FDreamCityRandom Random(DreamCity::SeedFor(Room.Value, TEXT("room/depth")));
		return Random.Range(Range.X, Range.Y);
	}

	bool Cut(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const TConstArrayView<FDreamCityConnection> Connections, const TConstArrayView<int32> Doors,
		const FName Category, FDreamCityRoom& Out)
	{
		using namespace DreamCityRoomsPrivate;
		// Its main door, as its addresses and its life take it: the first of the lot's doors that opens into a shop.
		const int32 Main = DreamCity::MainDoor(Connections, Doors);
		if (!Connections.IsValidIndex(Main) || Connections[Main].Door != EDreamCityDoorKind::Shop)
		{
			return false;
		}
		const FDreamCityConnection& Front = Connections[Main];
		const FVector2D Facing = FVector2D(Front.Facing).GetSafeNormal();
		const FVector2D At(Front.From);
		if (Facing.IsNearlyZero())
		{
			return false;
		}

		// Its floor: the room its grammar marked, or the first footprint of its building, as high as a shop's front.
		FDreamCityTrackedPolygon Floor;
		double Base = Lot.BaseZ;
		double Height = DreamCity::GrammarIR::RoomHeight;
		double Wall = DreamCity::GrammarIR::RoomWall;
		const FDreamCityGrammarRoom* Marked = Building.Rooms.FindByPredicate([](const FDreamCityGrammarRoom& Room) { return Room.Kind == ShopKind; });
		if (Marked)
		{
			Floor.Points = Marked->Polygon;
			Base = Marked->Base;
			Height = Marked->Height;
			Wall = Marked->Wall;
		}
		else if (!Building.Footprints.IsEmpty())
		{
			Floor.Points = Building.Footprints[0].Points;
			if (DreamCity::Polygon::SignedArea(Floor.Points) < 0.0)
			{
				Algo::Reverse(Floor.Points);
			}
		}
		if (Floor.Points.Num() < 3)
		{
			return false;
		}
		for (int32 Edge = 0; Edge < Floor.Points.Num(); ++Edge)
		{
			Floor.Edges.Add(Edge);
		}

		// The front of it, as deep as what its shop sells has it from its main door's face in; then its walls set in from that.
		const FDreamCityId Id = RoomId(Lot.Id, 0);
		const double Depth = DepthOf(Id, Category);
		DreamCity::Polygon::ClipHalfPlane(Floor, Facing, FVector2D::DotProduct(At, Facing) - Depth, BackWall);
		if (Floor.IsEmpty())
		{
			return false;
		}
		const TArray<FVector2D> Outline = Floor.Points;
		TArray<double> Inward;
		Inward.Init(Wall, Floor.Num());
		FDreamCityTrackedPolygon Inside = Floor;
		if (Wall > 0.0 && !DreamCity::Polygon::Offset(Floor, Inward, Inside))
		{
			return false;
		}
		DreamCity::Polygon::Clean(Inside);
		if (Inside.IsEmpty())
		{
			return false;
		}

		// Its staff door: in the middle of the longest stretch of its back wall; where the lot was too shallow to cut, of the wall
		// deepest behind its front.
		int32 Staff = INDEX_NONE;
		double Longest = 0.0;
		double Deepest = TNumericLimits<double>::Max();
		for (int32 Edge = 0; Edge < Inside.Num(); ++Edge)
		{
			const FVector2D A = Inside.Points[Edge];
			const FVector2D B = Inside.Points[(Edge + 1) % Inside.Num()];
			const double Length = FVector2D::Distance(A, B);
			if (Inside.Edges[Edge] == BackWall)
			{
				if (Length > Longest)
				{
					Longest = Length;
					Staff = Edge;
				}
			}
		}
		if (Staff == INDEX_NONE)
		{
			for (int32 Edge = 0; Edge < Inside.Num(); ++Edge)
			{
				const FVector2D Middle = (Inside.Points[Edge] + Inside.Points[(Edge + 1) % Inside.Num()]) * 0.5;
				const double Deep = FVector2D::DotProduct(Middle - At, Facing);
				if (Deep < Deepest)
				{
					Deepest = Deep;
					Staff = Edge;
				}
			}
		}
		const FVector2D StaffA = Inside.Points[Staff];
		const FVector2D StaffB = Inside.Points[(Staff + 1) % Inside.Num()];
		const FVector2D Along = (StaffB - StaffA).GetSafeNormal();

		Out = FDreamCityRoom();
		Out.Id = Id;
		Out.Shop.Lot = Lot.Id;
		Out.Shop.Index = 0;
		Out.Kind = ShopKind;
		Out.Category = Category;
		Out.Polygon = MoveTemp(Inside.Points);
		Out.Base = Base;
		Out.Height = Height;
		Out.bFallback = !Marked;
		// Counter-clockwise, so out of the room is to the right of each edge.
		Out.StaffDoor = FVector((StaffA + StaffB) * 0.5, Base);
		Out.StaffFacing = FVector(Along.Y, -Along.X, 0.0);

		// Its doors: the main one, and every other of the shop's on the walls the cut left, in front of its back wall.
		Out.Doors.Add(Main);
		for (const int32 Door : Doors)
		{
			if (Door == Main || !Connections.IsValidIndex(Door) || Connections[Door].Door != EDreamCityDoorKind::Shop)
			{
				continue;
			}
			const FVector2D Foot(Connections[Door].From);
			if (FVector2D::DotProduct(Foot - At, Facing) > -(Depth - Wall) && FromOutline(Outline, Foot) <= OnWall)
			{
				Out.Doors.Add(Door);
			}
		}
		return true;
	}
}
