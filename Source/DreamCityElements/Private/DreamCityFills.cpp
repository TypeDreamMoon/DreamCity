// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFills.h"

#include "DreamCityBlocks.h"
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
			const FDreamCityId LineId = FDreamCityIdBuilder(EDreamCityIdKind::Edge, Frame.District).Text(TEXT("grid")).Id(Frame.Face).Int(AxisIndex).Int(Line).Build();
			FDreamCityRandom Random(DreamCity::SeedFor(Frame.Seed, LineId));
			const double Offset = Line * Spacing + Settings.Jitter * 0.5 * Spacing * (2.0 * Random.Fraction() - 1.0);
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
