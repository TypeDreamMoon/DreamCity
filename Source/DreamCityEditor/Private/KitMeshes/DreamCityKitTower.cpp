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

		void Parapet(FPieceBuilder& B)
		{
			constexpr double W = 200.0;
			B.Box(FVector(0, 0, 0), FVector(W, 96, WallZ), ESurface::Wall);
			B.Box(FVector(14, 22, WallZ), FVector(W - 14, 78, 22), ESurface::Trim);
			B.Box(FVector(0, 96, 0), FVector(W, 108, 23), ESurface::Trim);
			B.Box(FVector(0, 108, 0), FVector(W, 120, 25), ESurface::Metal);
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
		return Pieces;
	}
}
