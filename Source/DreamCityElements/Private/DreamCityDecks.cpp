// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDecks.h"

#include "DreamCityGeometry.h"

namespace DreamCity
{
	int32 DeckAt(const TConstArrayView<FDreamCityDeck> Decks, const FVector& Point, const double Height)
	{
		for (int32 Index = 0; Index < Decks.Num(); ++Index)
		{
			const FDreamCityDeck& Deck = Decks[Index];
			if (Deck.Outline.Num() >= 3 && FMath::Abs(Point.Z - Deck.Z) <= Height
				&& DreamCityGeometry::PointInPolygon(FVector2D(Point), DreamCityGeometry::RingPolygon(Deck.Outline)))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	bool OnDeck(const FDreamCityDeck& Deck, const TConstArrayView<FVector2D> Ring)
	{
		if (Deck.Outline.Num() < 3 || Ring.IsEmpty())
		{
			return false;
		}
		const DreamCityGeometry::FPolygon Edge = DreamCityGeometry::RingPolygon(Deck.Outline);
		for (const FVector2D& Corner : Ring)
		{
			if (!DreamCityGeometry::PointInPolygon(Corner, Edge))
			{
				return false;
			}
		}
		return true;
	}
}
