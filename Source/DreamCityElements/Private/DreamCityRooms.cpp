// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRooms.h"

#include "Algo/Reverse.h"
#include "DreamCityConnections.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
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

	FString PointTagOf(const FDreamCityShopId& Shop)
	{
		return FString::Printf(TEXT("shop:%s/%d"), *Shop.Lot.ToString(), Shop.Index);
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

	bool Cut(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const FDreamCityKit* Kit, const TConstArrayView<FDreamCityConnection> Connections,
		const TConstArrayView<int32> Doors, const FName Category, FDreamCityRoom& Out, FDreamCityRoomExact* Exact)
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

		// The front of it, as deep as what its shop sells has it from its main door's face in.
		const FDreamCityId Id = RoomId(Lot.Id, 0);
		const double Depth = DepthOf(Id, Category);
		DreamCity::Polygon::ClipHalfPlane(Floor, Facing, FVector2D::DotProduct(At, Facing) - Depth, BackWall);
		if (Floor.IsEmpty())
		{
			return false;
		}
		const TArray<FVector2D> Outline = Floor.Points;

		// Its doors: the main one, and every other of the shop's on the walls the cut left, in front of its back wall.
		TArray<int32> Ways = { Main };
		for (const int32 Door : Doors)
		{
			if (Door == Main || !Connections.IsValidIndex(Door) || Connections[Door].Door != EDreamCityDoorKind::Shop)
			{
				continue;
			}
			const FVector2D Foot(Connections[Door].From);
			if (FVector2D::DotProduct(Foot - At, Facing) > -(Depth - Wall) && FromOutline(Outline, Foot) <= OnWall)
			{
				Ways.Add(Door);
			}
		}

		// Its shop's front: the glass of each of its windows, its corners in the world -- the whole piece where its kit measured
		// no glass in it.
		TArray<TArray<FVector, TInlineAllocator<8>>> Glasses;
		for (const FDreamCityGrammarInstance& Piece : Building.Instances)
		{
			const int32 Index = Kit && FMath::IsNearlyEqual(Piece.Light.X, DreamCity::Windows::Shop) ? Kit->FindSlot(Piece.Slot) : INDEX_NONE;
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityKitSlot& Slot = Kit->Slots[Index];
			const FVector Low = (Slot.bGlass ? Slot.GlassMin : FVector::ZeroVector) - Slot.Pivot;
			const FVector High = (Slot.bGlass ? Slot.GlassMax : Slot.Size) - Slot.Pivot;
			TArray<FVector, TInlineAllocator<8>>& Corners = Glasses.AddDefaulted_GetRef();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Corners.Add(Piece.Transform.TransformPosition(FVector(Corner & 1 ? High.X : Low.X, Corner & 2 ? High.Y : Low.Y, Corner & 4 ? High.Z : Low.Z)));
			}
		}

		// Each to the wall of the floor it stands nearest, within OnWall of it: those walls are the shop's front, and stand only
		// FrontInset in, just behind its glass; the rest the floor's Wall.
		const auto WallOf = [&Floor](const FVector2D& Point)
		{
			int32 Best = INDEX_NONE;
			double Nearest = OnWall;
			for (int32 Edge = 0; Edge < Floor.Num(); ++Edge)
			{
				if (Floor.Edges[Edge] == BackWall)
				{
					continue;
				}
				const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(Floor.Points[Edge], 0.0), FVector(Floor.Points[(Edge + 1) % Floor.Num()], 0.0));
				const double Distance = FVector::Dist2D(Closest, FVector(Point, 0.0));
				if (Distance <= Nearest)
				{
					Nearest = Distance;
					Best = Floor.Edges[Edge];
				}
			}
			return Best;
		};
		TArray<int32> GlassWalls;
		for (const TArray<FVector, TInlineAllocator<8>>& Corners : Glasses)
		{
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector& Corner : Corners)
			{
				Middle += FVector2D(Corner) / Corners.Num();
			}
			GlassWalls.Add(WallOf(Middle));
		}
		TArray<int32> DoorWalls;
		for (const int32 Door : Ways)
		{
			DoorWalls.Add(WallOf(FVector2D(Connections[Door].From)));
		}
		TSet<int32> Fronts;
		Fronts.Append(GlassWalls);
		Fronts.Append(DoorWalls);
		Fronts.Remove(INDEX_NONE);
		TArray<double> Inward;
		for (int32 Edge = 0; Edge < Floor.Num(); ++Edge)
		{
			Inward.Add(Fronts.Contains(Floor.Edges[Edge]) ? FrontInset : Wall);
		}
		FDreamCityTrackedPolygon Inside = Floor;
		if (!DreamCity::Polygon::Offset(Floor, Inward, Inside))
		{
			return false;
		}
		DreamCity::Polygon::Clean(Inside);
		if (Inside.IsEmpty())
		{
			return false;
		}

		// Its staff door: in the longest stretch of its back wall; where the lot was too shallow to cut, in the wall deepest behind
		// its front.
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
		// Not cut: the wall its staff door is in is its back, unless its shop's front.
		const bool bUncut = Staff == INDEX_NONE;
		if (bUncut)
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
		// A hole says its wall in a byte: an outline of more corners than that keeps no room.
		if (Inside.Num() > MostWalls)
		{
			return false;
		}
		const FVector2D StaffA = Inside.Points[Staff];
		const FVector2D StaffB = Inside.Points[(Staff + 1) % Inside.Num()];
		const FVector2D Along = (StaffB - StaffA).GetSafeNormal();
		// Toward the end of the wall as a room's face of it runs -- its corner -- StaffDoorInset in from it, where the wall is long
		// enough for the door that far in twice over; else in its middle: what a room grammar lays along its back leaves it be.
		const double StaffLength = FVector2D::Distance(StaffA, StaffB);
		const double StaffAlong = StaffLength >= 2.0 * (StaffDoorInset + StaffDoorWidth) ? StaffDoorInset + 0.5 * StaffDoorWidth : 0.5 * StaffLength;

		Out = FDreamCityRoom();
		if (Exact)
		{
			*Exact = FDreamCityRoomExact();
		}
		Out.Id = Id;
		Out.Shop.Lot = Lot.Id;
		Out.Shop.Index = 0;
		Out.Category = Category;
		Out.Base = static_cast<float>(Base);
		Out.Height = static_cast<float>(Height);
		Out.bFallback = !Marked;
		Out.Doors = MoveTemp(Ways);
		// Counter-clockwise, so out of the room is to the right of each edge.
		Out.StaffDoor = FVector2f(StaffA + Along * StaffAlong);
		Out.StaffFacing = FVector2f(FVector2D(Along.Y, -Along.X));

		// Its walls, each what the floor's wall it was set in from was; and their holes: in its front, each window's glass and
		// each door, along the walls set in from the one each stands at; in its back, its staff door.
		for (int32 Edge = 0; Edge < Inside.Num(); ++Edge)
		{
			const int32 Tag = Inside.Edges[Edge];
			Out.Walls.Add(Tag == BackWall ? EDreamCityRoomWall::Back : Fronts.Contains(Tag) ? EDreamCityRoomWall::Front
				: bUncut && Edge == Staff ? EDreamCityRoomWall::Back : EDreamCityRoomWall::Side);
		}
		const auto AddHole = [&Out, &Inside, Height, Exact](const int32 Edge, const EDreamCityRoomOpening Kind, double From, double To, const double Bottom, const double Top)
		{
			const double Length = FVector2D::Distance(Inside.Points[Edge], Inside.Points[(Edge + 1) % Inside.Num()]);
			From = FMath::Clamp(From, 0.0, Length);
			To = FMath::Clamp(To, 0.0, Length);
			const double Low = FMath::Clamp(Bottom, 0.0, Height);
			const double High = FMath::Clamp(Top, 0.0, Height);
			if (To - From > 1.0 && High - Low > 1.0)
			{
				Out.Holes.AddDefaulted_GetRef().Set(Edge, Kind, From, To, Low, High);
				if (Exact)
				{
					Exact->Holes.Add(FVector4(From, To, Low, High));
				}
			}
		};
		for (int32 Edge = 0; Edge < Inside.Num(); ++Edge)
		{
			if (Out.Walls[Edge] != EDreamCityRoomWall::Front)
			{
				continue;
			}
			const FVector2D Start = Inside.Points[Edge];
			const FVector2D Way = (Inside.Points[(Edge + 1) % Inside.Num()] - Start).GetSafeNormal();
			for (int32 Glass = 0; Glass < Glasses.Num(); ++Glass)
			{
				if (GlassWalls[Glass] != Inside.Edges[Edge])
				{
					continue;
				}
				FVector2D Span(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
				FVector2D Rise(TNumericLimits<double>::Max(), TNumericLimits<double>::Lowest());
				for (const FVector& Corner : Glasses[Glass])
				{
					const double Run = FVector2D::DotProduct(FVector2D(Corner) - Start, Way);
					Span = FVector2D(FMath::Min(Span.X, Run), FMath::Max(Span.Y, Run));
					Rise = FVector2D(FMath::Min(Rise.X, Corner.Z - Base), FMath::Max(Rise.Y, Corner.Z - Base));
				}
				AddHole(Edge, EDreamCityRoomOpening::Window, Span.X, Span.Y, Rise.X, Rise.Y);
			}
		}
		// Its doors' after its glass, in the order of its Doors: its main door's first.
		for (int32 Door = 0; Door < Out.Doors.Num(); ++Door)
		{
			for (int32 Edge = 0; Edge < Inside.Num(); ++Edge)
			{
				if (Out.Walls[Edge] != EDreamCityRoomWall::Front || DoorWalls[Door] != Inside.Edges[Edge])
				{
					continue;
				}
				const FVector2D Start = Inside.Points[Edge];
				const FVector2D Way = (Inside.Points[(Edge + 1) % Inside.Num()] - Start).GetSafeNormal();
				const FDreamCityConnection& Through = Connections[Out.Doors[Door]];
				const double Middle = FVector2D::DotProduct(FVector2D(Through.From) - Start, Way);
				const double Half = 0.5 * FMath::Max(Through.Width, 100.0);
				AddHole(Edge, EDreamCityRoomOpening::Door, Middle - Half, Middle + Half, 0.0, DoorHoleHeight);
			}
		}
		AddHole(Staff, EDreamCityRoomOpening::Staff, StaffAlong - 0.5 * StaffDoorWidth, StaffAlong + 0.5 * StaffDoorWidth, 0.0, StaffDoorHeight);
		if (Exact)
		{
			Exact->Polygon = Inside.Points;
		}
		Out.Polygon.Reserve(Inside.Num());
		for (const FVector2D& Point : Inside.Points)
		{
			Out.Polygon.Add(FVector2f(Point));
		}
		return true;
	}
}

void FDreamCityRoomHole::Set(const int32 InWall, const EDreamCityRoomOpening InKind, const double From, const double To, const double Low, const double High)
{
	const auto Step = [](const double Value)
	{
		return static_cast<uint16>(FMath::Clamp(FMath::RoundToInt64(Value / DreamCity::Rooms::HoleStep), int64(0), int64(MAX_uint16)));
	};
	Wall = static_cast<uint8>(FMath::Clamp(InWall, 0, DreamCity::Rooms::MostWalls - 1));
	Kind = InKind;
	AlongFrom = Step(From);
	AlongTo = Step(To);
	RiseFrom = Step(Low);
	RiseTo = Step(High);
}

TArray<FVector2D> FDreamCityRoom::Outline() const
{
	TArray<FVector2D> Out;
	Out.Reserve(Polygon.Num());
	for (const FVector2f& Point : Polygon)
	{
		Out.Add(FVector2D(Point));
	}
	return Out;
}
