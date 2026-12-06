// Copyright DreamMoon. All Rights Reserved.

// The transit kit: a station hall's fare gates, placeholders in the library's materials until the art is made. A gate's piece
// is modelled as a wall's is -- X along the row of gates, Y up, Z across it, the way through -- each filling the box its slot
// gives.

#include "KitMeshes/DreamCityKitPieces.h"

namespace DreamCity::KitMeshes
{
	// Named, not anonymous: the library's other kits model pieces of their own, and a unity build sees them all.
	namespace TransitMeshes
	{
		/** A gate's cabinet: an aluminium body 92 cm high the length of the way through, a dark top over it, and at its near end
		 *  the reader, lit blue. */
		void FareGateCabinet(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(30, 92, 160), ESurface::Aluminium, Faces::Bottom);
			B.Box(FVector(0, 92, 30), FVector(30, 100, 160), ESurface::Trim, Faces::Bottom);
			B.Box(FVector(0, 92, 0), FVector(30, 100, 30), ESurface::GuideBlue, Faces::Bottom);
		}

		/** A gate's flap: a pale glass panel in a red frame, sliding back into the cabinet at its start. */
		void FareGateFlap(FPieceBuilder& B)
		{
			B.Box(FVector(0, 0, 0), FVector(60, 6, 5), ESurface::SignRed, 0);
			B.Box(FVector(0, 94, 0), FVector(60, 100, 5), ESurface::SignRed, 0);
			B.Box(FVector(54, 6, 0), FVector(60, 94, 5), ESurface::SignRed, 0);
			B.Box(FVector(0, 6, 1), FVector(54, 94, 4), ESurface::PaleGlass, 0);
		}

		FKitPiece TransitPiece(const TCHAR* Slot, const FVector& Size, const FVector& Pivot, void (*Build)(FPieceBuilder&))
		{
			FKitPiece Out;
			Out.Kit = TEXT("Transit");
			Out.Slot = Slot;
			Out.Size = Size;
			Out.Pivot = Pivot;
			Out.Build = Build;
			return Out;
		}
	}

	TArray<FKitPiece> TransitPieces()
	{
		using TransitMeshes::TransitPiece;
		return {
			TransitPiece(TEXT("FareGateCabinet"), FVector(30, 100, 160), FVector(15, 0, 80), &TransitMeshes::FareGateCabinet),
			TransitPiece(TEXT("FareGateFlap"), FVector(60, 100, 5), FVector(0, 0, 2.5), &TransitMeshes::FareGateFlap),
		};
	}
}
