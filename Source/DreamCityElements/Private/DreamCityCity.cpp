// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCity.h"

#include "Algo/AnyOf.h"
#include "Algo/BinarySearch.h"
#include "Algo/ForEach.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "DreamCityBlocks.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityLines.h"
#include "DreamCityLog.h"
#include "DreamCityNoise.h"
#include "DreamCityPCGRunner.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityStationHalls.h"
#include "DreamCityRoundabouts.h"
#include "DreamCityStationStairs.h"
#include "DreamCityThrough.h"
#include "DreamCityViaducts.h"
#include "DreamCityWalkways.h"
#include "DreamCityZoning.h"
#include "Hash/xxhash.h"
#include "Misc/Optional.h"
#include "Misc/ScopeExit.h"

namespace DreamCityCityPrivate
{
	/** A road round a block of lanes is the same road once junctions are merged where its ends lie within this of where they
	 *  were, cm: a merged junction stands between those it was merged from, well within it. */
	constexpr double MergedReach = 3000.0;

	double DistanceToPolyline(const FVector2D& Point, const TArray<FVector2D>& Line, const bool bClosed)
	{
		double Best = TNumericLimits<double>::Max();
		const int32 Segments = bClosed ? Line.Num() : Line.Num() - 1;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const FVector2D& A = Line[Index];
			const FVector2D& B = Line[(Index + 1) % Line.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Line.Num() == 1 ? FVector2D::Distance(Point, Line[0]) : Best;
	}

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return FMath::Abs(Sum * 0.5);
	}

	/** An open line is taken on this far past each end, along its first and last segments, cm, so it parts the plane. */
	constexpr double LineReach = 1.0e7;

	/** A line closes on itself where its last point is its first. */
	bool IsClosedLine(const TArray<FVector2D>& Line)
	{
		return Line.Num() >= 4 && Line[0].Equals(Line.Last(), 0.01);
	}

	/**
	 * Where a line through Point parallel to X crosses a polyline: whether it does west of Point (towards -X), and east
	 * of it. An open polyline is taken on past its ends.
	 */
	void CrossingsAlongX(const TArray<FVector2D>& Line, const bool bRing, const FVector2D& Point, bool& bWest, bool& bEast)
	{
		if (Line.Num() < 2)
		{
			return;
		}
		TArray<FVector2D> Points = Line;
		if (!bRing && !IsClosedLine(Line))
		{
			Points.Insert(Line[0] + (Line[0] - Line[1]).GetSafeNormal() * LineReach, 0);
			Points.Add(Line.Last() + (Line.Last() - Line[Line.Num() - 2]).GetSafeNormal() * LineReach);
		}
		const int32 Segments = bRing ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const FVector2D& A = Points[Index];
			const FVector2D& B = Points[(Index + 1) % Points.Num()];
			if ((A.Y > Point.Y) == (B.Y > Point.Y))
			{
				continue;
			}
			const double X = A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y);
			(X < Point.X ? bWest : bEast) = true;
		}
	}

	/** What a city's expressions measure: its noise field, its roads by class, its named lines and areas. */
	struct FMeasures
	{
		uint64 NoiseSeed = 0;
		TMap<FName, TArray<TArray<FVector2D>>> RoadsByClass;
		const TMap<FName, TArray<FVector2D>>* Areas = nullptr;
		const TMap<FName, TArray<TArray<FVector2D>>>* Lines = nullptr;
		const FDreamCityPaint* Paint = nullptr;

		/** The city's ground where it gives it as an expression, else null: what the streets on it stand on once they are
		 *  laid, which the streets as drawn do not yet. */
		const FDreamCityGroundField* Ground = nullptr;

		/** The streets on the ground as points at most HeightStep apart, by HeightCell square, with their heights -- the
		 *  ground's under them where the city gives it as an expression, else their own: what highest asks. */
		static constexpr double HeightCell = 5000.0;
		static constexpr double HeightStep = 2000.0;
		TMap<FIntPoint, TArray<FVector>> Heights;
		double LowestZ = 0;
		double HighestZ = 0;

		/** The city's centre and how far from it its farthest corner lies: what center asks. */
		FVector2D Centre = FVector2D::ZeroVector;
		double Reach = 0;

		void TakeRoads(const FDreamCityNetwork& Network)
		{
			RoadsByClass.Reset();
			Heights.Reset();
			LowestZ = TNumericLimits<double>::Max();
			HighestZ = TNumericLimits<double>::Lowest();
			for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
			{
				if (SubEdge.Width <= 0)
				{
					continue;
				}
				// How far a place is from a road is how far in plan, whatever its level: a raised freeway passes over it as
				// near as one on the ground. How high the streets are is the ground's.
				TArray<FVector2D>& Line = RoadsByClass.FindOrAdd(SubEdge.Class).AddDefaulted_GetRef();
				for (int32 Index = 0; Index < SubEdge.Points.Num(); ++Index)
				{
					const FVector& Point = SubEdge.Points[Index];
					Line.Add(FVector2D(Point));
					if (SubEdge.Layer != 0)
					{
						continue;
					}
					const FVector& Next = SubEdge.Points[FMath::Min(Index + 1, SubEdge.Points.Num() - 1)];
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(FVector2D(Point), FVector2D(Next)) / HeightStep));
					for (int32 Step = 0; Step < (Index + 1 < SubEdge.Points.Num() ? Steps : 1); ++Step)
					{
						FVector Sample = FMath::Lerp(Point, Next, static_cast<double>(Step) / Steps);
						if (Ground && Ground->IsSet())
						{
							Sample.Z = Ground->At(FVector2D(Sample));
						}
						Heights.FindOrAdd(FIntPoint(FMath::FloorToInt32(Sample.X / HeightCell), FMath::FloorToInt32(Sample.Y / HeightCell))).Add(Sample);
						LowestZ = FMath::Min(LowestZ, Sample.Z);
						HighestZ = FMath::Max(HighestZ, Sample.Z);
					}
				}
			}
		}

		/** The centre of the city's boundary, else of its streets, and the reach of the farthest of its points. */
		void TakeCentre(const FDreamCityDefinition& Definition)
		{
			TArray<FVector2D> Points;
			for (const FDreamCityRoad& Road : Definition.Roads)
			{
				if (Road.Kind == EDreamCityRoadKind::Boundary && Road.bClosed && Road.Points.Num() >= 3)
				{
					for (const FVector& Point : Road.Points)
					{
						Points.Add(FVector2D(Point));
					}
					Centre = DreamCityGeometry::Centroid(Points);
				}
			}
			if (Points.IsEmpty())
			{
				FBox2D Bounds(ForceInit);
				for (const TPair<FIntPoint, TArray<FVector>>& Cell : Heights)
				{
					for (const FVector& Point : Cell.Value)
					{
						Bounds += FVector2D(Point);
						Points.Add(FVector2D(Point));
					}
				}
				Centre = Bounds.bIsValid ? Bounds.GetCenter() : FVector2D::ZeroVector;
			}
			Reach = 0;
			for (const FVector2D& Point : Points)
			{
				Reach = FMath::Max(Reach, FVector2D::Distance(Point, Centre));
			}
		}

		/** The ground's height at Point, as the nearest point of a street on the ground has it, from 0 at the lowest to 1
		 *  at the highest; 0 on level ground. */
		double HighestAt(const FVector2D& Point) const
		{
			if (Heights.IsEmpty() || HighestZ - LowestZ < 1.0)
			{
				return 0.0;
			}
			const FIntPoint Cell(FMath::FloorToInt32(Point.X / HeightCell), FMath::FloorToInt32(Point.Y / HeightCell));
			double Best = TNumericLimits<double>::Max();
			double Z = LowestZ;
			for (int32 Ring = 0; Ring < 256; ++Ring)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					for (int32 Y = -Ring; Y <= Ring; ++Y)
					{
						if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring)
						{
							continue;
						}
						if (const TArray<FVector>* Samples = Heights.Find(Cell + FIntPoint(X, Y)))
						{
							for (const FVector& Sample : *Samples)
							{
								const double Distance = FVector2D::DistSquared(FVector2D(Sample), Point);
								if (Distance < Best)
								{
									Best = Distance;
									Z = Sample.Z;
								}
							}
						}
					}
				}
				// Nothing in a ring further out can be nearer than the nearest found once the ring's inside is past it.
				if (Best < TNumericLimits<double>::Max() && FMath::Square(Ring * HeightCell) > Best)
				{
					break;
				}
			}
			return (Z - LowestZ) / (HighestZ - LowestZ);
		}

		/** How near the city's centre Point is, from 0 at its farthest point to 1 at the centre. */
		double CenterAt(const FVector2D& Point) const
		{
			return Reach > 0 ? FMath::Clamp(1.0 - FVector2D::Distance(Point, Centre) / Reach, 0.0, 1.0) : 1.0;
		}

		/** The direction of the nearest segment of a road of that class, or of the named line or area, at Point; false
		 *  when there is none. */
		bool DirectionOf(const FName Name, const FVector2D& Point, FVector2D& OutDirection) const
		{
			double Best = TNumericLimits<double>::Max();
			// Of two segments of different lines as near -- two roads' ends at one junction, nearest it --, the one whose ends,
			// each pair taken in one order, come first: never the one the roads happen to be visited in first. Of one line's
			// own, the first along it, as its points give.
			int32 BestLine = INDEX_NONE;
			FVector2D BestLow = FVector2D::ZeroVector;
			FVector2D BestHigh = FVector2D::ZeroVector;
			const auto Before = [](const FVector2D& P, const FVector2D& Q) { return P.X != Q.X ? P.X < Q.X : P.Y < Q.Y; };
			const auto Look = [&Point, &Best, &OutDirection, &BestLine, &BestLow, &BestHigh, &Before](const TArray<FVector2D>& Line, const bool bClosed,
				const int32 LineIndex)
			{
				const int32 Segments = bClosed ? Line.Num() : Line.Num() - 1;
				for (int32 Index = 0; Index < Segments; ++Index)
				{
					const FVector2D& A = Line[Index];
					const FVector2D& B = Line[(Index + 1) % Line.Num()];
					const FVector2D Along = B - A;
					const double Length2 = Along.SizeSquared();
					if (Length2 <= 0)
					{
						continue;
					}
					const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0);
					const double Distance = FVector2D::DistSquared(Point, A + Along * T);
					const FVector2D Low = Before(A, B) ? A : B;
					const FVector2D High = Before(A, B) ? B : A;
					const bool bTieWon = Distance == Best && LineIndex != BestLine
						&& (Before(Low, BestLow) || (Low == BestLow && Before(High, BestHigh)));
					if (Distance < Best || bTieWon)
					{
						Best = Distance;
						OutDirection = Along.GetSafeNormal();
						BestLine = LineIndex;
						BestLow = Low;
						BestHigh = High;
					}
				}
			};
			if (const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr)
			{
				Look(*Area, true, -2);
			}
			const TArray<TArray<FVector2D>>* Named = Lines ? Lines->Find(Name) : nullptr;
			if (const TArray<TArray<FVector2D>>* Roads = Named ? Named : RoadsByClass.Find(Name))
			{
				for (int32 LineIndex = 0; LineIndex < Roads->Num(); ++LineIndex)
				{
					Look((*Roads)[LineIndex], false, LineIndex);
				}
			}
			return Best < TNumericLimits<double>::Max();
		}

		double DistanceTo(const FName Name, const FVector2D& Point) const
		{
			if (const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr)
			{
				return DistanceToPolyline(Point, *Area, true);
			}
			double Best = 1.0e12;
			const TArray<TArray<FVector2D>>* Named = Lines ? Lines->Find(Name) : nullptr;
			if (const TArray<TArray<FVector2D>>* Roads = Named ? Named : RoadsByClass.Find(Name))
			{
				for (const TArray<FVector2D>& Line : *Roads)
				{
					Best = FMath::Min(Best, DistanceToPolyline(Point, Line, false));
				}
			}
			return Best;
		}

		/** Inside the named area, or inside a named line that closes on itself. */
		bool Inside(const FName Name, const FVector2D& Point) const
		{
			if (const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr)
			{
				return Area->Num() >= 3 && InRing(*Area, Point);
			}
			bool bInside = false;
			if (const TArray<TArray<FVector2D>>* Named = Lines ? Lines->Find(Name) : nullptr)
			{
				for (const TArray<FVector2D>& Line : *Named)
				{
					bInside |= IsClosedLine(Line) && InRing(Line, Point);
				}
			}
			return bInside;
		}

		/** East of the named line or area: a line through the point parallel to X meets it to the west and not to the
		 *  east. West is the other way round. */
		bool Beside(const FName Name, const FVector2D& Point, const bool bEastOf) const
		{
			bool bWest = false;
			bool bEast = false;
			if (const TArray<FVector2D>* Area = Areas ? Areas->Find(Name) : nullptr)
			{
				CrossingsAlongX(*Area, true, Point, bWest, bEast);
			}
			else if (const TArray<TArray<FVector2D>>* Named = Lines ? Lines->Find(Name) : nullptr)
			{
				for (const TArray<FVector2D>& Line : *Named)
				{
					CrossingsAlongX(Line, false, Point, bWest, bEast);
				}
			}
			return bEastOf ? bWest && !bEast : bEast && !bWest;
		}
	};

	/** A place zoning asks an expression about: a block, a patch or a lot. */
	struct FHost final : IDreamCityExprHost
	{
		const FMeasures& City;
		FVector2D Position;
		double BlockArea = 0;
		const FDreamCityLot* Lot = nullptr;
		FDreamCityRandom Stream;

		/** The axis of the fill's frame a Turn or an Orient is asked for: what follow() turns from. */
		FVector2D FrameAxis = FVector2D(1, 0);

		/** The block asked about, where touches() measures from its shape: a region's Where. */
		const FDreamCityBlock* Shape = nullptr;

		/** How far the block's shape comes to a named thing at its nearest: its middle and every ReachStep along its rings.
		 *  A point inside a named area is no distance from it. */
		double ReachOf(const FName Name) const
		{
			constexpr double ReachStep = 500.0;
			const bool bArea = City.Areas && City.Areas->Contains(Name);
			const auto Measure = [this, Name, bArea](const FVector2D& Point)
			{
				return bArea && City.Inside(Name, Point) ? 0.0 : City.DistanceTo(Name, Point);
			};
			double Least = Measure(Position);
			const auto Along = [&Measure, &Least](const TArray<FVector2D>& Ring)
			{
				for (int32 Index = 0; Index < Ring.Num() && Least > 0.0; ++Index)
				{
					const FVector2D& A = Ring[Index];
					const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / ReachStep));
					for (int32 Step = 0; Step < Steps; ++Step)
					{
						Least = FMath::Min(Least, Measure(FMath::Lerp(A, B, double(Step) / Steps)));
					}
				}
			};
			for (const FDreamCityArea& Area : Shape->Shape)
			{
				Along(Area.Outer.Points);
				for (const FDreamCityRing& Hole : Area.Holes)
				{
					Along(Hole.Points);
				}
			}
			return Least;
		}

		FHost(const FMeasures& InCity, const FVector2D& InPosition, const double InBlockArea, const FDreamCityLot* InLot, const uint64 Seed)
			: City(InCity)
			, Position(InPosition)
			, BlockArea(InBlockArea)
			, Lot(InLot)
			, Stream(Seed)
		{
		}

		virtual double Leaf(const FDreamCityExprNode& Node, TFunctionRef<double(int32)> Arg) override
		{
			switch (Node.Op)
			{
			case EDreamCityExprOp::BlockValue:
				if (Node.Name == TEXT("area"))
				{
					return BlockArea;
				}
				return Node.Name == TEXT("x") ? Position.X : (Node.Name == TEXT("y") ? Position.Y : 0.0);
			case EDreamCityExprOp::LotValue:
				return Lot ? Lot->Values.FindRef(Node.Name) : 0.0;
			case EDreamCityExprOp::Noise:
			{
				const double Scale = Arg(Node.A);
				const double Octaves = Node.B != INDEX_NONE ? Arg(Node.B) : 1.0;
				const double Seed = Node.C != INDEX_NONE ? Arg(Node.C) : 0.0;
				const uint64 FieldSeed = Seed == 0 ? City.NoiseSeed : DreamCity::SeedFor(City.NoiseSeed, FString::Printf(TEXT("%lld"), static_cast<int64>(Seed)));
				return FDreamCityNoise(FieldSeed).Sample(Position, Scale, FMath::Max(1, FMath::RoundToInt32(Octaves)));
			}
			case EDreamCityExprOp::Distance:
				return City.DistanceTo(Node.Name, Position);
			case EDreamCityExprOp::Reach:
				return Shape ? ReachOf(Node.Name) : City.DistanceTo(Node.Name, Position);
			case EDreamCityExprOp::Inside:
				return City.Inside(Node.Name, Position) ? 1.0 : 0.0;
			case EDreamCityExprOp::East:
			case EDreamCityExprOp::West:
				return City.Beside(Node.Name, Position, Node.Op == EDreamCityExprOp::East) ? 1.0 : 0.0;
			case EDreamCityExprOp::Paint:
				return City.Paint ? City.Paint->Weight(Node.Name, Position) : 0.0;
			case EDreamCityExprOp::Highest:
				return City.HighestAt(Position);
			case EDreamCityExprOp::Center:
				return City.CenterAt(Position);
			case EDreamCityExprOp::Follow:
			{
				FVector2D Direction;
				if (!City.DirectionOf(Node.Name, Position, Direction))
				{
					return 0;
				}
				// A street runs both ways: the smaller of the two turns that bring the axis along it.
				double Turn = FMath::UnwindDegrees(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X) - FMath::Atan2(FrameAxis.Y, FrameAxis.X)));
				if (Turn > 90.0)
				{
					Turn -= 180.0;
				}
				else if (Turn <= -90.0)
				{
					Turn += 180.0;
				}
				return Turn;
			}
			default:
				return 0;
			}
		}

		virtual FDreamCityRandom& Random() override
		{
			return Stream;
		}
	};

	bool Holds(const TArray<FDreamCityExprNode>& Expressions, const int32 Where, FHost& Host)
	{
		return Where == INDEX_NONE || DreamCity::Evaluate(Expressions, Where, Host) != 0;
	}

	/** Inside a block's shape: within one of its parts and none of that part's holes. */
	bool InBlock(const FDreamCityBlock& Block, const FVector2D& Point)
	{
		for (const FDreamCityArea& Area : Block.Shape)
		{
			if (InRing(Area.Outer.Points, Point) && !Area.Holes.ContainsByPredicate([&Point](const FDreamCityRing& Hole) { return InRing(Hole.Points, Point); }))
			{
				return true;
			}
		}
		return false;
	}

	/** The block of Blocks most of Block's corners lie in, each pulled a tenth of the way to its centroid so none sits
	 *  on the road between two blocks. A block lying in another's hole is not in the other. */
	int32 ContainingBlock(const TArray<FDreamCityBlock>& Blocks, const FDreamCityBlock& Block)
	{
		if (Block.Shape.IsEmpty())
		{
			return INDEX_NONE;
		}
		TMap<int32, int32> Votes;
		for (const FVector2D& Corner : Block.Shape[0].Outer.Points)
		{
			const FVector2D Probe = Corner + (Block.Centroid - Corner) * 0.1;
			for (int32 Index = 0; Index < Blocks.Num(); ++Index)
			{
				if (InBlock(Blocks[Index], Probe))
				{
					++Votes.FindOrAdd(Index);
					break;
				}
			}
		}
		int32 Best = INDEX_NONE;
		int32 BestVotes = 0;
		for (const TPair<int32, int32>& Vote : Votes)
		{
			if (Vote.Value > BestVotes || (Vote.Value == BestVotes && Vote.Key < Best))
			{
				Best = Vote.Key;
				BestVotes = Vote.Value;
			}
		}
		return Best;
	}

	struct FPatchOf
	{
		FDreamCityPatch Patch;
		int32 Primary = INDEX_NONE;
		int32 District = INDEX_NONE;
	};

	using DreamCityGeometry::FPolygon;

	/** A landmark as the roads and lots round it see it: its footprint, grown by however far each has to keep. */
	/** A road a fill lays passes under a raised road, or over a sunken one, only where the two are this far apart in height:
	 *  4.5 m of headroom under a deck's slab, cm; and keeps this far off where they are nearer. */
	constexpr double UnderpassHeight = 570.0;

	/** How far a stair keeps from the line of a street a fill lays, cm: as one the .dct draws keeps from a street drawn. */
	constexpr double FootClear = 300.0;
	constexpr double UnderpassMargin = 300.0;

	/** A raised or sunken road is looked at this often along its length for where it comes near the ground, cm. */
	constexpr double UnderpassStep = 500.0;

	struct FKeepClear
	{
		/** A landmark's; nothing else's is asked for. */
		FDreamCityId Id;
		FPolygon Footprint;
		FBox2D Bounds = FBox2D(ForceInit);
		double Setback = 0;
		TMap<double, TArray<FPolygon>> Grown;

		const TArray<FPolygon>& GrownBy(const double Distance)
		{
			if (const TArray<FPolygon>* Found = Grown.Find(Distance))
			{
				return *Found;
			}
			return Grown.Add(Distance, Distance > 0 ? DreamCityGeometry::Offset({ Footprint }, Distance) : TArray<FPolygon>{ Footprint });
		}
	};

	/** How long a vertical curve rounds a change of grade on a raised or sunken road, cm for each unit the grade changes by
	 *  (10 m for each 1%); how short a curve is not drawn, cm; and how often a curve has a point, cm. */
	constexpr double CurvePerGrade = 100000.0;
	constexpr double LeastCurve = 100.0;
	constexpr double CurveStep = 500.0;

	/** A point on to a line, unless it lies where the line already ends: two curves that meet, end to beginning. */
	void AddCurvePoint(TArray<FVector>& Line, const FVector& Point)
	{
		if (Line.IsEmpty() || !FVector2D(Line.Last()).Equals(FVector2D(Point), 1.0))
		{
			Line.Add(Point);
		}
	}

	/**
	 * A raised or sunken road's line drawn with its grade changes rounded: each point between its ends where its grade
	 * changes is replaced by a vertical curve -- a parabola from the grade before to the grade after, CurvePerGrade long for
	 * each unit of change, but no longer than either stretch it joins, so two curves never meet -- a point every CurveStep
	 * along it, in plan where the line ran. Its ends keep their heights, so it meets what it meets where it was drawn to.
	 */
	TArray<FVector> RoundGrades(const TArray<FVector>& Points)
	{
		if (Points.Num() < 3)
		{
			return Points;
		}
		TArray<double> Stations = { 0.0 };
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Stations.Add(Stations.Last() + FVector::Dist2D(Points[Index - 1], Points[Index]));
		}
		TArray<FVector> Out = { Points[0] };
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			const double Before = Stations[Index] - Stations[Index - 1];
			const double After = Stations[Index + 1] - Stations[Index];
			if (Before < LeastCurve || After < LeastCurve)
			{
				AddCurvePoint(Out, Points[Index]);
				continue;
			}
			const double GradeIn = (Points[Index].Z - Points[Index - 1].Z) / Before;
			const double GradeOut = (Points[Index + 1].Z - Points[Index].Z) / After;
			const double Length = FMath::Min3(CurvePerGrade * FMath::Abs(GradeOut - GradeIn), Before, After);
			if (Length < LeastCurve)
			{
				AddCurvePoint(Out, Points[Index]);
				continue;
			}
			// From where the curve begins, Length / 2 before the point, to where it ends as far after: z = the point's + the
			// grade in times how far from the point + the change over twice the length times how far from the beginning squared.
			const auto Curve = [&](const double Station)
			{
				const double FromPoint = Station - Stations[Index];
				const double FromStart = Station - (Stations[Index] - Length * 0.5);
				return Points[Index].Z + GradeIn * FromPoint + (GradeOut - GradeIn) / (2.0 * Length) * FromStart * FromStart;
			};
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length * 0.5 / CurveStep));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const double Share = 1.0 - 0.5 * Length / Before * (1.0 - double(Step) / Steps);
				const FVector2D Plan = FMath::Lerp(FVector2D(Points[Index - 1]), FVector2D(Points[Index]), Share);
				AddCurvePoint(Out, FVector(Plan, Curve(Stations[Index] - 0.5 * Length * (1.0 - double(Step) / Steps))));
			}
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const double Share = 0.5 * Length / After * double(Step) / Steps;
				const FVector2D Plan = FMath::Lerp(FVector2D(Points[Index]), FVector2D(Points[Index + 1]), Share);
				AddCurvePoint(Out, FVector(Plan, Curve(Stations[Index] + 0.5 * Length * double(Step) / Steps)));
			}
		}
		AddCurvePoint(Out, Points.Last());
		return Out;
	}

	/** A grid squares to its block's main road where the block's axis runs further off it than this, radians; nearer, the
	 *  axis decides, as it would anyway, so a block whose roads run square keeps the grid it had. */
	constexpr double SquareSlack = UE_DOUBLE_PI / 12.0;

	/**
	 * How far to turn a grid from its block's axis for it to run square to the block's main road: of the directions the
	 * stretches of the block's roads run in, the one most of its frontage runs along or square to -- each stretch by its
	 * length and its width street line to street line, a way on foot by nothing, a road a hand bent or moved a junction of
	 * by its chord from junction to junction -- and 0 where the axis runs within SquareSlack of that already. A grid's
	 * streets then meet the road the block is on square, not slantwise.
	 */
	double SquareTurn(const FDreamCityBlock& Block, const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Streets, const FDreamCityFillFrame& Frame)
	{
		const FVector2D& Axis = Frame.Axis;
		// Of a block with a hole or of several parts, the roads along the outline of the part filled alone: a ring round a square
		// in it turns no grid round it, however large it grows.
		const bool bOutlineOnly = (Block.Shape.Num() > 1 || (Block.Shape.Num() == 1 && !Block.Shape[0].Holes.IsEmpty())) && Frame.Polygon.Num() >= 3;
		TArray<TPair<double, double>> Stretches;
		for (const FDreamCityBlockSide& Side : Block.Sides)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
			if (bOutlineOnly && Edge.Points.Num() >= 2)
			{
				const int32 Middle = (Edge.Points.Num() - 1) / 2;
				const FVector2D Probe = (FVector2D(Edge.Points[Middle]) + FVector2D(Edge.Points[Middle + 1])) * 0.5;
				if (DreamCityGeometry::ClosestOnPolyline(Probe, Frame.Polygon, /*bClosed=*/true).Distance > 10.0)
				{
					continue;
				}
			}
			const FDreamCityStreetClass* Class = Streets.Classes.Find(Edge.Class);
			const double Wide = Class && Class->bFoot ? 0.0 : Edge.Width + 2.0 * FMath::Max(Edge.Sidewalk, 0.0);
			// A road a hand bent, or whose junction a hand moved, runs for the block from its junction to its next: the stretches
			// the hand gave it are no way the block faces, and counted one by one turned the grid in it off the roads it had
			// met square.
			if (Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].bHeld && Edge.Points.Num() >= 2 && Wide > 0)
			{
				const FVector2D Chord(Edge.Points.Last() - Edge.Points[0]);
				if (!Chord.IsNearlyZero())
				{
					Stretches.Emplace(FMath::Atan2(Chord.Y, Chord.X), Chord.Size() * Wide);
				}
				continue;
			}
			for (int32 Index = 0; Index + 1 < Edge.Points.Num() && Wide > 0; ++Index)
			{
				const FVector2D Way(Edge.Points[Index + 1] - Edge.Points[Index]);
				if (!Way.IsNearlyZero())
				{
					Stretches.Emplace(FMath::Atan2(Way.Y, Way.X), Way.Size() * Wide);
				}
			}
		}
		// How much of the frontage runs along a direction or square to it: cos 4x is 1 along and square, -1 at 45 degrees.
		const auto Square = [&Stretches](const double Angle)
		{
			double Sum = 0;
			for (const TPair<double, double>& Stretch : Stretches)
			{
				Sum += Stretch.Value * FMath::Cos(4.0 * (Stretch.Key - Angle));
			}
			return Sum;
		};
		double Best = 0;
		double Most = TNumericLimits<double>::Lowest();
		for (const TPair<double, double>& Stretch : Stretches)
		{
			const double Here = Square(Stretch.Key);
			if (Here > Most)
			{
				Most = Here;
				Best = Stretch.Key;
			}
		}
		if (Stretches.IsEmpty() || Axis.IsNearlyZero())
		{
			return 0.0;
		}
		// From the axis to it, an eighth of a turn either way at most: a grid turned a quarter is the same grid.
		double Turn = FMath::Fmod(Best - FMath::Atan2(Axis.Y, Axis.X), UE_DOUBLE_HALF_PI);
		Turn += Turn > UE_DOUBLE_PI * 0.25 ? -UE_DOUBLE_HALF_PI : Turn < -UE_DOUBLE_PI * 0.25 ? UE_DOUBLE_HALF_PI : 0.0;
		return FMath::Abs(Turn) > SquareSlack ? Turn : 0.0;
	}

	/** What a block reserved under this name is, when it is open public ground the lots round it face: a plaza or a square is
	 *  paved, a park is green. A reservation under any other name is built by its grammar, and is no open ground. */
	bool OpenKindOfReservation(const FName Name, EDreamCityOpenKind& OutKind)
	{
		if (Name == TEXT("Plaza") || Name == TEXT("Square"))
		{
			OutKind = EDreamCityOpenKind::Plaza;
			return true;
		}
		if (Name == TEXT("Park"))
		{
			OutKind = EDreamCityOpenKind::Park;
			return true;
		}
		return false;
	}

	TArray<const TArray<FVector2D>*> RingsOf(const FPolygon& Polygon)
	{
		TArray<const TArray<FVector2D>*> Rings = { &Polygon.GetOuter().GetVertices() };
		for (const UE::Geometry::FPolygon2d& Hole : Polygon.GetHoles())
		{
			Rings.Add(&Hole.GetVertices());
		}
		return Rings;
	}

	/** Where segment A-B crosses segment C-D, as the fraction along A-B; false if it does not. */
	bool CrossingOn(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double& OutT)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = R.X * S.Y - R.Y * S.X;
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		const FVector2D AC = C - A;
		OutT = (AC.X * S.Y - AC.Y * S.X) / Denominator;
		const double U = (AC.X * R.Y - AC.Y * R.X) / Denominator;
		return OutT > 0 && OutT < 1 && U >= 0 && U <= 1;
	}

	/** The runs of a polyline outside every obstacle, or with bInside within one, in order along it; bTouched says
	 *  whether any obstacle cut or covered it at all. */
	TArray<TArray<FVector>> RunsOutside(const TArray<FVector>& Points, TConstArrayView<FPolygon> Obstacles, bool& bTouched, const bool bInside = false)
	{
		bTouched = false;
		const auto Blocked = [Obstacles](const FVector2D& Point)
		{
			for (const FPolygon& Obstacle : Obstacles)
			{
				if (DreamCityGeometry::PointInPolygon(Point, Obstacle))
				{
					return true;
				}
			}
			return false;
		};
		TArray<TArray<FVector>> Runs;
		int32 Current = INDEX_NONE;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector& A = Points[Index];
			const FVector& B = Points[Index + 1];
			TArray<double> Cuts = { 0.0, 1.0 };
			for (const FPolygon& Obstacle : Obstacles)
			{
				for (const TArray<FVector2D>* Ring : RingsOf(Obstacle))
				{
					for (int32 Edge = 0; Edge < Ring->Num(); ++Edge)
					{
						double T = 0;
						if (CrossingOn(FVector2D(A), FVector2D(B), (*Ring)[Edge], (*Ring)[(Edge + 1) % Ring->Num()], T))
						{
							Cuts.Add(T);
						}
					}
				}
			}
			Cuts.Sort();
			bTouched |= Cuts.Num() > 2;
			for (int32 Cut = 0; Cut + 1 < Cuts.Num(); ++Cut)
			{
				const double T0 = Cuts[Cut];
				const double T1 = Cuts[Cut + 1];
				if (T1 <= T0)
				{
					continue;
				}
				const bool bBlocked = Blocked(FVector2D(FMath::Lerp(A, B, (T0 + T1) * 0.5)));
				bTouched |= bBlocked;
				if (bBlocked != bInside)
				{
					Current = INDEX_NONE;
					continue;
				}
				if (Current == INDEX_NONE)
				{
					Current = Runs.AddDefaulted();
					Runs[Current].Add(T0 == 0 ? A : FMath::Lerp(A, B, T0));
				}
				Runs[Current].Add(T1 == 1 ? B : FMath::Lerp(A, B, T1));
			}
		}
		return Runs;
	}

	double PolylineLength(const TArray<FVector>& Points)
	{
		double Length = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
		}
		return Length;
	}

	/** The source of piece k of a road drawn by hand and cut at the boundary: 128-bit XXH3 of "<source>/edge/<k>". */
	FGuid PieceSource(const FGuid& Source, const int32 Piece)
	{
		const FTCHARToUTF8 Text(*FString::Printf(TEXT("%s/edge/%d"), *Source.ToString(EGuidFormats::Digits), Piece));
		const FXxHash128 Hash = FXxHash128::HashBuffer(Text.Get(), Text.Length());
		return FGuid(static_cast<uint32>(Hash.HashHigh >> 32), static_cast<uint32>(Hash.HashHigh), static_cast<uint32>(Hash.HashLow >> 32), static_cast<uint32>(Hash.HashLow));
	}

	/** A river or a lake, as the layout sees it: its water, and its shore -- the water grown by its bank. */
	struct FWaterShape
	{
		TArray<FPolygon> Wet;
		TArray<FPolygon> Shore;
		TArray<FName> Bridges;
	};

	/**
	 * Each river and lake made a shape, and its shore given to the network as closed Water roads, one per piece of
	 * shore: the first keeps the water's source, piece k after it is drawn from PieceSource(source, k).
	 */
	/** A length to a micron, the precision the city is laid out to. */
	double ToMicron(const double Length)
	{
		return FMath::RoundToDouble(Length * 1.0e4) / 1.0e4;
	}

	/**
	 * The definition with every point it draws with -- its roads', waters', walls', areas', lines', landmarks', decks' and
	 * rails' -- to a micron. Two points a hair apart are the same point: the booleans and the fusing that lay a city out
	 * turn on the last bits of their input, and a point moved by its last bit would cut a block's lots another way.
	 */
	FDreamCityDefinition SettledToMicron(const FDreamCityDefinition& Drawn)
	{
		FDreamCityDefinition Out = Drawn;
		const auto Settle2 = [](FVector2D& Point) { Point = FVector2D(ToMicron(Point.X), ToMicron(Point.Y)); };
		const auto Settle3 = [](FVector& Point) { Point = FVector(ToMicron(Point.X), ToMicron(Point.Y), ToMicron(Point.Z)); };
		for (FDreamCityRoad& Road : Out.Roads)
		{
			Algo::ForEach(Road.Points, Settle3);
		}
		for (FDreamCityWater& Water : Out.Waters)
		{
			Algo::ForEach(Water.Points, Settle3);
		}
		for (FDreamCityWall& Wall : Out.Walls)
		{
			Algo::ForEach(Wall.Points, Settle3);
		}
		for (TPair<FName, TArray<FVector2D>>& Area : Out.Areas)
		{
			Algo::ForEach(Area.Value, Settle2);
		}
		for (TPair<FName, TArray<TArray<FVector2D>>>& Line : Out.Lines)
		{
			for (TArray<FVector2D>& Points : Line.Value)
			{
				Algo::ForEach(Points, Settle2);
			}
		}
		for (FDreamCityLandmark& Landmark : Out.Landmarks)
		{
			Algo::ForEach(Landmark.Footprint, Settle2);
		}
		for (FDreamCityDeckDefinition& Deck : Out.Decks)
		{
			Algo::ForEach(Deck.Outline, Settle2);
		}
		for (FDreamCityRailLine& Rail : Out.Rails)
		{
			Algo::ForEach(Rail.Points, Settle3);
		}
		return Out;
	}

	TArray<FWaterShape> LayWater(const FDreamCityDefinition& Definition, TArray<FDreamCityRoad>& Roads)
	{
		TArray<FWaterShape> Shapes;
		for (const FDreamCityWater& Water : Definition.Waters)
		{
			if (Water.Points.Num() < (Water.bClosed ? 3 : 2))
			{
				continue;
			}
			TArray<FVector2D> Line;
			double Height = 0;
			for (const FVector& Point : Water.Points)
			{
				Line.Add(FVector2D(Point));
				Height += Point.Z / Water.Points.Num();
			}
			FWaterShape& Shape = Shapes.AddDefaulted_GetRef();
			const double Half = FMath::Max(Water.Width, 100.0) * 0.5;
			Shape.Wet = Water.bClosed ? DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Line) }) : DreamCityGeometry::Buffer(Line, false, Half);
			// A river's shore is its line buffered once, out to its bank: the water's outline offset again would turn each
			// step of its rounded ends into a corner of its own, which ones turning on the last bit of where it was drawn.
			Shape.Shore = Water.Bank <= 0 ? Shape.Wet
				: Water.bClosed ? DreamCityGeometry::Union(DreamCityGeometry::Offset(Shape.Wet, Water.Bank))
				: DreamCityGeometry::Buffer(Line, false, Half + Water.Bank);
			Shape.Bridges = Water.Bridges;
			for (int32 Piece = 0; Piece < Shape.Shore.Num(); ++Piece)
			{
				FDreamCityRoad& Shore = Roads.AddDefaulted_GetRef();
				Shore.Kind = EDreamCityRoadKind::Water;
				Shore.bClosed = true;
				Shore.Source = Piece == 0 ? Water.Source : PieceSource(Water.Source, Piece);
				for (const FVector2D& Point : Shape.Shore[Piece].GetOuter().GetVertices())
				{
					Shore.Points.Add(FVector(Point, Height));
				}
			}
		}
		return Shapes;
	}

	/** A town wall, as the layout sees it. */
	struct FWallShape
	{
		const FDreamCityWall* Wall = nullptr;

		/** Its middle, without points closer than a centimetre, and the height it stands at. */
		TArray<FVector2D> Line;
		double BaseZ = 0;

		/** One four-sided piece per segment of its middle, mitred where segments meet: Segments[i] runs from Line[i]. */
		TArray<FPolygon> Segments;

		/** The wall itself: its segments together. */
		TArray<FPolygon> Band;
	};

	/** Where the side of a wall's middle Side (1 its left in X/Y terms, -1 its right) runs past point Index: the
	 *  segments' sides mitred where they meet, no further out than four half widths; square at an open end. */
	FVector2D WallCorner(const TArray<FVector2D>& Line, const bool bClosed, const int32 Index, const double Half, const double Side)
	{
		const int32 Count = Line.Num();
		const bool bBefore = bClosed || Index > 0;
		const bool bAfter = bClosed || Index < Count - 1;
		const auto Normal = [](const FVector2D& Along) { return FVector2D(-Along.Y, Along.X); };
		const FVector2D Before = bBefore ? Normal((Line[Index] - Line[(Index - 1 + Count) % Count]).GetSafeNormal()) : FVector2D::ZeroVector;
		const FVector2D After = bAfter ? Normal((Line[(Index + 1) % Count] - Line[Index]).GetSafeNormal()) : FVector2D::ZeroVector;
		if (!bBefore || !bAfter)
		{
			return Line[Index] + (bBefore ? Before : After) * Half * Side;
		}
		const FVector2D Mitre = (Before + After).GetSafeNormal();
		const double Cos = FVector2D::DotProduct(Mitre, After);
		const double Reach = Cos > 0.25 ? Half / Cos : Half * 4.0;
		return Line[Index] + (Mitre.IsNearlyZero() ? After : Mitre) * Reach * Side;
	}

	/**
	 * Each town wall made a shape, and its faces given to the network as closed Wall roads, the outer faces wound
	 * counter-clockwise and the inner ones clockwise: the first keeps the wall's source, face k after it is drawn from
	 * PieceSource(source, k).
	 */
	TArray<FWallShape> LayWalls(const FDreamCityDefinition& Definition, TArray<FDreamCityRoad>& Roads)
	{
		TArray<FWallShape> Shapes;
		for (const FDreamCityWall& Wall : Definition.Walls)
		{
			FWallShape Shape;
			Shape.Wall = &Wall;
			for (const FVector& Point : Wall.Points)
			{
				if (Shape.Line.IsEmpty() || FVector2D::Distance(Shape.Line.Last(), FVector2D(Point)) > 1.0)
				{
					Shape.Line.Add(FVector2D(Point));
				}
				Shape.BaseZ += Point.Z / Wall.Points.Num();
			}
			if (Wall.bClosed && Shape.Line.Num() > 1 && FVector2D::Distance(Shape.Line[0], Shape.Line.Last()) <= 1.0)
			{
				Shape.Line.Pop();
			}
			if (Shape.Line.Num() < (Wall.bClosed ? 3 : 2) || Wall.Width <= 0)
			{
				continue;
			}
			const double Half = Wall.Width * 0.5;
			const int32 Count = Shape.Line.Num();
			for (int32 Index = 0; Index < (Wall.bClosed ? Count : Count - 1); ++Index)
			{
				const int32 Next = (Index + 1) % Count;
				TArray<FVector2D> Quad = { WallCorner(Shape.Line, Wall.bClosed, Index, Half, -1.0), WallCorner(Shape.Line, Wall.bClosed, Next, Half, -1.0),
					WallCorner(Shape.Line, Wall.bClosed, Next, Half, 1.0), WallCorner(Shape.Line, Wall.bClosed, Index, Half, 1.0) };
				if (DreamCityGeometry::SignedArea(Quad) < 0)
				{
					Algo::Reverse(Quad);
				}
				Shape.Segments.Add(DreamCityGeometry::RingPolygon(Quad));
			}
			Shape.Band = DreamCityGeometry::Union(Shape.Segments);
			int32 Face = 0;
			for (const FPolygon& Piece : Shape.Band)
			{
				for (const TArray<FVector2D>* Ring : RingsOf(Piece))
				{
					const bool bOuter = Ring == &Piece.GetOuter().GetVertices();
					TArray<FVector2D> Wound = *Ring;
					if ((DreamCityGeometry::SignedArea(Wound) > 0) != bOuter)
					{
						Algo::Reverse(Wound);
					}
					FDreamCityRoad& Road = Roads.AddDefaulted_GetRef();
					Road.Kind = EDreamCityRoadKind::Wall;
					Road.bClosed = true;
					Road.Source = Face == 0 ? Wall.Source : PieceSource(Wall.Source, Face);
					for (const FVector2D& Point : Wound)
					{
						Road.Points.Add(FVector(Point, Shape.BaseZ));
					}
					++Face;
				}
			}
			Shapes.Add(MoveTemp(Shape));
		}
		return Shapes;
	}

	/**
	 * Roads drawn by hand end at the city's boundary, at the bank of water they do not bridge and at a wall they have
	 * no gate in: on the ground layer, what lies past the one or within the others is cut away. A road that leaves and
	 * comes back is several roads: the first piece inside keeps the road's source, piece k after it is drawn from
	 * PieceSource(source, k), so all stay roads drawn by hand. Raised and sunken roads -- a bridge out to the mainland
	 * -- are left whole. A road with nothing left is left out, and said (DCT5304).
	 */
	void CutAtBoundary(TArray<FDreamCityRoad>& Roads, TConstArrayView<FWaterShape> Waters, TConstArrayView<FWallShape> Walls, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		TArray<FPolygon> Inside;
		FBox2D Frame(ForceInit);
		for (const FDreamCityRoad& Road : Roads)
		{
			for (const FVector& Point : Road.Points)
			{
				Frame += FVector2D(Point);
			}
			if (Road.Kind == EDreamCityRoadKind::Boundary && Road.bClosed && Road.Points.Num() >= 3)
			{
				TArray<FVector2D> Ring;
				for (const FVector& Point : Road.Points)
				{
					Ring.Add(FVector2D(Point));
				}
				Inside.Add(DreamCityGeometry::RingPolygon(Ring));
			}
		}
		if ((Inside.IsEmpty() && Waters.IsEmpty() && Walls.IsEmpty()) || !Frame.bIsValid)
		{
			return;
		}
		Frame = Frame.ExpandBy(1000.0);
		const TArray<FPolygon> Outside = Inside.IsEmpty() ? TArray<FPolygon>()
			: DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon({ Frame.Min, FVector2D(Frame.Max.X, Frame.Min.Y), Frame.Max, FVector2D(Frame.Min.X, Frame.Max.Y) }) }, Inside);

		TArray<FDreamCityRoad> Cut;
		for (FDreamCityRoad& Road : Roads)
		{
			if (Road.Kind != EDreamCityRoadKind::Road || Road.Layer != 0 || Road.ParentEdge.IsValid() || Road.bClosed)
			{
				Cut.Add(MoveTemp(Road));
				continue;
			}
			TArray<FPolygon> Obstacles = Outside;
			for (const FWaterShape& Water : Waters)
			{
				if (!Water.Bridges.Contains(Road.Class))
				{
					Obstacles.Append(Water.Shore);
				}
			}
			for (const FWallShape& Wall : Walls)
			{
				if (!Wall.Wall->Gates.Contains(Road.Class))
				{
					Obstacles.Append(Wall.Band);
				}
			}
			bool bTouched = false;
			const TArray<TArray<FVector>> Runs = RunsOutside(Road.Points, Obstacles, bTouched);
			if (!bTouched)
			{
				Cut.Add(MoveTemp(Road));
				continue;
			}
			int32 Kept = 0;
			for (const TArray<FVector>& Run : Runs)
			{
				if (Run.Num() < 2 || PolylineLength(Run) < 100.0)
				{
					continue;
				}
				FDreamCityRoad& Piece = Cut.Add_GetRef(Road);
				Piece.Points = Run;
				if (Kept > 0)
				{
					Piece.Source = PieceSource(Road.Source, Kept);
				}
				++Kept;
			}
			if (Kept == 0)
			{
				FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
				Diagnostic.Code = TEXT("DCT5304");
				Diagnostic.Message = FString::Printf(TEXT("a road of class %s lies wholly outside the city's boundary, or in water it does not bridge or a wall it has no gate in, and was left out"), *Road.Class.ToString());
				Diagnostic.Ids = { DreamCityIds::ParentEdge(DreamCityIds::Source(Road.Source, false).Id, false).Id };
			}
		}
		Roads = MoveTemp(Cut);
	}

	/** A gate as it is found: the gate, its recipe, its wall, and the opening the road leaves in the wall. */
	struct FGateFound
	{
		FDreamCityGate Gate;
		FString Recipe;
		int32 Wall = INDEX_NONE;
		FPolygon Opening;

		/** Its footprint a metre deeper either side, to cut it cleanly out of the wall's stretches. */
		FPolygon Cut;
	};

	/** The point halfway along a polyline. */
	FVector HalfwayAlong(const TArray<FVector>& Points)
	{
		const double Half = PolylineLength(Points) * 0.5;
		double Walked = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double Length = FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
			if (Walked + Length >= Half && Length > 0)
			{
				return FMath::Lerp(Points[Index - 1], Points[Index], (Half - Walked) / Length);
			}
			Walked += Length;
		}
		return Points.Last();
	}

	/** A rectangle about a middle, Length along Along and Depth across it, counter-clockwise from the start of the side
	 *  Across points to. */
	TArray<FVector2D> RectangleAbout(const FVector2D& Middle, const FVector2D& Along, const FVector2D& Across, const double Length, const double Depth)
	{
		TArray<FVector2D> Ring = { Middle + Across * Depth * 0.5 - Along * Length * 0.5, Middle + Across * Depth * 0.5 + Along * Length * 0.5,
			Middle - Across * Depth * 0.5 + Along * Length * 0.5, Middle - Across * Depth * 0.5 - Along * Length * 0.5 };
		if (DreamCityGeometry::SignedArea(Ring) < 0)
		{
			Ring = { Ring[1], Ring[0], Ring[3], Ring[2] };
		}
		return Ring;
	}

	/**
	 * Where roads drawn by hand pass through the walls that have gates for their classes: every run of such a road
	 * between a wall's faces is a gate, gate k of that road through that wall counted along the road. Its gatehouse
	 * stands across the road's crossing of the wall's middle, the wall's width deep and as long as the road's width and
	 * sidewalks and a tower of half again the wall's width either side; the opening is the road's width and sidewalks,
	 * through the wall and a wall's width past either face.
	 */
	TArray<FGateFound> FindGates(const FDreamCityId& City, TConstArrayView<FDreamCityRoad> Roads, TConstArrayView<FWallShape> Walls, const bool bRecordRecipes)
	{
		TArray<FGateFound> Found;
		for (const FDreamCityRoad& Road : Roads)
		{
			if (Road.Kind != EDreamCityRoadKind::Road || Road.Layer != 0 || Road.ParentEdge.IsValid() || Road.Points.Num() < 2)
			{
				continue;
			}
			const FDreamCityId Edge = DreamCityIds::ParentEdge(DreamCityIds::Source(Road.Source, false).Id, false).Id;
			TArray<FVector> Points = Road.Points;
			if (Road.bClosed)
			{
				Points.Add(Road.Points[0]);
			}
			for (int32 WallIndex = 0; WallIndex < Walls.Num(); ++WallIndex)
			{
				const FWallShape& Wall = Walls[WallIndex];
				if (!Wall.Wall->Gates.Contains(Road.Class))
				{
					continue;
				}
				bool bTouched = false;
				const TArray<TArray<FVector>> Runs = RunsOutside(Points, Wall.Band, bTouched, /*bInside=*/true);
				for (int32 Ordinal = 0; Ordinal < Runs.Num(); ++Ordinal)
				{
					const TArray<FVector>& Run = Runs[Ordinal];
					if (Run.Num() < 2)
					{
						continue;
					}
					const FVector Middle = HalfwayAlong(Run);
					const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(Middle), Wall.Line, Wall.Wall->bClosed);
					const int32 Count = Wall.Line.Num();
					const int32 Segment = FMath::Max(Hit.Segment, 0);
					const FVector2D Tangent = (Wall.Line[(Segment + 1) % Count] - Wall.Line[Segment]).GetSafeNormal();
					FVector2D Outward(-Tangent.Y, Tangent.X);
					if (Wall.Wall->bClosed && DreamCityGeometry::PointInRing(FVector2D(Middle) + Outward * Wall.Wall->Width, Wall.Line))
					{
						Outward = -Outward;
					}

					FGateFound& Gate = Found.AddDefaulted_GetRef();
					Gate.Wall = WallIndex;
					Gate.Gate.Id = DreamCity::GateId(City, Wall.Wall->Source, Edge, Ordinal, bRecordRecipes, &Gate.Recipe);
					Gate.Gate.Wall = Wall.Wall->Name;
					Gate.Gate.Road = Edge;
					Gate.Gate.Ordinal = Ordinal;
					Gate.Gate.Position = Middle;
					Gate.Gate.Outward = Outward;
					Gate.Gate.Opening = Road.Width + 2.0 * Road.Sidewalk;
					Gate.Gate.Footprint = RectangleAbout(FVector2D(Middle), FVector2D(-Outward.Y, Outward.X), Outward,
						Gate.Gate.Opening + 3.0 * Wall.Wall->Width, Wall.Wall->Width);
					Gate.Cut = DreamCityGeometry::RingPolygon(RectangleAbout(FVector2D(Middle), FVector2D(-Outward.Y, Outward.X), Outward, Gate.Gate.Opening + 3.0 * Wall.Wall->Width,
						Wall.Wall->Width + 200.0));
					const FVector2D Through = (FVector2D(Run.Last()) - FVector2D(Run[0])).GetSafeNormal();
					const double Across = FVector2D::Distance(FVector2D(Run[0]), FVector2D(Run.Last())) + 2.0 * Wall.Wall->Width;
					Gate.Opening = DreamCityGeometry::RingPolygon(RectangleAbout((FVector2D(Run[0]) + FVector2D(Run.Last())) * 0.5, FVector2D(-Through.Y, Through.X), Through,
						Gate.Gate.Opening, Across));
				}
			}
		}
		Found.Sort([](const FGateFound& A, const FGateFound& B) { return A.Gate.Id < B.Gate.Id; });
		return Found;
	}

	/** A tower on a town wall: its square, and which way is out of the town where it stands. */
	struct FWallTower
	{
		/** Counted along the wall from its start, before the gatehouses take any: its identity's k. */
		int32 Ordinal = 0;
		TArray<FVector2D> Square;
		FVector2D Outward = FVector2D::ZeroVector;
	};

	/**
	 * A town wall's towers: one at each corner where its middle turns by 30 degrees or more and at each end of an open
	 * wall, and along each run between two of them as many as its length takes at the spacing the run draws, evenly
	 * spaced; a closed wall with no corner is one run round it from its first point. Each is a square a wall's width and
	 * a half across, along the wall, or along the corner's bisector; none stands in a gatehouse.
	 */
	TArray<FWallTower> PlaceTowers(const FWallShape& Shape, const TArray<FPolygon>& Gatehouses, const uint64 Seed)
	{
		const FDreamCityWall& Wall = *Shape.Wall;
		const TArray<FVector2D>& Line = Shape.Line;
		const int32 Count = Line.Num();
		TArray<FWallTower> Towers;
		if (Wall.TowerSpacingMax <= 0 || Count < 2)
		{
			return Towers;
		}
		const bool bClosed = Wall.bClosed;
		const int32 Segments = bClosed ? Count : Count - 1;
		TArray<double> At = { 0.0 };
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			At.Add(At.Last() + FVector2D::Distance(Line[Segment], Line[(Segment + 1) % Count]));
		}
		const double Length = At.Last();
		const double Side = Wall.Width * 1.5;

		// Where along the middle: the corners, then the runs between them.
		TArray<double> Corners;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!bClosed && (Index == 0 || Index == Count - 1))
			{
				Corners.Add(At[Index]);
				continue;
			}
			const FVector2D In = (Line[Index] - Line[(Index - 1 + Count) % Count]).GetSafeNormal();
			const FVector2D Out = (Line[(Index + 1) % Count] - Line[Index]).GetSafeNormal();
			if (FVector2D::DotProduct(In, Out) < FMath::Cos(FMath::DegreesToRadians(30.0)))
			{
				Corners.Add(At[Index]);
			}
		}
		TArray<double> Places = Corners;
		const bool bRound = Corners.IsEmpty();
		const int32 Runs = bRound ? 1 : (bClosed ? Corners.Num() : Corners.Num() - 1);
		for (int32 Run = 0; Run < Runs; ++Run)
		{
			const double From = bRound ? 0.0 : Corners[Run];
			const double To = bRound ? Length : (Run + 1 < Corners.Num() ? Corners[Run + 1] : Corners[0] + Length);
			FDreamCityRandom Random(DreamCity::SeedFor(Seed, FString::Printf(TEXT("tower/%d"), Run)));
			const double Spacing = FMath::Lerp(Wall.TowerSpacingMin, Wall.TowerSpacingMax, Random.Fraction());
			const int32 Gaps = FMath::Max(1, FMath::RoundToInt32((To - From) / FMath::Max(Spacing, 1.0)));
			for (int32 Gap = bRound ? 0 : 1; Gap < Gaps; ++Gap)
			{
				Places.Add(FMath::Fmod(From + (To - From) * Gap / Gaps, Length + UE_DOUBLE_KINDA_SMALL_NUMBER));
			}
		}
		Places.Sort();

		for (int32 Ordinal = 0; Ordinal < Places.Num(); ++Ordinal)
		{
			// The segment it stands on, and the way along the wall there: the corner's bisector at a corner.
			const double Place = Places[Ordinal];
			int32 Segment = 0;
			while (Segment + 1 < Segments && At[Segment + 1] <= Place)
			{
				++Segment;
			}
			const FVector2D& A = Line[Segment];
			const FVector2D& B = Line[(Segment + 1) % Count];
			const double SegmentLength = At[Segment + 1] - At[Segment];
			const FVector2D Centre = SegmentLength > 0 ? FMath::Lerp(A, B, (Place - At[Segment]) / SegmentLength) : A;
			FVector2D Along = (B - A).GetSafeNormal();
			const int32 Point = Place - At[Segment] < 1.0 ? Segment : (At[Segment + 1] - Place < 1.0 ? (Segment + 1) % Count : INDEX_NONE);
			if (Point != INDEX_NONE && (bClosed || (Point > 0 && Point < Count - 1)))
			{
				const FVector2D In = (Line[Point] - Line[(Point - 1 + Count) % Count]).GetSafeNormal();
				const FVector2D Out = (Line[(Point + 1) % Count] - Line[Point]).GetSafeNormal();
				Along = (In + Out).IsNearlyZero() ? Out : (In + Out).GetSafeNormal();
			}
			const FVector2D Across(-Along.Y, Along.X);
			FWallTower Tower;
			Tower.Ordinal = Ordinal;
			const double Half = Side * 0.5;
			Tower.Square = { Centre - Along * Half - Across * Half, Centre + Along * Half - Across * Half, Centre + Along * Half + Across * Half, Centre - Along * Half + Across * Half };
			if (!Gatehouses.IsEmpty() && !DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Tower.Square) }, Gatehouses).IsEmpty())
			{
				continue;
			}
			Tower.Outward = Across;
			if (bClosed && DreamCityGeometry::PointInRing(Centre + Across * Wall.Width, Line))
			{
				Tower.Outward = -Across;
			}
			Towers.Add(MoveTemp(Tower));
		}
		return Towers;
	}

	/**
	 * A lot on a town wall: a stretch of it, a gatehouse or a tower. Its edges facing out of the town are Front, those
	 * facing in Back, the rest Side, and it starts at its longest front edge; it stands in no block.
	 */
	FDreamCityLot WallLot(const FDreamCityId& Id, TArray<FVector2D> Ring, const FVector2D& Outward, const double Depth, const double BaseZ, const uint64 SeedRoot)
	{
		if (DreamCityGeometry::SignedArea(Ring) < 0)
		{
			Algo::Reverse(Ring);
		}
		const int32 Count = Ring.Num();
		TArray<EDreamCityEdgeCategory> Categories;
		int32 Anchor = INDEX_NONE;
		double Frontage = 0;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FVector2D& A = Ring[Edge];
			const FVector2D& B = Ring[(Edge + 1) % Count];
			const FVector2D Along = (B - A).GetSafeNormal();
			const double Facing = FVector2D::DotProduct(FVector2D(Along.Y, -Along.X), Outward);
			Categories.Add(Facing > 0.7 ? EDreamCityEdgeCategory::Front : Facing < -0.7 ? EDreamCityEdgeCategory::Back : EDreamCityEdgeCategory::Side);
			const double Length = FVector2D::Distance(A, B);
			if (Categories.Last() == EDreamCityEdgeCategory::Front && Length > Frontage + 1.0)
			{
				Anchor = Edge;
				Frontage = Length;
			}
		}
		if (Anchor == INDEX_NONE)
		{
			Anchor = FMath::Max(Ring.IndexOfByKey(DreamCityGeometry::StartAtSmallestVertex(Ring)[0]), 0);
		}
		FDreamCityLot Lot;
		Lot.Id = Id;
		Lot.Seed = DreamCity::SeedFor(SeedRoot, Id);
		Lot.BaseZ = BaseZ;
		for (int32 Step = 0; Step < Count; ++Step)
		{
			Lot.Polygon.Add(Ring[(Anchor + Step) % Count]);
			Lot.Edges.AddDefaulted_GetRef().Category = Categories[(Anchor + Step) % Count];
		}
		Lot.Values.Add(DreamCity::LotValues::Area, DreamCityGeometry::SignedArea(Lot.Polygon));
		Lot.Values.Add(DreamCity::LotValues::Frontage, Frontage);
		Lot.Values.Add(DreamCity::LotValues::Depth, Depth);
		Lot.Values.Add(DreamCity::LotValues::Corner, 0.0);
		return Lot;
	}

	/**
	 * A road a fill laid, less the stretches given (as parameters along it, see FDreamCityParentEdge::Points). The
	 * first piece left keeps the road's identity; piece k after it is H(Edge, road, "merge", k).
	 */
	TArray<FDreamCityRoad> DropStretches(const FDreamCityRoad& Road, TArray<TPair<double, double>> Stretches, const bool bRecordRecipes)
	{
		const double End = Road.Points.Num() - 1;
		Stretches.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		TArray<TPair<double, double>> Kept;
		double From = 0;
		for (const TPair<double, double>& Stretch : Stretches)
		{
			const double Low = FMath::Min(Stretch.Key, Stretch.Value);
			const double High = FMath::Max(Stretch.Key, Stretch.Value);
			if (Low > From)
			{
				Kept.Emplace(From, Low);
			}
			From = FMath::Max(From, High);
		}
		if (From < End)
		{
			Kept.Emplace(From, End);
		}
		TArray<FDreamCityRoad> Pieces;
		for (int32 Piece = 0; Piece < Kept.Num(); ++Piece)
		{
			const double Low = Kept[Piece].Key;
			const double High = Kept[Piece].Value;
			TArray<FVector> Points = { DreamCityGeometry::PointAtParam(Road.Points, false, Low) };
			for (int32 Index = FMath::FloorToInt32(Low) + 1; Index < High; ++Index)
			{
				Points.Add(Road.Points[Index]);
			}
			Points.Add(DreamCityGeometry::PointAtParam(Road.Points, false, High));
			if (PolylineLength(Points) < 100.0)
			{
				continue;
			}
			FDreamCityRoad& Out = Pieces.Add_GetRef(Road);
			Out.Points = MoveTemp(Points);
			if (Piece > 0)
			{
				FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Road.ParentEdge, bRecordRecipes);
				Builder.Text(TEXT("merge")).Int(Piece);
				Out.ParentEdge = Builder.Build();
				Out.ParentRecipe = Builder.Recipe();
			}
		}
		return Pieces;
	}

	/** Stretches of the roads fills laid that are to go: by the road's index, each as parameters along it. */
	using FRoadDrops = TMap<int32, TArray<TPair<double, double>>>;

	/**
	 * Blocks of a district that came out with no lot -- paved over by their streets, or too small to cut -- each give
	 * up one side a fill laid, so they join a neighbour: the side of the lowest class, the longest of those -- never a small
	 * road a hand drew new (FDreamCityRoad::bDrawnNew). Blocks a landmark stands in keep theirs, and so do those under a
	 * deck, their ground left open for its columns and the people under it -- a megastructure's, whose streets run under its
	 * podium. The sides given up go into Drops.
	 */
	void UnbuiltBlockDrops(const FDreamCityLayout& Layout, const TArray<int32>& DistrictOfBlock, const TArray<FDreamCityRoad>& Roads, TFunctionRef<int32(FName)> RankOf,
		TConstArrayView<FKeepClear> Clears, TConstArrayView<FDreamCityDeck> Decks, FRoadDrops& Drops)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		TArray<int32> LotsPerBlock;
		LotsPerBlock.SetNumZeroed(Layout.Blocks.Num());
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			if (Block != INDEX_NONE)
			{
				++LotsPerBlock[Block];
			}
		}
		for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
		{
			const FDreamCityBlock& Block = Layout.Blocks[Index];
			if (LotsPerBlock[Index] > 0 || !DistrictOfBlock.IsValidIndex(Index) || DistrictOfBlock[Index] == INDEX_NONE)
			{
				continue;
			}
			FBox2D Bounds(ForceInit);
			for (const FDreamCityArea& Area : Block.Shape)
			{
				Bounds += FBox2D(Area.Outer.Points);
			}
			if (Algo::AnyOf(Clears, [&Bounds](const FKeepClear& Clear) { return Bounds.Intersect(Clear.Bounds.ExpandBy(Clear.Setback)); })
				|| Algo::AnyOf(Decks, [&Block](const FDreamCityDeck& Deck) { return Deck.Outline.Num() >= 3 && DreamCityGeometry::PointInRing(Block.Centroid, Deck.Outline); }))
			{
				continue;
			}
			int32 Best = INDEX_NONE;
			int32 BestRank = 0;
			double BestLength = 0;
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				if (Block.Spikes.Contains(Side.SubEdge) || !Network.SubEdges.IsValidIndex(Side.SubEdge))
				{
					continue;
				}
				const FDreamCitySubEdge& SubEdge = Network.SubEdges[Side.SubEdge];
				const FDreamCityParentEdge& Parent = Network.ParentEdges[SubEdge.ParentIndex];
				if (Parent.Kind != EDreamCityRoadKind::Road || !Roads.IsValidIndex(Parent.Road) || !Roads[Parent.Road].ParentEdge.IsValid() || Roads[Parent.Road].bDrawnNew)
				{
					continue;
				}
				const int32 Rank = RankOf(Parent.Class);
				const double Length = PolylineLength(SubEdge.Points);
				if (Best == INDEX_NONE || Rank < BestRank || (Rank == BestRank && (Length > BestLength || (Length == BestLength && SubEdge.Id < Network.SubEdges[Best].Id))))
				{
					Best = Side.SubEdge;
					BestRank = Rank;
					BestLength = Length;
				}
			}
			if (Best != INDEX_NONE)
			{
				const FDreamCitySubEdge& SubEdge = Network.SubEdges[Best];
				Drops.FindOrAdd(Network.ParentEdges[SubEdge.ParentIndex].Road).AddUnique(TPair<double, double>(SubEdge.StartParam, SubEdge.EndParam));
			}
		}
	}

	/**
	 * Dead ends a fill laid that their junction would pave over: the last stretch of a laid road, from a node where
	 * other roads meet it to where none does -- its loose end, or where a landmark, a wall, a shore or the edge of the
	 * land stopped it -- shorter than the junction there needs of it, face and crossing. The junction's face takes all of
	 * it and wants more, so it is no street, only an overlap; it goes into Drops.
	 */
	void SwallowedStubDrops(const FDreamCityLayout& Layout, const TArray<FDreamCityRoad>& Roads, const FDreamCityStreetSettings& Streets, FRoadDrops& Drops)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		const auto IsRoad = [&Network](const int32 SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			return Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
		};
		TArray<int32> Degree;
		Degree.Init(0, Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				Degree[Node] += IsRoad(Link.SubEdge) ? 1 : 0;
			}
		}
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& SubEdge = Network.SubEdges[Index];
			if (!IsRoad(Index) || SubEdge.StartNode == SubEdge.EndNode)
			{
				continue;
			}
			const FDreamCityParentEdge& Parent = Network.ParentEdges[SubEdge.ParentIndex];
			if (!Roads.IsValidIndex(Parent.Road) || !Roads[Parent.Road].ParentEdge.IsValid())
			{
				continue;
			}
			// One end loose, the other where roads meet.
			const bool bLooseEnd = Degree[SubEdge.EndNode] == 1;
			if (bLooseEnd == (Degree[SubEdge.StartNode] == 1))
			{
				continue;
			}
			const int32 Node = bLooseEnd ? SubEdge.StartNode : SubEdge.EndNode;
			if (!Layout.Streets.LegLinks.IsValidIndex(Node) || !Layout.Streets.Junctions.IsValidIndex(Node))
			{
				continue;
			}
			const TArray<int32>& Legs = Layout.Streets.LegLinks[Node];
			for (int32 Leg = 0; Leg < Legs.Num() && Leg < Layout.Streets.Junctions[Node].Cuts.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Legs[Leg]];
				if (Link.SubEdge != Index || Link.bLeaves != bLooseEnd)
				{
					continue;
				}
				// As the streets ask it: the face's cut, and a crossing where three roads or more meet.
				const double Crossing = Degree[Node] >= 3 ? Streets.ClassOf(SubEdge.Class).CrossingDepth : 0.0;
				if (PolylineLength(SubEdge.Points) < Layout.Streets.Junctions[Node].Cuts[Leg].Needed + Crossing)
				{
					Drops.FindOrAdd(Parent.Road).AddUnique(TPair<double, double>(SubEdge.StartParam, SubEdge.EndParam));
				}
			}
		}
	}

	/** The roads less the stretches to go. The pieces left of a road go into Laid, when given, as laid by the district
	 *  the road was. */
	TArray<FDreamCityRoad> DropFromRoads(const TArray<FDreamCityRoad>& Roads, const FRoadDrops& Drops, const bool bRecordRecipes, TMap<FDreamCityId, int32>* Laid)
	{
		TArray<FDreamCityRoad> Out;
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			if (const TArray<TPair<double, double>>* Stretches = Drops.Find(Index))
			{
				const int32 First = Out.Num();
				Out.Append(DropStretches(Roads[Index], *Stretches, bRecordRecipes));
				const int32* LaidBy = Laid ? Laid->Find(Roads[Index].ParentEdge) : nullptr;
				const int32 District = LaidBy ? *LaidBy : INDEX_NONE;
				for (int32 Piece = First; District != INDEX_NONE && Piece < Out.Num(); ++Piece)
				{
					Laid->Add(Out[Piece].ParentEdge, District);
				}
			}
			else
			{
				Out.Add(Roads[Index]);
			}
		}
		return Out;
	}

	/** The ring wound counter-clockwise. */
	TArray<FVector2D> CounterClockwise(TArray<FVector2D> Ring)
	{
		if (DreamCityGeometry::SignedArea(Ring) < 0)
		{
			Algo::Reverse(Ring);
		}
		return Ring;
	}

	/** Index of the block a point lies in, or INDEX_NONE. */
	int32 BlockAt(const TArray<FDreamCityBlock>& Blocks, const FVector2D& Point)
	{
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			for (const FDreamCityArea& Area : Blocks[Index].Shape)
			{
				if (DreamCityGeometry::PointInPolygon(Point, DreamCityGeometry::ToPolygon(Area)))
				{
					return Index;
				}
			}
		}
		return INDEX_NONE;
	}

	/**
	 * A landmark's lot: its footprint, starting at its front anchor. An edge is a front when a ground road's
	 * centreline lies outward of its middle within the setback, the road's half width and sidewalk, and two metres
	 * more; the anchor is the front facing the road with the smallest identity, the longest of those if several do. Of fronts
	 * as long as each other facing that one road -- a square in a ring round it -- the anchor is the one facing where the road
	 * of the highest rank (Ranks, by class) meets it, the one with the smallest identity of those; and where the landmark says
	 * which way it faces (FacingLines, FacingDirection), the anchor is the edge facing most nearly that way, whatever it faces.
	 */
	FDreamCityLot LandmarkLot(const FDreamCityLayout& Layout, const FDreamCityLandmark& Landmark, const FDreamCityId& Id, const TMap<FName, int32>& Ranks)
	{
		constexpr double FrontReach = 200.0;
		const double BackCos = FMath::Cos(FMath::DegreesToRadians(45.0));
		const FDreamCityNetwork& Network = Layout.Network;
		// Each corner once: one drawn twice, or one a cut came out with twice -- a station's hall where a street's edge meets a
		// corner of the ground under its platforms -- would be an edge of no length.
		TArray<FVector2D> Corners;
		for (const FVector2D& Point : Landmark.Footprint)
		{
			if (Corners.IsEmpty() || FVector2D::Distance(Corners.Last(), Point) >= 1.0)
			{
				Corners.Add(Point);
			}
		}
		while (Corners.Num() > 3 && FVector2D::Distance(Corners.Last(), Corners[0]) < 1.0)
		{
			Corners.Pop();
		}
		TArray<FVector2D> Ring = CounterClockwise(Corners);
		const int32 Count = Ring.Num();

		// What each edge faces.
		TArray<FDreamCityId> Faces;
		Faces.SetNum(Count);
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FVector2D& A = Ring[Edge];
			const FVector2D& B = Ring[(Edge + 1) % Count];
			const FVector2D Middle = (A + B) * 0.5;
			const FVector2D Along = (B - A).GetSafeNormal();
			const FVector2D Outward(Along.Y, -Along.X);
			for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
			{
				if (SubEdge.Layer != 0 || SubEdge.Width <= 0 || !Network.ParentEdges.IsValidIndex(SubEdge.ParentIndex)
					|| Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
				{
					continue;
				}
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Middle, SubEdge.Points, false);
				if (Hit.Segment == INDEX_NONE || Hit.Distance > Landmark.Setback + SubEdge.Width * 0.5 + SubEdge.Sidewalk + FrontReach)
				{
					continue;
				}
				const FVector2D Closest(DreamCityGeometry::PointAtParam(SubEdge.Points, false, Hit.Param()));
				if (FVector2D::DotProduct(Closest - Middle, Outward) > 0 && (!Faces[Edge].IsValid() || SubEdge.Parent < Faces[Edge]))
				{
					Faces[Edge] = SubEdge.Parent;
				}
			}
		}
		int32 Anchor = INDEX_NONE;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			if (!Faces[Edge].IsValid())
			{
				continue;
			}
			const double Length = FVector2D::Distance(Ring[Edge], Ring[(Edge + 1) % Count]);
			if (Anchor == INDEX_NONE || Faces[Edge] < Faces[Anchor]
				|| (Faces[Edge] == Faces[Anchor] && Length > FVector2D::Distance(Ring[Anchor], Ring[(Anchor + 1) % Count])))
			{
				Anchor = Edge;
			}
		}
		const FVector2D Middle = DreamCityGeometry::Centroid(Ring);
		const auto OutwardOf = [&Ring, Count](const int32 Edge)
		{
			const FVector2D Along = (Ring[(Edge + 1) % Count] - Ring[Edge]).GetSafeNormal();
			return FVector2D(Along.Y, -Along.X);
		};
		// The edge whose outward way is nearest Way: of edges as near, the first in the ring.
		const auto MostNearly = [&](const FVector2D& Way, const TArray<int32>& Edges)
		{
			int32 Best = INDEX_NONE;
			double BestDot = -TNumericLimits<double>::Max();
			for (const int32 Edge : Edges)
			{
				const double Dot = FVector2D::DotProduct(OutwardOf(Edge), Way);
				if (Dot > BestDot + UE_KINDA_SMALL_NUMBER)
				{
					Best = Edge;
					BestDot = Dot;
				}
			}
			return Best;
		};
		FVector2D Way = Landmark.FacingDirection;
		if (!Landmark.FacingLines.IsEmpty())
		{
			double Nearest = TNumericLimits<double>::Max();
			for (const TArray<FVector2D>& Line : Landmark.FacingLines)
			{
				for (int32 Point = 0; Point + 1 < Line.Num(); ++Point)
				{
					const FVector2D Closest = FMath::ClosestPointOnSegment2D(Middle, Line[Point], Line[Point + 1]);
					if (FVector2D::DistSquared(Closest, Middle) < Nearest)
					{
						Nearest = FVector2D::DistSquared(Closest, Middle);
						Way = Closest - Middle;
					}
				}
			}
		}
		if (!Way.IsNearlyZero())
		{
			TArray<int32> Every;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				Every.Add(Edge);
			}
			Anchor = MostNearly(Way.GetSafeNormal(), Every);
		}
		else if (Anchor != INDEX_NONE)
		{
			// Fronts as long as the anchor facing the road it faces: an even tie, settled by where the road of the highest rank
			// meeting that road comes in.
			const double Longest = FVector2D::Distance(Ring[Anchor], Ring[(Anchor + 1) % Count]);
			TArray<int32> Tied;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (Faces[Edge] == Faces[Anchor] && FVector2D::Distance(Ring[Edge], Ring[(Edge + 1) % Count]) >= Longest - 1.0)
				{
					Tied.Add(Edge);
				}
			}
			const FDreamCityNode* Meeting = nullptr;
			int32 MeetingRank = 0;
			FDreamCityId MeetingRoad;
			for (const FDreamCityNode& Node : Tied.Num() >= 2 ? TConstArrayView<FDreamCityNode>(Network.Nodes) : TConstArrayView<FDreamCityNode>())
			{
				if (Node.Layer != 0 || !Node.Parents.Contains(Faces[Anchor]))
				{
					continue;
				}
				for (const FDreamCityId& Parent : Node.Parents)
				{
					const int32 Index = Network.FindParentEdge(Parent);
					if (Parent == Faces[Anchor] || Index == INDEX_NONE || Network.ParentEdges[Index].Kind != EDreamCityRoadKind::Road)
					{
						continue;
					}
					const int32* Found = Ranks.Find(Network.ParentEdges[Index].Class);
					const int32 Rank = Found ? *Found : 0;
					const bool bNearer = Meeting && FVector2D::DistSquared(FVector2D(Node.Position), Middle) < FVector2D::DistSquared(FVector2D(Meeting->Position), Middle);
					if (!Meeting || Rank > MeetingRank || (Rank == MeetingRank && (Parent < MeetingRoad || (Parent == MeetingRoad && bNearer))))
					{
						Meeting = &Node;
						MeetingRank = Rank;
						MeetingRoad = Parent;
					}
				}
			}
			if (Meeting)
			{
				Anchor = MostNearly((FVector2D(Meeting->Position) - Middle).GetSafeNormal(), Tied);
			}
		}
		if (Anchor == INDEX_NONE)
		{
			// Facing no street: start at the smallest vertex, as an inner lot's ring does.
			const TArray<FVector2D> Started = DreamCityGeometry::StartAtSmallestVertex(Ring);
			Anchor = FMath::Max(Ring.IndexOfByKey(Started[0]), 0);
		}
		TArray<FVector2D> Rotated;
		TArray<FDreamCityId> RotatedFaces;
		for (int32 Step = 0; Step < Count; ++Step)
		{
			Rotated.Add(Ring[(Anchor + Step) % Count]);
			RotatedFaces.Add(Faces[(Anchor + Step) % Count]);
		}

		FDreamCityLot Lot;
		Lot.Id = Id;
		Lot.Seed = DreamCity::SeedFor(Layout.SeedRoot, Id);
		Lot.Polygon = Rotated;
		Lot.BaseZ = Landmark.BaseZ;
		Lot.FrontageEdge = RotatedFaces[0];
		Lot.bInner = !RotatedFaces[0].IsValid();
		const FVector2D AnchorAlong = (Rotated[1 % Count] - Rotated[0]).GetSafeNormal();
		const FVector2D AnchorOut(AnchorAlong.Y, -AnchorAlong.X);
		TArray<FDreamCityId> FrontStreets;
		double Frontage = 0;
		double Depth = 0;
		for (int32 Step = 0; Step < Count; ++Step)
		{
			const FVector2D& A = Rotated[Step];
			const FVector2D& B = Rotated[(Step + 1) % Count];
			Depth = FMath::Max(Depth, FMath::Abs(FVector2D::DotProduct(A - Rotated[0], AnchorOut)));
			const FVector2D Along = (B - A).GetSafeNormal();
			const FVector2D Outward(Along.Y, -Along.X);
			FDreamCityLotEdge& Edge = Lot.Edges.AddDefaulted_GetRef();
			if (RotatedFaces[Step].IsValid())
			{
				Edge.Category = EDreamCityEdgeCategory::Front;
				Edge.Neighbor = RotatedFaces[Step];
				FrontStreets.AddUnique(RotatedFaces[Step]);
				Frontage += RotatedFaces[Step] == Lot.FrontageEdge ? FVector2D::Distance(A, B) : 0.0;
			}
			else
			{
				Edge.Category = !Lot.bInner && FVector2D::DotProduct(Outward, -AnchorOut) >= BackCos ? EDreamCityEdgeCategory::Back : EDreamCityEdgeCategory::Side;
			}
		}
		const FVector2D Centre = DreamCityGeometry::Centroid(Rotated);
		int32 Block = BlockAt(Layout.Blocks, Centre);
		// One arching over a street may have its middle over it: the block a corner of it stands in, a metre in.
		for (int32 Corner = 0; Block == INDEX_NONE && Landmark.Arch > 0.0 && Corner < Count; ++Corner)
		{
			Block = BlockAt(Layout.Blocks, Rotated[Corner] + (Centre - Rotated[Corner]).GetSafeNormal() * 100.0);
		}
		Lot.Face = Block != INDEX_NONE ? Layout.Blocks[Block].Id : FDreamCityId();
		Lot.Values.Add(DreamCity::LotValues::Area, DreamCityGeometry::SignedArea(Rotated));
		Lot.Values.Add(DreamCity::LotValues::Frontage, Frontage);
		Lot.Values.Add(DreamCity::LotValues::Depth, Depth);
		Lot.Values.Add(DreamCity::LotValues::Corner, FrontStreets.Num() >= 2 ? 1.0 : 0.0);
		Lot.Values.Add(DreamCity::LotValues::Landmark, 1.0);
		return Lot;
	}

	/** What a message calls a landmark. */
	FString TitleOf(const FDreamCityLandmark& Landmark)
	{
		return Landmark.DisplayName.IsEmpty() ? Landmark.Name.ToString() : Landmark.DisplayName;
	}

	FDreamCityDiagnostic LandmarkDiagnostic(const TCHAR* Code, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = Message;
		Diagnostic.Ids = MoveTemp(Ids);
		return Diagnostic;
	}
}

struct FDreamCityGroundField::FImpl
{
	const FDreamCityDefinition& Definition;
	DreamCityCityPrivate::FMeasures Measures;
	uint64 Seed = 0;

	explicit FImpl(const FDreamCityDefinition& InDefinition)
		: Definition(InDefinition)
	{
	}
};

FDreamCityGroundField::FDreamCityGroundField(const FDreamCityDefinition& Definition)
{
	if (!Definition.Expressions.IsValidIndex(Definition.GroundHeight))
	{
		return;
	}
	Impl = MakeUnique<FImpl>(Definition);
	const uint64 Root = DreamCity::SeedRoot(DreamCity::CityId(Definition.City), Definition.Seed);
	// The same noise field the districts measure, so a district can follow the hills.
	Impl->Measures.NoiseSeed = DreamCity::SeedFor(Root, TEXT("noise"));
	Impl->Measures.Areas = &Definition.Areas;
	Impl->Measures.Lines = &Definition.Lines;
	Impl->Measures.Paint = &Definition.Paint;
	Impl->Measures.TakeCentre(Definition);
	Impl->Seed = DreamCity::SeedFor(Root, TEXT("ground"));
}

FDreamCityGroundField::~FDreamCityGroundField() = default;

bool FDreamCityGroundField::IsSet() const
{
	return Impl.IsValid();
}

double FDreamCityGroundField::At(const FVector2D& Point) const
{
	if (!Impl)
	{
		return 0.0;
	}
	const uint64 Place = DreamCity::SeedFor(Impl->Seed, *FString::Printf(TEXT("%lld/%lld"), FMath::RoundToInt64(Point.X), FMath::RoundToInt64(Point.Y)));
	DreamCityCityPrivate::FHost Host(Impl->Measures, Point, 0.0, nullptr, Place);
	return DreamCity::Evaluate(Impl->Definition.Expressions, Impl->Definition.GroundHeight, Host);
}

FDreamCityGroundGrid FDreamCityGroundField::Sample(const FBox2D& Bounds, const double Cell) const
{
	FDreamCityGroundGrid Grid;
	if (!Impl || !Bounds.bIsValid || Cell <= 0.0)
	{
		return Grid;
	}
	Grid.Cell = Cell;
	Grid.Origin = Bounds.Min - FVector2D(Cell, Cell);
	Grid.Columns = FMath::CeilToInt32(Bounds.GetSize().X / Cell) + 3;
	Grid.Rows = FMath::CeilToInt32(Bounds.GetSize().Y / Cell) + 3;
	Grid.Heights.SetNumUninitialized(Grid.Columns * Grid.Rows);
	// Each sample from the place alone: the same on any number of threads.
	ParallelFor(Grid.Rows, [&](const int32 Row)
	{
		for (int32 Column = 0; Column < Grid.Columns; ++Column)
		{
			Grid.Heights[Row * Grid.Columns + Column] = static_cast<float>(At(Grid.Origin + FVector2D(Column, Row) * Cell));
		}
	});
	return Grid;
}

namespace DreamCity
{
	FDreamCityId DistrictId(const FDreamCityId& City, const FName Name)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::District, City).Text(Name.ToString()).Build();
	}

	FDreamCityId LandmarkId(const FDreamCityId& City, const FName Name, const bool bRecordRecipe, FString* OutRecipe)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, City, bRecordRecipe);
		Builder.Text(TEXT("landmark")).Text(Name.ToString());
		if (OutRecipe)
		{
			*OutRecipe = Builder.Recipe();
		}
		return Builder.Build();
	}

	FDreamCityId DeckId(const FDreamCityId& City, const FName Name, const bool bRecordRecipe, FString* OutRecipe)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, City, bRecordRecipe);
		Builder.Text(TEXT("deck")).Text(Name.ToString());
		if (OutRecipe)
		{
			*OutRecipe = Builder.Recipe();
		}
		return Builder.Build();
	}

	FDreamCityId GateId(const FDreamCityId& City, const FGuid& Wall, const FDreamCityId& Road, const int32 Ordinal, const bool bRecordRecipe, FString* OutRecipe)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, City, bRecordRecipe);
		Builder.Text(TEXT("gate")).Guid(Wall).Id(Road).Int(Ordinal);
		if (OutRecipe)
		{
			*OutRecipe = Builder.Recipe();
		}
		return Builder.Build();
	}

	FDreamCityId WallStretchId(const FDreamCityId& City, const FGuid& Wall, const int32 Segment, const int32 Piece, const bool bRecordRecipe, FString* OutRecipe)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, City, bRecordRecipe);
		Builder.Text(TEXT("wall")).Guid(Wall).Int(Segment).Int(Piece);
		if (OutRecipe)
		{
			*OutRecipe = Builder.Recipe();
		}
		return Builder.Build();
	}

	FDreamCityId WallTowerId(const FDreamCityId& City, const FGuid& Wall, const int32 Tower, const bool bRecordRecipe, FString* OutRecipe)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, City, bRecordRecipe);
		Builder.Text(TEXT("tower")).Guid(Wall).Int(Tower);
		if (OutRecipe)
		{
			*OutRecipe = Builder.Recipe();
		}
		return Builder.Build();
	}

	namespace
	{
		const TCHAR* FillKindName(const EDreamCityFillKind Kind)
		{
			switch (Kind)
			{
			case EDreamCityFillKind::Grid: return TEXT("grid");
			case EDreamCityFillKind::Organic: return TEXT("organic");
			case EDreamCityFillKind::Patchwork: return TEXT("patchwork");
			case EDreamCityFillKind::Tensor: return TEXT("tensor");
			case EDreamCityFillKind::Fields: return TEXT("fields");
			case EDreamCityFillKind::Loop: return TEXT("loop");
			default: return TEXT("no");
			}
		}

		/**
		 * Where a road of the layout came from, in words: drawn in the .dct -- its name there and its line -- a small road
		 * drawn by hand, a roundabout's ring, laid by a district's fill or a patch's -- which kind, and whether as its
		 * infill -- a street a fill laid along a landmark's ground, or made by the layout itself.
		 */
		class FRoadOrigins
		{
		public:
			FRoadOrigins(const FDreamCityLayout& InLayout, const FDreamCityDefinition& InDefinition, const FDreamCityOrigins& InOrigins)
				: Layout(InLayout)
				, Definition(InDefinition)
				, Origins(InOrigins)
			{
				for (const FDreamCityKeptStreet& Street : Layout.Filled)
				{
					Filled.Add(Street.Id, &Street);
				}
				for (const FDreamCityLandmark& Landmark : Definition.Landmarks)
				{
					Landmarks.Add(LandmarkId(Layout.City, Landmark.Name), Landmark.Name);
				}
				for (int32 District = 0; District < Definition.Districts.Num(); ++District)
				{
					for (const int32 Patch : Definition.Districts[District].PatchDistricts)
					{
						PatchOf.Add(Patch, District);
					}
				}
				for (const TPair<FGuid, FString>& Name : Definition.DrawnNames)
				{
					SmallRoads.Add(Kept::DrawnId(Name.Key), &Name.Value);
				}
				for (const FDreamCityRoundaboutDefinition& Roundabout : Definition.Roundabouts)
				{
					Rings.Add(ParentEdgeId(SourceId(RoundaboutSource(Roundabout.Name))), Roundabout.Name);
				}
			}

			FString Of(const int32 SubEdge) const
			{
				const FDreamCityNetwork& Network = Layout.Network;
				if (!Network.SubEdges.IsValidIndex(SubEdge) || !Network.ParentEdges.IsValidIndex(Network.SubEdges[SubEdge].ParentIndex))
				{
					return TEXT("a road of nothing known");
				}
				const FDreamCityParentEdge& Parent = Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex];
				const FString What = Parent.Kind != EDreamCityRoadKind::Road ? FString(TEXT("an edge")) : Parent.Class.IsNone() ? FString(TEXT("a road"))
					: FString::Printf(TEXT("a road of class %s"), *Parent.Class.ToString());
				if (const FGuid* Whole = Origins.Drawn.Find(Parent.Id))
				{
					const FString* Name = Definition.DrawnNames.Find(*Whole);
					const FDreamCitySourcePosition At = Definition.DrawnAt.FindRef(*Whole);
					return FString::Printf(TEXT("%s drawn as %s%s"), *What, Name ? **Name : TEXT("one of the definition's roads"),
						At.IsSet() ? *FString::Printf(TEXT(" (line %d)"), At.Line) : TEXT(""));
				}
				if (const FName* Ring = Rings.Find(Parent.Id))
				{
					return FString::Printf(TEXT("%s, the ring of roundabout %s"), *What, *Ring->ToString());
				}
				const FDreamCityKeptStreet* const* Street = Filled.Find(Parent.Id);
				if (Street && (*Street)->bDrawn)
				{
					const FString* const* Name = SmallRoads.Find(Parent.Id);
					return FString::Printf(TEXT("%s drawn by hand as the small road %s"), *What, Name ? ***Name : TEXT("of a spline"));
				}
				if (const int32* District = Origins.Laid.Find(Parent.Id))
				{
					const FDreamCityDistrictRules& Rules = Definition.Districts[*District];
					const int32* Patchwork = PatchOf.Find(*District);
					const FString Who = Patchwork ? FString::Printf(TEXT("patch %s of %s"), *Rules.Name.ToString(), *Definition.Districts[*Patchwork].Name.ToString())
						: FString::Printf(TEXT("district %s"), *Rules.Name.ToString());
					if (Street && (*Street)->Along.IsValid())
					{
						const FName* Landmark = Landmarks.Find((*Street)->Along);
						return FString::Printf(TEXT("%s laid by %s's fill along %s"), *What, *Who,
							Landmark ? *FString::Printf(TEXT("landmark %s's ground"), *Landmark->ToString()) : TEXT("what its block keeps clear"));
					}
					const bool bInfill = Street && (*Street)->Pass == 2;
					return FString::Printf(TEXT("%s laid by %s's %s %s"), *What, *Who, FillKindName(bInfill ? Rules.Infill.Kind : Rules.Fill.Kind), bInfill ? TEXT("infill") : TEXT("fill"));
				}
				return FString::Printf(TEXT("%s made by the layout itself, drawn by nothing and laid by no fill"), *What);
			}

		private:
			const FDreamCityLayout& Layout;
			const FDreamCityDefinition& Definition;
			const FDreamCityOrigins& Origins;
			TMap<FDreamCityId, const FDreamCityKeptStreet*> Filled;
			TMap<FDreamCityId, FName> Landmarks;
			TMap<int32, int32> PatchOf;
			TMap<FDreamCityId, const FString*> SmallRoads;
			TMap<FDreamCityId, FName> Rings;
		};

		/** Each road a DCT5209 names, and each road of a junction it names, said where it came from; and the road a stop a DCT5706
		 *  says stands by. */
		void SayWhereTheyCameFrom(FDreamCityLayout& Layout, const FDreamCityDefinition& Definition, const FDreamCityOrigins& Origins)
		{
			const FRoadOrigins Where(Layout, Definition, Origins);
			for (FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
			{
				if (const int32 Stood = Diagnostic.Code == TEXT("DCT5706") && Diagnostic.Ids.Num() >= 1 ? Layout.Network.FindSubEdge(Diagnostic.Ids[0]) : INDEX_NONE; Stood != INDEX_NONE)
				{
					Diagnostic.Message += FString::Printf(TEXT(" Its road is %s."), *Where.Of(Stood));
					continue;
				}
				const int32 Road = Diagnostic.Code == TEXT("DCT5209") && Diagnostic.Ids.Num() >= 2 ? Layout.Network.FindSubEdge(Diagnostic.Ids[0]) : INDEX_NONE;
				if (Road == INDEX_NONE)
				{
					continue;
				}
				if (const int32 Other = Layout.Network.FindSubEdge(Diagnostic.Ids[1]); Other != INDEX_NONE)
				{
					Diagnostic.Message += FString::Printf(TEXT(" The one is %s; the other is %s."), *Where.Of(Road), *Where.Of(Other));
				}
				else if (const int32 Node = Layout.Network.FindNode(Diagnostic.Ids[1]); Node != INDEX_NONE)
				{
					TArray<FString> Ways;
					for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Node].Links)
					{
						Ways.AddUnique(Where.Of(Link.SubEdge));
					}
					Diagnostic.Message += FString::Printf(TEXT(" The road is %s. The junction's roads: %s."), *Where.Of(Road), *FString::Join(Ways, TEXT("; ")));
				}
			}
		}
	}

	FDreamCityLayout BuildCity(const FDreamCityDefinition& AsDrawn, FDreamCityPCGRunner* Runner, FDreamCityOrigins* OriginsAsked,
		TFunction<double(const FDreamCityLot&)> LotBaseZ, FDreamCityLotCache* LotCache, FDreamCityLayoutCache* LayoutCache)
	{
		using namespace DreamCityCityPrivate;
		// What its roads and blocks come from, noted whether or not the caller asks: what a warning says of its roads reads it.
		FDreamCityOrigins OwnOrigins;
		FDreamCityOrigins* const OutOrigins = OriginsAsked ? OriginsAsked : &OwnOrigins;
		// The points the city is drawn with, to a micron: what lies finer is the last bits of how a point was drawn or
		// moved, and nothing laid out turns on it.
		const FDreamCityDefinition Definition = SettledToMicron(AsDrawn);

		TOptional<FDreamCityPCGRunner> OwnRunner;
		if (!Runner)
		{
			OwnRunner.Emplace();
			Runner = &OwnRunner.GetValue();
		}
		// The networks fused and the layouts made below, here and in each round of the layout, are kept for the next build.
		if (LayoutCache)
		{
			LayoutCache->BeginBuild();
		}
		ON_SCOPE_EXIT
		{
			if (LayoutCache)
			{
				LayoutCache->EndBuild();
			}
		};
		const FDreamCityId City = CityId(Definition.City);
		const uint64 Root = SeedRoot(City, Definition.Seed);
		const TArray<FDreamCityExprNode>& Expressions = Definition.Expressions;

		// The ground, where the city gives it as an expression.
		const FDreamCityGroundField GroundField(Definition);

		// The rail lines meet no road: laid first, their decks and what of them is open to the sky are what the lots keep from.
		FDreamCityTransitResult Transit = BuildTransit(Definition, City);
		const auto FieldAt = [&GroundField](const FVector2D& Point) { return GroundField.At(Point); };
		// The landmarks: the definition's, and the halls of the raised stations under their lines.
		TArray<FDreamCityLandmark> AllLandmarks = Definition.Landmarks;
		AllLandmarks.Append(DreamCity::StationHalls(Transit.Transit, Definition.RailClasses, Definition.Roads, Definition.Classes));
		const TArray<FDreamCityOverhead> Overhead = DreamCity::Transit::OverheadOf(Transit.Transit, FieldAt);
		TArray<FBox2D> OverheadBounds;
		for (const FDreamCityOverhead& Over : Overhead)
		{
			FBox2D& Box = OverheadBounds.Emplace_GetRef(ForceInit);
			for (const FVector& Point : Over.Line)
			{
				Box += FVector2D(Point);
			}
			Box = Box.ExpandBy(Over.HalfWidth + Over.Margin);
		}

		// The decks, each its height over the lowest ground under its corners.
		TArray<FDreamCityDeck> Decks;
		TArray<FBox2D> DeckBounds;
		for (const FDreamCityDeckDefinition& Given : Definition.Decks)
		{
			if (Given.Outline.Num() < 3)
			{
				continue;
			}
			FDreamCityDeck& Deck = Decks.AddDefaulted_GetRef();
			Deck.Name = Given.Name;
			Deck.Id = DeckId(City, Given.Name);
			Deck.Outline = CounterClockwise(Given.Outline);
			FDreamCityLot Under;
			Under.Polygon = Deck.Outline;
			Under.BaseZ = Given.BaseZ;
			Deck.Z = (LotBaseZ ? LotBaseZ(Under) : Given.BaseZ) + Given.Height;
			Deck.Spacing = Given.Spacing;
			DeckBounds.Add(FBox2D(Deck.Outline));
		}
		const auto DeckUnder = [&Decks](const TConstArrayView<FVector2D> Ring)
		{
			return Decks.IndexOfByPredicate([Ring](const FDreamCityDeck& Deck) { return OnDeck(Deck, Ring); });
		};

		// Road classes give the roads their cross-sections and the streets what they add.
		const auto ClassOf = [&Definition](const FName Name) { return Definition.Classes.FindByPredicate([Name](const FDreamCityRoadClass& Class) { return Class.Name == Name; }); };
		const auto Dress = [&ClassOf](FDreamCityRoad& Road)
		{
			if (const FDreamCityRoadClass* Class = Road.Kind == EDreamCityRoadKind::Road ? ClassOf(Road.Class) : nullptr)
			{
				// Widths given by hand on the road's spline stay.
				Road.Width = Road.bOwnWidth ? Road.Width : Class->Width;
				Road.Sidewalk = Road.bOwnSidewalk ? Road.Sidewalk : Class->Sidewalk;
			}
		};
		const auto Laid = [&Dress](const FDreamCityFillRoad& Fill)
		{
			FDreamCityRoad Road;
			Road.ParentEdge = Fill.ParentEdge;
			Road.ParentRecipe = Fill.Recipe;
			Road.bHeld = Fill.bHeld;
			Road.bDrawnNew = Fill.bDrawnNew;
			Road.Class = Fill.Class;
			Road.bClosed = Fill.bClosed;
			Road.Width = 800;
			Road.Sidewalk = 200;
			for (const FVector2D& Point : Fill.Points)
			{
				Road.Points.Add(FVector(Point, 0.0));
			}
			Dress(Road);
			return Road;
		};
		TArray<FDreamCityRoad> Roads = Definition.Roads;
		for (FDreamCityRoad& Road : Roads)
		{
			Dress(Road);
			// A raised or sunken road's grade changes rounded, as a road is built; a way on foot climbs in steps instead.
			const FDreamCityRoadClass* Class = Road.Kind == EDreamCityRoadKind::Road ? ClassOf(Road.Class) : nullptr;
			if (Road.Layer != 0 && !Road.bClosed && Road.Kind == EDreamCityRoadKind::Road && !(Class && Class->Street.bFoot))
			{
				Road.Points = RoundGrades(Road.Points);
			}
		}
		TArray<FDreamCityDiagnostic> Early;
		// Roundabouts in place of the junctions they are drawn at, their islands landmarks (DreamCityRoundabouts.h).
		DreamCity::FDreamCityRoundaboutsResult Roundabouts = DreamCity::LayRoundabouts(Roads, Definition.Roundabouts, Definition.Classes, Definition.bKeepRight,
			Definition.FuseTolerance);
		Early.Append(MoveTemp(Roundabouts.Diagnostics));
		AllLandmarks.Append(MoveTemp(Roundabouts.Islands));
		const TArray<FWaterShape> Waters = LayWater(Definition, Roads);
		const TArray<FWallShape> Walls = LayWalls(Definition, Roads);
		CutAtBoundary(Roads, Waters, Walls, Early);
		// What each road drawn comes from, its pieces with it: the boundary cuts a road, a shore and a wall's faces are made
		// of the water and the wall, piece k after the first drawn from PieceSource(source, k), counted from 1 with none
		// left out.
		if (OutOrigins)
		{
			TSet<FGuid> Sources;
			for (const FDreamCityRoad& Road : Roads)
			{
				Sources.Add(Road.Source);
			}
			const auto NoteAs = [OutOrigins, &Sources](const FGuid& Cut, const FGuid& Whole)
			{
				OutOrigins->Drawn.Add(ParentEdgeId(SourceId(Cut)), Whole);
				for (int32 Piece = 1; Sources.Contains(PieceSource(Cut, Piece)); ++Piece)
				{
					OutOrigins->Drawn.Add(ParentEdgeId(SourceId(PieceSource(Cut, Piece))), Whole);
				}
			};
			const auto Note = [&NoteAs](const FGuid& Whole)
			{
				NoteAs(Whole, Whole);
			};
			// A road a roundabout cut comes from the road it was cut from, as do the pieces the boundary cuts it into.
			for (const TPair<FGuid, FGuid>& Piece : Roundabouts.Pieces)
			{
				NoteAs(Piece.Key, Piece.Value);
			}
			for (const FDreamCityRoad& Road : Definition.Roads)
			{
				Note(Road.Source);
			}
			for (const FDreamCityWater& Water : Definition.Waters)
			{
				Note(Water.Source);
			}
			for (const FDreamCityWall& Wall : Definition.Walls)
			{
				Note(Wall.Source);
			}
		}
		// Landmarks keep their ground: fills lay no road across them, and lots keep off. One on a deck keeps none, nor one
		// standing under a deck -- a megastructure's podium, its edge the deck's: what runs under the deck runs under it.
		TArray<FKeepClear> Clears;
		for (const FDreamCityLandmark& Landmark : AllLandmarks)
		{
			if (Landmark.Footprint.Num() < 3 || Landmark.bUnderDeck || DeckUnder(Landmark.Footprint) != INDEX_NONE)
			{
				continue;
			}
			FKeepClear& Clear = Clears.AddDefaulted_GetRef();
			Clear.Id = LandmarkId(City, Landmark.Name);
			Clear.Footprint = DreamCityGeometry::RingPolygon(Landmark.Footprint);
			Clear.Setback = Landmark.Setback;
			for (const FVector2D& Point : Landmark.Footprint)
			{
				Clear.Bounds += Point;
			}
		}

		FDreamCityStreetSettings Streets;
		Streets.bKeepRight = Definition.bKeepRight;
		Streets.Kerb = Definition.Kerb;
		for (const FDreamCityRoadClass& Class : Definition.Classes)
		{
			Streets.Classes.Add(Class.Name, Class.Street);
		}

		const int32 NumDistricts = Definition.Districts.Num();
		TArray<FDreamCityId> Ids;
		TArray<uint64> Seeds;
		TArray<bool> bPatchOnly;
		bPatchOnly.Init(false, NumDistricts);
		for (int32 District = 0; District < NumDistricts; ++District)
		{
			Ids.Add(DistrictId(City, Definition.Districts[District].Name));
			Seeds.Add(SeedFor(Root, Ids.Last()));
			for (const int32 Patch : Definition.Districts[District].PatchDistricts)
			{
				if (Definition.Districts.IsValidIndex(Patch))
				{
					bPatchOnly[Patch] = true;
				}
			}
		}

		FMeasures Measures;
		Measures.NoiseSeed = SeedFor(Root, TEXT("noise"));
		Measures.Areas = &Definition.Areas;
		Measures.Lines = &Definition.Lines;
		Measures.Paint = &Definition.Paint;
		// The streets stand on the city's ground where it is an expression: laid on it only once the layout is done, they
		// are measured on it now.
		Measures.Ground = &GroundField;
		FDreamCityNetworkSettings NetworkSettings;
		NetworkSettings.FuseTolerance = Definition.FuseTolerance;

		// Zones laid over the city say what its districts say, where they lie (Docs/City.md, Zones).
		const FDreamCityZoning Zoning(Definition.Zones, Definition.Districts);

		// The primary blocks, and the district each one is: the first whose Where holds, or the one a zone over its centroid
		// names.
		const FDreamCityNetworkResult Primary = LayoutCache ? LayoutCache->RoadNetwork(Roads, NetworkSettings, Runner) : BuildRoadNetwork(Roads, NetworkSettings, Runner);
		const FDreamCityBlocksResult PrimaryBlocks = FindBlocks(Primary.Network);
		Measures.TakeRoads(Primary.Network);
		Measures.TakeCentre(Definition);
		TArray<int32> DistrictOfPrimary;
		for (const FDreamCityBlock& Block : PrimaryBlocks.Blocks)
		{
			int32& Chosen = DistrictOfPrimary.Add_GetRef(INDEX_NONE);
			for (int32 District = 0; District < NumDistricts && Chosen == INDEX_NONE; ++District)
			{
				FHost Host(Measures, Block.Centroid, Block.Area, nullptr, SeedFor(Root, Block.Id));
				if (!bPatchOnly[District] && Holds(Expressions, Definition.Districts[District].Where, Host))
				{
					Chosen = District;
				}
			}
			if (const int32 Zoned = Zoning.DistrictAt(Block.Centroid); Zoned != INDEX_NONE)
			{
				Chosen = Zoned;
			}
		}

		// Each district's fill in its blocks; a patchwork's patches each choose a district of their own. A grid's back alleys
		// are kept as the land they take, square at their ends.
		TArray<FPolygon> Alleys;
		// A road a fill lays passes under a raised road, or over a sunken one, only where the two are UnderpassHeight apart
		// in height or more: where a ramp comes down to the street it lands on, the fill keeps clear of it.
		TArray<FKeepClear> Underpasses;
		// Where a raised road runs higher than that, the fill's roads pass under it, and none runs along under it.
		TArray<TPair<FDreamCityFillOverhead, FBox2D>> Overheads;
		for (const FDreamCityRoad& Road : Definition.Roads)
		{
			if (Road.Layer == 0 || Road.Kind != EDreamCityRoadKind::Road || Road.Points.Num() < 2)
			{
				continue;
			}
			const auto GroundAt = [&GroundField, &LotBaseZ](const FVector2D& Point)
			{
				if (GroundField.IsSet())
				{
					return GroundField.At(Point);
				}
				FDreamCityLot Spot;
				Spot.Polygon = { Point };
				return LotBaseZ ? LotBaseZ(Spot) : 0.0;
			};
			TArray<FVector> Points;
			for (int32 Index = 0; Index < Road.Points.Num(); ++Index)
			{
				if (Index > 0)
				{
					const int32 Steps = FMath::CeilToInt32(FVector2D::Distance(FVector2D(Road.Points[Index - 1]), FVector2D(Road.Points[Index])) / UnderpassStep);
					for (int32 Step = 1; Step < Steps; ++Step)
					{
						Points.Add(FMath::Lerp(Road.Points[Index - 1], Road.Points[Index], double(Step) / Steps));
					}
				}
				Points.Add(Road.Points[Index]);
			}
			// A way on foot alone near the ground -- a stair -- is not kept clear of: it gives way to a street laid across it (below).
			const FDreamCityStreetClass* WayClass = Streets.Classes.Find(Road.Class);
			const bool bFoot = WayClass && WayClass->bFoot;
			TArray<FVector2D> Run;
			const auto Flush = [&Run, &Underpasses, &Road, bFoot]()
			{
				if (Run.Num() >= 2 && !bFoot)
				{
					for (const FPolygon& Piece : DreamCityGeometry::Buffer(Run, /*bClosed=*/false, Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0)))
					{
						FKeepClear& Clear = Underpasses.AddDefaulted_GetRef();
						Clear.Footprint = Piece;
						Clear.Bounds = DreamCityGeometry::PolygonBounds(Piece);
						Clear.Setback = UnderpassMargin;
					}
				}
				Run.Reset();
			};
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const bool bLow = FMath::Abs(Points[Index].Z - GroundAt(FVector2D(Points[Index]))) < UnderpassHeight;
				if (bLow)
				{
					if (Run.IsEmpty() && Index > 0)
					{
						Run.Add(FVector2D(Points[Index - 1]));
					}
					Run.Add(FVector2D(Points[Index]));
				}
				else if (!Run.IsEmpty())
				{
					Run.Add(FVector2D(Points[Index]));
					Flush();
				}
			}
			Flush();
			// Its stretches high over the ground, out to the ground kept open under it (FDreamCityRoadClass::Clearance).
			if (Road.Layer < 0)
			{
				continue;
			}
			const FDreamCityRoadClass* Class = Definition.Classes.FindByPredicate([&Road](const FDreamCityRoadClass& Each) { return Each.Name == Road.Class; });
			const double HalfWidth = Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0) + (Class ? Class->Clearance : FDreamCityRoadClass().Clearance);
			TArray<FVector2D> High;
			const auto FlushHigh = [&High, &Overheads, HalfWidth]()
			{
				if (High.Num() >= 2)
				{
					TPair<FDreamCityFillOverhead, FBox2D>& Over = Overheads.Emplace_GetRef(FDreamCityFillOverhead(), FBox2D(High));
					Over.Key.Line = High;
					Over.Key.HalfWidth = HalfWidth;
					Over.Value = Over.Value.ExpandBy(HalfWidth);
				}
				High.Reset();
			};
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				if (FMath::Abs(Points[Index].Z - GroundAt(FVector2D(Points[Index]))) >= UnderpassHeight)
				{
					High.Add(FVector2D(Points[Index]));
				}
				else
				{
					FlushHigh();
				}
			}
			FlushHigh();
		}
		// And a raised or sunken road's landing: a road on the ground one comes down to that meets no other road on the ground --
		// only the boundary, and where raised or sunken roads come down -- and so leads nowhere on the ground: a dead end in the
		// block the fills lay in, as the foot of the ramp is, which no street of theirs meets or runs beside. A road on the
		// ground that streets do meet, one the ramp comes down to on its way somewhere, is no landing.
		{
			const auto GroundOf = [&GroundField, &LotBaseZ](const FVector2D& Point)
			{
				if (GroundField.IsSet())
				{
					return GroundField.At(Point);
				}
				FDreamCityLot Spot;
				Spot.Polygon = { Point };
				return LotBaseZ ? LotBaseZ(Spot) : 0.0;
			};
			// Where the raised and sunken roads come down to the ground.
			TArray<FVector2D> Feet;
			for (const FDreamCityRoad& Road : Definition.Roads)
			{
				if (Road.Layer == 0 || Road.Kind != EDreamCityRoadKind::Road || Road.Points.Num() < 2)
				{
					continue;
				}
				for (const FVector& End : { Road.Points[0], Road.Points.Last() })
				{
					if (FMath::Abs(End.Z - GroundOf(FVector2D(End))) < UnderpassHeight)
					{
						Feet.Add(FVector2D(End));
					}
				}
			}
			// Whether two roads on the ground touch: a corner of one on the other, or the two crossing.
			const auto Touch = [](const FDreamCityRoad& A, const FDreamCityRoad& B)
			{
				constexpr double Near = 1.0;
				const auto OnLine = [](const FVector2D& Point, const FDreamCityRoad& Road)
				{
					for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
					{
						double T = 0;
						if (DreamCityGeometry::DistanceToSegment(Point, FVector2D(Road.Points[Index - 1]), FVector2D(Road.Points[Index]), T) <= Near)
						{
							return true;
						}
					}
					return false;
				};
				for (const FVector& Point : A.Points)
				{
					if (OnLine(FVector2D(Point), B))
					{
						return true;
					}
				}
				for (const FVector& Point : B.Points)
				{
					if (OnLine(FVector2D(Point), A))
					{
						return true;
					}
				}
				for (int32 I = 1; I < A.Points.Num(); ++I)
				{
					for (int32 J = 1; J < B.Points.Num(); ++J)
					{
						const FVector2D P(A.Points[I - 1]);
						const FVector2D Q(A.Points[I]);
						const FVector2D R(B.Points[J - 1]);
						const FVector2D S(B.Points[J]);
						if (FVector2D::CrossProduct(Q - P, R - P) * FVector2D::CrossProduct(Q - P, S - P) < 0
							&& FVector2D::CrossProduct(S - R, P - R) * FVector2D::CrossProduct(S - R, Q - R) < 0)
						{
							return true;
						}
					}
				}
				return false;
			};
			for (const FDreamCityRoad& Road : Definition.Roads)
			{
				const FDreamCityStreetClass* WayClass = Streets.Classes.Find(Road.Class);
				if (Road.Layer != 0 || Road.Kind != EDreamCityRoadKind::Road || Road.Points.Num() < 2 || (WayClass && WayClass->bFoot))
				{
					continue;
				}
				const FVector2D First(Road.Points[0]);
				const FVector2D Last(Road.Points.Last());
				if (!Feet.ContainsByPredicate([&First, &Last](const FVector2D& Foot) { return FVector2D::Distance(Foot, First) <= 1.0 || FVector2D::Distance(Foot, Last) <= 1.0; })
					|| Definition.Roads.ContainsByPredicate([&Road, &Touch](const FDreamCityRoad& Other)
						{
							return &Other != &Road && Other.Layer == 0 && Other.Kind == EDreamCityRoadKind::Road && Touch(Road, Other);
						}))
				{
					continue;
				}
				TArray<FVector2D> Line;
				for (const FVector& Point : Road.Points)
				{
					Line.Add(FVector2D(Point));
				}
				for (const FPolygon& Piece : DreamCityGeometry::Buffer(Line, /*bClosed=*/false, Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0)))
				{
					FKeepClear& Clear = Underpasses.AddDefaulted_GetRef();
					Clear.Footprint = Piece;
					Clear.Bounds = DreamCityGeometry::PolygonBounds(Piece);
					Clear.Setback = UnderpassMargin;
				}
			}
		}
		// And of a rail line open to the sky, out to its walls: a fill's streets cross one on the ground at level crossings, but
		// none runs along it; none crosses its cutting, too shallow for a bridge over its trains.
		for (const FDreamCityRail& Line : Transit.Transit.Lines)
		{
			using DreamCity::Transit::EOpen;
			const double HalfWidth = DreamCity::Transit::CorridorHalfWidth(Line);
			for (const TArray<FVector>& Stretch : DreamCity::Transit::OpenStretches(Line, FieldAt, EOpen::Ground))
			{
				TArray<FVector2D> Middle;
				for (const FVector& Point : Stretch)
				{
					Middle.Add(FVector2D(Point));
				}
				TPair<FDreamCityFillOverhead, FBox2D>& Over = Overheads.Emplace_GetRef(FDreamCityFillOverhead(), FBox2D(Middle));
				Over.Key.Line = MoveTemp(Middle);
				Over.Key.HalfWidth = HalfWidth;
				Over.Value = Over.Value.ExpandBy(HalfWidth);
			}
			for (const TArray<FVector>& Stretch : DreamCity::Transit::OpenStretches(Line, FieldAt, EOpen::Cutting))
			{
				TArray<FVector2D> Middle;
				for (const FVector& Point : Stretch)
				{
					Middle.Add(FVector2D(Point));
				}
				for (const FPolygon& Piece : DreamCityGeometry::Buffer(Middle, /*bClosed*/ false, HalfWidth))
				{
					FKeepClear& Clear = Underpasses.AddDefaulted_GetRef();
					Clear.Footprint = Piece;
					Clear.Bounds = DreamCityGeometry::PolygonBounds(Piece);
					Clear.Setback = UnderpassMargin;
				}
			}
		}
		// Nor across a station's platforms open to the sky.
		for (const TPair<int32, TArray<FVector>>& Platform : DreamCity::Transit::OpenPlatforms(Transit.Transit, FieldAt))
		{
			TArray<FVector2D> Middle;
			for (const FVector& Point : Platform.Value)
			{
				Middle.Add(FVector2D(Point));
			}
			for (const FPolygon& Piece : DreamCityGeometry::Buffer(Middle, /*bClosed*/ false, DreamCity::Transit::CorridorHalfWidth(Transit.Transit.Lines[Platform.Key])))
			{
				FKeepClear& Clear = Underpasses.AddDefaulted_GetRef();
				Clear.Footprint = Piece;
				Clear.Bounds = DreamCityGeometry::PolygonBounds(Piece);
				Clear.Setback = UnderpassMargin;
			}
		}

		// The streets a fill laid along a landmark's ground, and whose: the block they close round it is its ground.
		TMap<FDreamCityId, FDreamCityId> Frontages;
		// What the fills lay, as it would be kept; and what meeting kept roads to their blocks said.
		TArray<FDreamCityKeptStreet> FilledStreets;
		TArray<FDreamCityKeptArea> FilledAreas;
		TArray<FDreamCityDiagnostic> KeptSaid;
		// Which of the roads a hand moved the fills met, and what applying them said (DreamCityRoadEdits.h).
		FDreamCityRoadEditsReport EditsSaid;
		// Each pass's network as it will be once junctions near each other are merged (DreamCity::MergeNearJunctions), with its
		// sub-edges by parent edge: what a block of lanes keeps from its corners, made once for all its blocks.
		struct FMergedPreview
		{
			/** What of the network it was made from tells it from another made at the same place later: its counts. */
			int64 Source = -1;
			FDreamCityNetwork Network;
			TMultiMap<FDreamCityId, int32> ByParent;
		};
		TMap<const FDreamCityNetwork*, TSharedPtr<FMergedPreview>> MergedPreviews;
		const auto Fill = [&Laid, &Clears, &Underpasses, &Overheads, &Definition, &Alleys, &Measures, &Frontages, &Streets, OutOrigins, &FilledStreets, &FilledAreas, &KeptSaid,
			&EditsSaid, &MergedPreviews](const int32 District,
			const FDreamCityFillRules& Rules, const int32 Pass, FDreamCityFillFrame Frame, const FDreamCityNetwork& Network, const FDreamCityBlock& Block,
			TArray<FDreamCityRoad>& Out, FDreamCityFillResult* Patchwork)
		{
			const int32 First = Out.Num();
			// What its roads keep clear of, as far off as the ground asks and their own half width and sidewalk more: the
			// landmarks' grounds, faced by a street where its roads reach one, and where a raised road comes too near the
			// ground to pass under, which its roads are taken back from.
			FName Class;
			switch (Rules.Kind)
			{
			case EDreamCityFillKind::Grid: Class = Rules.Grid.Class; break;
			case EDreamCityFillKind::Organic: Class = Rules.Organic.Class; break;
			case EDreamCityFillKind::Patchwork: Class = Rules.Patchwork.Class; break;
			case EDreamCityFillKind::Tensor: Class = Rules.Tensor.Class; break;
			case EDreamCityFillKind::Fields: Class = Rules.Fields.Class; break;
			case EDreamCityFillKind::Loop: Class = Rules.Loop.Class; break;
			case EDreamCityFillKind::None: break;
			}
			FDreamCityFillRoad Probe;
			Probe.Class = Class;
			const FDreamCityRoad Dressed = Laid(Probe);
			const double Margin = Dressed.Width * 0.5 + FMath::Max(Dressed.Sidewalk, 0.0);
			// Its roads side by side with the widest of the block's own.
			double Widest = 0;
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
				Widest = FMath::Max(Widest, Edge.Width * 0.5 + FMath::Max(Edge.Sidewalk, 0.0));
			}
			Frame.Room = Widest + Margin;
			Frame.Reach = Margin;
			const FBox2D Bounds(Frame.Polygon);
			const auto KeepClearOf = [&Frame, &Bounds, Margin](TArray<FKeepClear>& Grounds, const bool bFrontage)
			{
				for (FKeepClear& Ground : Grounds)
				{
					const double Reach = Ground.Setback + Margin;
					if (!Ground.Bounds.ExpandBy(Reach).Intersect(Bounds))
					{
						continue;
					}
					for (const FPolygon& Grown : Ground.GrownBy(Reach))
					{
						FDreamCityFillObstacle& Obstacle = Frame.Obstacles.AddDefaulted_GetRef();
						Obstacle.Id = Ground.Id;
						Obstacle.Ring = Grown.GetOuter().GetVertices();
						if (DreamCityGeometry::SignedArea(Obstacle.Ring) < 0)
						{
							Algo::Reverse(Obstacle.Ring);
						}
						Obstacle.bFrontage = bFrontage;
					}
				}
			};
			KeepClearOf(Clears, true);
			KeepClearOf(Underpasses, false);
			// And the raised roads high over it: its roads cross under them, but none runs along under one, nor beside it as near
			// as the fill keeps its streets apart -- by their own half width and sidewalk more.
			for (const TPair<FDreamCityFillOverhead, FBox2D>& Over : Overheads)
			{
				if (Over.Value.ExpandBy(Margin).Intersect(Bounds))
				{
					FDreamCityFillOverhead& Added = Frame.Overheads.Add_GetRef(Over.Key);
					Added.HalfWidth += Margin;
				}
			}
			// And the ways for people on foot alone round the block: no street of its ends on one, which no car goes on, nor
			// crosses its steps; it is taken back from one as from a ramp. No lane leaves the block by one.
			for (int32 SideIndex = 0; SideIndex < Block.Sides.Num(); ++SideIndex)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Block.Sides[SideIndex].SubEdge];
				const FDreamCityStreetClass* Way = Streets.Classes.Find(Edge.Class);
				if (!Way || !Way->bFoot || Edge.Points.Num() < 2)
				{
					continue;
				}
				if (Frame.Streets.IsValidIndex(SideIndex))
				{
					Frame.Streets[SideIndex].Reach = -1.0;
				}
				TArray<FVector2D> Line;
				for (const FVector& Point : Edge.Points)
				{
					Line.Add(FVector2D(Point));
				}
				for (const FPolygon& Strip : DreamCityGeometry::Buffer(Line, /*bClosed=*/false, Edge.Width * 0.5 + FMath::Max(Edge.Sidewalk, 0.0) + Margin))
				{
					FDreamCityFillObstacle& Obstacle = Frame.Obstacles.AddDefaulted_GetRef();
					Obstacle.Ring = Strip.GetOuter().GetVertices();
					if (DreamCityGeometry::SignedArea(Obstacle.Ring) < 0)
					{
						Algo::Reverse(Obstacle.Ring);
					}
				}
			}
			// A turn or an orientation asked of each block, at its centre -- its outline's, which no hole in it moves -- from a stream
			// of the block's own.
			const auto Ask = [&Definition, &Measures, &Frame](const int32 Expr, const TCHAR* What)
			{
				FHost Host(Measures, Frame.Centroid, Frame.Area, nullptr, SeedFor(SeedFor(Frame.Seed, Frame.Face), What));
				Host.FrameAxis = Frame.Axis.GetSafeNormal();
				return FMath::DegreesToRadians(DreamCity::Evaluate(Definition.Expressions, Expr, Host));
			};
			// A block mostly where small roads were kept takes those, met to it as it now lies, and is not filled again; any other
			// is filled, round the kept roads that cross it, which stay. The roads drawn by hand are laid as kept ones are.
			TArray<FDreamCityFillRoad> KeptRoads = DreamCity::Kept::Adapt(Definition.KeptStreets, Pass, Frame, KeptSaid);
			KeptRoads.Append(DreamCity::Kept::Adapt(Definition.DrawnStreets, Pass, Frame, KeptSaid, Definition.KeptStreets));
			const bool bKeptBlock = Rules.Kind != EDreamCityFillKind::None && DreamCity::Kept::IsKept(Definition.KeptAreas, Pass, Frame);
			const bool bHandRoads = !KeptRoads.IsEmpty();
			FDreamCityFillResult Result;
			if (bKeptBlock)
			{
				Result.Roads = MoveTemp(KeptRoads);
				Result.Patches = DreamCity::Kept::PatchesIn(Definition.KeptAreas, Pass, Frame);
			}
			else switch (Rules.Kind)
			{
			case EDreamCityFillKind::Grid:
				if (Rules.Grid.TurnExpr != INDEX_NONE || Rules.Grid.bSquare)
				{
					FDreamCityGridSettings Grid = Rules.Grid;
					Grid.Turn = Grid.TurnExpr != INDEX_NONE ? Ask(Grid.TurnExpr, TEXT("fill/turn")) : SquareTurn(Block, Network, Streets, Frame);
					Result = FillGrid(Frame, Grid);
					break;
				}
				Result = FillGrid(Frame, Rules.Grid);
				break;
			case EDreamCityFillKind::Organic:
				Result = FillOrganic(Frame, Rules.Organic);
				break;
			case EDreamCityFillKind::Patchwork:
				Result = FillPatchwork(Frame, Rules.Patchwork);
				break;
			case EDreamCityFillKind::Tensor:
				Result = FillTensor(Frame, Rules.Tensor);
				break;
			case EDreamCityFillKind::Fields:
				if (Rules.Fields.OrientExpr != INDEX_NONE)
				{
					FDreamCityFieldSettings Fields = Rules.Fields;
					Fields.Orient = Ask(Fields.OrientExpr, TEXT("fill/orient"));
					Fields.bOriented = true;
					Result = FillFields(Frame, Fields);
					break;
				}
				Result = FillFields(Frame, Rules.Fields);
				break;
			case EDreamCityFillKind::Loop:
			{
				// How far from the junction at each end of each road round the block a lane keeps: what that junction asks of the
				// road, and what one where a lane meets it square would, as the streets shape junctions -- so the two are never
				// merged, and the lane dragged into the corner -- and a straight between them besides: past each one's crossing
				// the gap its stop line stands back from it, where the paint begins (FDreamCityRoadSurfaceInput::MarkingGap). Kept at
				// the two asks alone, the road between the two junctions was all junction, and a hair more of either than the
				// streets asked of it at the end overlapped them.
				const double Straight = 2.0 * FDreamCityRoadSurfaceInput().MarkingGap;
				// A corner whose junction will be merged with one beside it, later, on the city's whole network, asks of the road
				// what the merged junction will, from where that will stand, and where it drags the road round to it: else the
				// lanes keep from the small junction it is now, and the larger one laid over them is refused, a junction of too
				// many roads (DCT5207). One that will not be merged asks what it does now.
				TSharedPtr<FMergedPreview>& Preview = MergedPreviews.FindOrAdd(&Network);
				if (!Preview.IsValid() || Preview->Source != Network.SubEdges.Num() + Network.Nodes.Num() * 1000003ll)
				{
					Preview = MakeShared<FMergedPreview>();
					Preview->Source = Network.SubEdges.Num() + Network.Nodes.Num() * 1000003ll;
					Preview->Network = Network;
					TArray<FDreamCityDiagnostic> Unsaid;
					TArray<FDreamCityIdentityRecord> Unrecorded;
					DreamCity::MergeNearJunctions(Preview->Network, Streets, /*bRecordRecipes=*/false, Unsaid, Unrecorded);
					for (int32 Index = 0; Index < Preview->Network.SubEdges.Num(); ++Index)
					{
						Preview->ByParent.Add(Preview->Network.SubEdges[Index].Parent, Index);
					}
				}
				const auto AskAt = [&Network, &Streets, &Preview](const int32 SubEdge, const bool bStart)
				{
					const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
					const int32 Node = bStart ? Edge.StartNode : Edge.EndNode;
					const double Own = DreamCity::JunctionAsks(Network, Streets, Node).FindRef(SubEdge);
					const FVector2D At(Network.Nodes[Node].Position);
					const FVector2D Far(bStart ? Edge.Points.Last() : Edge.Points[0]);
					// The same road in the merged network: of its parent edge's sub-edges, the one whose ends lie nearest these, each
					// within MergedReach of where it was; none where the road went, its two ends merged into one junction.
					int32 Best = INDEX_NONE;
					bool bBestStart = true;
					double BestDistance = 2.0 * MergedReach;
					TArray<int32> Candidates;
					Preview->ByParent.MultiFind(Edge.Parent, Candidates);
					for (const int32 Candidate : Candidates)
					{
						const FDreamCitySubEdge& Other = Preview->Network.SubEdges[Candidate];
						for (const bool bOtherStart : { true, false })
						{
							const FVector2D Near(bOtherStart ? Other.Points[0] : Other.Points.Last());
							const FVector2D Away(bOtherStart ? Other.Points.Last() : Other.Points[0]);
							const double Distance = FVector2D::Distance(Near, At) + FVector2D::Distance(Away, Far);
							if (Distance < BestDistance && FVector2D::Distance(Near, At) < MergedReach && FVector2D::Distance(Away, Far) < MergedReach)
							{
								BestDistance = Distance;
								Best = Candidate;
								bBestStart = bOtherStart;
							}
						}
					}
					if (Best == INDEX_NONE)
					{
						return Own;
					}
					const FDreamCitySubEdge& Merged = Preview->Network.SubEdges[Best];
					const int32 MergedNode = bBestStart ? Merged.StartNode : Merged.EndNode;
					const FVector2D MergedAt(Preview->Network.Nodes[MergedNode].Position);
					if (FVector2D::Distance(MergedAt, At) < 1.0)
					{
						return Own;
					}
					// Where the merged junction stands along the road, from where this one stands: farther into it asks the more.
					const FVector2D Into = ((bStart ? FVector2D(Edge.Points[1]) : FVector2D(Edge.Points.Last(1))) - At).GetSafeNormal();
					const double Moved = FMath::Max(0.0, FVector2D::DotProduct(MergedAt - At, Into));
					return FMath::Max(Own, DreamCity::JunctionAsks(Preview->Network, Streets, MergedNode).FindRef(Best) + Moved);
				};
				for (int32 Side = 0; Side < Block.Sides.Num() && Side < Frame.Streets.Num(); ++Side)
				{
					FDreamCityFillStreet& Street = Frame.Streets[Side];
					const int32 SubEdge = Block.Sides[Side].SubEdge;
					const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
					if (Street.Reach < 0 || Street.Line.Num() < 2 || Edge.StartNode == Edge.EndNode)
					{
						continue;
					}
					const FVector2D Along = (Street.Line.Last() - Street.Line[0]).GetSafeNormal();
					const double Lane = DreamCity::JunctionNeed(Streets, { Edge.Class, Edge.Width, FMath::Max(Edge.Sidewalk, 0.0) }, Along,
						{ Dressed.Class, Dressed.Width, FMath::Max(Dressed.Sidewalk, 0.0) }, FVector2D(-Along.Y, Along.X));
					Street.StartKeep = AskAt(SubEdge, /*bStart=*/true) + Lane + Straight;
					Street.EndKeep = AskAt(SubEdge, /*bStart=*/false) + Lane + Straight;
				}
				Result = FillLoop(Frame, Rules.Loop);
				break;
			}
			case EDreamCityFillKind::None:
				break;
			}
			if (!bKeptBlock && !KeptRoads.IsEmpty())
			{
				// What the fill lays again under a kept road's identity -- one a hand moved off it -- is the kept road's.
				TSet<FDreamCityId> KeptIds;
				for (const FDreamCityFillRoad& Road : KeptRoads)
				{
					KeptIds.Add(Road.ParentEdge);
				}
				Result.Roads.RemoveAll([&KeptIds](const FDreamCityFillRoad& Road) { return KeptIds.Contains(Road.ParentEdge); });
				DreamCity::Kept::DropAlongside(Result.Roads, KeptRoads, Frame.Room * 0.5);
				Result.Roads.Append(MoveTemp(KeptRoads));
			}
			// Roads a hand kept or drew go on in the order a fill lays its own -- by identity, its streets along what the block holds
			// last -- so a block that takes them again lays them as its fill did, to the last tie.
			if (bKeptBlock || bHandRoads)
			{
				Result.Roads.StableSort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B)
				{
					return A.Along.IsValid() != B.Along.IsValid() ? !A.Along.IsValid() : A.ParentEdge < B.ParentEdge;
				});
			}
			// What a hand took out of the roads the fill laid, as the city's edits say: before the ends are joined, so the others
			// are joined as if it had not been laid.
			DreamCity::RoadEdits::TakeOutRoads(Definition.RoadEdits, Pass, Frame, Result.Roads, EditsSaid);
			JoinFillEnds(Frame, Result);
			MeetObstacles(Frame, Result);
			if (Rules.Kind != EDreamCityFillKind::None)
			{
				FDreamCityKeptArea& Area = FilledAreas.AddDefaulted_GetRef();
				Area.Block = Frame.Face;
				Area.Pass = Pass;
				Area.Polygon = Frame.Polygon;
				for (const FDreamCityPatch& Patch : Result.Patches)
				{
					Area.Patches.Add(DreamCity::Kept::KeepPatch(Patch));
				}
				for (const FDreamCityFillRoad& Road : Result.Roads)
				{
					// A road drawn by hand is the level's, not the fill's to keep.
					if (!Road.bDrawn)
					{
						FilledStreets.Add(DreamCity::Kept::Keep(Road, Pass, Frame));
					}
				}
			}
			// And bent, as the edits say, once kept as the fill laid them: what a hand bends again is measured along those.
			DreamCity::RoadEdits::BendRoads(Definition.RoadEdits, Pass, Frame, Result.Roads, EditsSaid);
			for (const FDreamCityFillRoad& Road : Result.Roads)
			{
				Out.Add(Laid(Road));
				if (Road.Along.IsValid())
				{
					Frontages.Add(Road.ParentEdge, Road.Along);
				}
			}
			for (const FDreamCityFillAlley& Alley : Result.Alleys)
			{
				// Taken a little past its ends, so it parts the land cleanly where it meets the block's edge.
				const FVector2D Along = (Alley.Points.Last() - Alley.Points[0]).GetSafeNormal();
				const FVector2D A = Alley.Points[0] - Along * 50.0;
				const FVector2D B = Alley.Points.Last() + Along * 50.0;
				const FVector2D Side = FVector2D(-Along.Y, Along.X) * Alley.Width * 0.5;
				Alleys.Add(DreamCityGeometry::RingPolygon({ A - Side, B - Side, B + Side, A + Side }));
			}
			if (Patchwork)
			{
				*Patchwork = MoveTemp(Result);
			}
			for (int32 Index = First; OutOrigins && Index < Out.Num(); ++Index)
			{
				OutOrigins->Laid.Add(Out[Index].ParentEdge, District);
			}
		};
		TArray<FDreamCityRoad> Filled = Roads;
		// The junctions a hand moved that no network has moved yet: each network a later fill's blocks are found in moves those
		// it holds, and writes the roads that moved with them back into Filled (DreamCityRoadEdits.h).
		FDreamCityRoadEdits JunctionsLeft = Definition.RoadEdits;
		TArray<FPatchOf> Patches;
		for (int32 Index = 0; Index < PrimaryBlocks.Blocks.Num(); ++Index)
		{
			const int32 District = DistrictOfPrimary[Index];
			if (District == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityDistrictRules& Rules = Definition.Districts[District];
			const FDreamCityBlock& Block = PrimaryBlocks.Blocks[Index];
			// Each part of a block apart from the rest -- what a road crossing it alone, or touching it at a corner, cuts off -- filled
			// in its own frame.
			TArray<FDreamCityPatch> BlockPatches;
			for (int32 Part = 0; Part < FMath::Max(1, Block.Shape.Num()); ++Part)
			{
				FDreamCityFillResult Patchwork;
				Fill(District, Rules.Fill, 0, FillFrameOf(Primary.Network, Block, Ids[District], Seeds[District], Definition.bRecordRecipes, Part), Primary.Network, Block,
					Filled, &Patchwork);
				BlockPatches.Append(MoveTemp(Patchwork.Patches));
			}
			for (const FDreamCityPatch& Patch : BlockPatches)
			{
				FPatchOf& Of = Patches.AddDefaulted_GetRef();
				Of.Patch = Patch;
				Of.Primary = Index;
				Of.District = District;
				for (const int32 Candidate : Rules.PatchDistricts)
				{
					if (!Definition.Districts.IsValidIndex(Candidate))
					{
						continue;
					}
					const FDreamCityDistrictRules& Patched = Definition.Districts[Candidate];
					FHost Host(Measures, Patch.Site, RingArea(Patch.Polygon), nullptr, Patch.Seed);
					if (Holds(Expressions, Patched.Where, Host) && (Patched.Weight >= 1.0
						|| FDreamCityRandom(SeedFor(Patch.Seed, FString(TEXT("weight/")) + Patched.Name.ToString())).Fraction() < Patched.Weight))
					{
						Of.District = Candidate;
						break;
					}
				}
				// A zone over the patch names its district, unless it names the one the block is already: then the block's own
				// patches go on choosing among its districts.
				if (const int32 Zoned = Zoning.DistrictAt(Patch.Site); Zoned != INDEX_NONE && Zoned != District)
				{
					Of.District = Zoned;
				}
			}
		}

		{
			int32 InParts = 0;
			int32 Holed = 0;
			for (int32 Index = 0; Index < PrimaryBlocks.Blocks.Num(); ++Index)
			{
				const FDreamCityBlock& Block = PrimaryBlocks.Blocks[Index];
				if (DistrictOfPrimary[Index] != INDEX_NONE)
				{
					InParts += Block.Shape.Num() > 1 ? 1 : 0;
					Holed += Block.Shape.ContainsByPredicate([](const FDreamCityArea& Part) { return !Part.Holes.IsEmpty(); }) ? 1 : 0;
				}
			}
			UE_LOG(LogDreamCity, Display, TEXT("Filled the districts' blocks: %d in several parts, %d round a hole"), InParts, Holed);
		}

		// A district whose Where holds in none of the city's blocks, and that no zone names, is never chosen, and nothing of it
		// is built; so is a patch none of its patchwork's patches takes. The compile says so of one after an else (DCT2020);
		// which of the rest are is known only now, the blocks found: said here, at the district or patch, by the same code.
		{
			TSet<int32> Chosen;
			for (const int32 District : DistrictOfPrimary)
			{
				Chosen.Add(District);
			}
			for (const FPatchOf& Of : Patches)
			{
				Chosen.Add(Of.District);
			}
			const auto SayNeverChosen = [&](const TArray<int32>& Order, const FString& Why)
			{
				for (const int32 District : Order)
				{
					if (!Definition.Districts.IsValidIndex(District))
					{
						continue;
					}
					const FDreamCityDistrictRules& Rules = Definition.Districts[District];
					if (Rules.Where == INDEX_NONE)
					{
						// An else: what follows it the compile has said is never chosen.
						if (Rules.Weight >= 1.0)
						{
							break;
						}
						continue;
					}
					if (!Chosen.Contains(District))
					{
						FDreamCityDiagnostic& Diagnostic = Early.AddDefaulted_GetRef();
						Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
						Diagnostic.Code = TEXT("DCT2020");
						Diagnostic.Message = FString::Printf(TEXT("%s %s is never chosen: %s"), bPatchOnly[District] ? TEXT("patch") : TEXT("district"), *Rules.Name.ToString(), *Why);
						Diagnostic.Ids = { Ids[District] };
					}
				}
			};
			TArray<int32> PrimaryOrder;
			for (int32 District = 0; District < NumDistricts; ++District)
			{
				if (!bPatchOnly[District])
				{
					PrimaryOrder.Add(District);
				}
			}
			SayNeverChosen(PrimaryOrder, TEXT("its Where holds in none of the city's blocks, and no zone names it"));
			// A patchwork's patches, where the patchwork has blocks of its own: one that has none is said itself.
			for (int32 District = 0; District < NumDistricts; ++District)
			{
				const TArray<int32>& Order = Definition.Districts[District].PatchDistricts;
				if (!Order.IsEmpty() && DistrictOfPrimary.Contains(District))
				{
					SayNeverChosen(Order, FString::Printf(TEXT("none of %s's patches takes it, and no zone names it"), *Definition.Districts[District].Name.ToString()));
				}
			}
		}

		// The blocks a patchwork made, each filled as its patch's district says.
		const auto PatchOf = [&Patches](const int32 PrimaryIndex, const FVector2D& Point) -> const FPatchOf*
		{
			const FPatchOf* Nearest = nullptr;
			for (const FPatchOf& Of : Patches)
			{
				if (Of.Primary == PrimaryIndex && (!Nearest || FVector2D::DistSquared(Point, Of.Patch.Site) < FVector2D::DistSquared(Point, Nearest->Patch.Site)))
				{
					Nearest = &Of;
				}
			}
			return Nearest;
		};
		if (!Patches.IsEmpty())
		{
			FDreamCityNetworkResult Middle = LayoutCache ? LayoutCache->RoadNetwork(Filled, NetworkSettings, Runner) : BuildRoadNetwork(Filled, NetworkSettings, Runner);
			// Its junctions moved where a hand moved them, the roads with them, and refined as the layout will be, so the patches
			// fill the blocks the layout leaves.
			DreamCity::RoadEdits::MoveJunctionsAndRoads(Middle.Network, JunctionsLeft, Filled, EditsSaid.Diagnostics);
			RefineNetwork(Middle.Network, Definition.Pipeline, Streets);
			const FDreamCityBlocksResult MiddleBlocks = FindBlocks(Middle.Network);
			TArray<FDreamCityRoad> Streets2;
			for (const FDreamCityBlock& Block : MiddleBlocks.Blocks)
			{
				const FPatchOf* Of = PatchOf(ContainingBlock(PrimaryBlocks.Blocks, Block), Block.Centroid);
				if (Of && Of->District != DistrictOfPrimary[Of->Primary])
				{
					for (int32 Part = 0; Part < FMath::Max(1, Block.Shape.Num()); ++Part)
					{
						Fill(Of->District, Definition.Districts[Of->District].Fill, 1, FillFrameOf(Middle.Network, Block, Of->Patch.Id, Of->Patch.Seed,
							Definition.bRecordRecipes, Part), Middle.Network, Block, Streets2, nullptr);
					}
				}
			}
			Filled.Append(Streets2);
		}

		// The blocks the fills closed, each laid again by its district's Infill: its lanes, its ways on foot through them. Numbered
		// from the district's or the patch's own identity, "infill", so they never take a number a fill gave.
		if (Definition.Districts.ContainsByPredicate([](const FDreamCityDistrictRules& Rules) { return Rules.Infill.Kind != EDreamCityFillKind::None; }))
		{
			FDreamCityNetworkResult Closed = LayoutCache ? LayoutCache->RoadNetwork(Filled, NetworkSettings, Runner) : BuildRoadNetwork(Filled, NetworkSettings, Runner);
			DreamCity::RoadEdits::MoveJunctionsAndRoads(Closed.Network, JunctionsLeft, Filled, EditsSaid.Diagnostics);
			RefineNetwork(Closed.Network, Definition.Pipeline, Streets);
			const FDreamCityBlocksResult ClosedBlocks = FindBlocks(Closed.Network);
			TArray<FDreamCityRoad> Lanes;
			int32 Infilled = 0;
			int32 InParts = 0;
			for (const FDreamCityBlock& Block : ClosedBlocks.Blocks)
			{
				const int32 PrimaryIndex = ContainingBlock(PrimaryBlocks.Blocks, Block);
				if (PrimaryIndex == INDEX_NONE || DistrictOfPrimary[PrimaryIndex] == INDEX_NONE)
				{
					continue;
				}
				const FPatchOf* Of = PatchOf(PrimaryIndex, Block.Centroid);
				const int32 District = Of ? Of->District : DistrictOfPrimary[PrimaryIndex];
				const FDreamCityFillRules& Infill = Definition.Districts[District].Infill;
				if (Infill.Kind == EDreamCityFillKind::None)
				{
					continue;
				}
				const FDreamCityId Id = FDreamCityIdBuilder(EDreamCityIdKind::District, Of ? Of->Patch.Id : Ids[District]).Text(TEXT("infill")).Build();
				for (int32 Part = 0; Part < FMath::Max(1, Block.Shape.Num()); ++Part)
				{
					Fill(District, Infill, 2, FillFrameOf(Closed.Network, Block, Id, SeedFor(Of ? Of->Patch.Seed : Seeds[District], TEXT("infill")),
						Definition.bRecordRecipes, Part), Closed.Network, Block, Lanes, nullptr);
				}
				++Infilled;
				InParts += Block.Shape.Num() > 1 ? 1 : 0;
			}
			UE_LOG(LogDreamCity, Display, TEXT("Laid the districts' infills: %d roads in %d of %d blocks, %d of them in several parts"), Lanes.Num(), Infilled,
				ClosedBlocks.Blocks.Num(), InParts);
			Filled.Append(Lanes);
		}
		// Every fill laid: what a hand moved of a road none of them laid is said.
		DreamCity::RoadEdits::SayUnmet(Definition.RoadEdits, EditsSaid);

		// Every street laid, the megastructures' stairs up onto their roofs, along the streets they front: those the .dct draws and
		// those the fills laid alike, a grid's round a megastructure built across its blocks. Each kept clear of every street on
		// the ground. One asked for its stairs that lays none says why, edge by edge (DCT5306).
		TSet<FGuid> MegastructureStairs;
		for (const FDreamCityMegastructureStairs& Asked : Definition.MegastructureStairs)
		{
			FDreamCityMegastructureSpec Spec = Asked.Spec;
			for (const FDreamCityRoad& Road : Filled)
			{
				const FDreamCityRoadClass* Class = ClassOf(Road.Class);
				if (Road.Kind == EDreamCityRoadKind::Road && Road.Layer == 0 && Road.Points.Num() >= 2 && !(Class && Class->Street.bFoot))
				{
					Spec.Streets.Add(Road.Points);
					Spec.HalfWidths.Add(Road.Width * 0.5);
					Spec.Sidewalks.Add(Road.Sidewalk);
					Spec.Laid.Add(!Road.Source.IsValid());
				}
			}
			TArray<TArray<FVector>> Stairs;
			TArray<FString> WhyNone;
			DreamCity::MakeMegastructureStairs(Spec, Stairs, &WhyNone);
			UE_LOG(LogDreamCity, Display, TEXT("Laid megastructure %s's stairs: %d"), *Asked.Name, Stairs.Num());
			for (int32 Index = 0; Index < Stairs.Num(); ++Index)
			{
				FDreamCityRoad& Road = Filled.AddDefaulted_GetRef();
				Road.Source = DreamCity::MegastructureStairSource(Asked.Name, Index);
				Road.Points = MoveTemp(Stairs[Index]);
				Road.Class = Asked.Class;
				Road.Layer = Asked.Layer;
				Road.Width = Spec.StairWidth;
				Road.Sidewalk = Asked.Sidewalk;
				MegastructureStairs.Add(Road.Source);
				if (OutOrigins)
				{
					OutOrigins->Drawn.Add(ParentEdgeId(SourceId(Road.Source)), Road.Source);
				}
			}
			if (Stairs.IsEmpty())
			{
				Early.Add(LandmarkDiagnostic(TEXT("DCT5306"), FString::Printf(TEXT("megastructure %s lays none of its stairs up onto its roof: %s"), *Asked.Name,
					*FString::Join(WhyNone, TEXT("; "))), { LandmarkId(City, FName(Asked.Name + TEXT("/podium")), false, nullptr) }));
			}
		}

		// The layout, every block cut by its district's rules; reserved blocks whole.
		FDreamCityLayoutInput Input;
		Input.City = Definition.City;
		Input.Seed = Definition.Seed;
		Input.Roads = MoveTemp(Filled);
		Input.Streets = Streets;
		// The steps that run unless the city names them join its own: they are about the roads the layout keeps, and the blocks a
		// patchwork is filled in are found before they run, so that a change to one road does not number every street of a patch anew.
		Input.Pipeline = WithDefaultSteps(Definition.Pipeline);
		// The junctions no network a fill's blocks were found in has moved, moved once the layout's roads are fused.
		Input.Edits = MoveTemp(JunctionsLeft);
		Input.FuseTolerance = Definition.FuseTolerance;
		Input.bRecordRecipes = Definition.bRecordRecipes;
		Input.Decks = Decks;
		// Each round of the layout below cuts again only the blocks a dropped road changed, and a build after another
		// only those its changes reach.
		Input.LotCache = LotCache;
		Input.LayoutCache = LayoutCache;
		if (LotCache)
		{
			LotCache->BeginBuild();
		}
		ON_SCOPE_EXIT
		{
			if (LotCache)
			{
				LotCache->EndBuild();
			}
		};
		TArray<int32> DistrictOfBlock;
		TArray<FName> ReservedFor;
		const auto MakeLayout = [&]()
		{
			return BuildLayout(Input, [&](const FDreamCityLayout& Partial)
			{
				const int32 NumBlocks = Partial.Blocks.Num();
				DistrictOfBlock.Init(INDEX_NONE, NumBlocks);
				ReservedFor.Init(NAME_None, NumBlocks);
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					const FDreamCityBlock& Block = Partial.Blocks[Index];
					const int32 PrimaryIndex = ContainingBlock(PrimaryBlocks.Blocks, Block);
					if (PrimaryIndex == INDEX_NONE)
					{
						continue;
					}
					const FPatchOf* Of = PatchOf(PrimaryIndex, Block.Centroid);
					DistrictOfBlock[Index] = Of ? Of->District : DistrictOfPrimary[PrimaryIndex];
					// A zone over the block moves it out of its primary block's district: its fill was laid for that one, but its
					// lots, reservations and every rule after them are the zone's district's.
					if (const int32 Zoned = Zoning.DistrictAt(Block.Centroid); Zoned != INDEX_NONE && Zoned != DistrictOfPrimary[PrimaryIndex])
					{
						DistrictOfBlock[Index] = Zoned;
					}
				}

				// A zone over a block says whether it is reserved, and as what; the district's reservations leave those blocks out.
				// Where it says so is the block's centroid, as for a district.
				TArray<const FDreamCityZone*> ReservedBy;
				ReservedBy.Init(nullptr, NumBlocks);
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					ReservedBy[Index] = Zoning.Find(Partial.Blocks[Index].Centroid, &FDreamCityZoneRules::bReserve);
				}

				// Each district's reservations over its own blocks.
				Measures.TakeRoads(Partial.Network);
				for (int32 District = 0; District < NumDistricts; ++District)
				{
					const FDreamCityDistrictRules& Zone = Definition.Districts[District];
					if (Zone.Reserve.IsEmpty())
					{
						continue;
					}
					TArray<int32> Members;
					TArray<FDreamCityReserveCandidate> Candidates;
					for (int32 Index = 0; Index < NumBlocks; ++Index)
					{
						if (DistrictOfBlock[Index] != District || ReservedBy[Index])
						{
							continue;
						}
						const FDreamCityBlock& Block = Partial.Blocks[Index];
						Members.Add(Index);
						FDreamCityReserveCandidate& Candidate = Candidates.AddDefaulted_GetRef();
						Candidate.Block = Block.Id;
						Candidate.Area = Block.Area;
						for (int32 Reservation = 0; Reservation < Zone.Reserve.Num(); ++Reservation)
						{
							if (Zone.Reserve[Reservation].Count > 0)
							{
								const int32 Score = Zone.ReserveScores.IsValidIndex(Reservation) ? Zone.ReserveScores[Reservation] : INDEX_NONE;
								FHost Host(Measures, Block.Centroid, Block.Area, nullptr, SeedFor(Seeds[District], Block.Id));
								Candidate.Scores.Add(Score == INDEX_NONE ? 0.0 : Evaluate(Expressions, Score, Host));
							}
						}
					}
					const TArray<FName> Reserved = ReserveBlocks(Candidates, Zone.Reserve, Seeds[District]);
					for (int32 Member = 0; Member < Members.Num(); ++Member)
					{
						ReservedFor[Members[Member]] = Reserved[Member];
					}
				}
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					if (!ReservedBy[Index])
					{
						continue;
					}
					switch (ReservedBy[Index]->Rules.Reserve)
					{
					case EDreamCityZoneReserve::Park:
						ReservedFor[Index] = TEXT("Park");
						break;
					case EDreamCityZoneReserve::Plaza:
						ReservedFor[Index] = TEXT("Plaza");
						break;
					case EDreamCityZoneReserve::Square:
						ReservedFor[Index] = TEXT("Square");
						break;
					case EDreamCityZoneReserve::None:
						ReservedFor[Index] = NAME_None;
						break;
					}
				}

				// The blocks reserved as open ground, and the blocks on either side of every street.
				TArray<TOptional<EDreamCityOpenKind>> OpenOf;
				OpenOf.SetNum(NumBlocks);
				TMap<int32, TArray<TPair<int32, bool>>> BlocksAlong;
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					EDreamCityOpenKind Kind;
					if (OpenKindOfReservation(ReservedFor[Index], Kind))
					{
						OpenOf[Index] = Kind;
					}
					// A block a fill closed round a landmark with streets along its ground is that ground, open for the lots across
					// them to face.
					for (const FDreamCityBlockSide& Side : Partial.Blocks[Index].Sides)
					{
						const FDreamCityId* Landmark = Frontages.Find(Partial.Network.SubEdges[Side.SubEdge].Parent);
						const FKeepClear* Ground = Landmark ? Clears.FindByPredicate([Landmark](const FKeepClear& Clear) { return Clear.Id == *Landmark; }) : nullptr;
						if (Ground && Ground->Setback > 0 && Partial.Blocks[Index].Shape.ContainsByPredicate([Ground](const FDreamCityArea& Area)
							{
								return DreamCityGeometry::PointInPolygon(Ground->Bounds.GetCenter(), DreamCityGeometry::ToPolygon(Area));
							}))
						{
							OpenOf[Index] = EDreamCityOpenKind::Plaza;
							break;
						}
					}
					for (const FDreamCityBlockSide& Side : Partial.Blocks[Index].Sides)
					{
						BlocksAlong.FindOrAdd(Side.SubEdge).Emplace(Index, Side.bRight);
					}
				}

				TArray<FDreamCityLotRules> Rules;
				for (int32 Index = 0; Index < NumBlocks; ++Index)
				{
					const int32 District = DistrictOfBlock[Index];
					FDreamCityLotRules& BlockRules = Rules.Add_GetRef(District != INDEX_NONE ? Definition.Districts[District].Lots : FDreamCityLotRules());
					BlockRules.District = District != INDEX_NONE ? Ids[District] : FDreamCityId();
					if (GroundField.IsSet())
					{
						BlockRules.GroundAt = [&GroundField](const FVector2D& Point) { return GroundField.At(Point); };
					}
					// A field is one lot, and so is a block reserved whole.
					BlockRules.bWhole |= !ReservedFor[Index].IsNone() || (District != INDEX_NONE && Definition.Districts[District].Fill.Kind == EDreamCityFillKind::Fields);
					if (const FDreamCityZone* Zone = Zoning.Find(Partial.Blocks[Index].Centroid, &FDreamCityZoneRules::bParty))
					{
						BlockRules.bPartyWalls = Zone->Rules.Party == EDreamCityZoneParty::Shared;
					}
					FBox2D BlockBounds(ForceInit);
					for (const FDreamCityArea& Area : Partial.Blocks[Index].Shape)
					{
						for (const FVector2D& Point : Area.Outer.Points)
						{
							BlockBounds += Point;
						}
					}
					for (FKeepClear& Clear : Clears)
					{
						if (BlockBounds.Intersect(Clear.Bounds.ExpandBy(Clear.Setback)))
						{
							for (const FPolygon& Kept : Clear.GrownBy(Clear.Setback))
							{
								// The ground round a landmark is the public's, for the lots round it to face; the landmark's own
								// footprint is a building.
								if (Clear.Setback > 0)
								{
									BlockRules.OpenGround.Add({ EDreamCityOpenKind::Plaza, Kept.GetOuter().GetVertices() });
								}
								else
								{
									BlockRules.KeepOut.Add(Kept.GetOuter().GetVertices());
								}
							}
						}
					}
					for (const FPolygon& Alley : Alleys)
					{
						if (BlockBounds.Intersect(DreamCityGeometry::PolygonBounds(Alley)))
						{
							BlockRules.KeepOut.Add(Alley.GetOuter().GetVertices());
						}
					}
					// The ground under a deck is the public's, for its columns to stand on and the lots round it to face.
					for (int32 Deck = 0; Deck < Decks.Num(); ++Deck)
					{
						if (BlockBounds.Intersect(DeckBounds[Deck]))
						{
							BlockRules.OpenGround.Add({ EDreamCityOpenKind::Plaza, Decks[Deck].Outline });
						}
					}
					for (int32 Over = 0; Over < Overhead.Num(); ++Over)
					{
						if (BlockBounds.Intersect(OverheadBounds[Over]))
						{
							BlockRules.Overhead.Add(Overhead[Over]);
						}
					}
					for (const FDreamCityRoadClass& Class : Definition.Classes)
					{
						BlockRules.RaisedClearance.Add(Class.Name, Class.Clearance);
						if (Class.bThrough)
						{
							BlockRules.Through.Add(Class.Name);
						}
					}
					// A plaza, a square or a park lying across a street from the block.
					for (const FDreamCityBlockSide& Side : Partial.Blocks[Index].Sides)
					{
						for (const TPair<int32, bool>& Across : BlocksAlong.FindRef(Side.SubEdge))
						{
							if (Across.Key != Index && Across.Value != Side.bRight && OpenOf[Across.Key].IsSet())
							{
								BlockRules.OpenAcross.Add(Partial.Network.SubEdges[Side.SubEdge].Id, OpenOf[Across.Key].GetValue());
							}
						}
					}
				}
				return Rules;
			}, Runner);
		};
		FDreamCityLayout Layout = MakeLayout();

		// Dead ends a fill laid that their junctions pave over are left out, and blocks left with no lot give up a road a
		// fill laid and join a neighbour; the layout is made again: three rounds at most, as each can leave a merged block
		// still too small.
		const auto RankOf = [&ClassOf](const FName Class)
		{
			const FDreamCityRoadClass* Found = ClassOf(Class);
			return Found ? Found->Street.Rank : 0;
		};
		// A way on foot alone that a street a fill laid crosses near the ground -- a stair, coming within FootClear of the street's
		// line where it runs less than UnderpassHeight off the ground -- is left out: the street goes on, as a stair the .dct
		// draws keeps off a street drawn there. Whether any was. A megastructure's are laid after the fills, clear of their streets
		// already, on the sidewalk of one: they stay.
		const auto LeaveOutStairsInTheWay = [&Streets, &GroundField, &LotBaseZ, &MegastructureStairs](TArray<FDreamCityRoad>& Laying)
		{
			TArray<TArray<FVector2D>> FillLines;
			TArray<double> FillReach;
			for (const FDreamCityRoad& Road : Laying)
			{
				if (!Road.Source.IsValid() && Road.Layer == 0 && Road.Kind == EDreamCityRoadKind::Road && Road.Points.Num() >= 2)
				{
					TArray<FVector2D>& Line = FillLines.AddDefaulted_GetRef();
					for (const FVector& Point : Road.Points)
					{
						Line.Add(FVector2D(Point));
					}
					FillReach.Add(Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0) + FootClear);
				}
			}
			const auto GroundAt = [&GroundField, &LotBaseZ](const FVector2D& Point)
			{
				if (GroundField.IsSet())
				{
					return GroundField.At(Point);
				}
				FDreamCityLot Spot;
				Spot.Polygon = { Point };
				return LotBaseZ ? LotBaseZ(Spot) : 0.0;
			};
			return Laying.RemoveAll([&FillLines, &FillReach, &Streets, &GroundAt, &MegastructureStairs](const FDreamCityRoad& Road)
			{
				const FDreamCityStreetClass* Class = Streets.Classes.Find(Road.Class);
				if (FillLines.IsEmpty() || !Class || !Class->bFoot || Road.Layer == 0 || !Road.Source.IsValid() || Road.Points.Num() < 2
					|| MegastructureStairs.Contains(Road.Source))
				{
					return false;
				}
				for (int32 Index = 0; Index + 1 < Road.Points.Num(); ++Index)
				{
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(FVector2D(Road.Points[Index]), FVector2D(Road.Points[Index + 1])) / UnderpassStep));
					for (int32 Step = 0; Step <= Steps; ++Step)
					{
						const FVector Point = FMath::Lerp(Road.Points[Index], Road.Points[Index + 1], double(Step) / Steps);
						if (FMath::Abs(Point.Z - GroundAt(FVector2D(Point))) >= UnderpassHeight)
						{
							continue;
						}
						for (int32 Line = 0; Line < FillLines.Num(); ++Line)
						{
							if (DreamCityGeometry::ClosestOnPolyline(FVector2D(Point), FillLines[Line], /*bClosed=*/false).Distance < FillReach[Line] + Road.Width * 0.5)
							{
								return true;
							}
						}
					}
				}
				return false;
			});
		};

		for (int32 Round = 0; Round < 3; ++Round)
		{
			FRoadDrops Drops;
			SwallowedStubDrops(Layout, Input.Roads, Streets, Drops);
			UnbuiltBlockDrops(Layout, DistrictOfBlock, Input.Roads, RankOf, Clears, Decks, Drops);
			if (Drops.IsEmpty())
			{
				break;
			}
			Input.Roads = DropFromRoads(Input.Roads, Drops, Definition.bRecordRecipes, OutOrigins ? &OutOrigins->Laid : nullptr);
			Layout = MakeLayout();
		}
		// The stations' stairs, down to the streets settled now -- an underground station's entrances, down from them -- and the
		// platforms they reach, walked along: laid above everything else, or below it, they meet nothing but the sidewalks they
		// come to and the platforms.
		const bool bStairsInTheWay = LeaveOutStairsInTheWay(Input.Roads) > 0;
		const TArray<FDreamCityStationStair> StationStairs = DreamCity::StationStairs(Transit.Transit, Definition.RailClasses, Definition.Classes, Input.Roads, Definition.Kerb);
		DreamCity::StationExits(Transit.Transit, StationStairs);
		if (!StationStairs.IsEmpty())
		{
			int32 Highest = 0;
			int32 Lowest = 0;
			for (const FDreamCityRoad& Road : Input.Roads)
			{
				Highest = FMath::Max(Highest, Road.Layer);
				Lowest = FMath::Min(Lowest, Road.Layer);
			}
			for (const FDreamCityStationStair& Stair : StationStairs)
			{
				FDreamCityRoad& Road = Input.Roads.Add_GetRef(Stair.Road);
				Road.Layer = Stair.bUnder ? Lowest - 1 : Highest + 1;
				if (Stair.bLift)
				{
					Input.Lifts.Add(Stair.Lift);
				}
			}
			Input.Platforms = DreamCity::PlatformDecks(Transit.Transit, StationStairs);
		}
		if (bStairsInTheWay || !StationStairs.IsEmpty())
		{
			Layout = MakeLayout();
		}
		// The district each block is zoned, as the roads a fill laid were noted with theirs.
		for (int32 Block = 0; OutOrigins && Block < Layout.Blocks.Num(); ++Block)
		{
			if (DistrictOfBlock.IsValidIndex(Block) && DistrictOfBlock[Block] != INDEX_NONE)
			{
				OutOrigins->Zoned.Add(Layout.Blocks[Block].Id, DistrictOfBlock[Block]);
			}
		}

		// Project bases before zoning reads clearance. Raised roads retain their absolute heights.
		const auto SetLotBase = [&LotBaseZ](FDreamCityLot& Lot)
		{
			if (LotBaseZ)
			{
				const double BaseZ = LotBaseZ(Lot);
				if (double* Clearance = Lot.Values.Find(LotValues::Clearance))
				{
					*Clearance += Lot.BaseZ - BaseZ;
				}
				Lot.BaseZ = BaseZ;
			}
		};

		// Every lot's height and grammar; lots of no district are left open.
		Measures.TakeRoads(Layout.Network);
		Layout.Lots.RemoveAll([&Layout, &DistrictOfBlock](const FDreamCityLot& Lot)
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			return Block == INDEX_NONE || !DistrictOfBlock.IsValidIndex(Block) || DistrictOfBlock[Block] == INDEX_NONE;
		});
		// A reserved block whose land the dead ends in it leave in several parts is reserved in its largest; the rest is
		// left open.
		TMap<int32, const FDreamCityLot*> ReservedLot;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			if (ReservedFor[Block].IsNone())
			{
				continue;
			}
			const FDreamCityLot*& Largest = ReservedLot.FindOrAdd(Block);
			const double Area = Lot.Values.FindRef(LotValues::Area);
			if (!Largest || Area > Largest->Values.FindRef(LotValues::Area) || (Area == Largest->Values.FindRef(LotValues::Area) && Lot.Id < Largest->Id))
			{
				Largest = &Lot;
			}
		}
		TSet<FDreamCityId> ReservedIds;
		for (const TPair<int32, const FDreamCityLot*>& Reserved : ReservedLot)
		{
			ReservedIds.Add(Reserved.Value->Id);
		}
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			SetLotBase(Lot);
			const int32 Block = Layout.FindBlock(Lot.Face);
			const FDreamCityDistrictRules& Rules = Definition.Districts[DistrictOfBlock[Block]];
			FVector2D Centroid = FVector2D::ZeroVector;
			for (const FVector2D& Point : Lot.Polygon)
			{
				Centroid += Point / FMath::Max(Lot.Polygon.Num(), 1);
			}
			// A zone over the lot -- by its centre -- says its grammar, height, setbacks and coverage in the district's place,
			// each from a stream of the lot's own named for the zone.
			const FVector2D Centre = DreamCityGeometry::Centroid(Lot.Polygon);
			if (!ReservedFor[Block].IsNone())
			{
				if (ReservedIds.Contains(Lot.Id))
				{
					Lot.Grammar = ReservedFor[Block];
					Lot.Values.Add(LotValues::Reserved, 1.0);
				}
			}
			else if (const FDreamCityZone* Zone = Zoning.Find(Centre, &FDreamCityZoneRules::bGrammar))
			{
				TArray<double> Weights;
				for (const FDreamCityZoneGrammar& Grammar : Zone->Rules.Grammars)
				{
					Weights.Add(Grammar.Weight);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zone/grammar")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Grammar = Pick != INDEX_NONE ? Zone->Rules.Grammars[Pick].Name : NAME_None;
			}
			else if (!Rules.Grammars.IsEmpty())
			{
				TArray<double> Weights;
				for (const TPair<FName, double>& Grammar : Rules.Grammars)
				{
					Weights.Add(Grammar.Value);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zoning/grammar")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Grammar = Pick != INDEX_NONE ? Rules.Grammars[Pick].Key : NAME_None;
			}
			// What the lot is for: a reservation's own name, else a zone's use or the district's, drawn as its grammar is.
			if (!ReservedFor[Block].IsNone())
			{
				if (ReservedIds.Contains(Lot.Id))
				{
					Lot.Use = ReservedFor[Block];
				}
			}
			else if (const FDreamCityZone* Zone = Zoning.Find(Centre, &FDreamCityZoneRules::bUse))
			{
				TArray<double> Weights;
				for (const FDreamCityZoneUse& Use : Zone->Rules.Uses)
				{
					Weights.Add(Use.Weight);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zone/use")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Use = Pick != INDEX_NONE ? Zone->Rules.Uses[Pick].Name : NAME_None;
			}
			else if (!Rules.Uses.IsEmpty())
			{
				TArray<double> Weights;
				for (const TPair<FName, double>& Use : Rules.Uses)
				{
					Weights.Add(Use.Value);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zoning/use")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Use = Pick != INDEX_NONE ? Rules.Uses[Pick].Key : NAME_None;
			}
			// The yard grammar the ground round its building is dressed with: a zone's, else the district's.
			const FDreamCityZone* YardZone = Zoning.Find(Centre, &FDreamCityZoneRules::bYard);
			Lot.Yard = YardZone ? YardZone->Rules.Yard : Rules.Yard;
			if (Rules.Fill.Kind == EDreamCityFillKind::Fields && ReservedFor[Block].IsNone())
			{
				Lot.Values.Add(LotValues::Field, 1.0);
				Lot.Values.Add(LotValues::Hedge, Rules.Fill.Fields.Hedge);
			}
			if (const FDreamCityZone* Zone = Zoning.Find(Centre, &FDreamCityZoneRules::bHeight))
			{
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zone/height")));
				Lot.Values.Add(LotValues::Height, Zone->Rules.Height.Draw(Random));
			}
			else if (Rules.Height != INDEX_NONE)
			{
				FHost Host(Measures, Centroid, Layout.Blocks[Block].Area, &Lot, SeedFor(Lot.Seed, TEXT("zoning/height")));
				Lot.Values.Add(LotValues::Height, Evaluate(Expressions, Rules.Height, Host));
			}
			// The district's setbacks and coverage, each asked of the lot as its height is and kept on it, so whatever grows
			// the lot -- the bake, a lot grown at run time -- stands its building in the same place.
			struct FEnvelopeValue
			{
				int32 Expression;
				FName Key;
				const TCHAR* Stream;
			};
			const FEnvelopeValue Envelope[] = {
				{ Rules.StreetSetback, LotValues::StreetSetback, TEXT("zoning/street_setback") },
				{ Rules.SideSetback, LotValues::SideSetback, TEXT("zoning/side_setback") },
				{ Rules.RearSetback, LotValues::RearSetback, TEXT("zoning/rear_setback") },
				{ Rules.Coverage, LotValues::Coverage, TEXT("zoning/coverage") },
			};
			for (const FEnvelopeValue& Value : Envelope)
			{
				if (Value.Expression != INDEX_NONE)
				{
					FHost Host(Measures, Centroid, Layout.Blocks[Block].Area, &Lot, SeedFor(Lot.Seed, Value.Stream));
					Lot.Values.Add(Value.Key, Evaluate(Expressions, Value.Expression, Host));
				}
			}
			if (const FDreamCityZone* Zone = Zoning.Find(Centre, &FDreamCityZoneRules::bSetback))
			{
				const FDreamCityZoneLength* const Drawn[] = { &Zone->Rules.Setback.Street, &Zone->Rules.Setback.Sides, &Zone->Rules.Setback.Rear };
				const FName Keys[] = { LotValues::StreetSetback, LotValues::SideSetback, LotValues::RearSetback };
				const TCHAR* const Streams[] = { TEXT("zone/street_setback"), TEXT("zone/side_setback"), TEXT("zone/rear_setback") };
				for (int32 Each = 0; Each < UE_ARRAY_COUNT(Drawn); ++Each)
				{
					FDreamCityRandom Random(SeedFor(Lot.Seed, Streams[Each]));
					Lot.Values.Add(Keys[Each], Drawn[Each]->Draw(Random));
				}
			}
			if (const FDreamCityZone* Zone = Zoning.Find(Centre, &FDreamCityZoneRules::bCoverage))
			{
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zone/coverage")));
				Lot.Values.Add(LotValues::Coverage, Zone->Rules.Coverage.Draw(Random));
			}
		}
		// And a block's land no lot holds, the block's: a zone's over its centroid, else its district's.
		for (FDreamCityOpenLand& Land : Layout.OpenLand)
		{
			const int32 Block = Layout.FindBlock(Land.Block);
			if (Block == INDEX_NONE || !DistrictOfBlock.IsValidIndex(Block) || DistrictOfBlock[Block] == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityZone* Zone = Zoning.Find(Layout.Blocks[Block].Centroid, &FDreamCityZoneRules::bYard);
			Land.Yard = Zone ? Zone->Rules.Yard : Definition.Districts[DistrictOfBlock[Block]].Yard;
		}
		// The raised ways of the classes that say Through, which pass through the buildings along them.
		TMap<FName, double> ThroughClasses;
		for (const FDreamCityRoadClass& Class : Definition.Classes)
		{
			if (Class.bThrough)
			{
				ThroughClasses.Add(Class.Name, Class.Clearance);
			}
		}
		const TArray<FDreamCityThroughWay> Ways = DreamCity::ThroughWays(Layout.Network, ThroughClasses, Transit.Transit);

		// Landmarks: each a lot of its own on its footprint, with the grammar and height it was given.
		TArray<FDreamCityLot> Landmarks;
		TArray<int32> LandmarkHeights;
		TArray<int32> LandmarkDecks;
		TArray<double> LandmarkArches;
		TArray<bool> LandmarkUnderDeck;
		TArray<bool> LandmarkUnderLine;
		TMap<FName, int32> ClassRanks;
		for (const FDreamCityRoadClass& Class : Definition.Classes)
		{
			ClassRanks.Add(Class.Name, Class.Street.Rank);
		}
		for (int32 Index = 0; Index < AllLandmarks.Num(); ++Index)
		{
			const FDreamCityLandmark& Landmark = AllLandmarks[Index];
			if (Landmark.Footprint.Num() < 3)
			{
				continue;
			}
			FString Recipe;
			const FDreamCityId Id = LandmarkId(City, Landmark.Name, Definition.bRecordRecipes, &Recipe);
			FDreamCityLot& Lot = Landmarks.Add_GetRef(LandmarkLot(Layout, Landmark, Id, ClassRanks));
			Lot.Use = Landmark.Use;
			Lot.Story = Landmark.Story;
			Lot.Yard = Landmark.Yard;
			LandmarkHeights.Add(Landmark.Height);
			LandmarkArches.Add(Landmark.Arch);
			LandmarkUnderDeck.Add(Landmark.bUnderDeck);
			LandmarkUnderLine.Add(Landmark.bUnderLine);
			SetLotBase(Lot);
			// On a deck, it stands on the deck, whatever runs under it; one under the deck its roof is stands under it, nothing on
			// its roof.
			const int32 Deck = Landmark.bUnderDeck ? INDEX_NONE : DeckUnder(Landmark.Footprint);
			if (Landmark.bUnderDeck)
			{
				Lot.Values.Add(LotValues::Through, 1.0);
			}
			LandmarkDecks.Add(Deck);
			if (Deck != INDEX_NONE)
			{
				Lot.BaseZ = Decks[Deck].Z;
			}
			if (!Lot.Face.IsValid() && Deck == INDEX_NONE)
			{
				Layout.Diagnostics.Add(LandmarkDiagnostic(TEXT("DCT5303"), FString::Printf(TEXT("landmark %s stands in no block: outside the city, or on a road"), *TitleOf(Landmark)), { Id }));
			}
			if (!Landmark.Grammars.IsEmpty())
			{
				TArray<double> Weights;
				for (const TPair<FName, double>& Grammar : Landmark.Grammars)
				{
					Weights.Add(Grammar.Value);
				}
				FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zoning/grammar")));
				const int32 Pick = Random.Weighted(Weights);
				Lot.Grammar = Pick != INDEX_NONE ? Landmark.Grammars[Pick].Key : NAME_None;
			}

			// What it stands on: an authored road through it, another landmark under it.
			const FPolygon Footprint = DreamCityGeometry::RingPolygon(Landmark.Footprint);
			for (const FDreamCityParentEdge& Parent : Layout.Network.ParentEdges)
			{
				// One that arches over the streets stands over them; a roundabout's island stands where its ring puts it.
				if (Parent.Kind != EDreamCityRoadKind::Road || Parent.Layer != 0 || !Parent.Source.IsValid() || Deck != INDEX_NONE || Landmark.Arch > 0.0 || Landmark.bIsland)
				{
					continue;
				}
				TArray<FVector2D> Line;
				for (const FVector& Point : Parent.Points)
				{
					Line.Add(FVector2D(Point));
				}
				if (Parent.bClosed && !Line.IsEmpty())
				{
					const FVector2D First = Line[0];
					Line.Add(First);
				}
				// Within Reach of the road as it is, round its corners: the footprint grown by a mitred offset reaches
				// further at its own corners, and would say a road beside a corner was on it.
				const double Reach = Landmark.Setback + Parent.Width * 0.5 + Parent.Sidewalk - 1.0;
				const bool bOn = Reach > 0
					? DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, DreamCityGeometry::Buffer(Line, false, Reach))) > 1.0
					: !DreamCityGeometry::ClipPolylines({ Line }, { Footprint }).IsEmpty();
				if (bOn)
				{
					Layout.Diagnostics.Add(LandmarkDiagnostic(TEXT("DCT5301"), FString::Printf(TEXT("landmark %s stands on a road drawn by hand, or within its setback of one"), *TitleOf(Landmark)), { Id, Parent.Id }));
				}
			}
			for (int32 Other = 0; Other < Index; ++Other)
			{
				const FDreamCityLandmark& Earlier = AllLandmarks[Other];
				// One under a deck and one on it do not meet.
				const bool bApart = (Earlier.bUnderDeck && DeckUnder(Landmark.Footprint) != INDEX_NONE && !Landmark.bUnderDeck)
					|| (Landmark.bUnderDeck && DeckUnder(Earlier.Footprint) != INDEX_NONE && !Earlier.bUnderDeck);
				if (!bApart && Earlier.Footprint.Num() >= 3
					&& DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, { DreamCityGeometry::RingPolygon(Earlier.Footprint) })) > 1.0)
				{
					Layout.Diagnostics.Add(LandmarkDiagnostic(TEXT("DCT5302"), FString::Printf(TEXT("landmarks %s and %s overlap"), *TitleOf(Earlier), *TitleOf(Landmark)),
						{ LandmarkId(City, Earlier.Name), Id }));
				}
			}
			FDreamCityIdentityRecord Record;
			Record.Id = Id;
			Record.Recipe = Recipe;
			Record.Parent = Lot.Face;
			Layout.Identities.Insert(MoveTemp(Record), Algo::LowerBound(Layout.Identities, Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
		WriteClearances(Layout.Network, Landmarks);
		WriteClearances(Overhead, Landmarks);
		for (int32 Index = 0; Index < Landmarks.Num(); ++Index)
		{
			FDreamCityLot& Lot = Landmarks[Index];
			if (LandmarkDecks[Index] != INDEX_NONE)
			{
				// What passes under its deck is nothing over it.
				if (const double* Clearance = Lot.Values.Find(LotValues::Clearance); Clearance && *Clearance <= 0)
				{
					Lot.Values.Remove(LotValues::Clearance);
				}
				continue;
			}
			// One standing under a deck's edge reaches the underside of its slab at most.
			const FPolygon Footprint = DreamCityGeometry::RingPolygon(Lot.Polygon);
			for (const FDreamCityDeck& Deck : Decks)
			{
				if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, { DreamCityGeometry::RingPolygon(Deck.Outline) })) > 1.0)
				{
					const double Clearance = Deck.Z - DeckSlab - Lot.BaseZ;
					double& Value = Lot.Values.FindOrAdd(LotValues::Clearance, Clearance);
					Value = FMath::Min(Value, Clearance);
				}
			}
		}
		for (const FDreamCityDeck& Deck : Decks)
		{
			FString Recipe;
			DeckId(City, Deck.Name, Definition.bRecordRecipes, &Recipe);
			FDreamCityIdentityRecord Record;
			Record.Id = Deck.Id;
			Record.Recipe = Recipe;
			Layout.Identities.Insert(MoveTemp(Record), Algo::LowerBound(Layout.Identities, Deck.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
		for (int32 Index = 0; Index < Landmarks.Num(); ++Index)
		{
			FDreamCityLot& Lot = Landmarks[Index];
			// One under a deck stands up to the underside of its slab, unless it says how high; a station's hall, HallUnderDeck
			// short of its line's.
			if (LandmarkHeights[Index] == INDEX_NONE && LandmarkUnderDeck[Index])
			{
				if (const double* Clearance = Lot.Values.Find(LotValues::Clearance))
				{
					Lot.Values.Add(LotValues::Height, *Clearance);
				}
			}
			if (LandmarkHeights[Index] == INDEX_NONE && LandmarkUnderLine[Index])
			{
				if (const double* Clearance = Lot.Values.Find(LotValues::Clearance))
				{
					Lot.Values.Add(LotValues::Height, FMath::Max(*Clearance - DreamCity::DeckThickness - DreamCity::HallUnderDeck, 0.0));
				}
			}
			if (LandmarkHeights[Index] != INDEX_NONE)
			{
				const int32 Block = Layout.FindBlock(Lot.Face);
				FHost Host(Measures, DreamCityGeometry::Centroid(Lot.Polygon), Block != INDEX_NONE ? Layout.Blocks[Block].Area : 0.0, &Lot, SeedFor(Lot.Seed, TEXT("zoning/height")));
				Lot.Values.Add(LotValues::Height, Evaluate(Expressions, LandmarkHeights[Index], Host));
			}
			// Cut where the ways pass through it and the streets under it, into the pieces of its building.
			for (FDreamCityLot& Piece : DreamCity::CutLandmark(Lot, LandmarkArches[Index], Layout.Network, Ways, Layout.SeedRoot, Layout.Identities, Definition.bRecordRecipes))
			{
				const FDreamCityId PieceId = Piece.Id;
				Layout.Lots.Insert(MoveTemp(Piece), Algo::LowerBound(Layout.Lots, PieceId, [](const FDreamCityLot& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
			}
		}

		// The buildings the ways pass through and the streets pass under: each piece built as its building is, under the way and
		// over it.
		DreamCity::BuildThrough(Layout.Lots, Ways, Layout.Identities, Definition.bRecordRecipes);

		ResolvePartyTops(Layout.Lots);
		Layout.Diagnostics.Append(Early);

		// A raised way for people on foot running along a lot's front -- a walkway over its street's sidewalk -- the lot told how
		// high it runs over its base, for its grammar to face it.
		DreamCity::MarkWalkways(Layout);

		// Buildings joined over their streets, where their districts ask for it: each a piece of one of the two, the street
		// passing under it. The pieces of a building a way passes through join nothing.
		const auto DistrictOf = [&Layout, &DistrictOfBlock, &Definition](const FDreamCityLot& Lot) -> const FDreamCityDistrictRules*
		{
			const int32 Block = Layout.FindBlock(Lot.Face);
			return DistrictOfBlock.IsValidIndex(Block) && Definition.Districts.IsValidIndex(DistrictOfBlock[Block]) ? &Definition.Districts[DistrictOfBlock[Block]] : nullptr;
		};
		TSet<FDreamCityId> Spanned;
		for (FDreamCityLot& Span : DreamCity::PlaceSpans(Layout, [&DistrictOf](const FDreamCityLot& Lot) -> const FDreamCitySpanRules*
			{
				const FDreamCityDistrictRules* District = Lot.Values.Contains(LotValues::Through) ? nullptr : DistrictOf(Lot);
				return District && District->Spans.IsSet() ? &District->Spans : nullptr;
			}, Layout.Identities, Definition.bRecordRecipes))
		{
			for (const FDreamCityLotEdge& Edge : Span.Edges)
			{
				if (Edge.Neighbor.IsValid())
				{
					Spanned.Add(Edge.Neighbor);
				}
			}
			const FDreamCityId Id = Span.Id;
			Layout.Lots.Insert(MoveTemp(Span), Algo::LowerBound(Layout.Lots, Id, [](const FDreamCityLot& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}

		// Bridges between the buildings either side of a street, where their districts ask for them; each building told how
		// many reach it, and the lowest one's floor, for its grammar to open a door there. Those a building over the street
		// joins are not bridged.
		Layout.Skybridges = DreamCity::PlaceSkybridges(Layout, [&DistrictOf, &Spanned](const FDreamCityLot& Lot) -> const FDreamCitySkybridgeRules*
		{
			const FDreamCityDistrictRules* District = Spanned.Contains(Lot.Id) || Lot.Values.Contains(LotValues::Through) ? nullptr : DistrictOf(Lot);
			return District && District->Skybridges.IsSet() ? &District->Skybridges : nullptr;
		});
		// And those drawn by hand, in place of one the districts would put between the same two buildings.
		const TArray<FDreamCitySkybridge> Drawn = DreamCity::PlaceDrawnSkybridges(Layout, Definition.Skybridges, Layout.Diagnostics);
		// The junctions the .dct runs as it says.
		Layout.JunctionControls = DreamCity::ResolveJunctionControls(Layout.Network, Definition.JunctionControls, Layout.Diagnostics);
		Layout.Skybridges.RemoveAll([&Drawn](const FDreamCitySkybridge& Placed)
		{
			return Drawn.ContainsByPredicate([&Placed](const FDreamCitySkybridge& Hand)
			{
				return (Hand.FromLot == Placed.FromLot && Hand.ToLot == Placed.ToLot) || (Hand.FromLot == Placed.ToLot && Hand.ToLot == Placed.FromLot);
			});
		});
		Layout.Skybridges.Append(Drawn);
		for (const FDreamCitySkybridge& Bridge : Layout.Skybridges)
		{
			for (const FDreamCityId& Reached : { Bridge.FromLot, Bridge.ToLot })
			{
				const int32 Index = Layout.FindLot(Reached);
				if (Index == INDEX_NONE)
				{
					continue;
				}
				FDreamCityLot& Lot = Layout.Lots[Index];
				Lot.Values.FindOrAdd(LotValues::Bridges) += 1.0;
				const double Floor = Bridge.From.Z - Lot.BaseZ;
				double& Lowest = Lot.Values.FindOrAdd(LotValues::BridgeFloor, Floor);
				Lowest = FMath::Min(Lowest, Floor);
			}
		}

		// The water and its banks, and the back alleys, inside the boundary, for the streets to be drawn with.
		TArray<FPolygon> Land;
		for (const FDreamCityRoad& Road : Definition.Roads)
		{
			if (Road.Kind == EDreamCityRoadKind::Boundary && Road.bClosed && Road.Points.Num() >= 3)
			{
				TArray<FVector2D> Ring;
				for (const FVector& Point : Road.Points)
				{
					Ring.Add(FVector2D(Point));
				}
				Land.Add(DreamCityGeometry::RingPolygon(Ring));
			}
		}
		for (const FPolygon& Alley : Land.IsEmpty() ? Alleys : DreamCityGeometry::Intersection(Alleys, Land))
		{
			Layout.Alleys.Add(DreamCityGeometry::ToArea(Alley));
		}
		// Out to the outskirts, where the city draws them.
		const TArray<FPolygon> Reach = Definition.Outskirts > 0 && !Land.IsEmpty() ? DreamCityGeometry::Offset(Land, Definition.Outskirts) : Land;
		for (const FWaterShape& Water : Waters)
		{
			const TArray<FPolygon> Wet = Reach.IsEmpty() ? Water.Wet : DreamCityGeometry::Intersection(Water.Wet, Reach);
			const TArray<FPolygon> Shore = Reach.IsEmpty() ? Water.Shore : DreamCityGeometry::Intersection(Water.Shore, Reach);
			for (const FPolygon& Piece : Wet)
			{
				Layout.Water.Add(DreamCityGeometry::ToArea(Piece));
			}
			for (const FPolygon& Piece : DreamCityGeometry::Difference(Shore, Wet))
			{
				Layout.Banks.Add(DreamCityGeometry::ToArea(Piece));
			}
		}

		// Open public ground, block by block: a block reserved as a plaza, a square or a park, and the ground a landmark's
		// setback keeps clear where it lies in the block.
		for (int32 Block = 0; Block < Layout.Blocks.Num(); ++Block)
		{
			const FDreamCityBlock& Of = Layout.Blocks[Block];
			EDreamCityOpenKind Kind;
			if (ReservedFor.IsValidIndex(Block) && OpenKindOfReservation(ReservedFor[Block], Kind))
			{
				for (const FDreamCityArea& Area : Of.Shape)
				{
					FDreamCityOpenArea& Open = (Kind == EDreamCityOpenKind::Park ? Layout.Parks : Layout.Plazas).AddDefaulted_GetRef();
					Open.Block = Of.Id;
					Open.Area = Area;
				}
			}
			for (int32 Deck = 0; Deck < Decks.Num(); ++Deck)
			{
				for (const FDreamCityArea& Area : Of.Shape)
				{
					if (!FBox2D(Area.Outer.Points).Intersect(DeckBounds[Deck]))
					{
						continue;
					}
					for (const FPolygon& Piece : DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Decks[Deck].Outline) }, { DreamCityGeometry::ToPolygon(Area) }))
					{
						FDreamCityOpenArea& Open = Layout.Plazas.AddDefaulted_GetRef();
						Open.Block = Of.Id;
						Open.Area = DreamCityGeometry::ToArea(Piece);
					}
				}
			}
			for (FKeepClear& Clear : Clears)
			{
				if (Clear.Setback <= 0)
				{
					continue;
				}
				for (const FDreamCityArea& Area : Of.Shape)
				{
					FBox2D AreaBounds(ForceInit);
					for (const FVector2D& Point : Area.Outer.Points)
					{
						AreaBounds += Point;
					}
					if (!AreaBounds.Intersect(Clear.Bounds.ExpandBy(Clear.Setback)))
					{
						continue;
					}
					for (const FPolygon& Piece : DreamCityGeometry::Intersection(Clear.GrownBy(Clear.Setback), { DreamCityGeometry::ToPolygon(Area) }))
					{
						FDreamCityOpenArea& Open = Layout.Plazas.AddDefaulted_GetRef();
						Open.Block = Of.Id;
						Open.Area = DreamCityGeometry::ToArea(Piece);
					}
				}
			}
		}

		// Open ground is paved over a landmark's footprint as round it, but dressed round it alone: the land it is dressed on
		// (FDreamCityLayout::BlockLand) has a hole where each landmark standing in the block stands, its footprint a building.
		for (FDreamCityBlockLand& DressedOn : Layout.BlockLand)
		{
			FBox2D Bounds(ForceInit);
			for (const FDreamCityArea& Area : DressedOn.Land)
			{
				for (const FVector2D& Point : Area.Outer.Points)
				{
					Bounds += Point;
				}
			}
			TArray<FPolygon> Standing;
			for (const FKeepClear& Clear : Clears)
			{
				if (Bounds.Intersect(Clear.Bounds))
				{
					Standing.Add(Clear.Footprint);
				}
			}
			if (Standing.IsEmpty())
			{
				continue;
			}
			TArray<FPolygon> Pieces;
			for (const FDreamCityArea& Area : DressedOn.Land)
			{
				Pieces.Add(DreamCityGeometry::ToPolygon(Area));
			}
			DressedOn.Land.Reset();
			for (const FPolygon& Piece : DreamCityGeometry::Difference(Pieces, Standing))
			{
				DressedOn.Land.Add(DreamCityGeometry::ToArea(Piece));
			}
		}

		// Town walls: what of each stands inside the boundary, less the openings its gates leave; the gates; and, for a
		// wall with a grammar, its stretches and gatehouses as lots of their own, in no block.
		const TArray<FGateFound> Gates = FindGates(City, Roads, Walls, Definition.bRecordRecipes);
		const auto InsideLand = [&Land](const TArray<FPolygon>& Shapes) { return Land.IsEmpty() ? Shapes : DreamCityGeometry::Intersection(Shapes, Land); };
		const auto AddIdentity = [&Layout](const FDreamCityId& Id, const FString& Recipe)
		{
			FDreamCityIdentityRecord Record;
			Record.Id = Id;
			Record.Recipe = Recipe;
			Layout.Identities.Insert(MoveTemp(Record), Algo::LowerBound(Layout.Identities, Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		};
		const auto AddWallLot = [&Layout, &SetLotBase](FDreamCityLot&& Lot, const FDreamCityWall& Wall, const double Height)
		{
			SetLotBase(Lot);
			TArray<double> Weights;
			for (const TPair<FName, double>& Grammar : Wall.Grammars)
			{
				Weights.Add(Grammar.Value);
			}
			FDreamCityRandom Random(SeedFor(Lot.Seed, TEXT("zoning/grammar")));
			const int32 Pick = Random.Weighted(Weights);
			Lot.Grammar = Pick != INDEX_NONE ? Wall.Grammars[Pick].Key : NAME_None;
			Lot.Values.Add(LotValues::Height, Height);
			const int32 At = Algo::LowerBound(Layout.Lots, Lot.Id, [](const FDreamCityLot& Item, const FDreamCityId& Value) { return Item.Id < Value; });
			Layout.Lots.Insert(MoveTemp(Lot), At);
		};
		for (int32 WallIndex = 0; WallIndex < Walls.Num(); ++WallIndex)
		{
			const FWallShape& Shape = Walls[WallIndex];
			const FDreamCityWall& Wall = *Shape.Wall;
			TArray<FPolygon> Openings;
			TArray<FPolygon> Footprints;
			for (const FGateFound& Gate : Gates)
			{
				if (Gate.Wall == WallIndex)
				{
					Openings.Add(Gate.Opening);
					Footprints.Add(Gate.Cut);
				}
			}
			const bool bBuilt = !Wall.Grammars.IsEmpty();
			// Its towers stand a third above it.
			const TArray<FWallTower> Towers = PlaceTowers(Shape, Footprints, SeedFor(Root, Wall.Source.ToString()));
			const double TowerHeight = Wall.Height * 4.0 / 3.0;
			TArray<FPolygon> TowerSquares;
			for (const FWallTower& Tower : Towers)
			{
				TowerSquares.Add(DreamCityGeometry::RingPolygon(Tower.Square));
			}
			TArray<FPolygon> Cut = Openings;
			Cut.Append(TowerSquares);
			for (const FPolygon& Piece : InsideLand(Cut.IsEmpty() ? Shape.Band : DreamCityGeometry::Difference(Shape.Band, Cut)))
			{
				FDreamCityWallPiece& Out = Layout.Walls.AddDefaulted_GetRef();
				Out.Wall = Wall.Name;
				Out.Area = DreamCityGeometry::ToArea(Piece);
				Out.BaseZ = Shape.BaseZ;
				Out.Height = bBuilt ? 0.0 : Wall.Height;
			}
			for (const FPolygon& Piece : InsideLand(TowerSquares))
			{
				FDreamCityWallPiece& Out = Layout.Walls.AddDefaulted_GetRef();
				Out.Wall = Wall.Name;
				Out.Area = DreamCityGeometry::ToArea(Piece);
				Out.BaseZ = Shape.BaseZ;
				Out.Height = bBuilt ? 0.0 : TowerHeight;
			}
			if (!bBuilt)
			{
				continue;
			}
			Footprints.Append(TowerSquares);

			// Its stretches: each segment of its middle less the gatehouses, piece by piece along it.
			const int32 Count = Shape.Line.Num();
			for (int32 Segment = 0; Segment < Shape.Segments.Num(); ++Segment)
			{
				const FVector2D& From = Shape.Line[Segment];
				const FVector2D& To = Shape.Line[(Segment + 1) % Count];
				const FVector2D Along = (To - From).GetSafeNormal();
				FVector2D Outward(-Along.Y, Along.X);
				if (Wall.bClosed && DreamCityGeometry::PointInRing((From + To) * 0.5 + Outward * Wall.Width, Shape.Line))
				{
					Outward = -Outward;
				}
				TArray<FPolygon> Parts = InsideLand(Footprints.IsEmpty() ? TArray<FPolygon>{ Shape.Segments[Segment] } : DreamCityGeometry::Difference({ Shape.Segments[Segment] }, Footprints));
				Parts.Sort([&Along](const FPolygon& A, const FPolygon& B)
				{
					return FVector2D::DotProduct(DreamCityGeometry::Centroid(A.GetOuter().GetVertices()), Along) < FVector2D::DotProduct(DreamCityGeometry::Centroid(B.GetOuter().GetVertices()), Along);
				});
				for (int32 Piece = 0; Piece < Parts.Num(); ++Piece)
				{
					FString Recipe;
					const FDreamCityId Id = WallStretchId(City, Wall.Source, Segment, Piece, Definition.bRecordRecipes, &Recipe);
					FDreamCityLot Lot = WallLot(Id, Parts[Piece].GetOuter().GetVertices(), Outward, Wall.Width, Shape.BaseZ, Root);
					Lot.Values.Add(LotValues::Wall, 1.0);
					Lot.Values.Add(LotValues::Gate, 0.0);
					AddWallLot(MoveTemp(Lot), Wall, Wall.Height);
					AddIdentity(Id, Recipe);
				}
			}

			// Its towers, square on the wall.
			for (const FWallTower& Tower : Towers)
			{
				for (const FPolygon& Piece : InsideLand({ DreamCityGeometry::RingPolygon(Tower.Square) }))
				{
					FString Recipe;
					const FDreamCityId Id = WallTowerId(City, Wall.Source, Tower.Ordinal, Definition.bRecordRecipes, &Recipe);
					FDreamCityLot Lot = WallLot(Id, Piece.GetOuter().GetVertices(), Tower.Outward, Wall.Width * 1.5, Shape.BaseZ, Root);
					Lot.Values.Add(LotValues::Wall, 0.0);
					Lot.Values.Add(LotValues::Gate, 0.0);
					Lot.Values.Add(LotValues::Tower, 1.0);
					AddWallLot(MoveTemp(Lot), Wall, TowerHeight);
					AddIdentity(Id, Recipe);
					break;
				}
			}

			// Its gatehouses, facing out along the road.
			for (const FGateFound& Gate : Gates)
			{
				if (Gate.Wall != WallIndex)
				{
					continue;
				}
				FDreamCityLot Lot = WallLot(Gate.Gate.Id, Gate.Gate.Footprint, Gate.Gate.Outward, Wall.Width, Gate.Gate.Position.Z, Root);
				Lot.FrontageEdge = Gate.Gate.Road;
				for (FDreamCityLotEdge& Edge : Lot.Edges)
				{
					Edge.Neighbor = Edge.Category == EDreamCityEdgeCategory::Front ? Gate.Gate.Road : FDreamCityId();
				}
				Lot.Values.Add(LotValues::Wall, 0.0);
				Lot.Values.Add(LotValues::Gate, 1.0);
				Lot.Values.Add(LotValues::Opening, Gate.Gate.Opening);
				AddWallLot(MoveTemp(Lot), Wall, Wall.Height);
			}
		}
		for (const FGateFound& Gate : Gates)
		{
			Layout.Gates.Add(Gate.Gate);
			AddIdentity(Gate.Gate.Id, Gate.Recipe);
		}
		// Where the roads on the ground cross the lines on the ground.
		Transit.Transit.Crossings = DreamCity::Transit::LevelCrossings(Transit.Transit, Layout.Network, FieldAt);
		Transit.Diagnostics.Append(DreamCity::Transit::CrossingsAtStations(Transit.Transit));
		// The lots of the stations' halls that stand.
		DreamCity::StationHallLots(Transit.Transit, City, AllLandmarks, Layout.Lots);
		// The region each block is of: the first whose Where holds at its middle, or whose Outline its middle lies in.
		if (!Definition.Regions.IsEmpty())
		{
			TArray<int32> RegionOfBlock;
			RegionOfBlock.Reserve(Layout.Blocks.Num());
			for (const FDreamCityBlock& Block : Layout.Blocks)
			{
				int32& Chosen = RegionOfBlock.Add_GetRef(INDEX_NONE);
				const FVector2D Middle = DreamCity::Regions::MiddleOf(Block);
				for (int32 Region = 0; Region < Definition.Regions.Num() && Chosen == INDEX_NONE; ++Region)
				{
					const FDreamCityRegionDefinition& Each = Definition.Regions[Region];
					FHost Host(Measures, Middle, Block.Area, nullptr, SeedFor(Root, Block.Id));
					Host.Shape = &Block;
					if (Each.Where != INDEX_NONE ? Holds(Expressions, Each.Where, Host) : Each.Outline.Num() >= 3 && DreamCityGeometry::PointInRing(Middle, Each.Outline))
					{
						Chosen = Region;
					}
				}
			}
			DreamCity::Regions::Assign(Layout, Definition.Regions, RegionOfBlock, Layout.Diagnostics);
			DreamCity::Regions::Blockades(Layout, Definition.Regions, Definition.Classes);
		}
		Layout.Transit = MoveTemp(Transit.Transit);
		Layout.Diagnostics.Append(MoveTemp(Transit.Diagnostics));

		// The bus and tram lines, along the lanes as they lie.
		FDreamCityLinesResult Planned = DreamCity::Lines::PlanLines(Layout.Traffic, Layout.Network, Layout.Streets, Definition.Routes, CityId(Definition.City), Definition.bKeepRight);
		Layout.Traffic.Lines = MoveTemp(Planned.Lines);
		Layout.Diagnostics.Append(MoveTemp(Planned.Diagnostics));

		// The ground over everything the city draws, every 5 m: out to its outskirts.
		Layout.Outskirts = FMath::Max(Definition.Outskirts, 0.0);
		Layout.bPierLights = Definition.bPierLights;
		Layout.ParkTerraces = FMath::Max(Definition.ParkTerraces, 0.0);
		if (GroundField.IsSet())
		{
			FBox2D Bounds(ForceInit);
			for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
			{
				for (const FVector& Point : Edge.Points)
				{
					Bounds += FVector2D(Point);
				}
			}
			Layout.Ground = GroundField.Sample(Bounds.ExpandBy(Layout.Outskirts), 500.0);
		}
		Layout.Filled = MoveTemp(FilledStreets);
		Layout.FilledAreas = MoveTemp(FilledAreas);
		// Small roads an older DreamCity kept: their blocks frozen, and nothing left to move them with but letting them go.
		if (!Definition.KeptStreets.IsEmpty() || !Definition.KeptAreas.IsEmpty())
		{
			Layout.Diagnostics.Add(DreamCity::Kept::Frozen(Definition.KeptStreets.Num(), Definition.KeptAreas.Num()));
		}
		Layout.Diagnostics.Append(MoveTemp(KeptSaid));
		Layout.Diagnostics.Append(MoveTemp(EditsSaid.Diagnostics));
		SayWhereTheyCameFrom(Layout, Definition, *OutOrigins);
		return Layout;
	}
}
