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

FDreamCityNodes::FDreamCityNodes(const FDreamCityLayout& Layout, const bool bKeepRight, const TConstArrayView<FDreamCityRoadClass> Classes)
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
	AddVistas(Layout, Classes);
}

void FDreamCityNodes::AddVistas(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes)
{
	using namespace DreamCityNodesPrivate;
	const FDreamCityNetwork& Network = Layout.Network;
	const double Straight = FMath::Cos(FMath::DegreesToRadians(VistaTurn));
	// The lots' outlines, by the squares they lie over.
	TMap<FIntPoint, TArray<int32>> LotSquares;
	for (int32 Lot = 0; Lot < Layout.Lots.Num(); ++Lot)
	{
		const TArray<FVector2D>& Outline = Layout.Lots[Lot].Polygon;
		if (Outline.Num() < 3)
		{
			continue;
		}
		const FBox2D Box(Outline);
		for (int32 Y = SquareOf(Box.Min).Y; Y <= SquareOf(Box.Max).Y; ++Y)
		{
			for (int32 X = SquareOf(Box.Min).X; X <= SquareOf(Box.Max).X; ++X)
			{
				LotSquares.FindOrAdd(FIntPoint(X, Y)).Add(Lot);
			}
		}
	}
	// How far along Way from From the first lot's outline lies, VistaReach at most; negative where none does.
	const auto FirstOutline = [&Layout, &LotSquares](const FVector2D& From, const FVector2D& Way)
	{
		const FVector2D To = From + Way * VistaReach;
		FBox2D Box(ForceInit);
		Box += From;
		Box += To;
		double Best = -1.0;
		TSet<int32> Seen;
		for (int32 Y = SquareOf(Box.Min).Y; Y <= SquareOf(Box.Max).Y; ++Y)
		{
			for (int32 X = SquareOf(Box.Min).X; X <= SquareOf(Box.Max).X; ++X)
			{
				const TArray<int32>* Here = LotSquares.Find(FIntPoint(X, Y));
				for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
				{
					const int32 Lot = (*Here)[Index];
					if (Seen.Contains(Lot))
					{
						continue;
					}
					Seen.Add(Lot);
					const TArray<FVector2D>& Outline = Layout.Lots[Lot].Polygon;
					for (int32 Edge = 0; Edge < Outline.Num(); ++Edge)
					{
						const FVector2D A = Outline[Edge];
						const FVector2D B = Outline[(Edge + 1) % Outline.Num()];
						const FVector2D Side = B - A;
						const double Denominator = FVector2D::CrossProduct(Way, Side);
						if (FMath::Abs(Denominator) < 1e-9)
						{
							continue;
						}
						const double T = FVector2D::CrossProduct(A - From, Side) / Denominator;
						const double U = FVector2D::CrossProduct(A - From, Way) / Denominator;
						if (T > 0.0 && T <= VistaReach && U >= 0.0 && U <= 1.0 && (Best < 0.0 || T < Best))
						{
							Best = T;
						}
					}
				}
			}
		}
		return Best;
	};
	const auto AddEnd = [this](const FVector2D& At, const double Weight, const int32 Layer)
	{
		if (Weight <= 0.0)
		{
			return;
		}
		Vistas.Add({ At, Weight, Layer });
		VistaSquares.FindOrAdd(SquareOf(At)).Add(Vistas.Num() - 1);
	};
	// Each road's ends: its straight run into the node, and where its view looking on ends.
	TArray<double> RunAt;
	RunAt.Init(0.0, Network.Nodes.Num());
	for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
	{
		const FDreamCitySubEdge& Road = Network.SubEdges[SubEdge];
		if (Road.Points.Num() < 2)
		{
			continue;
		}
		for (const bool bEnd : { false, true })
		{
			const int32 NodeIndex = bEnd ? Road.EndNode : Road.StartNode;
			if (!Network.Nodes.IsValidIndex(NodeIndex))
			{
				continue;
			}
			// Its points running into the node, the last at it.
			TArray<FVector2D> In;
			In.Reserve(Road.Points.Num());
			for (int32 Index = 0; Index < Road.Points.Num(); ++Index)
			{
				In.Add(FVector2D(Road.Points[bEnd ? Index : Road.Points.Num() - 1 - Index]));
			}
			const FVector2D Way = (In.Last() - In.Last(1)).GetSafeNormal();
			if (Way.IsNearlyZero())
			{
				continue;
			}
			double Run = 0.0;
			for (int32 Index = In.Num() - 1; Index > 0 && Run < VistaRun; --Index)
			{
				const FVector2D Segment = In[Index] - In[Index - 1];
				const double Length = Segment.Size();
				if (Length > 0.0 && FVector2D::DotProduct(Segment / Length, Way) < Straight)
				{
					break;
				}
				Run += Length;
			}
			Run = FMath::Min(Run, VistaRun);
			RunAt[NodeIndex] = FMath::Max(RunAt[NodeIndex], Run);
			// A street that goes on through the node as straight ends no view there.
			const FDreamCityNode& Node = Network.Nodes[NodeIndex];
			bool bOn = false;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				if (Link.SubEdge == SubEdge && Link.bLeaves == !bEnd)
				{
					continue;
				}
				bOn |= FVector2D::DotProduct(FVector2D(FMath::Cos(Link.Angle), FMath::Sin(Link.Angle)), Way) >= Straight;
			}
			if (bOn)
			{
				continue;
			}
			const FVector2D From(Node.Position);
			const double Reach = FirstOutline(From, Way);
			if (Reach > 0.0)
			{
				AddEnd(From + Way * Reach, Run, Road.Layer);
			}
		}
	}
	// Each corner of a junction, where its street lines meet, seen across the junction.
	if (Classes.IsEmpty())
	{
		return;
	}
	for (const FDreamCityCornerPiece& Corner : DreamCity::CornerPieces(Layout, Classes, DreamCity::JunctionRulesOf(Layout, Classes)))
	{
		const FDreamCityStreetPiece& Piece = Corner.Piece;
		if (!Network.Nodes.IsValidIndex(Corner.Node) || Piece.Points.Num() < 2 || Piece.Stations.Num() != Piece.Points.Num())
		{
			continue;
		}
		const double Length = Piece.Stations.Last();
		const auto On = [&Piece](const double X, const double Y) { return FVector2D(Piece.Bend(FTransform(FVector(X, Y, 0.0))).GetLocation()); };
		const FVector2D First = On(0.0, 0.0);
		const FVector2D Last = On(0.0, Length);
		const FVector2D In = FVector2D(Piece.Points[1] - Piece.Points[0]).GetSafeNormal();
		const FVector2D Out = FVector2D(Piece.Points.Last() - Piece.Points.Last(1)).GetSafeNormal();
		FVector2D Meet = On(0.0, Length * 0.5);
		const double Denominator = FVector2D::CrossProduct(In, Out);
		if (FMath::Abs(Denominator) > 1e-3)
		{
			const FVector2D Where = First + In * (FVector2D::CrossProduct(Last - First, Out) / Denominator);
			if (FVector2D::Distance(Where, First) < (Length + Piece.Right) * 2.0)
			{
				Meet = Where;
			}
		}
		AddEnd(Meet, RunAt[Corner.Node] * 0.5, Network.Nodes[Corner.Node].Layer);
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
	if (!Vistas.IsEmpty())
	{
		return false;
	}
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

double FDreamCityNodes::Vista(const FVector& Point, const int32 Layer) const
{
	using namespace DreamCityNodesPrivate;
	const FVector2D At(Point);
	const double Fade = DreamCity::VistaNear * 2.0;
	double Best = 0.0;
	for (int32 Y = SquareOf(At - FVector2D(Fade)).Y; Y <= SquareOf(At + FVector2D(Fade)).Y; ++Y)
	{
		for (int32 X = SquareOf(At - FVector2D(Fade)).X; X <= SquareOf(At + FVector2D(Fade)).X; ++X)
		{
			const TArray<int32>* Here = VistaSquares.Find(FIntPoint(X, Y));
			for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
			{
				const FVistaEnd& End = Vistas[(*Here)[Index]];
				if (End.Layer != Layer)
				{
					continue;
				}
				const double Distance = FVector2D::Distance(At, End.At);
				Best = FMath::Max(Best, End.Weight * FMath::Clamp(2.0 - Distance / DreamCity::VistaNear, 0.0, 1.0));
			}
		}
	}
	return Best;
}
