// Copyright DreamMoon. All Rights Reserved.

// The medieval kit: a half-timbered town house's doorway, stone-footed walls and shop front, its timber-framed upper
// panels and plain clay tiles; a town wall's ashlar, merlons, arrow slits and gate arch; a church's lancet windows,
// buttresses and slates; a market cross; and a field's hedge, grain and orchard trees. Every piece fills the box its
// slot gives, in the slot's axes -- X along the face, Y up it, Z out of it -- so the grammars can stretch and tile them.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	// Named, not anonymous: the library's other kits model pieces of the same names, and a unity build sees them all.
	namespace MedievalMeshes
	{
		/** Half a post or rail, so two panels side by side make one whole timber. */
		constexpr double HalfPost = 7.0;

		/** How far timber stands out of the daub between it. */
		constexpr double DaubZ = 4.0;

		/** A flat rectangle of a face, out at Z. */
		void Plate(FPieceBuilder& B, const double X0, const double Y0, const double X1, const double Y1, const double Z, const ESurface Surface)
		{
			B.Polygon({ FVector(X0, Y0, Z), FVector(X1, Y0, Z), FVector(X1, Y1, Z), FVector(X0, Y1, Z) }, FVector::ZAxisVector, Surface);
		}

		/** A timber brace from one corner of a cell to the other, Width wide, standing out of the face to Depth. */
		void Brace(FPieceBuilder& B, const FVector2D& From, const FVector2D& To, const double Width, const double Depth)
		{
			const FVector2D Along = (To - From).GetSafeNormal();
			const FVector2D Across(-Along.Y, Along.X);
			const FVector2D Half = Across * Width * 0.5;
			const FVector2D Profile[] = { From - Half, To - Half, To + Half, From + Half };
			B.Prism(Profile, FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 0.0, Depth, ESurface::Wood);
		}

		/** The timber frame of a storey's panel: sill and head rails, half posts at both ends, and daub between. */
		void Frame(FPieceBuilder& B, const double W, const double H, const double D, const double Sill, const double Head)
		{
			B.Box(FVector(0, 0, 0), FVector(W, Sill, D), ESurface::Wood);
			B.Box(FVector(0, H - Head, 0), FVector(W, H, D), ESurface::Wood);
			B.Box(FVector(0, Sill, 0), FVector(HalfPost, H - Head, D), ESurface::Wood);
			B.Box(FVector(W - HalfPost, Sill, 0), FVector(W, H - Head, D), ESurface::Wood);
		}

		/** A doorway: a plank door in a timber frame, daub over its head beam. */
		void Door(FPieceBuilder& B)
		{
			constexpr double W = 120.0;
			constexpr double H = 300.0;
			constexpr double D = 15.0;
			B.Box(FVector(0, 0, 0), FVector(14, H, D), ESurface::Wood);
			B.Box(FVector(W - 14, 0, 0), FVector(W, H, D), ESurface::Wood);
			B.Box(FVector(14, 236, 0), FVector(W - 14, 258, D), ESurface::Wood);
			B.Box(FVector(14, 288, 0), FVector(W - 14, H, D), ESurface::Wood);
			Plate(B, 14, 258, W - 14, 288, DaubZ, ESurface::Plaster);
			// The door's planks, set back in the frame, and its strap hinges.
			Plate(B, 14, 0, W - 14, 236, 1.0, ESurface::Shadow);
			for (int32 Plank = 0; Plank < 4; ++Plank)
			{
				const double X0 = 15 + Plank * 22.5;
				B.Box(FVector(X0, 1, 1), FVector(X0 + 21.5, 235, 6), ESurface::Wood);
			}
			for (const double Y : { 40.0, 190.0 })
			{
				B.Box(FVector(18, Y, 6), FVector(80, Y + 6, 7.5), ESurface::Metal);
			}
		}

		/** A ground floor's wall: a rubble footing, a sill beam, and the frame and daub above. */
		void GroundWall(FPieceBuilder& B)
		{
			constexpr double W = 120.0;
			constexpr double H = 300.0;
			constexpr double D = 15.0;
			B.Box(FVector(0, 0, 0), FVector(W, 100, D), ESurface::Stone);
			B.Box(FVector(0, 100, 0), FVector(W, 114, D), ESurface::Wood);
			B.Box(FVector(0, 114, 0), FVector(HalfPost, 288, D), ESurface::Wood);
			B.Box(FVector(W - HalfPost, 114, 0), FVector(W, 288, D), ESurface::Wood);
			B.Box(FVector(0, 288, 0), FVector(W, H, D), ESurface::Wood);
			Plate(B, HalfPost, 114, W - HalfPost, 288, DaubZ, ESurface::Plaster);
			Brace(B, FVector2D(HalfPost, 114), FVector2D(W - HalfPost, 288), 12.0, 10.0);
		}

		/** A shop front: a wide opening over a footing, its lower shutter let down as a counter and the upper propped as
		 *  an awning. */
		void Shop(FPieceBuilder& B)
		{
			constexpr double W = 200.0;
			constexpr double H = 300.0;
			constexpr double D = 15.0;
			B.Box(FVector(0, 0, 0), FVector(W, 60, D), ESurface::Stone);
			B.Box(FVector(0, 60, 0), FVector(HalfPost, H, D), ESurface::Wood);
			B.Box(FVector(W - HalfPost, 60, 0), FVector(W, H, D), ESurface::Wood);
			B.Box(FVector(HalfPost, 226, 0), FVector(W - HalfPost, 248, D), ESurface::Wood);
			B.Box(FVector(HalfPost, 288, 0), FVector(W - HalfPost, H, D), ESurface::Wood);
			Plate(B, HalfPost, 248, W - HalfPost, 288, DaubZ, ESurface::Plaster);
			Plate(B, HalfPost, 60, W - HalfPost, 226, 1.0, ESurface::Shadow);
			// The counter and the awning, each a shutter of boards.
			B.Box(FVector(18, 60, 1), FVector(W - 18, 70, D), ESurface::Wood, 0);
			B.Box(FVector(18, 214, 1), FVector(W - 18, 224, D), ESurface::Wood, 0);
		}

		/** An upper storey's panel: rails and half posts, a middle rail, braces and daub. */
		void Panel(FPieceBuilder& B)
		{
			constexpr double W = 120.0;
			constexpr double H = 280.0;
			constexpr double D = 12.0;
			Frame(B, W, H, D, 14, 14);
			B.Box(FVector(HalfPost, 132, 0), FVector(W - HalfPost, 144, D), ESurface::Wood);
			Brace(B, FVector2D(HalfPost, 14), FVector2D(W - HalfPost, 132), 11.0, D - 2.0);
			Brace(B, FVector2D(HalfPost, 266), FVector2D(W - HalfPost, 144), 11.0, D - 2.0);
			Plate(B, HalfPost, 14, W - HalfPost, 266, DaubZ, ESurface::Plaster);
		}

		/** An upper storey's panel with a leaded window between its rails. */
		void PanelWindow(FPieceBuilder& B)
		{
			constexpr double W = 120.0;
			constexpr double H = 280.0;
			constexpr double D = 12.0;
			constexpr double X0 = 28.0;
			constexpr double X1 = 92.0;
			constexpr double Y0 = 112.0;
			constexpr double Y1 = 222.0;
			Frame(B, W, H, D, 14, 14);
			// Daub round the window, a sill and a head over it, the glass set back with a mullion and a transom.
			Plate(B, HalfPost, 14, W - HalfPost, Y0, DaubZ, ESurface::Plaster);
			Plate(B, HalfPost, Y1, W - HalfPost, H - 14, DaubZ, ESurface::Plaster);
			Plate(B, HalfPost, Y0, X0, Y1, DaubZ, ESurface::Plaster);
			Plate(B, X1, Y0, W - HalfPost, Y1, DaubZ, ESurface::Plaster);
			B.Box(FVector(X0 - 6, Y0 - 8, 0), FVector(X1 + 6, Y0, D), ESurface::Wood);
			B.Box(FVector(X0 - 6, Y1, 0), FVector(X1 + 6, Y1 + 8, D), ESurface::Wood);
			Plate(B, X0, Y0, X1, Y1, 2.0, ESurface::Glass);
			B.Box(FVector((X0 + X1) * 0.5 - 2, Y0, 2), FVector((X0 + X1) * 0.5 + 2, Y1, 6), ESurface::Wood);
			B.Box(FVector(X0, 172, 2), FVector(X1, 176, 6), ESurface::Wood);
		}

		/** Plain clay tiles, modelled lying down with X along the eave and Y up the slope: five courses, each tile's
		 *  lower edge standing proud of the one it laps, every other course offset by half a tile. */
		void RoofTile(FPieceBuilder& B)
		{
			constexpr double W = 100.0;
			constexpr int32 Courses = 5;
			constexpr double Course = W / Courses;
			constexpr double Tile = 25.0;
			B.Polygon({ FVector(0, 0, 0), FVector(W, 0, 0), FVector(W, W, 0), FVector(0, W, 0) }, -FVector::ZAxisVector, ESurface::ClayTile);
			for (int32 Row = 0; Row < Courses; ++Row)
			{
				const double Y0 = Row * Course;
				const double Offset = (Row % 2) ? Tile * 0.5 : 0.0;
				for (double X = -Offset; X < W; X += Tile)
				{
					const double X0 = FMath::Max(X, 0.0) + (X > 0 ? 0.6 : 0.0);
					const double X1 = FMath::Min(X + Tile, W) - (X + Tile < W ? 0.6 : 0.0);
					// A wedge, 6 cm at its lower edge and 2 cm where the next course laps it.
					const FVector2D Profile[] = { FVector2D(Y0, 0), FVector2D(Y0 + Course, 0), FVector2D(Y0 + Course, 2), FVector2D(Y0, 6) };
					B.Prism(Profile, FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, X0, X1, ESurface::ClayTile);
				}
			}
		}

		/** A run of dressed stone: two courses of blocks of three lengths, their joints a little recessed. */
		void Ashlar(FPieceBuilder& B)
		{
			constexpr double W = 300.0;
			constexpr double H = 100.0;
			constexpr double D = 20.0;
			constexpr double Joint = 1.2;
			Plate(B, 0, 0, W, H, D - 3.0, ESurface::Ashlar);
			const double Rows[2][4] = { { 0, 110, 190, 300 }, { 0, 60, 170, 300 } };
			for (int32 Row = 0; Row < 2; ++Row)
			{
				const double Y0 = Row * 50.0;
				for (int32 Block = 0; Block < 3; ++Block)
				{
					const double X0 = Rows[Row][Block];
					const double X1 = Rows[Row][Block + 1];
					B.Box(FVector(X0 + (X0 > 0 ? Joint : 0.0), Y0 + (Y0 > 0 ? Joint : 0.0), 0), FVector(X1 - (X1 < W ? Joint : 0.0), Y0 + 50.0 - (Y0 + 50.0 < H ? Joint : 0.0), D),
						ESurface::Ashlar);
				}
			}
		}

		/** A merlon and the crenel beside it, down to its low sill: built whole, since the grammar sets it into the wall's
		 *  top, where it is seen from the walk behind as well as from outside. */
		void Merlon(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(120, 160, 60), ESurface::Ashlar, 0);
			B.Box(FVector(120, 0, 0), FVector(200, 70, 60), ESurface::Ashlar, 0);
		}

		/** Stone with an arrow slit: a narrow dark slot with a wider foot. */
		void Slit(FPieceBuilder& B)
		{
			constexpr double W = 100.0;
			constexpr double H = 200.0;
			constexpr double D = 20.0;
			B.Box(FVector(0, 0, 0), FVector(42, H, D), ESurface::Ashlar);
			B.Box(FVector(58, 0, 0), FVector(W, H, D), ESurface::Ashlar);
			B.Box(FVector(42, 0, 0), FVector(58, 30, D), ESurface::Ashlar);
			B.Box(FVector(42, 170, 0), FVector(58, H, D), ESurface::Ashlar);
			Plate(B, 42, 30, 58, 170, 4.0, ESurface::Shadow);
			B.Box(FVector(32, 40, 4), FVector(42, 56, D), ESurface::Shadow, Faces::Back | Faces::Left);
			B.Box(FVector(58, 40, 4), FVector(68, 56, D), ESurface::Shadow, Faces::Back | Faces::Right);
		}

		/** A round arch over a gateway: two piers, the voussoirs' face and the arch's soffit. */
		void GateArch(FPieceBuilder& B)
		{
			constexpr double W = 600.0;
			constexpr double H = 600.0;
			constexpr double D = 60.0;
			constexpr double Pier = 80.0;
			constexpr double Spring = 330.0;
			constexpr int32 Segments = 16;
			const double Radius = (W - 2.0 * Pier) * 0.5;
			const FVector2D Centre(W * 0.5, Spring);
			B.Box(FVector(0, 0, 0), FVector(Pier, H, D), ESurface::Ashlar);
			B.Box(FVector(W - Pier, 0, 0), FVector(W, H, D), ESurface::Ashlar);
			for (int32 Index = 0; Index < Segments; ++Index)
			{
				const double A0 = UE_DOUBLE_PI * (1.0 - static_cast<double>(Index) / Segments);
				const double A1 = UE_DOUBLE_PI * (1.0 - static_cast<double>(Index + 1) / Segments);
				const FVector2D P0 = Centre + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * Radius;
				const FVector2D P1 = Centre + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * Radius;
				B.Polygon({ FVector(P0, D), FVector(P1, D), FVector(P1.X, H, D), FVector(P0.X, H, D) }, FVector::ZAxisVector, ESurface::Ashlar);
				B.Polygon({ FVector(P0, 0), FVector(P1, 0), FVector(P1, D), FVector(P0, D) }, FVector((Centre - (P0 + P1) * 0.5).GetSafeNormal(), 0.0), ESurface::Ashlar);
			}
			B.Polygon({ FVector(Pier, H, 0), FVector(W - Pier, H, 0), FVector(W - Pier, H, D), FVector(Pier, H, D) }, FVector::YAxisVector, ESurface::Ashlar);
		}

		/** A bay of a church's wall with a tall lancet: stone round a pointed opening, glass set back, a mullion. */
		void Lancet(FPieceBuilder& B)
		{
			constexpr double W = 300.0;
			constexpr double H = 900.0;
			constexpr double D = 30.0;
			constexpr double X0 = 90.0;
			constexpr double X1 = 210.0;
			constexpr double Sill = 120.0;
			constexpr double Spring = 640.0;
			constexpr int32 Segments = 8;
			const double Span = X1 - X0;
			B.Box(FVector(0, 0, 0), FVector(X0, H, D), ESurface::Ashlar);
			B.Box(FVector(X1, 0, 0), FVector(W, H, D), ESurface::Ashlar);
			B.Box(FVector(X0, 0, 0), FVector(X1, Sill, D), ESurface::Ashlar);
			// The pointed arch: each side an arc centred on the other side's springing, as wide as the opening.
			TArray<FVector2D> Arch;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const double Angle = UE_DOUBLE_PI / 3.0 * static_cast<double>(Index) / Segments;
				Arch.Add(FVector2D(X1 - Span * FMath::Cos(Angle), Spring + Span * FMath::Sin(Angle)));
			}
			for (int32 Index = Segments - 1; Index >= 0; --Index)
			{
				const double Angle = UE_DOUBLE_PI / 3.0 * static_cast<double>(Index) / Segments;
				Arch.Add(FVector2D(X0 + Span * FMath::Cos(Angle), Spring + Span * FMath::Sin(Angle)));
			}
			for (int32 Index = 0; Index + 1 < Arch.Num(); ++Index)
			{
				const FVector2D& P0 = Arch[Index];
				const FVector2D& P1 = Arch[Index + 1];
				B.Polygon({ FVector(P0, D), FVector(P1, D), FVector(P1.X, H, D), FVector(P0.X, H, D) }, FVector::ZAxisVector, ESurface::Ashlar);
			}
			B.Polygon({ FVector(X0, H, 0), FVector(X1, H, 0), FVector(X1, H, D), FVector(X0, H, D) }, FVector::YAxisVector, ESurface::Ashlar);
			// The glass: up the right side, over the arch from right to left, down the left.
			TArray<FVector> Glass = { FVector(X0, Sill, 8.0), FVector(X1, Sill, 8.0) };
			for (int32 Index = Arch.Num() - 1; Index >= 0; --Index)
			{
				Glass.Add(FVector(Arch[Index], 8.0));
			}
			B.Polygon(Glass, FVector::ZAxisVector, ESurface::Glass);
			B.Box(FVector((X0 + X1) * 0.5 - 4, Sill, 8), FVector((X0 + X1) * 0.5 + 4, Spring + Span * 0.6, 22), ESurface::Ashlar);
			B.Box(FVector(X0, 420, 8), FVector(X1, 428, 20), ESurface::Metal);
		}

		/** A buttress stepping back twice as it rises. */
		void Buttress(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(120, 330, 150), ESurface::Ashlar);
			B.Box(FVector(10, 330, 0), FVector(110, 640, 105), ESurface::Ashlar);
			B.Box(FVector(20, 640, 0), FVector(100, 900, 65), ESurface::Ashlar);
		}

		/** Slates, modelled lying down as the clay tiles are: four courses of thin slates, offset course by course. */
		void SlateTile(FPieceBuilder& B)
		{
			constexpr double W = 100.0;
			constexpr int32 Courses = 4;
			constexpr double Course = W / Courses;
			constexpr double Slate = 33.4;
			B.Polygon({ FVector(0, 0, 0), FVector(W, 0, 0), FVector(W, W, 0), FVector(0, W, 0) }, -FVector::ZAxisVector, ESurface::Slate);
			for (int32 Row = 0; Row < Courses; ++Row)
			{
				const double Y0 = Row * Course;
				const double Offset = (Row % 2) ? Slate * 0.5 : 0.0;
				for (double X = -Offset; X < W; X += Slate)
				{
					const double X0 = FMath::Max(X, 0.0) + (X > 0 ? 0.5 : 0.0);
					const double X1 = FMath::Min(X + Slate, W) - (X + Slate < W ? 0.5 : 0.0);
					const FVector2D Profile[] = { FVector2D(Y0, 0), FVector2D(Y0 + Course, 0), FVector2D(Y0 + Course, 1.5), FVector2D(Y0, 4) };
					B.Prism(Profile, FVector::YAxisVector, FVector::ZAxisVector, FVector::XAxisVector, X0, X1, ESurface::Slate);
				}
			}
		}

		/** A market cross, modelled lying on the ground with Z up: three steps, an eight-sided shaft and a stone cross. */
		void MarketCross(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(400, 400, 40), ESurface::Stone, Faces::Bottom);
			B.Box(FVector(60, 60, 40), FVector(340, 340, 80), ESurface::Stone, Faces::Bottom);
			B.Box(FVector(120, 120, 80), FVector(280, 280, 120), ESurface::Stone, Faces::Bottom);
			TArray<FVector2D> Shaft;
			for (int32 Side = 0; Side < 8; ++Side)
			{
				const double Angle = UE_DOUBLE_PI * 2.0 * (Side + 0.5) / 8.0;
				Shaft.Add(FVector2D(200.0 + 24.0 * FMath::Cos(Angle), 200.0 + 24.0 * FMath::Sin(Angle)));
			}
			B.Prism(Shaft, FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 120.0, 560.0, ESurface::Ashlar);
			B.Box(FVector(184, 184, 560), FVector(216, 216, 650), ESurface::Ashlar, 0);
			B.Box(FVector(152, 188, 596), FVector(248, 212, 620), ESurface::Ashlar, 0);
		}

		/** A clipped hedge, lumpy along its top. */
		void Hedge(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(200, 136, 150), ESurface::Hedge, Faces::Bottom);
			B.Box(FVector(8, 136, 12), FVector(92, 160, 138), ESurface::Hedge, Faces::Bottom);
			B.Box(FVector(104, 136, 6), FVector(194, 152, 144), ESurface::Hedge, Faces::Bottom);
		}

		/** Grain in rows, modelled lying on the ground with Z up: eight ridges running up the field. */
		void Crop(FPieceBuilder& B)
		{
			constexpr double W = 400.0;
			constexpr int32 Rows = 8;
			const double Row = W / Rows;
			for (int32 Index = 0; Index < Rows; ++Index)
			{
				const double X0 = Index * Row;
				const FVector2D Profile[] = { FVector2D(X0, 0), FVector2D(X0 + Row, 0), FVector2D(X0 + Row * 0.7, 50), FVector2D(X0 + Row * 0.3, 50) };
				B.Prism(Profile, FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 0.0, W, ESurface::Crop);
			}
		}

		/** An orchard tree, modelled lying on the ground with Z up: a trunk and two tiers of an eight-sided crown. */
		void Tree(FPieceBuilder& B)
		{
			B.Box(FVector(282, 282, 0), FVector(318, 318, 260), ESurface::Wood, Faces::Bottom);
			const auto Crown = [&B](const double Radius, const double From, const double To)
			{
				TArray<FVector2D> Ring;
				for (int32 Side = 0; Side < 8; ++Side)
				{
					const double Angle = UE_DOUBLE_PI * 2.0 * Side / 8.0;
					Ring.Add(FVector2D(300.0 + Radius * FMath::Cos(Angle), 300.0 + Radius * FMath::Sin(Angle)));
				}
				B.Prism(Ring, FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, From, To, ESurface::Hedge);
			};
			Crown(300.0, 220.0, 500.0);
			Crown(180.0, 500.0, 650.0);
		}

		FKitPiece MedievalPiece(const TCHAR* Slot, const FVector& Size, void (*Build)(FPieceBuilder&), const bool bLyingDown = false)
		{
			FKitPiece Out;
			Out.Kit = TEXT("Medieval");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Build = Build;
			if (bLyingDown)
			{
				Out.Up = FVector::YAxisVector;
			}
			return Out;
		}
	}

	TArray<FKitPiece> MedievalPieces()
	{
		using MedievalMeshes::MedievalPiece;
		return {
			MedievalPiece(TEXT("Door"), FVector(120, 300, 15), &MedievalMeshes::Door),
			MedievalPiece(TEXT("GroundWall"), FVector(120, 300, 15), &MedievalMeshes::GroundWall),
			MedievalPiece(TEXT("Shop"), FVector(200, 300, 15), &MedievalMeshes::Shop),
			MedievalPiece(TEXT("Panel"), FVector(120, 280, 12), &MedievalMeshes::Panel),
			MedievalPiece(TEXT("PanelWindow"), FVector(120, 280, 12), &MedievalMeshes::PanelWindow),
			MedievalPiece(TEXT("RoofTile"), FVector(100, 100, 6), &MedievalMeshes::RoofTile, true),
			MedievalPiece(TEXT("Ashlar"), FVector(300, 100, 20), &MedievalMeshes::Ashlar),
			MedievalPiece(TEXT("Merlon"), FVector(200, 160, 60), &MedievalMeshes::Merlon),
			MedievalPiece(TEXT("Slit"), FVector(100, 200, 20), &MedievalMeshes::Slit),
			MedievalPiece(TEXT("GateArch"), FVector(600, 600, 60), &MedievalMeshes::GateArch),
			MedievalPiece(TEXT("Lancet"), FVector(300, 900, 30), &MedievalMeshes::Lancet),
			MedievalPiece(TEXT("Buttress"), FVector(120, 900, 150), &MedievalMeshes::Buttress),
			MedievalPiece(TEXT("SlateTile"), FVector(100, 100, 4), &MedievalMeshes::SlateTile, true),
			MedievalPiece(TEXT("MarketCross"), FVector(400, 400, 650), &MedievalMeshes::MarketCross, true),
			MedievalPiece(TEXT("Hedge"), FVector(200, 160, 150), &MedievalMeshes::Hedge),
			MedievalPiece(TEXT("Crop"), FVector(400, 400, 50), &MedievalMeshes::Crop, true),
			MedievalPiece(TEXT("Tree"), FVector(600, 600, 650), &MedievalMeshes::Tree, true),
		};
	}
}
