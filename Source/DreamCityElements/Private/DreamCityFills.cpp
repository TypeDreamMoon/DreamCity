// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFills.h"

#include "Algo/Reverse.h"
#include "DreamCityBlocks.h"
#include "DreamCityGeometry.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityFillsPrivate
{
	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	double SignedArea(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			Sum += Cross(Polygon[Index], Polygon[(Index + 1) % Polygon.Num()]);
		}
		return Sum * 0.5;
	}

	double DistanceToOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Best;
	}

	/**
	 * Where the line Origin + t Direction is inside the polygon, as pairs of t. A vertex exactly on the line
	 * counts as being on its left, as if the line were moved a hair to the right, so a line through a vertex or
	 * along an edge is cut consistently.
	 */
	TArray<TPair<double, double>> InsideSpans(const TArray<FVector2D>& Polygon, const FVector2D& Origin, const FVector2D& Direction)
	{
		TArray<double> Crossings;
		const int32 Num = Polygon.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Num];
			const double SideA = Cross(Direction, A - Origin);
			const double SideB = Cross(Direction, B - Origin);
			if ((SideA >= 0) == (SideB >= 0))
			{
				continue;
			}
			// The point of AB on the line, and how far along the line it is.
			const double S = SideA / (SideA - SideB);
			const FVector2D Point = A + (B - A) * S;
			Crossings.Add(FVector2D::DotProduct(Point - Origin, Direction) / Direction.SizeSquared());
		}
		Crossings.Sort();
		TArray<TPair<double, double>> Spans;
		for (int32 Index = 0; Index + 1 < Crossings.Num(); Index += 2)
		{
			Spans.Emplace(Crossings[Index], Crossings[Index + 1]);
		}
		return Spans;
	}

	/** A convex polygon, counter-clockwise, whose every edge remembers which site's bisector made it. */
	struct FLabelledConvex
	{
		TArray<FVector2D> Points;
		TArray<int32> Labels; // Labels[i]: the edge from Points[i] to the next; INDEX_NONE for the starting square
	};

	/** Keeps the part of the polygon where (P - Middle) . Normal <= 0; the new edge is labelled Label. */
	FLabelledConvex ClipConvex(const FLabelledConvex& Shape, const FVector2D& Middle, const FVector2D& Normal, const int32 Label)
	{
		FLabelledConvex Out;
		const int32 Num = Shape.Points.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector2D& P = Shape.Points[Index];
			const FVector2D& Q = Shape.Points[(Index + 1) % Num];
			const double FP = FVector2D::DotProduct(P - Middle, Normal);
			const double FQ = FVector2D::DotProduct(Q - Middle, Normal);
			const bool bInP = FP <= 0;
			const bool bInQ = FQ <= 0;
			if (bInP)
			{
				Out.Points.Add(P);
				Out.Labels.Add(Shape.Labels[Index]);
			}
			if (bInP != bInQ)
			{
				const FVector2D Crossing = P + (Q - P) * (FP / (FP - FQ));
				Out.Points.Add(Crossing);
				// Leaving: the clip edge follows. Entering: the rest of this edge follows.
				Out.Labels.Add(bInP ? Label : Shape.Labels[Index]);
			}
		}
		return Out;
	}

	/** The subject polygon cut down to a convex counter-clockwise one, edge by edge. */
	TArray<FVector2D> ClipToConvex(TArray<FVector2D> Subject, const TArray<FVector2D>& Convex)
	{
		for (int32 Edge = 0; Edge < Convex.Num() && !Subject.IsEmpty(); ++Edge)
		{
			const FVector2D& A = Convex[Edge];
			const FVector2D& B = Convex[(Edge + 1) % Convex.Num()];
			const FVector2D Along = B - A;
			TArray<FVector2D> Kept;
			for (int32 Index = 0; Index < Subject.Num(); ++Index)
			{
				const FVector2D& P = Subject[Index];
				const FVector2D& Q = Subject[(Index + 1) % Subject.Num()];
				const double SP = Cross(Along, P - A);
				const double SQ = Cross(Along, Q - A);
				if (SP >= 0)
				{
					Kept.Add(P);
				}
				if ((SP >= 0) != (SQ >= 0))
				{
					Kept.Add(P + (Q - P) * (SP / (SP - SQ)));
				}
			}
			Subject = MoveTemp(Kept);
		}
		return Subject;
	}

	struct FPiece
	{
		int32 Axis = 0;
		int64 Line = 0;
		int32 Piece = 0;
		FDreamCityId LineId;
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D End = FVector2D::ZeroVector;
		TArray<double> Breaks; // where streets of the other axis cross it, as fractions from Start
	};

	bool SegmentCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double& OutT, double& OutU)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = Cross(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		OutT = Cross(C - A, S) / Denominator;
		OutU = Cross(C - A, R) / Denominator;
		return OutT > 0 && OutT < 1 && OutU > 0 && OutU < 1;
	}
}

namespace DreamCityFillsPrivate
{
	/** The point of the segment from A to B nearest a point. */
	FVector2D NearestOnSegment(const FVector2D& A, const FVector2D& B, const FVector2D& Point)
	{
		const FVector2D Along = B - A;
		const double Length2 = Along.SizeSquared();
		return Length2 > 0 ? A + Along * FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : A;
	}
}

FDreamCityFillResult FillGrid(const FDreamCityFillFrame& Frame, const FDreamCityGridSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Cell.X <= 0 || Settings.Cell.Y <= 0)
	{
		return Result;
	}
	const FVector2D Axis = Frame.Axis.GetSafeNormal();
	const FVector2D U = Axis.GetRotated(FMath::RadiansToDegrees(Settings.Turn));
	const FVector2D V(-U.Y, U.X);

	double MinU = TNumericLimits<double>::Max();
	double MaxU = TNumericLimits<double>::Lowest();
	double MinV = MinU;
	double MaxV = MaxU;
	for (const FVector2D& Point : Frame.Polygon)
	{
		const FVector2D Local = Point - Frame.Anchor;
		MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
		MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
		MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
		MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
	}

	// Street k of an axis: its identity, and how far across from the anchor it runs, jittered.
	const auto LineIdOf = [&Frame](const int32 AxisIndex, const int64 Line)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge, Frame.District).Text(TEXT("grid")).Id(Frame.Face).Int(AxisIndex).Int(Line).Build();
	};
	const auto OffsetOf = [&Frame, &Settings, &LineIdOf](const int32 AxisIndex, const int64 Line)
	{
		const double Spacing = AxisIndex == 0 ? Settings.Cell.Y : Settings.Cell.X;
		FDreamCityRandom Random(DreamCity::SeedFor(Frame.Seed, LineIdOf(AxisIndex, Line)));
		return Line * Spacing + Settings.Jitter * 0.5 * Spacing * (2.0 * Random.Fraction() - 1.0);
	};

	// Every street's pieces inside the block. Axis 0 streets run along U, k spacings across along V; axis 1
	// streets run along V, k spacings along U. A piece keeps its index whether or not it is left out, so a sliver
	// appearing elsewhere never renumbers the rest.
	TArray<FPiece> Pieces;
	for (int32 AxisIndex = 0; AxisIndex < 2; ++AxisIndex)
	{
		const FVector2D Along = AxisIndex == 0 ? U : V;
		const FVector2D Across = AxisIndex == 0 ? V : U;
		const double Spacing = AxisIndex == 0 ? Settings.Cell.Y : Settings.Cell.X;
		const double From = AxisIndex == 0 ? MinV : MinU;
		const double To = AxisIndex == 0 ? MaxV : MaxU;
		for (int64 Line = FMath::FloorToInt64(From / Spacing); Line <= FMath::CeilToInt64(To / Spacing); ++Line)
		{
			const FDreamCityId LineId = LineIdOf(AxisIndex, Line);
			const double Offset = OffsetOf(AxisIndex, Line);
			const FVector2D Origin = Frame.Anchor + Across * Offset;
			const TArray<TPair<double, double>> Spans = InsideSpans(Frame.Polygon, Origin, Along);
			for (int32 Span = 0; Span < Spans.Num(); ++Span)
			{
				const FVector2D Start = Origin + Along * Spans[Span].Key;
				const FVector2D End = Origin + Along * Spans[Span].Value;
				if (FVector2D::Distance(Start, End) < UE_KINDA_SMALL_NUMBER || DistanceToOutline(Frame.Polygon, (Start + End) * 0.5) < Settings.MinGap * Spacing)
				{
					continue;
				}
				FPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Axis = AxisIndex;
				Piece.Line = Line;
				Piece.Piece = Span;
				Piece.LineId = LineId;
				Piece.Start = Start;
				Piece.End = End;
			}
		}
	}

	// Where the two families cross.
	for (int32 First = 0; First < Pieces.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Pieces.Num(); ++Second)
		{
			FPiece& A = Pieces[First];
			FPiece& B = Pieces[Second];
			double T = 0;
			double S = 0;
			if (A.Axis != B.Axis && SegmentCross(A.Start, A.End, B.Start, B.End, T, S))
			{
				A.Breaks.Add(T);
				B.Breaks.Add(S);
			}
		}
	}

	// Stretches between crossings; a merge leaves some out, and each run of the rest is a road.
	for (FPiece& Piece : Pieces)
	{
		Piece.Breaks.Sort();
		TArray<double> Stops = { 0.0 };
		Stops.Append(Piece.Breaks);
		Stops.Add(1.0);
		const int32 Stretches = Stops.Num() - 1;
		TArray<bool> Kept;
		for (int32 Stretch = 0; Stretch < Stretches; ++Stretch)
		{
			FDreamCityRandom Random(DreamCity::SeedFor(DreamCity::SeedFor(Frame.Seed, Piece.LineId), FString::Printf(TEXT("%d/%d"), Piece.Piece, Stretch)));
			Kept.Add(Random.Fraction() >= Settings.Merge);
		}
		for (int32 Stretch = 0; Stretch < Stretches;)
		{
			if (!Kept[Stretch])
			{
				++Stretch;
				continue;
			}
			const int32 First = Stretch;
			while (Stretch < Stretches && Kept[Stretch])
			{
				++Stretch;
			}
			FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
			FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
			Builder.Text(TEXT("grid")).Id(Frame.Face).Int(Piece.Axis).Int(Piece.Line).Int(Piece.Piece).Int(First);
			Road.ParentEdge = Builder.Build();
			Road.Recipe = Builder.Recipe();
			Road.Class = Settings.Class;
			for (int32 Stop = First; Stop <= Stretch; ++Stop)
			{
				Road.Points.Add(FMath::Lerp(Piece.Start, Piece.End, Stops[Stop]));
			}
		}
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });

	// Back alleys down the middle of the cells, along their long sides: midway between streets k and k + 1 of that axis,
	// cut to the block and broken where the streets across it cross, each stretch drawn from street k's stream. A middle
	// lying along the block's edge would only cut a sliver off the lots there, and is left out.
	if (Settings.Alley > 0)
	{
		const int32 AlleyAxis = Settings.Cell.X >= Settings.Cell.Y ? 0 : 1;
		const FVector2D Along = AlleyAxis == 0 ? U : V;
		const FVector2D Across = AlleyAxis == 0 ? V : U;
		const double Spacing = AlleyAxis == 0 ? Settings.Cell.Y : Settings.Cell.X;
		const double From = AlleyAxis == 0 ? MinV : MinU;
		const double To = AlleyAxis == 0 ? MaxV : MaxU;
		for (int64 Line = FMath::FloorToInt64(From / Spacing) - 1; Line <= FMath::CeilToInt64(To / Spacing); ++Line)
		{
			const double Offset = (OffsetOf(AlleyAxis, Line) + OffsetOf(AlleyAxis, Line + 1)) * 0.5;
			const FVector2D Origin = Frame.Anchor + Across * Offset;
			const uint64 Stream = DreamCity::SeedFor(Frame.Seed, LineIdOf(AlleyAxis, Line));
			const TArray<TPair<double, double>> Spans = InsideSpans(Frame.Polygon, Origin, Along);
			for (int32 Span = 0; Span < Spans.Num(); ++Span)
			{
				const FVector2D Start = Origin + Along * Spans[Span].Key;
				const FVector2D End = Origin + Along * Spans[Span].Value;
				TArray<double> Stops = { 0.0, 1.0 };
				for (const FPiece& Piece : Pieces)
				{
					double T = 0;
					double S = 0;
					if (Piece.Axis != AlleyAxis && SegmentCross(Start, End, Piece.Start, Piece.End, T, S))
					{
						Stops.Add(T);
					}
				}
				Stops.Sort();
				for (int32 Stretch = 0; Stretch + 1 < Stops.Num(); ++Stretch)
				{
					FDreamCityRandom Random(DreamCity::SeedFor(Stream, FString::Printf(TEXT("alley/%d/%d"), Span, Stretch)));
					const bool bAlley = Random.Fraction() < Settings.Alley;
					const FVector2D A = FMath::Lerp(Start, End, Stops[Stretch]);
					const FVector2D B = FMath::Lerp(Start, End, Stops[Stretch + 1]);
					if (!bAlley || FVector2D::Distance(A, B) < 2.0 * Settings.AlleyWidth
						|| DistanceToOutline(Frame.Polygon, (A + B) * 0.5) < 0.5 * Settings.MinGap * Spacing)
					{
						continue;
					}
					FDreamCityFillAlley& Alley = Result.Alleys.AddDefaulted_GetRef();
					Alley.Points = { A, B };
					Alley.Width = Settings.AlleyWidth;
				}
			}
		}
	}
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** A jittered hexagonal lattice over a block, a row beyond it all round, and each point's Voronoi cell. */
	struct FLattice
	{
		TArray<FIntPoint> Indices;
		TArray<FVector2D> Sites;
		TArray<uint64> Seeds;
		TArray<FLabelledConvex> Cells;
	};

	/** SeedOf gives each lattice point the seed its jitter is drawn from. */
	FLattice BuildLattice(const FDreamCityFillFrame& Frame, const double Spacing, const double Jitter, const TFunctionRef<uint64(int32 I, int32 J)> SeedOf)
	{
		FLattice Lattice;
		const FVector2D U = Frame.Axis.GetSafeNormal();
		const FVector2D V(-U.Y, U.X);
		const double Row = Spacing * UE_DOUBLE_HALF_SQRT_3;

		double MinU = TNumericLimits<double>::Max();
		double MaxU = TNumericLimits<double>::Lowest();
		double MinV = MinU;
		double MaxV = MaxU;
		for (const FVector2D& Point : Frame.Polygon)
		{
			const FVector2D Local = Point - Frame.Anchor;
			MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
			MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
			MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
			MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
		}
		for (int32 J = FMath::FloorToInt32(MinV / Row) - 1; J <= FMath::CeilToInt32(MaxV / Row) + 1; ++J)
		{
			for (int32 I = FMath::FloorToInt32(MinU / Spacing) - 2; I <= FMath::CeilToInt32(MaxU / Spacing) + 1; ++I)
			{
				const uint64 Seed = SeedOf(I, J);
				FDreamCityRandom Random(Seed);
				const double Angle = Random.Fraction() * UE_DOUBLE_TWO_PI;
				const double Radius = Jitter * 0.5 * Spacing * FMath::Sqrt(Random.Fraction());
				Lattice.Indices.Add(FIntPoint(I, J));
				Lattice.Seeds.Add(Seed);
				Lattice.Sites.Add(Frame.Anchor + U * (I * Spacing + ((J & 1) ? Spacing * 0.5 : 0.0)) + V * (J * Row)
					+ FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
		}

		// Each cell: a square well round its site, cut by the bisector with every site near enough to matter.
		Lattice.Cells.SetNum(Lattice.Sites.Num());
		for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
		{
			const FVector2D& Center = Lattice.Sites[A];
			const double Half = 2.0 * Spacing;
			FLabelledConvex& Cell = Lattice.Cells[A];
			Cell.Points = { Center + FVector2D(-Half, -Half), Center + FVector2D(Half, -Half), Center + FVector2D(Half, Half), Center + FVector2D(-Half, Half) };
			Cell.Labels = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
			for (int32 B = 0; B < Lattice.Sites.Num(); ++B)
			{
				if (B != A && FVector2D::DistSquared(Center, Lattice.Sites[B]) < FMath::Square(3.0 * Spacing))
				{
					Cell = ClipConvex(Cell, (Center + Lattice.Sites[B]) * 0.5, Lattice.Sites[B] - Center, B);
				}
			}
		}
		return Lattice;
	}

	/** Lattice order: row, then column. Borders are taken once, from the earlier of their two points. */
	bool LatticeLess(const FIntPoint& A, const FIntPoint& B)
	{
		return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
	}

	/**
	 * Every border between two cells, cut to the block, as pieces numbered along it. Visit is told the two cells,
	 * the piece's number (pieces left out for being short keep theirs) and its ends.
	 */
	void ForEachBorder(const FDreamCityFillFrame& Frame, const FLattice& Lattice, const double MinLength,
		const TFunctionRef<void(int32 A, int32 B, int32 Piece, const FVector2D& Start, const FVector2D& End)> Visit)
	{
		for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
		{
			const FLabelledConvex& Cell = Lattice.Cells[A];
			for (int32 Edge = 0; Edge < Cell.Points.Num(); ++Edge)
			{
				const int32 B = Cell.Labels[Edge];
				if (B == INDEX_NONE || !LatticeLess(Lattice.Indices[A], Lattice.Indices[B]))
				{
					continue;
				}
				const FVector2D Start = Cell.Points[Edge];
				const FVector2D End = Cell.Points[(Edge + 1) % Cell.Points.Num()];
				int32 Piece = 0;
				for (const TPair<double, double>& Span : InsideSpans(Frame.Polygon, Start, End - Start))
				{
					const double From = FMath::Max(Span.Key, 0.0);
					const double To = FMath::Min(Span.Value, 1.0);
					if (To <= From)
					{
						continue;
					}
					const int32 Index = Piece++;
					const FVector2D PieceStart = FMath::Lerp(Start, End, From);
					const FVector2D PieceEnd = FMath::Lerp(Start, End, To);
					if (FVector2D::Distance(PieceStart, PieceEnd) >= MinLength)
					{
						Visit(A, B, Index, PieceStart, PieceEnd);
					}
				}
			}
		}
	}
}

FDreamCityFillResult FillPatchwork(const FDreamCityFillFrame& Frame, const FDreamCityPatchworkSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const auto PatchId = [&Frame](const int32 I, const int32 J)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::District, Frame.District).Text(TEXT("patch")).Id(Frame.Face).Int(I).Int(J).Build();
	};
	const FLattice Lattice = BuildLattice(Frame, Settings.Spacing, Settings.Jitter, [&Frame, &PatchId](const int32 I, const int32 J)
	{
		return DreamCity::SeedFor(Frame.Seed, PatchId(I, J));
	});

	// The patches are the cells' shares of the block.
	TArray<int32> PatchOf;
	PatchOf.Init(INDEX_NONE, Lattice.Sites.Num());
	for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
	{
		TArray<FVector2D> Share = ClipToConvex(Frame.Polygon, Lattice.Cells[A].Points);
		if (Share.Num() >= 3 && SignedArea(Share) > 1.0)
		{
			PatchOf[A] = Result.Patches.Num();
			FDreamCityPatch& Patch = Result.Patches.AddDefaulted_GetRef();
			Patch.Lattice = Lattice.Indices[A];
			Patch.Id = PatchId(Patch.Lattice.X, Patch.Lattice.Y);
			Patch.Site = Lattice.Sites[A];
			Patch.Seed = Lattice.Seeds[A];
			Patch.Polygon = MoveTemp(Share);
		}
	}

	// A road along each border two patches share, where it runs inside the block.
	ForEachBorder(Frame, Lattice, Settings.MinRoad * Settings.Spacing, [&](const int32 A, const int32 B, const int32 Piece, const FVector2D& Start, const FVector2D& End)
	{
		if (PatchOf[A] == INDEX_NONE || PatchOf[B] == INDEX_NONE)
		{
			return;
		}
		const FDreamCityId& First = Result.Patches[PatchOf[A]].Id;
		const FDreamCityId& Second = Result.Patches[PatchOf[B]].Id;
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("patchwork")).Id(Frame.Face).Id(First < Second ? First : Second).Id(First < Second ? Second : First).Int(Piece);
		Road.ParentEdge = Builder.Build();
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points = { Start, End };
	});
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

FDreamCityFillResult FillOrganic(const FDreamCityFillFrame& Frame, const FDreamCityOrganicSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const FLattice Lattice = BuildLattice(Frame, Settings.Spacing, Settings.Jitter, [&Frame](const int32 I, const int32 J)
	{
		return DreamCity::SeedFor(Frame.Seed, FString::Printf(TEXT("organic/%d/%d"), I, J));
	});

	// A street along every border between two cells, unless the draw for that border drops it.
	ForEachBorder(Frame, Lattice, Settings.MinRoad * Settings.Spacing, [&](const int32 A, const int32 B, const int32 Piece, const FVector2D& Start, const FVector2D& End)
	{
		const FIntPoint& First = Lattice.Indices[A];
		const FIntPoint& Second = Lattice.Indices[B];
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("organic")).Id(Frame.Face).Int(First.X).Int(First.Y).Int(Second.X).Int(Second.Y).Int(Piece);
		const FDreamCityId Id = Builder.Build();
		FDreamCityRandom Random(DreamCity::SeedFor(Frame.Seed, Id));
		if (Random.Fraction() < Settings.Drop)
		{
			return;
		}
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		Road.ParentEdge = Id;
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points = { Start, End };
	});
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** An angle brought into [-45, 45) degrees: how far a cross turns, the short way. */
	double QuarterTurn(const double Angle)
	{
		return Angle - UE_DOUBLE_HALF_PI * FMath::FloorToDouble((Angle + UE_DOUBLE_PI * 0.25) / UE_DOUBLE_HALF_PI);
	}

	/**
	 * A cross field: at every point, the two directions at right angles that streets there run in, from the lines
	 * given. A line and a line at right angles to it ask for the same cross, so a cross is an angle modulo 90 degrees.
	 *
	 * Where the lines allow it -- one open line, or one closed ring whose cross comes back to where it started, as round
	 * any block with square corners -- the cross's angle is followed along the line without its 90-degree jumps and
	 * interpolated as a number: each segment weighs in with its length over its squared distance. A block between two
	 * concentric arcs then gets streets along the rings and out from the centre, everywhere. Otherwise -- several lines,
	 * or a ring the cross turns round, as a round block -- the crosses are blended as vectors (cos 4a, sin 4a), each
	 * segment by its length over the square of its squared distance, so the nearest lines rule. Both are softened so a
	 * point on a line is not infinitely sure.
	 */
	class FCrossField
	{
	public:
		FCrossField(const TArray<TArray<FVector2D>>& Lines, const double InSoft)
			: Soft(InSoft)
		{
			for (const TArray<FVector2D>& Line : Lines)
			{
				bool bFirst = true;
				double Previous = 0;
				for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
				{
					const FVector2D Along = Line[Index + 1] - Line[Index];
					const double Length = Along.Size();
					if (Length < UE_KINDA_SMALL_NUMBER)
					{
						continue;
					}
					const double Angle = FMath::Atan2(Along.Y, Along.X);
					FSegment& Segment = Segments.AddDefaulted_GetRef();
					Segment.A = Line[Index];
					Segment.B = Line[Index + 1];
					Segment.Length = Length;
					Segment.Cross = FVector2D(FMath::Cos(4.0 * Angle), FMath::Sin(4.0 * Angle));
					Segment.Unwrapped = bFirst ? Angle - UE_DOUBLE_HALF_PI * FMath::FloorToDouble(Angle / UE_DOUBLE_HALF_PI) : Segments.Last(1).Unwrapped + QuarterTurn(Angle - Previous);
					Previous = Angle;
					bFirst = false;
				}
			}
			bScalar = Lines.Num() == 1 && !Segments.IsEmpty();
			if (bScalar && Lines[0].Num() > 2 && Lines[0][0].Equals(Lines[0].Last(), UE_KINDA_SMALL_NUMBER))
			{
				// A ring: the cross must come back to its first angle once round, turning at the closing corner too.
				const FSegment& First = Segments[0];
				const FSegment& Last = Segments.Last();
				const double FirstAngle = FMath::Atan2(First.B.Y - First.A.Y, First.B.X - First.A.X);
				const double LastAngle = FMath::Atan2(Last.B.Y - Last.A.Y, Last.B.X - Last.A.X);
				bScalar = FMath::Abs(Last.Unwrapped + QuarterTurn(FirstAngle - LastAngle) - First.Unwrapped) < UE_DOUBLE_PI * 0.25;
			}
		}

		/** Of the cross at Point, the direction nearest Along; Along itself where the lines pull every way at once. */
		FVector2D Toward(const FVector2D& Point, const FVector2D& Along) const
		{
			double Angle = 0;
			if (bScalar)
			{
				double Sum = 0;
				double Total = 0;
				for (const FSegment& Segment : Segments)
				{
					double T = 0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, Segment.A, Segment.B, T);
					const double Weight = Segment.Length / (Distance * Distance + Soft);
					Sum += Segment.Unwrapped * Weight;
					Total += Weight;
				}
				Angle = Sum / Total;
			}
			else
			{
				FVector2D Sum = FVector2D::ZeroVector;
				double Total = 0;
				for (const FSegment& Segment : Segments)
				{
					double T = 0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, Segment.A, Segment.B, T);
					const double Weight = Segment.Length / FMath::Square(Distance * Distance + Soft);
					Sum += Segment.Cross * Weight;
					Total += Weight;
				}
				if (Total <= 0 || Sum.Size() < 1e-3 * Total)
				{
					return Along;
				}
				Angle = FMath::Atan2(Sum.Y, Sum.X) * 0.25;
			}
			const FVector2D First(FMath::Cos(Angle), FMath::Sin(Angle));
			const FVector2D Choices[] = { First, FVector2D(-First.Y, First.X), -First, FVector2D(First.Y, -First.X) };
			FVector2D Best = Choices[0];
			for (const FVector2D& Choice : Choices)
			{
				if (FVector2D::DotProduct(Choice, Along) > FVector2D::DotProduct(Best, Along))
				{
					Best = Choice;
				}
			}
			return Best;
		}

	private:
		struct FSegment
		{
			FVector2D A;
			FVector2D B;
			double Length = 0;

			/** The cross as (cos 4a, sin 4a), and its angle followed along the line, radians. */
			FVector2D Cross;
			double Unwrapped = 0;
		};

		TArray<FSegment> Segments;
		double Soft = 1.0;
		bool bScalar = false;
	};

	/** Points of the streets traced so far and of the block's edge, each with the way its line runs there. */
	class FRunningPoints
	{
	public:
		explicit FRunningPoints(const double InCell)
			: Cell(InCell)
		{
		}

		void Add(const FVector2D& Point, const FVector2D& Direction)
		{
			Cells.FindOrAdd(CellOf(Point)).Add({ Point, Direction });
		}

		/** Whether a point within Radius runs within 45 degrees of Direction, either way. */
		bool Near(const FVector2D& Point, const FVector2D& Direction, const double Radius) const
		{
			const FIntPoint Min = CellOf(Point - FVector2D(Radius, Radius));
			const FIntPoint Max = CellOf(Point + FVector2D(Radius, Radius));
			for (int32 X = Min.X; X <= Max.X; ++X)
			{
				for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
				{
					const TArray<FEntry>* Entries = Cells.Find(FIntPoint(X, Y));
					if (!Entries)
					{
						continue;
					}
					for (const FEntry& Entry : *Entries)
					{
						if (FVector2D::DistSquared(Entry.Point, Point) < Radius * Radius && FMath::Abs(FVector2D::DotProduct(Entry.Direction, Direction)) >= UE_DOUBLE_HALF_SQRT_2)
						{
							return true;
						}
					}
				}
			}
			return false;
		}

	private:
		struct FEntry
		{
			FVector2D Point;
			FVector2D Direction;
		};

		FIntPoint CellOf(const FVector2D& Point) const
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
		}

		double Cell = 1.0;
		TMap<FIntPoint, TArray<FEntry>> Cells;
	};

	/** Where a step from A, inside the outline, to B leaves it: the fraction along the step; false if it does not. */
	bool StepLeaves(const TArray<FVector2D>& Outline, const FVector2D& A, const FVector2D& B, double& OutT)
	{
		const FVector2D R = B - A;
		bool bFound = false;
		OutT = 1.0;
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			const FVector2D& C = Outline[Index];
			const FVector2D S = Outline[(Index + 1) % Outline.Num()] - C;
			const double Denominator = Cross(R, S);
			if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const double T = Cross(C - A, S) / Denominator;
			const double U = Cross(C - A, R) / Denominator;
			if (T > 0 && T <= 1 && U >= 0 && U <= 1 && T <= OutT)
			{
				OutT = T;
				bFound = true;
			}
		}
		// A step ending a hair outside without crossing an edge has grazed a vertex: it leaves where it ends.
		return bFound || !DreamCityGeometry::PointInRing(B, Outline);
	}

	enum class EStreetEnd : uint8
	{
		/** It left the block: it ends on one of the block's roads. */
		Outline,
		/** It came alongside another street, or ran out of steps: it ends inside the block. */
		Loose,
		/** It came round to where it started. */
		Closed,
	};

	/** What a street traced so far has: its points and how far along it each lies, from its seed (negative behind). */
	struct FTracedPoints
	{
		TArray<FVector2D> Points;
		TArray<FVector2D> Directions;
		TArray<double> Arcs;
	};

	struct FTraceRules
	{
		const TArray<FVector2D>* Outline = nullptr;
		const FCrossField* Field = nullptr;
		const FRunningPoints* Others = nullptr;
		double Step = 0;
		double Stop = 0;
		int32 MaxSteps = 0;
	};

	/**
	 * One half of a street, from its seed along Direction, by fourth-order Runge-Kutta over the field, each step
	 * keeping to the direction of the last. Own holds the street's points so far; the half's are added to it.
	 */
	EStreetEnd TraceHalf(const FTraceRules& Rules, const FVector2D& Seed, FVector2D Direction, const bool bForward, FTracedPoints& Own, TArray<FVector2D>& OutPoints)
	{
		const FCrossField& Field = *Rules.Field;
		const double Step = Rules.Step;
		FVector2D Point = Seed;
		double Arc = 0;
		for (int32 Count = 0; Count < Rules.MaxSteps; ++Count)
		{
			const FVector2D K1 = Field.Toward(Point, Direction);
			const FVector2D K2 = Field.Toward(Point + K1 * (Step * 0.5), K1);
			const FVector2D K3 = Field.Toward(Point + K2 * (Step * 0.5), K2);
			const FVector2D K4 = Field.Toward(Point + K3 * Step, K3);
			FVector2D Heading = (K1 + K2 * 2.0 + K3 * 2.0 + K4).GetSafeNormal();
			if (Heading.IsNearlyZero())
			{
				Heading = K1;
			}
			const FVector2D Next = Point + Heading * Step;
			const double NextArc = Arc + Step;

			double T = 1.0;
			if (StepLeaves(*Rules.Outline, Point, Next, T))
			{
				OutPoints.Add(FMath::Lerp(Point, Next, T));
				return EStreetEnd::Outline;
			}
			if (bForward && NextArc > 4.0 * Rules.Stop && FVector2D::Distance(Next, Seed) < 1.5 * Step)
			{
				OutPoints.Add(Seed);
				return EStreetEnd::Closed;
			}
			if (Rules.Others->Near(Next, Heading, Rules.Stop))
			{
				return EStreetEnd::Loose;
			}
			// Its own earlier points count too, but not those just behind it, nor, going forward, those round its seed,
			// so that a street coming round to its start can close.
			const double SignedArc = bForward ? NextArc : -NextArc;
			for (int32 Index = 0; Index < Own.Points.Num(); ++Index)
			{
				const double Apart = FMath::Abs(Own.Arcs[Index] - SignedArc);
				if (Apart > 3.0 * Rules.Stop && !(bForward && Own.Arcs[Index] >= 0 && Own.Arcs[Index] < 2.0 * Rules.Stop)
					&& FVector2D::DistSquared(Own.Points[Index], Next) < Rules.Stop * Rules.Stop
					&& FMath::Abs(FVector2D::DotProduct(Own.Directions[Index], Heading)) >= UE_DOUBLE_HALF_SQRT_2)
				{
					return EStreetEnd::Loose;
				}
			}
			OutPoints.Add(Next);
			Own.Points.Add(Next);
			Own.Directions.Add(Heading);
			Own.Arcs.Add(SignedArc);
			Point = Next;
			Direction = Heading;
			Arc = NextArc;
		}
		return EStreetEnd::Loose;
	}

	/** Douglas-Peucker: the points of a polyline that keep every one dropped within Tolerance of what is left. */
	TArray<FVector2D> Simplified(const TArray<FVector2D>& Points, const double Tolerance)
	{
		if (Points.Num() <= 2)
		{
			return Points;
		}
		TArray<bool> Keep;
		Keep.Init(false, Points.Num());
		Keep[0] = true;
		Keep.Last() = true;
		TArray<TPair<int32, int32>> Spans = { TPair<int32, int32>(0, Points.Num() - 1) };
		while (!Spans.IsEmpty())
		{
			const TPair<int32, int32> Span = Spans.Pop();
			int32 Farthest = INDEX_NONE;
			double Worst = Tolerance;
			for (int32 Index = Span.Key + 1; Index < Span.Value; ++Index)
			{
				double T = 0;
				const double Distance = DreamCityGeometry::DistanceToSegment(Points[Index], Points[Span.Key], Points[Span.Value], T);
				if (Distance > Worst)
				{
					Worst = Distance;
					Farthest = Index;
				}
			}
			if (Farthest != INDEX_NONE)
			{
				Keep[Farthest] = true;
				Spans.Emplace(Span.Key, Farthest);
				Spans.Emplace(Farthest, Span.Value);
			}
		}
		TArray<FVector2D> Out;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Keep[Index])
			{
				Out.Add(Points[Index]);
			}
		}
		return Out;
	}

	struct FTensorStreet
	{
		int32 Family = 0;
		int32 Across = 0;
		int32 Ordinal = 0;
		TArray<FVector2D> Points;
		TArray<double> Arcs;
		bool bLooseStart = false;
		bool bLooseEnd = false;

		/** What is kept of it, as distances along it. */
		double From = 0;
		double To = 0;
		bool bKept = true;

		FVector2D At(const double Distance) const
		{
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				if (Distance <= Arcs[Index + 1])
				{
					const double Span = Arcs[Index + 1] - Arcs[Index];
					return Span > 0 ? FMath::Lerp(Points[Index], Points[Index + 1], FMath::Clamp((Distance - Arcs[Index]) / Span, 0.0, 1.0)) : Points[Index];
				}
			}
			return Points.Last();
		}
	};

	struct FTensorCrossing
	{
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;
		double AlongA = 0;
		double AlongB = 0;
	};
}

FDreamCityFillResult FillTensor(const FDreamCityFillFrame& Frame, const FDreamCityTensorSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const TArray<FVector2D>& Outline = Frame.Polygon;
	const double Spacing = Settings.Spacing;
	const FVector2D U = Frame.Axis.GetSafeNormal();
	const FVector2D V(-U.Y, U.X);

	FTraceRules Rules;
	Rules.Outline = &Outline;
	Rules.Step = FMath::Clamp(Spacing / 8.0, 50.0, 1000.0);
	// A street stops when it comes this near another running its way; a seed this near one starts none that way.
	Rules.Stop = 0.45 * Spacing;
	const double Separation = 0.65 * Spacing;
	double Perimeter = 0;
	for (int32 Index = 0; Index < Outline.Num(); ++Index)
	{
		Perimeter += FVector2D::Distance(Outline[Index], Outline[(Index + 1) % Outline.Num()]);
	}
	Rules.MaxSteps = FMath::Min(FMath::CeilToInt32(2.0 * Perimeter / Rules.Step) + 16, 20000);

	// The field: the lines named, or the block's own roads.
	TArray<TArray<FVector2D>> Lines = Settings.Field;
	if (Lines.IsEmpty())
	{
		TArray<FVector2D>& Ring = Lines.Add_GetRef(Outline);
		Ring.Add(Outline[0]);
	}
	const FCrossField Field(Lines, FMath::Square(0.05 * Spacing));
	Rules.Field = &Field;

	// The block's edge runs its own way: a street coming alongside it stops, as at another street.
	FRunningPoints Running(Rules.Stop);
	Rules.Others = &Running;
	for (int32 Index = 0; Index < Outline.Num(); ++Index)
	{
		const FVector2D& A = Outline[Index];
		const FVector2D& B = Outline[(Index + 1) % Outline.Num()];
		const double Length = FVector2D::Distance(A, B);
		const int32 Samples = FMath::Max(1, FMath::CeilToInt32(Length / (Rules.Step * 0.5)));
		for (int32 Sample = 0; Sample < Samples; ++Sample)
		{
			Running.Add(FMath::Lerp(A, B, static_cast<double>(Sample) / Samples), (B - A).GetSafeNormal());
		}
	}

	// Seeds on the lattice, in order of their place along the axis, then across it.
	double MinU = TNumericLimits<double>::Max();
	double MaxU = TNumericLimits<double>::Lowest();
	double MinV = MinU;
	double MaxV = MaxU;
	for (const FVector2D& Point : Outline)
	{
		const FVector2D Local = Point - Frame.Anchor;
		MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
		MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
		MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
		MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
	}
	TArray<FTensorStreet> Streets;
	TMap<FIntPoint, int32> Started;
	for (int32 I = FMath::FloorToInt32(MinU / Spacing); I <= FMath::CeilToInt32(MaxU / Spacing); ++I)
	{
		for (int32 J = FMath::FloorToInt32(MinV / Spacing); J <= FMath::CeilToInt32(MaxV / Spacing); ++J)
		{
			const FVector2D Seed = Frame.Anchor + U * (I * Spacing) + V * (J * Spacing);
			if (!DreamCityGeometry::PointInRing(Seed, Outline) || DistanceToOutline(Outline, Seed) < Settings.MinGap * Spacing)
			{
				continue;
			}
			for (int32 Family = 0; Family < 2; ++Family)
			{
				const FVector2D Direction = Field.Toward(Seed, Family == 0 ? U : V);
				if (Running.Near(Seed, Direction, Separation))
				{
					continue;
				}
				FTracedPoints Own;
				Own.Points.Add(Seed);
				Own.Directions.Add(Direction);
				Own.Arcs.Add(0.0);
				TArray<FVector2D> Ahead;
				TArray<FVector2D> Behind;
				const EStreetEnd AheadEnd = TraceHalf(Rules, Seed, Direction, true, Own, Ahead);
				const EStreetEnd BehindEnd = AheadEnd == EStreetEnd::Closed ? EStreetEnd::Closed : TraceHalf(Rules, Seed, -Direction, false, Own, Behind);

				FTensorStreet& Street = Streets.AddDefaulted_GetRef();
				Street.Family = Family;
				Street.Across = Family == 0 ? J : I;
				Street.Ordinal = Started.FindOrAdd(FIntPoint(Family, Street.Across))++;
				Street.bLooseStart = BehindEnd == EStreetEnd::Loose;
				Street.bLooseEnd = AheadEnd == EStreetEnd::Loose;
				TArray<FVector2D> Traced;
				for (int32 Index = Behind.Num() - 1; Index >= 0; --Index)
				{
					Traced.Add(Behind[Index]);
				}
				Traced.Add(Seed);
				Traced.Append(Ahead);
				Street.Points = Simplified(Traced, 10.0);
				for (int32 Index = 0; Index < Own.Points.Num(); ++Index)
				{
					Running.Add(Own.Points[Index], Own.Directions[Index]);
				}
			}
		}
	}
	for (FTensorStreet& Street : Streets)
	{
		Street.Arcs.Add(0.0);
		for (int32 Index = 1; Index < Street.Points.Num(); ++Index)
		{
			Street.Arcs.Add(Street.Arcs.Last() + FVector2D::Distance(Street.Points[Index - 1], Street.Points[Index]));
		}
		Street.To = Street.Arcs.Last();
	}

	// Where streets cross.
	TArray<FBox2D> Bounds;
	for (const FTensorStreet& Street : Streets)
	{
		Bounds.Add(FBox2D(Street.Points));
	}
	TArray<FTensorCrossing> Crossings;
	for (int32 A = 0; A < Streets.Num(); ++A)
	{
		for (int32 B = A + 1; B < Streets.Num(); ++B)
		{
			if (!Bounds[A].Intersect(Bounds[B]))
			{
				continue;
			}
			const FTensorStreet& First = Streets[A];
			const FTensorStreet& Second = Streets[B];
			for (int32 SegmentA = 0; SegmentA + 1 < First.Points.Num(); ++SegmentA)
			{
				for (int32 SegmentB = 0; SegmentB + 1 < Second.Points.Num(); ++SegmentB)
				{
					double T = 0;
					double S = 0;
					if (SegmentCross(First.Points[SegmentA], First.Points[SegmentA + 1], Second.Points[SegmentB], Second.Points[SegmentB + 1], T, S))
					{
						Crossings.Add({ A, B, FMath::Lerp(First.Arcs[SegmentA], First.Arcs[SegmentA + 1], T), FMath::Lerp(Second.Arcs[SegmentB], Second.Arcs[SegmentB + 1], S) });
					}
				}
			}
		}
	}

	// A loose end is cut back to the last street it crosses, and a street too short is left out, until nothing more
	// changes: leaving one out may leave another's end loose.
	constexpr double Slack = 1e-6;
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (int32 Index = 0; Index < Streets.Num(); ++Index)
		{
			FTensorStreet& Street = Streets[Index];
			if (!Street.bKept)
			{
				continue;
			}
			double First = TNumericLimits<double>::Max();
			double Last = TNumericLimits<double>::Lowest();
			for (const FTensorCrossing& Crossing : Crossings)
			{
				if (Crossing.A != Index && Crossing.B != Index)
				{
					continue;
				}
				const bool bMineA = Crossing.A == Index;
				const FTensorStreet& Other = Streets[bMineA ? Crossing.B : Crossing.A];
				const double Theirs = bMineA ? Crossing.AlongB : Crossing.AlongA;
				if (Other.bKept && Theirs >= Other.From - Slack && Theirs <= Other.To + Slack)
				{
					const double Mine = bMineA ? Crossing.AlongA : Crossing.AlongB;
					First = FMath::Min(First, Mine);
					Last = FMath::Max(Last, Mine);
				}
			}
			const bool bCrossed = First <= Last;
			const double From = Street.bLooseStart ? First : 0.0;
			const double To = Street.bLooseEnd ? Last : Street.Arcs.Last();
			if (((Street.bLooseStart || Street.bLooseEnd) && !bCrossed) || To - From < Settings.MinRoad * Spacing)
			{
				Street.bKept = false;
				bChanged = true;
			}
			else if (From != Street.From || To != Street.To)
			{
				Street.From = From;
				Street.To = To;
				bChanged = true;
			}
		}
	}

	for (const FTensorStreet& Street : Streets)
	{
		if (!Street.bKept)
		{
			continue;
		}
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("tensor")).Id(Frame.Face).Int(Street.Family).Int(Street.Across).Int(Street.Ordinal);
		Road.ParentEdge = Builder.Build();
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points.Add(Street.From > 0 ? Street.At(Street.From) : Street.Points[0]);
		for (int32 Index = 1; Index + 1 < Street.Points.Num(); ++Index)
		{
			if (Street.Arcs[Index] > Street.From && Street.Arcs[Index] < Street.To)
			{
				Road.Points.Add(Street.Points[Index]);
			}
		}
		Road.Points.Add(Street.To < Street.Arcs.Last() ? Street.At(Street.To) : Street.Points.Last());
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** A polygon's smallest bounding rectangle among those with a side along one of its edges: its longer side's
	 *  direction, and the polygon's extent along it and across it. The first edge wins a tie. */
	struct FFieldBox
	{
		FVector2D Long = FVector2D(1, 0);
		FVector2D Short = FVector2D(0, 1);
		double MinLong = 0;
		double MaxLong = 0;
		double MinShort = 0;
		double MaxShort = 0;
	};

	/** The box round a polygon along Long and across it, its longer side first. */
	FFieldBox AlignedBox(const TArray<FVector2D>& Polygon, const FVector2D& Along)
	{
		FFieldBox Box;
		Box.Long = Along.GetSafeNormal();
		Box.Short = FVector2D(-Box.Long.Y, Box.Long.X);
		Box.MinLong = Box.MinShort = TNumericLimits<double>::Max();
		Box.MaxLong = Box.MaxShort = TNumericLimits<double>::Lowest();
		for (const FVector2D& Point : Polygon)
		{
			const double L = FVector2D::DotProduct(Point, Box.Long);
			const double S = FVector2D::DotProduct(Point, Box.Short);
			Box.MinLong = FMath::Min(Box.MinLong, L);
			Box.MaxLong = FMath::Max(Box.MaxLong, L);
			Box.MinShort = FMath::Min(Box.MinShort, S);
			Box.MaxShort = FMath::Max(Box.MaxShort, S);
		}
		if (Box.MaxShort - Box.MinShort > Box.MaxLong - Box.MinLong)
		{
			Swap(Box.Long, Box.Short);
			Box.Short = -Box.Short;
			Swap(Box.MinLong, Box.MinShort);
			Swap(Box.MaxLong, Box.MaxShort);
			const double MinShort = -Box.MaxShort;
			Box.MaxShort = -Box.MinShort;
			Box.MinShort = MinShort;
		}
		return Box;
	}

	FFieldBox SmallestBox(const TArray<FVector2D>& Polygon)
	{
		FFieldBox Best;
		double BestArea = TNumericLimits<double>::Max();
		for (int32 Edge = 0; Edge < Polygon.Num(); ++Edge)
		{
			const FVector2D Along = (Polygon[(Edge + 1) % Polygon.Num()] - Polygon[Edge]).GetSafeNormal();
			if (Along.IsNearlyZero())
			{
				continue;
			}
			const FVector2D Across(-Along.Y, Along.X);
			FFieldBox Box;
			Box.MinLong = Box.MinShort = TNumericLimits<double>::Max();
			Box.MaxLong = Box.MaxShort = TNumericLimits<double>::Lowest();
			for (const FVector2D& Point : Polygon)
			{
				const double A = FVector2D::DotProduct(Point, Along);
				const double B = FVector2D::DotProduct(Point, Across);
				Box.MinLong = FMath::Min(Box.MinLong, A);
				Box.MaxLong = FMath::Max(Box.MaxLong, A);
				Box.MinShort = FMath::Min(Box.MinShort, B);
				Box.MaxShort = FMath::Max(Box.MaxShort, B);
			}
			const double Area = (Box.MaxLong - Box.MinLong) * (Box.MaxShort - Box.MinShort);
			if (Area < BestArea - UE_KINDA_SMALL_NUMBER)
			{
				BestArea = Area;
				Box.Long = Along;
				Box.Short = Across;
				if (Box.MaxShort - Box.MinShort > Box.MaxLong - Box.MinLong)
				{
					Swap(Box.Long, Box.Short);
					Swap(Box.MinLong, Box.MinShort);
					Swap(Box.MaxLong, Box.MaxShort);
				}
				Best = Box;
			}
		}
		return Best;
	}

	/** The parts of a polygon on one side of the line where Point . Normal is Value: below it, or above it. */
	TArray<TArray<FVector2D>> SideOf(const TArray<FVector2D>& Polygon, const FVector2D& Normal, const double Value, const bool bAbove)
	{
		// The half-plane as a rectangle well round the polygon, so the boolean's grid stays as fine as the polygon's.
		const FVector2D Along(-Normal.Y, Normal.X);
		const FBox2D Bounds(Polygon);
		const double Reach = Bounds.GetSize().Size() + 100.0;
		const FVector2D Centre = Bounds.GetCenter();
		const FVector2D Base = Centre - Normal * (FVector2D::DotProduct(Centre, Normal) - Value);
		const FVector2D Far = Normal * (bAbove ? Reach : -Reach);
		const TArray<FVector2D> Half = { Base - Along * Reach, Base + Along * Reach, Base + Far + Along * Reach, Base + Far - Along * Reach };
		TArray<TArray<FVector2D>> Parts;
		for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Polygon) }, { DreamCityGeometry::RingPolygon(Half) }))
		{
			TArray<FVector2D> Ring = Piece.GetOuter().GetVertices();
			if (Ring.Num() >= 3 && FMath::Abs(SignedArea(Ring)) > 1.0)
			{
				if (SignedArea(Ring) < 0)
				{
					Algo::Reverse(Ring);
				}
				Parts.Add(MoveTemp(Ring));
			}
		}
		return Parts;
	}
}

FDreamCityFillResult FillFields(const FDreamCityFillFrame& Frame, const FDreamCityFieldSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.SizeMin <= 0 || Settings.SizeMax < Settings.SizeMin)
	{
		return Result;
	}
	// Twenty cuts deep is a field a million times smaller than the block: a guard, never reached at sensible sizes.
	constexpr int32 MaxDepth = 20;
	struct FPiece
	{
		TArray<FVector2D> Polygon;
		FString Path;
		int32 Depth = 0;
	};
	TArray<FVector2D> Whole = Frame.Polygon;
	if (SignedArea(Whole) < 0)
	{
		Algo::Reverse(Whole);
	}
	TArray<FPiece> Pending = { { MoveTemp(Whole), FString(), 0 } };
	while (!Pending.IsEmpty())
	{
		FPiece Piece = Pending.Pop(EAllowShrinking::No);
		const FDreamCityId PieceId = FDreamCityIdBuilder(EDreamCityIdKind::Edge, Frame.District).Text(TEXT("fields")).Id(Frame.Face).Text(Piece.Path).Build();
		FDreamCityRandom Random(FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(PieceId).Text(TEXT("fields")).Build().Value);
		const double Size = FMath::Lerp(Settings.SizeMin, Settings.SizeMax, Random.Fraction());
		const double Cut = 0.35 + 0.3 * Random.Fraction();
		const FFieldBox Box = Settings.bOriented ? AlignedBox(Piece.Polygon, Frame.Axis.GetSafeNormal().GetRotated(FMath::RadiansToDegrees(Settings.Orient)))
			: SmallestBox(Piece.Polygon);
		const double Length = Box.MaxLong - Box.MinLong;
		if (Length <= Size || Piece.Depth >= MaxDepth)
		{
			continue;
		}

		// The cut across the longer side, and a track along each run of it inside the piece.
		const double Value = Box.MinLong + Cut * Length;
		const FVector2D Origin = Box.Long * Value;
		const TArray<TPair<double, double>> Spans = InsideSpans(Piece.Polygon, Origin, Box.Short);
		for (int32 Span = 0; Span < Spans.Num(); ++Span)
		{
			const FVector2D Start = Origin + Box.Short * Spans[Span].Key;
			const FVector2D End = Origin + Box.Short * Spans[Span].Value;
			if (FVector2D::Distance(Start, End) < Settings.MinRoad * Settings.SizeMin)
			{
				continue;
			}
			FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
			FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
			Builder.Text(TEXT("fields")).Id(Frame.Face).Text(Piece.Path).Int(Span);
			Road.ParentEdge = Builder.Build();
			Road.Recipe = Builder.Recipe();
			Road.Class = Settings.Class;
			Road.Points = { Start, End };
		}

		// The two sides, each part named after its side and, where there are several, counted along the cut.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			TArray<TArray<FVector2D>> Parts = SideOf(Piece.Polygon, Box.Long, Value, Side == 1);
			const auto Along = [&Box](const TArray<FVector2D>& Part)
			{
				FVector2D Sum = FVector2D::ZeroVector;
				for (const FVector2D& Point : Part)
				{
					Sum += Point / Part.Num();
				}
				return FVector2D::DotProduct(Sum, Box.Short);
			};
			Parts.Sort([&Along](const TArray<FVector2D>& A, const TArray<FVector2D>& B) { return Along(A) < Along(B); });
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				const FString Path = Piece.Path + (Side == 0 ? TEXT("/0") : TEXT("/1")) + (Part > 0 ? FString::Printf(TEXT(".%d"), Part) : FString());
				Pending.Add({ MoveTemp(Parts[Part]), Path, Piece.Depth + 1 });
			}
		}
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCity
{
	FDreamCityFillFrame FillFrameOf(const FDreamCityNetwork& Network, const FDreamCityBlock& Block, const FDreamCityId& District, const uint64 DistrictSeed,
		const bool bRecordRecipes)
	{
		FDreamCityFillFrame Frame;
		Frame.District = District;
		Frame.Face = Block.Id;
		Frame.Seed = SeedFor(DistrictSeed, Block.Id);
		Frame.bRecordRecipes = bRecordRecipes;
		if (!Block.Shape.IsEmpty())
		{
			Frame.Polygon = Block.Shape[0].Outer.Points;
		}

		// The anchor: the boundary's node with the smallest identity.
		int32 Anchor = INDEX_NONE;
		for (const FDreamCityBlockSide& Side : Block.Sides)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
			for (const int32 Node : { Edge.StartNode, Edge.EndNode })
			{
				if (Anchor == INDEX_NONE || Network.Nodes[Node].Id < Network.Nodes[Anchor].Id)
				{
					Anchor = Node;
				}
			}
		}
		if (Anchor == INDEX_NONE)
		{
			return Frame;
		}
		Frame.Anchor = FVector2D(Network.Nodes[Anchor].Position);

		// The axis: along the boundary road with the smallest parent edge leaving the anchor.
		const FDreamCitySubEdge* Best = nullptr;
		for (const FDreamCityBlockSide& Side : Block.Sides)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
			if ((Edge.StartNode == Anchor || Edge.EndNode == Anchor) && (!Best || Edge.Parent < Best->Parent || (Edge.Parent == Best->Parent && Edge.Id < Best->Id)))
			{
				Best = &Edge;
			}
		}
		if (Best && Best->Points.Num() >= 2)
		{
			const bool bFromStart = Best->StartNode == Anchor;
			const FVector2D From(bFromStart ? Best->Points[0] : Best->Points.Last());
			const FVector2D To(bFromStart ? Best->Points[1] : Best->Points.Last(1));
			Frame.Axis = (To - From).GetSafeNormal();
		}
		return Frame;
	}
}

void DreamCity::JoinFillEnds(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result, const double Reach)
{
	using namespace DreamCityFillsPrivate;

	// An end this near a road is on it.
	constexpr double Touch = 1.0;
	for (int32 Road = 0; Road < Result.Roads.Num(); ++Road)
	{
		for (const bool bLast : { false, true })
		{
			TArray<FVector2D>& Points = Result.Roads[Road].Points;
			if (Points.Num() < 2)
			{
				continue;
			}
			const int32 EndIndex = bLast ? Points.Num() - 1 : 0;
			const FVector2D End = Points[EndIndex];
			const FVector2D Before = Points[bLast ? EndIndex - 1 : 1];

			// The nearest place it could be joined to, unless it is joined already.
			double Nearest = TNumericLimits<double>::Max();
			FVector2D Target = End;
			bool bJoined = false;
			const auto Consider = [&End, &Nearest, &Target, &bJoined](const FVector2D& A, const FVector2D& B)
			{
				const FVector2D Point = NearestOnSegment(A, B, End);
				const double Distance = FVector2D::Distance(End, Point);
				bJoined |= Distance <= Touch;
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Target = Point;
				}
			};
			for (int32 Index = 0; Index < Frame.Polygon.Num(); ++Index)
			{
				Consider(Frame.Polygon[Index], Frame.Polygon[(Index + 1) % Frame.Polygon.Num()]);
			}
			for (int32 Other = 0; Other < Result.Roads.Num(); ++Other)
			{
				const TArray<FVector2D>& OtherPoints = Result.Roads[Other].Points;
				for (int32 Index = 1; Other != Road && Index < OtherPoints.Num(); ++Index)
				{
					Consider(OtherPoints[Index - 1], OtherPoints[Index]);
				}
			}
			if (bJoined || Nearest > Reach || (Points.Num() == 2 && FVector2D::Distance(Before, Target) < Touch))
			{
				continue;
			}

			// What is added is not across another road.
			bool bCrosses = false;
			for (int32 Other = 0; Other < Result.Roads.Num() && !bCrosses; ++Other)
			{
				const TArray<FVector2D>& OtherPoints = Result.Roads[Other].Points;
				for (int32 Index = 1; Other != Road && Index < OtherPoints.Num() && !bCrosses; ++Index)
				{
					double T = 0;
					double U = 0;
					bCrosses = SegmentCross(End, Target, OtherPoints[Index - 1], OtherPoints[Index], T, U);
				}
			}
			if (!bCrosses)
			{
				Points[EndIndex] = Target;
			}
		}
	}
}
