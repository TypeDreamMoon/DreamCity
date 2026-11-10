// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySkybridges.h"

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityLot.h"
#include "DreamCityRandom.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityTraffic.h"

namespace DreamCitySkybridgesPrivate
{
	/** How far across a street two lots' fronts may face each other, cm: from a lane between them to a boulevard. */
	constexpr double LeastAcross = 400.0;
	constexpr double MostAcross = 6000.0;

	/** How square two fronts face each other at least: the cosine of the angle between them, 20 degrees. */
	constexpr double Facing = 0.94;

	/** How far past the bridge's walls each front reaches along the street at least, cm. */
	constexpr double OverlapMargin = 100.0;

	/** The squares the lots' fronts are kept by, to find those across a street from one another, cm. */
	constexpr double Square = 4000.0;

	/** One edge of a lot that fronts a street: from A to B, as the lot winds; Out, away from the lot. */
	struct FFront
	{
		int32 Lot = INDEX_NONE;
		FVector2D A = FVector2D::ZeroVector;
		FVector2D B = FVector2D::ZeroVector;
		FVector2D Along = FVector2D::ZeroVector;
		FVector2D Out = FVector2D::ZeroVector;
		double Length = 0.0;
	};

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

	/** Where the road's centreline passes nearest Point: how far from it in plan, how far along it, and its height there. */
	double NearestOnLine(TConstArrayView<FVector> Line, const FVector2D& Point, double& OutStation, double& OutZ)
	{
		double Nearest = TNumericLimits<double>::Max();
		double Along = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D Segment = FVector2D(Line[Index + 1]) - A;
			const double LengthSquared = Segment.SizeSquared();
			const double T = LengthSquared > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Segment) / LengthSquared, 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(A + Segment * T, Point);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				OutStation = Along + FMath::Sqrt(LengthSquared) * T;
				OutZ = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
			}
			Along += FMath::Sqrt(LengthSquared);
		}
		return Nearest;
	}
}

namespace DreamCity
{
	using namespace DreamCitySkybridgesPrivate;

	TArray<FDreamCityLotsAcross> LotsAcross(const FDreamCityLayout& Layout, const TFunctionRef<double(const FDreamCityLot&)> WidthOf)
	{
		// The lots that ask, and their fronts, by the squares they lie in.
		TArray<double> Widths;
		TArray<FFront> Fronts;
		TMap<FIntPoint, TArray<int32>> FrontsIn;
		for (int32 Lot = 0; Lot < Layout.Lots.Num(); ++Lot)
		{
			const FDreamCityLot& Each = Layout.Lots[Lot];
			Widths.Add(Each.bInner || Each.Values.FindRef(LotValues::Height) <= 0.0 ? 0.0 : WidthOf(Each));
			if (Widths.Last() <= 0.0)
			{
				continue;
			}
			for (int32 Edge = 0; Edge < Each.Edges.Num() && Edge < Each.Polygon.Num(); ++Edge)
			{
				if (Each.Edges[Edge].Category != EDreamCityEdgeCategory::Front)
				{
					continue;
				}
				FFront Front;
				Front.Lot = Lot;
				Front.A = Each.Polygon[Edge];
				Front.B = Each.Polygon[(Edge + 1) % Each.Polygon.Num()];
				Front.Length = FVector2D::Distance(Front.A, Front.B);
				if (Front.Length <= KINDA_SMALL_NUMBER)
				{
					continue;
				}
				// The footprint winds with its inside on the left of each edge: out is on its right.
				Front.Along = (Front.B - Front.A) / Front.Length;
				Front.Out = FVector2D(Front.Along.Y, -Front.Along.X);
				FrontsIn.FindOrAdd(SquareOf((Front.A + Front.B) * 0.5)).Add(Fronts.Add(Front));
			}
		}

		// The streets a bridge may cross: on the ground, for cars; their centrelines by the squares they pass through.
		const FDreamCityNetwork& Network = Layout.Network;
		TMap<FIntPoint, TArray<int32>> RoadsIn;
		TArray<double> HalfWidths;
		HalfWidths.Init(0.0, Network.SubEdges.Num());
		for (int32 Road = 0; Road < Network.SubEdges.Num() && Road < Layout.Streets.Roads.Num(); ++Road)
		{
			const FDreamCityRoadSurface& Surface = Layout.Streets.Roads[Road];
			const FDreamCitySubEdge& Edge = Network.SubEdges[Road];
			if (Edge.Layer != 0 || Surface.bFoot || Surface.Carriageway.Left.IsEmpty() || Surface.Carriageway.Right.IsEmpty())
			{
				continue;
			}
			HalfWidths[Road] = FVector::Dist2D(Surface.Carriageway.Left[0], Surface.Carriageway.Right[0]) * 0.5;
			TSet<FIntPoint> Squares;
			for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
			{
				const FVector2D A(Edge.Points[Index]);
				const FVector2D B(Edge.Points[Index + 1]);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / (Square * 0.5)));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					Squares.Add(SquareOf(FMath::Lerp(A, B, double(Step) / Steps)));
				}
			}
			for (const FIntPoint& Each : Squares)
			{
				RoadsIn.FindOrAdd(Each).Add(Road);
			}
		}

		// Each pair of fronts facing each other across a street, overlapping enough along it: one candidate a pair of lots,
		// the one that overlaps most.
		TMap<TPair<int32, int32>, FDreamCityLotsAcross> Pairs;
		for (const FFront& Front : Fronts)
		{
			const FIntPoint Home = SquareOf((Front.A + Front.B) * 0.5);
			for (int32 Y = -2; Y <= 2; ++Y)
			{
				for (int32 X = -2; X <= 2; ++X)
				{
					for (const int32 Index : FrontsIn.FindRef(Home + FIntPoint(X, Y)))
					{
						const FFront& Other = Fronts[Index];
						const FDreamCityLot& Mine = Layout.Lots[Front.Lot];
						const FDreamCityLot& Theirs = Layout.Lots[Other.Lot];
						// Each pair once, from the lot with the lesser identity.
						if (!(Mine.Id < Theirs.Id) || FVector2D::DotProduct(Front.Out, Other.Out) > -Facing)
						{
							continue;
						}
						const double Across = FVector2D::DotProduct((Other.A + Other.B) * 0.5 - (Front.A + Front.B) * 0.5, Front.Out);
						if (Across < LeastAcross || Across > MostAcross)
						{
							continue;
						}
						// Where the other front lies along this one.
						const double OtherFrom = FVector2D::DotProduct(Other.A - Front.A, Front.Along);
						const double OtherTo = FVector2D::DotProduct(Other.B - Front.A, Front.Along);
						const double Low = FMath::Max(0.0, FMath::Min(OtherFrom, OtherTo));
						const double High = FMath::Min(Front.Length, FMath::Max(OtherFrom, OtherTo));
						const double Width = FMath::Max(Widths[Front.Lot], Widths[Other.Lot]);
						if (High - Low < Width + 2.0 * OverlapMargin)
						{
							continue;
						}
						const FVector2D OnFirst = Front.A + Front.Along * ((Low + High) * 0.5);
						// Straight across to the other front's line.
						const double Facing2 = FVector2D::DotProduct(Front.Out, Other.Out);
						const double Reach = FVector2D::DotProduct(Other.A - OnFirst, Other.Out) / Facing2;
						const FVector2D OnSecond = OnFirst + Front.Out * Reach;
						const FVector2D Middle = (OnFirst + OnSecond) * 0.5;
						// The street between them: the centreline nearest the middle, which runs within its carriageway.
						int32 Road = INDEX_NONE;
						double Station = 0.0;
						double RoadZ = 0.0;
						double Best = TNumericLimits<double>::Max();
						for (const int32 Candidate : RoadsIn.FindRef(SquareOf(Middle)))
						{
							double At = 0.0;
							double Z = 0.0;
							const double Distance = NearestOnLine(Network.SubEdges[Candidate].Points, Middle, At, Z);
							if (Distance <= HalfWidths[Candidate] + 100.0 && Distance < Best)
							{
								Best = Distance;
								Road = Candidate;
								Station = At;
								RoadZ = Z;
							}
						}
						if (Road == INDEX_NONE)
						{
							continue;
						}
						const TPair<int32, int32> Key(Front.Lot, Other.Lot);
						FDreamCityLotsAcross* Kept = Pairs.Find(Key);
						if (!Kept || Kept->Overlap < High - Low)
						{
							FDreamCityLotsAcross& Pair = Pairs.Add(Key);
							Pair.First = Front.Lot;
							Pair.Second = Other.Lot;
							Pair.Road = Road;
							Pair.Station = Station;
							Pair.Overlap = High - Low;
							Pair.OnFirst = OnFirst;
							Pair.OnSecond = OnSecond;
							Pair.FirstOut = Front.Out;
							Pair.SecondOut = Other.Out;
							Pair.RoadZ = RoadZ;
						}
					}
				}
			}
		}

		TArray<FDreamCityLotsAcross> Across;
		Pairs.GenerateValueArray(Across);
		Across.Sort([&Network](const FDreamCityLotsAcross& A, const FDreamCityLotsAcross& B)
		{
			if (A.Road != B.Road)
			{
				return Network.SubEdges[A.Road].Id < Network.SubEdges[B.Road].Id;
			}
			return A.Station < B.Station || (A.Station == B.Station && A.First < B.First);
		});
		return Across;
	}

	TArray<FDreamCitySkybridge> PlaceSkybridges(const FDreamCityLayout& Layout, const TFunctionRef<const FDreamCitySkybridgeRules*(const FDreamCityLot&)> RulesOf)
	{
		TArray<const FDreamCitySkybridgeRules*> Rules;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const FDreamCitySkybridgeRules* Asked = Lot.bInner || Lot.Values.FindRef(LotValues::Height) <= 0.0 ? nullptr : RulesOf(Lot);
			Rules.Add(Asked && Asked->IsSet() ? Asked : nullptr);
		}
		const FDreamCityNetwork& Network = Layout.Network;
		const TArray<FDreamCityLotsAcross> Candidates = LotsAcross(Layout, [&Layout, &Rules](const FDreamCityLot& Lot)
		{
			const FDreamCitySkybridgeRules* Asked = Rules[&Lot - Layout.Lots.GetData()];
			return Asked ? Asked->Width : 0.0;
		});

		// Each drawn, along each street in turn, those too near one kept before it left out.
		TArray<FDreamCitySkybridge> Out;
		int32 LastRoad = INDEX_NONE;
		double LastStation = 0.0;
		for (const FDreamCityLotsAcross& Pair : Candidates)
		{
			const FDreamCityLot& First = Layout.Lots[Pair.First];
			const FDreamCityLot& Second = Layout.Lots[Pair.Second];
			const FDreamCitySkybridgeRules& Asked = *Rules[Pair.First];
			FDreamCitySkybridge Bridge;
			Bridge.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("skybridge")).Id(First.Id).Id(Second.Id).Build();
			FDreamCityRandom Random(SeedFor(Layout.SeedRoot, Bridge.Id));
			if (Random.Fraction() >= Asked.Chance)
			{
				continue;
			}
			// Its floor, lowered while either building would not rise over its roof.
			const double Base = FMath::Max(First.BaseZ, Second.BaseZ);
			const double Top = FMath::Min(First.BaseZ + First.Values.FindRef(LotValues::Height), Second.BaseZ + Second.Values.FindRef(LotValues::Height));
			int32 Floor = Random.RangeInt(Asked.MinFloor, FMath::Max(Asked.MinFloor, Asked.MaxFloor));
			while (Floor >= Asked.MinFloor && Base + Floor * Asked.FloorHeight + SkybridgeHeadroom + SkybridgeRoof + SkybridgeAbove > Top)
			{
				--Floor;
			}
			const double FloorZ = Base + Floor * Asked.FloorHeight;
			if (Floor < Asked.MinFloor || FloorZ - SkybridgeSlab - Pair.RoadZ < SkybridgeClearance)
			{
				continue;
			}
			if (Pair.Road == LastRoad && Pair.Station - LastStation < Asked.Spacing)
			{
				continue;
			}
			LastRoad = Pair.Road;
			LastStation = Pair.Station;
			Bridge.FromLot = First.Id;
			Bridge.ToLot = Second.Id;
			Bridge.Road = Network.SubEdges[Pair.Road].Id;
			Bridge.Width = Asked.Width;
			Bridge.Floor = Floor;
			Bridge.Profile = Asked.Profile;
			// On into each building past its street line, by its setback.
			const FVector2D From = Pair.OnFirst - Pair.FirstOut * (First.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			const FVector2D To = Pair.OnSecond - Pair.SecondOut * (Second.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			Bridge.From = FVector(From, FloorZ);
			Bridge.To = FVector(To, FloorZ);
			Out.Add(Bridge);
		}
		return Out;
	}

	void BakeSkybridges(const TConstArrayView<FDreamCitySkybridge> Bridges, FDreamCitySurfaceMesh& Structure, FDreamCitySurfaceMesh& Floor, FDreamCitySurfaceMesh& Glazing)
	{
		for (const FDreamCitySkybridge& Bridge : Bridges)
		{
			const FVector2D Way = FVector2D(Bridge.To - Bridge.From).GetSafeNormal();
			if (Way.IsNearlyZero())
			{
				continue;
			}
			const FVector Side(-Way.Y, Way.X, 0.0);
			const FVector Half = Side * (Bridge.Width * 0.5);
			const FVector Up = FVector::UpVector;
			const double Z = Bridge.From.Z;
			const auto At = [&Bridge](const bool bTo, const FVector& Across, const double Height)
			{
				const FVector End = bTo ? Bridge.To : Bridge.From;
				return FVector(End.X, End.Y, Height) + Across;
			};
			// The floor, and the slab under it: its underside and its two edges along the street's way.
			Floor.AddPolygon({ At(false, -Half, Z), At(true, -Half, Z), At(true, Half, Z), At(false, Half, Z) }, Up);
			const double Under = Z - SkybridgeSlab;
			Structure.AddPolygon({ At(false, -Half, Under), At(true, -Half, Under), At(true, Half, Under), At(false, Half, Under) }, -Up);
			// The roof over the walk, its ceiling and its edges.
			const double Ceiling = Z + SkybridgeHeadroom;
			const double RoofTop = Ceiling + SkybridgeRoof;
			Structure.AddPolygon({ At(false, -Half, RoofTop), At(true, -Half, RoofTop), At(true, Half, RoofTop), At(false, Half, RoofTop) }, Up);
			Structure.AddPolygon({ At(false, -Half, Ceiling), At(true, -Half, Ceiling), At(true, Half, Ceiling), At(false, Half, Ceiling) }, -Up);
			for (const double Sign : { -1.0, 1.0 })
			{
				const FVector Edge = Half * Sign;
				Structure.AddPolygon({ At(false, Edge, Under), At(true, Edge, Under), At(true, Edge, Z), At(false, Edge, Z) }, Side * Sign);
				Structure.AddPolygon({ At(false, Edge, Ceiling), At(true, Edge, Ceiling), At(true, Edge, RoofTop), At(false, Edge, RoofTop) }, Side * Sign);
				// The glass between, seen from the street and from the walk.
				const TArray<FVector> Pane = { At(false, Edge, Z), At(true, Edge, Z), At(true, Edge, Ceiling), At(false, Edge, Ceiling) };
				Glazing.AddPolygon(Pane, Side * Sign);
				Glazing.AddPolygon(Pane, -Side * Sign);
			}
		}
	}
}

namespace DreamCity
{
	TArray<FDreamCitySkybridge> PlaceDrawnSkybridges(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCitySkybridgeDefinition> Drawn,
		TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		TArray<FDreamCitySkybridge> Out;
		const auto Say = [&OutDiagnostics](const FDreamCitySkybridgeDefinition& Bridge, const FString& Why)
		{
			FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = TEXT("DCT5305");
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.Line = Bridge.Position.Line;
			Diagnostic.Column = Bridge.Position.Column;
			Diagnostic.Message = FString::Printf(TEXT("skybridge %s %s, and is left out"), *Bridge.Name.ToString(), *Why);
		};
		// The lot built on that holds a point.
		const auto LotAt = [&Layout](const FVector2D& Point)
		{
			for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
			{
				const FDreamCityLot& Lot = Layout.Lots[Index];
				if (Lot.Polygon.Num() >= 3 && Lot.Values.FindRef(LotValues::Height) > 0.0 && FBox2D(Lot.Polygon).IsInside(Point)
					&& DreamCityGeometry::PointInRing(Point, Lot.Polygon))
				{
					return Index;
				}
			}
			return int32(INDEX_NONE);
		};
		// Where along From to To the line crosses a lot's outline, the last time or the first, and the setback of the edge it
		// crosses there; false where it crosses none.
		const auto Crossing = [](const FDreamCityLot& Lot, const FVector2D& From, const FVector2D& To, const bool bLast, double& OutT, double& OutSetback)
		{
			bool bFound = false;
			const int32 Count = Lot.Polygon.Num();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FVector2D A = Lot.Polygon[Edge];
				const FVector2D B = Lot.Polygon[(Edge + 1) % Count];
				const FVector2D Way = To - From;
				const FVector2D Side = B - A;
				const double Denominator = FVector2D::CrossProduct(Way, Side);
				if (FMath::Abs(Denominator) < UE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = FVector2D::CrossProduct(A - From, Side) / Denominator;
				const double U = FVector2D::CrossProduct(A - From, Way) / Denominator;
				if (T < 0.0 || T > 1.0 || U < 0.0 || U > 1.0 || (bFound && (bLast ? T <= OutT : T >= OutT)))
				{
					continue;
				}
				bFound = true;
				OutT = T;
				const EDreamCityEdgeCategory Category = Lot.Edges.IsValidIndex(Edge) ? Lot.Edges[Edge].Category : EDreamCityEdgeCategory::Side;
				OutSetback = FMath::Max(0.0, Category == EDreamCityEdgeCategory::Front ? Lot.Values.FindRef(LotValues::StreetSetback)
					: Category == EDreamCityEdgeCategory::Back ? Lot.Values.FindRef(LotValues::RearSetback)
					: Category == EDreamCityEdgeCategory::Party ? 0.0 : Lot.Values.FindRef(LotValues::SideSetback));
			}
			return bFound;
		};
		const FDreamCityNetwork& Network = Layout.Network;
		for (const FDreamCitySkybridgeDefinition& Bridge : Drawn)
		{
			const int32 First = LotAt(Bridge.From);
			const int32 Second = LotAt(Bridge.To);
			if (First == INDEX_NONE || Second == INDEX_NONE)
			{
				Say(Bridge, FString::Printf(TEXT("has its %s in no lot with a building on it"), First == INDEX_NONE ? TEXT("From") : TEXT("To")));
				continue;
			}
			if (First == Second)
			{
				Say(Bridge, TEXT("has both its ends in one lot"));
				continue;
			}
			const FDreamCityLot& A = Layout.Lots[First];
			const FDreamCityLot& B = Layout.Lots[Second];
			double Leaves = 0.0;
			double Reaches = 1.0;
			double SetbackA = 0.0;
			double SetbackB = 0.0;
			if (!Crossing(A, Bridge.From, Bridge.To, true, Leaves, SetbackA) || !Crossing(B, Bridge.From, Bridge.To, false, Reaches, SetbackB) || Reaches - Leaves <= UE_KINDA_SMALL_NUMBER)
			{
				Say(Bridge, TEXT("joins two lots that touch where it would cross between them"));
				continue;
			}
			// Its floor, which both buildings rise over.
			const double Base = FMath::Max(A.BaseZ, B.BaseZ);
			const double Top = FMath::Min(A.BaseZ + A.Values.FindRef(LotValues::Height), B.BaseZ + B.Values.FindRef(LotValues::Height));
			const double FloorZ = Base + Bridge.Floor * Bridge.FloorHeight;
			if (FloorZ + SkybridgeHeadroom + SkybridgeRoof + SkybridgeAbove > Top)
			{
				Say(Bridge, FString::Printf(TEXT("at floor %d is too high for the lower building, %.0f m tall"), Bridge.Floor, (Top - Base) / 100.0));
				continue;
			}
			const FVector2D Way = (Bridge.To - Bridge.From).GetSafeNormal();
			const FVector2D Out1 = FMath::Lerp(Bridge.From, Bridge.To, Leaves);
			const FVector2D In2 = FMath::Lerp(Bridge.From, Bridge.To, Reaches);
			FDreamCitySkybridge& Made = Out.AddDefaulted_GetRef();
			Made.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("skybridge")).Text(Bridge.Name.ToString()).Build();
			Made.FromLot = A.Id;
			Made.ToLot = B.Id;
			Made.Width = Bridge.Width;
			Made.Floor = Bridge.Floor;
			Made.Profile = Bridge.Profile;
			Made.From = FVector(Out1 - Way * (SetbackA + SkybridgeEmbed), FloorZ);
			Made.To = FVector(In2 + Way * (SetbackB + SkybridgeEmbed), FloorZ);
			// The street it crosses: the road on the ground whose middle the line between the buildings crosses nearest the middle.
			double Nearest = TNumericLimits<double>::Max();
			const FVector2D Middle = (Out1 + In2) * 0.5;
			for (const FDreamCitySubEdge& Sub : Network.SubEdges)
			{
				if (Sub.Layer != 0)
				{
					continue;
				}
				for (int32 Index = 0; Index + 1 < Sub.Points.Num(); ++Index)
				{
					FVector Hit;
					if (FMath::SegmentIntersection2D(FVector(Out1, 0.0), FVector(In2, 0.0), FVector(FVector2D(Sub.Points[Index]), 0.0), FVector(FVector2D(Sub.Points[Index + 1]), 0.0), Hit)
						&& FVector2D::Distance(FVector2D(Hit), Middle) < Nearest)
					{
						Nearest = FVector2D::Distance(FVector2D(Hit), Middle);
						Made.Road = Sub.Id;
					}
				}
			}
		}
		return Out;
	}

	void WalkSkybridges(FDreamCityTraffic& Traffic, const TConstArrayView<FDreamCitySkybridge> Bridges)
	{
		for (const FDreamCitySkybridge& Bridge : Bridges)
		{
			if (FVector2D::Distance(FVector2D(Bridge.From), FVector2D(Bridge.To)) <= 1.0)
			{
				continue;
			}
			FDreamCityWalkway& Walk = Traffic.Walkways.AddDefaulted_GetRef();
			Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Bridge.Id).Text(TEXT("walk")).Build();
			Walk.Kind = EDreamCityWalkwayKind::Bridge;
			Walk.SubEdge = Bridge.Road;
			Walk.Start = Traffic.WalkNodes.Add(Bridge.From);
			Walk.End = Traffic.WalkNodes.Add(Bridge.To);
			Walk.Width = static_cast<float>(Bridge.Width);
			Walk.Points = { Bridge.From, Bridge.To };
		}
	}

	void SkybridgeDoors(const TConstArrayView<FDreamCitySkybridge> Bridges, TArray<FDreamCityPoint>& Out)
	{
		for (const FDreamCitySkybridge& Bridge : Bridges)
		{
			const FVector Way = FVector(FVector2D(Bridge.To - Bridge.From).GetSafeNormal(), 0.0);
			if (Way.IsNearlyZero())
			{
				continue;
			}
			for (int32 End = 0; End < 2; ++End)
			{
				FDreamCityPoint& Door = Out.AddDefaulted_GetRef();
				Door.Id = Grammar::InstanceId(Grammar::ScopeId(Bridge.Id, FString::Printf(TEXT("door[%d]"), End)));
				Door.Tags = { PointTags::Door };
				Door.Location = End == 0 ? Bridge.From : Bridge.To;
				Door.Forward = End == 0 ? -Way : Way;
				Door.Lot = End == 0 ? Bridge.FromLot : Bridge.ToLot;
				Door.bMade = true;
			}
		}
	}
}
