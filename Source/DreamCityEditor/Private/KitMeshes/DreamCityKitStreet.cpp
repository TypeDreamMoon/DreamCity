// Copyright DreamMoon. All Rights Reserved.

// The street kit: what stands along a modern city's streets -- a lamp post whose arm leans over the carriageway, a street
// tree in its grate, a bollard, a bench and a kerb stone. Every piece stands on the ground and is modelled in its slot's
// axes as a street profile's section has them -- X across the road, Y along it, Z up -- filling the box its slot gives,
// its origin at the slot's pivot: where a profile bends the piece onto a curved road, so a post turns about itself.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	// Named, not anonymous: the library's other kits model pieces of the same names, and a unity build sees them all.
	namespace StreetMeshes
	{
		/** Sides corners round (X, Y), Radius out, the first on +X: a ring reaching exactly Radius along X and Y. */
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

		/** An upright eight-sided column round (X, Y), from Z0 to Z1. */
		void Column(FPieceBuilder& B, const double X, const double Y, const double Radius, const double Z0, const double Z1, const ESurface Surface)
		{
			B.Prism(Ring(X, Y, Radius, 8), FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector, Z0, Z1, Surface);
		}

		/**
		 * A lamp post, its pole at (20, 20) and its arm reaching along X: a square plinth, a pole in two steps, and at the
		 * top an arm out to a flat luminaire with its lens under it, 1.6 m from the pole.
		 */
		void Lamp(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(40, 40, 30), ESurface::Paint);
			Column(B, 20, 20, 12, 30, 80, ESurface::Paint);
			Column(B, 20, 20, 8, 80, 520, ESurface::Paint);
			Column(B, 20, 20, 6, 520, 864, ESurface::Paint);
			Column(B, 20, 20, 8, 864, 870, ESurface::Paint);
			B.Box(FVector(24, 16, 846), FVector(122, 24, 854), ESurface::Paint, 0);
			B.Box(FVector(118, 6, 838), FVector(180, 34, 858), ESurface::Paint, 0);
			B.Box(FVector(122, 10, 834), FVector(176, 30, 838), ESurface::Lens, 0);
		}

		/** A street tree round (200, 200): a grate at its foot, a trunk, and a crown of four eight-sided tiers. */
		void Tree(FPieceBuilder& B)
		{
			B.Box(FVector(130, 130, 0), FVector(270, 270, 2), ESurface::Metal);
			Column(B, 200, 200, 14, 0, 330, ESurface::Wood);
			Column(B, 200, 200, 150, 280, 360, ESurface::Leaves);
			Column(B, 200, 200, 200, 360, 600, ESurface::Leaves);
			Column(B, 200, 200, 160, 600, 700, ESurface::Leaves);
			Column(B, 200, 200, 90, 700, 760, ESurface::Leaves);
		}

		/** A bollard round (12, 12), a pale band near its top. */
		void Bollard(FPieceBuilder& B)
		{
			Column(B, 12, 12, 12, 0, 70, ESurface::Paint);
			Column(B, 12, 12, 12, 70, 78, ESurface::Trim);
			Column(B, 12, 12, 12, 78, 92, ESurface::Paint);
			Column(B, 12, 12, 8, 92, 100, ESurface::Paint);
		}

		/** A bench along Y, facing +X: two painted frames, three seat slats and two back slats. */
		void Bench(FPieceBuilder& B)
		{
			for (const double Y0 : { 12.0, 162.0 })
			{
				B.Box(FVector(0, Y0, 0), FVector(6, Y0 + 6, 80), ESurface::Paint);
				B.Box(FVector(60, Y0, 0), FVector(64, Y0 + 6, 38), ESurface::Paint);
				B.Box(FVector(6, Y0, 38), FVector(70, Y0 + 6, 42), ESurface::Paint, 0);
			}
			for (const double X0 : { 12.0, 32.0, 52.0 })
			{
				B.Box(FVector(X0, 0, 42), FVector(X0 + 18, 180, 46), ESurface::Wood, 0);
			}
			for (const double Z0 : { 50.0, 66.0 })
			{
				B.Box(FVector(6, 0, Z0), FVector(10, 180, Z0 + 10), ESurface::Wood, 0);
			}
		}

		/** A kerb stone along Y, its top edges chamfered. */
		void Kerb(FPieceBuilder& B)
		{
			const FVector2D Profile[] = { FVector2D(0, 0), FVector2D(30, 0), FVector2D(30, 9), FVector2D(27, 12), FVector2D(3, 12), FVector2D(0, 9) };
			B.Prism(Profile, FVector::XAxisVector, FVector::ZAxisVector, FVector::YAxisVector, 0.0, 100.0, ESurface::Stone);
		}

		/** A piece standing on the ground: its Z, out of the section, is up. */
		FKitPiece StreetPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out;
			Out.Kit = TEXT("Street");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Pivot = Pivot;
			Out.Up = FVector::YAxisVector;
			Out.Build = Build;
			return Out;
		}
	}

	TArray<FKitPiece> StreetPieces()
	{
		using StreetMeshes::StreetPiece;
		return {
			StreetPiece(TEXT("Lamp"), FVector(180, 40, 870), FVector(20, 20, 0), &StreetMeshes::Lamp),
			StreetPiece(TEXT("Tree"), FVector(400, 400, 760), FVector(200, 200, 0), &StreetMeshes::Tree),
			StreetPiece(TEXT("Bollard"), FVector(24, 24, 100), FVector(12, 12, 0), &StreetMeshes::Bollard),
			StreetPiece(TEXT("Bench"), FVector(70, 180, 80), FVector(35, 90, 0), &StreetMeshes::Bench),
			StreetPiece(TEXT("Kerb"), FVector(30, 100, 12), FVector(15, 0, 0), &StreetMeshes::Kerb),
		};
	}
}
