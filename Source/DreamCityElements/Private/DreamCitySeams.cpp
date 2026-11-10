// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySeams.h"

#include "DreamCityData.h"
#include "DreamCityGeometry.h"

namespace DreamCitySeamsPrivate
{
	/** The side of the squares the surfaces' triangles are kept in, for a place to find those over it, cm. */
	constexpr double BucketSize = 1000.0;

	/** A triangle turned more than this far to the sky is a floor; one turned less than this either way stands up. */
	constexpr double FloorUp = 0.3;

	/** How far off the corner of Within's bounds the grid of places starts, a share of the spacing. */
	constexpr double GridShift = 0.37;

	/** Between two neighbouring places the floor is looked at this many times over: a slope, however steep, rises a little
	 *  at each, a step all at once. */
	constexpr int32 StepLooks = 8;

	/** A face closes a step when its top is this near the higher floor's -- a coping may stand above a wall -- and it hangs LeastHang
	 *  below it, or the whole drop. */
	constexpr double HangReach = 25.0;
	constexpr double LeastHang = 50.0;

	/** A face closes a step it passes this near, though it does not quite cross it: surfaces cut from one another meet
	 *  within the snapping of the cut, cm. */
	constexpr double FaceReach = 5.0;

	FIntPoint BucketOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / BucketSize), FMath::FloorToInt32(Point.Y / BucketSize));
	}

	struct FFloor
	{
		FVector A;
		FVector B;
		FVector C;
		EDreamCitySurfaceKind Kind = EDreamCitySurfaceKind::Ground;
	};

	/** A face standing up, as its footprint in plan -- the two of its corners furthest apart there -- and how high it stands;
	 *  and its corners. */
	struct FFace
	{
		FVector2D P;
		FVector2D Q;
		double Low = 0;
		double High = 0;
		FVector Corners[3];
	};

	/** How high a standing face stands over the point of its footprint nearest Point, from and to: a sloping wall drawn as two
	 *  triangles stands lower at one end of each than at the other. False where it stands over none of it. */
	bool StandsAt(const FFace& Face, const FVector2D& Point, double& OutLow, double& OutHigh)
	{
		const FVector2D Along = Face.Q - Face.P;
		const double Length2 = Along.SizeSquared();
		if (Length2 <= 0)
		{
			return false;
		}
		const auto ParamOf = [&Face, &Along, Length2](const FVector2D& At) { return FVector2D::DotProduct(At - Face.P, Along) / Length2; };
		const double T = FMath::Clamp(ParamOf(Point), 0.0, 1.0);
		OutLow = TNumericLimits<double>::Max();
		OutHigh = TNumericLimits<double>::Lowest();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const FVector& A = Face.Corners[Corner];
			const FVector& B = Face.Corners[(Corner + 1) % 3];
			const double TA = ParamOf(FVector2D(A));
			const double TB = ParamOf(FVector2D(B));
			if (FMath::Abs(TA - TB) < 1e-6)
			{
				if (FMath::Abs(TA - T) < 1e-4)
				{
					OutLow = FMath::Min3(OutLow, A.Z, B.Z);
					OutHigh = FMath::Max3(OutHigh, A.Z, B.Z);
				}
				continue;
			}
			const double S = (T - TA) / (TB - TA);
			if (S >= -1e-4 && S <= 1.0 + 1e-4)
			{
				const double Z = FMath::Lerp(A.Z, B.Z, FMath::Clamp(S, 0.0, 1.0));
				OutLow = FMath::Min(OutLow, Z);
				OutHigh = FMath::Max(OutHigh, Z);
			}
		}
		return OutLow <= OutHigh;
	}

	/** A floor's height at a point over it, if it is over it. */
	bool HeightOver(const FFloor& Floor, const FVector2D& Point, double& OutZ)
	{
		const double Area = (Floor.B.X - Floor.A.X) * (Floor.C.Y - Floor.A.Y) - (Floor.C.X - Floor.A.X) * (Floor.B.Y - Floor.A.Y);
		if (FMath::Abs(Area) < 1e-6)
		{
			return false;
		}
		const double W0 = ((Floor.B.X - Point.X) * (Floor.C.Y - Point.Y) - (Floor.C.X - Point.X) * (Floor.B.Y - Point.Y)) / Area;
		const double W1 = ((Floor.C.X - Point.X) * (Floor.A.Y - Point.Y) - (Floor.A.X - Point.X) * (Floor.C.Y - Point.Y)) / Area;
		const double W2 = 1.0 - W0 - W1;
		constexpr double Edge = -1e-4;
		if (W0 < Edge || W1 < Edge || W2 < Edge)
		{
			return false;
		}
		OutZ = W0 * Floor.A.Z + W1 * Floor.B.Z + W2 * Floor.C.Z;
		return true;
	}

	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D);

	/** How near two segments in plan come: 0 where they cross. */
	double Apart(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		if (Cross(A, B, C, D))
		{
			return 0.0;
		}
		double T = 0;
		return FMath::Min(FMath::Min(DreamCityGeometry::DistanceToSegment(A, C, D, T), DreamCityGeometry::DistanceToSegment(B, C, D, T)),
			FMath::Min(DreamCityGeometry::DistanceToSegment(C, A, B, T), DreamCityGeometry::DistanceToSegment(D, A, B, T)));
	}

	/** Whether two segments in plan cross or touch. */
	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const auto Side = [](const FVector2D& P, const FVector2D& Q, const FVector2D& R) { return FVector2D::CrossProduct(Q - P, R - P); };
		const double D1 = Side(C, D, A);
		const double D2 = Side(C, D, B);
		const double D3 = Side(A, B, C);
		const double D4 = Side(A, B, D);
		constexpr double Touch = 1e-6;
		return ((D1 > Touch && D2 < -Touch) || (D1 < -Touch && D2 > Touch) || FMath::Abs(D1) <= Touch || FMath::Abs(D2) <= Touch)
			&& ((D3 > Touch && D4 < -Touch) || (D3 < -Touch && D4 > Touch) || FMath::Abs(D3) <= Touch || FMath::Abs(D4) <= Touch);
	}
}

namespace DreamCity
{
	TArray<FVector2D> SeamsRingOf(const FDreamCityNetwork& Network)
	{
		TArray<FVector2D> Ring;
		for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
		{
			if (Parent.Kind == EDreamCityRoadKind::Boundary && Parent.Points.Num() >= 3)
			{
				for (const FVector& Point : Parent.Points)
				{
					Ring.Add(FVector2D(Point));
				}
				break;
			}
		}
		return Ring;
	}

	TArray<FDreamCitySeamSquare> GatherSeams(const FDreamCitySeams& Seams, const double Size)
	{
		TMap<FIntPoint, FDreamCitySeamSquare> Squares;
		const auto SquareOf = [Size, &Squares](const FVector2D& Point) -> FDreamCitySeamSquare&
		{
			const FIntPoint Key(FMath::FloorToInt32(Point.X / Size), FMath::FloorToInt32(Point.Y / Size));
			FDreamCitySeamSquare& Square = Squares.FindOrAdd(Key);
			Square.Square = Key;
			return Square;
		};
		for (const FVector2D& Hole : Seams.Holes)
		{
			FDreamCitySeamSquare& Square = SquareOf(Hole);
			Square.At = Square.Holes + Square.Steps == 0 ? FVector(Hole, 0.0) : Square.At;
			++Square.Holes;
		}
		for (int32 Index = 0; Index < Seams.Steps.Num(); ++Index)
		{
			FDreamCitySeamSquare& Square = SquareOf(FVector2D(Seams.Steps[Index]));
			if (!Square.bStep)
			{
				Square.bStep = true;
				Square.Higher = Seams.Higher.IsValidIndex(Index) ? Seams.Higher[Index] : EDreamCitySurfaceKind{};
				Square.Lower = Seams.Lower.IsValidIndex(Index) ? Seams.Lower[Index] : EDreamCitySurfaceKind{};
				Square.At = Square.Holes == 0 ? Seams.Steps[Index] : Square.At;
			}
			++Square.Steps;
			Square.Drop = FMath::Max(Square.Drop, Seams.Drops.IsValidIndex(Index) ? Seams.Drops[Index] : 0.0);
		}
		TArray<FDreamCitySeamSquare> Sorted;
		Squares.GenerateValueArray(Sorted);
		Sorted.Sort([](const FDreamCitySeamSquare& A, const FDreamCitySeamSquare& B)
		{
			const int32 SeamsA = A.Holes + A.Steps;
			const int32 SeamsB = B.Holes + B.Steps;
			return SeamsA != SeamsB ? SeamsA > SeamsB : A.Square.Y != B.Square.Y ? A.Square.Y < B.Square.Y : A.Square.X < B.Square.X;
		});
		return Sorted;
	}

	FDreamCitySeams FindSeams(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const TConstArrayView<FVector2D> Within, const double Spacing, const double MinStep)
	{
		using namespace DreamCitySeamsPrivate;

		FDreamCitySeams Out;
		if (Within.Num() < 3 || Spacing <= 0)
		{
			return Out;
		}
		// Every floor and every face standing up, kept by the squares they reach over.
		TArray<FFloor> Floors;
		TArray<FFace> Faces;
		TMap<FIntPoint, TArray<int32>> FloorsIn;
		TMap<FIntPoint, TArray<int32>> FacesIn;
		const auto Keep = [](TMap<FIntPoint, TArray<int32>>& Into, const FBox2D& Box, const int32 Index)
		{
			const FIntPoint Min = BucketOf(Box.Min);
			const FIntPoint Max = BucketOf(Box.Max);
			for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
			{
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					Into.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		};
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Building || Surface.Kind == EDreamCitySurfaceKind::StreetPiece || Surface.Kind == EDreamCitySurfaceKind::Marking
				|| Surface.Kind == EDreamCitySurfaceKind::Lamp || Surface.Kind == EDreamCitySurfaceKind::Cable || Surface.Kind == EDreamCitySurfaceKind::Lettering
				|| Surface.Kind == EDreamCitySurfaceKind::BusLane || Surface.Kind == EDreamCitySurfaceKind::MarkingYellow || Surface.Kind == EDreamCitySurfaceKind::BikeLane
				|| Surface.Kind == EDreamCitySurfaceKind::Tactile || Surface.Kind == EDreamCitySurfaceKind::Hump || Surface.Kind == EDreamCitySurfaceKind::HumpYellow)
			{
				continue;
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector A(Surface.Positions[Surface.Indices[Index]]);
				const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
				const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
				const FVector Normal = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
				if (Normal.IsNearlyZero())
				{
					continue;
				}
				FBox2D Box(ForceInit);
				Box += FVector2D(A);
				Box += FVector2D(B);
				Box += FVector2D(C);
				if (Normal.Z > FloorUp)
				{
					Keep(FloorsIn, Box, Floors.Num());
					Floors.Add({ A, B, C, Surface.Kind });
				}
				else if (FMath::Abs(Normal.Z) < FloorUp)
				{
					FFace& Face = Faces.AddDefaulted_GetRef();
					const FVector2D Corners[3] = { FVector2D(A), FVector2D(B), FVector2D(C) };
					double Furthest = -1;
					for (int32 I = 0; I < 3; ++I)
					{
						for (int32 J = I + 1; J < 3; ++J)
						{
							const double Distance = FVector2D::DistSquared(Corners[I], Corners[J]);
							if (Distance > Furthest)
							{
								Furthest = Distance;
								Face.P = Corners[I];
								Face.Q = Corners[J];
							}
						}
					}
					Face.Low = FMath::Min3(A.Z, B.Z, C.Z);
					Face.High = FMath::Max3(A.Z, B.Z, C.Z);
					Face.Corners[0] = A;
					Face.Corners[1] = B;
					Face.Corners[2] = C;
					Keep(FacesIn, Box.ExpandBy(1.0), Faces.Num() - 1);
				}
			}
		}

		// The highest floor over each place of the grid inside Within.
		FBox2D Area(ForceInit);
		for (const FVector2D& Point : Within)
		{
			Area += Point;
		}
		const int32 Columns = FMath::FloorToInt32(Area.GetSize().X / Spacing) + 1;
		const int32 Rows = FMath::FloorToInt32(Area.GetSize().Y / Spacing) + 1;
		constexpr double Nothing = TNumericLimits<double>::Lowest();
		TArray<double> Top;
		TArray<EDreamCitySurfaceKind> TopKind;
		TArray<bool> bInside;
		Top.Init(Nothing, Columns * Rows);
		TopKind.Init(EDreamCitySurfaceKind::Ground, Columns * Rows);
		bInside.Init(false, Columns * Rows);
		// Off the round numbers a road's or a deck's corners are drawn at, so no place falls exactly on one.
		const auto PlaceAt = [&Area, Spacing](const int32 Column, const int32 Row) { return Area.Min + FVector2D(Column + GridShift, Row + GridShift) * Spacing; };
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const FVector2D Place = PlaceAt(Column, Row);
				if (!DreamCityGeometry::PointInRing(Place, Within))
				{
					continue;
				}
				const int32 Cell = Row * Columns + Column;
				bInside[Cell] = true;
				++Out.Places;
				if (const TArray<int32>* Near = FloorsIn.Find(BucketOf(Place)))
				{
					for (const int32 Index : *Near)
					{
						double Z = 0;
						if (HeightOver(Floors[Index], Place, Z) && Z > Top[Cell])
						{
							Top[Cell] = Z;
							TopKind[Cell] = Floors[Index].Kind;
						}
					}
				}
				if (Top[Cell] == Nothing)
				{
					Out.Holes.Add(Place);
				}
			}
		}

		// The highest floor over any point.
		const auto TopAt = [&Floors, &FloorsIn](const FVector2D& Point)
		{
			double Best = TNumericLimits<double>::Lowest();
			if (const TArray<int32>* Near = FloorsIn.Find(BucketOf(Point)))
			{
				for (const int32 Index : *Near)
				{
					double Z = 0;
					if (HeightOver(Floors[Index], Point, Z))
					{
						Best = FMath::Max(Best, Z);
					}
				}
			}
			return Best;
		};
		// Between each place and the next along X and along Y, a drop with nothing standing across it: where the floor drops
		// all at once between two looks at it, not over a slope.
		const auto Closed = [&Faces, &FacesIn](const FVector2D& From, const FVector2D& To, const double Low, const double High)
		{
			// What the faces passing there stand over the drop, each where it passes, joined where they meet: one sloping wall
			// drawn as triangles, or a parapet over the wall under it.
			TArray<TPair<double, double>> Spans;
			const FVector2D Middle = (From + To) * 0.5;
			TSet<int32> Seen;
			for (const FVector2D& End : { From, To })
			{
				const TArray<int32>* Near = FacesIn.Find(BucketOf(End));
				if (!Near)
				{
					continue;
				}
				for (const int32 Index : *Near)
				{
					if (Seen.Contains(Index))
					{
						continue;
					}
					Seen.Add(Index);
					// Hanging from the higher floor's edge, down at least half a metre or the whole drop: a deck's edge, a
					// cutting's wall, a portal over a tunnel's mouth.
					const FFace& Face = Faces[Index];
					if (Apart(From, To, Face.P, Face.Q) > FaceReach)
					{
						continue;
					}
					if (Face.High >= High - HangReach && Face.Low <= High - FMath::Min(High - Low, LeastHang))
					{
						return true;
					}
					double SpanLow = 0;
					double SpanHigh = 0;
					if (StandsAt(Face, Middle, SpanLow, SpanHigh))
					{
						Spans.Emplace(SpanLow, SpanHigh);
					}
				}
			}
			Spans.Sort([](const TPair<double, double>& X, const TPair<double, double>& Y) { return X.Key < Y.Key; });
			for (int32 Index = 0; Index < Spans.Num(); ++Index)
			{
				double SpanLow = Spans[Index].Key;
				double SpanHigh = Spans[Index].Value;
				while (Index + 1 < Spans.Num() && Spans[Index + 1].Key <= SpanHigh + 2.0)
				{
					SpanHigh = FMath::Max(SpanHigh, Spans[++Index].Value);
				}
				if (SpanHigh >= High - HangReach && SpanLow <= High - FMath::Min(High - Low, LeastHang))
				{
					return true;
				}
			}
			return false;
		};
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const int32 Cell = Row * Columns + Column;
				if (!bInside[Cell] || Top[Cell] == Nothing)
				{
					continue;
				}
				for (const FIntPoint& Step : { FIntPoint(1, 0), FIntPoint(0, 1) })
				{
					const int32 NextColumn = Column + Step.X;
					const int32 NextRow = Row + Step.Y;
					if (NextColumn >= Columns || NextRow >= Rows)
					{
						continue;
					}
					const int32 Next = NextRow * Columns + NextColumn;
					if (!bInside[Next] || Top[Next] == Nothing)
					{
						continue;
					}
					const double Drop = FMath::Abs(Top[Cell] - Top[Next]);
					if (Drop <= MinStep)
					{
						continue;
					}
					const FVector2D Here = PlaceAt(Column, Row);
					const FVector2D There = PlaceAt(NextColumn, NextRow);
					double Jump = 0;
					FVector2D From = Here;
					FVector2D To = There;
					double Previous = Top[Cell];
					double JumpLow = 0;
					double JumpHigh = 0;
					for (int32 Look = 1; Look <= StepLooks; ++Look)
					{
						const FVector2D Point = FMath::Lerp(Here, There, double(Look) / StepLooks);
						const double Z = Look == StepLooks ? Top[Next] : TopAt(Point);
						if (Z == Nothing)
						{
							continue;
						}
						if (FMath::Abs(Z - Previous) > Jump)
						{
							Jump = FMath::Abs(Z - Previous);
							From = FMath::Lerp(Here, There, double(Look - 1) / StepLooks);
							To = Point;
							JumpLow = FMath::Min(Z, Previous);
							JumpHigh = FMath::Max(Z, Previous);
						}
						Previous = Z;
					}
					if (Jump <= MinStep)
					{
						continue;
					}
					const double Low = JumpLow;
					const double High = JumpHigh;
					if (!Closed(From, To, Low, High))
					{
						Out.Steps.Emplace(Top[Cell] > Top[Next] ? Here : There, High);
						Out.Drops.Add(Drop);
						Out.Higher.Add(Top[Cell] > Top[Next] ? TopKind[Cell] : TopKind[Next]);
						Out.Lower.Add(Top[Cell] > Top[Next] ? TopKind[Next] : TopKind[Cell]);
					}
				}
			}
		}
		return Out;
	}
}
