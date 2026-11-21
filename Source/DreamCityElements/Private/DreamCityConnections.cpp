// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityConnections.h"

#include "Algo/Unique.h"
#include "Async/ParallelFor.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityFields.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadSurface.h"

namespace DreamCityConnectionsPrivate
{
	using namespace DreamCity::Connections;

	/** The nearest point of a polyline to Point in plan, with the piece it lies on and how far along that piece. */
	struct FNearest
	{
		FVector Point = FVector::ZeroVector;
		int32 Piece = INDEX_NONE;
		double T = 0;
		double Distance = TNumericLimits<double>::Max();
	};

	FNearest NearestOn(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		FNearest Best;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D AB = FVector2D(Line[Index + 1]) - A;
			const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(Point, A + AB * T);
			if (Distance < Best.Distance)
			{
				Best.Distance = Distance;
				Best.Piece = Index;
				Best.T = T;
				Best.Point = FMath::Lerp(Line[Index], Line[Index + 1], T);
			}
		}
		return Best;
	}

	/** Where segment AB crosses segment CD in plan, as a fraction along AB; false when they do not. */
	bool Crosses(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double& OutT)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = R ^ S;
		if (FMath::Abs(Denominator) < UE_SMALL_NUMBER)
		{
			return false;
		}
		const double T = ((C - A) ^ S) / Denominator;
		const double U = ((C - A) ^ R) / Denominator;
		if (T < 0.0 || T > 1.0 || U < 0.0 || U > 1.0)
		{
			return false;
		}
		OutT = T;
		return true;
	}

	/** Whether segment AB crosses the polyline, anywhere but within Ends of A or of B along AB. */
	bool CrossesLine(const FVector2D& A, const FVector2D& B, const TConstArrayView<FVector> Line, const double Ends = 0.0)
	{
		const double Length = FVector2D::Distance(A, B);
		const double Skip = Length > UE_SMALL_NUMBER ? Ends / Length : 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			double T = 0;
			if (Crosses(A, B, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T) && T > Skip && T < 1.0 - Skip)
			{
				return true;
			}
		}
		return false;
	}

	bool Inside(const TConstArrayView<FVector2D> Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& P = Polygon[Index];
			const FVector2D& Q = Polygon[Previous];
			if ((P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Whether segment AB passes through the polygon's inside: crosses its outline, or lies in it. */
	bool ThroughPolygon(const FVector2D& A, const FVector2D& B, const TConstArrayView<FVector2D> Polygon)
	{
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			double T = 0;
			if (Crosses(A, B, Polygon[Previous], Polygon[Index], T) && T > 1e-4 && T < 1.0 - 1e-4)
			{
				return true;
			}
		}
		return Inside(Polygon, (A + B) * 0.5);
	}

	/** Boxes by the squares of a grid they cover, so those a box meets are found without looking at every one. */
	struct FBoxGrid
	{
		/** A square's side, cm. */
		static constexpr double Square = 5000.0;

		TArray<FBox2D> Boxes;
		TMap<FIntPoint, TArray<int32>> Squares;

		static FIntPoint SquareOf(const FVector2D& Point)
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
		}

		/** Adds the next box; an empty one is found by nothing. */
		void Add(const FBox2D& Box)
		{
			const int32 Index = Boxes.Add(Box);
			if (!Box.bIsValid)
			{
				return;
			}
			const FIntPoint Min = SquareOf(Box.Min);
			const FIntPoint Max = SquareOf(Box.Max);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					Squares.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}

		/** Every box that may meet Box -- each that does among them -- once, in the order they were added. */
		void Find(const FBox2D& Box, TArray<int32>& Out) const
		{
			Out.Reset();
			const FIntPoint Min = SquareOf(Box.Min);
			const FIntPoint Max = SquareOf(Box.Max);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					if (const TArray<int32>* In = Squares.Find(FIntPoint(X, Y)))
					{
						Out.Append(*In);
					}
				}
			}
			Out.Sort();
			Out.SetNum(Algo::Unique(Out));
		}
	};

	FDreamCityDiagnostic Warning(const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = TEXT("DCT5801");
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = Message;
		Diagnostic.Ids = MoveTemp(Ids);
		return Diagnostic;
	}
}

namespace DreamCity::Connections
{
	TArray<FVector2D> Strip(const FVector& A, const FVector& B, const double Width, const double Past)
	{
		const FVector2D Way(B - A);
		const FVector2D Along = Way.IsNearlyZero() ? FVector2D(1.0, 0.0) : Way.GetSafeNormal();
		const FVector2D Side(-Along.Y, Along.X);
		const FVector2D From = FVector2D(A) - Along * Past;
		const FVector2D To = FVector2D(B) + Along * Past;
		const FVector2D Half = Side * (Width * 0.5);
		return { From - Half, To - Half, To + Half, From + Half };
	}

	TArray<FDreamCityFieldStamp> OpeningStamps(const TConstArrayView<FDreamCityConnection> Connections)
	{
		TArray<FDreamCityFieldStamp> Stamps;
		for (const FDreamCityConnection& Connection : Connections)
		{
			if (!Connection.bConnected)
			{
				continue;
			}
			FDreamCityFieldStamp& Stamp = Stamps.AddDefaulted_GetRef();
			Stamp.Field = OpeningField;
			Stamp.Source = Connection.Id;
			Stamp.Value = 1.0;
			Stamp.Layer = 0;
			Stamp.Polygon = Connection.Kind == EDreamCityConnectionKind::Vehicle
				? Strip(Connection.StreetLine, Connection.To, Connection.Width + 100.0, 50.0)
				: Strip(Connection.From, Connection.StreetLine, Connection.Width + 50.0, 50.0);
		}
		return Stamps;
	}

	TArray<FDreamCityFieldStamp> CrossingStamps(const FDreamCityLayout& Layout)
	{
		TArray<FDreamCityFieldStamp> Stamps;
		const FDreamCityStreets& Streets = Layout.Streets;
		for (int32 SubEdge = 0; SubEdge < Streets.Roads.Num() && SubEdge < Layout.Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCityRoadSurface& Road = Streets.Roads[SubEdge];
			for (int32 Crossing = 0; Crossing < Road.MidCrossings.Num(); ++Crossing)
			{
				const FDreamCityRoadStrip& Mid = Road.MidCrossings[Crossing];
				if (Mid.Left.Num() < 2 || Mid.Right.Num() < 2)
				{
					continue;
				}
				// Over each sidewalk the crossing comes to: from the kerb out past the street line, half a metre wider each way
				// than the crossing.
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const FDreamCityRoadStrip& Walk = Side == 0 ? Road.LeftSidewalk : Road.RightSidewalk;
					const TArray<FVector>& Kerb = Side == 0 ? Mid.Left : Mid.Right;
					const TArray<FVector>& Far = Side == 0 ? Mid.Right : Mid.Left;
					if (Walk.IsEmpty())
					{
						continue;
					}
					const double Wide = FVector::Dist2D(Walk.Left[0], Walk.Right[0]);
					const FVector2D Along = FVector2D(Kerb.Last() - Kerb[0]).GetSafeNormal();
					const FVector2D Outward = FVector2D(Kerb[0] - Far[0]).GetSafeNormal();
					const FVector2D Near = FVector2D(Kerb[0]) - Along * 50.0;
					const FVector2D Beyond = FVector2D(Kerb.Last()) + Along * 50.0;
					FDreamCityFieldStamp& Stamp = Stamps.AddDefaulted_GetRef();
					Stamp.Field = OpeningField;
					Stamp.Source = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(Layout.Network.SubEdges[SubEdge].Id).Text(TEXT("crossing")).Int(Crossing).Int(Side).Build();
					Stamp.Value = 1.0;
					Stamp.Layer = Layout.Network.SubEdges[SubEdge].Layer;
					Stamp.Polygon = { Near, Beyond, Beyond + Outward * (Wide + 50.0), Near + Outward * (Wide + 50.0) };
				}
			}
		}
		return Stamps;
	}

	TArray<TArray<FVector2D>> Driveways(const TConstArrayView<FDreamCityConnection> Connections)
	{
		TArray<TArray<FVector2D>> Out;
		for (const FDreamCityConnection& Connection : Connections)
		{
			if (Connection.bConnected && Connection.Kind == EDreamCityConnectionKind::Vehicle)
			{
				Out.Add(Strip(Connection.StreetLine, Connection.To, Connection.Width, 0.0));
			}
		}
		return Out;
	}

	FVector Kerb(const FDreamCityLayout& Layout, const FDreamCityConnection& Connection)
	{
		using namespace DreamCityConnectionsPrivate;
		const TArray<FDreamCitySubEdge>& SubEdges = Layout.Network.SubEdges;
		int32 SubEdge = INDEX_NONE;
		for (int32 Index = 0; Index < SubEdges.Num() && SubEdge == INDEX_NONE; ++Index)
		{
			SubEdge = SubEdges[Index].Id == Connection.Road ? Index : SubEdge;
		}
		if (!Layout.Streets.Roads.IsValidIndex(SubEdge))
		{
			return Connection.To;
		}
		const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
		FNearest Best;
		for (const TArray<FVector>* Edge : { &Carriageway.Left, &Carriageway.Right })
		{
			const FNearest Here = NearestOn(*Edge, FVector2D(Connection.StreetLine));
			Best = Here.Distance < Best.Distance ? Here : Best;
		}
		// And the kerbs round the corners of the junctions at its ends: a door by a corner meets the street there.
		for (const int32 Node : { SubEdges[SubEdge].StartNode, SubEdges[SubEdge].EndNode })
		{
			if (!Layout.Streets.Junctions.IsValidIndex(Node))
			{
				continue;
			}
			for (const TArray<FVector2D>& Corner : Layout.Streets.Junctions[Node].Kerbs)
			{
				TArray<FVector> Line;
				for (const FVector2D& Point : Corner)
				{
					Line.Add(FVector(Point, Connection.StreetLine.Z));
				}
				const FNearest Here = NearestOn(Line, FVector2D(Connection.StreetLine));
				Best = Here.Distance < Best.Distance ? Here : Best;
			}
		}
		return Best.Piece == INDEX_NONE ? Connection.To : FVector(Best.Point.X, Best.Point.Y, Connection.StreetLine.Z);
	}

	TArray<FDreamCityConnection> Connect(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRoadClass> Classes,
		const TConstArrayView<FDreamCityConnectionAnchor> Anchors, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityConnectionsPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		const double Turn = FMath::Cos(FMath::DegreesToRadians(MostTurn));

		// The roads on the ground, each with the class it is of and its bounds grown by the reach.
		struct FRoad
		{
			int32 SubEdge = INDEX_NONE;
			const FDreamCityRoadClass* Class = nullptr;
			FBox2D Bounds;
		};
		TArray<FRoad> Roads;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num() && SubEdge < Streets.Roads.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const FDreamCityRoadSurface& Surface = Streets.Roads[SubEdge];
			if (Edge.Layer != 0 || Surface.Carriageway.Left.Num() < 2)
			{
				continue;
			}
			FRoad& Road = Roads.AddDefaulted_GetRef();
			Road.SubEdge = SubEdge;
			Road.Class = Classes.FindByPredicate([&Edge](const FDreamCityRoadClass& Each) { return Each.Name == Edge.Class; });
			Road.Bounds = FBox2D(ForceInit);
			for (const FDreamCityRoadStrip* Strip : { &Surface.Carriageway, &Surface.LeftSidewalk, &Surface.RightSidewalk })
			{
				for (const TArray<FVector>* Line : { &Strip->Left, &Strip->Right })
				{
					for (const FVector& Point : *Line)
					{
						Road.Bounds += FVector2D(Point);
					}
				}
			}
		}

		// The junctions' faces on the ground: road as much as the roads' own surfaces, a way out crosses none of them either.
		TArray<TPair<FBox2D, const TArray<FVector2D>*>> Faces;
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const TArray<FVector2D>& Face = Streets.Junctions[Node].Polygon;
			if (Network.Nodes[Node].Layer == 0 && Face.Num() >= 3)
			{
				Faces.Emplace(FBox2D(Face), &Face);
			}
		}

		// The street lines round the junctions' corners on the ground, behind the sidewalks the corners carry from one road to the
		// next: a door by a corner meets the street there, as one along a road meets its street line. Each runs from one road's
		// right, as one drives away from the node, to the next road's left, and is the nearer one's where a door meets it.
		struct FCornerEnd
		{
			int32 Road = INDEX_NONE;
			bool bRight = false;
			double Along = 0;
		};
		struct FCorner
		{
			TArray<FVector> Line;
			FCornerEnd Ends[2];
			FBox2D Bounds = FBox2D(ForceInit);
		};
		TMap<int32, int32> RoadOfSubEdge;
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			RoadOfSubEdge.Add(Roads[Index].SubEdge, Index);
		}
		TArray<FCorner> Corners;
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			if (Network.Nodes[Node].Layer != 0)
			{
				continue;
			}
			for (const TArray<FVector2D>& Line : Junction.StreetLines)
			{
				if (Line.Num() < 2)
				{
					continue;
				}
				// Its two ends are the cuts' points exactly: the first road's StreetRight, the next road's StreetLeft.
				FCorner Corner;
				double Z[2] = { 0.0, 0.0 };
				bool bFound[2] = { false, false };
				for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
				{
					for (int32 End = 0; End < 2; ++End)
					{
						const FVector2D& At = End == 0 ? Cut.StreetRight : Cut.StreetLeft;
						if (bFound[End] || FVector2D::Distance(At, End == 0 ? Line[0] : Line.Last()) > 1.0)
						{
							continue;
						}
						const int32 SubEdge = Network.FindSubEdge(Cut.SubEdge);
						const int32* Road = SubEdge != INDEX_NONE ? RoadOfSubEdge.Find(SubEdge) : nullptr;
						if (!Road)
						{
							continue;
						}
						// Left and right as one drives away from the node; the road's own, from its start to its end.
						const bool bAtStart = Network.SubEdges[SubEdge].StartNode == Node;
						const bool bRight = End == 0 ? bAtStart : !bAtStart;
						const FDreamCityRoadSurface& Surface = Streets.Roads[SubEdge];
						const FDreamCityRoadStrip& Walk = bRight ? Surface.RightSidewalk : Surface.LeftSidewalk;
						const TArray<FVector>& Edge = Walk.IsEmpty() ? (bRight ? Surface.Carriageway.Right : Surface.Carriageway.Left) : (bRight ? Walk.Right : Walk.Left);
						const TArray<FVector2D>& UV = Walk.IsEmpty() ? (bRight ? Surface.Carriageway.RightUV : Surface.Carriageway.LeftUV) : (bRight ? Walk.RightUV : Walk.LeftUV);
						if (Edge.IsEmpty())
						{
							continue;
						}
						Corner.Ends[End] = { *Road, bRight, UV.IsEmpty() ? 0.0 : (bAtStart ? UV[0].X : UV.Last().X) };
						Z[End] = bAtStart ? Edge[0].Z : Edge.Last().Z;
						bFound[End] = true;
					}
				}
				if (!bFound[0] || !bFound[1])
				{
					continue;
				}
				// Its height from the one road's street line to the other's, along it.
				double Length = 0.0;
				for (int32 Index = 1; Index < Line.Num(); ++Index)
				{
					Length += FVector2D::Distance(Line[Index - 1], Line[Index]);
				}
				double Run = 0.0;
				for (int32 Index = 0; Index < Line.Num(); ++Index)
				{
					Run += Index > 0 ? FVector2D::Distance(Line[Index - 1], Line[Index]) : 0.0;
					Corner.Line.Add(FVector(Line[Index], FMath::Lerp(Z[0], Z[1], Length > 0.0 ? Run / Length : 0.0)));
					Corner.Bounds += Line[Index];
				}
				Corners.Add(MoveTemp(Corner));
			}
		}

		// The roads, faces, corners and lots by where they lie, each found in the order it is listed.
		FBoxGrid RoadGrid;
		for (const FRoad& Road : Roads)
		{
			RoadGrid.Add(Road.Bounds);
		}
		FBoxGrid FaceGrid;
		for (const TPair<FBox2D, const TArray<FVector2D>*>& Face : Faces)
		{
			FaceGrid.Add(Face.Key);
		}
		FBoxGrid CornerGrid;
		for (const FCorner& Corner : Corners)
		{
			CornerGrid.Add(Corner.Bounds);
		}
		FBoxGrid LotGrid;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			LotGrid.Add(Lot.Polygon.Num() >= 3 ? FBox2D(Lot.Polygon) : FBox2D(ForceInit));
		}

		// Each way out by itself, on as many threads as there are; what each says, said in their order.
		TArray<FDreamCityConnection> Out;
		Out.SetNum(Anchors.Num());
		TArray<TOptional<FDreamCityDiagnostic>> Said;
		Said.SetNum(Anchors.Num());
		ParallelFor(Anchors.Num(), [&](const int32 AnchorIndex)
		{
			const FDreamCityConnectionAnchor& Anchor = Anchors[AnchorIndex];
			const bool bVehicle = Anchor.Kind == EDreamCityConnectionKind::Vehicle;
			const double Reach = bVehicle ? VehicleReach : FootReach;
			const FVector2D From(Anchor.Location);
			const FVector2D Facing = FVector2D(Anchor.Facing).GetSafeNormal();
			FDreamCityConnection& Connection = Out[AnchorIndex];
			Connection.Id = FDreamCityIdBuilder(EDreamCityIdKind::Node).Id(Anchor.Source).Text(TEXT("connection")).Build();
			Connection.Source = Anchor.Source;
			Connection.Lot = Anchor.Lot;
			Connection.Kind = Anchor.Kind;
			Connection.Door = Anchor.Door;
			Connection.From = Anchor.Location;
			Connection.Facing = FVector(Facing, 0.0);
			Connection.Width = bVehicle ? VehicleWidth : FootWidth;
			Connection.Reason = FString::Printf(TEXT("no road on the ground within %.0f m it faces and reaches without crossing another lot or another road"), Reach / 100.0);

			double BestDistance = TNumericLimits<double>::Max();
			// Of the roads it reaches but may not meet, why the nearest of them is not met.
			double MissedAt = TNumericLimits<double>::Max();
			const TCHAR* Missed = nullptr;
			const auto Miss = [&MissedAt, &Missed](const double Distance, const TCHAR* Why)
			{
				if (Distance < MissedAt)
				{
					MissedAt = Distance;
					Missed = Why;
				}
			};
			int32 BestRank = INDEX_NONE;
			TArray<int32> Candidates;
			TArray<int32> Found;
			// Meets Target -- a road's street line or kerb on one side, or a corner's street line -- at Nearest, if it faces it,
			// is nearest of all so far, and crosses no junction, other lot or other road on the way; Walk is the road's sidewalk
			// on that side, for where a vehicle's way crosses the street line.
			const auto Try = [&](const FNearest& Nearest, const FRoad& Road, const bool bRight, const double Along, const TArray<FVector>& Target,
				const FDreamCityRoadStrip& Walk, const TArray<FVector>& Line)
			{
				const int32 Rank = Road.Class ? Road.Class->Street.Rank : 0;
				const FVector2D To(Nearest.Point);
				const FVector2D Way = (To - From).GetSafeNormal();
				if (Nearest.Distance > LeastLength && FVector2D::DotProduct(Way, Facing) < Turn)
				{
					Miss(Nearest.Distance, TEXT("it does not face it"));
					return;
				}
				// Only as near as the best so far, else the higher priority.
				if (Nearest.Distance > BestDistance + 1.0 || (FMath::Abs(Nearest.Distance - BestDistance) <= 1.0 && Rank <= BestRank))
				{
					return;
				}
				// Across no other lot, and no other road -- nor junction -- on the way.
				const FBox2D WayBox(TArray<FVector2D>{ From, To });
				bool bBlocked = false;
				FaceGrid.Find(WayBox, Found);
				for (int32 Each = 0; !bBlocked && Each < Found.Num(); ++Each)
				{
					const int32 Face = Found[Each];
					bBlocked = Faces[Face].Key.Intersect(WayBox) && ThroughPolygon(From, To, *Faces[Face].Value);
				}
				const TCHAR* By = bBlocked ? TEXT("the way to it crosses a junction") : nullptr;
				if (!bBlocked)
				{
					LotGrid.Find(WayBox, Found);
				}
				for (int32 Each = 0; !bBlocked && Each < Found.Num(); ++Each)
				{
					const FDreamCityLot& Lot = Layout.Lots[Found[Each]];
					if (Lot.Id != Anchor.Lot && Lot.Polygon.Num() >= 3 && LotGrid.Boxes[Found[Each]].Intersect(WayBox) && ThroughPolygon(From, To, Lot.Polygon))
					{
						bBlocked = true;
						By = TEXT("the way to it crosses another lot");
					}
				}
				if (!bBlocked)
				{
					RoadGrid.Find(WayBox, Found);
				}
				for (int32 Each = 0; !bBlocked && Each < Found.Num(); ++Each)
				{
					const int32 Other = Found[Each];
					const FDreamCityRoadSurface& Across = Streets.Roads[Roads[Other].SubEdge];
					if (!Roads[Other].Bounds.Intersect(WayBox))
					{
						continue;
					}
					for (const TArray<FVector>* Edge : { &Across.Carriageway.Left, &Across.Carriageway.Right })
					{
						// Its own kerb it ends on; any other edge it may not cross.
						if (Edge == &Target)
						{
							continue;
						}
						if (CrossesLine(From, To, *Edge, 1.0))
						{
							bBlocked = true;
							By = TEXT("the way to it crosses another road");
							break;
						}
					}
				}
				if (bBlocked)
				{
					Miss(Nearest.Distance, By);
					return;
				}
				BestDistance = Nearest.Distance;
				BestRank = Rank;
				Connection.bConnected = true;
				Connection.Reason.Reset();
				Connection.Road = Network.SubEdges[Road.SubEdge].Id;
				Connection.bRight = bRight;
				Connection.Along = Along;
				Connection.To = Nearest.Point;
				// Where it crosses the street line: for people, where it ends; for a vehicle, on its way to the kerb.
				Connection.StreetLine = Nearest.Point;
				if (bVehicle && !Walk.IsEmpty())
				{
					const FNearest OnLine = NearestOn(Line, From);
					Connection.StreetLine = OnLine.Point;
					for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
					{
						double T = 0;
						if (Crosses(From, To, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T))
						{
							Connection.StreetLine = FMath::Lerp(FVector(From, Anchor.Location.Z), Nearest.Point, T);
							Connection.StreetLine.Z = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, 0.5);
							break;
						}
					}
				}
			};
			RoadGrid.Find(FBox2D(From - FVector2D(Reach), From + FVector2D(Reach)), Candidates);
			for (const int32 RoadIndex : Candidates)
			{
				const FRoad& Road = Roads[RoadIndex];
				if (!Road.Bounds.ExpandBy(Reach).IsInside(From))
				{
					continue;
				}
				const FDreamCityRoadSurface& Surface = Streets.Roads[Road.SubEdge];
				if (bVehicle && (Surface.bFoot || (Road.Class && Road.Class->Street.bControlled)))
				{
					continue;
				}
				for (const bool bRight : { false, true })
				{
					// The carriageway's edge for a vehicle, the street line for people; with no sidewalk, the edge is both.
					const FDreamCityRoadStrip& Walk = bRight ? Surface.RightSidewalk : Surface.LeftSidewalk;
					const TArray<FVector>& Kerb = bRight ? Surface.Carriageway.Right : Surface.Carriageway.Left;
					const TArray<FVector>& Line = Walk.IsEmpty() ? Kerb : (bRight ? Walk.Right : Walk.Left);
					const TArray<FVector>& Target = bVehicle ? Kerb : Line;
					const FNearest Nearest = NearestOn(Target, From);
					if (Nearest.Piece == INDEX_NONE || Nearest.Distance > Reach)
					{
						continue;
					}
					// How far along the road, and not by its ends for a vehicle.
					const TArray<FVector2D>& UV = bRight ? Surface.Carriageway.RightUV : Surface.Carriageway.LeftUV;
					const TArray<FVector2D>& LineUV = bRight ? (Walk.IsEmpty() ? UV : Walk.RightUV) : (Walk.IsEmpty() ? UV : Walk.LeftUV);
					const TArray<FVector2D>& TargetUV = bVehicle ? UV : LineUV;
					const double Along = TargetUV.IsValidIndex(Nearest.Piece + 1) ? FMath::Lerp(TargetUV[Nearest.Piece].X, TargetUV[Nearest.Piece + 1].X, Nearest.T) : 0.0;
					if (bVehicle && TargetUV.Num() >= 2 && (Along - TargetUV[0].X < KeepFromEnds + VehicleWidth * 0.5 || TargetUV.Last().X - Along < KeepFromEnds + VehicleWidth * 0.5))
					{
						Miss(Nearest.Distance, TEXT("it comes to it too near a junction for a driveway"));
						continue;
					}
					Try(Nearest, Road, bRight, Along, Target, Walk, Line);
				}
			}
			// A door by a corner: the street line round it, the nearer of its two roads'. A garage meets no corner: a driveway
			// keeps off the junction.
			if (!bVehicle)
			{
				CornerGrid.Find(FBox2D(From - FVector2D(Reach), From + FVector2D(Reach)), Candidates);
				for (const int32 CornerIndex : Candidates)
				{
					const FCorner& Corner = Corners[CornerIndex];
					if (!Corner.Bounds.ExpandBy(Reach).IsInside(From))
					{
						continue;
					}
					const FNearest Nearest = NearestOn(Corner.Line, From);
					if (Nearest.Piece == INDEX_NONE || Nearest.Distance > Reach)
					{
						continue;
					}
					const FVector2D At(Nearest.Point);
					const FCornerEnd& End = FVector2D::Distance(At, FVector2D(Corner.Line[0])) <= FVector2D::Distance(At, FVector2D(Corner.Line.Last())) ? Corner.Ends[0] : Corner.Ends[1];
					const FRoad& Road = Roads[End.Road];
					const FDreamCityRoadSurface& Surface = Streets.Roads[Road.SubEdge];
					Try(Nearest, Road, End.bRight, End.Along, Corner.Line, End.bRight ? Surface.RightSidewalk : Surface.LeftSidewalk, Corner.Line);
				}
			}
			if (!Connection.bConnected && Missed)
			{
				Connection.Reason += FString::Printf(TEXT("; the nearest it reaches, %.1f m off: %s"), MissedAt / 100.0, Missed);
			}
			if (!Connection.bConnected && bVehicle)
			{
				Said[AnchorIndex] = Warning(FString::Printf(TEXT("a driveway from lot %s reaches no street: %s"), *Anchor.Lot.ToString(), *Connection.Reason), { Anchor.Lot, Anchor.Source });
			}
		});
		for (TOptional<FDreamCityDiagnostic>& Each : Said)
		{
			if (Each.IsSet())
			{
				OutDiagnostics.Add(MoveTemp(Each.GetValue()));
			}
		}
		return Out;
	}
}

namespace DreamCityConnectionsPrivate
{
	/** Where a door stands among its lot's doors: what DoorsOf orders them by. */
	struct FDoorPlace
	{
		int32 Connection = INDEX_NONE;
		bool bMet = false;
		/** The parent edge of the road it meets, and how far along it, cm, the way it is drawn. */
		FDreamCityId Parent;
		double Along = 0.0;
		/** Where it stands, to the centimetre. */
		int64 X = 0;
		int64 Y = 0;

		bool operator<(const FDoorPlace& Other) const
		{
			if (bMet != Other.bMet)
			{
				return bMet;
			}
			if (bMet && Parent != Other.Parent)
			{
				return Parent < Other.Parent;
			}
			// Along an edge to the centimetre, so that a door does not change places with one beside it by a rounding.
			const int64 Here = bMet ? FMath::RoundToInt64(Along) : 0;
			const int64 There = Other.bMet ? FMath::RoundToInt64(Other.Along) : 0;
			if (Here != There)
			{
				return Here < There;
			}
			return X != Other.X ? X < Other.X : (Y != Other.Y ? Y < Other.Y : Connection < Other.Connection);
		}
	};

	/** How far along Points, from their start, the point nearest Point lies, in plan, cm. */
	double AlongLine(const TConstArrayView<FVector> Points, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double BestAlong = 0.0;
		double Walked = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector2D A(Points[Index]);
			const FVector2D Piece = FVector2D(Points[Index + 1]) - A;
			const double Length = Piece.Size();
			const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Piece) / (Length * Length), 0.0, 1.0) : 0.0;
			const double Off = FVector2D::DistSquared(Point, A + Piece * T);
			if (Off < Best)
			{
				Best = Off;
				BestAlong = Walked + Length * T;
			}
			Walked += Length;
		}
		return BestAlong;
	}

	FDoorPlace PlaceOf(const FDreamCityNetwork& Network, const TMap<FDreamCityId, int32>& SubEdges, const FDreamCityConnection& Door, const int32 Index)
	{
		FDoorPlace Place;
		Place.Connection = Index;
		Place.X = FMath::RoundToInt64(Door.From.X);
		Place.Y = FMath::RoundToInt64(Door.From.Y);
		const int32* SubEdge = Door.bConnected ? SubEdges.Find(Door.Road) : nullptr;
		const int32 Parent = SubEdge ? Network.SubEdges[*SubEdge].ParentIndex : INDEX_NONE;
		if (Network.ParentEdges.IsValidIndex(Parent))
		{
			Place.bMet = true;
			Place.Parent = Network.ParentEdges[Parent].Id;
			Place.Along = AlongLine(Network.ParentEdges[Parent].Points, FVector2D(Door.StreetLine));
		}
		return Place;
	}

	TMap<FDreamCityId, int32> SubEdgesById(const FDreamCityNetwork& Network)
	{
		TMap<FDreamCityId, int32> Out;
		Out.Reserve(Network.SubEdges.Num());
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			Out.Add(Network.SubEdges[Index].Id, Index);
		}
		return Out;
	}

	TArray<int32> Ordered(TArray<FDoorPlace>& Places)
	{
		Places.Sort();
		TArray<int32> Out;
		Out.Reserve(Places.Num());
		for (const FDoorPlace& Place : Places)
		{
			Out.Add(Place.Connection);
		}
		return Out;
	}
}

namespace DreamCity
{
	TArray<int32> DoorsOf(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityConnection> Connections, const FDreamCityId& Lot)
	{
		using namespace DreamCityConnectionsPrivate;
		const TMap<FDreamCityId, int32> SubEdges = SubEdgesById(Network);
		TArray<FDoorPlace> Places;
		for (int32 Index = 0; Index < Connections.Num(); ++Index)
		{
			if (Connections[Index].Lot == Lot && Connections[Index].Kind == EDreamCityConnectionKind::Foot)
			{
				Places.Add(PlaceOf(Network, SubEdges, Connections[Index], Index));
			}
		}
		return Ordered(Places);
	}

	TArray<int32> DoorsOf(const UDreamCityData& City, const FDreamCityId& Lot)
	{
		return DoorsOf(City.Network, City.Connections, Lot);
	}

	TMap<FDreamCityId, TArray<int32>> DoorsByLot(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityConnection> Connections)
	{
		using namespace DreamCityConnectionsPrivate;
		const TMap<FDreamCityId, int32> SubEdges = SubEdgesById(Network);
		TMap<FDreamCityId, TArray<FDoorPlace>> Places;
		for (int32 Index = 0; Index < Connections.Num(); ++Index)
		{
			if (Connections[Index].Kind == EDreamCityConnectionKind::Foot)
			{
				Places.FindOrAdd(Connections[Index].Lot).Add(PlaceOf(Network, SubEdges, Connections[Index], Index));
			}
		}
		TMap<FDreamCityId, TArray<int32>> Out;
		Out.Reserve(Places.Num());
		for (TPair<FDreamCityId, TArray<FDoorPlace>>& Each : Places)
		{
			Out.Add(Each.Key, Ordered(Each.Value));
		}
		return Out;
	}

	int32 MainDoor(const TConstArrayView<FDreamCityConnection> Connections, const TConstArrayView<int32> Doors)
	{
		for (const EDreamCityDoorKind Kind : { EDreamCityDoorKind::Shop, EDreamCityDoorKind::Home })
		{
			for (const int32 Door : Doors)
			{
				if (Connections.IsValidIndex(Door) && Connections[Door].Door == Kind)
				{
					return Door;
				}
			}
		}
		return Doors.IsEmpty() ? INDEX_NONE : Doors[0];
	}
}
