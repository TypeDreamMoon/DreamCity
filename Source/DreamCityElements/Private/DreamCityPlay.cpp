// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlay.h"

#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityStreetProfiles.h"

namespace DreamCityPlayPrivate
{
	bool Inside(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Whether a piece of the dressing is tagged so: by its slot, or by its rule (FDreamCityGrammarOutput::Settles). */
	bool Tagged(const FDreamCityDressedStreet& Street, const FDreamCityGrammarInstance& Instance, const TConstArrayView<FName> Tags,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf)
	{
		if (const FDreamCityKitSlot* Slot = SlotOf(Street.Profile, Instance.Slot))
		{
			for (const FName Tag : Tags)
			{
				if (Slot->Tags.Contains(Tag.ToString()))
				{
					return true;
				}
			}
		}
		for (const FDreamCityGrammarSettle& Settle : Street.Output.Settles)
		{
			if (!Settle.bPoint && Settle.Of == Instance.Instance && Settle.Tags.ContainsByPredicate([Tags](const FName Each) { return Tags.Contains(Each); }))
			{
				return true;
			}
		}
		return false;
	}
}

FString FDreamCityPlayReport::Summary(const FDreamCityPlayRule& Rule) const
{
	switch (Rule.Play)
	{
	case EDreamCityPlay::Open:
		return FString::Printf(TEXT("rule %s kept %d lots open, and left %d a hand changed as it changed them"), *Rule.Name.ToString(), Opened, Held);
	case EDreamCityPlay::Cover:
		return FString::Printf(TEXT("rule %s found cover in %d stretches of a side, laid %s in %d (%d kept once the dressing was settled), and found no room for it in %d"),
			*Rule.Name.ToString(), Covered, *Rule.Lay.ToString(), Laid, Kept, Unlaid);
	case EDreamCityPlay::Lower:
		return FString::Printf(TEXT("rule %s took away %d pieces of the dressing standing higher than %.0f cm"), *Rule.Name.ToString(), Lowered, Rule.Height);
	}
	return FString();
}

namespace DreamCity::Play
{
	void OpenLots(FDreamCityLayout& Layout, const TConstArrayView<FDreamCityPlayRule> Rules, const TSet<FDreamCityId>& HeldByHand, TArray<FDreamCityPlayReport>& Reports)
	{
		using namespace DreamCityPlayPrivate;
		Reports.SetNum(Rules.Num());
		for (int32 Index = 0; Index < Rules.Num(); ++Index)
		{
			const FDreamCityPlayRule& Rule = Rules[Index];
			if (Rule.Play != EDreamCityPlay::Open || Rule.Area.Num() < 3)
			{
				continue;
			}
			for (FDreamCityLot& Lot : Layout.Lots)
			{
				if (Lot.Polygon.Num() < 3 || Lot.Polygon.ContainsByPredicate([&Rule](const FVector2D& Corner) { return !Inside(Rule.Area, Corner); }))
				{
					continue;
				}
				if (HeldByHand.Contains(Lot.Id))
				{
					++Reports[Index].Held;
					continue;
				}
				Lot.Grammar = NAME_None;
				Lot.Use = NAME_None;
				Lot.Values.Add(DreamCity::LotValues::Height, 0.0);
				++Reports[Index].Opened;
			}
		}
	}

	void LayCover(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityPlayRule> Rules,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf, TArray<FDreamCityPlayReport>& Reports)
	{
		using namespace DreamCityPlayPrivate;
		Reports.SetNum(Rules.Num());
		TArray<FDreamCityDressedStreet> Laid;
		for (int32 RuleIndex = 0; RuleIndex < Rules.Num(); ++RuleIndex)
		{
			const FDreamCityPlayRule& Rule = Rules[RuleIndex];
			FDreamCityPlayReport& Report = Reports[RuleIndex];
			if (Rule.Play != EDreamCityPlay::Cover || Rule.Every <= 0.0)
			{
				continue;
			}
			// The pieces of its road a profile dressed.
			TArray<int32> Along;
			for (int32 Index = 0; Index < Streets.Num(); ++Index)
			{
				const FDreamCityDressedStreet& Street = Streets[Index];
				if (Street.Source != EDreamCityDressingSource::Street || Street.IsCorner() || Street.IsGore() || Street.IsBridge() || !Layout.Network.SubEdges.IsValidIndex(Street.SubEdge))
				{
					continue;
				}
				const int32 Parent = Layout.Network.SubEdges[Street.SubEdge].ParentIndex;
				if (Layout.Network.ParentEdges.IsValidIndex(Parent) && Rule.Roads.Contains(Layout.Network.ParentEdges[Parent].Road))
				{
					Along.Add(Index);
				}
			}
			// Each side's stretches that hold a piece of cover: 0 the right, 1 the left.
			TSet<FIntPoint> Held;
			const TArray<FName> Tags = { Rule.Cover };
			for (const int32 Index : Along)
			{
				const FDreamCityDressedStreet& Street = Streets[Index];
				const FDreamCityRoadSection& Section = Street.Piece.Section;
				const double U = Section.Values.FindRef(DreamCity::RoadValues::U);
				for (int32 Piece = 0; Piece < Street.Output.Instances.Num(); ++Piece)
				{
					if (!Street.InstanceAlong.IsValidIndex(Piece) || !Street.InstanceAcross.IsValidIndex(Piece) || !Tagged(Street, Street.Output.Instances[Piece], Tags, SlotOf))
					{
						continue;
					}
					const double Across = Street.InstanceAcross[Piece];
					const int32 Side = Across < Section.RoadFrom ? 0 : Across > Section.RoadTo ? 1 : INDEX_NONE;
					if (Side != INDEX_NONE)
					{
						Held.Add(FIntPoint(Side, FMath::FloorToInt32((U + Street.InstanceAlong[Piece]) / Rule.Every)));
					}
				}
			}
			// A piece of cover in the middle of each stretch none holds, laid in the piece of road the middle lies on.
			for (const int32 Index : Along)
			{
				const FDreamCityDressedStreet& Street = Streets[Index];
				const FDreamCityRoadSection& Section = Street.Piece.Section;
				const double U = Section.Values.FindRef(DreamCity::RoadValues::U);
				const FDreamCityKitSlot* Slot = SlotOf(Street.Profile, Rule.Lay);
				FDreamCityDressedStreet Cover;
				Cover.Source = EDreamCityDressingSource::Rule;
				Cover.Piece = Street.Piece;
				Cover.SubEdge = Street.SubEdge;
				Cover.Profile = Street.Profile;
				for (int32 Stretch = FMath::FloorToInt32(U / Rule.Every); (Stretch + 0.5) * Rule.Every < U + Section.Length; ++Stretch)
				{
					const double Middle = (Stretch + 0.5) * Rule.Every;
					if (Middle < U)
					{
						continue;
					}
					for (int32 Side = 0; Side < 2; ++Side)
					{
						if (!(Side == 0 ? Rule.bRight : Rule.bLeft))
						{
							continue;
						}
						if (Held.Contains(FIntPoint(Side, Stretch)))
						{
							++Report.Covered;
							continue;
						}
						const double X = Side == 0 ? Section.RoadFrom - Rule.Offset : Section.RoadTo + Rule.Offset;
						if (!Slot || X < 0.0 || X > Section.Width)
						{
							++Report.Unlaid;
							continue;
						}
						const double Y = Middle - U;
						// Facing the road: on the right sidewalk X runs towards it, on the left away.
						const FTransform Placed = Street.Piece.Bend(FTransform(FRotator(0.0, Side == 0 ? 0.0 : 180.0, 0.0), FVector(X, Y, Section.Kerb)));
						FDreamCityGrammarInstance& Instance = Cover.Output.Instances.AddDefaulted_GetRef();
						Instance.Slot = Rule.Lay;
						Instance.Asset = Slot->Mesh;
						Instance.Transform = Placed;
						Instance.Rule = Rule.Name;
						Instance.Scope = DreamCity::Grammar::ScopeId(Section.Id, FString::Printf(TEXT("rule/%s/%s/%d"), *Rule.Name.ToString(), Side == 0 ? TEXT("right") : TEXT("left"), Stretch));
						Instance.Instance = DreamCity::Grammar::InstanceId(Instance.Scope);
						FDreamCityGrammarSettle& Settle = Cover.Output.Settles.AddDefaulted_GetRef();
						Settle.Of = Instance.Instance;
						Settle.Tags = Tags;
						Settle.Across = Placed.GetUnitAxis(EAxis::X);
						Settle.Stage = EDreamCitySettleStage::Anchor;
						Settle.Slide = Rule.Every / 3.0;
						Settle.Along = Placed.GetUnitAxis(EAxis::Y);
						Cover.InstanceAlong.Add(Y);
						Cover.InstanceAcross.Add(X);
						++Report.Laid;
					}
				}
				if (!Cover.Output.Instances.IsEmpty())
				{
					Laid.Add(MoveTemp(Cover));
				}
			}
		}
		Streets.Append(MoveTemp(Laid));
	}

	void CountCover(const TConstArrayView<FDreamCityDressedStreet> Streets, const TConstArrayView<FDreamCityPlayRule> Rules, TArray<FDreamCityPlayReport>& Reports)
	{
		Reports.SetNum(Rules.Num());
		for (int32 Index = 0; Index < Rules.Num(); ++Index)
		{
			if (Rules[Index].Play != EDreamCityPlay::Cover)
			{
				continue;
			}
			Reports[Index].Kept = 0;
			for (const FDreamCityDressedStreet& Street : Streets)
			{
				if (Street.Source == EDreamCityDressingSource::Rule)
				{
					for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
					{
						Reports[Index].Kept += Instance.Rule == Rules[Index].Name ? 1 : 0;
					}
				}
			}
		}
	}

	void Lower(TArray<FDreamCityDressedStreet>& Streets, const TConstArrayView<FDreamCityPlayRule> Rules,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf, TArray<FDreamCityPlayReport>& Reports)
	{
		using namespace DreamCityPlayPrivate;
		Reports.SetNum(Rules.Num());
		for (int32 RuleIndex = 0; RuleIndex < Rules.Num(); ++RuleIndex)
		{
			const FDreamCityPlayRule& Rule = Rules[RuleIndex];
			if (Rule.Play != EDreamCityPlay::Lower || Rule.Area.Num() < 3)
			{
				continue;
			}
			for (FDreamCityDressedStreet& Street : Streets)
			{
				FDreamCityGrammarOutput& Output = Street.Output;
				TSet<FDreamCityId> Gone;
				TBitArray<> Taken(false, Output.Instances.Num());
				for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
				{
					const FDreamCityGrammarInstance& Instance = Output.Instances[Index];
					if (!Inside(Rule.Area, FVector2D(Instance.Transform.GetLocation())) || (!Rule.Of.IsEmpty() && !Tagged(Street, Instance, Rule.Of, SlotOf)))
					{
						continue;
					}
					// How high its top stands over its ground: its origin's rise and its slot's box, its own way up.
					const FDreamCityKitSlot* Slot = SlotOf(Street.Profile, Instance.Slot);
					const double Top = Instance.Rise + (Slot ? Slot->Size.Z * FMath::Abs(Instance.Transform.GetScale3D().Z) : 0.0);
					if (Top > Rule.Height)
					{
						Taken[Index] = true;
						Gone.Add(Instance.Instance);
					}
				}
				if (Gone.IsEmpty())
				{
					continue;
				}
				Reports[RuleIndex].Lowered += Gone.Num();
				// What was said of them for settling goes with them, as when the dressing is settled.
				Output.Settles.RemoveAll([&Gone](const FDreamCityGrammarSettle& Settle) { return !Settle.bPoint && Gone.Contains(Settle.Of); });
				const auto KeepOf = [&Taken](auto& Items)
				{
					if (Items.Num() != Taken.Num())
					{
						return;
					}
					for (int32 Index = Taken.Num() - 1; Index >= 0; --Index)
					{
						if (Taken[Index])
						{
							Items.RemoveAt(Index);
						}
					}
				};
				KeepOf(Street.InstanceAlong);
				KeepOf(Street.InstanceAcross);
				KeepOf(Output.Instances);
			}
		}
	}
}
