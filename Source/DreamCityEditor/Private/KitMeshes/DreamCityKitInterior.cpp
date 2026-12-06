// Copyright DreamMoon. All Rights Reserved.

// The interior kit: what furnishes a shop's room, placeholders in the library's materials. What stands against a wall is
// modelled as a wall's piece is -- X along the wall, Y up it, Z out of it into the room, its back on the wall at Z = 0 -- and
// what stands free on the floor as a street's furniture is, X and Y over the floor and Z up; each fills the box its slot gives.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	// Named, not anonymous: the library's other kits model pieces of the same names, and a unity build sees them all.
	namespace InteriorMeshes
	{
		/** What a shelf is stocked with, in turn: card, ceramic and the two paints, so a row of wares is not one colour. */
		ESurface Ware(const int32 Index)
		{
			const ESurface Wares[] = { ESurface::Litter, ESurface::Ceramic, ESurface::PaintGreen, ESurface::Litter, ESurface::Paint };
			return Wares[Index % UE_ARRAY_COUNT(Wares)];
		}

		/** Sides corners round (X, Y), Radius out. */
		TArray<FVector2D> Ring(const double X, const double Y, const double Radius, const int32 Sides)
		{
			TArray<FVector2D> Corners;
			for (int32 Side = 0; Side < Sides; ++Side)
			{
				const double Angle = UE_DOUBLE_PI * 2.0 * Side / Sides;
				Corners.Add(FVector2D(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle)));
			}
			return Corners;
		}

		// ---------------------------------------------------------------- against a wall: X along it, Y up, Z out

		/** A cafe's counter against its back wall: a cabinet at the wall with a machine on it and a board behind two shelves up to
		 *  1.9 m, 60 cm behind the counter for the staff, and the counter, 110 cm high and 55 deep, its top over its front. */
		void Counter(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(240, 90, 45), ESurface::Wood);
			B.Box(FVector(0, 90, 0), FVector(240, 93, 47), ESurface::Trim, 0);
			B.Box(FVector(90, 93, 6), FVector(150, 135, 40), ESurface::Metal);
			B.Box(FVector(0, 93, 0), FVector(240, 190, 2), ESurface::Wood);
			for (const double Y : { 140.0, 170.0 })
			{
				B.Box(FVector(10, Y, 2), FVector(230, Y + 3, 25), ESurface::Wood);
			}
			B.Box(FVector(0, 0, 105), FVector(240, 100, 155), ESurface::Wood, Faces::Bottom);
			B.Box(FVector(0, 100, 100), FVector(240, 110, 160), ESurface::Trim, 0);
		}

		/** A cash desk: a low cabinet at the wall, the staff's room, and the desk, its till on top. */
		void Register(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(160, 80, 40), ESurface::Wood);
			B.Box(FVector(0, 0, 95), FVector(160, 95, 145), ESurface::Wood, Faces::Bottom);
			B.Box(FVector(0, 95, 90), FVector(160, 100, 150), ESurface::Trim, 0);
			B.Box(FVector(55, 100, 105), FVector(105, 105, 130), ESurface::Paint, 0);
		}

		/** Shelves against a wall: two sides, a back, a top and five shelves, each stocked with a row of wares. */
		void Shelf(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(3, 200, 45), ESurface::Wood);
			B.Box(FVector(117, 0, 0), FVector(120, 200, 45), ESurface::Wood);
			B.Box(FVector(3, 0, 0), FVector(117, 200, 2), ESurface::Wood);
			B.Box(FVector(3, 197, 2), FVector(117, 200, 45), ESurface::Wood);
			int32 Count = 0;
			for (const double Y : { 8.0, 46.0, 84.0, 122.0, 160.0 })
			{
				B.Box(FVector(3, Y, 2), FVector(117, Y + 3, 45), ESurface::Wood);
				for (int32 Column = 0; Column < 5; ++Column)
				{
					const double X = 6.0 + Column * 22.0;
					const double High = 18.0 + (Count % 3) * 6.0;
					B.Box(FVector(X, Y + 3, 8), FVector(X + 19, Y + 3 + High, 38), Ware(Count++));
				}
			}
		}

		/** A fridge: a white body, two glass doors lit from inside, their handles, and a kick plate. */
		void Fridge(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 210, 70), ESurface::Ceramic);
			B.Box(FVector(4, 12, 70), FVector(49, 204, 73), ESurface::Showcase, 0);
			B.Box(FVector(51, 12, 70), FVector(96, 204, 73), ESurface::Showcase, 0);
			B.Box(FVector(44, 90, 73), FVector(46, 130, 75), ESurface::Aluminium, 0);
			B.Box(FVector(54, 90, 73), FVector(56, 130, 75), ESurface::Aluminium, 0);
			B.Box(FVector(0, 0, 70), FVector(100, 10, 72), ESurface::Metal, 0);
		}

		/** A bar along the glass: a board on two brackets, 105 cm up. */
		void Ledge(FPieceBuilder& B)
		{
			B.Box(FVector(0, 100, 0), FVector(120, 105, 35), ESurface::Wood);
			B.Box(FVector(10, 0, 0), FVector(14, 100, 30), ESurface::Metal);
			B.Box(FVector(106, 0, 0), FVector(110, 100, 30), ESurface::Metal);
		}

		/** A bar stool: a round seat 75 cm up on four legs and a foot ring. */
		void Stool(FPieceBuilder& B)
		{
			B.Prism(Ring(20, 20, 20, 12), FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 70.0, 75.0, ESurface::Wood);
			for (const FVector2D Leg : { FVector2D(6, 6), FVector2D(31, 6), FVector2D(6, 31), FVector2D(31, 31) })
			{
				B.Box(FVector(Leg.X, 0, Leg.Y), FVector(Leg.X + 3, 70, Leg.Y + 3), ESurface::Paint, 0);
			}
			B.Box(FVector(6, 26, 6), FVector(34, 28, 34), ESurface::Paint, 0);
		}

		/** A wall's panel and the front's lining: a closed box a metre square and 2 cm thick, plaster or the walls' own. */
		void WallPanel(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 100, 2), ESurface::Plaster, 0);
		}

		void FrontLining(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 100, 2), ESurface::Wall, 0);
		}

		/** The staff's door, shut: a leaf in its frame and its handle. */
		void StaffDoor(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(6, 210, 4), ESurface::Trim, 0);
			B.Box(FVector(94, 0, 0), FVector(100, 210, 4), ESurface::Trim, 0);
			B.Box(FVector(6, 204, 0), FVector(94, 210, 4), ESurface::Trim, 0);
			B.Box(FVector(6, 0, 0), FVector(94, 204, 3), ESurface::Wood, 0);
			B.Box(FVector(82, 95, 3), FVector(90, 99, 4), ESurface::Metal, 0);
		}

		/** A floor's tile and a ceiling's, a metre square and a centimetre thick. */
		void Floor(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 100, 1), ESurface::Stone);
		}

		void Ceiling(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(100, 100, 1), ESurface::Plaster);
		}

		/** A lamp hanging from the ceiling, Z down from it: a cord, a shade and its glow. */
		void Pendant(FPieceBuilder& B)
		{
			B.Box(FVector(19, 19, 0), FVector(21, 21, 45), ESurface::Paint, 0);
			B.Prism(Ring(20, 20, 20, 12), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, 45.0, 62.0, ESurface::Metal);
			B.Box(FVector(13, 13, 62), FVector(27, 27, 70), ESurface::Lens, 0);
		}

		// ---------------------------------------------------------------- free on the floor: X and Y over it, Z up

		/** Shelving stocked both sides, its length along Y: a base, a spine and four shelves a side, each with its wares. */
		void Gondola(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(90, 120, 10), ESurface::Metal);
			B.Box(FVector(43, 0, 10), FVector(47, 120, 150), ESurface::Metal);
			int32 Count = 0;
			for (const double Z : { 10.0, 45.0, 80.0, 115.0 })
			{
				for (const double X0 : { 0.0, 47.0 })
				{
					B.Box(FVector(X0, 0, Z), FVector(X0 + 43, 120, Z + 3), ESurface::Wood, 0);
					for (int32 Row = 0; Row < 5; ++Row)
					{
						const double Y = 4.0 + Row * 23.0;
						const double High = 16.0 + (Count % 3) * 6.0;
						B.Box(FVector(X0 + 6, Y, Z + 3), FVector(X0 + 37, Y + 19, Z + 3 + High), Ware(Count++));
					}
				}
			}
		}

		/** A table: its top 75 cm up on legs at its corners, or for a small one a pedestal and its foot. */
		void Table2(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 72), FVector(70, 70, 75), ESurface::Wood, 0);
			B.Box(FVector(32, 32, 2), FVector(38, 38, 72), ESurface::Paint, 0);
			B.Box(FVector(20, 20, 0), FVector(50, 50, 2), ESurface::Paint);
		}

		void Table4(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 72), FVector(80, 120, 75), ESurface::Wood, 0);
			for (const FVector2D Leg : { FVector2D(4, 4), FVector2D(70, 4), FVector2D(4, 110), FVector2D(70, 110) })
			{
				B.Box(FVector(Leg.X, Leg.Y, 0), FVector(Leg.X + 6, Leg.Y + 6, 72), ESurface::Paint, 0);
			}
		}

		/** A chair facing Y: its seat 46 cm up, its back at its back, four legs. */
		void Chair(FPieceBuilder& B)
		{
			B.Box(FVector(0, 4, 43), FVector(45, 50, 46), ESurface::Wood, 0);
			B.Box(FVector(0, 0, 46), FVector(45, 4, 85), ESurface::Wood, 0);
			for (const FVector2D Leg : { FVector2D(1, 1), FVector2D(41, 1), FVector2D(1, 46), FVector2D(41, 46) })
			{
				B.Box(FVector(Leg.X, Leg.Y, 0), FVector(Leg.X + 3, Leg.Y + 3, 43), ESurface::Paint, 0);
			}
		}

		/** A rail of clothes along Y: two feet, two uprights, the rail and the clothes hung from it. */
		void Rack(FPieceBuilder& B)
		{
			for (const double Y : { 0.0, 114.0 })
			{
				B.Box(FVector(0, Y, 0), FVector(50, Y + 6, 3), ESurface::Metal);
				B.Box(FVector(23, Y + 1, 3), FVector(27, Y + 5, 160), ESurface::Metal, 0);
			}
			B.Box(FVector(24, 3, 150), FVector(26, 117, 153), ESurface::Aluminium, 0);
			for (int32 Hang = 0; Hang < 9; ++Hang)
			{
				const double Y = 10.0 + Hang * 11.0;
				B.Box(FVector(8, Y, 70), FVector(42, Y + 8, 148), Hang % 2 ? ESurface::Noren : ESurface::Litter, 0);
			}
		}

		/** A display table: a cabinet, its top and a few things on it. */
		void Display(FPieceBuilder& B)
		{
			B.Box(FVector(5, 5, 0), FVector(95, 95, 80), ESurface::Wood);
			B.Box(FVector(0, 0, 80), FVector(100, 100, 84), ESurface::Trim, 0);
			B.Box(FVector(15, 15, 84), FVector(40, 45, 90), ESurface::Litter);
			B.Box(FVector(55, 20, 84), FVector(85, 40, 89), ESurface::Ceramic);
			B.Box(FVector(30, 60, 84), FVector(70, 85, 88), ESurface::PaintGreen);
		}

		FKitPiece InteriorPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&), const bool bOnFloor = false)
		{
			FKitPiece Out;
			Out.Kit = TEXT("Interior");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Pivot = Pivot;
			if (bOnFloor)
			{
				Out.Up = FVector::YAxisVector;
			}
			Out.Build = Build;
			return Out;
		}
	}

	TArray<FKitPiece> InteriorPieces()
	{
		using InteriorMeshes::InteriorPiece;
		constexpr bool OnFloor = true;
		return {
			InteriorPiece(TEXT("Counter"), FVector(240, 190, 160), FVector(120, 0, 0), &InteriorMeshes::Counter),
			InteriorPiece(TEXT("Register"), FVector(160, 105, 150), FVector(80, 0, 0), &InteriorMeshes::Register),
			InteriorPiece(TEXT("Shelf"), FVector(120, 200, 45), FVector(60, 0, 0), &InteriorMeshes::Shelf),
			InteriorPiece(TEXT("Fridge"), FVector(100, 210, 75), FVector(50, 0, 0), &InteriorMeshes::Fridge),
			InteriorPiece(TEXT("Ledge"), FVector(120, 105, 35), FVector(60, 0, 0), &InteriorMeshes::Ledge),
			InteriorPiece(TEXT("Stool"), FVector(40, 75, 40), FVector(20, 0, 20), &InteriorMeshes::Stool),
			InteriorPiece(TEXT("WallPanel"), FVector(100, 100, 2), FVector::ZeroVector, &InteriorMeshes::WallPanel),
			InteriorPiece(TEXT("FrontLining"), FVector(100, 100, 2), FVector::ZeroVector, &InteriorMeshes::FrontLining),
			InteriorPiece(TEXT("StaffDoor"), FVector(100, 210, 4), FVector::ZeroVector, &InteriorMeshes::StaffDoor),
			InteriorPiece(TEXT("Floor"), FVector(100, 100, 1), FVector::ZeroVector, &InteriorMeshes::Floor),
			InteriorPiece(TEXT("Ceiling"), FVector(100, 100, 1), FVector::ZeroVector, &InteriorMeshes::Ceiling),
			InteriorPiece(TEXT("Pendant"), FVector(40, 40, 70), FVector(20, 20, 0), &InteriorMeshes::Pendant),
			InteriorPiece(TEXT("Gondola"), FVector(90, 120, 150), FVector(45, 60, 0), &InteriorMeshes::Gondola, OnFloor),
			InteriorPiece(TEXT("Table2"), FVector(70, 70, 75), FVector(35, 35, 0), &InteriorMeshes::Table2, OnFloor),
			InteriorPiece(TEXT("Table4"), FVector(80, 120, 75), FVector(40, 60, 0), &InteriorMeshes::Table4, OnFloor),
			InteriorPiece(TEXT("Chair"), FVector(45, 50, 85), FVector(22.5, 25, 0), &InteriorMeshes::Chair, OnFloor),
			InteriorPiece(TEXT("Rack"), FVector(50, 120, 160), FVector(25, 60, 0), &InteriorMeshes::Rack, OnFloor),
			InteriorPiece(TEXT("Display"), FVector(100, 100, 90), FVector(50, 50, 0), &InteriorMeshes::Display, OnFloor),
		};
	}
}
