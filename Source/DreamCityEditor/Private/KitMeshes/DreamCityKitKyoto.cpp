// Copyright DreamMoon. All Rights Reserved.

// The Kyoto kit: a machiya's street front -- dark timber posts, a doorway hung with a noren, shoji panels on a kick
// board, the koshi lattice of the upper floors between plaster -- and the tiles of its roof. The grammar stretches the
// doorway and the shoji to the storey's height, so they are drawn with their proportions to spare.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	namespace
	{
		/** A square post with chamfered arrises on a stone, its foot's centre at the slot's pivot. */
		void Post(FPieceBuilder& B)
		{
			constexpr double Side = 12.0;
			constexpr double Chamfer = 1.5;
			constexpr double Stone = 5.0;
			B.Box(FVector(0, 0, 0), FVector(Side, Stone, Side), ESurface::Stone);
			const FVector2D Profile[] = {
				FVector2D(Chamfer, 0), FVector2D(Side - Chamfer, 0), FVector2D(Side, Chamfer), FVector2D(Side, Side - Chamfer),
				FVector2D(Side - Chamfer, Side), FVector2D(Chamfer, Side), FVector2D(0, Side - Chamfer), FVector2D(0, Chamfer) };
			B.Prism(Profile, FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, Stone, 280.0, ESurface::Wood);
		}

		/** A doorway: a timber frame, the dark of the shop behind a half-open lattice door, a noren hung from a rod. */
		void NorenDoor(FPieceBuilder& B)
		{
			constexpr double W = 182.0;
			constexpr double H = 220.0;
			B.Box(FVector(0, 0, 0), FVector(8, H, 6), ESurface::Wood);
			B.Box(FVector(W - 8, 0, 0), FVector(W, H, 6), ESurface::Wood);
			B.Box(FVector(8, 194, 0), FVector(W - 8, H, 6), ESurface::Wood);
			B.Box(FVector(8, 0, 0), FVector(W - 8, 3, 4), ESurface::Wood);
			B.Polygon({ FVector(8, 3, 0), FVector(W - 8, 3, 0), FVector(W - 8, 194, 0), FVector(8, 194, 0) }, FVector::ZAxisVector, ESurface::Shadow);

			// The sliding door, open by half: a timber frame round paper on a kick board.
			constexpr double DoorLeft = 100.0;
			constexpr double DoorRight = 170.0;
			B.Box(FVector(DoorLeft, 3, 0.5), FVector(DoorLeft + 4, 194, 2.5), ESurface::Wood);
			B.Box(FVector(DoorRight - 4, 3, 0.5), FVector(DoorRight, 194, 2.5), ESurface::Wood);
			B.Box(FVector(DoorLeft + 4, 186, 0.5), FVector(DoorRight - 4, 194, 2.5), ESurface::Wood);
			B.Box(FVector(DoorLeft + 4, 3, 0.5), FVector(DoorRight - 4, 40, 2.5), ESurface::Wood);
			B.Polygon({ FVector(DoorLeft + 4, 40, 1.2), FVector(DoorRight - 4, 40, 1.2), FVector(DoorRight - 4, 186, 1.2), FVector(DoorLeft + 4, 186, 1.2) }, FVector::ZAxisVector, ESurface::Shoji);
			for (int32 Bar = 1; Bar < 3; ++Bar)
			{
				const double X = FMath::Lerp(DoorLeft + 4, DoorRight - 4, Bar / 3.0);
				B.Box(FVector(X - 0.75, 40, 1.2), FVector(X + 0.75, 186, 2.2), ESurface::Wood);
			}

			// The noren: four panels hanging from a rod under the lintel, a third of the way down.
			B.Box(FVector(10, 186, 2.5), FVector(W - 10, 190, 6), ESurface::Wood);
			constexpr int32 Panels = 4;
			constexpr double Gap = 1.5;
			constexpr double From = 12.0;
			constexpr double To = W - 12.0;
			const double Panel = (To - From - Gap * (Panels - 1)) / Panels;
			for (int32 Index = 0; Index < Panels; ++Index)
			{
				const double X = From + Index * (Panel + Gap);
				B.Box(FVector(X, 104, 3.5), FVector(X + Panel, 188, 4.5), ESurface::Noren);
			}
		}

		/** A shoji panel: paper in a timber frame with a kumiko grid, standing on a kick board. */
		void ShojiPanel(FPieceBuilder& B)
		{
			constexpr double W = 91.0;
			constexpr double H = 220.0;
			constexpr double D = 4.0;
			constexpr double Stile = 4.0;
			constexpr double Board = 28.0;
			constexpr double Rail = 32.0;
			constexpr double Head = H - 8.0;
			B.Box(FVector(0, 0, 0), FVector(Stile, H, D), ESurface::Wood);
			B.Box(FVector(W - Stile, 0, 0), FVector(W, H, D), ESurface::Wood);
			B.Box(FVector(Stile, Head, 0), FVector(W - Stile, H, D), ESurface::Wood);
			B.Box(FVector(Stile, 0, 0), FVector(W - Stile, Board, 3), ESurface::Wood);
			B.Box(FVector(Stile, Board, 0), FVector(W - Stile, Rail, D), ESurface::Wood);
			B.Polygon({ FVector(Stile, Rail, 1.5), FVector(W - Stile, Rail, 1.5), FVector(W - Stile, Head, 1.5), FVector(Stile, Head, 1.5) }, FVector::ZAxisVector, ESurface::Shoji);
			for (int32 Bar = 1; Bar < 3; ++Bar)
			{
				const double X = FMath::Lerp(Stile, W - Stile, Bar / 3.0);
				B.Box(FVector(X - 0.75, Rail, 1.5), FVector(X + 0.75, Head, 3), ESurface::Wood);
			}
			for (int32 Bar = 1; Bar < 6; ++Bar)
			{
				const double Y = FMath::Lerp(Rail, Head, Bar / 6.0);
				B.Box(FVector(Stile, Y - 0.75, 1.5), FVector(W - Stile, Y + 0.75, 3), ESurface::Wood);
			}
		}

		/** A storey's bay of koshi: plaster below and above, a sill and a head beam, close slats over paper between. */
		void KoshiWindow(FPieceBuilder& B)
		{
			constexpr double W = 91.0;
			constexpr double H = 280.0;
			constexpr double D = 8.0;
			constexpr double Sill = 66.0;
			constexpr double Bottom = 76.0;
			constexpr double Top = 232.0;
			constexpr double Head = 246.0;
			constexpr double Stile = 4.0;
			B.Box(FVector(0, 0, 0), FVector(W, Sill, 4), ESurface::Plaster);
			B.Box(FVector(0, Sill, 0), FVector(W, Bottom, D), ESurface::Wood);
			B.Box(FVector(0, Bottom, 0), FVector(Stile, Top, D), ESurface::Wood);
			B.Box(FVector(W - Stile, Bottom, 0), FVector(W, Top, D), ESurface::Wood);
			B.Polygon({ FVector(Stile, Bottom, 0.5), FVector(W - Stile, Bottom, 0.5), FVector(W - Stile, Top, 0.5), FVector(Stile, Top, 0.5) }, FVector::ZAxisVector, ESurface::Shoji);
			constexpr int32 Slats = 11;
			const double Pitch = (W - 2 * Stile) / Slats;
			for (int32 Index = 0; Index < Slats; ++Index)
			{
				const double X = Stile + (Index + 0.5) * Pitch;
				B.Box(FVector(X - 1.5, Bottom, 1.5), FVector(X + 1.5, Top, 7), ESurface::Wood);
			}
			B.Box(FVector(Stile, 150, 1), FVector(W - Stile, 153, 6), ESurface::Wood);
			B.Box(FVector(0, Top, 0), FVector(W, Head, D), ESurface::Wood);
			B.Box(FVector(0, Head, 0), FVector(W, H, 4), ESurface::Plaster);
		}

		/**
		 * Roof tiles, modelled lying down with X along the eave and Y up the slope: four courses, each falling from a
		 * thick lower edge to where the course above laps over it, rolled into three waves across. A tile's waves and
		 * courses run on into its neighbours'.
		 */
		void RoofTile(FPieceBuilder& B)
		{
			constexpr double W = 91.0;
			constexpr int32 Courses = 4;
			constexpr int32 Waves = 3;
			constexpr int32 Segments = Waves * 4;
			constexpr double Course = W / Courses;
			constexpr double Wave = W / Waves;
			// Height over the bed: 6 at a wave's crest on a course's lower edge.
			const auto Height = [](const double X, const double T) { return 4.75 - 2.25 * T + 1.25 * FMath::Cos(UE_TWO_PI * X / Wave); };
			const auto Normal = [](const double X)
			{
				const double Slope = -1.25 * UE_TWO_PI / Wave * FMath::Sin(UE_TWO_PI * X / Wave);
				return FVector(-Slope, 2.25 / Course, 1.0);
			};
			for (int32 Row = 0; Row < Courses; ++Row)
			{
				const double Y0 = Row * Course;
				const double Y1 = (Row + 1) * Course;
				for (int32 Index = 0; Index < Segments; ++Index)
				{
					const double X0 = Index * W / Segments;
					const double X1 = (Index + 1) * W / Segments;
					B.SmoothQuad(FVector(X0, Y0, Height(X0, 0)), FVector(X1, Y0, Height(X1, 0)), FVector(X1, Y1, Height(X1, 1)), FVector(X0, Y1, Height(X0, 1)),
						Normal(X0), Normal(X1), Normal(X1), Normal(X0), ESurface::RoofTile);
					// The lower edge of this course, standing on the one below, or on the bed at the eave.
					const double Under0 = Row == 0 ? 0.0 : Height(X0, 1);
					const double Under1 = Row == 0 ? 0.0 : Height(X1, 1);
					B.Polygon({ FVector(X0, Y0, Under0), FVector(X1, Y0, Under1), FVector(X1, Y0, Height(X1, 0)), FVector(X0, Y0, Height(X0, 0)) }, -FVector::YAxisVector, ESurface::RoofTile);
					if (Row == Courses - 1)
					{
						B.Polygon({ FVector(X0, W, 0), FVector(X1, W, 0), FVector(X1, W, Height(X1, 1)), FVector(X0, W, Height(X0, 1)) }, FVector::YAxisVector, ESurface::RoofTile);
					}
				}
				for (const double X : { 0.0, W })
				{
					B.Polygon({ FVector(X, Y0, 0), FVector(X, Y1, 0), FVector(X, Y1, Height(X, 1)), FVector(X, Y0, Height(X, 0)) }, FVector(X > 0 ? 1 : -1, 0, 0), ESurface::RoofTile);
				}
			}
			B.Polygon({ FVector(0, 0, 0), FVector(W, 0, 0), FVector(W, W, 0), FVector(0, W, 0) }, -FVector::ZAxisVector, ESurface::RoofTile);
		}

		/**
		 * A ridge tile, standing on the ridge with X along it and Z across it: a rounded cap swept along the ridge and a
		 * bead on its crown. Laid end to end along a ridge, the line runs through the middle of its depth.
		 */
		void RidgeTile(FPieceBuilder& B)
		{
			constexpr double W = 91.0;
			const TArray<FVector2D> Cap = { FVector2D(0, 0), FVector2D(36, 0), FVector2D(31, 13), FVector2D(23, 26), FVector2D(13, 26), FVector2D(5, 13) };
			B.Prism(Cap, FVector::ZAxisVector, FVector::YAxisVector, FVector::XAxisVector, 0.0, W, ESurface::RoofTile);
			B.Box(FVector(0, 26, 15), FVector(W, 30, 21), ESurface::RoofTile, Faces::Bottom);
		}

		FKitPiece KyotoPiece(const TCHAR* Slot, const FVector& Size, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out;
			Out.Kit = TEXT("Kyoto");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Build = Build;
			return Out;
		}
	}

	TArray<FKitPiece> KyotoPieces()
	{
		TArray<FKitPiece> Pieces;
		FKitPiece Posts = KyotoPiece(TEXT("Post"), FVector(12, 280, 12), &Post);
		Posts.Pivot = FVector(6, 0, 6);
		Pieces.Add(MoveTemp(Posts));
		Pieces.Add(KyotoPiece(TEXT("NorenDoor"), FVector(182, 220, 6), &NorenDoor));
		Pieces.Add(KyotoPiece(TEXT("ShojiPanel"), FVector(91, 220, 4), &ShojiPanel));
		Pieces.Add(KyotoPiece(TEXT("KoshiWindow"), FVector(91, 280, 8), &KoshiWindow));
		FKitPiece Tile = KyotoPiece(TEXT("RoofTile"), FVector(91, 91, 6), &RoofTile);
		Tile.Up = FVector::YAxisVector;
		Pieces.Add(MoveTemp(Tile));
		Pieces.Add(KyotoPiece(TEXT("RidgeTile"), FVector(91, 30, 36), &RidgeTile));
		return Pieces;
	}
}
