// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityThrough.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityPolygon.h"
#include "DreamCityRandom.h"
#include "DreamCitySkybridges.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"

namespace DreamCityThroughPrivate
{
	/** Where the ways passing over a piece are lowest and highest, at the top of their decks; false where none does. */
	bool WaysOver(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityThroughWay> Ways, double& OutLowest, double& OutHighest)
	{
		OutLowest = TNumericLimits<double>::Max();
		OutHighest = -TNumericLimits<double>::Max();
		const DreamCityGeometry::FPolygon Footprint = DreamCityGeometry::RingPolygon(Lot.Polygon);
		TArray<FVector2D> Samples = Lot.Polygon;
		Samples.Add(DreamCityGeometry::Centroid(Lot.Polygon));
		for (const FDreamCityThroughWay& Way : Ways)
		{
			TArray<FVector2D> Centreline;
			for (const FVector& Point : Way.Line)
			{
				Centreline.Emplace(Point.X, Point.Y);
			}
			if (Centreline.Num() < 2)
			{
				continue;
			}
			const double Reach = Way.HalfWidth + Way.Margin + 1.0;
			if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, DreamCityGeometry::Buffer(Centreline, Way.bClosed, Reach))) <= 1.0)
			{
				continue;
			}
			// Its heights across from the piece's corners and middle, and at its own points over the piece.
			const auto Take = [&OutLowest, &OutHighest](const double Z)
			{
				OutLowest = FMath::Min(OutLowest, Z);
				OutHighest = FMath::Max(OutHighest, Z);
			};
			for (const FVector2D& Sample : Samples)
			{
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Sample, Way.Line, Way.bClosed);
				if (Hit.Distance <= Reach)
				{
					Take(DreamCityGeometry::PointAtParam(Way.Line, Way.bClosed, Hit.Param()).Z);
				}
			}
			for (const FVector& Point : Way.Line)
			{
				if (DreamCityGeometry::PointInRing(FVector2D(Point), Lot.Polygon))
				{
					Take(Point.Z);
				}
			}
		}
		return OutLowest <= OutHighest;
	}
}

namespace DreamCity
{
	using namespace DreamCityThroughPrivate;

	TArray<FDreamCityThroughWay> ThroughWays(const FDreamCityNetwork& Network, const TMap<FName, double>& Clearances, const FDreamCityTransit& Transit)
	{
		TArray<FDreamCityThroughWay> Ways;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			const double* Clearance = Clearances.Find(SubEdge.Class);
			if (!Clearance || SubEdge.Layer <= 0 || SubEdge.Points.Num() < 2 || !Network.ParentEdges.IsValidIndex(SubEdge.ParentIndex)
				|| Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				continue;
			}
			FDreamCityThroughWay& Way = Ways.AddDefaulted_GetRef();
			Way.Line = SubEdge.Points;
			Way.HalfWidth = FMath::Max(SubEdge.Width, 0.0) * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0);
			Way.Margin = *Clearance;
		}
		for (const FDreamCityRail& Line : Transit.Lines)
		{
			if (!Line.bThrough || Line.Layer <= 0 || Line.Points.Num() < 2)
			{
				continue;
			}
			FDreamCityThroughWay& Way = Ways.AddDefaulted_GetRef();
			Way.Line = Line.Points;
			Way.bClosed = Line.bLoop;
			Way.HalfWidth = Line.Width * 0.5 + Line.PlatformWidth;
			Way.Margin = DreamCity::Transit::MarginOf(Line);
		}
		return Ways;
	}

	void BuildThrough(TArray<FDreamCityLot>& Lots, const TConstArrayView<FDreamCityThroughWay> Ways, TArray<FDreamCityIdentityRecord>& Identities, const bool bRecord)
	{
		const auto IndexOf = [&Lots](const FDreamCityId& Id)
		{
			const int32 Index = Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Lot, const FDreamCityId& Value) { return Lot.Id < Value; });
			return Lots.IsValidIndex(Index) && Lots[Index].Id == Id ? Index : INDEX_NONE;
		};

		// Every piece built as its building is, none of them -- the building's own lot neither -- covering less than its lot.
		TSet<FDreamCityId> Buildings;
		for (FDreamCityLot& Lot : Lots)
		{
			if (!Lot.Building.IsValid())
			{
				continue;
			}
			Buildings.Add(Lot.Building);
			const int32 Whole = IndexOf(Lot.Building);
			if (Whole == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityLot& Building = Lots[Whole];
			Lot.Grammar = Building.Grammar;
			Lot.Use = Building.Use;
			for (const FName Key : { LotValues::Height, LotValues::StreetSetback, LotValues::SideSetback, LotValues::RearSetback })
			{
				if (const double* Value = Building.Values.Find(Key))
				{
					Lot.Values.Add(Key, *Value);
				}
				else
				{
					Lot.Values.Remove(Key);
				}
			}
		}
		for (FDreamCityLot& Lot : Lots)
		{
			if (Lot.Building.IsValid() || Buildings.Contains(Lot.Id) || Lot.Values.Contains(LotValues::Through))
			{
				Lot.Values.Remove(LotValues::Coverage);
			}
		}

		// Over the roads a building arches over: from its floor to the building's top.
		TSet<FDreamCityId> Gone;
		for (FDreamCityLot& Lot : Lots)
		{
			if (const double* Lifted = Lot.Values.Find(LotValues::Over))
			{
				const double Height = Lot.Values.FindRef(LotValues::Height) - *Lifted;
				Lot.Values.Add(LotValues::Height, Height);
				if (Height < LeastPiece)
				{
					Gone.Add(Lot.Id);
				}
			}
		}

		// Under each way and over it.
		TArray<FDreamCityLot> Over;
		TMap<FDreamCityId, FDreamCityId> OverOf;
		for (FDreamCityLot& Lot : Lots)
		{
			double Lowest = 0.0;
			double Highest = 0.0;
			if (!Lot.Values.Contains(LotValues::Through) || Lot.Values.Contains(LotValues::Over) || !WaysOver(Lot, Ways, Lowest, Highest))
			{
				continue;
			}
			const double Top = Lot.BaseZ + Lot.Values.FindRef(LotValues::Height);
			const double Floor = Highest + TunnelHeadroom;
			if (Top - Floor >= LeastPiece)
			{
				FDreamCityLot& Piece = Over.Add_GetRef(Lot);
				const DreamCityIds::FMade Id = DreamCityIds::LotOver(Lot.Id, bRecord);
				Piece.Id = Id.Id;
				Piece.Building = Lot.Building.IsValid() ? Lot.Building : Lot.Id;
				Piece.BaseZ = Floor;
				Piece.Use = NAME_None;
				Piece.Story = NAME_None;
				Piece.Values.Add(LotValues::Height, Top - Floor);
				Piece.Values.Add(LotValues::Over, Floor - Lot.BaseZ);
				Piece.Values.Remove(LotValues::Clearance);
				OverOf.Add(Lot.Id, Piece.Id);
				Identities.Insert(DreamCityIds::Record(Id, Lot.Id), Algo::LowerBound(Identities, Id.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
			}
			const double Under = FMath::Min(Lot.Values.FindRef(LotValues::Height), Lowest - DeckThickness - ThroughGap - Lot.BaseZ);
			if (Under < LeastPiece)
			{
				Gone.Add(Lot.Id);
			}
			else
			{
				Lot.Values.Add(LotValues::Height, Under);
			}
		}
		for (FDreamCityLot& Piece : Over)
		{
			for (FDreamCityLotEdge& Edge : Piece.Edges)
			{
				if (const FDreamCityId* Across = OverOf.Find(Edge.Neighbor))
				{
					Edge.Neighbor = *Across;
				}
				Edge.bOwnsParty = false;
			}
		}
		Lots.RemoveAll([&Gone](const FDreamCityLot& Lot) { return Gone.Contains(Lot.Id); });
		for (FDreamCityLot& Piece : Over)
		{
			const FDreamCityId Id = Piece.Id;
			Lots.Insert(MoveTemp(Piece), Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
	}

	TArray<FDreamCityLot> CutLandmark(const FDreamCityLot& Landmark, const double Arch, const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityThroughWay> Ways,
		const uint64 SeedRoot, TArray<FDreamCityIdentityRecord>& Identities, const bool bRecord)
	{
		using DreamCityGeometry::FPolygon;
		const FPolygon Footprint = DreamCityGeometry::RingPolygon(Landmark.Polygon);
		const FBox2D Bounds = DreamCityGeometry::PolygonBounds(Footprint);
		const FBox2D Frame = Bounds.ExpandBy(100000.0);
		const auto Touches = [&Footprint](const TArray<FPolygon>& Corridor)
		{
			return DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, Corridor)) > 1.0;
		};

		// The ways through it, out to their clearance; and, arching, the roads on the ground under it, out to their street
		// lines, each with its line.
		TArray<FPolygon> Through;
		for (const FDreamCityThroughWay& Way : Ways)
		{
			TArray<FVector2D> Centreline;
			for (const FVector& Point : Way.Line)
			{
				Centreline.Emplace(Point.X, Point.Y);
			}
			const TArray<FPolygon> Corridor = Centreline.Num() >= 2 ? DreamCityGeometry::Buffer(Centreline, Way.bClosed, Way.HalfWidth + Way.Margin) : TArray<FPolygon>();
			if (!Corridor.IsEmpty() && Touches(Corridor))
			{
				Through.Append(Corridor);
			}
		}
		TArray<FPolygon> Under;
		TArray<const FDreamCitySubEdge*> Roads;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			if (Arch <= 0.0 || SubEdge.Layer != 0 || SubEdge.Width <= 0 || SubEdge.Points.Num() < 2 || !Network.ParentEdges.IsValidIndex(SubEdge.ParentIndex)
				|| Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				continue;
			}
			TArray<FVector2D> Centreline;
			for (const FVector& Point : SubEdge.Points)
			{
				Centreline.Emplace(Point.X, Point.Y);
			}
			const TArray<FPolygon> Surface = DreamCityGeometry::Buffer(Centreline, false, SubEdge.Width * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0));
			if (Touches(Surface))
			{
				Under.Append(Surface);
				Roads.Add(&SubEdge);
			}
		}
		if (Through.IsEmpty() && Under.IsEmpty())
		{
			return { Landmark };
		}

		// The pieces: beside, under the ways, over the roads.
		enum class EKind : uint8 { Beside, Column, Arch };
		struct FPiece
		{
			TArray<FVector2D> Ring;
			EKind Kind = EKind::Beside;
			double Area = 0.0;
			FVector2D Centroid = FVector2D::ZeroVector;
			FDreamCityId Id;

			/** Over the streets: the street it spans, the one nearest its middle. */
			FDreamCityId Spans;
		};
		TArray<FPiece> Pieces;
		TArray<FPolygon> Passing = Through;
		Passing.Append(Under);
		const auto Add = [&Pieces](const TArray<FPolygon>& Parts, const EKind Kind)
		{
			for (const FPolygon& Part : Parts)
			{
				const double Area = DreamCityGeometry::PolygonArea(Part);
				if (Area < 2500.0)
				{
					continue;
				}
				// Clean, as a block's lots are: no corner nearer the next than a centimetre, none that is no corner; and the
				// sliver the booleans leave where the landmark's edge runs just over a street line is no piece.
				TArray<FVector2D> Ring = DreamCityGeometry::RemoveCracks(DreamCityGeometry::SimplifyRing(Part.GetOuter().GetVertices(), 1.0, 0.05), 1.0);
				if (Ring.Num() < 3 || DreamCity::Polygon::Inradius(Ring) < LeastPieceWidth * 0.5)
				{
					continue;
				}
				FPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Ring = MoveTemp(Ring);
				if (DreamCityGeometry::SignedArea(Piece.Ring) < 0.0)
				{
					Algo::Reverse(Piece.Ring);
				}
				Piece.Kind = Kind;
				Piece.Area = Area;
				Piece.Centroid = DreamCityGeometry::Centroid(Piece.Ring);
			}
		};
		Add(DreamCityGeometry::Difference({ Footprint }, Passing, Frame), EKind::Beside);
		Add(DreamCityGeometry::Intersection({ Footprint }, Through, Frame), EKind::Column);
		Add(DreamCityGeometry::Difference(DreamCityGeometry::Intersection({ Footprint }, Under, Frame), Through, Frame), EKind::Arch);
		if (Pieces.IsEmpty())
		{
			return { Landmark };
		}
		Pieces.Sort([](const FPiece& A, const FPiece& B)
		{
			if (A.Kind != B.Kind)
			{
				return A.Kind < B.Kind;
			}
			const int64 AX = FMath::RoundToInt64(A.Centroid.X / 100.0);
			const int64 BX = FMath::RoundToInt64(B.Centroid.X / 100.0);
			if (AX != BX)
			{
				return AX < BX;
			}
			const int64 AY = FMath::RoundToInt64(A.Centroid.Y / 100.0);
			const int64 BY = FMath::RoundToInt64(B.Centroid.Y / 100.0);
			return AY != BY ? AY < BY : A.Area > B.Area;
		});
		int32 Kept = 0;
		for (int32 Index = 1; Index < Pieces.Num(); ++Index)
		{
			if (Pieces[Index].Kind == Pieces[Kept].Kind && Pieces[Index].Area > Pieces[Kept].Area)
			{
				Kept = Index;
			}
		}
		for (int32 Index = 0, Ordinal = 0; Index < Pieces.Num(); ++Index)
		{
			if (Index == Kept)
			{
				Pieces[Index].Id = Landmark.Id;
				continue;
			}
			const DreamCityIds::FMade Made = DreamCityIds::LotPiece(Landmark.Id, Ordinal++, bRecord);
			Pieces[Index].Id = Made.Id;
			Identities.Insert(DreamCityIds::Record(Made, Landmark.Id), Algo::LowerBound(Identities, Made.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}

		// The street each piece over the streets spans.
		for (FPiece& Piece : Pieces)
		{
			double Nearest = TNumericLimits<double>::Max();
			for (const FDreamCitySubEdge* Road : Roads)
			{
				const double Distance = Piece.Kind == EKind::Arch ? DreamCityGeometry::ClosestOnPolyline(Piece.Centroid, Road->Points, false).Distance : Nearest;
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Piece.Spans = Network.ParentEdges[Road->ParentIndex].Id;
				}
			}
		}

		// A corner of one piece in the middle of another's edge splits that edge, so every edge has one thing across.
		constexpr double Tolerance = 1.0;
		for (FPiece& Piece : Pieces)
		{
			TArray<FVector2D> Conformed;
			for (int32 Edge = 0; Edge < Piece.Ring.Num(); ++Edge)
			{
				const FVector2D A = Piece.Ring[Edge];
				const FVector2D B = Piece.Ring[(Edge + 1) % Piece.Ring.Num()];
				Conformed.Add(A);
				TArray<TPair<double, FVector2D>> Inserted;
				for (const FPiece& Other : Pieces)
				{
					for (const FVector2D& Corner : Other.Ring)
					{
						double T = 0.0;
						if (&Other != &Piece && DreamCityGeometry::DistanceToSegment(Corner, A, B, T) <= Tolerance && FVector2D::Distance(Corner, A) > Tolerance && FVector2D::Distance(Corner, B) > Tolerance)
						{
							Inserted.Emplace(T, Corner);
						}
					}
				}
				Inserted.Sort([](const TPair<double, FVector2D>& X, const TPair<double, FVector2D>& Y) { return X.Key < Y.Key; });
				for (const TPair<double, FVector2D>& Point : Inserted)
				{
					if (FVector2D::Distance(Point.Value, Conformed.Last()) > Tolerance)
					{
						Conformed.Add(Point.Value);
					}
				}
			}
			Piece.Ring = MoveTemp(Conformed);
		}

		TArray<FDreamCityLot> Out;
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			const FPiece& Piece = Pieces[Index];
			FDreamCityLot& Lot = Out.Add_GetRef(Landmark);
			Lot.Id = Piece.Id;
			Lot.Building = Index == Kept ? FDreamCityId() : Landmark.Id;
			Lot.Polygon = Piece.Ring;
			Lot.Edges.Reset();
			Lot.Values.Add(LotValues::Area, Piece.Area);
			if (Piece.Kind != EKind::Column)
			{
				Lot.Values.Remove(LotValues::Clearance);
			}
			if (Piece.Kind != EKind::Beside)
			{
				Lot.Values.Add(LotValues::Through, 1.0);
			}
			const FDreamCityId& Spanned = Piece.Spans;
			if (Piece.Kind == EKind::Arch)
			{
				// Over the highest road under it.
				double Highest = -TNumericLimits<double>::Max();
				for (const FDreamCitySubEdge* Road : Roads)
				{
					for (const FVector2D& Corner : Piece.Ring)
					{
						const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Corner, Road->Points, false);
						if (Hit.Distance <= Road->Width * 0.5 + FMath::Max(Road->Sidewalk, 0.0) + Tolerance)
						{
							Highest = FMath::Max(Highest, DreamCityGeometry::PointAtParam(Road->Points, false, Hit.Param()).Z);
						}
					}
				}
				Lot.BaseZ = (Highest > -TNumericLimits<double>::Max() ? Highest : Landmark.BaseZ) + Arch;
				Lot.Values.Add(LotValues::Over, Lot.BaseZ - Landmark.BaseZ);
				Lot.Use = NAME_None;
				Lot.Story = NAME_None;
			}
			const int32 Count = Lot.Polygon.Num();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FVector2D A = Lot.Polygon[Edge];
				const FVector2D B = Lot.Polygon[(Edge + 1) % Count];
				FDreamCityLotEdge& Facing = Lot.Edges.AddDefaulted_GetRef();
				// Along the landmark's own edge: what that faces.
				bool bFound = false;
				for (int32 Original = 0; !bFound && Original < Landmark.Polygon.Num() && Original < Landmark.Edges.Num(); ++Original)
				{
					double T = 0.0;
					const FVector2D P = Landmark.Polygon[Original];
					const FVector2D Q = Landmark.Polygon[(Original + 1) % Landmark.Polygon.Num()];
					if (DreamCityGeometry::DistanceToSegment(A, P, Q, T) <= Tolerance && DreamCityGeometry::DistanceToSegment(B, P, Q, T) <= Tolerance)
					{
						// A piece over the streets faces, there, the street it spans, running out under it.
						const FDreamCityLotEdge& Was = Landmark.Edges[Original];
						Facing.Category = Spanned.IsValid() ? EDreamCityEdgeCategory::Front : Was.Category;
						Facing.Neighbor = Spanned.IsValid() ? Spanned : Was.Neighbor;
						Facing.Tags = Was.Tags;
						bFound = true;
					}
				}
				// Between two pieces: a wall they share, named from the lesser by its edge, the piece beside building it -- or, from
				// beside a piece over the streets, the street under it, which the piece beside faces whole.
				for (int32 Other = 0; !bFound && Other < Pieces.Num(); ++Other)
				{
					const TArray<FVector2D>& Ring = Pieces[Other].Ring;
					for (int32 Step = 0; !bFound && Other != Index && Step < Ring.Num(); ++Step)
					{
						if (FVector2D::Distance(Ring[Step], B) > Tolerance || FVector2D::Distance(Ring[(Step + 1) % Ring.Num()], A) > Tolerance)
						{
							continue;
						}
						if (Piece.Kind == EKind::Beside && Pieces[Other].Kind == EKind::Arch && Pieces[Other].Spans.IsValid())
						{
							Facing.Category = EDreamCityEdgeCategory::Front;
							Facing.Neighbor = Pieces[Other].Spans;
							bFound = true;
							continue;
						}
						const FDreamCityId& Across = Pieces[Other].Id;
						const DreamCityIds::FMade Wall = DreamCityIds::Party(Lot.Id, Across, Lot.Id < Across ? Edge : Step, bRecord);
						Facing.Category = EDreamCityEdgeCategory::Party;
						Facing.Neighbor = Across;
						Facing.Party = Wall.Id;
						Facing.PartySeed = SeedFor(SeedRoot, Wall.Id);
						Facing.bOwnsParty = Piece.Kind == EKind::Beside && Pieces[Other].Kind != EKind::Beside;
						if (Lot.Id < Across)
						{
							Identities.Insert(DreamCityIds::Record(Wall), Algo::LowerBound(Identities, Wall.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
						}
						bFound = true;
					}
				}
			}
		}
		return Out;
	}

	TArray<FDreamCityLot> PlaceSpans(const FDreamCityLayout& Layout, const TFunctionRef<const FDreamCitySpanRules*(const FDreamCityLot&)> RulesOf,
		TArray<FDreamCityIdentityRecord>& Identities, const bool bRecord)
	{
		TArray<const FDreamCitySpanRules*> Rules;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const FDreamCitySpanRules* Asked = RulesOf(Lot);
			Rules.Add(Asked && Asked->IsSet() ? Asked : nullptr);
		}
		const TArray<FDreamCityLotsAcross> Across = LotsAcross(Layout, [&Layout, &Rules](const FDreamCityLot& Lot)
		{
			const FDreamCitySpanRules* Asked = Rules[&Lot - Layout.Lots.GetData()];
			return Asked ? Asked->Width : 0.0;
		});

		// Each drawn, along each street in turn, those too near one kept before it left out.
		TArray<FDreamCityLot> Out;
		int32 LastRoad = INDEX_NONE;
		double LastStation = 0.0;
		for (const FDreamCityLotsAcross& Pair : Across)
		{
			const FDreamCityLot& First = Layout.Lots[Pair.First];
			const FDreamCityLot& Second = Layout.Lots[Pair.Second];
			const FDreamCitySpanRules& Asked = *Rules[Pair.First];
			const DreamCityIds::FMade Id = DreamCityIds::LotSpan(First.Id, Second.Id, bRecord);
			FDreamCityRandom Random(SeedFor(Layout.SeedRoot, Id.Id));
			if (Random.Fraction() >= Asked.Chance)
			{
				continue;
			}
			// Its floor, raised while the street would not pass under it.
			const double Base = FMath::Max(First.BaseZ, Second.BaseZ);
			const double Top = FMath::Min(First.BaseZ + First.Values.FindRef(LotValues::Height), Second.BaseZ + Second.Values.FindRef(LotValues::Height));
			int32 Floor = Random.RangeInt(Asked.MinFloor, FMath::Max(Asked.MinFloor, Asked.MaxFloor));
			while (Floor <= Asked.MaxFloor && Base + Floor * Asked.FloorHeight - Pair.RoadZ < TunnelHeadroom)
			{
				++Floor;
			}
			const double FloorZ = Base + Floor * Asked.FloorHeight;
			if (Floor > FMath::Max(Asked.MinFloor, Asked.MaxFloor) || Top - FloorZ < 2.0 * Asked.FloorHeight)
			{
				continue;
			}
			if (Pair.Road == LastRoad && Pair.Station - LastStation < Asked.Spacing)
			{
				continue;
			}
			LastRoad = Pair.Road;
			LastStation = Pair.Station;

			// Across the street, on into each building past its street line by its setback.
			const FVector2D From = Pair.OnFirst - Pair.FirstOut * (First.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			const FVector2D To = Pair.OnSecond - Pair.SecondOut * (Second.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			const FVector2D Way = (To - From).GetSafeNormal();
			const FVector2D Half = FVector2D(-Way.Y, Way.X) * (Asked.Width * 0.5);
			FDreamCityLot& Span = Out.AddDefaulted_GetRef();
			Span.Id = Id.Id;
			Span.Face = First.Face;
			Span.District = First.District;
			Span.FrontageEdge = First.FrontageEdge;
			Span.Building = First.Id;
			Span.Seed = First.Seed;
			Span.Grammar = First.Grammar;
			Span.BaseZ = FloorZ;
			// Along the street on its right, across into the second building, back along it, and across into the first.
			Span.Polygon = { From - Half, To - Half, To + Half, From + Half };
			Span.Edges.SetNum(4);
			for (const TPair<int32, const FDreamCityLot*> End : { TPair<int32, const FDreamCityLot*>(1, &Second), TPair<int32, const FDreamCityLot*>(3, &First) })
			{
				FDreamCityLotEdge& Edge = Span.Edges[End.Key];
				const DreamCityIds::FMade Wall = DreamCityIds::Party(Span.Id, End.Value->Id, 0, bRecord);
				Edge.Category = EDreamCityEdgeCategory::Party;
				Edge.Neighbor = End.Value->Id;
				Edge.Party = Wall.Id;
				Edge.PartySeed = SeedFor(Layout.SeedRoot, Wall.Id);
				Edge.bOwnsParty = false;
				Identities.Insert(DreamCityIds::Record(Wall), Algo::LowerBound(Identities, Wall.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
			}
			Span.Values.Add(LotValues::Height, Top - FloorZ);
			Span.Values.Add(LotValues::Through, 1.0);
			Span.Values.Add(LotValues::Over, FloorZ - First.BaseZ);
			Span.Values.Add(LotValues::Area, Asked.Width * FVector2D::Distance(From, To));
			Span.Values.Add(LotValues::Frontage, Asked.Width);
			Span.Values.Add(LotValues::Depth, FVector2D::Distance(From, To));
			Identities.Insert(DreamCityIds::Record(Id, First.Id), Algo::LowerBound(Identities, Id.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
		return Out;
	}

	void BakeThrough(const TConstArrayView<FDreamCityLot> Lots, FDreamCitySurfaceMesh& Out, FDreamCitySurfaceMesh& Lamps)
	{
		constexpr double Drop = 5.0;
		for (const FDreamCityLot& Lot : Lots)
		{
			const int32 Count = Lot.Polygon.Num();
			if (!Lot.Values.Contains(LotValues::Over) || Count < 3)
			{
				continue;
			}
			TArray<FVector> Underside;
			for (int32 Index = Count - 1; Index >= 0; --Index)
			{
				Underside.Emplace(Lot.Polygon[Index], Lot.BaseZ);
			}
			Out.AddPolygon(Underside, FVector::DownVector);

			// Its lamps, in rows along its longest edge, from the corner of the box that holds it that way.
			int32 Longest = 0;
			for (int32 Edge = 1; Edge < Count; ++Edge)
			{
				if (FVector2D::DistSquared(Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Count]) > FVector2D::DistSquared(Lot.Polygon[Longest], Lot.Polygon[(Longest + 1) % Count]))
				{
					Longest = Edge;
				}
			}
			const FVector2D Along = (Lot.Polygon[(Longest + 1) % Count] - Lot.Polygon[Longest]).GetSafeNormal();
			const FVector2D Across(-Along.Y, Along.X);
			FBox2D Box(ForceInit);
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Box += FVector2D(FVector2D::DotProduct(Corner, Along), FVector2D::DotProduct(Corner, Across));
			}
			const FVector2D HalfAlong = Along * (ThroughLampLength * 0.5);
			const FVector2D HalfAcross = Across * (ThroughLampWidth * 0.5);
			const double Z = Lot.BaseZ - Drop;
			for (double U = Box.Min.X + ThroughLampSpacing * 0.5; U < Box.Max.X; U += ThroughLampSpacing)
			{
				for (double V = Box.Min.Y + ThroughLampSpacing * 0.5; V < Box.Max.Y; V += ThroughLampSpacing)
				{
					const FVector2D Middle = Along * U + Across * V;
					const FVector2D Corners[] = { Middle - HalfAlong - HalfAcross, Middle + HalfAlong - HalfAcross, Middle + HalfAlong + HalfAcross, Middle - HalfAlong + HalfAcross };
					bool bUnder = true;
					for (const FVector2D& Corner : Corners)
					{
						bUnder &= DreamCityGeometry::PointInRing(Corner, Lot.Polygon);
					}
					if (bUnder)
					{
						Lamps.AddPolygon({ FVector(Corners[0], Z), FVector(Corners[1], Z), FVector(Corners[2], Z), FVector(Corners[3], Z) }, FVector::DownVector);
					}
				}
			}
		}
	}
}
