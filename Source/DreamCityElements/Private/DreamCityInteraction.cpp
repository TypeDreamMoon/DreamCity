// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInteraction.h"

#include "Algo/BinarySearch.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"

namespace DreamCityInteractionPrivate
{
	/** Cells by Y and then X, as UDreamCityData::SplitIntoCells orders them. */
	bool CellBefore(const FIntPoint& A, const FIntPoint& B)
	{
		return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
	}

	/** A direction made level, a unit vector; zero where it points straight up or down. */
	FVector Level(const FVector& Way)
	{
		FVector Flat(Way.X, Way.Y, 0.0);
		return Flat.Normalize() ? Flat : FVector::ZeroVector;
	}

	/** The axis of its frame a point is laid along again: the one Along runs most along. */
	int32 AxisOf(const FVector& Along)
	{
		const FVector Abs = Along.GetAbs();
		return Abs.X >= Abs.Y && Abs.X >= Abs.Z ? 0 : (Abs.Y >= Abs.Z ? 1 : 2);
	}
}

bool FDreamCityInteractionItems::Identical(const FDreamCityInteractionItems* Other, const uint32 PortFlags) const
{
	return Other && Pieces == Other->Pieces && Locations == Other->Locations && Rotations == Other->Rotations && Scales == Other->Scales
		&& Templates == Other->Templates && Flags == Other->Flags && Owners == Other->Owners && FirstLinks == Other->FirstLinks
		&& LinkCounts == Other->LinkCounts && Links == Other->Links && CellSize == Other->CellSize && Cells == Other->Cells
		&& CellStarts == Other->CellStarts && Reach == Other->Reach;
}

namespace DreamCity::Interaction
{
	FDreamCityInteractionTemplate TemplateOf(const FDreamCityKit& Kit, const FDreamCityKitSlot& Slot, const bool bBox)
	{
		FDreamCityInteractionTemplate Template;
		Template.Kit = Kit.Name;
		Template.Slot = Slot.Name;
		FDreamCityKitInteraction Used = Slot.Interaction;
		// A door's ways through: a use in front of it and one behind, each facing it.
		if (Used.Door.bSaid)
		{
			for (const double Z : { Slot.Size.Z + 45.0, -45.0 })
			{
				FDreamCityKitPoint& Way = Used.Points.AddDefaulted_GetRef();
				Way.Kind = Use;
				Way.At = FVector(0.5 * Slot.Size.X, 0.0, Z);
				Way.Facing = FVector(0.0, 0.0, Z > 0.0 ? -1.0 : 1.0);
				Way.Tags = { TEXT("door") };
				Way.Anim = FName(TEXT("Push"));
			}
		}
		const FVector Size = Slot.Size.ComponentMax(FVector(1.0));
		const FQuat Back = Slot.MeshRotation.Inverse();
		const auto Place = [&](const FVector& At)
		{
			return bBox ? (At - 0.5 * Size) * (FVector(100.0) / Size) : Back.RotateVector(At - Slot.Pivot);
		};
		const auto Turn = [&](const FVector& Way)
		{
			return bBox ? Way * (FVector(100.0) / Size) : Back.RotateVector(Way);
		};
		for (FDreamCityKitPoint& Point : Used.Points)
		{
			Point.At = Place(Point.At);
			Point.Facing = Turn(Point.Facing);
			Point.Touch = Place(Point.Touch);
			Point.Along = Turn(Point.Along);
			for (FVector& Way : Point.Enter)
			{
				Way = Turn(Way);
			}
		}
		Used.Carry.Grip = Place(Used.Carry.bGrip ? Used.Carry.Grip : 0.5 * Slot.Size);
		Used.Carry.bGrip = true;
		Template.Interaction = MoveTemp(Used);
		Template.Box = FBox(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			Template.Box += Place(FVector((Corner & 1) ? Slot.Size.X : 0.0, (Corner & 2) ? Slot.Size.Y : 0.0, (Corner & 4) ? Slot.Size.Z : 0.0));
		}
		return Template;
	}

	FBox WorldBox(const FDreamCityInteractionData& Data, const int32 Item)
	{
		const FDreamCityInteractionItems& Items = Data.Items;
		const FTransform Transform = Items.TransformOf(Item);
		const FBox& Box = Data.Templates[Items.Templates[Item]].Box;
		if (!Box.IsValid)
		{
			return FBox(Transform.GetLocation(), Transform.GetLocation());
		}
		FBox World(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Local((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y, (Corner & 4) ? Box.Max.Z : Box.Min.Z);
			World += Transform.TransformPosition(Local);
		}
		return World;
	}

	void SpotsOf(const FDreamCityInteractionData& Data, const int32 Item, TArray<FDreamCitySpot>& Out)
	{
		using namespace DreamCityInteractionPrivate;
		const FDreamCityInteractionItems& Items = Data.Items;
		if (!Items.Templates.IsValidIndex(Item) || !Data.Templates.IsValidIndex(Items.Templates[Item]))
		{
			return;
		}
		const FDreamCityInteractionTemplate& Template = Data.Templates[Items.Templates[Item]];
		const FTransform Transform = Items.TransformOf(Item);
		int32 Index = 0;
		for (const FDreamCityKitPoint& Point : Template.Interaction.Points)
		{
			// Where it stands in its frame: once, or again and again along its piece as the piece stands.
			TArray<FVector, TInlineAllocator<8>> Places;
			const int32 Axis = AxisOf(Point.Along);
			const double Span = Template.Box.IsValid ? Template.Box.Max[Axis] - Template.Box.Min[Axis] : 0.0;
			if (Point.Every > 0.0 && !Point.Along.IsNearlyZero() && Span > 0.0)
			{
				FVector Step = FVector::ZeroVector;
				Step[Axis] = Span;
				const double Long = Transform.TransformVector(Step).Size();
				const int32 Count = FMath::FloorToInt32(Long / Point.Every + 1e-6);
				for (int32 Each = 0; Each < Count; ++Each)
				{
					FVector Place = Point.At;
					Place[Axis] = Template.Box.Min[Axis] + (Each + 0.5) * Span / Count;
					Places.Add(Place);
				}
			}
			else
			{
				Places.Add(Point.At);
			}
			const FVector Facing = Level(Transform.TransformVector(Point.Facing));
			const FVector Ahead = !Facing.IsZero() ? Facing : Level(Transform.GetUnitAxis(EAxis::X)).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			TArray<FVector, TInlineAllocator<2>> Enter;
			if (Point.Enter.IsEmpty())
			{
				for (const FVector& Side : EnterOf(Point.Kind, Ahead))
				{
					Enter.Add(Side);
				}
			}
			for (const FVector& Way : Point.Enter)
			{
				const FVector Side = Level(Transform.TransformVector(Way));
				if (!Side.IsZero())
				{
					Enter.AddUnique(Side);
				}
			}
			for (const FVector& Place : Places)
			{
				FDreamCitySpot& Spot = Out.AddDefaulted_GetRef();
				Spot.Item = Item;
				Spot.Index = Index++;
				Spot.Kind = Point.Kind;
				Spot.Transform = FTransform(FRotationMatrix::MakeFromXZ(Ahead, FVector::UpVector).ToQuat(), Transform.TransformPosition(Place));
				Spot.Enter = Enter;
				Spot.Width = Point.Width > 0.0 ? Point.Width : WidthOf(Point.Kind);
				Spot.Length = Point.Length > 0.0 ? Point.Length : Point.Kind == Lie ? LieLength : 0.0;
				Spot.bTouch = Point.bTouch;
				// A hand reaches as far from each of a row as from the point the row is laid from.
				Spot.Touch = Point.bTouch ? Transform.TransformPosition(Point.Touch + (Place - Point.At)) : FVector::ZeroVector;
				Spot.Users = Point.Users;
				Spot.Point = &Point;
			}
		}
	}

	void ItemsIn(const FDreamCityInteractionData& Data, const FBox2D& Area, TArray<int32>& Out)
	{
		using namespace DreamCityInteractionPrivate;
		const FDreamCityInteractionItems& Items = Data.Items;
		if (Items.Cells.IsEmpty() || !Area.bIsValid || Items.CellSize <= 0.0)
		{
			return;
		}
		const FIntPoint Low = UDreamCityData::CellOf(FVector(Area.Min, 0.0), Items.CellSize);
		const FIntPoint High = UDreamCityData::CellOf(FVector(Area.Max, 0.0), Items.CellSize);
		// Row by row of the cells asked for, from the first of the row that is kept on.
		const int32 FirstRow = FMath::Max(Low.Y, Items.Cells[0].Y);
		const int32 LastRow = FMath::Min(High.Y, Items.Cells.Last().Y);
		for (int32 Row = FirstRow; Row <= LastRow; ++Row)
		{
			int32 Cell = Algo::LowerBound(Items.Cells, FIntPoint(Low.X, Row), &CellBefore);
			for (; Cell < Items.Cells.Num() && Items.Cells[Cell].Y == Row && Items.Cells[Cell].X <= High.X; ++Cell)
			{
				for (int32 Item = Items.CellStarts[Cell]; Item < Items.CellStarts[Cell + 1]; ++Item)
				{
					Out.Add(Item);
				}
			}
		}
	}

	void FindItems(const FDreamCityInteractionData& Data, const FVector& Location, const double Radius, const double Below, const double Above,
		TFunctionRef<bool(int32 Item)> Keep, const int32 Max, TArray<int32>& Out)
	{
		const FDreamCityInteractionItems& Items = Data.Items;
		TArray<int32> Near;
		ItemsIn(Data, FBox2D(FVector2D(Location) - FVector2D(Radius), FVector2D(Location) + FVector2D(Radius)), Near);
		TArray<TPair<double, int32>> Found;
		for (const int32 Item : Near)
		{
			const FVector At(Items.Locations[Item]);
			const double Across = FVector2D::DistSquared(FVector2D(At), FVector2D(Location));
			if (Across <= Radius * Radius && At.Z >= Location.Z - Below && At.Z <= Location.Z + Above && Keep(Item))
			{
				Found.Emplace(Across, Item);
			}
		}
		Found.Sort([&Items](const TPair<double, int32>& A, const TPair<double, int32>& B)
		{
			return A.Key != B.Key ? A.Key < B.Key : Items.Pieces[A.Value] < Items.Pieces[B.Value];
		});
		const int32 Count = Max > 0 ? FMath::Min(Max, Found.Num()) : Found.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Out.Add(Found[Index].Value);
		}
	}

	void FindSpots(const FDreamCityInteractionData& Data, const FDreamCitySpotQuery& Query, TArray<FDreamCitySpot>& Out)
	{
		const FDreamCityInteractionItems& Items = Data.Items;
		// Items whose points may stand within the radius: those that stand within it and as far again as a point may stand
		// from its item.
		const double Wider = Query.Radius + Items.Reach;
		TArray<int32> Near;
		ItemsIn(Data, FBox2D(FVector2D(Query.Location) - FVector2D(Wider), FVector2D(Query.Location) + FVector2D(Wider)), Near);
		TArray<FDreamCitySpot> Found;
		TArray<FDreamCitySpot> Laid;
		for (const int32 Item : Near)
		{
			if (!(Items.Flags[Item] & ItemFlags::Points))
			{
				continue;
			}
			Laid.Reset();
			SpotsOf(Data, Item, Laid);
			for (FDreamCitySpot& Spot : Laid)
			{
				const FVector At = Spot.Transform.GetLocation();
				if (FVector2D::DistSquared(FVector2D(At), FVector2D(Query.Location)) > Query.Radius * Query.Radius
					|| At.Z < Query.Location.Z - Query.Below || At.Z > Query.Location.Z + Query.Above)
				{
					continue;
				}
				if (!Query.Kinds.IsEmpty() && !Query.Kinds.Contains(Spot.Kind))
				{
					continue;
				}
				if (Query.Tags.ContainsByPredicate([&Spot](const FString& Tag) { return !Spot.Point->Tags.Contains(Tag); }))
				{
					continue;
				}
				if (Query.bForPlayers.IsSet() && Spot.Users != EDreamCityPointUsers::All
					&& (Spot.Users == EDreamCityPointUsers::Players) != Query.bForPlayers.GetValue())
				{
					continue;
				}
				Found.Add(MoveTemp(Spot));
			}
		}
		const FVector2D From(Query.Location);
		Found.Sort([&From, &Query](const FDreamCitySpot& A, const FDreamCitySpot& B)
		{
			const double AcrossA = FVector2D::DistSquared(FVector2D(A.Transform.GetLocation()), From);
			const double AcrossB = FVector2D::DistSquared(FVector2D(B.Transform.GetLocation()), From);
			if (AcrossA != AcrossB)
			{
				return AcrossA < AcrossB;
			}
			const double UpA = FMath::Abs(A.Transform.GetLocation().Z - Query.Location.Z);
			const double UpB = FMath::Abs(B.Transform.GetLocation().Z - Query.Location.Z);
			if (UpA != UpB)
			{
				return UpA < UpB;
			}
			return A.Item != B.Item ? A.Item < B.Item : A.Index < B.Index;
		});
		const int32 Count = Query.Max > 0 ? FMath::Min(Query.Max, Found.Num()) : Found.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Out.Add(MoveTemp(Found[Index]));
		}
	}

	TMap<FDreamCityId, int32> ItemsByPiece(const FDreamCityInteractionData& Data)
	{
		TMap<FDreamCityId, int32> ItemOf;
		ItemOf.Reserve(Data.Items.Num());
		for (int32 Item = 0; Item < Data.Items.Num(); ++Item)
		{
			ItemOf.Add(Data.Items.Pieces[Item], Item);
		}
		return ItemOf;
	}

	TMap<FDreamCityId, int32> ItemsByLink(const FDreamCityInteractionData& Data)
	{
		const FDreamCityInteractionItems& Items = Data.Items;
		TMap<FDreamCityId, int32> ItemOf;
		ItemOf.Reserve(Items.Links.Num());
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			for (int32 Link = 0; Link < Items.LinkCounts[Item]; ++Link)
			{
				if (!ItemOf.Contains(Items.Links[Items.FirstLinks[Item] + Link]))
				{
					ItemOf.Add(Items.Links[Items.FirstLinks[Item] + Link], Item);
				}
			}
		}
		return ItemOf;
	}

	const FDreamCityInteractionTemplate* SlotTemplate(const FDreamCityInteractionData& Data, const FString& Kit, const FName Slot)
	{
		const FDreamCityInteractionTemplate* First = nullptr;
		for (const FDreamCityInteractionTemplate& Each : Data.Templates)
		{
			if (Each.Slot != Slot || (!Kit.IsEmpty() && Each.Kit != Kit) || Each.Interaction.Points.IsEmpty())
			{
				continue;
			}
			if (Each.Tags.IsEmpty() && Each.Shown == EDreamCityShown::Always && DreamCity::Rounds::Normal(Each.Rounds) == DreamCity::Rounds::Every)
			{
				return &Each;
			}
			First = First ? First : &Each;
		}
		return First;
	}

	TArray<FDreamCityCellItem> CellItems(const TMap<FDreamCityId, int32>& ItemOf, const TConstArrayView<FDreamCityCellPieces> Pieces,
		const TConstArrayView<FDreamCityCellPieces> StreetPieces)
	{
		TArray<FDreamCityCellItem> Out;
		if (ItemOf.IsEmpty())
		{
			return Out;
		}
		for (const bool bStreet : { false, true })
		{
			const TConstArrayView<FDreamCityCellPieces> Groups = bStreet ? StreetPieces : Pieces;
			for (int32 Group = 0; Group < Groups.Num(); ++Group)
			{
				const TArray<FDreamCityId>& Instances = Groups[Group].Instances;
				for (int32 Instance = 0; Instance < Instances.Num(); ++Instance)
				{
					if (ItemOf.Contains(Instances[Instance]))
					{
						FDreamCityCellItem& Used = Out.AddDefaulted_GetRef();
						Used.Piece = Instances[Instance];
						Used.bStreet = bStreet;
						Used.Group = Group;
						Used.Instance = Instance;
					}
				}
			}
		}
		return Out;
	}

	void SortIntoCells(FDreamCityInteractionItems& Items)
	{
		using namespace DreamCityInteractionPrivate;
		const int32 Count = Items.Num();
		TArray<FIntPoint> CellOfItem;
		CellOfItem.SetNumUninitialized(Count);
		for (int32 Item = 0; Item < Count; ++Item)
		{
			CellOfItem[Item] = UDreamCityData::CellOf(FVector(Items.Locations[Item]), Items.CellSize);
		}
		TArray<int32> Order;
		Order.SetNumUninitialized(Count);
		for (int32 Item = 0; Item < Count; ++Item)
		{
			Order[Item] = Item;
		}
		Order.Sort([&CellOfItem, &Items](const int32 A, const int32 B)
		{
			if (CellOfItem[A] != CellOfItem[B])
			{
				return CellBefore(CellOfItem[A], CellOfItem[B]);
			}
			return Items.Pieces[A] < Items.Pieces[B];
		});
		const auto Reorder = [&Order](auto& Column)
		{
			auto Sorted = Column;
			for (int32 Index = 0; Index < Order.Num(); ++Index)
			{
				Sorted[Index] = Column[Order[Index]];
			}
			Column = MoveTemp(Sorted);
		};
		Reorder(Items.Pieces);
		Reorder(Items.Locations);
		Reorder(Items.Rotations);
		Reorder(Items.Scales);
		Reorder(Items.Templates);
		Reorder(Items.Flags);
		Reorder(Items.Owners);
		// Links are kept where they were, each item's own still from its first.
		Reorder(Items.FirstLinks);
		Reorder(Items.LinkCounts);
		Reorder(CellOfItem);
		Items.Cells.Reset();
		Items.CellStarts.Reset();
		for (int32 Item = 0; Item < Count; ++Item)
		{
			if (Items.Cells.IsEmpty() || Items.Cells.Last() != CellOfItem[Item])
			{
				Items.Cells.Add(CellOfItem[Item]);
				Items.CellStarts.Add(Item);
			}
		}
		Items.CellStarts.Add(Count);
	}
}
