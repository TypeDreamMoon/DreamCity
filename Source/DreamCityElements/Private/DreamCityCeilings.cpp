// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCeilings.h"

#include "DreamCityDecks.h"
#include "DreamCityGeometry.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCitySkybridges.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityViaducts.h"

namespace DreamCityCeilingsPrivate
{
	/** How wide each square of the grid the ceilings are found by is, cm. */
	constexpr double Square = 2000.0;

	FIntPoint SquareOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / Square), FMath::FloorToInt32(Point.Y / Square));
	}

	/** Whether the segments AB and CD cross. */
	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const auto Side = [](const FVector2D& P, const FVector2D& Q, const FVector2D& R) { return FVector2D::CrossProduct(Q - P, R - P); };
		return (Side(C, D, A) > 0.0) != (Side(C, D, B) > 0.0) && (Side(A, B, C) > 0.0) != (Side(A, B, D) > 0.0);
	}

	/** Whether a ring and a footprint -- a ring, or a single point -- overlap in plan. */
	bool Overlap(const TConstArrayView<FVector2D> Ring, const TConstArrayView<FVector2D> Footprint)
	{
		for (const FVector2D& Point : Footprint)
		{
			if (DreamCityGeometry::PointInRing(Point, Ring))
			{
				return true;
			}
		}
		if (Footprint.Num() < 3)
		{
			return false;
		}
		for (const FVector2D& Point : Ring)
		{
			if (DreamCityGeometry::PointInRing(Point, Footprint))
			{
				return true;
			}
		}
		for (int32 A = 0; A < Ring.Num(); ++A)
		{
			for (int32 B = 0; B < Footprint.Num(); ++B)
			{
				if (Cross(Ring[A], Ring[(A + 1) % Ring.Num()], Footprint[B], Footprint[(B + 1) % Footprint.Num()]))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** The height of a line where it passes nearest Point in plan. */
	double HeightNear(const TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		double Height = Line.IsEmpty() ? 0.0 : Line[0].Z;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			double T = 0.0;
			const double Distance = DreamCityGeometry::DistanceToSegment(Point, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T);
			if (Distance < Best)
			{
				Best = Distance;
				Height = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
			}
		}
		return Height;
	}

	/** Of a terminal at Path, the cell of a split it stands in: the nearest of its scope and the scope's ancestors that is a
	 *  split's cell -- whose name ends with its index in the split -- or its scope where none is. */
	FStringView GroupOf(const FStringView Path)
	{
		int32 Slash = INDEX_NONE;
		if (!Path.FindLastChar(TEXT('/'), Slash))
		{
			return Path;
		}
		const FStringView Scope = Path.Left(Slash);
		FStringView Here = Scope;
		while (!Here.IsEmpty())
		{
			int32 Start = INDEX_NONE;
			if (!Here.FindLastChar(TEXT('/'), Start))
			{
				Start = INDEX_NONE;
			}
			const FStringView Name = Here.RightChop(Start + 1);
			int32 Open = INDEX_NONE;
			if (Name.EndsWith(TEXT(']')) && Name.FindLastChar(TEXT('['), Open) && Open + 2 < Name.Len())
			{
				bool bIndex = true;
				for (int32 Char = Open + 1; Char + 1 < Name.Len(); ++Char)
				{
					bIndex &= FChar::IsDigit(Name[Char]);
				}
				if (bIndex)
				{
					return Here;
				}
			}
			if (Start == INDEX_NONE)
			{
				break;
			}
			Here = Here.Left(Start);
		}
		return Scope;
	}

	/** Leaves out of the dressed streets but those Skip passes over every piece and point that Reaches says reaches what is to be
	 *  kept clear -- a piece by the base of its box, from its bottom to its top, a point rising from the street under it -- and
	 *  what stands with it (DreamCity::KeepUnderCeilings). */
	void LeaveOut(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf,
		const TFunctionRef<bool(const FDreamCityDressedStreet& Street)> Skip, const TFunctionRef<bool(TConstArrayView<FVector2D> Footprint, double Bottom, double Top)> Reaches)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		for (FDreamCityDressedStreet& Street : Streets)
		{
			if (Skip(Street))
			{
				continue;
			}
			FDreamCityGrammarOutput& Output = Street.Output;
			TBitArray<> InstanceGone(false, Output.Instances.Num());
			TBitArray<> PointGone(false, Output.Points.Num());
			TSet<FString> Groups;
			bool bAny = false;
			// The pieces that reach what is kept clear: the base of each one's box, from the bottom of the box to its top.
			for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
			{
				const FDreamCityGrammarInstance& Instance = Output.Instances[Index];
				const FDreamCityKitSlot* Slot = Instance.Slot.IsNone() ? nullptr : SlotOf(Street.Profile, Instance.Slot);
				if (!Slot)
				{
					continue;
				}
				FVector Corners[8];
				double Bottom = TNumericLimits<double>::Max();
				double Top = -TNumericLimits<double>::Max();
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					const FVector Local((Corner & 1 ? Slot->Size.X : 0.0) - Slot->Pivot.X, (Corner & 2 ? Slot->Size.Y : 0.0) - Slot->Pivot.Y,
						(Corner & 4 ? Slot->Size.Z : 0.0) - Slot->Pivot.Z);
					Corners[Corner] = Instance.Transform.TransformPosition(Local);
					Bottom = FMath::Min(Bottom, Corners[Corner].Z);
					Top = FMath::Max(Top, Corners[Corner].Z);
				}
				const FVector2D Footprint[] = { FVector2D(Corners[0]), FVector2D(Corners[1]), FVector2D(Corners[3]), FVector2D(Corners[2]) };
				if (Reaches(Footprint, Bottom, Top))
				{
					InstanceGone[Index] = true;
					bAny = true;
					if (!Instance.Path.IsEmpty())
					{
						Groups.Add(FString(GroupOf(Instance.Path)));
					}
				}
			}
			// The points marked as high as one, rising from the street under them.
			const bool bCorner = Street.IsCorner() && Network.Nodes.IsValidIndex(Street.Node);
			const bool bRoad = !Street.IsCorner() && Network.SubEdges.IsValidIndex(Street.SubEdge);
			for (int32 Index = 0; Index < Output.Points.Num(); ++Index)
			{
				const FDreamCityGrammarPoint& Point = Output.Points[Index];
				const FVector At = Point.Transform.GetLocation();
				const double Ground = bCorner ? Network.Nodes[Street.Node].Position.Z
					: bRoad ? HeightNear(Network.SubEdges[Street.SubEdge].Points, FVector2D(At)) : At.Z - 1.0;
				const FVector2D Place[] = { FVector2D(At) };
				if (Reaches(Place, FMath::Min(Ground, At.Z - 1.0), At.Z))
				{
					PointGone[Index] = true;
					bAny = true;
					if (!Point.Path.IsEmpty())
					{
						Groups.Add(FString(GroupOf(Point.Path)));
					}
				}
			}
			if (!bAny)
			{
				continue;
			}
			// And what stands with them.
			for (int32 Index = 0; !Groups.IsEmpty() && Index < Output.Instances.Num(); ++Index)
			{
				const FString& Path = Output.Instances[Index].Path;
				InstanceGone[Index] = InstanceGone[Index] || (!Path.IsEmpty() && Groups.Contains(FString(GroupOf(Path))));
			}
			for (int32 Index = 0; !Groups.IsEmpty() && Index < Output.Points.Num(); ++Index)
			{
				const FString& Path = Output.Points[Index].Path;
				PointGone[Index] = PointGone[Index] || (!Path.IsEmpty() && Groups.Contains(FString(GroupOf(Path))));
			}
			// What the rules said for settling them goes with them.
			TSet<FDreamCityId> Left;
			for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
			{
				if (InstanceGone[Index])
				{
					Left.Add(Output.Instances[Index].Instance);
				}
			}
			for (int32 Index = 0; Index < Output.Points.Num(); ++Index)
			{
				if (PointGone[Index])
				{
					Left.Add(Output.Points[Index].Instance);
				}
			}
			Output.Settles.RemoveAll([&Left](const FDreamCityGrammarSettle& Settle) { return Left.Contains(Settle.Of); });
			const auto KeepOf = [](const TBitArray<>& Gone, auto& Items)
			{
				if (Items.Num() != Gone.Num())
				{
					return;
				}
				for (int32 Index = Gone.Num() - 1; Index >= 0; --Index)
				{
					if (Gone[Index])
					{
						Items.RemoveAt(Index);
					}
				}
			};
			KeepOf(InstanceGone, Street.InstanceAlong);
			KeepOf(InstanceGone, Street.InstanceAcross);
			KeepOf(InstanceGone, Output.Instances);
			KeepOf(PointGone, Street.PointRoads);
			KeepOf(PointGone, Street.PointAlong);
			KeepOf(PointGone, Street.PointAcross);
			KeepOf(PointGone, Output.Points);
		}
	}
}

FDreamCityCeiling FDreamCityCeiling::Level(TArray<FVector2D> Ring, const double Underside, const double Depth)
{
	FDreamCityCeiling Ceiling;
	Ceiling.Bounds = FBox2D(Ring);
	Ceiling.Ring = MoveTemp(Ring);
	Ceiling.Underside = Underside;
	Ceiling.Depth = Depth;
	return Ceiling;
}

FDreamCityCeiling FDreamCityCeiling::Stretch(const FVector& LeftA, const FVector& RightA, const FVector& RightB, const FVector& LeftB, const double Offset, const double Depth)
{
	FDreamCityCeiling Ceiling = Level({ FVector2D(LeftA), FVector2D(RightA), FVector2D(RightB), FVector2D(LeftB) }, (LeftA.Z + RightA.Z) * 0.5 + Offset, Depth);
	const FVector MiddleA = (LeftA + RightA) * 0.5;
	const FVector MiddleB = (LeftB + RightB) * 0.5;
	const FVector2D Along = FVector2D(MiddleB) - FVector2D(MiddleA);
	const double Length2 = Along.SizeSquared();
	Ceiling.Origin = FVector2D(MiddleA);
	Ceiling.Rise = Length2 > 1.0 ? Along * ((MiddleB.Z - MiddleA.Z) / Length2) : FVector2D::ZeroVector;
	return Ceiling;
}

FDreamCityCeilings::FDreamCityCeilings(TArray<FDreamCityCeiling> InCeilings)
	: Ceilings(MoveTemp(InCeilings))
{
	using namespace DreamCityCeilingsPrivate;
	Ceilings.RemoveAll([](const FDreamCityCeiling& Ceiling) { return Ceiling.Ring.Num() < 3 || !Ceiling.Bounds.bIsValid; });
	for (int32 Index = 0; Index < Ceilings.Num(); ++Index)
	{
		const FIntPoint From = SquareOf(Ceilings[Index].Bounds.Min);
		const FIntPoint To = SquareOf(Ceilings[Index].Bounds.Max);
		for (int32 X = From.X; X <= To.X; ++X)
		{
			for (int32 Y = From.Y; Y <= To.Y; ++Y)
			{
				Squares.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

template <typename FunctionType>
bool FDreamCityCeilings::AnyNear(const FBox2D& Box, FunctionType&& Test) const
{
	using namespace DreamCityCeilingsPrivate;
	const FIntPoint From = SquareOf(Box.Min);
	const FIntPoint To = SquareOf(Box.Max);
	for (int32 X = From.X; X <= To.X; ++X)
	{
		for (int32 Y = From.Y; Y <= To.Y; ++Y)
		{
			const TArray<int32>* Here = Squares.Find(FIntPoint(X, Y));
			for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
			{
				const FDreamCityCeiling& Ceiling = Ceilings[(*Here)[Index]];
				if (Ceiling.Bounds.Intersect(Box) && Test(Ceiling))
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool FDreamCityCeilings::Reaches(const TConstArrayView<FVector2D> Footprint, const double Bottom, const double Top) const
{
	if (Footprint.IsEmpty() || Ceilings.IsEmpty())
	{
		return false;
	}
	FBox2D Box(ForceInit);
	for (const FVector2D& Point : Footprint)
	{
		Box += Point;
	}
	const FVector2D Middle = Box.GetCenter();
	return AnyNear(Box, [&](const FDreamCityCeiling& Ceiling)
	{
		const double Under = Ceiling.UndersideAt(Middle);
		return Bottom < Under && Top > Under - DreamCity::CeilingRoom && DreamCityCeilingsPrivate::Overlap(Ceiling.Ring, Footprint);
	});
}

bool FDreamCityCeilings::Holds(const FVector& Point) const
{
	const FVector2D At(Point);
	return !Ceilings.IsEmpty() && AnyNear(FBox2D(At, At), [&](const FDreamCityCeiling& Ceiling)
	{
		const double Under = Ceiling.UndersideAt(At);
		return Point.Z > Under - DreamCity::CeilingRoom && Point.Z < Under + Ceiling.Depth && DreamCityGeometry::PointInRing(At, Ceiling.Ring);
	});
}

namespace DreamCity
{
	FDreamCityCeilings Ceilings(const FDreamCityLayout& Layout)
	{
		TArray<FDreamCityCeiling> Out;
		AddCeilings(Layout, TConstArrayView<double>(), Out);
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Values.Contains(LotValues::Over) && Lot.Polygon.Num() >= 3)
			{
				Out.Add(FDreamCityCeiling::Level(Lot.Polygon, Lot.BaseZ, FMath::Max(Lot.Values.FindRef(LotValues::Height), 0.0)));
			}
		}
		for (const FDreamCitySkybridge& Bridge : Layout.Skybridges)
		{
			const FVector2D Way = FVector2D(Bridge.To - Bridge.From).GetSafeNormal();
			if (Way.IsNearlyZero())
			{
				continue;
			}
			const FVector2D Half = FVector2D(-Way.Y, Way.X) * (Bridge.Width * 0.5);
			const FVector2D From(Bridge.From);
			const FVector2D To(Bridge.To);
			Out.Add(FDreamCityCeiling::Level({ From - Half, To - Half, To + Half, From + Half }, Bridge.From.Z - SkybridgeSlab, SkybridgeSlab + SkybridgeHeadroom + SkybridgeRoof));
		}
		for (const FDreamCityDeck& Deck : Layout.Decks)
		{
			if (Deck.Outline.Num() >= 3)
			{
				Out.Add(FDreamCityCeiling::Level(Deck.Outline, Deck.Z - DeckSlab, DeckSlab));
			}
		}
		return FDreamCityCeilings(MoveTemp(Out));
	}

	void KeepUnderCeilings(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const FDreamCityCeilings& Ceilings,
		const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf)
	{
		using namespace DreamCityCeilingsPrivate;
		if (Ceilings.IsEmpty())
		{
			return;
		}
		LeaveOut(Streets, Layout, SlotOf, [](const FDreamCityDressedStreet&) { return false; },
			[&Ceilings](const TConstArrayView<FVector2D> Footprint, const double Bottom, const double Top) { return Ceilings.Reaches(Footprint, Bottom, Top); });
	}

	void KeepClearOf(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const TConstArrayView<TArray<FVector2D>> Rings,
		const TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf)
	{
		using namespace DreamCityCeilingsPrivate;
		if (Rings.IsEmpty())
		{
			return;
		}
		TArray<FBox2D> Bounds;
		for (const TArray<FVector2D>& Ring : Rings)
		{
			FBox2D& Box = Bounds.Add_GetRef(FBox2D(ForceInit));
			for (const FVector2D& Corner : Ring)
			{
				Box += Corner;
			}
		}
		LeaveOut(Streets, Layout, SlotOf, [](const FDreamCityDressedStreet& Street) { return Street.IsStop(); },
			[&Rings, &Bounds](const TConstArrayView<FVector2D> Footprint, double, double)
			{
				FBox2D Box(ForceInit);
				for (const FVector2D& Corner : Footprint)
				{
					Box += Corner;
				}
				for (int32 Index = 0; Index < Rings.Num(); ++Index)
				{
					if (Bounds[Index].Intersect(Box) && Overlap(Rings[Index], Footprint))
					{
						return true;
					}
				}
				return false;
			});
	}
}
