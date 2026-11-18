// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityEnvironment.h"

#include "DreamCityData.h"

namespace DreamCityEnvironmentPrivate
{
	/** How many samples each way a cell's built share is counted from: in quarters. */
	constexpr int32 SubSamples = 2;

	/** The most cells a grid has each way: a city wider than this many cells is looked at in wider ones. */
	constexpr int32 MostCells = 4096;

	/** What a surface of a kind is to the environment: the land the city draws, a street on it, something built. */
	struct FUse
	{
		bool bLand = false;
		bool bStreet = false;
		bool bBuilt = false;
	};

	FUse UseOf(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Ground:
		case EDreamCitySurfaceKind::Park:
			return { true, false, false };
		case EDreamCitySurfaceKind::Plaza:
			return { true, false, true };
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::Sidewalk:
		case EDreamCitySurfaceKind::Crossing:
		case EDreamCitySurfaceKind::Median:
		case EDreamCitySurfaceKind::Kerb:
			return { false, true, true };
		case EDreamCitySurfaceKind::Wall:
		case EDreamCitySurfaceKind::Viaduct:
		case EDreamCitySurfaceKind::Trackbed:
		case EDreamCitySurfaceKind::Rail:
		case EDreamCitySurfaceKind::Retaining:
		case EDreamCitySurfaceKind::Glazing:
		case EDreamCitySurfaceKind::LiftGlass:
		case EDreamCitySurfaceKind::StreetPiece:
		case EDreamCitySurfaceKind::Building:
			return { false, false, true };
		default:
			// Paint lies on the streets; water, a tunnel's walls and roof and its lamps are none of the city's land.
			return {};
		}
	}

	bool InRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/**
	 * How far each cell of a grid is from the nearest cell that is Target, in cells, by Felzenszwalb and Huttenlocher's
	 * distance transform: exact, along the rows and then the columns. Where no cell is, further than the grid is wide.
	 */
	TArray<float> DistanceTo(const TArray<bool>& Target, const int32 Columns, const int32 Rows)
	{
		// Further, squared, than any two cells of the grid lie apart: what stands for none, kept small enough to add to.
		const double Far = 2.0 * (double(Columns) * Columns + double(Rows) * Rows) + 1.0;
		TArray<double> Squared;
		Squared.SetNumUninitialized(Columns * Rows);
		for (int32 Index = 0; Index < Squared.Num(); ++Index)
		{
			Squared[Index] = Target[Index] ? 0.0 : Far;
		}
		const int32 Most = FMath::Max(Columns, Rows);
		TArray<double> Line;
		TArray<double> Out;
		TArray<int32> Parabolas;
		TArray<double> Bounds;
		Line.SetNumUninitialized(Most);
		Out.SetNumUninitialized(Most);
		Parabolas.SetNumUninitialized(Most);
		Bounds.SetNumUninitialized(Most + 1);
		// The lower envelope of the parabolas rooted at each sample of Line, read off at each.
		const auto Pass = [&](const int32 Count)
		{
			int32 Last = 0;
			Parabolas[0] = 0;
			Bounds[0] = -TNumericLimits<double>::Max();
			Bounds[1] = TNumericLimits<double>::Max();
			for (int32 Q = 1; Q < Count; ++Q)
			{
				double S = 0.0;
				while (true)
				{
					const int32 P = Parabolas[Last];
					S = ((Line[Q] + double(Q) * Q) - (Line[P] + double(P) * P)) / (2.0 * (Q - P));
					if (S <= Bounds[Last] && Last > 0)
					{
						--Last;
						continue;
					}
					break;
				}
				++Last;
				Parabolas[Last] = Q;
				Bounds[Last] = S;
				Bounds[Last + 1] = TNumericLimits<double>::Max();
			}
			int32 At = 0;
			for (int32 Q = 0; Q < Count; ++Q)
			{
				while (Bounds[At + 1] < Q)
				{
					++At;
				}
				const int32 P = Parabolas[At];
				Out[Q] = double(Q - P) * (Q - P) + Line[P];
			}
		};
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				Line[Column] = Squared[Row * Columns + Column];
			}
			Pass(Columns);
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				Squared[Row * Columns + Column] = Out[Column];
			}
		}
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				Line[Row] = Squared[Row * Columns + Column];
			}
			Pass(Rows);
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				Squared[Row * Columns + Column] = Out[Row];
			}
		}
		TArray<float> Distances;
		Distances.SetNumUninitialized(Squared.Num());
		for (int32 Index = 0; Index < Squared.Num(); ++Index)
		{
			Distances[Index] = static_cast<float>(FMath::Sqrt(FMath::Min(Squared[Index], Far)));
		}
		return Distances;
	}
}
bool FDreamCityEnvironment::IsSet() const
{
	const int32 Count = Columns * Rows;
	return Columns > 0 && Rows > 0 && Cell > 0.0 && Occupancy.Num() == Count && ToBuilt.Num() == Count && ToEdge.Num() == Count && Ground.Num() == Count
		&& Height.Num() == Count;
}

FBox2D FDreamCityEnvironment::Area() const
{
	const FVector2D Min = Origin - FVector2D(Cell * 0.5);
	return FBox2D(Min, Min + FVector2D(Columns * Cell, Rows * Cell));
}

FDreamCityEnvironmentSample FDreamCityEnvironment::Sample(const FVector2D& Point) const
{
	FDreamCityEnvironmentSample Out;
	if (!IsSet())
	{
		return Out;
	}
	const double U = (Point.X - Origin.X) / Cell;
	const double V = (Point.Y - Origin.Y) / Cell;
	const double ClampedU = FMath::Clamp(U, 0.0, double(Columns - 1));
	const double ClampedV = FMath::Clamp(V, 0.0, double(Rows - 1));
	// Beyond the grid: as far again from what is built and from the edge as the point is from the grid.
	const double Beyond = FVector2D(U - ClampedU, V - ClampedV).Size() * Cell;
	const int32 C0 = FMath::Min(FMath::FloorToInt32(ClampedU), FMath::Max(Columns - 2, 0));
	const int32 R0 = FMath::Min(FMath::FloorToInt32(ClampedV), FMath::Max(Rows - 2, 0));
	const int32 C1 = FMath::Min(C0 + 1, Columns - 1);
	const int32 R1 = FMath::Min(R0 + 1, Rows - 1);
	const double S = FMath::Clamp(ClampedU - C0, 0.0, 1.0);
	const double T = FMath::Clamp(ClampedV - R0, 0.0, 1.0);
	const int32 Corners[4] = { R0 * Columns + C0, R0 * Columns + C1, R1 * Columns + C0, R1 * Columns + C1 };
	const double Weights[4] = { (1.0 - S) * (1.0 - T), S * (1.0 - T), (1.0 - S) * T, S * T };
	double Built = 0.0;
	double ToBuiltCm = 0.0;
	double ToEdgeCm = 0.0;
	double GroundWeight = 0.0;
	double GroundSum = 0.0;
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const int32 Index = Corners[Corner];
		Built += Weights[Corner] * Occupancy[Index] / 255.0;
		ToBuiltCm += Weights[Corner] * ToBuilt[Index] * 10.0;
		ToEdgeCm += Weights[Corner] * ToEdge[Index] * 10.0;
		if (Ground[Index])
		{
			GroundWeight += Weights[Corner];
			GroundSum += Weights[Corner] * Height[Index];
		}
	}
	Out.Occupancy = Beyond > 0.0 ? 0.0f : static_cast<float>(Built);
	Out.DistanceToBuilt = static_cast<float>(ToBuiltCm + Beyond);
	Out.DistanceToEdge = static_cast<float>(ToEdgeCm + Beyond);
	Out.bGround = Beyond <= 0.0 && GroundWeight > 1e-6;
	Out.GroundHeight = Out.bGround ? static_cast<float>(GroundSum / GroundWeight) : 0.0f;
	return Out;
}

namespace DreamCity
{
	FDreamCityGroundReach ReachOfGround(const FDreamCityEnvironment& Environment)
	{
		FDreamCityGroundReach Reach;
		if (!Environment.IsSet())
		{
			return Reach;
		}
		const int32 Columns = Environment.Columns;
		const int32 Rows = Environment.Rows;
		const int32 Count = Columns * Rows;
		Reach.Distance.Init(TNumericLimits<float>::Max(), Count);
		Reach.Height.Init(0.0f, Count);
		// Out from every cell with ground at once, nearest first, along the grid's eight ways: each cell takes the height of
		// the ground it was first reached from.
		struct FFront
		{
			float Distance;
			int32 Index;
			bool operator<(const FFront& Other) const { return Distance < Other.Distance; }
		};
		TArray<FFront> Heap;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Environment.Ground[Index])
			{
				Reach.Distance[Index] = 0.0f;
				Reach.Height[Index] = Environment.Height[Index];
				Heap.HeapPush({ 0.0f, Index });
			}
		}
		const float Straight = static_cast<float>(Environment.Cell);
		const float Diagonal = static_cast<float>(Environment.Cell * UE_DOUBLE_SQRT_2);
		while (!Heap.IsEmpty())
		{
			FFront Front;
			Heap.HeapPop(Front, EAllowShrinking::No);
			if (Front.Distance > Reach.Distance[Front.Index])
			{
				continue;
			}
			const int32 Column = Front.Index % Columns;
			const int32 Row = Front.Index / Columns;
			for (int32 Down = -1; Down <= 1; ++Down)
			{
				for (int32 Across = -1; Across <= 1; ++Across)
				{
					const int32 C = Column + Across;
					const int32 R = Row + Down;
					if ((Down == 0 && Across == 0) || C < 0 || R < 0 || C >= Columns || R >= Rows)
					{
						continue;
					}
					const int32 Next = R * Columns + C;
					const float Distance = Front.Distance + (Down != 0 && Across != 0 ? Diagonal : Straight);
					if (Distance < Reach.Distance[Next])
					{
						Reach.Distance[Next] = Distance;
						Reach.Height[Next] = Reach.Height[Front.Index];
						Heap.HeapPush({ Distance, Next });
					}
				}
			}
		}
		return Reach;
	}

	double LandscapeHeightAt(const FDreamCityEnvironment& Environment, const FDreamCityGroundReach& Reach, const FVector2D& Point, const double Own,
		const FDreamCityLandscapeWrite& Write)
	{
		const int32 Count = Environment.Columns * Environment.Rows;
		if (!Environment.IsSet() || Reach.Distance.Num() != Count || Reach.Height.Num() != Count)
		{
			return Own;
		}
		const double U = (Point.X - Environment.Origin.X) / Environment.Cell;
		const double V = (Point.Y - Environment.Origin.Y) / Environment.Cell;
		const double ClampedU = FMath::Clamp(U, 0.0, double(Environment.Columns - 1));
		const double ClampedV = FMath::Clamp(V, 0.0, double(Environment.Rows - 1));
		const double Beyond = FVector2D(U - ClampedU, V - ClampedV).Size() * Environment.Cell;
		const int32 C0 = FMath::Min(FMath::FloorToInt32(ClampedU), FMath::Max(Environment.Columns - 2, 0));
		const int32 R0 = FMath::Min(FMath::FloorToInt32(ClampedV), FMath::Max(Environment.Rows - 2, 0));
		const int32 C1 = FMath::Min(C0 + 1, Environment.Columns - 1);
		const int32 R1 = FMath::Min(R0 + 1, Environment.Rows - 1);
		const double S = FMath::Clamp(ClampedU - C0, 0.0, 1.0);
		const double T = FMath::Clamp(ClampedV - R0, 0.0, 1.0);
		const int32 Corners[4] = { R0 * Environment.Columns + C0, R0 * Environment.Columns + C1, R1 * Environment.Columns + C0, R1 * Environment.Columns + C1 };
		const double Weights[4] = { (1.0 - S) * (1.0 - T), S * (1.0 - T), (1.0 - S) * T, S * T };
		double Distance = Beyond;
		double Ground = 0.0;
		double Reached = 0.0;
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const float Far = Reach.Distance[Corners[Corner]];
			if (Far == TNumericLimits<float>::Max())
			{
				// No ground anywhere: the landscape stays as it is.
				return Own;
			}
			Distance += Weights[Corner] * Far;
			Ground += Weights[Corner] * Reach.Height[Corners[Corner]];
			Reached += Weights[Corner];
		}
		if (Reached <= 0.0)
		{
			return Own;
		}
		const double Under = Ground / Reached - Write.Sink;
		const double Away = Write.Blend > 0.0f ? FMath::SmoothStep(0.0, 1.0, FMath::Clamp(Distance / Write.Blend, 0.0, 1.0)) : (Distance > 0.0 ? 1.0 : 0.0);
		return FMath::Lerp(Under, Own, Away);
	}
	FDreamCityEnvironment MakeEnvironment(const UDreamCityData& City, double Cell)
	{
		using namespace DreamCityEnvironmentPrivate;

		FDreamCityEnvironment Out;
		FBox2D Drawn(ForceInit);
		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			for (const FVector3f& Position : Surface.Positions)
			{
				Drawn += FVector2D(Position.X, Position.Y);
			}
		}
		for (const FDreamCityLot& Lot : City.Lots)
		{
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Drawn += Corner;
			}
		}
		if (!Drawn.bIsValid || Cell <= 0.0)
		{
			return Out;
		}
		Drawn = Drawn.ExpandBy(EnvironmentMargin);
		Cell = FMath::Max(Cell, Drawn.GetSize().GetMax() / MostCells);
		Out.Cell = Cell;
		Out.Columns = FMath::Max(1, FMath::CeilToInt32(Drawn.GetSize().X / Cell));
		Out.Rows = FMath::Max(1, FMath::CeilToInt32(Drawn.GetSize().Y / Cell));
		Out.Origin = Drawn.Min + FVector2D(Cell * 0.5);
		const int32 Count = Out.Columns * Out.Rows;
		const int32 SubColumns = Out.Columns * SubSamples;
		const int32 SubRows = Out.Rows * SubSamples;
		const double SubCell = Cell / SubSamples;
		const FVector2D SubOrigin = Drawn.Min + FVector2D(SubCell * 0.5);

		TArray<bool> BuiltSub;
		BuiltSub.Init(false, SubColumns * SubRows);
		TArray<float> Land;
		TArray<float> Street;
		Land.Init(TNumericLimits<float>::Max(), Count);
		Street.Init(TNumericLimits<float>::Max(), Count);

		// The samples of a grid a shape's bounds hold: from its first to its last column and row.
		const auto Span = [](const double Min, const double Max, const double From, const double Step, const int32 Most, int32& OutFirst, int32& OutLast)
		{
			OutFirst = FMath::Max(0, FMath::CeilToInt32((Min - From) / Step));
			OutLast = FMath::Min(Most - 1, FMath::FloorToInt32((Max - From) / Step));
		};

		// Where a tunnel's roof lies over a cell, its top: a street under it is covered, and none of the city's ground there.
		TArray<float> Roof;
		Roof.Init(TNumericLimits<float>::Lowest(), Count);
		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			if (Surface.Kind != EDreamCitySurfaceKind::Tunnel)
			{
				continue;
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const double Twice = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
				if (FMath::Abs(Twice) < 1.0)
				{
					continue;
				}
				int32 FirstColumn, LastColumn, FirstRow, LastRow;
				Span(FMath::Min3(A.X, B.X, C.X), FMath::Max3(A.X, B.X, C.X), Out.Origin.X, Cell, Out.Columns, FirstColumn, LastColumn);
				Span(FMath::Min3(A.Y, B.Y, C.Y), FMath::Max3(A.Y, B.Y, C.Y), Out.Origin.Y, Cell, Out.Rows, FirstRow, LastRow);
				for (int32 Row = FirstRow; Row <= LastRow; ++Row)
				{
					for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
					{
						const FVector2D P = Out.Origin + FVector2D(Column, Row) * Cell;
						const double W0 = ((B.X - P.X) * (C.Y - P.Y) - (C.X - P.X) * (B.Y - P.Y)) / Twice;
						const double W1 = ((C.X - P.X) * (A.Y - P.Y) - (A.X - P.X) * (C.Y - P.Y)) / Twice;
						const double W2 = 1.0 - W0 - W1;
						if (W0 >= -1e-9 && W1 >= -1e-9 && W2 >= -1e-9)
						{
							float& Top = Roof[Row * Out.Columns + Column];
							Top = FMath::Max(Top, static_cast<float>(W0 * A.Z + W1 * B.Z + W2 * C.Z));
						}
					}
				}
			}
		}
		// Where a sunken road is open to the sky: its floor is none of the city's ground either -- a landscape is opened over it
		// to its walls, not eased down towards it (CutLandscapeAt).
		TArray<TArray<FVector2D>> Cuts;
		TArray<FBox2D> CutBounds;
		for (const FDreamCityOpenCut& Cut : City.Cuts)
		{
			TArray<FVector2D>& Plan = Cuts.AddDefaulted_GetRef();
			for (const FVector& Corner : Cut.Ring)
			{
				Plan.Emplace(Corner.X, Corner.Y);
			}
			CutBounds.Add(Cut.Bounds);
		}
		const auto InCut = [&Cuts, &CutBounds](const FVector2D& Point)
		{
			for (int32 Index = 0; Index < Cuts.Num(); ++Index)
			{
				if (CutBounds[Index].bIsValid && CutBounds[Index].IsInside(Point) && InRing(Point, Cuts[Index]))
				{
					return true;
				}
			}
			return false;
		};

		for (const FDreamCitySurfaceMesh& Surface : City.Surfaces)
		{
			const FUse Use = UseOf(Surface.Kind);
			if (!Use.bLand && !Use.bStreet && !Use.bBuilt)
			{
				continue;
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const double Twice = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
				if (FMath::Abs(Twice) < 1.0)
				{
					// Upright, or as good as: a wall seen from above is its line, and the built share comes from what it stands on.
					continue;
				}
				const double MinX = FMath::Min3(A.X, B.X, C.X);
				const double MaxX = FMath::Max3(A.X, B.X, C.X);
				const double MinY = FMath::Min3(A.Y, B.Y, C.Y);
				const double MaxY = FMath::Max3(A.Y, B.Y, C.Y);
				// Where a point lies in it: its weights, each 0 to 1 inside.
				const auto Weights = [&](const FVector2D& P, double& W0, double& W1, double& W2)
				{
					W0 = ((B.X - P.X) * (C.Y - P.Y) - (C.X - P.X) * (B.Y - P.Y)) / Twice;
					W1 = ((C.X - P.X) * (A.Y - P.Y) - (A.X - P.X) * (C.Y - P.Y)) / Twice;
					W2 = 1.0 - W0 - W1;
					return W0 >= -1e-9 && W1 >= -1e-9 && W2 >= -1e-9;
				};
				if (Use.bBuilt)
				{
					int32 FirstColumn, LastColumn, FirstRow, LastRow;
					Span(MinX, MaxX, SubOrigin.X, SubCell, SubColumns, FirstColumn, LastColumn);
					Span(MinY, MaxY, SubOrigin.Y, SubCell, SubRows, FirstRow, LastRow);
					for (int32 Row = FirstRow; Row <= LastRow; ++Row)
					{
						for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
						{
							double W0, W1, W2;
							if (Weights(SubOrigin + FVector2D(Column, Row) * SubCell, W0, W1, W2))
							{
								BuiltSub[Row * SubColumns + Column] = true;
							}
						}
					}
				}
				if (Use.bLand || Use.bStreet)
				{
					int32 FirstColumn, LastColumn, FirstRow, LastRow;
					Span(MinX, MaxX, Out.Origin.X, Cell, Out.Columns, FirstColumn, LastColumn);
					Span(MinY, MaxY, Out.Origin.Y, Cell, Out.Rows, FirstRow, LastRow);
					TArray<float>& Heights = Use.bLand ? Land : Street;
					for (int32 Row = FirstRow; Row <= LastRow; ++Row)
					{
						for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
						{
							double W0, W1, W2;
							const FVector2D At = Out.Origin + FVector2D(Column, Row) * Cell;
							if (Weights(At, W0, W1, W2))
							{
								const float Z = static_cast<float>(W0 * A.Z + W1 * B.Z + W2 * C.Z);
								const int32 Here = Row * Out.Columns + Column;
								if (Use.bStreet && (Z < Roof[Here] - 1.0f || InCut(At)))
								{
									continue;
								}
								float& Height = Heights[Here];
								Height = FMath::Min(Height, Z);
							}
						}
					}
				}
			}
		}

		// The lots, built on whether or not their buildings are drawn yet: a city grown at run time draws them only then.
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (Lot.Polygon.Num() < 3)
			{
				continue;
			}
			const FBox2D Bounds(Lot.Polygon);
			int32 FirstColumn, LastColumn, FirstRow, LastRow;
			Span(Bounds.Min.X, Bounds.Max.X, SubOrigin.X, SubCell, SubColumns, FirstColumn, LastColumn);
			Span(Bounds.Min.Y, Bounds.Max.Y, SubOrigin.Y, SubCell, SubRows, FirstRow, LastRow);
			for (int32 Row = FirstRow; Row <= LastRow; ++Row)
			{
				for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
				{
					if (InRing(SubOrigin + FVector2D(Column, Row) * SubCell, Lot.Polygon))
					{
						BuiltSub[Row * SubColumns + Column] = true;
					}
				}
			}
		}

		// The city's land: its blocks, out to the middles of their roads, less their holes.
		TArray<bool> Inside;
		Inside.Init(false, Count);
		for (const FDreamCityBlock& Block : City.Blocks)
		{
			for (const FDreamCityArea& Area : Block.Shape)
			{
				if (Area.Outer.Points.Num() < 3)
				{
					continue;
				}
				const FBox2D Bounds(Area.Outer.Points);
				int32 FirstColumn, LastColumn, FirstRow, LastRow;
				Span(Bounds.Min.X, Bounds.Max.X, Out.Origin.X, Cell, Out.Columns, FirstColumn, LastColumn);
				Span(Bounds.Min.Y, Bounds.Max.Y, Out.Origin.Y, Cell, Out.Rows, FirstRow, LastRow);
				for (int32 Row = FirstRow; Row <= LastRow; ++Row)
				{
					for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
					{
						const FVector2D Point = Out.Origin + FVector2D(Column, Row) * Cell;
						if (InRing(Point, Area.Outer.Points) && !Area.Holes.ContainsByPredicate([&Point](const FDreamCityRing& Hole) { return InRing(Point, Hole.Points); }))
						{
							Inside[Row * Out.Columns + Column] = true;
						}
					}
				}
			}
		}

		Out.Occupancy.SetNumZeroed(Count);
		Out.Ground.SetNumZeroed(Count);
		Out.Height.SetNumZeroed(Count);
		TArray<bool> Built;
		Built.Init(false, Count);
		for (int32 Row = 0; Row < Out.Rows; ++Row)
		{
			for (int32 Column = 0; Column < Out.Columns; ++Column)
			{
				int32 Shares = 0;
				for (int32 Down = 0; Down < SubSamples; ++Down)
				{
					for (int32 Across = 0; Across < SubSamples; ++Across)
					{
						Shares += BuiltSub[(Row * SubSamples + Down) * SubColumns + Column * SubSamples + Across] ? 1 : 0;
					}
				}
				const int32 Index = Row * Out.Columns + Column;
				Out.Occupancy[Index] = static_cast<uint8>(FMath::RoundToInt32(255.0 * Shares / (SubSamples * SubSamples)));
				Built[Index] = Shares > 0;
				// The land where the city draws it; the street on the land where it draws none.
				const bool bLand = Land[Index] < TNumericLimits<float>::Max();
				const bool bStreet = Street[Index] < TNumericLimits<float>::Max();
				Out.Ground[Index] = bLand || bStreet ? 1 : 0;
				Out.Height[Index] = bLand ? Land[Index] : bStreet ? Street[Index] : 0.0f;
			}
		}

		const TArray<float> FromBuilt = DistanceTo(Built, Out.Columns, Out.Rows);
		TArray<bool> Outside;
		Outside.SetNumUninitialized(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Outside[Index] = !Inside[Index];
		}
		const TArray<float> ToOutside = DistanceTo(Outside, Out.Columns, Out.Rows);
		const TArray<float> ToInside = DistanceTo(Inside, Out.Columns, Out.Rows);
		Out.ToBuilt.SetNumUninitialized(Count);
		Out.ToEdge.SetNumUninitialized(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// A cell's middle lies half a cell, about, beyond the edge between it and the nearest cell across it.
			const double Built_dm = FromBuilt[Index] * Cell / 10.0;
			Out.ToBuilt[Index] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt64(Built_dm), 0ll, 65535ll));
			const double Edge = Inside[Index] ? -(ToOutside[Index] - 0.5) : (ToInside[Index] - 0.5);
			Out.ToEdge[Index] = static_cast<int16>(FMath::Clamp(FMath::RoundToInt64(Edge * Cell / 10.0), -32767ll, 32767ll));
		}
		return Out;
	}
}

namespace DreamCity
{
	double CutLandscapeAt(const TConstArrayView<FDreamCityOpenCut> Cuts, const FVector2D& Point, const double Height, const FDreamCityLandscapeWrite& Write)
	{
		double Out = Height;
		for (const FDreamCityOpenCut& Cut : Cuts)
		{
			const int32 Num = Cut.Ring.Num();
			if (Num < 3 || !Cut.Bounds.bIsValid || Point.X < Cut.Bounds.Min.X || Point.X > Cut.Bounds.Max.X || Point.Y < Cut.Bounds.Min.Y || Point.Y > Cut.Bounds.Max.Y)
			{
				continue;
			}
			// Inside its outline, and the floor where the outline comes nearest.
			bool bInside = false;
			double Nearest = TNumericLimits<double>::Max();
			double Floor = 0.0;
			for (int32 Index = 0, Previous = Num - 1; Index < Num; Previous = Index++)
			{
				const FVector& A = Cut.Ring[Previous];
				const FVector& B = Cut.Ring[Index];
				if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
				{
					bInside = !bInside;
				}
				const FVector2D Along = FVector2D(B) - FVector2D(A);
				const double Length2 = Along.SizeSquared();
				const double T = Length2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - FVector2D(A), Along) / Length2, 0.0, 1.0) : 0.0;
				const double Distance = FVector2D::Distance(Point, FVector2D(A) + Along * T);
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Floor = FMath::Lerp(A.Z, B.Z, T);
				}
			}
			if (bInside)
			{
				Out = FMath::Min(Out, Floor - Write.Sink);
			}
		}
		return Out;
	}
}
