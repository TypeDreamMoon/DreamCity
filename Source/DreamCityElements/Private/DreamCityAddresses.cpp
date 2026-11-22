// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAddresses.h"

#include "Algo/BinarySearch.h"
#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityNamedStreets.h"

namespace DreamCityAddressesPrivate
{
	using namespace DreamCity::Addresses;

	FVector2D Flat(const FVector& Point)
	{
		return FVector2D(Point.X, Point.Y);
	}

	/** A door, or a lot with none meeting a street, numbered on a street. */
	struct FEntry
	{
		/** Indices into the layout's lots and connections; Connection INDEX_NONE for a lot's own. */
		int32 Lot = INDEX_NONE;
		int32 Connection = INDEX_NONE;

		/** Its place among its lot's doors (DreamCity::DoorsOf), -1 for a lot's own. */
		int32 Ordinal = -1;

		int32 Street = INDEX_NONE;
		double Along = 0;
		bool bLeft = false;

		/** Its lot's first door on the street, the one its number is shared from: itself where it is that door. */
		int32 Head = INDEX_NONE;

		int32 Number = 0;
		int32 Sub = 0;
	};

	/** Where the front of a lot with no door meeting a street is: its first edge facing a street, by the lot's own order --
	 *  Polygon[0] starts its front -- the pole an inner lot reaches its street by among them. */
	bool FrontOf(const FDreamCityLot& Lot, const TMap<FDreamCityId, int32>& ParentById, const TConstArrayView<int32> StreetOfParent, int32& OutStreet, FVector2D& OutMiddle)
	{
		const int32 Count = FMath::Min(Lot.Edges.Num(), Lot.Polygon.Num());
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FDreamCityLotEdge& Each = Lot.Edges[Edge];
			if (Each.Category != EDreamCityEdgeCategory::Front || !Each.Neighbor.IsValid())
			{
				continue;
			}
			const int32* Parent = ParentById.Find(Each.Neighbor);
			const int32 Street = Parent && StreetOfParent.IsValidIndex(*Parent) ? StreetOfParent[*Parent] : INDEX_NONE;
			if (Street != INDEX_NONE)
			{
				OutStreet = Street;
				OutMiddle = (Lot.Polygon[Edge] + Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()]) * 0.5;
				return true;
			}
		}
		return false;
	}

	FVector2D Middle(const TConstArrayView<FVector2D> Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point;
		}
		return Ring.IsEmpty() ? Sum : Sum / Ring.Num();
	}
}

namespace DreamCity::Addresses
{
	FString PlateOf(const FDreamCityAddress& Address, const FDreamCityNumbering& Numbering)
	{
		FString Number = FString::FromInt(Address.Number);
		if (Address.Sub > 0)
		{
			Number = Numbering.Sub.Replace(TEXT("{n}"), *Number, ESearchCase::CaseSensitive).Replace(TEXT("{sub}"), *FString::FromInt(Address.Sub), ESearchCase::CaseSensitive);
		}
		return Numbering.Plate.Replace(TEXT("{n}"), *Number, ESearchCase::CaseSensitive);
	}

	TArray<FDreamCityDoorPlate> PlatesOf(const TConstArrayView<FDreamCityConnection> Connections, const TConstArrayView<FDreamCityAddress> Addresses,
		const TConstArrayView<FDreamCityNamedStreet> Streets)
	{
		TArray<FDreamCityDoorPlate> Out;
		for (const FDreamCityAddress& Address : Addresses)
		{
			if (Connections.IsValidIndex(Address.Connection) && Streets.IsValidIndex(Address.Street) && Connections[Address.Connection].Source.IsValid())
			{
				Out.Add({ Connections[Address.Connection].Source, PlateOf(Address, Streets[Address.Street].Numbering) });
			}
		}
		Out.Sort([](const FDreamCityDoorPlate& A, const FDreamCityDoorPlate& B) { return A.Door < B.Door; });
		return Out;
	}

	const FDreamCityDoorPlate* FindPlate(const TConstArrayView<FDreamCityDoorPlate> Plates, const FDreamCityId& Door)
	{
		const int32 At = Algo::LowerBoundBy(Plates, Door, &FDreamCityDoorPlate::Door);
		return Plates.IsValidIndex(At) && Plates[At].Door == Door ? &Plates[At] : nullptr;
	}

	TArray<FVector2D> LineOf(const FDreamCityNetwork& Network, const FDreamCityNamedStreet& Street)
	{
		using namespace DreamCityAddressesPrivate;
		TArray<FVector2D> Line;
		for (int32 Index = 0; Index < Street.Parents.Num() && Index < Street.Forward.Num(); ++Index)
		{
			if (!Network.ParentEdges.IsValidIndex(Street.Parents[Index]))
			{
				continue;
			}
			const TArray<FVector>& Points = Network.ParentEdges[Street.Parents[Index]].Points;
			const int32 Count = Points.Num();
			for (int32 Step = 0; Step < Count; ++Step)
			{
				const FVector2D Point = Flat(Points[Street.Forward[Index] ? Step : Count - 1 - Step]);
				if (Line.IsEmpty() || !Line.Last().Equals(Point, 1.0))
				{
					Line.Add(Point);
				}
			}
		}
		return Line;
	}

	FStreetPlace PlaceOn(const TConstArrayView<FVector2D> Line, const FVector2D& Point)
	{
		FStreetPlace Out;
		FVector2D Nearest = Line.IsEmpty() ? Point : Line[0];
		double Walked = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A = Line[Index];
			const FVector2D Segment = Line[Index + 1] - A;
			const double Length = Segment.Size();
			const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Segment) / (Length * Length), 0.0, 1.0) : 0.0;
			const FVector2D On = A + Segment * T;
			const double Off = FVector2D::Distance(Point, On);
			if (Off < Out.Off)
			{
				Out.Off = Off;
				Out.Along = Walked + Length * T;
				Out.Way = Length > 0.0 ? Segment / Length : Out.Way;
				Nearest = On;
			}
			Walked += Length;
		}
		Out.bLeft = FVector2D::CrossProduct(Out.Way, Point - Nearest) > 0.0;
		return Out;
	}

	int32 NumberAt(const double Along, const bool bLeft, const FDreamCityNumbering& Numbering)
	{
		return 2 * FMath::FloorToInt32(FMath::Max(Along, 0.0) / FMath::Max(Numbering.Step, 1.0)) + (bLeft == Numbering.bOddLeft ? 1 : 2);
	}

	void Number(FDreamCityLayout& Layout, TArray<FCrowded>* OutCrowded)
	{
		using namespace DreamCityAddressesPrivate;
		Layout.Addresses.Reset();
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			Lot.Address = INDEX_NONE;
		}
		const FDreamCityNetwork& Network = Layout.Network;
		const TArray<FDreamCityNamedStreet>& Streets = Layout.NamedStreets;
		const TArray<FDreamCityConnection>& Connections = Layout.Connections;
		if (Streets.IsEmpty())
		{
			return;
		}

		// Each parent edge's street, and each street's line; the network by identity.
		TArray<int32> StreetOfParent;
		StreetOfParent.Init(INDEX_NONE, Network.ParentEdges.Num());
		TArray<TArray<FVector2D>> Lines;
		Lines.SetNum(Streets.Num());
		for (int32 Street = 0; Street < Streets.Num(); ++Street)
		{
			for (const int32 Parent : Streets[Street].Parents)
			{
				if (StreetOfParent.IsValidIndex(Parent))
				{
					StreetOfParent[Parent] = Street;
				}
			}
			Lines[Street] = LineOf(Network, Streets[Street]);
		}
		TMap<FDreamCityId, int32> ParentById;
		for (int32 Parent = 0; Parent < Network.ParentEdges.Num(); ++Parent)
		{
			ParentById.Add(Network.ParentEdges[Parent].Id, Parent);
		}
		TMap<FDreamCityId, int32> SubEdgeById;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			SubEdgeById.Add(Network.SubEdges[SubEdge].Id, SubEdge);
		}

		// Each lot's doors on the streets they meet, the first of them on each street its head there; a lot with none, where its
		// front is; and the lots reaching no street.
		const TMap<FDreamCityId, TArray<int32>> DoorsByLot = DreamCity::DoorsByLot(Network, Connections);
		TArray<FEntry> Entries;
		TArray<int32> AddressOf;
		AddressOf.Init(INDEX_NONE, Layout.Lots.Num());
		TArray<int32> Reaching;
		for (int32 LotIndex = 0; LotIndex < Layout.Lots.Num(); ++LotIndex)
		{
			const FDreamCityLot& Lot = Layout.Lots[LotIndex];
			const TArray<int32>* Doors = DoorsByLot.Find(Lot.Id);
			const int32 Main = Doors ? DreamCity::MainDoor(Connections, *Doors) : INDEX_NONE;
			const int32 First = Entries.Num();
			for (int32 Ordinal = 0; Doors && Ordinal < Doors->Num(); ++Ordinal)
			{
				const FDreamCityConnection& Door = Connections[(*Doors)[Ordinal]];
				const int32* SubEdge = Door.bConnected ? SubEdgeById.Find(Door.Road) : nullptr;
				const int32 Parent = SubEdge ? Network.SubEdges[*SubEdge].ParentIndex : INDEX_NONE;
				const int32 Street = StreetOfParent.IsValidIndex(Parent) ? StreetOfParent[Parent] : INDEX_NONE;
				if (Street == INDEX_NONE || Lines[Street].Num() < 2)
				{
					continue;
				}
				FEntry& Entry = Entries.AddDefaulted_GetRef();
				Entry.Lot = LotIndex;
				Entry.Connection = (*Doors)[Ordinal];
				Entry.Ordinal = Ordinal;
				Entry.Street = Street;
				// Along the street where it meets it; on the side the door stands.
				Entry.Along = PlaceOn(Lines[Street], Flat(Door.StreetLine)).Along;
				Entry.bLeft = PlaceOn(Lines[Street], Flat(Door.From)).bLeft;
			}
			for (int32 Each = First; Each < Entries.Num(); ++Each)
			{
				// Its main door heads its doors on its street, else its first there.
				int32 Head = INDEX_NONE;
				for (int32 Other = First; Other < Entries.Num() && Head == INDEX_NONE; ++Other)
				{
					Head = Entries[Other].Street == Entries[Each].Street && Entries[Other].Connection == Main ? Other : INDEX_NONE;
				}
				for (int32 Other = First; Other < Entries.Num() && Head == INDEX_NONE; ++Other)
				{
					Head = Entries[Other].Street == Entries[Each].Street ? Other : INDEX_NONE;
				}
				Entries[Each].Head = Head;
			}
			if (Entries.Num() > First)
			{
				// Its address: its main door's, else its first door's that has one.
				AddressOf[LotIndex] = First;
				for (int32 Each = First; Each < Entries.Num(); ++Each)
				{
					AddressOf[LotIndex] = Entries[Each].Connection == Main ? Each : AddressOf[LotIndex];
				}
				continue;
			}
			int32 Street = INDEX_NONE;
			FVector2D Front;
			if (!FrontOf(Lot, ParentById, StreetOfParent, Street, Front) || Lines[Street].Num() < 2)
			{
				Reaching.Add(LotIndex);
				continue;
			}
			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Lot = LotIndex;
			Entry.Street = Street;
			Entry.Along = PlaceOn(Lines[Street], Front).Along;
			Entry.bLeft = PlaceOn(Lines[Street], Middle(Lot.Polygon)).bLeft;
			Entry.Head = Entries.Num() - 1;
			AddressOf[LotIndex] = Entry.Head;
		}

		// Along each street from where it starts, each lot's head there takes its number: where a door before it has it, the next
		// on its side, and where that is had too, the number shared.
		TMap<TPair<int32, int32>, int32> Sharing;
		const auto Give = [&Sharing, &Entries](const int32 Each, const int32 Number)
		{
			int32& Doors = Sharing.FindOrAdd({ Entries[Each].Street, Number });
			Entries[Each].Number = Number;
			Entries[Each].Sub = Doors++;
		};
		const auto InOrder = [&Entries, &Layout](const int32 A, const int32 B)
		{
			const FEntry& X = Entries[A];
			const FEntry& Y = Entries[B];
			if (X.Street != Y.Street)
			{
				return X.Street < Y.Street;
			}
			const int64 XAlong = FMath::RoundToInt64(X.Along);
			const int64 YAlong = FMath::RoundToInt64(Y.Along);
			if (XAlong != YAlong)
			{
				return XAlong < YAlong;
			}
			const FDreamCityId& XLot = Layout.Lots[X.Lot].Id;
			const FDreamCityId& YLot = Layout.Lots[Y.Lot].Id;
			return XLot != YLot ? XLot < YLot : X.Ordinal < Y.Ordinal;
		};
		TArray<int32> Heads;
		TArray<int32> Others;
		for (int32 Each = 0; Each < Entries.Num(); ++Each)
		{
			(Entries[Each].Head == Each ? Heads : Others).Add(Each);
		}
		Heads.Sort(InOrder);
		Others.Sort(InOrder);
		// The numbers the heads stand at themselves: a number a head stands at is no door's to take before it.
		TSet<TPair<int32, int32>> StandAt;
		for (const int32 Each : Heads)
		{
			StandAt.Add({ Entries[Each].Street, NumberAt(Entries[Each].Along, Entries[Each].bLeft, Streets[Entries[Each].Street].Numbering) });
		}
		TMap<TPair<int32, bool>, int32> LastOnSide;
		for (const int32 Each : Heads)
		{
			const FEntry& Entry = Entries[Each];
			const int32 Own = NumberAt(Entry.Along, Entry.bLeft, Streets[Entry.Street].Numbering);
			const int32* Last = LastOnSide.Find({ Entry.Street, Entry.bLeft });
			int32 Number = Own;
			if (Sharing.Contains({ Entry.Street, Own }))
			{
				// Its own had: the next on its side, where no head stands at it and no door has it; else the last given on its side,
				// shared, so that the numbers along a side never go back.
				const int32 Next = Own + 2;
				Number = !StandAt.Contains({ Entry.Street, Next }) && !Sharing.Contains({ Entry.Street, Next }) ? Next : (Last ? *Last : Own);
			}
			Give(Each, Number);
			LastOnSide.Add({ Entry.Street, Entry.bLeft }, Number);
		}
		// A lot's other doors on a street: their own numbers, where no door has them and no head stands at them; else its head's,
		// shared.
		for (const int32 Each : Others)
		{
			const FEntry& Entry = Entries[Each];
			const int32 Own = NumberAt(Entry.Along, Entry.bLeft, Streets[Entry.Street].Numbering);
			const bool bTaken = Sharing.Contains({ Entry.Street, Own }) || StandAt.Contains({ Entry.Street, Own });
			Give(Each, bTaken ? Entries[Entry.Head].Number : Own);
		}

		// A lot reaching no street shares the number of the nearest lot that has one.
		TArray<int32> Numbered;
		for (int32 LotIndex = 0; LotIndex < Layout.Lots.Num(); ++LotIndex)
		{
			if (AddressOf[LotIndex] != INDEX_NONE)
			{
				Numbered.Add(LotIndex);
			}
		}
		TArray<FVector2D> Middles;
		Middles.SetNum(Layout.Lots.Num());
		for (int32 LotIndex = 0; LotIndex < Layout.Lots.Num(); ++LotIndex)
		{
			Middles[LotIndex] = Middle(Layout.Lots[LotIndex].Polygon);
		}
		for (const int32 LotIndex : Reaching)
		{
			int32 Nearest = INDEX_NONE;
			double Best = TNumericLimits<double>::Max();
			for (const int32 Other : Numbered)
			{
				const double Distance = FVector2D::DistSquared(Middles[LotIndex], Middles[Other]);
				if (Distance < Best)
				{
					Best = Distance;
					Nearest = Other;
				}
			}
			if (Nearest == INDEX_NONE)
			{
				continue;
			}
			const FEntry Near = Entries[AddressOf[Nearest]];
			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Lot = LotIndex;
			Entry.Street = Near.Street;
			Entry.Along = Near.Along;
			Entry.bLeft = Near.bLeft;
			Entry.Head = Entries.Num() - 1;
			AddressOf[LotIndex] = Entry.Head;
			Give(Entry.Head, Near.Number);
		}

		// The addresses by street, number and sub; each lot's.
		TArray<int32> Order;
		Order.Reserve(Entries.Num());
		for (int32 Each = 0; Each < Entries.Num(); ++Each)
		{
			Order.Add(Each);
		}
		Order.Sort([&Entries](const int32 A, const int32 B)
		{
			const FEntry& X = Entries[A];
			const FEntry& Y = Entries[B];
			return X.Street != Y.Street ? X.Street < Y.Street : (X.Number != Y.Number ? X.Number < Y.Number : X.Sub < Y.Sub);
		});
		TArray<int32> IndexOf;
		IndexOf.Init(INDEX_NONE, Entries.Num());
		Layout.Addresses.Reserve(Order.Num());
		for (const int32 Each : Order)
		{
			const FEntry& Entry = Entries[Each];
			IndexOf[Each] = Layout.Addresses.Num();
			FDreamCityAddress& Address = Layout.Addresses.AddDefaulted_GetRef();
			Address.Lot = Layout.Lots[Entry.Lot].Id;
			Address.Id = FDreamCityIdBuilder(EDreamCityIdKind::Address).Id(Address.Lot).Int(Entry.Ordinal).Build();
			Address.Connection = Entry.Connection;
			Address.Street = Entry.Street;
			Address.Number = Entry.Number;
			Address.Sub = Entry.Sub;
			Address.bOdd = Entry.Number % 2 == 1;
			Address.Along = Entry.Along;
		}
		for (int32 LotIndex = 0; LotIndex < Layout.Lots.Num(); ++LotIndex)
		{
			Layout.Lots[LotIndex].Address = AddressOf[LotIndex] != INDEX_NONE ? IndexOf[AddressOf[LotIndex]] : INDEX_NONE;
		}

		// Of each street, its most crowded number, where that is crowded.
		if (OutCrowded)
		{
			TMap<int32, FCrowded> Most;
			for (const TPair<TPair<int32, int32>, int32>& Each : Sharing)
			{
				if (Each.Value < CrowdedAt)
				{
					continue;
				}
				FCrowded& Kept = Most.FindOrAdd(Each.Key.Key);
				if (Each.Value > Kept.Doors || (Each.Value == Kept.Doors && Each.Key.Value < Kept.Number))
				{
					Kept = { Each.Key.Key, Each.Key.Value, Each.Value };
				}
			}
			for (const TPair<int32, FCrowded>& Each : Most)
			{
				OutCrowded->Add(Each.Value);
			}
			OutCrowded->Sort([](const FCrowded& A, const FCrowded& B) { return A.Street < B.Street; });
		}
	}
}

namespace DreamCityAddressesPrivate
{
	/** Where Street, Number and Sub fall among the addresses, as they are sorted. */
	bool Before(const FDreamCityAddress& Address, const int32 Street, const int32 Number, const int32 Sub)
	{
		return Address.Street != Street ? Address.Street < Street : (Address.Number != Number ? Address.Number < Number : Address.Sub < Sub);
	}

	int32 LowerBound(const TConstArrayView<FDreamCityAddress> Addresses, const int32 Street, const int32 Number, const int32 Sub)
	{
		int32 Low = 0;
		int32 High = Addresses.Num();
		while (Low < High)
		{
			const int32 Middle = Low + (High - Low) / 2;
			if (Before(Addresses[Middle], Street, Number, Sub))
			{
				Low = Middle + 1;
			}
			else
			{
				High = Middle;
			}
		}
		return Low;
	}
}

namespace DreamCity::Address
{
	const FDreamCityAddress* AddressOf(const UDreamCityData& City, const int32 Lot)
	{
		using namespace DreamCityAddressesPrivate;
		const int32 Index = City.Lots.IsValidIndex(Lot) ? City.Lots[Lot].Address : INDEX_NONE;
		return City.Addresses.IsValidIndex(Index) ? &City.Addresses[Index] : nullptr;
	}

	int32 StreetOf(const UDreamCityData& City, const int32 Lot)
	{
		const FDreamCityAddress* Address = AddressOf(City, Lot);
		return Address && City.Streets.IsValidIndex(Address->Street) ? Address->Street : INDEX_NONE;
	}

	int32 FindStreet(const UDreamCityData& City, const FString& Name)
	{
		const int32* Found = Name.IsEmpty() ? nullptr : City.StreetsByName().Find(Name);
		return Found ? *Found : INDEX_NONE;
	}

	int32 FindAddress(const UDreamCityData& City, const int32 Street, const int32 Number, const int32 Sub)
	{
		using namespace DreamCityAddressesPrivate;
		const int32 Index = LowerBound(City.Addresses, Street, Number, Sub);
		const bool bFound = City.Addresses.IsValidIndex(Index) && City.Addresses[Index].Street == Street && City.Addresses[Index].Number == Number
			&& City.Addresses[Index].Sub == Sub;
		return bFound ? Index : INDEX_NONE;
	}

	int32 DoorOf(const UDreamCityData& City, const int32 Address)
	{
		using namespace DreamCityAddressesPrivate;
		const int32 Door = City.Addresses.IsValidIndex(Address) ? City.Addresses[Address].Connection : INDEX_NONE;
		return City.Connections.IsValidIndex(Door) ? Door : INDEX_NONE;
	}

	TArray<int32> AddressesAlong(const UDreamCityData& City, const int32 Street, const int32 FromNumber, const int32 ToNumber)
	{
		using namespace DreamCityAddressesPrivate;
		TArray<int32> Out;
		for (int32 Index = LowerBound(City.Addresses, Street, FromNumber, 0); Index < City.Addresses.Num(); ++Index)
		{
			const FDreamCityAddress& Address = City.Addresses[Index];
			if (Address.Street != Street || Address.Number > ToNumber)
			{
				break;
			}
			Out.Add(Index);
		}
		return Out;
	}

	/** A street's name as the game's language writes it: StreetName, a street it branches off Depth streets out. */
	static FText StreetText(const TConstArrayView<FDreamCityNamedStreet> Streets, const int32 Index, const int32 Depth)
	{
		if (!Streets.IsValidIndex(Index) || Streets[Index].Name.IsEmpty())
		{
			return FText::GetEmpty();
		}
		const FDreamCityNamedStreet& Street = Streets[Index];
		// Made before its words were kept for a localization: its name as it is.
		if (Street.TextSpace.IsEmpty())
		{
			return FText::FromString(Street.Name);
		}
		// Its own words, where the city writes its name.
		if (Street.Format.IsEmpty())
		{
			return FText::AsLocalizable_Advanced(Street.TextSpace, FString::Printf(TEXT("street.%s"), *Street.Id.ToString()), Street.Name);
		}
		// Else its table's parts, as its name was filled from them (DreamCity::StreetNames::Fill).
		const FString Table = Street.Table.ToString();
		const FText Format = FText::AsLocalizable_Advanced(Street.TextSpace, FString::Printf(TEXT("names.%s.format.%s"), *Table, *Street.Class.ToString()), Street.Format);
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("stem"), Street.StemText.IsEmpty() ? FText::GetEmpty()
			: FText::AsLocalizable_Advanced(Street.TextSpace, FString::Printf(TEXT("names.%s.stem.%s"), *Table, *Street.StemText), Street.StemText));
		Arguments.Add(TEXT("parent"), Depth < 8 ? StreetText(Streets, Street.Branch, Depth + 1) : FText::GetEmpty());
		Arguments.Add(TEXT("n"), FText::AsCultureInvariant(FString::FromInt(Street.BranchNumber)));
		Arguments.Add(TEXT("seq"), Street.Seq > 0 ? FText::AsCultureInvariant(FString::FromInt(Street.Seq)) : FText::GetEmpty());
		const FText Named = FText::Format(Format, Arguments);
		if (Street.Seq <= 0 || Street.Format.Contains(TEXT("{seq}"), ESearchCase::CaseSensitive))
		{
			return Named;
		}
		// A sequence number its format has no place for follows it: after a word of letters, a space.
		const FString Written = Named.ToString();
		const bool bSpace = !Written.IsEmpty() && FChar::IsAlnum(Written[Written.Len() - 1]) && Written[Written.Len() - 1] < 0x80;
		return FText::Format(INVTEXT("{0}{1}{2}"), Named, FText::AsCultureInvariant(bSpace ? TEXT(" ") : TEXT("")), FText::AsCultureInvariant(FString::FromInt(Street.Seq)));
	}

	FText StreetName(const UDreamCityData& City, const int32 Street)
	{
		return StreetText(City.Streets, Street, 0);
	}

	FText FormatAddress(const UDreamCityData& City, const int32 Address)
	{
		using namespace DreamCityAddressesPrivate;
		if (!City.Addresses.IsValidIndex(Address) || !City.Streets.IsValidIndex(City.Addresses[Address].Street))
		{
			return FText::GetEmpty();
		}
		const FDreamCityAddress& Each = City.Addresses[Address];
		const FDreamCityNamedStreet& Street = City.Streets[Each.Street];
		const FDreamCityNumbering& Numbering = Street.Numbering;
		// Its table's formats translated where it has one; the defaults as they are.
		const auto Localized = [&Numbering](const TCHAR* Key, const FString& Source)
		{
			return Numbering.TextSpace.IsEmpty() || Numbering.Table.IsNone() ? FText::AsCultureInvariant(Source)
				: FText::AsLocalizable_Advanced(Numbering.TextSpace, FString::Printf(TEXT("names.%s.%s"), *Numbering.Table.ToString(), Key), Source);
		};
		FText Number = FText::AsCultureInvariant(FString::FromInt(Each.Number));
		if (Each.Sub > 0)
		{
			FFormatNamedArguments Shared;
			Shared.Add(TEXT("n"), Number);
			Shared.Add(TEXT("sub"), FText::AsCultureInvariant(FString::FromInt(Each.Sub)));
			Number = FText::Format(Localized(TEXT("sub"), Numbering.Sub), Shared);
		}
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("n"), Number);
		Arguments.Add(TEXT("street"), StreetText(City.Streets, Each.Street, 0));
		return FText::Format(Localized(TEXT("number"), Numbering.Format), Arguments);
	}
}
