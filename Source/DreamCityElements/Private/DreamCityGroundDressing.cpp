// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGroundDressing.h"

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityParks.h"
#include "DreamCityTerrain.h"

namespace DreamCityGroundDressingPrivate
{
	/** A ring's middle: the mean of its points. */
	FVector2D RingMiddle(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Ring.IsEmpty() ? Sum : Sum / Ring.Num();
	}

	/** How far a polygon's pole is found to, cm, and how many cells it looks at at the most. */
	constexpr double PolePrecision = 1.0;
	constexpr int32 PoleCells = 4096;

	/** Where open ground is cut at its block's street lines the booleans leave, where two boundaries all but meet, points a hair
	 *  apart and points straight on between their neighbours; a grammar takes no edge shorter than a hundredth of a millimetre
	 *  (DCG5001). A point nearer the one before it than ShortestEdge, cm, or nearer the line between its neighbours than
	 *  OnTheLine, goes. */
	constexpr double ShortestEdge = 1.0e-2;
	constexpr double OnTheLine = 1.0e-2;

	/** A ring so cut without those points, starting on the side it started on: where its first point goes, at the last point
	 *  kept before it, so its first edge runs the way it did and what a grammar lays by it does not turn. */
	TArray<FVector2D> Tidied(const TArray<FVector2D>& Ring)
	{
		TArray<FVector2D> Kept = DreamCityGeometry::SimplifyRing(Ring, ShortestEdge, OnTheLine);
		// SimplifyRing keeps the points in their order: the first kept is the first point if it stays.
		if (Kept.Num() >= 3 && !Ring.IsEmpty() && Kept[0] != Ring[0])
		{
			Kept.Insert(Kept.Pop(EAllowShrinking::No), 0);
		}
		return Kept;
	}

	/** A piece of open ground so cut, without those points, outside and in its holes. */
	FDreamCityArea Tidied(FDreamCityArea Area)
	{
		Area.Outer.Points = Tidied(Area.Outer.Points);
		for (FDreamCityRing& Hole : Area.Holes)
		{
			Hole.Points = Tidied(Hole.Points);
		}
		return Area;
	}

	/** How far Point lies inside a ring, cm, seen from above: below nought outside it (even-odd). */
	double InsideBy(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
			const FVector2D Ab = B - A;
			const double Length = Ab.SizeSquared();
			const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Length, 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::DistSquared(Point, A + Ab * T));
		}
		return (bInside ? 1.0 : -1.0) * FMath::Sqrt(Nearest);
	}

	/**
	 * A point surely inside a polygon, seen from above: the point of it farthest from its edges, its pole of inaccessibility,
	 * to a centimetre (polylabel): square cells over its box, the one that may hold a farther point split first, until none can
	 * by more than the precision. It lies in an arm of a U, in the long leg of an L, never in the gap of a ring. A polygon with
	 * no area seen from above -- a wall's face -- is the mean of its points.
	 */
	FVector2D InsidePoint(const TArray<FVector>& Points)
	{
		TArray<FVector2D> Ring;
		FVector2D Sum = FVector2D::ZeroVector;
		FBox2D Box(ForceInit);
		for (const FVector& Point : Points)
		{
			Ring.Add(FVector2D(Point));
			Sum += FVector2D(Point);
			Box += FVector2D(Point);
		}
		const FVector2D Mean = Ring.IsEmpty() ? Sum : Sum / Ring.Num();
		const FVector2D Size = Box.bIsValid ? Box.GetSize() : FVector2D::ZeroVector;
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		const double CellSize = FMath::Min(Size.X, Size.Y);
		if (Ring.Num() < 3 || CellSize <= PolePrecision || FMath::Abs(Twice) * 0.5 < PolePrecision * PolePrecision)
		{
			return Mean;
		}
		struct FCell
		{
			FVector2D Centre;
			double Half = 0.0;
			double Inside = 0.0;
			/** The farthest inside any point of the cell can be. */
			double Most = 0.0;
			int32 Order = 0;
		};
		int32 Made = 0;
		const auto MakeCell = [&Ring, &Made](const FVector2D& Centre, const double Half)
		{
			FCell Cell;
			Cell.Centre = Centre;
			Cell.Half = Half;
			Cell.Inside = InsideBy(Ring, Centre);
			Cell.Most = Cell.Inside + Half * UE_SQRT_2;
			Cell.Order = Made++;
			return Cell;
		};
		// The heap's top is the cell that may hold the farthest point; of two alike, the one made first.
		const auto Before = [](const FCell& A, const FCell& B)
		{
			return A.Most != B.Most ? A.Most > B.Most : A.Order < B.Order;
		};
		TArray<FCell> Heap;
		const double Half = CellSize * 0.5;
		for (double X = Box.Min.X; X < Box.Max.X; X += CellSize)
		{
			for (double Y = Box.Min.Y; Y < Box.Max.Y; Y += CellSize)
			{
				Heap.HeapPush(MakeCell(FVector2D(X + Half, Y + Half), Half), Before);
			}
		}
		// Start from the better of the box's middle and the mean of the points.
		FCell Best = MakeCell(Box.GetCenter(), 0.0);
		const FCell AtMean = MakeCell(Mean, 0.0);
		Best = AtMean.Inside > Best.Inside ? AtMean : Best;
		while (!Heap.IsEmpty() && Made < PoleCells)
		{
			FCell Cell;
			Heap.HeapPop(Cell, Before, EAllowShrinking::No);
			if (Cell.Inside > Best.Inside)
			{
				Best = Cell;
			}
			if (Cell.Most - Best.Inside <= PolePrecision)
			{
				continue;
			}
			const double Quarter = Cell.Half * 0.5;
			for (const FVector2D& Step : { FVector2D(-1.0, -1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, 1.0) })
			{
				Heap.HeapPush(MakeCell(Cell.Centre + Step * Quarter, Quarter), Before);
			}
		}
		return Best.Inside > 0.0 ? Best.Centre : Mean;
	}

	/** A ring's area, cm2: above nought where it winds counter-clockwise. */
	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}
}

namespace DreamCity
{
	FDreamCityDressedStreet DressGround(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Fitted, const FDreamCityLot& Lot, FDreamCityDressingGround Ground,
		const int32 Block, const bool bFollow, const EDreamCityDressingSource Source, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityGroundDressingPrivate;
		FDreamCityDressedStreet Dressed;
		Dressed.Source = Source;
		Dressed.Lot = Lot.Id;
		Dressed.Profile = Grammar.Name;
		// The city's fields as the ground has them, where they are to be had: a lot's fields read as a building's lot's are.
		if (Options.Fields)
		{
			FDreamCityLot Read = Lot;
			Read.Fields.Reset();
			for (const FName& Field : Grammar::FieldsRead(Grammar))
			{
				double Value = 0.0;
				if (Options.Fields->SampleLot(Field, Lot, Value))
				{
					Read.Fields.Add(Field, Value);
				}
			}
			Dressed.Output = Grammar::Expand(Read, Grammar, Kit, Options);
		}
		else
		{
			Dressed.Output = Grammar::Expand(Lot, Grammar, Kit, Options);
		}
		FDreamCityGrammarOutput& Output = Dressed.Output;

		// How far a thing at a point of it stands below the ground there, where it follows the ground.
		const auto Settle = [&Layout, &Fitted, &Lot, Block, bFollow](const FVector& At)
		{
			return bFollow ? OpenGroundHeight(Layout, Fitted, Block, FVector2D(At)) - Lot.BaseZ : 0.0;
		};
		const auto OnIt = [&Ground](const FVector& At)
		{
			return Ground.Holds(FVector2D(At));
		};

		// A polygon by a point surely inside it, so that one that bends round what is not ground -- a yard round a way's
		// landing -- is not taken for lying on it.
		TArray<FDreamCityGrammarPolygon> Polygons;
		for (FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			const FVector Middle(InsidePoint(Polygon.Points), 0.0);
			if (!OnIt(Middle))
			{
				continue;
			}
			const double Lift = Settle(Middle);
			for (FVector& Point : Polygon.Points)
			{
				Point.Z += Lift;
			}
			Polygons.Add(MoveTemp(Polygon));
		}
		Output.Polygons = MoveTemp(Polygons);

		TSet<FDreamCityId> Left;
		TArray<FDreamCityGrammarPoint> Points;
		for (FDreamCityGrammarPoint& Point : Output.Points)
		{
			FVector At = Point.Transform.GetLocation();
			if (!OnIt(At))
			{
				Left.Add(Point.Instance);
				continue;
			}
			At.Z += Settle(At);
			Point.Transform.SetLocation(At);
			Points.Add(MoveTemp(Point));
		}
		Output.Points = MoveTemp(Points);
		for (FDreamCityGrammarWalk& Walk : Output.Walks)
		{
			for (TArray<FVector>* Side : { &Walk.From, &Walk.To })
			{
				for (FVector& Point : *Side)
				{
					Point.Z += Settle(Point);
				}
			}
		}

		// A piece by where its mesh stands: its origin, or the middle of the box a slot with no mesh is drawn as.
		TArray<FDreamCityGrammarInstance> Instances;
		for (FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			const int32 SlotIndex = Instance.Asset.IsEmpty() && !Instance.Slot.IsNone() ? Kit.FindSlot(Instance.Slot) : INDEX_NONE;
			const FDreamCityKitSlot* Box = Kit.Slots.IsValidIndex(SlotIndex) && Kit.Slots[SlotIndex].Mesh.IsEmpty() ? &Kit.Slots[SlotIndex] : nullptr;
			const FVector Stands = Box ? Instance.Transform.TransformPosition(Box->Size.ComponentMax(FVector(1.0)) * 0.5 - Box->Pivot) : Instance.Transform.GetLocation();
			if (!OnIt(Stands))
			{
				Left.Add(Instance.Instance);
				continue;
			}
			Instance.Transform.AddToTranslation(FVector(0.0, 0.0, Settle(Stands)));
			Instances.Add(MoveTemp(Instance));
		}
		Output.Instances = MoveTemp(Instances);
		if (!Left.IsEmpty())
		{
			Output.Settles.RemoveAll([&Left](const FDreamCityGrammarSettle& Each) { return Left.Contains(Each.Of); });
		}
		Dressed.Ground = MoveTemp(Ground);
		return Dressed;
	}

	TArray<FDreamCityDressedStreet> DressOpenGround(const FDreamCityLayout& Layout, const FDreamCityDefinition& City, TFunctionRef<const FDreamCityGrammarIR*(FName Grammar)> GrammarOf,
		TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options, int32* OutCount)
	{
		using namespace DreamCityGroundDressingPrivate;
		static const FDreamCityKit NoKit;
		TArray<FDreamCityDressedStreet> Out;
		if (OutCount)
		{
			*OutCount = 0;
		}
		if (City.PlazaGrammar.IsNone() && City.ParkGrammar.IsNone())
		{
			return Out;
		}
		const FDreamCityFittedGround Fitted(Layout);
		const FDreamCityParkTerraces Terraced = Parks::Terraces(Layout, Fitted);

		struct FOpen
		{
			FDreamCityId Id;
			int32 Block = INDEX_NONE;
			TArray<FVector2D> Ring;
			TArray<TArray<FVector2D>> Holes;
			double Z = 0;
			bool bLevel = true;
			FName Grammar;
			FName Use;
			EDreamCityDressingSource Source = EDreamCityDressingSource::Plaza;
		};
		TArray<FOpen> Opens;

		// Open ground runs to the middles of the roads round its block, as the block does; what is dressed of it is what lies
		// inside the block's street lines (FDreamCityLayout::BlockLand), so nothing its grammar lays stands on a sidewalk, a
		// carriageway or a junction. Each piece of it so cut is a lot of its own, the largest first, keeping the ground's
		// identity, without the points the cut leaves a hair apart or straight on (Tidied); a sliver of less than a square
		// metre is none.
		TMap<FDreamCityId, const FDreamCityBlockLand*> LandOf;
		for (const FDreamCityBlockLand& Land : Layout.BlockLand)
		{
			LandOf.Add(Land.Block, &Land);
		}
		const auto Inside = [&LandOf](const FDreamCityId& Block, const DreamCityGeometry::FPolygon& Shape)
		{
			const FDreamCityBlockLand* const* Land = LandOf.Find(Block);
			if (!Land)
			{
				return TArray<FDreamCityArea>{ DreamCityGeometry::ToArea(Shape) };
			}
			TArray<DreamCityGeometry::FPolygon> Street;
			for (const FDreamCityArea& Area : (*Land)->Land)
			{
				Street.Add(DreamCityGeometry::ToPolygon(Area));
			}
			TArray<FDreamCityArea> Pieces;
			TArray<double> Areas;
			for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Intersection({ Shape }, Street))
			{
				FDreamCityArea Kept = Tidied(DreamCityGeometry::ToArea(Piece));
				const double Area = Kept.Outer.Points.Num() >= 3 ? DreamCityGeometry::PolygonArea(DreamCityGeometry::ToPolygon(Kept)) : 0.0;
				if (Area >= 10000.0)
				{
					Pieces.Add(MoveTemp(Kept));
					Areas.Add(Area);
				}
			}
			TArray<int32> Order;
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				Order.Add(Index);
			}
			const auto Least = [&Pieces](const int32 Index)
			{
				FVector2D Most = Pieces[Index].Outer.Points.IsEmpty() ? FVector2D::ZeroVector : Pieces[Index].Outer.Points[0];
				for (const FVector2D& Point : Pieces[Index].Outer.Points)
				{
					Most = Point.X < Most.X || (Point.X == Most.X && Point.Y < Most.Y) ? Point : Most;
				}
				return Most;
			};
			Order.Sort([&Areas, &Least](const int32 A, const int32 B)
			{
				if (Areas[A] != Areas[B])
				{
					return Areas[A] > Areas[B];
				}
				const FVector2D LeastA = Least(A);
				const FVector2D LeastB = Least(B);
				return LeastA.X != LeastB.X ? LeastA.X < LeastB.X : LeastA.Y < LeastB.Y;
			});
			TArray<FDreamCityArea> Sorted;
			for (const int32 Index : Order)
			{
				Sorted.Add(MoveTemp(Pieces[Index]));
			}
			return Sorted;
		};
		const auto PieceId = [](const FDreamCityId& Id, const int32 Piece)
		{
			return Piece == 0 ? Id : FDreamCityIdBuilder(EDreamCityIdKind::Lot).Id(Id).Text(TEXT("piece")).Int(Piece).Build();
		};
		const auto AddOpen = [&Layout, &Fitted, &Opens, &Inside, &PieceId](const FDreamCityId& Id, const FDreamCityId& Block, const FDreamCityArea& Area, const FName Grammar,
			const FName Use, const EDreamCityDressingSource Source)
		{
			// At the height of the ground at the middle of all of it, whichever piece.
			const int32 BlockIndex = Layout.FindBlock(Block);
			const double Z = OpenGroundHeight(Layout, Fitted, BlockIndex, RingMiddle(Area.Outer.Points));
			const TArray<FDreamCityArea> Pieces = Inside(Block, DreamCityGeometry::ToPolygon(Area));
			for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
			{
				FOpen& Open = Opens.AddDefaulted_GetRef();
				Open.Id = PieceId(Id, Piece);
				Open.Block = BlockIndex;
				Open.Ring = Pieces[Piece].Outer.Points;
				for (const FDreamCityRing& Hole : Pieces[Piece].Holes)
				{
					Open.Holes.Add(Hole.Points);
				}
				Open.Z = Z;
				Open.bLevel = !Fitted.IsSet();
				Open.Grammar = Grammar;
				Open.Use = Use;
				Open.Source = Source;
			}
		};
		for (int32 Index = 0; !City.PlazaGrammar.IsNone() && Index < Layout.Plazas.Num(); ++Index)
		{
			const FDreamCityOpenArea& Open = Layout.Plazas[Index];
			AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("plaza")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
				City.PlazaGrammar, TEXT("Plaza"), EDreamCityDressingSource::Plaza);
		}
		for (int32 Index = 0; !City.ParkGrammar.IsNone() && Index < Layout.Parks.Num(); ++Index)
		{
			const FDreamCityOpenArea& Open = Layout.Parks[Index];
			if (!Terraced.Terraced.Contains(Index))
			{
				AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("park")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
					City.ParkGrammar, TEXT("Park"), EDreamCityDressingSource::Park);
			}
		}
		for (const FDreamCityParkTerrace& Terrace : City.ParkGrammar.IsNone() ? TArray<FDreamCityParkTerrace>() : Terraced.Terraces)
		{
			const FDreamCityId& Block = Layout.Parks[Terrace.Park].Block;
			const TArray<FVector2D>& Outline = Terrace.Outline.Num() >= 3 ? Terrace.Outline : Terrace.Ring;
			if (Outline.Num() < 3)
			{
				continue;
			}
			const TArray<FDreamCityArea> Pieces = Inside(Block, DreamCityGeometry::RingPolygon(Outline));
			for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
			{
				FOpen& Open = Opens.AddDefaulted_GetRef();
				Open.Id = PieceId(Terrace.Id, Piece);
				Open.Block = Layout.FindBlock(Block);
				Open.Ring = Pieces[Piece].Outer.Points;
				for (const FDreamCityRing& Hole : Pieces[Piece].Holes)
				{
					Open.Holes.Add(Hole.Points);
				}
				Open.Z = Terrace.Z;
				Open.Grammar = City.ParkGrammar;
				Open.Use = TEXT("Park");
				Open.Source = EDreamCityDressingSource::Park;
			}
		}
		if (OutCount)
		{
			*OutCount = Opens.Num();
		}

		for (FOpen& Open : Opens)
		{
			const FDreamCityGrammarIR* Grammar = GrammarOf(Open.Grammar);
			if (!Grammar || Grammar->bProfile || Open.Ring.Num() < 3)
			{
				continue;
			}
			const FDreamCityKit* Kit = KitOf(Grammar->Kit);
			if (RingArea(Open.Ring) < 0.0)
			{
				Algo::Reverse(Open.Ring);
			}
			FDreamCityLot Lot;
			Lot.Id = Open.Id;
			Lot.Building = Open.Id;
			Lot.Face = Layout.Blocks.IsValidIndex(Open.Block) ? Layout.Blocks[Open.Block].Id : FDreamCityId();
			Lot.bInner = true;
			Lot.Seed = FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(Open.Id).Int(City.Seed).Build().Value;
			Lot.Polygon = Open.Ring;
			Lot.Edges.SetNum(Open.Ring.Num());
			Lot.BaseZ = Open.Z;
			Lot.Grammar = Open.Grammar;
			Lot.Use = Open.Use;
			Lot.Values.Add(LotValues::Area, FMath::Abs(RingArea(Open.Ring)));
			Lot.Values.Add(LotValues::Inner, 1.0);
			FDreamCityDressingGround Ground;
			Ground.Rings.Add(Open.Ring);
			Ground.Holes = MoveTemp(Open.Holes);
			Out.Add(DressGround(Layout, Fitted, Lot, MoveTemp(Ground), Open.Block, !Open.bLevel, Open.Source, *Grammar, Kit ? *Kit : NoKit, Options));
		}
		return Out;
	}
}
