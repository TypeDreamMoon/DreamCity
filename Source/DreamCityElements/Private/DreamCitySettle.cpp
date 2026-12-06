// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySettle.h"

#include "Algo/Sort.h"
#include "Algo/Unique.h"
#include "Async/ParallelFor.h"
#include "DreamCityCeilings.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityConnections.h"
#include "DreamCityGeometry.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadSurface.h"

namespace DreamCitySettlePrivate
{
	using namespace DreamCity;

	/** How wide each square of the grids pieces and zones are found by is, cm. */
	constexpr double Square = 1000.0;

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

	/** Indices by the squares of a grid their boxes cover. */
	struct FGrid
	{
		TMap<FIntPoint, TArray<int32>> Squares;

		void Add(const FBox2D& Box, const int32 Index)
		{
			if (!Box.bIsValid)
			{
				return;
			}
			const FIntPoint From = SquareOf(Box.Min);
			const FIntPoint To = SquareOf(Box.Max);
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				for (int32 X = From.X; X <= To.X; ++X)
				{
					Squares.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}

		/** Every index whose box may meet Box, once each, the least first. */
		void Find(const FBox2D& Box, TArray<int32>& Out) const
		{
			Out.Reset();
			if (!Box.bIsValid)
			{
				return;
			}
			const FIntPoint From = SquareOf(Box.Min);
			const FIntPoint To = SquareOf(Box.Max);
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				for (int32 X = From.X; X <= To.X; ++X)
				{
					if (const TArray<int32>* Here = Squares.Find(FIntPoint(X, Y)))
					{
						Out.Append(*Here);
					}
				}
			}
			Out.Sort();
			Out.SetNum(Algo::Unique(Out));
		}
	};

	/** A shape in plan: a point, or a ring of three corners or more. */
	struct FShape
	{
		TArray<FVector2D, TInlineAllocator<4>> Points;
		FBox2D Box = FBox2D(ForceInit);

		static FShape Of(const TConstArrayView<FVector2D> Corners)
		{
			FShape Shape;
			Shape.Points.Append(Corners.GetData(), Corners.Num());
			for (const FVector2D& Corner : Corners)
			{
				Shape.Box += Corner;
			}
			return Shape;
		}

		bool IsPoint() const
		{
			return Points.Num() < 3;
		}

		double Area() const
		{
			return IsPoint() ? 0.0 : FMath::Abs(DreamCityGeometry::SignedArea(TConstArrayView<FVector2D>(Points.GetData(), Points.Num())));
		}

		TConstArrayView<FVector2D> View() const
		{
			return TConstArrayView<FVector2D>(Points.GetData(), Points.Num());
		}
	};

	/** A rectangle Half either way of Middle, its first axis along X. */
	FShape Rectangle(const FVector2D& Middle, const FVector2D& Half, const FVector2D& X)
	{
		const FVector2D Along = X.IsNearlyZero() ? FVector2D(1.0, 0.0) : X.GetSafeNormal();
		const FVector2D Side(-Along.Y, Along.X);
		const FVector2D A = Along * Half.X;
		const FVector2D B = Side * Half.Y;
		const FVector2D Corners[] = { Middle - A - B, Middle + A - B, Middle + A + B, Middle - A + B };
		return FShape::Of(Corners);
	}

	/** Whether the insides of two shapes meet: a point in a ring, or two rings overlapping. */
	bool Meet(const FShape& A, const FShape& B)
	{
		if (!A.Box.Intersect(B.Box) || (A.IsPoint() && B.IsPoint()))
		{
			return false;
		}
		if (A.IsPoint())
		{
			return DreamCityGeometry::PointInRing(A.Points[0], B.View());
		}
		if (B.IsPoint())
		{
			return DreamCityGeometry::PointInRing(B.Points[0], A.View());
		}
		return DreamCityGeometry::Overlaps(A.View(), B.View());
	}

	/**
	 * A shape as what it may only touch judges it -- the ground a zone keeps clear, a walk: each edge of a ring drawn in by
	 * DreamCity::SettleTouch, so that what reaches no farther into either takes none of it, however its edge lies along theirs.
	 * A ring too small to draw in is a point at its middle; a point is as it is.
	 */
	FShape Judged(const FShape& Shape)
	{
		if (Shape.IsPoint())
		{
			return Shape;
		}
		const int32 Count = Shape.Points.Num();
		const double Turn = DreamCityGeometry::SignedArea(Shape.View()) >= 0.0 ? 1.0 : -1.0;
		TArray<FVector2D, TInlineAllocator<4>> Inner;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Where the two edges at this corner meet, each moved in along its own normal: inside is on the left of each edge
			// of a counter-clockwise ring.
			const FVector2D& Before = Shape.Points[(Index + Count - 1) % Count];
			const FVector2D& Corner = Shape.Points[Index];
			const FVector2D& After = Shape.Points[(Index + 1) % Count];
			const FVector2D In = (Corner - Before).GetSafeNormal();
			const FVector2D Out = (After - Corner).GetSafeNormal();
			const FVector2D OnIn = Corner + FVector2D(-In.Y, In.X) * (Turn * DreamCity::SettleTouch);
			const FVector2D OnOut = Corner + FVector2D(-Out.Y, Out.X) * (Turn * DreamCity::SettleTouch);
			const double Cross = FVector2D::CrossProduct(In, Out);
			Inner.Add(FMath::Abs(Cross) < UE_SMALL_NUMBER ? (OnIn + OnOut) * 0.5 : OnIn + In * (FVector2D::CrossProduct(OnOut - OnIn, Out) / Cross));
		}
		if (Turn * DreamCityGeometry::SignedArea(TConstArrayView<FVector2D>(Inner.GetData(), Inner.Num())) <= 0.0)
		{
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector2D& Point : Shape.Points)
			{
				Middle += Point / Count;
			}
			const FVector2D Single[] = { Middle };
			return FShape::Of(Single);
		}
		return FShape::Of(TConstArrayView<FVector2D>(Inner.GetData(), Inner.Num()));
	}

	/** Whether a shape stands on the ground a ring keeps clear, as it is judged (Judged). */
	bool StandsIn(const TConstArrayView<FVector2D> Ring, const FBox2D& RingBox, const FShape& Shape)
	{
		const FShape Inner = Judged(Shape);
		return RingBox.Intersect(Inner.Box) && DreamCityGeometry::Overlaps(Ring, Inner.View());
	}

	/** Where segment AB runs through a convex ring, as fractions along it; false where it misses. */
	bool Clip(const FVector2D& A, const FVector2D& B, const FShape& Shape, double& OutIn, double& OutOut)
	{
		if (Shape.IsPoint())
		{
			return false;
		}
		const FVector2D Way = B - A;
		const double Turn = DreamCityGeometry::SignedArea(Shape.View()) >= 0.0 ? 1.0 : -1.0;
		double In = 0.0;
		double Out = 1.0;
		for (int32 Index = 0; Index < Shape.Points.Num(); ++Index)
		{
			const FVector2D& P = Shape.Points[Index];
			const FVector2D& Q = Shape.Points[(Index + 1) % Shape.Points.Num()];
			// Inside is on the left of each edge of a counter-clockwise ring.
			const FVector2D Edge = Q - P;
			const double Here = Turn * FVector2D::CrossProduct(Edge, A - P);
			const double Along = Turn * FVector2D::CrossProduct(Edge, Way);
			if (FMath::Abs(Along) < UE_SMALL_NUMBER)
			{
				if (Here < 0.0)
				{
					return false;
				}
				continue;
			}
			const double T = -Here / Along;
			if (Along > 0.0)
			{
				In = FMath::Max(In, T);
			}
			else
			{
				Out = FMath::Min(Out, T);
			}
			if (In >= Out)
			{
				return false;
			}
		}
		OutIn = In;
		OutOut = Out;
		return true;
	}

	/** Where a shape takes a walk's cross-section from A to B, as fractions along it, as it is judged (Judged); false where it
	 *  takes none of it -- misses it, or reaches no farther than DreamCity::SettleTouch into it, across it or along it. */
	bool Takes(const FVector2D& A, const FVector2D& B, const FShape& Shape, double& OutIn, double& OutOut)
	{
		return Clip(A, B, Judged(Shape), OutIn, OutOut) && (OutOut - OutIn) * FVector2D::Distance(A, B) > DreamCity::SettleTouch;
	}

	/** How far apart two shapes are, edge to edge; 0 where they meet. */
	double Apart(const FShape& A, const FShape& B)
	{
		if (Meet(A, B))
		{
			return 0.0;
		}
		double Best = TNumericLimits<double>::Max();
		const auto Edges = [&Best](const FShape& From, const FShape& To)
		{
			for (const FVector2D& Point : From.Points)
			{
				if (To.IsPoint())
				{
					Best = FMath::Min(Best, FVector2D::Distance(Point, To.Points[0]));
					continue;
				}
				for (int32 Index = 0; Index < To.Points.Num(); ++Index)
				{
					double T = 0.0;
					Best = FMath::Min(Best, DreamCityGeometry::DistanceToSegment(Point, To.Points[Index], To.Points[(Index + 1) % To.Points.Num()], T));
				}
			}
		};
		Edges(A, B);
		Edges(B, A);
		return Best;
	}

	/** The height of a line where it passes nearest Point in plan. */
	double HeightNear(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double Height = Line.IsEmpty() ? 0.0 : Line[0].Z;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			double T = 0.0;
			const double Distance = DreamCityGeometry::DistanceToSegment(Point, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T);
			if (Distance < Best)
			{
				Best = Distance;
				Height = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
			}
		}
		return Height;
	}

	/** Whether a scope's selector, what its name says between its brackets, is a split's cell's -- its index in the split --
	 *  or a side of a door occupy holds the ground by -- the door's way out and which side of it, "<way>.<0 or 1>". */
	bool IsCell(const FStringView Selector)
	{
		int32 Dot = INDEX_NONE;
		FDreamCityId Way;
		const FStringView Index = Selector.FindLastChar(TEXT('.'), Dot) && FDreamCityId::Parse(Selector.Left(Dot), Way) ? Selector.RightChop(Dot + 1) : Selector;
		bool bIndex = !Index.IsEmpty();
		for (const TCHAR Char : Index)
		{
			bIndex &= FChar::IsDigit(Char);
		}
		return bIndex;
	}

	/** Of a terminal at Path, the cell it stands in: the nearest of its scope and the scope's ancestors that is a split's cell
	 *  or a side of a door (IsCell), or its scope where none is. */
	FStringView GroupOf(const FStringView Path)
	{
		int32 Slash = INDEX_NONE;
		if (!Path.FindLastChar(TEXT('/'), Slash))
		{
			return Path;
		}
		const FStringView Scope = Path.Left(Slash);
		FStringView Here = Scope;
		while (!Here.IsEmpty())
		{
			int32 Start = INDEX_NONE;
			if (!Here.FindLastChar(TEXT('/'), Start))
			{
				Start = INDEX_NONE;
			}
			const FStringView Name = Here.RightChop(Start + 1);
			int32 Open = INDEX_NONE;
			if (Name.EndsWith(TEXT(']')) && Name.FindLastChar(TEXT('['), Open) && IsCell(Name.Mid(Open + 1, Name.Len() - Open - 2)))
			{
				return Here;
			}
			if (Start == INDEX_NONE)
			{
				break;
			}
			Here = Here.Left(Start);
		}
		return Scope;
	}

	/** The ring of a street piece between X0 and X1 across it and Y0 and Y1 along it: along X0, then back along X1. */
	TArray<FVector2D> Band(const FDreamCityStreetPiece& Piece, const double X0, const double X1, const double Y0, const double Y1)
	{
		TArray<double> Stations = { Y0 };
		for (const double Station : Piece.Stations)
		{
			if (Station > Y0 && Station < Y1)
			{
				Stations.Add(Station);
			}
		}
		Stations.Add(Y1);
		TArray<FVector2D> Ring;
		for (const double Y : Stations)
		{
			Ring.Add(FVector2D(Piece.Bend(FTransform(FVector(X0, Y, 0.0))).GetLocation()));
		}
		for (int32 Index = Stations.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Piece.Bend(FTransform(FVector(X1, Stations[Index], 0.0))).GetLocation()));
		}
		return Ring;
	}

	/** One piece of ground a zone keeps clear. */
	struct FZone
	{
		/** Its rule's index in the table's zones; INDEX_NONE for the built-in table's. */
		int32 Rule = INDEX_NONE;
		/** A Territory zone's: the occupant whose ground it is, whose pieces it lets stand. */
		int32 Territory = INDEX_NONE;
		EDreamCitySettleZone Kind = EDreamCitySettleZone::Door;
		TArray<FVector2D> Ring;
		FBox2D Box = FBox2D(ForceInit);
	};

	/** The ground a zone keeps clear, ring by ring. */
	TArray<TArray<FVector2D>> ZoneRings(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityDressedStreet> Streets, const EDreamCitySettleZone Kind,
		const double Margin, const double Reach, const FDreamCitySettleInputs& Inputs)
	{
		TArray<TArray<FVector2D>> Rings;
		const FDreamCityNetwork& Network = Layout.Network;
		switch (Kind)
		{
		case EDreamCitySettleZone::Door:
		{
			// The ways people walk the dressing marks (walk()), by each cross-section of each.
			TArray<TPair<FVector2D, FVector2D>> Sections;
			FGrid Walked;
			for (const FDreamCityDressedStreet& Street : Streets)
			{
				for (const FDreamCityGrammarWalk& Walk : Street.Output.Walks)
				{
					for (int32 Index = 0; Index < Walk.From.Num() && Index < Walk.To.Num(); ++Index)
					{
						const TPair<FVector2D, FVector2D> Section(FVector2D(Walk.From[Index]), FVector2D(Walk.To[Index]));
						FBox2D Box(ForceInit);
						Box += Section.Key;
						Box += Section.Value;
						Walked.Add(Box, Sections.Add(Section));
					}
				}
			}
			// From where each path crosses the street line, across the sidewalk the way it runs: as far as the far side of the
			// way people walk there -- the frontage and the walk, not what stands by the kerb -- or to the kerb where none is.
			TArray<int32> Near;
			for (const FDreamCityConnection& Connection : Layout.Connections)
			{
				if (!Connection.bConnected || Connection.Kind != EDreamCityConnectionKind::Foot)
				{
					continue;
				}
				const FVector Kerb = Connections::Kerb(Layout, Connection);
				const FVector2D From(Connection.StreetLine);
				const double Across = FVector2D::Distance(From, FVector2D(Kerb));
				if (Across <= 1.0)
				{
					continue;
				}
				const FVector2D Way = (FVector2D(Kerb) - From) / Across;
				double FarSide = -1.0;
				Walked.Find(FBox2D(From, From).ExpandBy(Across + 100.0), Near);
				for (const int32 Index : Near)
				{
					// A cross-section the way runs along, within a metre of it to either side, ahead of the street line.
					const FVector2D& A = Sections[Index].Key;
					const FVector2D& B = Sections[Index].Value;
					const FVector2D Along = (B - A).GetSafeNormal();
					if (Along.IsNearlyZero() || FMath::Abs(FVector2D::DotProduct(Along, Way)) < 0.9 || FMath::Abs(FVector2D::CrossProduct(Way, A - From)) > 100.0)
					{
						continue;
					}
					const double NearEnd = FMath::Min(FVector2D::DotProduct(A - From, Way), FVector2D::DotProduct(B - From, Way));
					const double FarEnd = FMath::Max(FVector2D::DotProduct(A - From, Way), FVector2D::DotProduct(B - From, Way));
					if (NearEnd >= -50.0 && NearEnd < Across)
					{
						FarSide = FMath::Max(FarSide, FarEnd);
					}
				}
				const double Depth = FarSide > 0.0 ? FMath::Min(FarSide, Across) : Across;
				const FVector2D To = From + Way * Depth;
				Rings.Add(Connections::Strip(Connection.StreetLine, FVector(To, Connection.StreetLine.Z), Connection.Width + Margin * 2.0, 0.0));
			}
			break;
		}
		case EDreamCitySettleZone::Drive:
			for (const FDreamCityConnection& Connection : Layout.Connections)
			{
				if (Connection.bConnected && Connection.Kind == EDreamCityConnectionKind::Vehicle)
				{
					Rings.Add(Connections::Strip(Connection.StreetLine, Connection.To, Connection.Width + Margin * 2.0, 0.0));
				}
			}
			break;
		case EDreamCitySettleZone::Crossing:
			for (int32 SubEdge = 0; SubEdge < Layout.Streets.Roads.Num() && SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
				const TArray<FVector>& Line = Network.SubEdges[SubEdge].Points;
				double Walk = 0.0;
				for (const FDreamCityRoadStrip* Sidewalk : { &Road.LeftSidewalk, &Road.RightSidewalk })
				{
					if (!Sidewalk->IsEmpty() && !Sidewalk->Right.IsEmpty())
					{
						Walk = FMath::Max(Walk, FVector::Dist2D(Sidewalk->Left[0], Sidewalk->Right[0]));
					}
				}
				TArray<const FDreamCityRoadStrip*> Crossings = { &Road.StartCrossing, &Road.EndCrossing };
				for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
				{
					Crossings.Add(&Mid);
				}
				for (const FDreamCityRoadStrip* Crossing : Crossings)
				{
					if (Crossing->Left.Num() < 2 || Crossing->Right.Num() < 2 || Line.Num() < 2)
					{
						continue;
					}
					// The crossing in the road's frame where it lies: along the road its width and Margin more either way, across it
					// kerb to kerb and on across both sidewalks.
					FBox2D Plan(ForceInit);
					FVector2D Middle = FVector2D::ZeroVector;
					for (const TArray<FVector>* Edge : { &Crossing->Left, &Crossing->Right })
					{
						for (const FVector& Point : *Edge)
						{
							Middle += FVector2D(Point);
						}
					}
					Middle /= static_cast<double>(Crossing->Left.Num() + Crossing->Right.Num());
					const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Middle, Line, false);
					const int32 Piece = Hit.Segment != INDEX_NONE ? FMath::Clamp(Hit.Segment, 0, Line.Num() - 2) : 0;
					const FVector2D Along = FVector2D(Line[Piece + 1] - Line[Piece]).GetSafeNormal();
					const FVector2D Across(-Along.Y, Along.X);
					for (const TArray<FVector>* Edge : { &Crossing->Left, &Crossing->Right })
					{
						for (const FVector& Point : *Edge)
						{
							const FVector2D Off = FVector2D(Point) - Middle;
							Plan += FVector2D(FVector2D::DotProduct(Off, Along), FVector2D::DotProduct(Off, Across));
						}
					}
					const FVector2D Low(Plan.Min.X - Margin, Plan.Min.Y - Walk);
					const FVector2D High(Plan.Max.X + Margin, Plan.Max.Y + Walk);
					const auto At = [&](const double U, const double V) { return Middle + Along * U + Across * V; };
					Rings.Add({ At(Low.X, Low.Y), At(High.X, Low.Y), At(High.X, High.Y), At(Low.X, High.Y) });
				}
			}
			break;
		case EDreamCitySettleZone::Corner:
		case EDreamCitySettleZone::Sight:
		{
			const TArray<FDreamCityCornerPiece> Corners = DreamCity::CornerPieces(Layout, Inputs.Classes, DreamCity::JunctionRulesOf(Layout, Inputs.Classes));
			for (const FDreamCityCornerPiece& Corner : Corners)
			{
				const FDreamCityStreetPiece& Piece = Corner.Piece;
				if (Piece.Points.Num() < 2 || Piece.Stations.Num() != Piece.Points.Num())
				{
					continue;
				}
				const double Length = Piece.Stations.Last();
				if (Kind == EDreamCitySettleZone::Corner)
				{
					Rings.Add(Band(Piece, 0.0, Piece.Right, -Reach, Length + Reach));
					continue;
				}
				// From where the two street lines meet to the kerb Reach back along each road.
				const auto On = [&Piece](const double X, const double Y) { return FVector2D(Piece.Bend(FTransform(FVector(X, Y, 0.0))).GetLocation()); };
				const FVector2D First = On(0.0, 0.0);
				const FVector2D Last = On(0.0, Length);
				const FVector2D In = FVector2D(Piece.Points[1] - Piece.Points[0]).GetSafeNormal();
				const FVector2D Out = FVector2D(Piece.Points.Last() - Piece.Points.Last(1)).GetSafeNormal();
				FVector2D Meet = On(0.0, Length * 0.5);
				const double Denominator = FVector2D::CrossProduct(In, Out);
				if (FMath::Abs(Denominator) > 1e-3)
				{
					const double T = FVector2D::CrossProduct(Last - First, Out) / Denominator;
					const FVector2D Where = First + In * T;
					if (FVector2D::Distance(Where, First) < (Length + Reach + Piece.Right) * 2.0)
					{
						Meet = Where;
					}
				}
				Rings.Add({ Meet, On(Piece.Right, -Reach), On(Piece.Right, Length + Reach) });
			}
			break;
		}
		case EDreamCitySettleZone::Stop:
			for (const FDreamCityDressedStreet& Street : Streets)
			{
				FDreamCityStreetPiece Piece;
				if (!Street.IsStop() || !DreamCity::StopPiece(Layout, Street.Line, Street.Stop, Inputs.bKeepRight, Piece))
				{
					continue;
				}
				Rings.Add(Margin > 0.0 && Piece.Stations.Num() >= 2 ? Band(Piece, 0.0, Piece.Right, -Margin, Piece.Stations.Last() + Margin) : DreamCity::StopGround(Piece));
			}
			break;
		case EDreamCitySettleZone::Painted:
			// Read where a piece stands, from the city's fields.
			break;
		case EDreamCitySettleZone::Territory:
			// Each occupant's ground, as it is settled (BuildTerritories).
			break;
		}
		Rings.RemoveAll([](const TArray<FVector2D>& Ring) { return Ring.Num() < 3; });
		return Rings;
	}

	/** One of what stands together. */
	struct FMember
	{
		bool bPoint = false;
		int32 Index = INDEX_NONE;
		const FDreamCityKitSlot* Slot = nullptr;
		const FDreamCityGrammarSettle* Said = nullptr;
		TArray<FName> Tags;
		EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;
		bool bDeformed = false;
		/** Where it stood before it was bent on, for a street's; 0 for ground's. */
		double Along = 0.0;
		double Across = 0.0;
	};

	/** Where a piece's members stand: as laid, or as tried. */
	struct FPlace
	{
		TArray<FTransform> Transforms;
		/** For each member, which of Ground it takes; INDEX_NONE for none. */
		TArray<int32> GroundOf;
		/** What takes ground, kept apart from other pieces: under a table. */
		TArray<FShape> Ground;
		/** What the zones judge: what takes ground under a table; under the built-in one, each box's base and each point. */
		TArray<FShape> Zone;
		/** What is judged against what is over the street: each box's base or each point, from its bottom to its top. */
		TArray<FShape> Reach;
		TArray<double> ReachBottom;
		TArray<double> ReachTop;
		double Bottom = 0.0;
		double Top = 0.0;
		FBox2D Box = FBox2D(ForceInit);
	};

	struct FPiece
	{
		int32 Entry = INDEX_NONE;
		/** The split its cell is of: its siblings', laid as written, it is not kept apart from. */
		FString Parent;
		TArray<FMember> Members;
		FDreamCityId Id;
		TArray<FName> Tags;
		/** Its tags' classes, by index in the table's. */
		TArray<int32> Classes;
		EDreamCitySettleStage Stage = EDreamCitySettleStage::Filler;
		double Area = 0.0;
		double Slide = 0.0;
		/** The row it slides along: in the world, and for a street's in its section, before it was bent. */
		FVector Row = FVector::ZeroVector;
		FVector2D StraightRow = FVector2D::ZeroVector;
		TArray<FName> Limits;
		/** The classes whose one piece on the ground of its members that take it -- Takers -- it takes the place of where it
		 *  was laid, where it finds no room within its slide. */
		TArray<FName> Takes;
		TArray<int32> Takers;
		/** Of its stage, the higher placed the earlier: its members' highest. */
		double Rank = 0.0;
		/** The occupant whose ground it was laid on, by its index in Territories; INDEX_NONE for none. */
		int32 Territory = INDEX_NONE;
		FPlace Laid;
		FVector At = FVector::ZeroVector;
		FName Class;
		int32 Layer = 0;
		/** Of its limits: where it stands. */
		FDreamCityId Block;
		FDreamCityId District;
		FDreamCityId Road;
		FDreamCityId Street;
		/** Of its caps: the stretch it stands on, its side, and how far along it. */
		int64 Stretch = TNumericLimits<int64>::Min();
		double Station = 0.0;
	};

	/** How a piece came out. */
	struct FOutcome
	{
		bool bKept = false;
		bool bMoved = false;
		FPlace Place;
		FVector2D StraightBy = FVector2D::ZeroVector;
		FVector By = FVector::ZeroVector;
	};

	/** A piece's member on a street moved by By across and along the section, turned with the road where it comes to. */
	FTransform MoveOnPiece(const FDreamCityStreetPiece& Piece, const FTransform& World, const double Across, const double Along, const FVector2D& By)
	{
		const FTransform Base = Piece.Bend(FTransform(FVector(Across, Along, 0.0)));
		const FQuat Turn = Base.GetRotation().Inverse() * World.GetRotation();
		const double Up = World.GetLocation().Z - Base.GetLocation().Z;
		return Piece.Bend(FTransform(Turn, FVector(Across + By.X, Along + By.Y, Up), World.GetScale3D()));
	}

	class FSettler
	{
	public:
		FSettler(TArray<FDreamCityDressedStreet>& InStreets, const FDreamCityLayout& InLayout, const FDreamCitySettleInputs& InInputs,
			const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> InSlotOf)
			: Streets(InStreets)
			, Layout(InLayout)
			, Inputs(InInputs)
			, Rules(InInputs.Rules)
			, SlotOf(InSlotOf)
		{
		}

		FDreamCitySettleReport Run()
		{
			const double Started = FPlatformTime::Seconds();
			FDreamCitySettleReport Report;
			Report.Table = Inputs.Table;
			Prepare();
			BuildZones();
			BuildPieces();
			BuildTerritories(Report);
			Report.Pieces = Pieces.Num();

			// The whole city's order: the earliest stage first, of one stage the larger first, of one size by identity.
			TArray<int32> Order;
			Order.Reserve(Pieces.Num());
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				Order.Add(Index);
			}
			Algo::Sort(Order, [this](const int32 A, const int32 B)
			{
				const FPiece& PA = Pieces[A];
				const FPiece& PB = Pieces[B];
				if (PA.Stage != PB.Stage)
				{
					return PA.Stage < PB.Stage;
				}
				if (PA.Rank != PB.Rank)
				{
					return PA.Rank > PB.Rank;
				}
				if (PA.Area != PB.Area)
				{
					return PA.Area > PB.Area;
				}
				if (PA.Id != PB.Id)
				{
					return PA.Id < PB.Id;
				}
				return A < B;
			});

			Outcomes.SetNum(Pieces.Num());
			for (const int32 Index : Order)
			{
				Place(Index, Report);
			}
			CheckWalks();
			Apply();
			Report.Seconds = FPlatformTime::Seconds() - Started;
			return Report;
		}

	private:
		TArray<FDreamCityDressedStreet>& Streets;
		const FDreamCityLayout& Layout;
		const FDreamCitySettleInputs& Inputs;
		const FDreamCitySettleRules* Rules;
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf;

		TArray<FZone> Zones;
		FGrid ZoneGrid;

		/** An occupant's ground (occupy): the entry and its index there, who holds it, and what is left of it, holed or not. */
		struct FTerritory
		{
			int32 Entry = INDEX_NONE;
			int32 Local = INDEX_NONE;
			FDreamCityId Owner;
			EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;
			double Area = 0.0;
			TArray<TArray<FVector2D>> Ground;
			FBox2D Box = FBox2D(ForceInit);
		};
		TArray<FTerritory> Territories;
		TArray<FPiece> Pieces;
		TArray<FOutcome> Outcomes;
		/** The pieces placed, by their ground. */
		FGrid Placed;
		/** Between each two classes of the table, how far apart they keep; and the most of any two. */
		TArray<double> Clear;
		double MostClear = 0.0;
		/** The limits' counts, by limit and where. */
		TMap<TPair<FName, FDreamCityId>, int32> Counts;
		/** The caps' pieces placed, by cap and stretch: how far along it each stands. */
		TMap<TPair<int32, int64>, TArray<double>> Capped;
		/** The lots, by their boxes, for where a piece stands. */
		FGrid LotGrid;
		TArray<FBox2D> LotBoxes;

		// ---------------------------------------------------------------- the table

		void Prepare()
		{
			if (!Rules)
			{
				return;
			}
			const int32 Count = Rules->Classes.Num();
			Clear.Init(0.0, Count * Count);
			for (int32 A = 0; A < Count; ++A)
			{
				for (int32 B = 0; B < Count; ++B)
				{
					const FDreamCitySettleClass& CA = Rules->Classes[A];
					const FDreamCitySettleClass& CB = Rules->Classes[B];
					// A pair either side gives keeps the farther; else each class's own, the farther.
					double Keep = -1.0;
					for (const FDreamCitySettleKeep& Each : CA.Keep)
					{
						Keep = Each.Of == CB.Tag ? FMath::Max(Keep, Each.Clear) : Keep;
					}
					for (const FDreamCitySettleKeep& Each : CB.Keep)
					{
						Keep = Each.Of == CA.Tag ? FMath::Max(Keep, Each.Clear) : Keep;
					}
					const double Own = FMath::Max(CA.Clear >= 0.0 ? CA.Clear : Rules->Default, CB.Clear >= 0.0 ? CB.Clear : Rules->Default);
					Clear[A * Count + B] = Keep >= 0.0 ? Keep : Own;
					MostClear = FMath::Max(MostClear, Clear[A * Count + B]);
				}
			}
			for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
			{
				FBox2D Box(Layout.Lots[Index].Polygon);
				LotBoxes.Add(Box);
				LotGrid.Add(Box.ExpandBy(SettleLotReach), Index);
			}
		}

		double ClearOf(const FPiece& A, const FPiece& B) const
		{
			const int32 Count = Rules ? Rules->Classes.Num() : 0;
			double Most = 0.0;
			for (const int32 CA : A.Classes)
			{
				for (const int32 CB : B.Classes)
				{
					Most = FMath::Max(Most, Clear[CA * Count + CB]);
				}
			}
			return Most;
		}

		/** The stage a member's tags give it: the earliest of their classes'; under the built-in table a decal's. */
		EDreamCitySettleStage StageOfTags(const TConstArrayView<FName> Tags) const
		{
			EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;
			for (const FName Tag : Tags)
			{
				if (!Rules)
				{
					Stage = Tag == DecalTag ? EDreamCitySettleStage::Decal : Stage;
					continue;
				}
				const FDreamCitySettleClass* Class = Rules->FindClass(Tag);
				if (Class && Class->Stage != EDreamCitySettleStage::Unset && (Stage == EDreamCitySettleStage::Unset || Class->Stage < Stage))
				{
					Stage = Class->Stage;
				}
			}
			return Stage;
		}

		// ---------------------------------------------------------------- the zones

		void BuildZones()
		{
			const auto Add = [this](const int32 Rule, const EDreamCitySettleZone Kind, const double Margin, const double Reach)
			{
				for (TArray<FVector2D>& Ring : ZoneRings(Layout, Streets, Kind, Margin, Reach, Inputs))
				{
					FZone& Zone = Zones.AddDefaulted_GetRef();
					Zone.Rule = Rule;
					Zone.Kind = Kind;
					Zone.Box = FBox2D(Ring);
					Zone.Ring = MoveTemp(Ring);
					ZoneGrid.Add(Zone.Box, Zones.Num() - 1);
				}
			};
			if (!Rules)
			{
				// As the streets' dressing always kept clear: the driveways, then the stops.
				Add(INDEX_NONE, EDreamCitySettleZone::Drive, 0.0, 0.0);
				Add(INDEX_NONE, EDreamCitySettleZone::Stop, 0.0, 0.0);
				return;
			}
			for (int32 Rule = 0; Rule < Rules->Zones.Num(); ++Rule)
			{
				const FDreamCitySettleZoneRule& Zone = Rules->Zones[Rule];
				Add(Rule, Zone.Zone, Zone.Margin, Zone.Reach);
			}
		}

		// ---------------------------------------------------------------- the occupants' ground

		/**
		 * What each occupant holds (occupy), settled before any piece is placed: its ground less every walk and every way
		 * out a Door or a Drive zone keeps clear, and less the ground held before it -- the occupants in the order their
		 * pieces are, the earliest stage first, the larger first, by identity -- what is narrower than a sliver left out. Its
		 * pieces say whose they are; under a table with a Territory zone, the ground is kept clear for them.
		 */
		void BuildTerritories(FDreamCitySettleReport& Report)
		{
			using namespace DreamCityGeometry;
			TArray<int32> First;
			First.Init(INDEX_NONE, Streets.Num());
			for (int32 Entry = 0; Entry < Streets.Num(); ++Entry)
			{
				First[Entry] = Territories.Num();
				const TArray<FDreamCityGrammarTerritory>& Held = Streets[Entry].Output.Territories;
				for (int32 Local = 0; Local < Held.Num(); ++Local)
				{
					FTerritory& Territory = Territories.AddDefaulted_GetRef();
					Territory.Entry = Entry;
					Territory.Local = Local;
					Territory.Owner = Held[Local].Owner;
					TArray<FVector2D> Ring;
					for (const FVector& Point : Held[Local].Ring)
					{
						Ring.Add(FVector2D(Point));
					}
					if (Ring.Num() >= 3)
					{
						Territory.Ground.Add(MoveTemp(Ring));
					}
				}
			}
			if (Territories.IsEmpty())
			{
				return;
			}
			// Whose each piece is, and each occupant's stage, its pieces' earliest.
			for (FPiece& Piece : Pieces)
			{
				for (const FMember& Member : Piece.Members)
				{
					if (Member.Said && Member.Said->Territory != INDEX_NONE && Streets[Piece.Entry].Output.Territories.IsValidIndex(Member.Said->Territory))
					{
						Piece.Territory = First[Piece.Entry] + Member.Said->Territory;
						break;
					}
				}
				if (Piece.Territory != INDEX_NONE)
				{
					EDreamCitySettleStage& Stage = Territories[Piece.Territory].Stage;
					Stage = Stage == EDreamCitySettleStage::Unset || Piece.Stage < Stage ? Piece.Stage : Stage;
				}
			}
			// What no occupant holds: the walks, and the ways out a Door or a Drive zone keeps clear.
			TArray<FPolygon> Kept;
			FGrid KeptGrid;
			const auto Keep = [&Kept, &KeptGrid](const TArray<FVector2D>& Ring)
			{
				if (Ring.Num() >= 3)
				{
					KeptGrid.Add(FBox2D(Ring), Kept.Num());
					Kept.Add(RingPolygon(Ring));
				}
			};
			for (const FDreamCityDressedStreet& Street : Streets)
			{
				for (const FDreamCityGrammarWalk& Walk : Street.Output.Walks)
				{
					TArray<FVector2D> Ring;
					for (const FVector& Point : Walk.From)
					{
						Ring.Add(FVector2D(Point));
					}
					for (int32 Index = Walk.To.Num() - 1; Index >= 0; --Index)
					{
						Ring.Add(FVector2D(Walk.To[Index]));
					}
					Keep(Ring);
				}
			}
			for (const FZone& Zone : Zones)
			{
				if (Zone.Kind == EDreamCitySettleZone::Door || Zone.Kind == EDreamCitySettleZone::Drive)
				{
					Keep(Zone.Ring);
				}
			}
			for (FTerritory& Territory : Territories)
			{
				Territory.Ground = Cut(Territory.Ground, Kept, KeptGrid);
				Territory.Area = AreaOf(Territory.Ground);
			}
			// Each less what was held before it.
			TArray<int32> Order;
			for (int32 Index = 0; Index < Territories.Num(); ++Index)
			{
				Order.Add(Index);
			}
			Algo::Sort(Order, [this](const int32 A, const int32 B)
			{
				const FTerritory& TA = Territories[A];
				const FTerritory& TB = Territories[B];
				if (TA.Stage != TB.Stage)
				{
					return TA.Stage < TB.Stage;
				}
				if (TA.Area != TB.Area)
				{
					return TA.Area > TB.Area;
				}
				if (TA.Owner != TB.Owner)
				{
					return TA.Owner < TB.Owner;
				}
				return A < B;
			});
			TArray<FPolygon> Held;
			FGrid HeldGrid;
			for (const int32 Index : Order)
			{
				FTerritory& Territory = Territories[Index];
				Territory.Ground = Cut(Territory.Ground, Held, HeldGrid);
				Territory.Box = FBox2D(ForceInit);
				for (const TArray<FVector2D>& Ring : Territory.Ground)
				{
					Territory.Box += FBox2D(Ring);
					HeldGrid.Add(FBox2D(Ring), Held.Num());
					Held.Add(RingPolygon(Ring));
				}
				FDreamCitySettleTerritory& Said = Report.Territories.AddDefaulted_GetRef();
				Said.Owner = Territory.Owner;
				Said.Source = Streets[Territory.Entry].Source;
				Said.Ground = Territory.Ground;
			}
			// Kept clear for each occupant's own pieces, as the table says.
			const int32 Rule = Rules ? Rules->Zones.IndexOfByPredicate([](const FDreamCitySettleZoneRule& Each) { return Each.Zone == EDreamCitySettleZone::Territory; }) : INDEX_NONE;
			for (int32 Index = 0; Rule != INDEX_NONE && Index < Territories.Num(); ++Index)
			{
				for (const TArray<FVector2D>& Ring : Territories[Index].Ground)
				{
					FZone& Zone = Zones.AddDefaulted_GetRef();
					Zone.Rule = Rule;
					Zone.Territory = Index;
					Zone.Kind = EDreamCitySettleZone::Territory;
					Zone.Box = FBox2D(Ring);
					Zone.Ring = Ring;
					ZoneGrid.Add(Zone.Box, Zones.Num() - 1);
				}
			}
		}

		/** Ground less the clips near it, as rings with no holes; a sliver -- under a tenth of a square metre -- none. */
		static TArray<TArray<FVector2D>> Cut(const TArray<TArray<FVector2D>>& Ground, const TArray<DreamCityGeometry::FPolygon>& Clips, const FGrid& ClipGrid)
		{
			using namespace DreamCityGeometry;
			FBox2D Box(ForceInit);
			TArray<FPolygon> Subjects;
			for (const TArray<FVector2D>& Ring : Ground)
			{
				Box += FBox2D(Ring);
				Subjects.Add(RingPolygon(Ring));
			}
			TArray<int32> Near;
			ClipGrid.Find(Box, Near);
			TArray<FPolygon> Nearby;
			for (const int32 Index : Near)
			{
				Nearby.Add(Clips[Index]);
			}
			const TArray<FPolygon> Left = Nearby.IsEmpty() ? Subjects : Difference(Subjects, Nearby);
			TArray<TArray<FVector2D>> Out;
			for (const FPolygon& Part : Left)
			{
				for (const FPolygon& Whole : WithoutHoles(Part))
				{
					TArray<FVector2D> Ring;
					for (const FVector2d& Point : Whole.GetOuter().GetVertices())
					{
						Ring.Add(FVector2D(Point));
					}
					if (Ring.Num() >= 3 && FMath::Abs(SignedArea(Ring)) >= LeastGround)
					{
						Out.Add(MoveTemp(Ring));
					}
				}
			}
			return Out;
		}

		static double AreaOf(const TArray<TArray<FVector2D>>& Ground)
		{
			double Area = 0.0;
			for (const TArray<FVector2D>& Ring : Ground)
			{
				Area += FMath::Abs(DreamCityGeometry::SignedArea(Ring));
			}
			return Area;
		}

		/** The least piece of ground an occupant holds, cm2: less is a sliver, and none. */
		static constexpr double LeastGround = 1000.0;

		/** Whether every corner a piece's zones judge it by, and every point, stands on its occupant's ground -- or within a
		 *  centimetre of its edge. */
		bool OnItsGround(const FPiece& Piece, const FPlace& Place) const
		{
			const FTerritory& Territory = Territories[Piece.Territory];
			const auto On = [&Territory](const FVector2D& Point)
			{
				for (const TArray<FVector2D>& Ring : Territory.Ground)
				{
					if (DreamCityGeometry::PointInRing(Point, Ring) || DreamCityGeometry::ClosestOnPolyline(Point, Ring, true).Distance <= 1.0)
					{
						return true;
					}
				}
				return false;
			};
			for (const FShape& Shape : Place.Zone)
			{
				for (const FVector2D& Point : Shape.Points)
				{
					if (!On(Point))
					{
						return false;
					}
				}
			}
			for (const FTransform& Transform : Place.Transforms)
			{
				if (!On(FVector2D(Transform.GetLocation())))
				{
					return false;
				}
			}
			return true;
		}

		// ---------------------------------------------------------------- the pieces

		void BuildPieces()
		{
			TArray<TArray<FPiece>> PerStreet;
			PerStreet.SetNum(Streets.Num());
			ParallelFor(Streets.Num(), [this, &PerStreet](const int32 Entry)
			{
				PiecesOf(Entry, PerStreet[Entry]);
			});
			for (TArray<FPiece>& Each : PerStreet)
			{
				Pieces.Append(MoveTemp(Each));
			}
		}

		void PiecesOf(const int32 Entry, TArray<FPiece>& Out) const
		{
			const FDreamCityDressedStreet& Street = Streets[Entry];
			const FDreamCityGrammarOutput& Output = Street.Output;
			TMap<FDreamCityId, const FDreamCityGrammarSettle*> Said;
			for (const FDreamCityGrammarSettle& Settle : Output.Settles)
			{
				Said.Add(Settle.Of, &Settle);
			}
			// What stands together: the members of one split's cell, each with no path alone.
			TMap<FString, int32> ByGroup;
			const auto PieceFor = [&Out, &ByGroup, Entry](const FString& Path) -> FPiece&
			{
				if (Path.IsEmpty())
				{
					FPiece& Piece = Out.AddDefaulted_GetRef();
					Piece.Entry = Entry;
					return Piece;
				}
				const FString Group(GroupOf(Path));
				if (const int32* Found = ByGroup.Find(Group))
				{
					return Out[*Found];
				}
				ByGroup.Add(Group, Out.Num());
				FPiece& Piece = Out.AddDefaulted_GetRef();
				Piece.Entry = Entry;
				int32 Slash = INDEX_NONE;
				Piece.Parent = Group.FindLastChar(TEXT('/'), Slash) ? Group.Left(Slash) : FString();
				return Piece;
			};
			const bool bStraight = !Street.IsGround();
			for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
			{
				const FDreamCityGrammarInstance& Instance = Output.Instances[Index];
				FMember Member;
				Member.Index = Index;
				Member.Slot = Instance.Slot.IsNone() ? nullptr : SlotOf(Street.Profile, Instance.Slot);
				const FDreamCityGrammarSettle* const* Settle = Said.Find(Instance.Instance);
				Member.Said = Settle ? *Settle : nullptr;
				if (Member.Slot)
				{
					for (const FString& Tag : Member.Slot->Tags)
					{
						Member.Tags.AddUnique(FName(Tag));
					}
				}
				for (const FName Tag : Member.Said ? Member.Said->Tags : TArray<FName>())
				{
					Member.Tags.AddUnique(Tag);
				}
				Member.bDeformed = Instance.Deform != INDEX_NONE;
				if (bStraight && Street.InstanceAlong.Num() == Output.Instances.Num() && Street.InstanceAcross.Num() == Output.Instances.Num())
				{
					Member.Along = Street.InstanceAlong[Index];
					Member.Across = Street.InstanceAcross[Index];
				}
				PieceFor(Instance.Path).Members.Add(MoveTemp(Member));
			}
			for (int32 Index = 0; Index < Output.Points.Num(); ++Index)
			{
				const FDreamCityGrammarPoint& Point = Output.Points[Index];
				FMember Member;
				Member.bPoint = true;
				Member.Index = Index;
				const FDreamCityGrammarSettle* const* Settle = Said.Find(Point.Instance);
				Member.Said = Settle ? *Settle : nullptr;
				// A sign's or an ad's face is settled as what it is marked on -- a board, a post, a column: of no class of its
				// own, so of no stage of its own unless its rule gives one.
				const bool bFace = Point.Tags.Contains(DreamCity::Grammar::SignTag) || Point.Tags.Contains(DreamCity::Grammar::AdTag);
				Member.Tags = bFace ? TArray<FName>() : Point.Tags;
				if (bStraight && Street.PointAlong.Num() == Output.Points.Num() && Street.PointAcross.Num() == Output.Points.Num())
				{
					Member.Along = Street.PointAlong[Index];
					Member.Across = Street.PointAcross[Index];
				}
				PieceFor(Point.Path).Members.Add(MoveTemp(Member));
			}
			for (FPiece& Piece : Out)
			{
				Finish(Street, Piece);
			}
		}

		/** What a piece is, from what stands in it: its identity, its classes, its stage, how far it may slide, where it is. */
		void Finish(const FDreamCityDressedStreet& Street, FPiece& Piece) const
		{
			const FDreamCityGrammarOutput& Output = Street.Output;
			Piece.Laid.Transforms.Reserve(Piece.Members.Num());
			bool bAnyId = false;
			EDreamCitySettleStage Stage = EDreamCitySettleStage::Unset;
			bool bDeformed = false;
			bool bAnyRank = false;
			for (FMember& Member : Piece.Members)
			{
				const FDreamCityId& Id = Member.bPoint ? Output.Points[Member.Index].Instance : Output.Instances[Member.Index].Instance;
				if (Id.IsValid() && (!bAnyId || Id < Piece.Id))
				{
					Piece.Id = Id;
					bAnyId = true;
				}
				Piece.Laid.Transforms.Add(Member.bPoint ? Output.Points[Member.Index].Transform : Output.Instances[Member.Index].Transform);
				Member.Stage = Member.Said && Member.Said->Stage != EDreamCitySettleStage::Unset ? Member.Said->Stage : StageOfTags(Member.Tags);
				if (Member.Stage != EDreamCitySettleStage::Unset && (Stage == EDreamCitySettleStage::Unset || Member.Stage < Stage))
				{
					Stage = Member.Stage;
				}
				bDeformed |= Member.bDeformed;
				if (Member.Said && Member.Said->Slide > Piece.Slide)
				{
					Piece.Slide = Member.Said->Slide;
					Piece.Row = Member.Said->Along;
				}
				if (Member.Said)
				{
					for (const FName Limit : Member.Said->Limits)
					{
						Piece.Limits.AddUnique(Limit);
					}
					if (!Member.Said->Takes.IsEmpty())
					{
						for (const FName Taken : Member.Said->Takes)
						{
							Piece.Takes.AddUnique(Taken);
						}
						Piece.Takers.Add(static_cast<int32>(&Member - Piece.Members.GetData()));
					}
					Piece.Rank = bAnyRank ? FMath::Max(Piece.Rank, Member.Said->Rank) : Member.Said->Rank;
					bAnyRank = true;
				}
			}
			Piece.Stage = Stage == EDreamCitySettleStage::Unset ? EDreamCitySettleStage::Filler : Stage;
			if (!Rules || bDeformed || Piece.Row.IsNearlyZero())
			{
				Piece.Slide = 0.0;
			}
			Piece.Laid = PlaceOf(Street, Piece, MoveTemp(Piece.Laid.Transforms));
			for (const FShape& Shape : Piece.Laid.Ground)
			{
				Piece.Area += Shape.IsPoint() ? 0.0 : Shape.Area();
			}
			// Its classes: what its members that take ground are tagged; of one that takes none, what all of them are.
			Piece.Tags.Reset();
			for (int32 Member = 0; Member < Piece.Members.Num(); ++Member)
			{
				if (Piece.Laid.GroundOf.IsValidIndex(Member) && Piece.Laid.GroundOf[Member] != INDEX_NONE)
				{
					for (const FName Tag : Piece.Members[Member].Tags)
					{
						Piece.Tags.AddUnique(Tag);
					}
				}
			}
			if (Piece.Tags.IsEmpty())
			{
				for (const FMember& Member : Piece.Members)
				{
					for (const FName Tag : Member.Tags)
					{
						Piece.Tags.AddUnique(Tag);
					}
				}
			}
			for (int32 Class = 0; Rules && Class < Rules->Classes.Num(); ++Class)
			{
				if (Piece.Tags.Contains(Rules->Classes[Class].Tag))
				{
					Piece.Classes.Add(Class);
				}
			}
			// Where it stands: the first of its members, on the road it stands by.
			Piece.At = Piece.Laid.Transforms.IsEmpty() ? FVector::ZeroVector : Piece.Laid.Transforms[0].GetLocation();
			const FDreamCityNetwork& Network = Layout.Network;
			if (Network.SubEdges.IsValidIndex(Street.SubEdge))
			{
				const FDreamCitySubEdge& Road = Network.SubEdges[Street.SubEdge];
				Piece.Class = Road.Class;
				Piece.Layer = Road.Layer;
				Piece.Road = Road.Parent;
				Piece.Street = Road.Id;
			}
			else if (Street.IsGround())
			{
				Piece.Road = Street.Lot;
				Piece.Street = Street.Lot;
			}
			else if (Street.IsBridge() && Layout.Skybridges.IsValidIndex(Street.Bridge))
			{
				Piece.Road = Layout.Skybridges[Street.Bridge].Id;
				Piece.Street = Piece.Road;
			}
			if (Rules && Piece.Slide > 0.0 && !Street.IsGround() && !Piece.Members.IsEmpty())
			{
				// The row before it was bent: the section's X and Y where its first member stood.
				const FMember& First = Piece.Members[0];
				const FTransform Base = Street.Piece.Bend(FTransform(FVector(First.Across, First.Along, 0.0)));
				const FVector X = Base.GetRotation().RotateVector(FVector::XAxisVector);
				const FVector Y = Base.GetRotation().RotateVector(FVector::YAxisVector);
				Piece.StraightRow = FVector2D(FVector::DotProduct(Piece.Row, X), FVector::DotProduct(Piece.Row, Y)).GetSafeNormal();
				Piece.Slide = Piece.StraightRow.IsNearlyZero() ? 0.0 : Piece.Slide;
			}
			if (Rules)
			{
				WhereOf(Street, Piece);
			}
		}

		/** Of a piece's limits and caps: the lot it stands by, its block and district, and the stretch of street it stands on. */
		void WhereOf(const FDreamCityDressedStreet& Street, FPiece& Piece) const
		{
			const FVector2D At(Piece.At);
			TArray<int32> Near;
			LotGrid.Find(FBox2D(At, At), Near);
			double Best = SettleLotReach;
			for (const int32 Index : Near)
			{
				const FDreamCityLot& Lot = Layout.Lots[Index];
				if (!LotBoxes[Index].ExpandBy(SettleLotReach).IsInside(At))
				{
					continue;
				}
				double Distance = 0.0;
				if (!DreamCityGeometry::PointInRing(At, Lot.Polygon))
				{
					const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(At, Lot.Polygon, true);
					Distance = Hit.Segment != INDEX_NONE ? Hit.Distance : TNumericLimits<double>::Max();
				}
				if (Distance < Best)
				{
					Best = Distance;
					Piece.Block = Lot.Face;
					Piece.District = Lot.District;
				}
			}
			const FDreamCityNetwork& Network = Layout.Network;
			if (Street.IsCorner())
			{
				Piece.Stretch = -1 - static_cast<int64>(Piece.Entry);
				Piece.Station = Piece.Members.IsEmpty() ? 0.0 : Piece.Members[0].Along;
			}
			else if ((Street.Source == EDreamCityDressingSource::Street || Street.Source == EDreamCityDressingSource::Stop) && Network.SubEdges.IsValidIndex(Street.SubEdge))
			{
				const TArray<FVector>& Line = Network.SubEdges[Street.SubEdge].Points;
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(At, Line, false);
				if (Hit.Segment != INDEX_NONE && Line.IsValidIndex(Hit.Segment + 1))
				{
					double Station = 0.0;
					for (int32 Index = 0; Index < Hit.Segment; ++Index)
					{
						Station += FVector::Dist2D(Line[Index], Line[Index + 1]);
					}
					Station += FVector::Dist2D(Line[Hit.Segment], Line[Hit.Segment + 1]) * Hit.T;
					const double Side = FVector2D::CrossProduct(FVector2D(Line[Hit.Segment + 1] - Line[Hit.Segment]), At - FVector2D(Line[Hit.Segment]));
					Piece.Stretch = static_cast<int64>(Street.SubEdge) * 2 + (Side > 0.0 ? 1 : 0);
					Piece.Station = Station;
				}
			}
		}

		/**
		 * Where a piece's members stand at Transforms: what reaches up to what is over the street, each box's base or each
		 * point; and under a table the ground each takes -- a footprint it was given, else its slot's box, else for a piece with
		 * no slot the point it stands on, a point none -- unless it hangs Headroom higher than the lowest of what stands with it,
		 * which the zones judge too; under the built-in table the zones judge each box's base and each point.
		 */
		FPlace PlaceOf(const FDreamCityDressedStreet& Street, const FPiece& Piece, TArray<FTransform> Transforms) const
		{
			FPlace Place;
			Place.Transforms = MoveTemp(Transforms);
			Place.GroundOf.Init(INDEX_NONE, Piece.Members.Num());
			const FDreamCityNetwork& Network = Layout.Network;
			const bool bCorner = Street.IsCorner() && Network.Nodes.IsValidIndex(Street.Node);
			const bool bRoad = !Street.IsCorner() && Network.SubEdges.IsValidIndex(Street.SubEdge);
			TArray<double> Bottoms;
			Bottoms.Init(0.0, Piece.Members.Num());
			TArray<TOptional<FShape>> Own;
			Own.SetNum(Piece.Members.Num());
			Place.Bottom = TNumericLimits<double>::Max();
			Place.Top = -TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < Piece.Members.Num(); ++Index)
			{
				const FMember& Member = Piece.Members[Index];
				const FTransform& Transform = Place.Transforms[Index];
				const FVector At = Transform.GetLocation();
				double Bottom = At.Z;
				double Top = At.Z;
				if (Member.bPoint)
				{
					// A point rises from the street under it.
					const double Ground = bCorner ? Network.Nodes[Street.Node].Position.Z
						: bRoad ? HeightNear(Network.SubEdges[Street.SubEdge].Points, FVector2D(At)) : At.Z - 1.0;
					const FVector2D Where[] = { FVector2D(At) };
					Place.Reach.Add(FShape::Of(Where));
					Place.ReachBottom.Add(FMath::Min(Ground, At.Z - 1.0));
					Place.ReachTop.Add(At.Z);
					if (!Rules)
					{
						Place.Zone.Add(FShape::Of(Where));
					}
				}
				else if (Member.Slot)
				{
					// A piece by the base of its box, from its bottom to its top.
					const FDreamCityKitSlot& Slot = *Member.Slot;
					FVector Corners[8];
					Bottom = TNumericLimits<double>::Max();
					Top = -TNumericLimits<double>::Max();
					for (int32 Corner = 0; Corner < 8; ++Corner)
					{
						const FVector Local((Corner & 1 ? Slot.Size.X : 0.0) - Slot.Pivot.X, (Corner & 2 ? Slot.Size.Y : 0.0) - Slot.Pivot.Y,
							(Corner & 4 ? Slot.Size.Z : 0.0) - Slot.Pivot.Z);
						Corners[Corner] = Transform.TransformPosition(Local);
						Bottom = FMath::Min(Bottom, Corners[Corner].Z);
						Top = FMath::Max(Top, Corners[Corner].Z);
					}
					const FVector2D Base[] = { FVector2D(Corners[0]), FVector2D(Corners[1]), FVector2D(Corners[3]), FVector2D(Corners[2]) };
					Place.Reach.Add(FShape::Of(Base));
					Place.ReachBottom.Add(Bottom);
					Place.ReachTop.Add(Top);
					if (!Rules)
					{
						Place.Zone.Add(FShape::Of(Base));
					}
					Own[Index] = FShape::Of(Base);
					// What its slot says it takes, where it says: a tree its trunk, about its mesh's origin, placed as the mesh is.
					if (Slot.Footprint.X >= 0.0 && Slot.Footprint.Y >= 0.0)
					{
						const FVector2D Half = Slot.Footprint * 0.5;
						const FVector2D Taken[] = { FVector2D(Transform.TransformPosition(FVector(-Half.X, -Half.Y, 0.0))), FVector2D(Transform.TransformPosition(FVector(Half.X, -Half.Y, 0.0))),
							FVector2D(Transform.TransformPosition(FVector(Half.X, Half.Y, 0.0))), FVector2D(Transform.TransformPosition(FVector(-Half.X, Half.Y, 0.0))) };
						Own[Index] = Slot.Footprint.X <= 0.0 && Slot.Footprint.Y <= 0.0 ? TOptional<FShape>() : TOptional<FShape>(FShape::Of(Taken));
					}
				}
				else
				{
					// A piece with no slot: the point it stands on.
					const FVector2D Where[] = { FVector2D(At) };
					Own[Index] = FShape::Of(Where);
				}
				// A footprint given takes the place of the box or the slot's, its middle the member's origin, turned as its scope was.
				if (Member.Said && Member.Said->Footprint.X >= 0.0 && Member.Said->Footprint.Y >= 0.0)
				{
					const FVector2D Size = Member.Said->Footprint;
					// Tried somewhere else, turned as the member was to come there.
					FVector Across = Member.Said->Across;
					if (Piece.Laid.Transforms.IsValidIndex(Index))
					{
						Across = Transform.GetRotation() * (Piece.Laid.Transforms[Index].GetRotation().Inverse() * Across);
					}
					Own[Index] = Size.X <= 0.0 && Size.Y <= 0.0 ? TOptional<FShape>() : TOptional<FShape>(Rectangle(FVector2D(At), Size * 0.5, FVector2D(Across)));
				}
				else if (Member.bPoint)
				{
					Own[Index].Reset();
				}
				Bottoms[Index] = Bottom;
				Place.Bottom = FMath::Min(Place.Bottom, Bottom);
				Place.Top = FMath::Max(Place.Top, Top);
			}
			if (Rules)
			{
				// What hangs Headroom higher than the lowest of what stands with it takes no ground.
				for (int32 Index = 0; Index < Piece.Members.Num(); ++Index)
				{
					if (Own[Index].IsSet() && Bottoms[Index] <= Place.Bottom + Rules->Headroom)
					{
						Place.GroundOf[Index] = Place.Ground.Num();
						Place.Ground.Add(Own[Index].GetValue());
						Place.Zone.Add(Own[Index].GetValue());
					}
				}
			}
			for (const FShape& Shape : Place.Ground)
			{
				Place.Box += Shape.Box;
			}
			return Place;
		}

		// ---------------------------------------------------------------- placing

		/** Why a piece cannot stand at Place; false where it can -- an anchor where a zone that keeps anchors keeps ground clear
		 *  too, the zone in OutInZone. */
		bool Forbidden(const int32 Index, const FPlace& Place, const bool bMoved, EDreamCitySettleReason& OutReason, FName& OutWhat, FDreamCityId& OutOther,
			FName& OutInZone) const
		{
			const FPiece& Piece = Pieces[Index];
			const FDreamCityDressedStreet& Street = Streets[Piece.Entry];
			if (Piece.Stage == EDreamCitySettleStage::Decal)
			{
				return false;
			}
			// What is over the street: not the open ground's under the built-in table.
			if (Inputs.Ceilings && !Inputs.Ceilings->IsEmpty() && (Rules || !Street.IsGround()))
			{
				for (int32 Member = 0; Member < Place.Reach.Num(); ++Member)
				{
					if (Inputs.Ceilings->Reaches(Place.Reach[Member].View(), Place.ReachBottom[Member], Place.ReachTop[Member]))
					{
						OutReason = EDreamCitySettleReason::Overhead;
						return true;
					}
				}
			}
			// An occupant's piece stands on the ground its occupant holds.
			if (Piece.Territory != INDEX_NONE && !OnItsGround(Piece, Place))
			{
				OutReason = EDreamCitySettleReason::Territory;
				OutWhat = TEXT("Territory");
				return true;
			}
			// The zones; an anchor -- a lamp, a signal, a stop's sign -- where a zone keeps anchors stands where it was laid all
			// the same, and is said.
			if (InZone(Piece, Street, Place, OutWhat, OutInZone))
			{
				OutReason = EDreamCitySettleReason::Zone;
				return true;
			}
			if (!Rules)
			{
				return false;
			}
			// Its caps.
			for (int32 Cap = 0; Cap < Rules->Caps.Num() && Piece.Stretch != TNumericLimits<int64>::Min(); ++Cap)
			{
				const FDreamCitySettleCap& Rule = Rules->Caps[Cap];
				if (!Piece.Tags.ContainsByPredicate([&Rule](const FName Tag) { return Rule.Of.Contains(Tag); }))
				{
					continue;
				}
				const TArray<double>* Stations = Capped.Find(TPair<int32, int64>(Cap, Piece.Stretch));
				if (Stations && Overfull(*Stations, Piece.Station + StationBy(Piece, Place), Rule))
				{
					OutReason = EDreamCitySettleReason::Cap;
					OutWhat = Rule.Name;
					return true;
				}
			}
			// What was placed before it.
			if (Place.Ground.IsEmpty())
			{
				return false;
			}
			TArray<int32> Near;
			Placed.Find(Place.Box.ExpandBy(MostClear + 1.0), Near);
			for (const int32 Other : Near)
			{
				const FPiece& Them = Pieces[Other];
				const FOutcome& Theirs = Outcomes[Other];
				// A piece another took the place of stands no more.
				if (!Theirs.bKept)
				{
					continue;
				}
				// One split's cells, laid as written, keep the rhythm their profile gave them; and one occupant arranges its own.
				if (Them.Entry == Piece.Entry && !Piece.Parent.IsEmpty() && Them.Parent == Piece.Parent && !bMoved && !Theirs.bMoved)
				{
					continue;
				}
				if (Piece.Territory != INDEX_NONE && Them.Territory == Piece.Territory)
				{
					continue;
				}
				const double Keep = ClearOf(Piece, Them);
				for (const FShape& Mine : Place.Ground)
				{
					for (const FShape& Their : Theirs.Place.Ground)
					{
						if (!Mine.Box.ExpandBy(Keep).Intersect(Their.Box))
						{
							continue;
						}
						if (Keep <= 0.0 ? Meet(Mine, Their) : Apart(Mine, Their) < Keep)
						{
							OutReason = EDreamCitySettleReason::Apart;
							OutWhat = Them.Tags.IsEmpty() ? NAME_None : Them.Tags[0];
							OutOther = Them.Id;
							return true;
						}
					}
				}
			}
			return false;
		}

		/** How far along its stretch a piece at Place has come from where it was laid. */
		double StationBy(const FPiece& Piece, const FPlace& Place) const
		{
			if (Place.Transforms.IsEmpty() || Piece.Laid.Transforms.IsEmpty() || Piece.Row.IsNearlyZero())
			{
				return 0.0;
			}
			const FVector2D By = FVector2D(Place.Transforms[0].GetLocation() - Piece.Laid.Transforms[0].GetLocation());
			return FVector2D::DotProduct(By, FVector2D(Piece.Row).GetSafeNormal());
		}

		/** Whether one more at Station would put more than a cap allows in any Within of the stretch. */
		static bool Overfull(const TArray<double>& Stations, const double Station, const FDreamCitySettleCap& Cap)
		{
			TArray<double> Here;
			for (const double Each : Stations)
			{
				if (FMath::Abs(Each - Station) <= Cap.Within)
				{
					Here.Add(Each);
				}
			}
			Here.Add(Station);
			Here.Sort();
			for (int32 First = 0; First + Cap.Count < Here.Num(); ++First)
			{
				if (Here[First + Cap.Count] - Here[First] <= Cap.Within)
				{
					return true;
				}
			}
			return false;
		}

		/** Whether a piece stands where a zone keeps it out, the zone in OutWhat. An anchor where a zone keeps anchors is not kept
		 *  out by it, the first such zone in OutKeptIn. */
		bool InZone(const FPiece& Piece, const FDreamCityDressedStreet& Street, const FPlace& Place, FName& OutWhat, FName& OutKeptIn) const
		{
			if (Place.Zone.IsEmpty())
			{
				return false;
			}
			if (!Rules && (Street.IsStop() || Street.IsGround()))
			{
				return false;
			}
			FBox2D Box(ForceInit);
			for (const FShape& Shape : Place.Zone)
			{
				Box += Shape.Box;
			}
			const bool bAnchor = Piece.Stage == EDreamCitySettleStage::Anchor;
			TArray<int32> Near;
			ZoneGrid.Find(Box, Near);
			for (const int32 Index : Near)
			{
				const FZone& Zone = Zones[Index];
				if (Zone.Territory != INDEX_NONE && Zone.Territory == Piece.Territory)
				{
					continue;
				}
				if (!Allows(Piece, Street, Place, Zone.Rule, Zone.Kind))
				{
					for (const FShape& Shape : Place.Zone)
					{
						if (StandsIn(Zone.Ring, Zone.Box, Shape))
						{
							if (bAnchor && KeepsAnchors(Zone.Rule))
							{
								OutKeptIn = OutKeptIn.IsNone() ? ZoneName(Zone.Kind) : OutKeptIn;
								break;
							}
							OutWhat = ZoneName(Zone.Kind);
							return true;
						}
					}
				}
			}
			// A field painted over where it stands.
			for (int32 Rule = 0; Rules && Inputs.Fields && Rule < Rules->Zones.Num(); ++Rule)
			{
				const FDreamCitySettleZoneRule& Zone = Rules->Zones[Rule];
				if (Zone.Zone != EDreamCitySettleZone::Painted || Zone.Field.IsNone() || Allows(Piece, Street, Place, Rule, Zone.Zone))
				{
					continue;
				}
				bool bPainted = false;
				for (int32 Shape = 0; !bPainted && Shape < Place.Zone.Num(); ++Shape)
				{
					const double Z = Place.Bottom;
					for (const FVector2D& Point : Place.Zone[Shape].Points)
					{
						double Value = 0.0;
						if (Inputs.Fields->Sample(Zone.Field, FVector(Point, Z), Piece.Class, Piece.Layer, Value) && Value > Zone.Above)
						{
							bPainted = true;
							break;
						}
					}
				}
				if (bPainted && bAnchor && KeepsAnchors(Rule))
				{
					OutKeptIn = OutKeptIn.IsNone() ? ZoneName(Zone.Zone) : OutKeptIn;
				}
				else if (bPainted)
				{
					OutWhat = ZoneName(Zone.Zone);
					return true;
				}
			}
			return false;
		}

		/** Whether a zone lets an anchor stand in it where it was laid: as its rule says, Keep where it says nothing, as the
		 *  built-in table's do. */
		bool KeepsAnchors(const int32 Rule) const
		{
			return !Rules || Rule == INDEX_NONE || Rules->Zones[Rule].Anchors == EDreamCitySettleAnchors::Keep;
		}

		/** Whether a zone lets a piece stand in it: what it allows, a place's own, or no higher than Sight's Height. */
		bool Allows(const FPiece& Piece, const FDreamCityDressedStreet& Street, const FPlace& Place, const int32 Rule, const EDreamCitySettleZone Kind) const
		{
			if (!Rules)
			{
				return false;
			}
			if ((Kind == EDreamCitySettleZone::Stop && Street.IsStop()) || (Kind == EDreamCitySettleZone::Corner && Street.IsCorner()))
			{
				return true;
			}
			const FDreamCitySettleZoneRule& Zone = Rules->Zones[Rule];
			if (Kind == EDreamCitySettleZone::Sight && Place.Top - Place.Bottom <= Zone.Height)
			{
				return true;
			}
			return Piece.Tags.ContainsByPredicate([&Zone](const FName Tag) { return Zone.Allow.Contains(Tag); });
		}

		static FName ZoneName(const EDreamCitySettleZone Kind)
		{
			switch (Kind)
			{
			case EDreamCitySettleZone::Door:
				return TEXT("Door");
			case EDreamCitySettleZone::Drive:
				return TEXT("Drive");
			case EDreamCitySettleZone::Crossing:
				return TEXT("Crossing");
			case EDreamCitySettleZone::Corner:
				return TEXT("Corner");
			case EDreamCitySettleZone::Sight:
				return TEXT("Sight");
			case EDreamCitySettleZone::Stop:
				return TEXT("Stop");
			case EDreamCitySettleZone::Painted:
				return TEXT("Painted");
			case EDreamCitySettleZone::Territory:
				return TEXT("Territory");
			}
			return NAME_None;
		}

		/** A piece at the place it is tried at, By along its row from where it was laid; false where that is off its ground. */
		bool TryAt(const FPiece& Piece, const double By, FPlace& OutPlace, FVector2D& OutStraight, FVector& OutWorld) const
		{
			const FDreamCityDressedStreet& Street = Streets[Piece.Entry];
			TArray<FTransform> Transforms;
			Transforms.Reserve(Piece.Members.Num());
			if (!Street.IsGround())
			{
				const FVector2D Step = Piece.StraightRow * By;
				const FDreamCityRoadSection& Section = Street.Piece.Section;
				const FMember& First = Piece.Members[0];
				const double Along = First.Along + Step.Y;
				const double Across = First.Across + Step.X;
				if (Along < 0.0 || (Section.Length > 0.0 && Along > Section.Length) || Across < 0.0 || (Section.Width > 0.0 && Across > Section.Width))
				{
					return false;
				}
				for (int32 Index = 0; Index < Piece.Members.Num(); ++Index)
				{
					const FMember& Member = Piece.Members[Index];
					Transforms.Add(MoveOnPiece(Street.Piece, Piece.Laid.Transforms[Index], Member.Across, Member.Along, Step));
				}
				OutStraight = Step;
			}
			else
			{
				const FVector Step = FVector(FVector2D(Piece.Row).GetSafeNormal() * By, 0.0);
				for (int32 Index = 0; Index < Piece.Members.Num(); ++Index)
				{
					FTransform Moved = Piece.Laid.Transforms[Index];
					Moved.AddToTranslation(Step);
					if (!Street.Ground.IsEmpty() && !Street.Ground.Holds(FVector2D(Moved.GetLocation())))
					{
						return false;
					}
					Transforms.Add(Moved);
				}
				OutWorld = Step;
			}
			OutPlace = PlaceOf(Street, Piece, MoveTemp(Transforms));
			return true;
		}

		void Place(const int32 Index, FDreamCitySettleReport& Report)
		{
			const FPiece& Piece = Pieces[Index];
			FOutcome& Outcome = Outcomes[Index];
			EDreamCitySettleReason Reason = EDreamCitySettleReason::Zone;
			FName What;
			FDreamCityId Other;
			// Its limits, wherever along its row it stood: every one of them with room, or it is left out for the first without.
			TArray<TPair<FName, FDreamCityId>, TInlineAllocator<2>> LimitKeys;
			for (const FName Name : Piece.Limits)
			{
				const FDreamCitySettleLimit* Limit = Rules ? Rules->FindLimit(Name) : nullptr;
				if (!Limit)
				{
					continue;
				}
				const TPair<FName, FDreamCityId> LimitKey(Limit->Name, Limit->Per == EDreamCitySettlePer::City ? FDreamCityId()
					: Limit->Per == EDreamCitySettlePer::District ? Piece.District : Limit->Per == EDreamCitySettlePer::Block ? Piece.Block
					: Limit->Per == EDreamCitySettlePer::Road ? Piece.Road : Piece.Street);
				if (Counts.FindRef(LimitKey) >= Limit->Count)
				{
					Leave(Index, EDreamCitySettleReason::Limit, Limit->Name, FDreamCityId(), Report);
					return;
				}
				LimitKeys.Add(LimitKey);
			}
			FName KeptIn;
			bool bPlaced = !Forbidden(Index, Piece.Laid, false, Reason, What, Other, KeptIn);
			if (bPlaced)
			{
				Outcome.Place = Piece.Laid;
			}
			// Along its row, the nearer first, ahead before behind, as far as it may slide.
			const int32 Steps = FMath::FloorToInt32(Piece.Slide / SettleStep + 1e-6);
			for (int32 Step = 1; !bPlaced && Step <= Steps; ++Step)
			{
				for (const double Sign : { 1.0, -1.0 })
				{
					FPlace Tried;
					FVector2D Straight = FVector2D::ZeroVector;
					FVector World = FVector::ZeroVector;
					EDreamCitySettleReason Ignored;
					FName IgnoredWhat;
					FDreamCityId IgnoredOther;
					KeptIn = NAME_None;
					if (TryAt(Piece, Sign * Step * SettleStep, Tried, Straight, World) && !Forbidden(Index, Tried, true, Ignored, IgnoredWhat, IgnoredOther, KeptIn))
					{
						bPlaced = true;
						Outcome.bMoved = true;
						Outcome.Place = MoveTemp(Tried);
						Outcome.StraightBy = Straight;
						Outcome.By = World;
						break;
					}
				}
			}
			// Nowhere along its row: where it was laid, else along its row the nearer first, in the place of the one piece of a
			// class it takes on the ground of a member that takes it, where nothing else keeps it out.
			if (!bPlaced && !Piece.Takes.IsEmpty() && Take(Index, Piece.Laid, false, Report))
			{
				bPlaced = true;
				Outcome.bMoved = false;
				Outcome.Place = Piece.Laid;
				KeptIn = NAME_None;
			}
			for (int32 Step = 1; !bPlaced && !Piece.Takes.IsEmpty() && Step <= Steps; ++Step)
			{
				for (const double Sign : { 1.0, -1.0 })
				{
					FPlace Tried;
					FVector2D Straight = FVector2D::ZeroVector;
					FVector World = FVector::ZeroVector;
					if (TryAt(Piece, Sign * Step * SettleStep, Tried, Straight, World) && Take(Index, Tried, true, Report))
					{
						bPlaced = true;
						Outcome.bMoved = true;
						Outcome.Place = MoveTemp(Tried);
						Outcome.StraightBy = Straight;
						Outcome.By = World;
						KeptIn = NAME_None;
						break;
					}
				}
			}
			if (!bPlaced)
			{
				Leave(Index, Reason, What, Other, Report);
				return;
			}
			Outcome.bKept = true;
			if (!KeptIn.IsNone())
			{
				Note(Report.InZone, Index, EDreamCitySettleReason::Zone, KeptIn, FDreamCityId());
			}
			if (Outcome.bMoved)
			{
				++Report.Moved;
			}
			else
			{
				++Report.Kept;
			}
			for (const TPair<FName, FDreamCityId>& LimitKey : LimitKeys)
			{
				++Counts.FindOrAdd(LimitKey);
			}
			if (Piece.Stage == EDreamCitySettleStage::Decal)
			{
				return;
			}
			Placed.Add(Outcome.Place.Box, Index);
			for (int32 Cap = 0; Rules && Cap < Rules->Caps.Num() && Piece.Stretch != TNumericLimits<int64>::Min(); ++Cap)
			{
				const FDreamCitySettleCap& Rule = Rules->Caps[Cap];
				if (Piece.Tags.ContainsByPredicate([&Rule](const FName Tag) { return Rule.Of.Contains(Tag); }))
				{
					Capped.FindOrAdd(TPair<int32, int64>(Cap, Piece.Stretch)).Add(Piece.Station + StationBy(Piece, Outcome.Place));
				}
			}
		}

		/**
		 * Where a piece that takes the place of pieces of some classes finds no room along its row: at Place, the pieces placed
		 * before it that it stands too near there -- if just one, of a class it takes, on the ground of a member that takes it,
		 * and with that one gone nothing else keeps it out -- that one is left out, said, and no longer counts against its
		 * limits or caps; true then, else nothing changes.
		 */
		bool Take(const int32 Index, const FPlace& Place, const bool bMoved, FDreamCitySettleReport& Report)
		{
			const FPiece& Piece = Pieces[Index];
			if (!Rules || Place.Ground.IsEmpty())
			{
				return false;
			}
			TArray<int32> Taking;
			for (const int32 Member : Piece.Takers)
			{
				if (Place.GroundOf.IsValidIndex(Member) && Place.GroundOf[Member] != INDEX_NONE)
				{
					Taking.Add(Place.GroundOf[Member]);
				}
			}
			TArray<int32> Near;
			Placed.Find(Place.Box.ExpandBy(MostClear + 1.0), Near);
			int32 Taken = INDEX_NONE;
			for (const int32 Other : Near)
			{
				const FPiece& Them = Pieces[Other];
				const FOutcome& Theirs = Outcomes[Other];
				if (!Theirs.bKept || (Them.Entry == Piece.Entry && !Piece.Parent.IsEmpty() && Them.Parent == Piece.Parent && !bMoved && !Theirs.bMoved)
					|| (Piece.Territory != INDEX_NONE && Them.Territory == Piece.Territory))
				{
					continue;
				}
				const double Keep = ClearOf(Piece, Them);
				bool bNear = false;
				bool bOnTaking = false;
				for (int32 Mine = 0; Mine < Place.Ground.Num(); ++Mine)
				{
					for (const FShape& Their : Theirs.Place.Ground)
					{
						if (Place.Ground[Mine].Box.ExpandBy(Keep).Intersect(Their.Box) && (Keep <= 0.0 ? Meet(Place.Ground[Mine], Their) : Apart(Place.Ground[Mine], Their) < Keep))
						{
							bNear = true;
							bOnTaking |= Taking.Contains(Mine);
						}
					}
				}
				if (!bNear)
				{
					continue;
				}
				if (Taken != INDEX_NONE || !bOnTaking || !Them.Tags.ContainsByPredicate([&Piece](const FName Tag) { return Piece.Takes.Contains(Tag); }))
				{
					return false;
				}
				Taken = Other;
			}
			if (Taken == INDEX_NONE)
			{
				return false;
			}
			FOutcome& Theirs = Outcomes[Taken];
			Theirs.bKept = false;
			EDreamCitySettleReason Reason = EDreamCitySettleReason::Zone;
			FName What;
			FDreamCityId Other;
			FName InZone;
			if (Forbidden(Index, Place, bMoved, Reason, What, Other, InZone))
			{
				Theirs.bKept = true;
				return false;
			}
			const FPiece& Them = Pieces[Taken];
			--(Theirs.bMoved ? Report.Moved : Report.Kept);
			Note(Report.Left, Taken, EDreamCitySettleReason::Taken, Piece.Tags.IsEmpty() ? NAME_None : Piece.Tags[0], Piece.Id);
			for (const FName Name : Them.Limits)
			{
				if (const FDreamCitySettleLimit* Limit = Rules->FindLimit(Name))
				{
					const TPair<FName, FDreamCityId> LimitKey(Limit->Name, Limit->Per == EDreamCitySettlePer::City ? FDreamCityId()
						: Limit->Per == EDreamCitySettlePer::District ? Them.District : Limit->Per == EDreamCitySettlePer::Block ? Them.Block
						: Limit->Per == EDreamCitySettlePer::Road ? Them.Road : Them.Street);
					if (int32* Count = Counts.Find(LimitKey))
					{
						*Count = FMath::Max(*Count - 1, 0);
					}
				}
			}
			for (int32 Cap = 0; Cap < Rules->Caps.Num() && Them.Stretch != TNumericLimits<int64>::Min(); ++Cap)
			{
				const FDreamCitySettleCap& Rule = Rules->Caps[Cap];
				if (TArray<double>* Stations = Them.Tags.ContainsByPredicate([&Rule](const FName Tag) { return Rule.Of.Contains(Tag); }) ? Capped.Find(TPair<int32, int64>(Cap, Them.Stretch)) : nullptr)
				{
					Stations->RemoveSingle(Them.Station + StationBy(Them, Theirs.Place));
				}
			}
			return true;
		}

		void Leave(const int32 Index, const EDreamCitySettleReason Reason, const FName What, const FDreamCityId& Other, FDreamCitySettleReport& Report)
		{
			Note(Report.Left, Index, Reason, What, Other);
		}

		/** What is said of a piece, into List. */
		void Note(TArray<FDreamCitySettleLeft>& List, const int32 Index, const EDreamCitySettleReason Reason, const FName What, const FDreamCityId& Other) const
		{
			const FPiece& Piece = Pieces[Index];
			FDreamCitySettleLeft& Said = List.AddDefaulted_GetRef();
			Said.Id = Piece.Id;
			Said.At = Piece.At;
			Said.Source = Streets[Piece.Entry].Source;
			Said.Reason = Reason;
			Said.Stage = Piece.Stage;
			Said.What = What;
			Said.Other = Other;
			Said.Tags = Piece.Tags;
		}

		// ---------------------------------------------------------------- the walks

		/**
		 * Each way a walk() marked, across each of its cross-sections: what of it the ground the pieces placed take covers. A
		 * piece standing in it is said (DCG5070), and where what is left clear is narrower than its Min (DCG5071), each once
		 * for the walk, counting its cross-sections and saying where the first is. Under a table; the built-in one keeps
		 * nothing apart, and checks no walk.
		 */
		void CheckWalks()
		{
			if (!Rules)
			{
				return;
			}
			for (int32 Entry = 0; Entry < Streets.Num(); ++Entry)
			{
				FDreamCityGrammarOutput& Output = Streets[Entry].Output;
				for (const FDreamCityGrammarWalk& Walk : Output.Walks)
				{
					int32 Crossed = 0;
					int32 Narrow = 0;
					double Narrowest = TNumericLimits<double>::Max();
					FVector2D FirstCrossed = FVector2D::ZeroVector;
					FVector2D FirstNarrow = FVector2D::ZeroVector;
					TArray<int32> Near;
					for (int32 Section = 0; Section < Walk.From.Num() && Section < Walk.To.Num(); ++Section)
					{
						const FVector2D A(Walk.From[Section]);
						const FVector2D B(Walk.To[Section]);
						const double Length = FVector2D::Distance(A, B);
						if (Length <= 0.0)
						{
							continue;
						}
						FBox2D Box(ForceInit);
						Box += A;
						Box += B;
						Placed.Find(Box, Near);
						// What of the cross-section the pieces placed take, as fractions of it.
						TArray<FVector2D> Taken;
						for (const int32 Index : Near)
						{
							if (!Outcomes[Index].bKept)
							{
								continue;
							}
							for (const FShape& Shape : Outcomes[Index].Place.Ground)
							{
								double In = 0.0;
								double Out = 0.0;
								// What only touches it, to within a centimetre either way -- a tree's pit flush with the way, a
								// bench where the way stops -- takes none of it.
								if (Shape.Box.Intersect(Box) && Takes(A, B, Shape, In, Out))
								{
									Taken.Add(FVector2D(In, Out));
								}
							}
						}
						if (!Taken.IsEmpty() && Crossed++ == 0)
						{
							FirstCrossed = (A + B) * 0.5;
						}
						Taken.Sort([](const FVector2D& L, const FVector2D& R) { return L.X < R.X; });
						double Open = 0.0;
						double Reached = 0.0;
						for (const FVector2D& Each : Taken)
						{
							Open = FMath::Max(Open, Each.X - Reached);
							Reached = FMath::Max(Reached, Each.Y);
						}
						Open = FMath::Max(Open, 1.0 - Reached) * Length;
						if (Open + 0.5 < Walk.Min)
						{
							FirstNarrow = Narrow++ == 0 ? (A + B) * 0.5 : FirstNarrow;
							Narrowest = FMath::Min(Narrowest, Open);
						}
					}
					const auto Say = [&Output, &Walk](const TCHAR* Code, const int32 Count, const FString& Message)
					{
						FDreamCityDiagnostic& Diagnostic = Output.Diagnostics.AddDefaulted_GetRef();
						Diagnostic.Code = Code;
						Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
						Diagnostic.Line = Walk.Line;
						Diagnostic.Column = Walk.Column;
						Diagnostic.Count = Count;
						Diagnostic.Message = Message;
					};
					if (Crossed > 0)
					{
						Say(GrammarCodes::InTheWalk, Crossed, FString::Printf(TEXT("the dressing stands in the walk across %d of its cross-sections, the first at %.0f m, %.0f m"),
							Crossed, FirstCrossed.X / 100.0, FirstCrossed.Y / 100.0));
					}
					if (Narrow > 0)
					{
						Say(GrammarCodes::WalkTooNarrow, Narrow, FString::Printf(TEXT("the walk is %.2f m clear at the narrowest, less than its Min of %.2f m, across %d of its cross-sections, the first at %.0f m, %.0f m"),
							Narrowest / 100.0, Walk.Min / 100.0, Narrow, FirstNarrow.X / 100.0, FirstNarrow.Y / 100.0));
					}
				}
			}
		}

		// ---------------------------------------------------------------- the dressing settled

		void Apply()
		{
			TArray<TArray<int32>> ByEntry;
			ByEntry.SetNum(Streets.Num());
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				ByEntry[Pieces[Index].Entry].Add(Index);
			}
			ParallelFor(Streets.Num(), [this, &ByEntry](const int32 Entry)
			{
				FDreamCityDressedStreet& Street = Streets[Entry];
				FDreamCityGrammarOutput& Output = Street.Output;
				TBitArray<> InstanceGone(false, Output.Instances.Num());
				TBitArray<> PointGone(false, Output.Points.Num());
				bool bAny = false;
				for (const int32 Index : ByEntry[Entry])
				{
					const FPiece& Piece = Pieces[Index];
					const FOutcome& Outcome = Outcomes[Index];
					for (int32 Member = 0; Member < Piece.Members.Num(); ++Member)
					{
						const FMember& Each = Piece.Members[Member];
						if (!Outcome.bKept)
						{
							(Each.bPoint ? PointGone : InstanceGone)[Each.Index] = true;
							bAny = true;
							continue;
						}
						if (!Outcome.bMoved)
						{
							continue;
						}
						// Moved, its place before it was bent with it.
						const FTransform& Moved = Outcome.Place.Transforms[Member];
						if (Each.bPoint)
						{
							Output.Points[Each.Index].Transform = Moved;
							if (Street.PointAlong.IsValidIndex(Each.Index) && Street.PointAcross.IsValidIndex(Each.Index))
							{
								Street.PointAlong[Each.Index] += Outcome.StraightBy.Y;
								Street.PointAcross[Each.Index] += Outcome.StraightBy.X;
							}
						}
						else
						{
							Output.Instances[Each.Index].Transform = Moved;
							if (Street.InstanceAlong.IsValidIndex(Each.Index) && Street.InstanceAcross.IsValidIndex(Each.Index))
							{
								Street.InstanceAlong[Each.Index] += Outcome.StraightBy.Y;
								Street.InstanceAcross[Each.Index] += Outcome.StraightBy.X;
							}
						}
					}
				}
				if (!bAny)
				{
					return;
				}
				// What the rules said for settling them goes with them.
				TSet<FDreamCityId> Left;
				for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
				{
					if (InstanceGone[Index])
					{
						Left.Add(Output.Instances[Index].Instance);
					}
				}
				for (int32 Index = 0; Index < Output.Points.Num(); ++Index)
				{
					if (PointGone[Index])
					{
						Left.Add(Output.Points[Index].Instance);
					}
				}
				Output.Settles.RemoveAll([&Left](const FDreamCityGrammarSettle& Settle) { return Left.Contains(Settle.Of); });
				const auto KeepOf = [](const TBitArray<>& Gone, auto& Items)
				{
					if (Items.Num() != Gone.Num())
					{
						return;
					}
					for (int32 Index = Gone.Num() - 1; Index >= 0; --Index)
					{
						if (Gone[Index])
						{
							Items.RemoveAt(Index);
						}
					}
				};
				KeepOf(InstanceGone, Street.InstanceAlong);
				KeepOf(InstanceGone, Street.InstanceAcross);
				KeepOf(InstanceGone, Output.Instances);
				KeepOf(PointGone, Street.PointRoads);
				KeepOf(PointGone, Street.PointAlong);
				KeepOf(PointGone, Street.PointAcross);
				KeepOf(PointGone, Output.Points);
			});
		}
	};
}

int32 FDreamCitySettleReport::LeftFor(const EDreamCitySettleReason Reason) const
{
	int32 Count = 0;
	for (const FDreamCitySettleLeft& Each : Left)
	{
		Count += Each.Reason == Reason ? 1 : 0;
	}
	return Count;
}

FString FDreamCitySettleReport::Summary() const
{
	const FString By = Table.IsNone() ? FString(TEXT("the built-in table")) : FString::Printf(TEXT("settle table %s"), *Table.ToString());
	int32 Anchors = 0;
	for (const FDreamCitySettleLeft& Each : Left)
	{
		Anchors += Each.Reason == EDreamCitySettleReason::Zone && Each.Stage == EDreamCitySettleStage::Anchor ? 1 : 0;
	}
	FString Held;
	if (!Territories.IsEmpty())
	{
		Held = FString::Printf(TEXT("; %d occupants hold ground, %d of their pieces left out off it"), Territories.Num(), LeftFor(EDreamCitySettleReason::Territory));
	}
	if (const int32 Taken = LeftFor(EDreamCitySettleReason::Taken))
	{
		Held += FString::Printf(TEXT("; %d left out, their places taken by what found no room else"), Taken);
	}
	if (!Carried.IsEmpty())
	{
		int32 InTheWay = 0;
		for (const FDreamCitySettleCarried& Each : Carried)
		{
			InTheWay += Each.bDoor ? 1 : 0;
		}
		Held += FString::Printf(TEXT("; %d of the buildings' pieces to carry left out where they stood in the dressing, %d in a door's way"), Carried.Num() - InTheWay, InTheWay);
	}
	return FString::Printf(TEXT("Settled %d pieces of dressing by %s: %d kept where they were laid, %d moved, %d left out (%d in a zone, %d of them anchors, %d under what is over a street, %d too near another, %d over a limit, %d over a cap); %d anchors stand in a zone, kept%s"),
		Pieces, *By, Kept, Moved, Left.Num(),
		LeftFor(EDreamCitySettleReason::Zone), Anchors, LeftFor(EDreamCitySettleReason::Overhead), LeftFor(EDreamCitySettleReason::Apart), LeftFor(EDreamCitySettleReason::Limit),
		LeftFor(EDreamCitySettleReason::Cap), InZone.Num(), *Held);
}

namespace DreamCity
{
	FDreamCitySettleReport Settle(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const FDreamCitySettleInputs& Inputs,
		const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf)
	{
		DreamCitySettlePrivate::FSettler Settler(Streets, Layout, Inputs, SlotOf);
		return Settler.Run();
	}

	int32 SettleCarried(TArray<FDreamCityGrammarOutput>& Buildings, const TConstArrayView<FDreamCityId> Lots, const TConstArrayView<FDreamCityDressedStreet> Streets,
		const TFunctionRef<const FDreamCityKitSlot*(int32 Building, FName Slot)> BuildingSlotOf, const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf,
		FDreamCitySettleReport& Report)
	{
		using DreamCitySettlePrivate::FShape;
		// A piece by the base of its slot's box, placed as it is, from its bottom to its top. Its base is the face square to
		// whichever of its scope's axes stands up in the world -- Z in a street's profile, Y on a building's face, where Z runs
		// out of it.
		struct FStands
		{
			FShape Base;
			double Bottom = 0.0;
			double Top = 0.0;
		};
		const auto StandsOf = [](const FDreamCityKitSlot& Slot, const FTransform& Transform)
		{
			FStands Stands;
			FVector Corners[8];
			Stands.Bottom = TNumericLimits<double>::Max();
			Stands.Top = -TNumericLimits<double>::Max();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Local((Corner & 1 ? Slot.Size.X : 0.0) - Slot.Pivot.X, (Corner & 2 ? Slot.Size.Y : 0.0) - Slot.Pivot.Y, (Corner & 4 ? Slot.Size.Z : 0.0) - Slot.Pivot.Z);
				Corners[Corner] = Transform.TransformPosition(Local);
				Stands.Bottom = FMath::Min(Stands.Bottom, Corners[Corner].Z);
				Stands.Top = FMath::Max(Stands.Top, Corners[Corner].Z);
			}
			int32 Up = 2;
			double Most = -1.0;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const double Rise = FMath::Abs(Transform.TransformVectorNoScale(FVector(Axis == 0 ? 1.0 : 0.0, Axis == 1 ? 1.0 : 0.0, Axis == 2 ? 1.0 : 0.0)).Z);
				if (Rise > Most)
				{
					Most = Rise;
					Up = Axis;
				}
			}
			// The other two axes' bits, the corners round the base in turn.
			const int32 A = Up == 0 ? 2 : 1;
			const int32 B = Up == 2 ? 2 : 4;
			const FVector2D Base[] = { FVector2D(Corners[0]), FVector2D(Corners[A]), FVector2D(Corners[A | B]), FVector2D(Corners[B]) };
			Stands.Base = DreamCitySettlePrivate::Judged(FShape::Of(Base));
			return Stands;
		};
		// The dressing as it stands, by the cells of plan its boxes reach.
		constexpr double Cell = 400.0;
		const auto CellsOf = [](const FBox2D& Box, TFunctionRef<void(const FIntPoint&)> Each)
		{
			for (int32 Y = FMath::FloorToInt32(Box.Min.Y / Cell); Y <= FMath::FloorToInt32(Box.Max.Y / Cell); ++Y)
			{
				for (int32 X = FMath::FloorToInt32(Box.Min.X / Cell); X <= FMath::FloorToInt32(Box.Max.X / Cell); ++X)
				{
					Each(FIntPoint(X, Y));
				}
			}
		};
		struct FDressing
		{
			FStands Stands;
			FDreamCityId Id;
			FName Slot;
		};
		TArray<FDressing> Dressing;
		TMap<FIntPoint, TArray<int32>> Cells;
		for (const FDreamCityDressedStreet& Street : Streets)
		{
			TSet<FDreamCityId> TakesNone;
			for (const FDreamCityGrammarSettle& Said : Street.Output.Settles)
			{
				if (!Said.bPoint && (Said.Stage == EDreamCitySettleStage::Decal || (Said.Footprint.X == 0.0 && Said.Footprint.Y == 0.0)))
				{
					TakesNone.Add(Said.Of);
				}
			}
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				const FDreamCityKitSlot* Slot = SlotOf(Street.Profile, Instance.Slot);
				if (!Slot || Slot->bDecal || TakesNone.Contains(Instance.Instance) || Slot->Size.X <= 0.0 || Slot->Size.Y <= 0.0)
				{
					continue;
				}
				const int32 Index = Dressing.Add({ StandsOf(*Slot, Instance.Transform), Instance.Instance, Instance.Slot });
				CellsOf(Dressing[Index].Stands.Base.Box, [&Cells, Index](const FIntPoint& At) { Cells.FindOrAdd(At).Add(Index); });
			}
		}
		// The doors and the entries the buildings marked, by the cells of plan their clearance reaches.
		struct FDoorWay
		{
			FVector At;
			FDreamCityId Id;
			FName Tag;
		};
		TArray<FDoorWay> Doors;
		TMap<FIntPoint, TArray<int32>> DoorCells;
		for (const FDreamCityGrammarOutput& Output : Buildings)
		{
			for (const FDreamCityGrammarPoint& Point : Output.Points)
			{
				const bool bDoor = Point.Tags.Contains(DreamCity::PointTags::Door);
				if (bDoor || Point.Tags.Contains(DreamCity::PointTags::Entry))
				{
					const int32 Index = Doors.Add({ Point.Transform.GetLocation(), Point.Instance, bDoor ? DreamCity::PointTags::Door : DreamCity::PointTags::Entry });
					const FVector2D At(Doors[Index].At);
					CellsOf(FBox2D(At - FVector2D(SettleDoorClear), At + FVector2D(SettleDoorClear)), [&DoorCells, Index](const FIntPoint& Cell) { DoorCells.FindOrAdd(Cell).Add(Index); });
				}
			}
		}
		// How far a point in plan lies from a base, 0 within it.
		const auto Off = [](const FShape& Base, const FVector2D& Point)
		{
			if (Base.IsPoint())
			{
				return Base.Points.IsEmpty() ? TNumericLimits<double>::Max() : FVector2D::Distance(Base.Points[0], Point);
			}
			if (DreamCityGeometry::PointInRing(Point, Base.View()))
			{
				return 0.0;
			}
			double Least = TNumericLimits<double>::Max();
			for (int32 Edge = 0; Edge < Base.Points.Num(); ++Edge)
			{
				const FVector2D From = Base.Points[Edge];
				const FVector2D To = Base.Points[(Edge + 1) % Base.Points.Num()];
				const FVector2D Along = To - From;
				const double T = Along.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - From, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
				Least = FMath::Min(Least, FVector2D::Distance(From + Along * T, Point));
			}
			return Least;
		};
		int32 Count = 0;
		for (int32 Building = 0; Building < Buildings.Num(); ++Building)
		{
			FDreamCityGrammarOutput& Output = Buildings[Building];
			TSet<FDreamCityId> Gone;
			TBitArray<> InstanceGone(false, Output.Instances.Num());
			for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
			{
				const FDreamCityGrammarInstance& Instance = Output.Instances[Index];
				const FDreamCityKitSlot* Slot = BuildingSlotOf(Building, Instance.Slot);
				if (!Slot || !Slot->Interaction.Carry.bSaid)
				{
					continue;
				}
				const FStands Mine = StandsOf(*Slot, Instance.Transform);
				int32 Stood = INDEX_NONE;
				CellsOf(Mine.Base.Box, [&](const FIntPoint& At)
				{
					const TArray<int32>* There = Cells.Find(At);
					for (int32 Each = 0; There && Each < There->Num(); ++Each)
					{
						const FDressing& Their = Dressing[(*There)[Each]];
						const bool bHeight = Mine.Bottom < Their.Stands.Top - SettleTouch && Their.Stands.Bottom < Mine.Top - SettleTouch;
						if (bHeight && (Stood == INDEX_NONE || (*There)[Each] < Stood) && DreamCitySettlePrivate::Meet(Mine.Base, Their.Stands.Base))
						{
							Stood = (*There)[Each];
						}
					}
				});
				// Else, a door's way: the nearest door or entry within SettleDoorClear of its base, as high as it stands give or take
				// a storey.
				int32 Way = INDEX_NONE;
				double Nearest = SettleDoorClear;
				if (Stood == INDEX_NONE)
				{
					CellsOf(Mine.Base.Box, [&](const FIntPoint& At)
					{
						const TArray<int32>* There = DoorCells.Find(At);
						for (int32 Each = 0; There && Each < There->Num(); ++Each)
						{
							const FDoorWay& Door = Doors[(*There)[Each]];
							const double Here = Off(Mine.Base, FVector2D(Door.At));
							if (FMath::Abs(Door.At.Z - Mine.Bottom) < 300.0 && (Here < Nearest || (Here == Nearest && Way != INDEX_NONE && (*There)[Each] < Way)))
							{
								Nearest = Here;
								Way = (*There)[Each];
							}
						}
					});
				}
				if (Stood == INDEX_NONE && Way == INDEX_NONE)
				{
					continue;
				}
				InstanceGone[Index] = true;
				Gone.Add(Instance.Instance);
				FDreamCitySettleCarried& Said = Report.Carried.AddDefaulted_GetRef();
				Said.Lot = Lots.IsValidIndex(Building) ? Lots[Building] : FDreamCityId();
				Said.Id = Instance.Instance;
				Said.At = Instance.Transform.GetLocation();
				Said.Other = Stood != INDEX_NONE ? Dressing[Stood].Id : Doors[Way].Id;
				Said.OtherSlot = Stood != INDEX_NONE ? Dressing[Stood].Slot : Doors[Way].Tag;
				Said.bDoor = Stood == INDEX_NONE;
				++Count;
			}
			if (Gone.IsEmpty())
			{
				continue;
			}
			// What its rule said for settling it goes with it.
			Output.Settles.RemoveAll([&Gone](const FDreamCityGrammarSettle& Settle) { return !Settle.bPoint && Gone.Contains(Settle.Of); });
			for (int32 Index = InstanceGone.Num() - 1; Index >= 0; --Index)
			{
				if (InstanceGone[Index])
				{
					Output.Instances.RemoveAt(Index);
				}
			}
		}
		return Count;
	}

	TArray<TArray<FVector2D>> SettleZoneGround(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityDressedStreet> Streets, const FDreamCitySettleZoneRule& Zone,
		const FDreamCitySettleInputs& Inputs)
	{
		return DreamCitySettlePrivate::ZoneRings(Layout, Streets, Zone.Zone, Zone.Margin, Zone.Reach, Inputs);
	}

	bool SettleStandsIn(const TConstArrayView<FVector2D> Ring, const TConstArrayView<FVector2D> Footprint)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Ring)
		{
			Box += Point;
		}
		return DreamCitySettlePrivate::StandsIn(Ring, Box, DreamCitySettlePrivate::FShape::Of(Footprint));
	}

	double SettleWalkTaken(const FVector2D& A, const FVector2D& B, const TConstArrayView<FVector2D> Footprint)
	{
		double In = 0.0;
		double Out = 0.0;
		return DreamCitySettlePrivate::Takes(A, B, DreamCitySettlePrivate::FShape::Of(Footprint), In, Out) ? (Out - In) * FVector2D::Distance(A, B) : 0.0;
	}
}
