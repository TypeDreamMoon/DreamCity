// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCeilings.h"

#include "DreamCityDecks.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCitySkybridges.h"
#include "DreamCityViaducts.h"

namespace DreamCityCeilingsPrivate
{
	/** How wide each square of the grid the ceilings are found by is, cm. */
	constexpr double Square = 2000.0;

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

}

FDreamCityCeiling FDreamCityCeiling::Level(TArray<FVector2D> Ring, const double Underside, const double Depth)
{
	FDreamCityCeiling Ceiling;
	Ceiling.Bounds = FBox2D(Ring);
	Ceiling.Ring = MoveTemp(Ring);
	Ceiling.Underside = Underside;
	Ceiling.Depth = Depth;
	return Ceiling;
}

FDreamCityCeiling FDreamCityCeiling::Stretch(const FVector& LeftA, const FVector& RightA, const FVector& RightB, const FVector& LeftB, const double Offset, const double Depth)
{
	FDreamCityCeiling Ceiling = Level({ FVector2D(LeftA), FVector2D(RightA), FVector2D(RightB), FVector2D(LeftB) }, (LeftA.Z + RightA.Z) * 0.5 + Offset, Depth);
	const FVector MiddleA = (LeftA + RightA) * 0.5;
	const FVector MiddleB = (LeftB + RightB) * 0.5;
	const FVector2D Along = FVector2D(MiddleB) - FVector2D(MiddleA);
	const double Length2 = Along.SizeSquared();
	Ceiling.Origin = FVector2D(MiddleA);
	Ceiling.Rise = Length2 > 1.0 ? Along * ((MiddleB.Z - MiddleA.Z) / Length2) : FVector2D::ZeroVector;
	return Ceiling;
}

FDreamCityCeilings::FDreamCityCeilings(TArray<FDreamCityCeiling> InCeilings)
	: Ceilings(MoveTemp(InCeilings))
{
	using namespace DreamCityCeilingsPrivate;
	Ceilings.RemoveAll([](const FDreamCityCeiling& Ceiling) { return Ceiling.Ring.Num() < 3 || !Ceiling.Bounds.bIsValid; });
	for (int32 Index = 0; Index < Ceilings.Num(); ++Index)
	{
		const FIntPoint From = SquareOf(Ceilings[Index].Bounds.Min);
		const FIntPoint To = SquareOf(Ceilings[Index].Bounds.Max);
		for (int32 X = From.X; X <= To.X; ++X)
		{
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				Squares.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

template <typename FunctionType>
bool FDreamCityCeilings::AnyNear(const FBox2D& Box, FunctionType&& Test) const
{
	using namespace DreamCityCeilingsPrivate;
	const FIntPoint From = SquareOf(Box.Min);
	const FIntPoint To = SquareOf(Box.Max);
	for (int32 X = From.X; X <= To.X; ++X)
	{
		for (int32 Y = From.Y; Y <= To.Y; ++Y)
		{
			const TArray<int32>* Here = Squares.Find(FIntPoint(X, Y));
			for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
			{
				const FDreamCityCeiling& Ceiling = Ceilings[(*Here)[Index]];
				if (Ceiling.Bounds.Intersect(Box) && Test(Ceiling))
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool FDreamCityCeilings::Reaches(const TConstArrayView<FVector2D> Footprint, const double Bottom, const double Top) const
{
	if (Footprint.IsEmpty() || Ceilings.IsEmpty())
	{
		return false;
	}
	FBox2D Box(ForceInit);
	for (const FVector2D& Point : Footprint)
	{
		Box += Point;
	}
	const FVector2D Middle = Box.GetCenter();
	return AnyNear(Box, [&](const FDreamCityCeiling& Ceiling)
	{
		const double Under = Ceiling.UndersideAt(Middle);
		return Bottom < Under && Top > Under - DreamCity::CeilingRoom && DreamCityGeometry::Overlaps(Ceiling.Ring, Footprint);
	});
}

bool FDreamCityCeilings::Holds(const FVector& Point) const
{
	const FVector2D At(Point);
	return !Ceilings.IsEmpty() && AnyNear(FBox2D(At, At), [&](const FDreamCityCeiling& Ceiling)
	{
		const double Under = Ceiling.UndersideAt(At);
		return Point.Z > Under - DreamCity::CeilingRoom && Point.Z < Under + Ceiling.Depth && DreamCityGeometry::PointInRing(At, Ceiling.Ring);
	});
}

namespace DreamCity
{
	FDreamCityCeilings Ceilings(const FDreamCityLayout& Layout)
	{
		TArray<FDreamCityCeiling> Out;
		AddCeilings(Layout, TConstArrayView<double>(), Out);
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Values.Contains(LotValues::Over) && Lot.Polygon.Num() >= 3)
			{
				Out.Add(FDreamCityCeiling::Level(Lot.Polygon, Lot.BaseZ, FMath::Max(Lot.Values.FindRef(LotValues::Height), 0.0)));
			}
		}
		for (const FDreamCitySkybridge& Bridge : Layout.Skybridges)
		{
			const FVector2D Way = FVector2D(Bridge.To - Bridge.From).GetSafeNormal();
			if (Way.IsNearlyZero())
			{
				continue;
			}
			const FVector2D Half = FVector2D(-Way.Y, Way.X) * (Bridge.Width * 0.5);
			const FVector2D From(Bridge.From);
			const FVector2D To(Bridge.To);
			Out.Add(FDreamCityCeiling::Level({ From - Half, To - Half, To + Half, From + Half }, Bridge.From.Z - SkybridgeSlab, SkybridgeSlab + SkybridgeHeadroom + SkybridgeRoof));
		}
		for (const FDreamCityDeck& Deck : Layout.Decks)
		{
			if (Deck.Outline.Num() >= 3)
			{
				Out.Add(FDreamCityCeiling::Level(Deck.Outline, Deck.Z - DeckSlab, DeckSlab));
			}
		}
		return FDreamCityCeilings(MoveTemp(Out));
	}
}
