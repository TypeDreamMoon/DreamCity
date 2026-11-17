// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityScatter.h"

#include "DreamCityId.h"
#include "DreamCityRandom.h"

namespace DreamCityScatterPrivate
{
	using namespace DreamCity::Scatter;

	/** How many tries each point has to place another near it before it is done with. */
	constexpr int32 Tries = 30;

	/** The distance from A to B across the tile that wraps, squared. */
	double Wrapped(const FVector2D& A, const FVector2D& B)
	{
		double X = FMath::Abs(A.X - B.X);
		double Y = FMath::Abs(A.Y - B.Y);
		X = FMath::Min(X, 1.0 - X);
		Y = FMath::Min(Y, 1.0 - Y);
		return X * X + Y * Y;
	}

	/** A point back on the tile, wrapping. */
	FVector2D Wrap(const FVector2D& At)
	{
		return FVector2D(At.X - FMath::FloorToDouble(At.X), At.Y - FMath::FloorToDouble(At.Y));
	}

	/**
	 * The points placed, by the squares the tile is cut into, each no wider than Spacing over the square root of two, so it
	 * holds one point at most and a point's neighbours nearer than Spacing lie within two squares of its own.
	 */
	struct FGrid
	{
		int32 Side = 1;
		TArray<int32> Squares;

		explicit FGrid(const double Spacing)
			: Side(FMath::Max(1, FMath::CeilToInt32(UE_DOUBLE_SQRT_2 / Spacing)))
		{
			Squares.Init(INDEX_NONE, Side * Side);
		}

		int32 SquareOf(const FVector2D& At) const
		{
			const int32 X = FMath::Clamp(static_cast<int32>(At.X * Side), 0, Side - 1);
			const int32 Y = FMath::Clamp(static_cast<int32>(At.Y * Side), 0, Side - 1);
			return Y * Side + X;
		}

		/** The least squared distance from At to a point placed within two squares of it, Except aside. */
		double Nearest(const FVector2D& At, const TArray<FVector2D>& Placed, const int32 Except = INDEX_NONE) const
		{
			const int32 Square = SquareOf(At);
			const int32 X0 = Square % Side;
			const int32 Y0 = Square / Side;
			double Best = TNumericLimits<double>::Max();
			for (int32 DY = -2; DY <= 2; ++DY)
			{
				for (int32 DX = -2; DX <= 2; ++DX)
				{
					const int32 Index = Squares[((Y0 + DY + Side) % Side) * Side + (X0 + DX + Side) % Side];
					if (Index != INDEX_NONE && Index != Except)
					{
						Best = FMath::Min(Best, Wrapped(At, Placed[Index]));
					}
				}
			}
			return Best;
		}
	};

	/**
	 * Points on a unit tile that wraps, none nearer another than Spacing and the tile filled with them -- each point tried
	 * Tries times for another between Spacing and twice it away, from a list of points still trying -- then ranked as they
	 * spread: from the first, each next the point farthest from those ranked before it, so the first few of any count lie
	 * as well apart as that many can. Draws are integer streams and the arithmetic adds, multiplies and takes square roots:
	 * the same points on every machine.
	 */
	FPattern MakePattern()
	{
		// As far apart as fills the tile with some PatternPoints of them: a filled scatter holds about two-thirds of a
		// point per square of its spacing.
		const double Spacing = FMath::Sqrt(0.66 / PatternPoints);
		const double Spacing2 = Spacing * Spacing;
		FDreamCityRandom Random(0x5CA77E5EEDull);
		FGrid Grid(Spacing);
		TArray<FVector2D> Placed;
		TArray<int32> Trying;
		const auto Add = [&Placed, &Trying, &Grid](const FVector2D& At)
		{
			Grid.Squares[Grid.SquareOf(At)] = Placed.Num();
			Trying.Add(Placed.Num());
			Placed.Add(At);
		};
		Add(FVector2D(Random.Fraction(), Random.Fraction()));
		while (!Trying.IsEmpty())
		{
			const int32 Slot = FMath::Min(static_cast<int32>(Random.Fraction() * Trying.Num()), Trying.Num() - 1);
			const FVector2D From = Placed[Trying[Slot]];
			bool bPlaced = false;
			for (int32 Try = 0; Try < Tries && !bPlaced; ++Try)
			{
				// A place between Spacing and twice it away, drawn over the square round it until it lies in that ring.
				FVector2D Offset;
				double Distance2 = 0.0;
				do
				{
					Offset = FVector2D(Random.Fraction() * 4.0 - 2.0, Random.Fraction() * 4.0 - 2.0) * Spacing;
					Distance2 = Offset.SizeSquared();
				}
				while (Distance2 < Spacing2 || Distance2 > 4.0 * Spacing2);
				const FVector2D At = Wrap(From + Offset);
				if (Grid.Nearest(At, Placed) >= Spacing2)
				{
					Add(At);
					bPlaced = true;
				}
			}
			if (!bPlaced)
			{
				Trying.RemoveAtSwap(Slot, EAllowShrinking::No);
			}
		}

		// Ranked as they spread.
		TArray<double> Far;
		Far.Init(TNumericLimits<double>::Max(), Placed.Num());
		TArray<int32> Order;
		Order.Reserve(Placed.Num());
		TBitArray<> Ranked(false, Placed.Num());
		int32 Next = 0;
		while (Order.Num() < Placed.Num())
		{
			Order.Add(Next);
			Ranked[Next] = true;
			int32 Farthest = INDEX_NONE;
			for (int32 Index = 0; Index < Placed.Num(); ++Index)
			{
				if (Ranked[Index])
				{
					continue;
				}
				Far[Index] = FMath::Min(Far[Index], Wrapped(Placed[Index], Placed[Next]));
				if (Farthest == INDEX_NONE || Far[Index] > Far[Farthest])
				{
					Farthest = Index;
				}
			}
			if (Farthest == INDEX_NONE)
			{
				break;
			}
			Next = Farthest;
		}

		FPattern Out;
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Placed.Num(); ++Index)
		{
			Least = FMath::Min(Least, Grid.Nearest(Placed[Index], Placed, Index));
		}
		Out.Least = FMath::Sqrt(Least);
		for (int32 Rank = 0; Rank < Order.Num(); ++Rank)
		{
			Out.Points.Add({ Placed[Order[Rank]], (Rank + 0.5) / Order.Num() });
		}
		return Out;
	}

	/** A tile's shift of its ranks, from 0 to under 1, drawn from the seed and the tile alone. */
	double ShiftOf(const uint64 Seed, const FIntPoint& Tile)
	{
		const uint64 Bits = FDreamCityIdBuilder(EDreamCityIdKind::Seed).Int(static_cast<int64>(Seed)).Int(Tile.X).Int(Tile.Y).Build().Value;
		return static_cast<double>(Bits >> 11) * (1.0 / 9007199254740992.0);
	}
}

namespace DreamCity::Scatter
{
	const FPattern& Pattern()
	{
		static const FPattern Made = DreamCityScatterPrivate::MakePattern();
		return Made;
	}

	bool Places(const FBox2D& Bounds, const double Spacing, const uint64 Seed, const int32 Limit, TArray<FPlace>& OutPlaces)
	{
		OutPlaces.Reset();
		const FPattern& Laid = Pattern();
		if (!(Spacing > 0.0) || !Bounds.bIsValid || Laid.Least <= 0.0)
		{
			return false;
		}
		// The tile as large as makes its nearest two points Spacing apart.
		const double Side = Spacing / Laid.Least;
		const double X0 = FMath::FloorToDouble(Bounds.Min.X / Side);
		const double X1 = FMath::FloorToDouble(Bounds.Max.X / Side);
		const double Y0 = FMath::FloorToDouble(Bounds.Min.Y / Side);
		const double Y1 = FMath::FloorToDouble(Bounds.Max.Y / Side);
		// Far more tiles than the places it may make could hold: none, without laying them.
		if ((X1 - X0 + 1.0) * (Y1 - Y0 + 1.0) > static_cast<double>(Limit) + 4.0
			|| FMath::Abs(X0) > MAX_int32 / 2 || FMath::Abs(X1) > MAX_int32 / 2 || FMath::Abs(Y0) > MAX_int32 / 2 || FMath::Abs(Y1) > MAX_int32 / 2)
		{
			return false;
		}
		for (int32 Y = static_cast<int32>(Y0); Y <= static_cast<int32>(Y1); ++Y)
		{
			for (int32 X = static_cast<int32>(X0); X <= static_cast<int32>(X1); ++X)
			{
				const FIntPoint Tile(X, Y);
				const double Shift = DreamCityScatterPrivate::ShiftOf(Seed, Tile);
				for (int32 Index = 0; Index < Laid.Points.Num(); ++Index)
				{
					const FPatternPoint& Point = Laid.Points[Index];
					const FVector2D At((X + Point.At.X) * Side, (Y + Point.At.Y) * Side);
					if (At.X < Bounds.Min.X || At.X > Bounds.Max.X || At.Y < Bounds.Min.Y || At.Y > Bounds.Max.Y)
					{
						continue;
					}
					if (OutPlaces.Num() >= Limit)
					{
						OutPlaces.Reset();
						return false;
					}
					FPlace& Place = OutPlaces.AddDefaulted_GetRef();
					Place.Tile = Tile;
					Place.Index = Index;
					Place.At = At;
					Place.Rank = FMath::Frac(Point.Rank + Shift);
				}
			}
		}
		return true;
	}
}
