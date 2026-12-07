// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAnchors.h"

#include "DreamCityData.h"
#include "DreamCityLot.h"

namespace DreamCity::Anchors
{
	const FDreamCityAnchor* Find(const UDreamCityData& Data, const FName Id)
	{
		return Find(Data.Anchors, Id);
	}

	const FDreamCityAnchor* Find(const TConstArrayView<FDreamCityAnchor> Anchors, const FName Id)
	{
		return Id.IsNone() ? nullptr : Anchors.FindByPredicate([Id](const FDreamCityAnchor& Each) { return Each.Id == Id; });
	}

	FTransform LotFrame(const FDreamCityLot& Lot)
	{
		if (Lot.Polygon.Num() < 2)
		{
			return FTransform(FVector(Lot.Polygon.IsEmpty() ? FVector2D::ZeroVector : Lot.Polygon[0], Lot.BaseZ));
		}
		const FVector2D& A = Lot.Polygon[0];
		const FVector2D& B = Lot.Polygon[1];
		// An edge of no length turns it nowhere: X stays the world's.
		const FVector2D Along = (B - A).IsNearlyZero() ? FVector2D(1.0, 0.0) : (B - A).GetSafeNormal();
		// Counter-clockwise, the lot lies on the left of its edges as X runs right and Y up: Y turned a quarter from X.
		const FVector X(Along, 0.0);
		const FVector Y(-Along.Y, Along.X, 0.0);
		return FTransform(X, Y, FVector::UpVector, FVector((A + B) * 0.5, Lot.BaseZ));
	}
}
