// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLayoutIds.h"

namespace DreamCityIds
{
	namespace
	{
		FMade Make(const FDreamCityIdBuilder& Builder)
		{
			return { Builder.Build(), Builder.Recipe() };
		}

		const FDreamCityId& Smaller(const FDreamCityId& A, const FDreamCityId& B)
		{
			return B < A ? B : A;
		}

		const FDreamCityId& Larger(const FDreamCityId& A, const FDreamCityId& B)
		{
			return B < A ? A : B;
		}
	}

	FMade Source(const FGuid& Guid, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Source, FDreamCityId(), bRecord).Guid(Guid));
	}

	FMade ParentEdge(const FDreamCityId& Source, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Edge, FDreamCityId(), bRecord).Id(Source));
	}

	FMade EndNode(const FDreamCityId& Edge, const bool bStart, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Node, FDreamCityId(), bRecord).Id(Edge).Text(bStart ? TEXT("start") : TEXT("end")));
	}

	FMade CrossingNode(const FDreamCityId& A, const FDreamCityId& B, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Node, FDreamCityId(), bRecord).Id(Smaller(A, B)).Id(Larger(A, B)).Int(Ordinal));
	}

	FMade SelfCrossingNode(const FDreamCityId& Edge, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Node, FDreamCityId(), bRecord).Id(Edge).Id(Edge).Int(Ordinal));
	}

	FMade JunctionNode(const TConstArrayView<FDreamCityId> Parents, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Node, FDreamCityId(), bRecord);
		Builder.IdSet(Parents);
		if (Ordinal != INDEX_NONE)
		{
			Builder.Int(Ordinal);
		}
		return Make(Builder);
	}

	FMade SubEdge(const FDreamCityId& Parent, const FDreamCityId& NodeA, const FDreamCityId& NodeB, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, FDreamCityId(), bRecord);
		Builder.Id(Parent).Id(Smaller(NodeA, NodeB)).Id(Larger(NodeA, NodeB));
		if (Ordinal != INDEX_NONE)
		{
			Builder.Int(Ordinal);
		}
		return Make(Builder);
	}

	FMade Face(const TConstArrayView<FDreamCityId> Parents, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Face, FDreamCityId(), bRecord);
		Builder.IdSet(Parents);
		if (Ordinal != INDEX_NONE)
		{
			Builder.Int(Ordinal);
		}
		return Make(Builder);
	}

	FMade Face(const TConstArrayView<FDreamCityId> Parents, const TConstArrayView<FDreamCityId> Corners, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Face, FDreamCityId(), bRecord);
		Builder.IdSet(Parents).IdSet(Corners);
		if (Ordinal != INDEX_NONE)
		{
			Builder.Int(Ordinal);
		}
		return Make(Builder);
	}

	FMade FrontageLot(const FDreamCityId& Face, const FDreamCityId& Edge, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Face).Id(Edge).Int(Ordinal));
	}

	FMade InnerLot(const FDreamCityId& Face, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Face).Text(TEXT("inner")).Int(Ordinal));
	}

	FMade WholeLot(const FDreamCityId& Face, const FDreamCityId& Edge, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord);
		Builder.Id(Face).Text(TEXT("whole"));
		if (Edge.IsValid())
		{
			Builder.Id(Edge);
		}
		else
		{
			Builder.Text(TEXT("inner"));
		}
		return Make(Builder.Int(Ordinal));
	}

	FMade LotPiece(const FDreamCityId& Building, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Building).Text(TEXT("piece")).Int(Ordinal));
	}

	FMade Yard(const FDreamCityId& Lot, const int32 Cell, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Lot).Text(TEXT("yard")).Int(Cell).Int(Ordinal));
	}

	FMade WholeYard(const FDreamCityId& Lot, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Lot).Text(TEXT("yard")).Text(TEXT("whole")));
	}

	FMade Way(const FDreamCityId& Point, const int32 Ordinal, const bool bRecord)
	{
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord);
		Builder.Id(Point).Text(TEXT("way"));
		if (Ordinal > 0)
		{
			Builder.Int(Ordinal);
		}
		return Make(Builder);
	}

	FMade OpenLand(const FDreamCityId& Block, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Block).Text(TEXT("open land")).Int(Ordinal));
	}

	FMade LotOver(const FDreamCityId& Piece, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Id(Piece).Text(TEXT("over")));
	}

	FMade Street(const FDreamCityId& Anchor, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Street, FDreamCityId(), bRecord).Id(Anchor));
	}

	FMade LotSpan(const FDreamCityId& A, const FDreamCityId& B, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), bRecord).Text(TEXT("span")).Id(Smaller(A, B)).Id(Larger(A, B)));
	}

	FMade Party(const FDreamCityId& A, const FDreamCityId& B, const int32 Ordinal, const bool bRecord)
	{
		return Make(FDreamCityIdBuilder(EDreamCityIdKind::Party, FDreamCityId(), bRecord).Id(Smaller(A, B)).Id(Larger(A, B)).Int(Ordinal));
	}

	FDreamCityIdentityRecord Record(const FMade& Made, const FDreamCityId& Parent, const bool bPositionAnchored)
	{
		FDreamCityIdentityRecord Record;
		Record.Id = Made.Id;
		Record.Recipe = Made.Recipe;
		Record.Parent = Parent;
		Record.bPositionAnchored = bPositionAnchored;
		return Record;
	}

	void FindCollisions(const TConstArrayView<FDreamCityIdentityRecord> Records, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TArray<int32> Order;
		Order.Reserve(Records.Num());
		for (int32 Index = 0; Index < Records.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.Sort([&Records](const int32 A, const int32 B)
		{
			return Records[A].Id != Records[B].Id ? Records[A].Id < Records[B].Id : A < B;
		});
		for (int32 Index = 0; Index < Order.Num();)
		{
			int32 End = Index + 1;
			while (End < Order.Num() && Records[Order[End]].Id == Records[Order[Index]].Id)
			{
				++End;
			}
			if (End - Index > 1)
			{
				const FDreamCityIdentityRecord& First = Records[Order[Index]];
				const FDreamCityIdentityRecord& Second = Records[Order[Index + 1]];
				FDreamCityDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
				Diagnostic.Code = TEXT("DCT5103");
				Diagnostic.Message = FString::Printf(TEXT("%d things share the identity %s (recipes \"%s\" and \"%s\"). A road copied with its source GUID is the usual cause: give the copy a new one."),
					End - Index, *First.Id.ToString(), *First.Recipe, *Second.Recipe);
				Diagnostic.Ids = { First.Id };
			}
			Index = End;
		}
	}
}
