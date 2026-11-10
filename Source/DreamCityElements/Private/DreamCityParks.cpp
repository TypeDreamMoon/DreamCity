// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityParks.h"

#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityTerrain.h"

namespace DreamCityParksPrivate
{
	using DreamCityGeometry::FPolygon;

	/** The part of a triangle, its corners at their heights, where the height lies from Low to High, in plan. */
	TArray<FVector2D> ParkBand(const FVector& A, const FVector& B, const FVector& C, const double Low, const double High)
	{
		TArray<FVector> Shape = { A, B, C };
		const auto Clip = [&Shape](const double Level, const bool bAbove)
		{
			TArray<FVector> Kept;
			for (int32 Index = 0; Index < Shape.Num(); ++Index)
			{
				const FVector& P = Shape[Index];
				const FVector& Q = Shape[(Index + 1) % Shape.Num()];
				const double SP = bAbove ? P.Z - Level : Level - P.Z;
				const double SQ = bAbove ? Q.Z - Level : Level - Q.Z;
				if (SP >= 0.0)
				{
					Kept.Add(P);
				}
				if ((SP >= 0.0) != (SQ >= 0.0))
				{
					Kept.Add(P + (Q - P) * (SP / (SP - SQ)));
				}
			}
			Shape = MoveTemp(Kept);
		};
		Clip(Low, true);
		if (Shape.Num() >= 3)
		{
			Clip(High, false);
		}
		TArray<FVector2D> Out;
		for (const FVector& Point : Shape)
		{
			Out.Add(FVector2D(Point));
		}
		return Out;
	}

	/** A piece cut open along Y through the middle of each hole in it, until none of what is left has one. */
	void ParkWithoutHoles(const FPolygon& Piece, TArray<FPolygon>& Out, const int32 Depth = 0)
	{
		if (Piece.GetHoles().IsEmpty() || Depth > 8)
		{
			Out.Add(Piece);
			return;
		}
		const double Cut = DreamCityGeometry::Centroid(Piece.GetHoles()[0].GetVertices()).X;
		const FBox2D Box = DreamCityGeometry::PolygonBounds(Piece).ExpandBy(100.0);
		for (const bool bLeft : { true, false })
		{
			const double From = bLeft ? Box.Min.X : Cut;
			const double To = bLeft ? Cut : Box.Max.X;
			const FPolygon Side = DreamCityGeometry::RingPolygon({ FVector2D(From, Box.Min.Y), FVector2D(To, Box.Min.Y), FVector2D(To, Box.Max.Y), FVector2D(From, Box.Max.Y) });
			for (const FPolygon& Part : DreamCityGeometry::Intersection({ Piece }, { Side }, Box))
			{
				ParkWithoutHoles(Part, Out, Depth + 1);
			}
		}
	}

	/** The way out of a ring at its piece from Index to the next: right of the way round where it runs counter-clockwise. */
	FVector2D ParkOutOf(const TArray<FVector2D>& Ring, const int32 Index, const bool bCounter)
	{
		const FVector2D Along = (Ring[(Index + 1) % Ring.Num()] - Ring[Index]).GetSafeNormal();
		return bCounter ? FVector2D(Along.Y, -Along.X) : FVector2D(-Along.Y, Along.X);
	}

	/** A ring with a point at most Step apart along each side. */
	TArray<FVector2D> ParkDensified(const TArray<FVector2D>& Ring, const double Step)
	{
		TArray<FVector2D> Out;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / Step));
			for (int32 Part = 0; Part < Steps; ++Part)
			{
				Out.Add(FMath::Lerp(A, B, double(Part) / Steps));
			}
		}
		return Out;
	}

	/** Whether the rectangle from From along Way for Length, Width across it, lies within the ring: its corners and middles,
	 *  a little in from the side it starts on. */
	bool ParkWithin(const FVector2D& From, const FVector2D& Way, const double Length, const double Width, const TArray<FVector2D>& Ring)
	{
		const FVector2D Side(-Way.Y, Way.X);
		for (const double Along : { 5.0, Length * 0.5, Length })
		{
			for (const double Across : { -0.5, 0.0, 0.5 })
			{
				if (!DreamCityGeometry::PointInRing(From + Way * Along + Side * (Width * Across), Ring))
				{
					return false;
				}
			}
		}
		return true;
	}
}

namespace DreamCity::Parks
{
	FDreamCityParkTerraces Terraces(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Ground)
	{
		using namespace DreamCityParksPrivate;
		FDreamCityParkTerraces Out;
		const double Step = Layout.ParkTerraces;
		if (Step <= 0.0 || !Ground.IsSet())
		{
			return Out;
		}
		for (int32 Park = 0; Park < Layout.Parks.Num(); ++Park)
		{
			const FDreamCityOpenArea& Open = Layout.Parks[Park];
			const FPolygon Shape = DreamCityGeometry::ToPolygon(Open.Area);
			const FBox2D Box = DreamCityGeometry::PolygonBounds(Shape);
			const FBox2D Frame = Box.ExpandBy(Sample * 2.0);
			const int32 Columns = FMath::Max(1, FMath::CeilToInt32(Box.GetSize().X / Sample));
			const int32 Rows = FMath::Max(1, FMath::CeilToInt32(Box.GetSize().Y / Sample));
			const double DX = Box.GetSize().X / Columns;
			const double DY = Box.GetSize().Y / Rows;
			TArray<FVector> Points;
			Points.Reserve((Columns + 1) * (Rows + 1));
			double Lowest = TNumericLimits<double>::Max();
			double Highest = TNumericLimits<double>::Lowest();
			double Bottom = TNumericLimits<double>::Max();
			double Top = TNumericLimits<double>::Lowest();
			for (int32 Row = 0; Row <= Rows; ++Row)
			{
				for (int32 Column = 0; Column <= Columns; ++Column)
				{
					const FVector2D At(Box.Min.X + Column * DX, Box.Min.Y + Row * DY);
					const double Z = Ground.At(At);
					Points.Emplace(At, Z);
					Bottom = FMath::Min(Bottom, Z);
					Top = FMath::Max(Top, Z);
					if (DreamCityGeometry::PointInPolygon(At, Shape))
					{
						Lowest = FMath::Min(Lowest, Z);
						Highest = FMath::Max(Highest, Z);
					}
				}
			}
			// A park whose ground does not climb a step across it is not cut.
			if (Lowest > Highest || Highest - Lowest < Step)
			{
				continue;
			}

			// The ground's contours: each cell two triangles, each cut where it passes a multiple of the step.
			const int32 First = FMath::FloorToInt32(Bottom / Step);
			const int32 Last = FMath::FloorToInt32(Top / Step);
			TArray<TArray<FPolygon>> Levels;
			Levels.SetNum(Last - First + 1);
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				for (int32 Column = 0; Column < Columns; ++Column)
				{
					const FVector& P00 = Points[Row * (Columns + 1) + Column];
					const FVector& P10 = Points[Row * (Columns + 1) + Column + 1];
					const FVector& P01 = Points[(Row + 1) * (Columns + 1) + Column];
					const FVector& P11 = Points[(Row + 1) * (Columns + 1) + Column + 1];
					for (const TArray<const FVector*>& Triangle : { TArray<const FVector*>{ &P00, &P10, &P11 }, TArray<const FVector*>{ &P00, &P11, &P01 } })
					{
						const double Low = FMath::Min3(Triangle[0]->Z, Triangle[1]->Z, Triangle[2]->Z);
						const double High = FMath::Max3(Triangle[0]->Z, Triangle[1]->Z, Triangle[2]->Z);
						for (int32 Level = FMath::Max(First, FMath::FloorToInt32(Low / Step)); Level <= FMath::Min(Last, FMath::FloorToInt32(High / Step)); ++Level)
						{
							const TArray<FVector2D> Piece = ParkBand(*Triangle[0], *Triangle[1], *Triangle[2], Level * Step, (Level + 1) * Step);
							if (Piece.Num() >= 3 && FMath::Abs(DreamCityGeometry::SignedArea(Piece)) > 1.0)
							{
								Levels[Level - First].Add(DreamCityGeometry::RingPolygon(Piece));
							}
						}
					}
				}
			}
			for (TArray<FPolygon>& Level : Levels)
			{
				Level = Level.IsEmpty() ? Level : DreamCityGeometry::Intersection(DreamCityGeometry::Union(Level, Frame), { Shape }, Frame);
			}
			// A piece too small to walk on goes to the level beside it that it borders most.
			for (int32 Level = 0; Level < Levels.Num(); ++Level)
			{
				for (int32 Index = Levels[Level].Num() - 1; Index >= 0; --Index)
				{
					const FPolygon Piece = Levels[Level][Index];
					if (DreamCityGeometry::PolygonArea(Piece) >= LeastPiece)
					{
						continue;
					}
					const TArray<FPolygon> Grown = DreamCityGeometry::Offset({ Piece }, 60.0);
					int32 Best = INDEX_NONE;
					double Most = 0.0;
					for (const int32 Beside : { Level - 1, Level + 1 })
					{
						if (Levels.IsValidIndex(Beside) && !Levels[Beside].IsEmpty())
						{
							const double Shared = DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection(Grown, Levels[Beside], Frame));
							if (Shared > Most)
							{
								Most = Shared;
								Best = Beside;
							}
						}
					}
					if (Best != INDEX_NONE)
					{
						Levels[Level].RemoveAt(Index);
						TArray<FPolygon> Joined = Levels[Best];
						Joined.Append(DreamCityGeometry::Offset({ Piece }, 1.0));
						Levels[Best] = DreamCityGeometry::Intersection(DreamCityGeometry::Union(Joined, Frame), { Shape }, Frame);
					}
				}
			}

			// Each level's pieces, none with a hole, by where their middles lie.
			Out.Terraced.Add(Park);
			for (int32 Level = 0; Level < Levels.Num(); ++Level)
			{
				TArray<FPolygon> Pieces;
				for (const FPolygon& Piece : Levels[Level])
				{
					ParkWithoutHoles(Piece, Pieces);
				}
				TArray<TArray<FVector2D>> Rings;
				for (const FPolygon& Piece : Pieces)
				{
					if (Piece.GetOuter().VertexCount() >= 3 && DreamCityGeometry::PolygonArea(Piece) > 10000.0)
					{
						Rings.Add(Piece.GetOuter().GetVertices());
					}
				}
				Rings.Sort([](const TArray<FVector2D>& A, const TArray<FVector2D>& B)
				{
					const FVector2D MA = DreamCityGeometry::Centroid(A);
					const FVector2D MB = DreamCityGeometry::Centroid(B);
					return MA.X != MB.X ? MA.X < MB.X : MA.Y < MB.Y;
				});
				for (int32 Ordinal = 0; Ordinal < Rings.Num(); ++Ordinal)
				{
					FDreamCityParkTerrace& Terrace = Out.Terraces.AddDefaulted_GetRef();
					Terrace.Park = Park;
					Terrace.Ring = MoveTemp(Rings[Ordinal]);
					Terrace.Outline = DreamCityGeometry::SimplifyRing(DreamCityGeometry::RemoveCracks(Terrace.Ring, 1.0), ShortestSide, Smooth);
					Terrace.Z = (First + Level + 0.5) * Step;
					Terrace.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("park terrace")).Id(Open.Block).Int(First + Level).Int(Ordinal).Build();
				}
			}
		}

		// Between each two terraces of a park a step apart, at the longest run of edge they share: a flight of steps at its
		// middle, and a ramp along it where it is long and straight enough.
		for (int32 Upper = 0; Upper < Out.Terraces.Num(); ++Upper)
		{
			const FDreamCityParkTerrace& Up = Out.Terraces[Upper];
			const TArray<FVector2D> Ring = ParkDensified(Up.Ring, 50.0);
			const bool bCounter = DreamCityGeometry::SignedArea(Ring) > 0.0;
			for (int32 Lower = 0; Lower < Out.Terraces.Num(); ++Lower)
			{
				const FDreamCityParkTerrace& Down = Out.Terraces[Lower];
				if (Down.Park != Up.Park || !FMath::IsNearlyEqual(Up.Z - Down.Z, Step, 1.0))
				{
					continue;
				}
				// Which pieces of the upper's edge the lower lies beyond.
				TArray<bool> Shared;
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					const FVector2D Middle = (Ring[Index] + Ring[(Index + 1) % Ring.Num()]) * 0.5;
					Shared.Add(DreamCityGeometry::PointInRing(Middle + ParkOutOf(Ring, Index, bCounter) * 30.0, Down.Ring));
				}
				// The longest run of them, round the ring: where it starts, and how many pieces.
				int32 Start = Shared.IndexOfByKey(false);
				if (Start == INDEX_NONE)
				{
					continue;
				}
				int32 BestStart = INDEX_NONE;
				int32 BestCount = 0;
				for (int32 Offset = 1; Offset <= Ring.Num(); ++Offset)
				{
					const int32 Index = (Start + Offset) % Ring.Num();
					if (!Shared[Index])
					{
						continue;
					}
					int32 Count = 0;
					while (Count < Ring.Num() && Shared[(Index + Count) % Ring.Num()])
					{
						++Count;
					}
					if (Count > BestCount)
					{
						BestCount = Count;
						BestStart = Index;
					}
					Offset += Count;
				}
				// The run's points, start to end, each with its length along.
				TArray<FVector2D> Run;
				TArray<double> Stations;
				for (int32 Piece = 0; Piece <= BestCount && BestStart != INDEX_NONE; ++Piece)
				{
					Run.Add(Ring[(BestStart + Piece) % Ring.Num()]);
					Stations.Add(Stations.IsEmpty() ? 0.0 : Stations.Last() + FVector2D::Distance(Run.Last(1), Run.Last()));
				}
				if (Run.Num() < 2 || Stations.Last() < FlightWidth + 100.0)
				{
					continue;
				}
				const double RunLength = Stations.Last();
				const auto RunPointAt = [&Run, &Stations](const double At, int32& OutPiece)
				{
					OutPiece = 0;
					while (OutPiece + 2 < Run.Num() && Stations[OutPiece + 1] < At)
					{
						++OutPiece;
					}
					const double Span = FMath::Max(Stations[OutPiece + 1] - Stations[OutPiece], UE_DOUBLE_KINDA_SMALL_NUMBER);
					return FMath::Lerp(Run[OutPiece], Run[OutPiece + 1], FMath::Clamp((At - Stations[OutPiece]) / Span, 0.0, 1.0));
				};
				const double Drop = Up.Z - Down.Z;
				const int32 Risers = FMath::Max(2, FMath::CeilToInt32(Drop / Riser));
				const double FlightLength = (Risers - 1) * Tread;
				int32 Piece = 0;
				const FVector2D Middle = RunPointAt(RunLength * 0.5, Piece);
				const FVector2D Outward = ParkOutOf(Ring, (BestStart + Piece) % Ring.Num(), bCounter);
				if (ParkWithin(Middle, Outward, FlightLength, FlightWidth, Down.Ring))
				{
					FDreamCityParkWay& Flight = Out.Ways.AddDefaulted_GetRef();
					Flight.Upper = Upper;
					Flight.Lower = Lower;
					Flight.Top = FVector(Middle, Up.Z);
					Flight.Down = Outward;
					Flight.Width = FlightWidth;
					Flight.Length = FlightLength;
					Flight.Drop = Drop;
					Flight.Risers = Risers;
				}
				// A ramp along the run, from near one end towards the flight, where the run holds it straight.
				const double RampLength = Drop * RampRun;
				for (const bool bFromStart : { true, false })
				{
					const double From = bFromStart ? RampClear : RunLength - RampClear;
					const double To = bFromStart ? From + RampLength : From - RampLength;
					if (bFromStart ? To > RunLength * 0.5 - FlightWidth * 0.5 - RampClear : To < RunLength * 0.5 + FlightWidth * 0.5 + RampClear)
					{
						continue;
					}
					int32 FromPiece = 0;
					int32 ToPiece = 0;
					const FVector2D A = RunPointAt(From, FromPiece);
					const FVector2D B = RunPointAt(To, ToPiece);
					const FVector2D Way = (B - A).GetSafeNormal();
					bool bStraight = !Way.IsNearlyZero();
					for (int32 Index = FMath::Min(FromPiece, ToPiece); bStraight && Index <= FMath::Max(FromPiece, ToPiece) + 1 && Index < Run.Num(); ++Index)
					{
						double T = 0.0;
						bStraight = DreamCityGeometry::DistanceToSegment(Run[Index], A, B, T) <= RampStraight || T <= 0.0 || T >= 1.0;
					}
					const FVector2D Out2D = ParkOutOf(Ring, (BestStart + FromPiece) % Ring.Num(), bCounter);
					const FVector2D RampStart = A + Out2D * (RampWidth * 0.5 + 5.0);
					if (!bStraight || !ParkWithin(RampStart, Way, RampLength, RampWidth, Down.Ring))
					{
						continue;
					}
					FDreamCityParkWay& Ramp = Out.Ways.AddDefaulted_GetRef();
					Ramp.bRamp = true;
					Ramp.Upper = Upper;
					Ramp.Lower = Lower;
					Ramp.Top = FVector(RampStart, Up.Z);
					Ramp.Down = Way;
					Ramp.Width = RampWidth;
					Ramp.Length = RampLength;
					Ramp.Drop = Drop;
					break;
				}
			}
		}
		return Out;
	}
}
