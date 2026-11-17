// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNodes.h"

#include "DreamCityConnections.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityStreetProfiles.h"

namespace DreamCityNodesPrivate
{
	/** How wide each square of the grid things are found by is, cm. */
	constexpr double Square = 5000.0;

	/** On any layer. */
	constexpr int32 AnyLayer = TNumericLimits<int32>::Min();

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}
}

FDreamCityNodes::FDreamCityNodes(const FDreamCityLayout& Layout, const bool bKeepRight)
{
	using namespace DreamCityNodesPrivate;
	const FDreamCityNetwork& Network = Layout.Network;
	TMap<FDreamCityId, int32> SubEdgeOf;
	for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
	{
		SubEdgeOf.Add(Network.SubEdges[Index].Id, Index);
	}
	const auto LayerOf = [&Network, &SubEdgeOf](const FDreamCityId& Road)
	{
		const int32* Found = SubEdgeOf.Find(Road);
		return Found ? Network.SubEdges[*Found].Layer : 0;
	};
	// The ways out: a door's across the sidewalk, a driveway's across it to the carriageway.
	for (const FDreamCityConnection& Connection : Layout.Connections)
	{
		if (!Connection.bConnected)
		{
			continue;
		}
		const bool bFoot = Connection.Kind == EDreamCityConnectionKind::Foot;
		const FVector To = bFoot ? DreamCity::Connections::Kerb(Layout, Connection) : Connection.To;
		Add(bFoot ? EDreamCityNear::Door : EDreamCityNear::Drive, { FVector2D(Connection.StreetLine), FVector2D(To) }, false, LayerOf(Connection.Road));
	}
	// The crossings, at the junctions and between them.
	for (int32 SubEdge = 0; SubEdge < Layout.Streets.Roads.Num() && SubEdge < Network.SubEdges.Num(); ++SubEdge)
	{
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		TArray<const FDreamCityRoadStrip*> Crossings = { &Road.StartCrossing, &Road.EndCrossing };
		for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
		{
			Crossings.Add(&Mid);
		}
		for (const FDreamCityRoadStrip* Crossing : Crossings)
		{
			if (Crossing->Left.Num() < 2 || Crossing->Right.Num() < 2)
			{
				continue;
			}
			TArray<FVector2D> Ring;
			for (const FVector& Point : Crossing->Left)
			{
				Ring.Add(FVector2D(Point));
			}
			for (int32 Index = Crossing->Right.Num() - 1; Index >= 0; --Index)
			{
				Ring.Add(FVector2D(Crossing->Right[Index]));
			}
			Add(EDreamCityNear::Crossing, MoveTemp(Ring), true, Network.SubEdges[SubEdge].Layer);
		}
	}
	// The stops of the bus and tram lines.
	for (int32 Line = 0; Line < Layout.Traffic.Lines.Num(); ++Line)
	{
		for (int32 Stop = 0; Stop < Layout.Traffic.Lines[Line].Stops.Num(); ++Stop)
		{
			FDreamCityStreetPiece Piece;
			if (DreamCity::StopPiece(Layout, Line, Stop, bKeepRight, Piece))
			{
				Add(EDreamCityNear::Stop, DreamCity::StopGround(Piece), true, Network.SubEdges.IsValidIndex(Piece.SubEdge) ? Network.SubEdges[Piece.SubEdge].Layer : 0);
			}
		}
	}
	// The junctions' faces.
	TMap<FDreamCityId, int32> NodeLayer;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		NodeLayer.Add(Node.Id, Node.Layer);
	}
	for (const FDreamCityJunction& Junction : Layout.Streets.Junctions)
	{
		if (Junction.Polygon.Num() >= 3)
		{
			const int32* Layer = NodeLayer.Find(Junction.Node);
			Add(EDreamCityNear::Junction, Junction.Polygon, true, Layer ? *Layer : 0);
		}
	}
	// The stations: each lift's door at the street, and each station's middle.
	for (const FDreamCityLift& Lift : Layout.Lifts)
	{
		Add(EDreamCityNear::Station, { FVector2D(Lift.Street) }, false, AnyLayer);
	}
	for (const FDreamCityStation& Station : Layout.Transit.Stations)
	{
		if (!Layout.Transit.Lines.IsValidIndex(Station.Line))
		{
			continue;
		}
		const TArray<FVector>& Middle = Layout.Transit.Lines[Station.Line].Points;
		double Left = Station.Along;
		for (int32 Index = 0; Index + 1 < Middle.Num(); ++Index)
		{
			const double Length = FVector::Dist2D(Middle[Index], Middle[Index + 1]);
			if (Left <= Length || Index + 2 == Middle.Num())
			{
				const FVector At = FMath::Lerp(Middle[Index], Middle[Index + 1], Length > 0.0 ? FMath::Clamp(Left / Length, 0.0, 1.0) : 0.0);
				Add(EDreamCityNear::Station, { FVector2D(At) }, false, AnyLayer);
				break;
			}
			Left -= Length;
		}
	}
}

void FDreamCityNodes::Add(const EDreamCityNear What, TArray<FVector2D> Points, const bool bRing, const int32 Layer)
{
	using namespace DreamCityNodesPrivate;
	if (Points.IsEmpty() || (bRing && Points.Num() < 3))
	{
		return;
	}
	FKind& Kind = Kinds[static_cast<int32>(What)];
	FThing& Thing = Kind.Things.AddDefaulted_GetRef();
	Thing.Box = FBox2D(Points);
	Thing.Points = MoveTemp(Points);
	Thing.bRing = bRing;
	Thing.Layer = Layer;
	const FIntPoint From = SquareOf(Thing.Box.Min);
	const FIntPoint To = SquareOf(Thing.Box.Max);
	for (int32 Y = From.Y; Y <= To.Y; ++Y)
	{
		for (int32 X = From.X; X <= To.X; ++X)
		{
			Kind.Squares.FindOrAdd(FIntPoint(X, Y)).Add(Kind.Things.Num() - 1);
		}
	}
}

bool FDreamCityNodes::IsEmpty() const
{
	for (const FKind& Kind : Kinds)
	{
		if (!Kind.Things.IsEmpty())
		{
			return false;
		}
	}
	return true;
}

double FDreamCityNodes::Near(const EDreamCityNear What, const FVector& Point, const int32 Layer) const
{
	using namespace DreamCityNodesPrivate;
	const FKind& Kind = Kinds[static_cast<int32>(What)];
	const FVector2D At(Point);
	const FBox2D Reach(At - FVector2D(DreamCity::NearReach), At + FVector2D(DreamCity::NearReach));
	const FIntPoint From = SquareOf(Reach.Min);
	const FIntPoint To = SquareOf(Reach.Max);
	double Best = DreamCity::NearReach;
	TSet<int32> Seen;
	for (int32 Y = From.Y; Y <= To.Y; ++Y)
	{
		for (int32 X = From.X; X <= To.X; ++X)
		{
			const TArray<int32>* Here = Kind.Squares.Find(FIntPoint(X, Y));
			for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
			{
				const int32 Each = (*Here)[Index];
				const FThing& Thing = Kind.Things[Each];
				if ((Thing.Layer != AnyLayer && Thing.Layer != Layer) || Seen.Contains(Each) || !Thing.Box.ExpandBy(Best).IsInside(At))
				{
					continue;
				}
				Seen.Add(Each);
				if (Thing.bRing && DreamCityGeometry::PointInRing(At, Thing.Points))
				{
					return 0.0;
				}
				if (Thing.Points.Num() == 1)
				{
					Best = FMath::Min(Best, FVector2D::Distance(At, Thing.Points[0]));
					continue;
				}
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(At, Thing.Points, Thing.bRing);
				if (Hit.Segment != INDEX_NONE)
				{
					Best = FMath::Min(Best, Hit.Distance);
				}
			}
		}
	}
	return Best;
}
