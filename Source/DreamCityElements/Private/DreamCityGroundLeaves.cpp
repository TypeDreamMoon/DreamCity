// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGroundLeaves.h"

#include "Async/ParallelFor.h"
#include "DreamCityData.h"

namespace DreamCityGroundLeavesPrivate
{
	using namespace DreamCity::GroundLeaves;

	/** Samples a pixel a side: what a pixel gathers is its samples' ground's together. */
	constexpr int32 Samples = 4;
	constexpr int32 Side = Pixels * Samples;
	constexpr double SampleSize = PixelSize / Samples;

	/** What faces up within 30 degrees is ground; a steeper face -- a kerb's, a wall's -- is not. */
	constexpr double Flat = 0.866;

	/** How many leaves a lot's edge gathers: half again, at a wall's foot or a yard's. */
	constexpr float Foot = 1.5f;

	/** A pixel's litter, 0 to 2, kept in a byte. */
	uint8 LitterByte(const float Litter)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Litter * 127.5f), 0, 255));
	}

	/** What a sample's topmost ground is: none, a road's, or ground of a litter of its own. */
	enum class EClass : uint8
	{
		None,
		Road,
		Ground,
	};

	struct FSample
	{
		float Z = TNumericLimits<float>::Lowest();
		float Litter = 0.0f;
		EClass Class = EClass::None;
	};

	struct FTriangle
	{
		FVector3f A, B, C;
		float Litter = 0.0f;
		EClass Class = EClass::None;
	};

	bool InRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& P = Ring[Index];
			const FVector2D& Q = Ring[Previous];
			if ((P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** One cell's map from the ground's triangles over it, the kerbs' (their faces and tops) and the lots round it; none where
	 *  no pixel gathers leaves. */
	bool MakeCell(const FIntPoint& Cell, const TConstArrayView<const FTriangle*> Triangles, const TConstArrayView<const FTriangle*> Kerbs,
		const TConstArrayView<const FDreamCityLot*> Lots, FDreamCityGroundLeavesMap& Out)
	{
		const FVector2D Origin = FVector2D(Cell) * CellSize;
		TArray<FSample> Grid;
		Grid.SetNum(Side * Side);
		for (const FTriangle* Each : Triangles)
		{
			const FTriangle& T = *Each;
			const double Twice = (double(T.B.X) - T.A.X) * (double(T.C.Y) - T.A.Y) - (double(T.C.X) - T.A.X) * (double(T.B.Y) - T.A.Y);
			if (FMath::Abs(Twice) < 1.0)
			{
				continue;
			}
			const auto Span = [](const double Min, const double Max, const double From, int32& OutFirst, int32& OutLast)
			{
				OutFirst = FMath::Max(0, FMath::CeilToInt32((Min - From) / SampleSize - 0.5));
				OutLast = FMath::Min(Side - 1, FMath::FloorToInt32((Max - From) / SampleSize - 0.5));
			};
			int32 FirstColumn, LastColumn, FirstRow, LastRow;
			Span(FMath::Min3(T.A.X, T.B.X, T.C.X), FMath::Max3(T.A.X, T.B.X, T.C.X), Origin.X, FirstColumn, LastColumn);
			Span(FMath::Min3(T.A.Y, T.B.Y, T.C.Y), FMath::Max3(T.A.Y, T.B.Y, T.C.Y), Origin.Y, FirstRow, LastRow);
			for (int32 Row = FirstRow; Row <= LastRow; ++Row)
			{
				for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
				{
					const double X = Origin.X + (Column + 0.5) * SampleSize;
					const double Y = Origin.Y + (Row + 0.5) * SampleSize;
					const double W0 = ((double(T.B.X) - X) * (double(T.C.Y) - Y) - (double(T.C.X) - X) * (double(T.B.Y) - Y)) / Twice;
					const double W1 = ((double(T.C.X) - X) * (double(T.A.Y) - Y) - (double(T.A.X) - X) * (double(T.C.Y) - Y)) / Twice;
					const double W2 = 1.0 - W0 - W1;
					if (W0 < -1e-9 || W1 < -1e-9 || W2 < -1e-9)
					{
						continue;
					}
					const float Z = static_cast<float>(W0 * T.A.Z + W1 * T.B.Z + W2 * T.C.Z);
					FSample& Sample = Grid[Row * Side + Column];
					if (Z > Sample.Z)
					{
						Sample.Z = Z;
						Sample.Litter = T.Litter;
						Sample.Class = T.Class;
					}
				}
			}
		}

		constexpr int32 Count = Pixels * Pixels;
		bool bAny = false;
		for (const FSample& Sample : Grid)
		{
			bAny |= Sample.Class != EClass::None;
		}
		if (!bAny)
		{
			return false;
		}
		// Where a kerb is, a pixel at a time: along its triangles' edges, half a pixel a step -- a kerb's top may be narrower
		// than a sample, its face stands upright.
		TArray<bool> Kerbed;
		Kerbed.Init(false, Count);
		for (const FTriangle* Kerb : Kerbs)
		{
			const FVector3f Corners[] = { Kerb->A, Kerb->B, Kerb->C };
			for (int32 Edge = 0; Edge < 3; ++Edge)
			{
				const FVector2D From(Corners[Edge].X, Corners[Edge].Y);
				const FVector2D To(Corners[(Edge + 1) % 3].X, Corners[(Edge + 1) % 3].Y);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / (PixelSize * 0.5)));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					const FVector2D At = FMath::Lerp(From, To, static_cast<double>(Step) / Steps) - Origin;
					const int32 Column = FMath::FloorToInt32(At.X / PixelSize);
					const int32 Row = FMath::FloorToInt32(At.Y / PixelSize);
					if (Column >= 0 && Row >= 0 && Column < Pixels && Row < Pixels)
					{
						Kerbed[Row * Pixels + Column] = true;
					}
				}
			}
		}
		TArray<bool> InLot;
		InLot.Init(false, Count);
		for (const FDreamCityLot* Lot : Lots)
		{
			const FBox2D Bounds(Lot->Polygon);
			const int32 FirstColumn = FMath::Max(0, FMath::FloorToInt32((Bounds.Min.X - Origin.X) / PixelSize));
			const int32 LastColumn = FMath::Min(Pixels - 1, FMath::FloorToInt32((Bounds.Max.X - Origin.X) / PixelSize));
			const int32 FirstRow = FMath::Max(0, FMath::FloorToInt32((Bounds.Min.Y - Origin.Y) / PixelSize));
			const int32 LastRow = FMath::Min(Pixels - 1, FMath::FloorToInt32((Bounds.Max.Y - Origin.Y) / PixelSize));
			for (int32 Row = FirstRow; Row <= LastRow; ++Row)
			{
				for (int32 Column = FirstColumn; Column <= LastColumn; ++Column)
				{
					InLot[Row * Pixels + Column] |= InRing(Origin + FVector2D(Column + 0.5, Row + 0.5) * PixelSize, Lot->Polygon);
				}
			}
		}
		const auto Near = [](const TArray<bool>& Mask, const int32 Column, const int32 Row, const bool bWant)
		{
			for (int32 DY = -1; DY <= 1; ++DY)
			{
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					const int32 X = Column + DX;
					const int32 Y = Row + DY;
					if (X >= 0 && Y >= 0 && X < Pixels && Y < Pixels && Mask[Y * Pixels + X] == bWant)
					{
						return true;
					}
				}
			}
			return false;
		};

		TArray<float> Litter;
		TArray<float> Height;
		Litter.Init(0.0f, Count);
		Height.Init(0.0f, Count);
		float Lowest = TNumericLimits<float>::Max();
		float Highest = TNumericLimits<float>::Lowest();
		for (int32 Row = 0; Row < Pixels; ++Row)
		{
			for (int32 Column = 0; Column < Pixels; ++Column)
			{
				const bool bGutter = Near(Kerbed, Column, Row, true);
				// At a lot's edge: in a lot beside what is none, or beside a lot.
				const bool bFoot = InLot[Row * Pixels + Column] ? Near(InLot, Column, Row, false) : Near(InLot, Column, Row, true);
				float Sum = 0.0f;
				float Low = TNumericLimits<float>::Max();
				for (int32 SY = 0; SY < Samples; ++SY)
				{
					for (int32 SX = 0; SX < Samples; ++SX)
					{
						const FSample& Sample = Grid[(Row * Samples + SY) * Side + Column * Samples + SX];
						const float Gathers = Sample.Class == EClass::Road ? (bGutter ? 1.0f : 0.0f) : Sample.Litter;
						if (Sample.Class != EClass::None && Gathers > 0.0f)
						{
							Sum += Gathers;
							Low = FMath::Min(Low, Sample.Z);
						}
					}
				}
				const float Gathered = FMath::Min(2.0f, Sum / (Samples * Samples) * (bFoot ? Foot : 1.0f));
				if (Gathered > 0.0f && LitterByte(Gathered) > 0)
				{
					Litter[Row * Pixels + Column] = Gathered;
					Height[Row * Pixels + Column] = Low;
					Lowest = FMath::Min(Lowest, Low);
					Highest = FMath::Max(Highest, Low);
				}
			}
		}
		if (Lowest > Highest)
		{
			return false;
		}
		Out.Cell = Cell;
		Out.Base = Lowest;
		Out.Step = FMath::Max(0.1f, (Highest - Lowest) / 65535.0f);
		Out.Heights.SetNumZeroed(Count);
		Out.Litter.SetNumZeroed(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Out.Litter[Index] = LitterByte(Litter[Index]);
			Out.Heights[Index] = Out.Litter[Index] ? static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32((Height[Index] - Out.Base) / Out.Step), 0, 65535)) : 0;
		}
		return true;
	}
}

TArray<uint8> FDreamCityGroundLeavesMap::Encode() const
{
	using namespace DreamCity::GroundLeaves;
	TArray<uint8> Bytes;
	const int32 Count = Pixels * Pixels;
	if (Heights.Num() != Count || Litter.Num() != Count)
	{
		return Bytes;
	}
	Bytes.Reserve(Count * 3);
	for (int32 Row = 0; Row < Pixels; ++Row)
	{
		uint16 Before = 0;
		for (int32 Column = 0; Column < Pixels; ++Column)
		{
			const uint16 Height = Heights[Row * Pixels + Column];
			const uint16 Difference = static_cast<uint16>(Height - Before);
			Bytes.Add(static_cast<uint8>(Difference & 0xFF));
			Bytes.Add(static_cast<uint8>(Difference >> 8));
			Before = Height;
		}
	}
	Bytes.Append(Litter);
	return Bytes;
}

bool FDreamCityGroundLeavesMap::Decode(const TConstArrayView<uint8> Bytes)
{
	using namespace DreamCity::GroundLeaves;
	const int32 Count = Pixels * Pixels;
	if (Bytes.Num() != Count * 3)
	{
		return false;
	}
	Heights.SetNumUninitialized(Count);
	for (int32 Row = 0; Row < Pixels; ++Row)
	{
		uint16 Before = 0;
		for (int32 Column = 0; Column < Pixels; ++Column)
		{
			const int32 At = (Row * Pixels + Column) * 2;
			const uint16 Difference = static_cast<uint16>(Bytes[At] | (Bytes[At + 1] << 8));
			Before = static_cast<uint16>(Before + Difference);
			Heights[Row * Pixels + Column] = Before;
		}
	}
	Litter = TArray<uint8>(Bytes.GetData() + Count * 2, Count);
	return true;
}

namespace DreamCity::GroundLeaves
{
	float LitterOf(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Ground:
		case EDreamCitySurfaceKind::Sidewalk:
		case EDreamCitySurfaceKind::Park:
		case EDreamCitySurfaceKind::Median:
		case EDreamCitySurfaceKind::Tactile:
		case EDreamCitySurfaceKind::Kerb:
			return 1.0f;
		case EDreamCitySurfaceKind::Plaza:
			return 0.8f;
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::ColourPaving:
		case EDreamCitySurfaceKind::Marking:
		case EDreamCitySurfaceKind::MarkingYellow:
		case EDreamCitySurfaceKind::BusLane:
		case EDreamCitySurfaceKind::BikeLane:
		case EDreamCitySurfaceKind::Hump:
		case EDreamCitySurfaceKind::HumpYellow:
			return 1.0f;
		case EDreamCitySurfaceKind::Crossing:
		case EDreamCitySurfaceKind::Trackbed:
		case EDreamCitySurfaceKind::Rail:
		case EDreamCitySurfaceKind::Water:
			return 0.0f;
		default:
			return -1.0f;
		}
	}

	bool IsRoad(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::ColourPaving:
		case EDreamCitySurfaceKind::Marking:
		case EDreamCitySurfaceKind::MarkingYellow:
		case EDreamCitySurfaceKind::BusLane:
		case EDreamCitySurfaceKind::BikeLane:
		case EDreamCitySurfaceKind::Hump:
		case EDreamCitySurfaceKind::HumpYellow:
			return true;
		default:
			return false;
		}
	}

	FIntPoint CellOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / CellSize), FMath::FloorToInt32(Point.Y / CellSize));
	}

	TArray<FDreamCityGroundLeavesMap> Make(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const TConstArrayView<FDreamCityLot> Lots)
	{
		using namespace DreamCityGroundLeavesPrivate;
		// The ground's triangles, and the kerbs', each in the cells its bounds touch.
		TArray<FTriangle> Triangles;
		TArray<FTriangle> KerbTriangles;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			const float Litter = LitterOf(Surface.Kind);
			if (Litter < 0.0f)
			{
				continue;
			}
			const EClass Class = IsRoad(Surface.Kind) ? EClass::Road : EClass::Ground;
			const bool bKerb = Surface.Kind == EDreamCitySurfaceKind::Kerb;
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector3f& A = Surface.Positions[Surface.Indices[Index]];
				const FVector3f& B = Surface.Positions[Surface.Indices[Index + 1]];
				const FVector3f& C = Surface.Positions[Surface.Indices[Index + 2]];
				if (bKerb)
				{
					KerbTriangles.Add({ A, B, C, 0.0f, EClass::None });
				}
				const FVector3f Normal = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
				if (FMath::Abs(Normal.Z) < Flat)
				{
					continue;
				}
				Triangles.Add({ A, B, C, Litter, Class });
			}
		}
		TMap<FIntPoint, TArray<const FTriangle*>> ByCell;
		TMap<FIntPoint, TArray<const FTriangle*>> KerbsByCell;
		const auto Bucket = [](const FTriangle& Triangle, TMap<FIntPoint, TArray<const FTriangle*>>& Into)
		{
			const FIntPoint From = CellOf(FVector2D(FMath::Min3(Triangle.A.X, Triangle.B.X, Triangle.C.X), FMath::Min3(Triangle.A.Y, Triangle.B.Y, Triangle.C.Y)));
			const FIntPoint To = CellOf(FVector2D(FMath::Max3(Triangle.A.X, Triangle.B.X, Triangle.C.X), FMath::Max3(Triangle.A.Y, Triangle.B.Y, Triangle.C.Y)));
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				for (int32 X = From.X; X <= To.X; ++X)
				{
					Into.FindOrAdd(FIntPoint(X, Y)).Add(&Triangle);
				}
			}
		};
		for (const FTriangle& Triangle : Triangles)
		{
			Bucket(Triangle, ByCell);
		}
		for (const FTriangle& Triangle : KerbTriangles)
		{
			Bucket(Triangle, KerbsByCell);
		}
		TArray<FIntPoint> Cells;
		ByCell.GetKeys(Cells);
		Cells.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y != B.Y ? A.Y < B.Y : A.X < B.X; });

		// Each cell's map, side by side; the lots near each, a pixel beyond its edge.
		TArray<FDreamCityGroundLeavesMap> Maps;
		Maps.SetNum(Cells.Num());
		TArray<bool> Made;
		Made.Init(false, Cells.Num());
		ParallelFor(Cells.Num(), [&](const int32 Index)
		{
			const FIntPoint& Cell = Cells[Index];
			const FBox2D Area(FVector2D(Cell) * CellSize - FVector2D(PixelSize), FVector2D(Cell + FIntPoint(1, 1)) * CellSize + FVector2D(PixelSize));
			TArray<const FDreamCityLot*> Near;
			for (const FDreamCityLot& Lot : Lots)
			{
				if (Lot.Polygon.Num() >= 3 && FBox2D(Lot.Polygon).Intersect(Area))
				{
					Near.Add(&Lot);
				}
			}
			const TArray<const FTriangle*>* Kerbs = KerbsByCell.Find(Cell);
			Made[Index] = MakeCell(Cell, ByCell[Cell], Kerbs ? TConstArrayView<const FTriangle*>(*Kerbs) : TConstArrayView<const FTriangle*>(), Near, Maps[Index]);
		});
		TArray<FDreamCityGroundLeavesMap> Out;
		for (int32 Index = 0; Index < Cells.Num(); ++Index)
		{
			if (Made[Index])
			{
				Out.Add(MoveTemp(Maps[Index]));
			}
		}
		return Out;
	}
}
