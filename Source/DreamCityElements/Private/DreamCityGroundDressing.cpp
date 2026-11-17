// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGroundDressing.h"

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityParks.h"
#include "DreamCityTerrain.h"

namespace DreamCityGroundDressingPrivate
{
	/** A ring's middle: the mean of its points. */
	FVector2D RingMiddle(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Ring.IsEmpty() ? Sum : Sum / Ring.Num();
	}

	/** A ring's area, cm2: above nought where it winds counter-clockwise. */
	double RingArea(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}
}

namespace DreamCity
{
	using namespace DreamCityGroundDressingPrivate;

	FDreamCityDressedStreet DressGround(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Fitted, const FDreamCityLot& Lot, FDreamCityDressingGround Ground,
		const int32 Block, const bool bFollow, const EDreamCityDressingSource Source, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options)
	{
		FDreamCityDressedStreet Dressed;
		Dressed.Source = Source;
		Dressed.Lot = Lot.Id;
		Dressed.Profile = Grammar.Name;
		// The city's fields as the ground has them, where they are to be had: a lot's fields read as a building's lot's are.
		if (Options.Fields)
		{
			FDreamCityLot Read = Lot;
			Read.Fields.Reset();
			for (const FName& Field : Grammar::FieldsRead(Grammar))
			{
				double Value = 0.0;
				if (Options.Fields->SampleLot(Field, Lot, Value))
				{
					Read.Fields.Add(Field, Value);
				}
			}
			Dressed.Output = Grammar::Expand(Read, Grammar, Kit, Options);
		}
		else
		{
			Dressed.Output = Grammar::Expand(Lot, Grammar, Kit, Options);
		}
		FDreamCityGrammarOutput& Output = Dressed.Output;

		// How far a thing at a point of it stands below the ground there, where it follows the ground.
		const auto Settle = [&Layout, &Fitted, &Lot, Block, bFollow](const FVector& At)
		{
			return bFollow ? OpenGroundHeight(Layout, Fitted, Block, FVector2D(At)) - Lot.BaseZ : 0.0;
		};
		const auto OnIt = [&Ground](const FVector& At)
		{
			return Ground.Holds(FVector2D(At));
		};

		TArray<FDreamCityGrammarPolygon> Polygons;
		for (FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			FVector Middle = FVector::ZeroVector;
			for (const FVector& Point : Polygon.Points)
			{
				Middle += Point / FMath::Max(Polygon.Points.Num(), 1);
			}
			if (!OnIt(Middle))
			{
				continue;
			}
			const double Lift = Settle(Middle);
			for (FVector& Point : Polygon.Points)
			{
				Point.Z += Lift;
			}
			Polygons.Add(MoveTemp(Polygon));
		}
		Output.Polygons = MoveTemp(Polygons);

		TSet<FDreamCityId> Left;
		TArray<FDreamCityGrammarPoint> Points;
		for (FDreamCityGrammarPoint& Point : Output.Points)
		{
			FVector At = Point.Transform.GetLocation();
			if (!OnIt(At))
			{
				Left.Add(Point.Instance);
				continue;
			}
			At.Z += Settle(At);
			Point.Transform.SetLocation(At);
			Points.Add(MoveTemp(Point));
		}
		Output.Points = MoveTemp(Points);

		// A piece by where its mesh stands: its origin, or the middle of the box a slot with no mesh is drawn as.
		TArray<FDreamCityGrammarInstance> Instances;
		for (FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			const int32 SlotIndex = Instance.Asset.IsEmpty() && !Instance.Slot.IsNone() ? Kit.FindSlot(Instance.Slot) : INDEX_NONE;
			const FDreamCityKitSlot* Box = Kit.Slots.IsValidIndex(SlotIndex) && Kit.Slots[SlotIndex].Mesh.IsEmpty() ? &Kit.Slots[SlotIndex] : nullptr;
			const FVector Stands = Box ? Instance.Transform.TransformPosition(Box->Size.ComponentMax(FVector(1.0)) * 0.5 - Box->Pivot) : Instance.Transform.GetLocation();
			if (!OnIt(Stands))
			{
				Left.Add(Instance.Instance);
				continue;
			}
			Instance.Transform.AddToTranslation(FVector(0.0, 0.0, Settle(Stands)));
			Instances.Add(MoveTemp(Instance));
		}
		Output.Instances = MoveTemp(Instances);
		if (!Left.IsEmpty())
		{
			Output.Settles.RemoveAll([&Left](const FDreamCityGrammarSettle& Each) { return Left.Contains(Each.Of); });
		}
		Dressed.Ground = MoveTemp(Ground);
		return Dressed;
	}

	TArray<FDreamCityDressedStreet> DressOpenGround(const FDreamCityLayout& Layout, const FDreamCityDefinition& City, TFunctionRef<const FDreamCityGrammarIR*(FName Grammar)> GrammarOf,
		TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options, int32* OutCount)
	{
		static const FDreamCityKit NoKit;
		TArray<FDreamCityDressedStreet> Out;
		if (OutCount)
		{
			*OutCount = 0;
		}
		if (City.PlazaGrammar.IsNone() && City.ParkGrammar.IsNone())
		{
			return Out;
		}
		const FDreamCityFittedGround Fitted(Layout);
		const FDreamCityParkTerraces Terraced = Parks::Terraces(Layout, Fitted);

		struct FOpen
		{
			FDreamCityId Id;
			int32 Block = INDEX_NONE;
			TArray<FVector2D> Ring;
			TArray<TArray<FVector2D>> Holes;
			double Z = 0;
			bool bLevel = true;
			FName Grammar;
			FName Use;
			EDreamCityDressingSource Source = EDreamCityDressingSource::Plaza;
		};
		TArray<FOpen> Opens;
		const auto AddOpen = [&Layout, &Fitted, &Opens](const FDreamCityId& Id, const FDreamCityId& Block, const FDreamCityArea& Area, const FName Grammar, const FName Use,
			const EDreamCityDressingSource Source)
		{
			FOpen& Open = Opens.AddDefaulted_GetRef();
			Open.Id = Id;
			Open.Block = Layout.FindBlock(Block);
			Open.Ring = Area.Outer.Points;
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				Open.Holes.Add(Hole.Points);
			}
			Open.Z = OpenGroundHeight(Layout, Fitted, Open.Block, RingMiddle(Open.Ring));
			Open.bLevel = !Fitted.IsSet();
			Open.Grammar = Grammar;
			Open.Use = Use;
			Open.Source = Source;
		};
		for (int32 Index = 0; !City.PlazaGrammar.IsNone() && Index < Layout.Plazas.Num(); ++Index)
		{
			const FDreamCityOpenArea& Open = Layout.Plazas[Index];
			AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("plaza")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
				City.PlazaGrammar, TEXT("Plaza"), EDreamCityDressingSource::Plaza);
		}
		for (int32 Index = 0; !City.ParkGrammar.IsNone() && Index < Layout.Parks.Num(); ++Index)
		{
			const FDreamCityOpenArea& Open = Layout.Parks[Index];
			if (!Terraced.Terraced.Contains(Index))
			{
				AddOpen(FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("open ground")).Text(TEXT("park")).Id(Open.Block).Int(Index).Build(), Open.Block, Open.Area,
					City.ParkGrammar, TEXT("Park"), EDreamCityDressingSource::Park);
			}
		}
		for (const FDreamCityParkTerrace& Terrace : City.ParkGrammar.IsNone() ? TArray<FDreamCityParkTerrace>() : Terraced.Terraces)
		{
			FOpen& Open = Opens.AddDefaulted_GetRef();
			Open.Id = Terrace.Id;
			Open.Block = Layout.FindBlock(Layout.Parks[Terrace.Park].Block);
			Open.Ring = Terrace.Outline.Num() >= 3 ? Terrace.Outline : Terrace.Ring;
			Open.Z = Terrace.Z;
			Open.Grammar = City.ParkGrammar;
			Open.Use = TEXT("Park");
			Open.Source = EDreamCityDressingSource::Park;
		}
		if (OutCount)
		{
			*OutCount = Opens.Num();
		}

		for (FOpen& Open : Opens)
		{
			const FDreamCityGrammarIR* Grammar = GrammarOf(Open.Grammar);
			if (!Grammar || Grammar->bProfile || Open.Ring.Num() < 3)
			{
				continue;
			}
			const FDreamCityKit* Kit = KitOf(Grammar->Kit);
			if (RingArea(Open.Ring) < 0.0)
			{
				Algo::Reverse(Open.Ring);
			}
			FDreamCityLot Lot;
			Lot.Id = Open.Id;
			Lot.Building = Open.Id;
			Lot.Face = Layout.Blocks.IsValidIndex(Open.Block) ? Layout.Blocks[Open.Block].Id : FDreamCityId();
			Lot.bInner = true;
			Lot.Seed = FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(Open.Id).Int(City.Seed).Build().Value;
			Lot.Polygon = Open.Ring;
			Lot.Edges.SetNum(Open.Ring.Num());
			Lot.BaseZ = Open.Z;
			Lot.Grammar = Open.Grammar;
			Lot.Use = Open.Use;
			Lot.Values.Add(LotValues::Area, FMath::Abs(RingArea(Open.Ring)));
			Lot.Values.Add(LotValues::Inner, 1.0);
			FDreamCityDressingGround Ground;
			Ground.Rings.Add(Open.Ring);
			Ground.Holes = MoveTemp(Open.Holes);
			Out.Add(DressGround(Layout, Fitted, Lot, MoveTemp(Ground), Open.Block, !Open.bLevel, Open.Source, *Grammar, Kit ? *Kit : NoKit, Options));
		}
		return Out;
	}
}
