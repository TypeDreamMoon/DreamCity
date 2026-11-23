// Copyright DreamMoon. All Rights Reserved.

// The tower kit: a stone tower whose walls stand 20 cm out from the mass, glazed at the foot and punched with framed
// windows above, corner piers with quoins, a cornice and a parapet. Every piece is modelled in its slot's axes, X along
// the face, Y up, Z out, inside the box its .dck slot gives; pieces of one level line up on the wall plane, so a level
// reads as one wall whatever the grammar picks.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	namespace
	{
		/** Where a bay's wall face stands, out from the mass. */
		constexpr double WallZ = 20.0;
		/** Where its glass stands, back in the opening. */
		constexpr double GlassZ = 6.0;
		/** Window frame members: their width, and how far they stand off the glass. */
		constexpr double FrameWidth = 5.0;
		constexpr double FrameDepth = 4.0;
		/** A belt course over the shop fronts, along the bottom of the first level. */
		constexpr double BeltZ = 26.0;

		/** A window bay: a wall with one opening, glazed and framed. */
		struct FBay
		{
			double Width = 300.0;
			double Height = 360.0;
			/** The opening: X from Left to Right, Y from Bottom to Top. */
			double Left = 40.0;
			double Right = 260.0;
			double Bottom = 90.0;
			double Top = 300.0;
			/** Panes side by side. */
			int32 Panes = 2;
			/** A transom's height, 0 for none. */
			double Transom = 0.0;
			/** A belt course this tall along the bottom, 0 for none. */
			double Belt = 0.0;
			bool bSill = true;
			/** A moulding over the opening. */
			bool bHead = false;
			/** A flat frame round the opening. */
			bool bSurround = false;
			/** A dark panel under the sill. */
			bool bSpandrelPanel = false;
		};

		/** Glass in an opening, with its frame, mullions between Panes panes and an optional transom. */
		void Glazing(FPieceBuilder& B, const double X0, const double X1, const double Y0, const double Y1, const int32 Panes, const double Transom, const double Z)
		{
			B.Polygon({ FVector(X0, Y0, Z), FVector(X1, Y0, Z), FVector(X1, Y1, Z), FVector(X0, Y1, Z) }, FVector::ZAxisVector, ESurface::Glass);
			const double F = FrameWidth;
			const double Front = Z + FrameDepth;
			B.Box(FVector(X0, Y0, Z), FVector(X0 + F, Y1, Front), ESurface::Metal);
			B.Box(FVector(X1 - F, Y0, Z), FVector(X1, Y1, Front), ESurface::Metal);
			B.Box(FVector(X0 + F, Y0, Z), FVector(X1 - F, Y0 + F, Front), ESurface::Metal);
			B.Box(FVector(X0 + F, Y1 - F, Z), FVector(X1 - F, Y1, Front), ESurface::Metal);
			const bool bTransom = Transom > Y0 + F && Transom < Y1 - F;
			if (bTransom)
			{
				B.Box(FVector(X0 + F, Transom - F * 0.5, Z), FVector(X1 - F, Transom + F * 0.5, Front), ESurface::Metal);
			}
			for (int32 Pane = 1; Pane < Panes; ++Pane)
			{
				const double X = FMath::Lerp(X0, X1, static_cast<double>(Pane) / Panes);
				if (bTransom)
				{
					B.Box(FVector(X - F * 0.5, Y0 + F, Z), FVector(X + F * 0.5, Transom - F * 0.5, Front), ESurface::Metal);
					B.Box(FVector(X - F * 0.5, Transom + F * 0.5, Z), FVector(X + F * 0.5, Y1 - F, Front), ESurface::Metal);
				}
				else
				{
					B.Box(FVector(X - F * 0.5, Y0 + F, Z), FVector(X + F * 0.5, Y1 - F, Front), ESurface::Metal);
				}
			}
		}

		void Bay(FPieceBuilder& B, const FBay& Bay)
		{
			const double W = Bay.Width;
			const double H = Bay.Height;
			const double X0 = Bay.Left;
			const double X1 = Bay.Right;
			const double Y0 = Bay.Bottom;
			const double Y1 = Bay.Top;
			const double Base = Bay.Belt;

			// The wall round the opening; the boxes' inner sides are its reveals.
			if (Base > 0.0)
			{
				B.Box(FVector(0, 0, 0), FVector(W, Base, BeltZ), ESurface::Trim);
			}
			B.Box(FVector(0, Base, 0), FVector(X0, H, WallZ), ESurface::Wall);
			B.Box(FVector(X1, Base, 0), FVector(W, H, WallZ), ESurface::Wall);
			B.Box(FVector(X0, Base, 0), FVector(X1, Y0, WallZ), ESurface::Wall);
			B.Box(FVector(X0, Y1, 0), FVector(X1, H, WallZ), ESurface::Wall);

			Glazing(B, X0, X1, Y0, Y1, Bay.Panes, Bay.Transom, GlassZ);

			if (Bay.bSill)
			{
				B.Box(FVector(X0 - 8, Y0 - 6, WallZ), FVector(X1 + 8, Y0, 30), ESurface::Trim);
			}
			if (Bay.bHead)
			{
				B.Box(FVector(X0 - 10, Y1, WallZ), FVector(X1 + 10, Y1 + 14, 26), ESurface::Trim);
				B.Box(FVector(X0 - 14, Y1 + 14, WallZ), FVector(X1 + 14, Y1 + 20, 29), ESurface::Trim);
			}
			if (Bay.bSurround)
			{
				B.Box(FVector(X0 - 10, Y0, WallZ), FVector(X0, Y1 + 10, 23), ESurface::Trim);
				B.Box(FVector(X1, Y0, WallZ), FVector(X1 + 10, Y1 + 10, 23), ESurface::Trim);
				B.Box(FVector(X0, Y1, WallZ), FVector(X1, Y1 + 10, 23), ESurface::Trim);
			}
			if (Bay.bSpandrelPanel)
			{
				const double PanelTop = Y0 - (Bay.bSill ? 14.0 : 8.0);
				const double PanelBottom = Base + 15.0;
				if (PanelTop - PanelBottom > 10.0)
				{
					B.Box(FVector(X0 + 5, PanelBottom, WallZ), FVector(X1 - 5, PanelTop, WallZ + 1.5), ESurface::Metal);
				}
			}
		}

		/**
		 * An outer corner: a pier with quoins on the side at X = 0, the building's corner, and a strip of wall back to the
		 * bays. The grammar mirrors it at a face's far end, so the quoins stand at both corners; where two faces meet, the
		 * piers' ends close the corner between them.
		 */
		void Corner(FPieceBuilder& B, const double H, const double Belt)
		{
			constexpr double Pier = 45.0;
			B.Box(FVector(0, 0, 0), FVector(Pier, H, 36), ESurface::Wall);
			const int32 Courses = FMath::Max(1, FMath::RoundToInt(H / 45.0));
			const double Course = H / Courses;
			for (int32 Index = 0; Index < Courses; ++Index)
			{
				const double Length = Index % 2 == 0 ? Pier : 30.0;
				B.Box(FVector(0, Index * Course + 2, 36), FVector(Length, (Index + 1) * Course - 2, 40), ESurface::Trim);
			}
			if (Belt > 0.0)
			{
				B.Box(FVector(Pier, 0, 0), FVector(60, Belt, BeltZ), ESurface::Trim);
			}
			B.Box(FVector(Pier, Belt, 0), FVector(60, H, WallZ), ESurface::Wall);
		}

		/** The ground floor's corner: a rusticated stone pier on a plinth, flush with the shop fronts' piers beside it. */
		void GroundCorner(FPieceBuilder& B)
		{
			constexpr double H = 480.0;
			constexpr double Plinth = 40.0;
			constexpr double Pier = 50.0;
			B.Box(FVector(0, 0, 0), FVector(Pier, Plinth, 40), ESurface::Stone);
			B.Box(FVector(0, Plinth, 0), FVector(Pier, H, 36), ESurface::Stone);
			constexpr int32 Courses = 8;
			const double Course = (H - Plinth) / Courses;
			for (int32 Index = 0; Index < Courses; ++Index)
			{
				const double Y = Plinth + Index * Course;
				B.Box(FVector(0, Y + 1.5, 36), FVector(Pier, Y + Course - 1.5, 40), ESurface::Stone);
			}
			B.Box(FVector(Pier, 0, 0), FVector(60, H, 30), ESurface::Stone);
		}

		/** A shop front: stone piers and plinth, a kick plate, a tall glazed opening and a band for a sign above it. */
		void ShopFront(FPieceBuilder& B)
		{
			constexpr double W = 300.0;
			constexpr double D = 30.0;
			B.Box(FVector(0, 0, 0), FVector(W, 30, D), ESurface::Stone);
			B.Box(FVector(0, 30, 0), FVector(25, 390, D), ESurface::Stone);
			B.Box(FVector(W - 25, 30, 0), FVector(W, 390, D), ESurface::Stone);
			B.Box(FVector(0, 390, 0), FVector(W, 402, D), ESurface::Stone);
			B.Box(FVector(0, 402, 0), FVector(W, 462, 22), ESurface::Metal);
			B.Box(FVector(0, 462, 0), FVector(W, 480, D), ESurface::Stone);
			B.Box(FVector(25, 30, 0), FVector(W - 25, 70, 12), ESurface::Metal);
			Glazing(B, 25, W - 25, 70, 390, 2, 300, 8);
		}

		/**
		 * A shop front's roller shutter, 3 m across and 3.8 m high, hung from its top (its pivot, where the slats roll up to): its
		 * box under the top, 30 cm deep, and the guides it runs down either side, in a plain metal that stays; and between them
		 * the slats, 7.5 cm each with a groove between, a little behind the guides' faces, and their bottom bar, in the shutter's
		 * steel, drawn up into the box as the shop opens (Life.md, Shutters).
		 */
		void Shutter(FPieceBuilder& B)
		{
			constexpr double W = 300.0;
			constexpr double H = 380.0;
			constexpr double Box = 30.0;
			B.Box(FVector(18, H - Box, 12), FVector(W - 18, H, 30), ESurface::Metal);
			B.Box(FVector(0, 0, 0), FVector(22, H - Box, 30), ESurface::Metal);
			B.Box(FVector(W - 22, 0, 0), FVector(W, H - Box, 30), ESurface::Metal);
			for (double Y = 8.0; Y < H - Box; Y += 7.5)
			{
				B.Box(FVector(22, Y, 24), FVector(W - 22, FMath::Min(Y + 7.0, H - Box), 27), ESurface::Shutter);
			}
			B.Box(FVector(22, 0, 23), FVector(W - 22, 8, 28), ESurface::Shutter);
		}

		/**
		 * A shop front's blank twin, for a ground floor with no shop: its stone piers, plinth and sign band, a wall where its glass
		 * would be, and on the wall two posters' frames side by side, 112 cm wide and 165 cm high from 80 cm up -- a 4-sheet
		 * poster, 101.6 cm by 152.4 cm, shows in each, where the tower's grammar marks them point("ad"), 63 cm either side of
		 * the middle, 162.5 cm up and 27 cm out.
		 */
		void PosterWall(FPieceBuilder& B)
		{
			constexpr double W = 300.0;
			constexpr double D = 30.0;
			B.Box(FVector(0, 0, 0), FVector(W, 30, D), ESurface::Stone);
			B.Box(FVector(0, 30, 0), FVector(25, 390, D), ESurface::Stone);
			B.Box(FVector(W - 25, 30, 0), FVector(W, 390, D), ESurface::Stone);
			B.Box(FVector(25, 30, 0), FVector(W - 25, 390, 24), ESurface::Wall);
			B.Box(FVector(0, 390, 0), FVector(W, 402, D), ESurface::Stone);
			B.Box(FVector(0, 402, 0), FVector(W, 462, 22), ESurface::Metal);
			B.Box(FVector(0, 462, 0), FVector(W, 480, D), ESurface::Stone);
			for (const double X0 : { 31.0, 157.0 })
			{
				B.Box(FVector(X0, 80, 24), FVector(X0 + 112, 245, 27), ESurface::Aluminium, 0);
			}
		}

		/**
		 * A billboard on a roof, a 48-sheet's: a board 640 cm wide and 320 cm high from 3 m up on two steel legs, its face to -Y
		 * 110 cm back from its front, a walkway along its foot, and two lamps out in front on arms over the walkway's rail,
		 * lighting it. A 6.1 m by 3.05 m picture shows on its face, where the tower's grammar marks it point("ad"), 460 cm up.
		 */
		void Billboard(FPieceBuilder& B)
		{
			constexpr double W = 640.0;
			for (const double X : { 140.0, 480.0 })
			{
				B.Box(FVector(X, 130, 0), FVector(X + 20, 150, 600), ESurface::Metal);
			}
			B.Box(FVector(0, 110, 300), FVector(W, 130, 620), ESurface::Metal);
			B.Box(FVector(0, 70, 280), FVector(W, 130, 290), ESurface::Metal);
			B.Box(FVector(0, 70, 290), FVector(W, 74, 380), ESurface::Metal, 0);
			for (const double X : { 160.0, 480.0 })
			{
				B.Box(FVector(X - 2, 70, 380), FVector(X + 2, 74, 410), ESurface::Metal, 0);
				B.Box(FVector(X - 2, 10, 406), FVector(X + 2, 74, 410), ESurface::Metal, 0);
				B.Box(FVector(X - 14, 0, 396), FVector(X + 14, 20, 406), ESurface::Lens, 0);
			}
		}

		void Pilaster(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(40, 24, 35), ESurface::Trim);
			B.Box(FVector(0, 24, 0), FVector(4, 330, WallZ), ESurface::Wall);
			B.Box(FVector(4, 24, 0), FVector(36, 330, 32), ESurface::Wall);
			B.Box(FVector(36, 24, 0), FVector(40, 330, WallZ), ESurface::Wall);
			B.Box(FVector(0, 330, 0), FVector(40, 345, 33), ESurface::Trim);
			B.Box(FVector(0, 345, 0), FVector(40, 360, 35), ESurface::Trim);
		}

		/** The cornice: an architrave, a plain frieze, mouldings stepping out to modillions under a deep corona. */
		void Cornice(FPieceBuilder& B)
		{
			constexpr double W = 250.0;
			B.Box(FVector(0, 0, 0), FVector(W, 24, 26), ESurface::Trim);
			B.Box(FVector(0, 24, 0), FVector(W, 160, WallZ), ESurface::Wall);
			B.Box(FVector(0, 160, 0), FVector(W, 180, 28), ESurface::Trim);
			B.Box(FVector(0, 180, 0), FVector(W, 230, 36), ESurface::Trim);
			constexpr int32 Modillions = 8;
			for (int32 Index = 0; Index < Modillions; ++Index)
			{
				const double X = (Index + 0.5) * W / Modillions;
				B.Box(FVector(X - 6, 200, 36), FVector(X + 6, 230, 54), ESurface::Trim);
			}
			B.Box(FVector(0, 230, 0), FVector(W, 284, 60), ESurface::Trim);
			B.Box(FVector(0, 284, 0), FVector(W, 300, 56), ESurface::Metal);
		}

		/** The parapet: a wall with a sunk panel under a coping. The roof lies below its top, so its back is seen from the
		 *  roof and is modelled; its foot stands on the cornice. */
		void Parapet(FPieceBuilder& B)
		{
			constexpr double W = 200.0;
			B.Box(FVector(0, 0, 0), FVector(W, 96, WallZ), ESurface::Wall, Faces::Bottom);
			B.Box(FVector(14, 22, WallZ), FVector(W - 14, 78, 22), ESurface::Trim);
			B.Box(FVector(0, 96, 0), FVector(W, 108, 23), ESurface::Trim, Faces::Bottom);
			B.Box(FVector(0, 108, 0), FVector(W, 120, 25), ESurface::Metal, Faces::Bottom);
		}

		/** A flat roof's tile, modelled lying down: sixteen pavers on a bed, with open joints. */
		void RoofDeck(FPieceBuilder& B)
		{
			constexpr double W = 400.0;
			constexpr int32 Pavers = 4;
			constexpr double Paver = W / Pavers;
			B.Box(FVector(0, 0, 0), FVector(W, W, 3), ESurface::Stone);
			for (int32 Row = 0; Row < Pavers; ++Row)
			{
				for (int32 Column = 0; Column < Pavers; ++Column)
				{
					B.Box(FVector(Column * Paver + 1.5, Row * Paver + 1.5, 3), FVector((Column + 1) * Paver - 1.5, (Row + 1) * Paver - 1.5, 10), ESurface::Roof);
				}
			}
		}

		/** Corners of a circle round (X, Y) of Radius in the roof's plane, Sides of them, counter-clockwise. */
		TArray<FVector2D> Circle(const double X, const double Y, const double Radius, const int32 Sides)
		{
			TArray<FVector2D> Out;
			for (int32 Index = 0; Index < Sides; ++Index)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Index / Sides;
				Out.Emplace(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle));
			}
			return Out;
		}

		// What stands on a flat roof, modelled standing on it: X and Y across the roof, Z up from the deck.

		/** The housing over the stair and the lift: a rendered box under an overhanging slab, a steel door, a louvre. */
		void RoofHousing(FPieceBuilder& B)
		{
			constexpr double W = 420.0;
			constexpr double D = 320.0;
			B.Box(FVector(10, 10, 0), FVector(W - 10, D - 10, 340), ESurface::Wall);
			B.Box(FVector(0, 0, 340), FVector(W, D, 362), ESurface::Trim, 0);
			B.Box(FVector(20, 20, 362), FVector(W - 20, D - 20, 380), ESurface::Metal);
			// The door, in the face along X at Y = 10, and its frame; Bottom and Top are the faces across Y, Back the one
			// on the deck.
			B.Box(FVector(150, 4, 0), FVector(250, 10, 225), ESurface::Metal, Faces::Top | Faces::Back);
			B.Box(FVector(142, 2, 225), FVector(258, 10, 236), ESurface::Trim, Faces::Top);
			// The louvre, in the end face at X = W - 10.
			for (int32 Slat = 0; Slat < 6; ++Slat)
			{
				const double Z = 200 + Slat * 18;
				B.Box(FVector(W - 10, 110, Z), FVector(W - 4, D - 110, Z + 8), ESurface::Shadow, Faces::Left);
			}
		}

		/** A New York water tank: a timber barrel bound with steel hoops under a conical lid, on a steel stand. */
		void WaterTank(FPieceBuilder& B)
		{
			constexpr double C = 160.0;
			constexpr double Radius = 140.0;
			constexpr double Stand = 240.0;
			constexpr double Rim = Stand + 380.0;
			constexpr int32 Sides = 16;
			const FVector X = FVector::XAxisVector;
			const FVector Y = FVector::YAxisVector;
			const FVector Z = FVector::ZAxisVector;
			// Four legs braced at the top, and the deck the barrel stands on.
			for (const FVector2D& Leg : { FVector2D(C - 110, C - 110), FVector2D(C + 110, C - 110), FVector2D(C + 110, C + 110), FVector2D(C - 110, C + 110) })
			{
				B.Box(FVector(Leg.X - 8, Leg.Y - 8, 0), FVector(Leg.X + 8, Leg.Y + 8, Stand), ESurface::Metal, 0);
			}
			B.Box(FVector(C - 118, C - 118, Stand - 30), FVector(C + 118, C + 118, Stand), ESurface::Metal, 0);
			B.Prism(Circle(C, C, Radius, Sides), X, Y, Z, Stand, Rim, ESurface::Wood);
			for (const double Hoop : { Stand + 50.0, Stand + 150.0, Stand + 250.0, Stand + 350.0 })
			{
				B.Prism(Circle(C, C, Radius + 3, Sides), X, Y, Z, Hoop, Hoop + 6, ESurface::Metal);
			}
			// The lid: a shallow cone over the rim, its eave out to the box's edge, rising to a finial.
			const TArray<FVector2D> Eave = Circle(C, C, C, Sides);
			const FVector Apex(C, C, Rim + 110);
			for (int32 Index = 0; Index < Sides; ++Index)
			{
				const FVector A(Eave[Index], Rim - 6);
				const FVector D(Eave[(Index + 1) % Sides], Rim - 6);
				const FVector Out = FVector::CrossProduct(D - A, Apex - A);
				B.Polygon({ A, D, Apex }, Out.Z >= 0 ? Out : -Out, ESurface::Wood);
			}
			B.Box(FVector(C - 6, C - 6, Rim + 105), FVector(C + 6, C + 6, Rim + 140), ESurface::Metal, 0);
		}

		/** A rooftop air handler: a steel cabinet with grilles down its long sides and two fans on top. */
		void RoofUnit(FPieceBuilder& B)
		{
			constexpr double W = 240.0;
			constexpr double D = 140.0;
			constexpr double H = 130.0;
			B.Box(FVector(0, 6, 0), FVector(W, D - 6, H), ESurface::Metal);
			B.Box(FVector(20, 0, 20), FVector(W - 20, 6, H - 20), ESurface::Shadow, Faces::Top);
			B.Box(FVector(20, D - 6, 20), FVector(W - 20, D, H - 20), ESurface::Shadow, Faces::Bottom);
			for (const double X : { 65.0, 175.0 })
			{
				B.Prism(Circle(X, D * 0.5, 48, 12), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, H, H + 12, ESurface::Metal);
				B.Prism(Circle(X, D * 0.5, 40, 12), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, H + 12, H + 14, ESurface::Shadow);
				B.Box(FVector(X - 44, D * 0.5 - 2, H + 14), FVector(X + 44, D * 0.5 + 2, H + 20), ESurface::Metal, 0);
			}
		}

		FKitPiece TowerPiece(const TCHAR* Slot, const FVector& Size, TFunction<void(FPieceBuilder&)> Build)
		{
			FKitPiece Out;
			Out.Kit = TEXT("Tower");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Build = MoveTemp(Build);
			return Out;
		}

		FKitPiece BayPiece(const TCHAR* Slot, const FBay& Spec)
		{
			return TowerPiece(Slot, FVector(Spec.Width, Spec.Height, 30), [Spec](FPieceBuilder& B) { Bay(B, Spec); });
		}

		FKitPiece CornerPiece(const TCHAR* Slot, const double Height, const double Belt = 0.0)
		{
			return TowerPiece(Slot, FVector(60, Height, 40), [Height, Belt](FPieceBuilder& B) { Corner(B, Height, Belt); });
		}

		/** A bay of Width x Height with its opening; the rest of FBay as it is. */
		FBay Spec(const double Width, const double Height, const double Left, const double Right, const double Bottom, const double Top, const int32 Panes)
		{
			FBay Out;
			Out.Width = Width;
			Out.Height = Height;
			Out.Left = Left;
			Out.Right = Right;
			Out.Bottom = Bottom;
			Out.Top = Top;
			Out.Panes = Panes;
			return Out;
		}
	}

	TArray<FKitPiece> TowerPieces()
	{
		TArray<FKitPiece> Pieces;

		// The ground floor: shop fronts between stone corners.
		Pieces.Add(TowerPiece(TEXT("L00_CornerEx"), FVector(60, 480, 40), &GroundCorner));
		Pieces.Add(TowerPiece(TEXT("L00_Foundation_02"), FVector(300, 480, 30), &ShopFront));
		Pieces.Add(TowerPiece(TEXT("L00_Posters"), FVector(300, 480, 30), &PosterWall));
		{
			FKitPiece Shutters = TowerPiece(TEXT("Shutter"), FVector(300, 380, 30), &Shutter);
			Shutters.Pivot = FVector(0, 380, 0);
			Pieces.Add(MoveTemp(Shutters));
		}

		// The first level: a belt course over the shops, tall windows with transoms.
		{
			FBay Small = Spec(150, 420, 35, 115, 110, 330, 1);
			Small.Belt = 30;
			Small.Transom = 280;
			Small.bHead = true;
			FBay Wide = Spec(300, 420, 30, 270, 110, 330, 3);
			Wide.Belt = 30;
			Wide.Transom = 280;
			Wide.bHead = true;
			Pieces.Add(CornerPiece(TEXT("L01_CornerEx"), 420, 30));
			Pieces.Add(BayPiece(TEXT("L01_WindowSmall_01"), Small));
			Pieces.Add(BayPiece(TEXT("L01_Window_01"), Wide));
		}

		// Windows between pilasters, with heads.
		{
			FBay Window = Spec(300, 360, 45, 255, 80, 290, 2);
			Window.bHead = true;
			Pieces.Add(TowerPiece(TEXT("L02_Pilaster"), FVector(40, 360, 35), &Pilaster));
			Pieces.Add(CornerPiece(TEXT("L02_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L02_Window_01"), Window));
		}

		// Single and triple windows in flat surrounds, with transoms.
		{
			FBay Single = Spec(300, 360, 45, 255, 80, 290, 2);
			Single.Transom = 240;
			Single.bSurround = true;
			FBay Triple = Spec(450, 360, 45, 405, 80, 290, 3);
			Triple.Transom = 240;
			Triple.bSurround = true;
			Pieces.Add(CornerPiece(TEXT("L03_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L03_Window_01"), Single));
			Pieces.Add(BayPiece(TEXT("L03_Window_02"), Triple));
		}

		// Three panes over a dark spandrel.
		{
			FBay Window = Spec(300, 360, 40, 260, 90, 300, 3);
			Window.bSpandrelPanel = true;
			Pieces.Add(CornerPiece(TEXT("L04_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L04_Window_01"), Window));
		}

		// Wide and narrow windows with heads.
		{
			FBay Wide = Spec(300, 360, 45, 255, 90, 300, 2);
			Wide.bHead = true;
			FBay Narrow = Spec(200, 360, 40, 160, 90, 300, 1);
			Narrow.Transom = 250;
			Narrow.bHead = true;
			Pieces.Add(CornerPiece(TEXT("L05_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L05_Window_01"), Wide));
			Pieces.Add(BayPiece(TEXT("L05_Window_02"), Narrow));
		}

		// The level that repeats up the shaft: two panes over a dark spandrel.
		{
			FBay Window = Spec(300, 360, 40, 260, 90, 300, 2);
			Window.bSpandrelPanel = true;
			Pieces.Add(CornerPiece(TEXT("L06_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L06_Window_01"), Window));
		}

		{
			FBay Window = Spec(300, 360, 45, 255, 85, 295, 2);
			Window.Transom = 245;
			Window.bSurround = true;
			Pieces.Add(CornerPiece(TEXT("L07_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L07_Window_01"), Window));
		}

		{
			FBay Window = Spec(300, 360, 40, 260, 90, 300, 3);
			Window.bHead = true;
			Pieces.Add(CornerPiece(TEXT("L08_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L08_Window_01"), Window));
		}

		// The upper level that repeats under the cornice.
		{
			FBay Window = Spec(300, 360, 40, 260, 90, 300, 2);
			Window.Transom = 250;
			Window.bSpandrelPanel = true;
			Pieces.Add(CornerPiece(TEXT("L09_CornerEx"), 360));
			Pieces.Add(BayPiece(TEXT("L09_Window_01"), Window));
		}

		Pieces.Add(TowerPiece(TEXT("L10_Cornice"), FVector(250, 300, 60), &Cornice));
		Pieces.Add(TowerPiece(TEXT("L20_Parapet"), FVector(200, 120, 25), &Parapet));

		// Laid on the roof: modelled lying down, its own Z out of the roof.
		FKitPiece Deck = TowerPiece(TEXT("RoofDeck"), FVector(400, 400, 10), &RoofDeck);
		Deck.Up = FVector::YAxisVector;
		Pieces.Add(MoveTemp(Deck));

		// Standing on the roof, modelled standing: Z up from the deck, as the deck is laid.
		for (FKitPiece Plant : { TowerPiece(TEXT("RoofHousing"), FVector(420, 320, 380), &RoofHousing),
			TowerPiece(TEXT("WaterTank"), FVector(320, 320, 760), &WaterTank),
			TowerPiece(TEXT("RoofUnit"), FVector(240, 140, 150), &RoofUnit),
			TowerPiece(TEXT("AdBillboard"), FVector(640, 150, 620), &Billboard) })
		{
			Plant.Up = FVector::YAxisVector;
			Pieces.Add(MoveTemp(Plant));
		}
		return Pieces;
	}
}
