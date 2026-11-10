// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotReshape.h"

#include "Algo/Reverse.h"
#include "DreamCityGeometry.h"
#include "DreamCityLot.h"

namespace DreamCityLotReshapePrivate
{
	/** How near an old edge's line a new edge lies, at both ends, to run along it, cm. */
	constexpr double Along = 10.0;

	double ToLine(const FVector2D& Point, const FVector2D& A, const FVector2D& B, double& OutT)
	{
		const FVector2D AB = B - A;
		OutT = AB.SizeSquared() > UE_SMALL_NUMBER ? FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared() : 0.0;
		return FVector2D::Distance(Point, A + AB * OutT);
	}
}

namespace DreamCity::Lots
{
	bool Reshape(FDreamCityLot& Lot, TConstArrayView<FVector2D> Outline)
	{
		using namespace DreamCityLotReshapePrivate;
		TArray<FVector2D> Ring(Outline);
		if (Ring.Num() < 3 || FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < UE_SMALL_NUMBER)
		{
			return false;
		}
		if (DreamCityGeometry::SignedArea(Ring) < 0.0)
		{
			Algo::Reverse(Ring);
		}
		TArray<FDreamCityLotEdge> Edges;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			FDreamCityLotEdge Edge;
			for (int32 Old = 0; Old < Lot.Polygon.Num() && Old < Lot.Edges.Num(); ++Old)
			{
				const FVector2D& P = Lot.Polygon[Old];
				const FVector2D& Q = Lot.Polygon[(Old + 1) % Lot.Polygon.Num()];
				double TA = 0;
				double TB = 0;
				if (ToLine(A, P, Q, TA) <= Along && ToLine(B, P, Q, TB) <= Along && TB > TA && FMath::Max(TA, 0.0) < FMath::Min(TB, 1.0))
				{
					Edge = Lot.Edges[Old];
					break;
				}
			}
			Edges.Add(MoveTemp(Edge));
		}
		Lot.Polygon = MoveTemp(Ring);
		Lot.Edges = MoveTemp(Edges);
		return true;
	}

	void GiveWay(TArray<FDreamCityLot>& Lots, const TConstArrayView<int32> Reshaped, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		TArray<int32> Gone;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			FDreamCityLot& Lot = Lots[Index];
			if (Lot.Polygon.Num() < 3)
			{
				continue;
			}
			const int32 Rank = Reshaped.IndexOfByKey(Index);
			const FBox2D Bounds(Lot.Polygon);
			TArray<DreamCityGeometry::FPolygon> Over;
			for (int32 Other = 0; Other < Reshaped.Num(); ++Other)
			{
				// A lot reshaped gives way to none reshaped after it, nor to itself.
				if (Other == Rank || (Rank != INDEX_NONE && Other > Rank))
				{
					continue;
				}
				const FDreamCityLot& By = Lots[Reshaped[Other]];
				if (By.Polygon.Num() >= 3 && FBox2D(By.Polygon).Intersect(Bounds))
				{
					Over.Add(DreamCityGeometry::RingPolygon(By.Polygon));
				}
			}
			if (Over.IsEmpty())
			{
				continue;
			}
			const DreamCityGeometry::FPolygon Own = DreamCityGeometry::RingPolygon(Lot.Polygon);
			const double Area = DreamCityGeometry::PolygonArea(Own);
			const TArray<DreamCityGeometry::FPolygon> Left = DreamCityGeometry::Difference({ Own }, Over);
			double Kept = 0;
			int32 Largest = INDEX_NONE;
			for (int32 Piece = 0; Piece < Left.Num(); ++Piece)
			{
				const double PieceArea = DreamCityGeometry::PolygonArea(Left[Piece]);
				if (PieceArea > Kept)
				{
					Kept = PieceArea;
					Largest = Piece;
				}
			}
			if (Kept >= Area - 1.0)
			{
				continue;
			}
			if (Largest == INDEX_NONE || Kept < Area * LeastShare || Kept < LeastArea)
			{
				FDreamCityDiagnostic Said;
				Said.Code = TEXT("DCT6006");
				Said.Severity = EDreamCityDiagnosticSeverity::Info;
				Said.Message = FString::Printf(TEXT("lot %s gave its ground to a lot reshaped by hand"), *Lot.Id.ToString());
				Said.Ids = { Lot.Id };
				OutDiagnostics.Add(MoveTemp(Said));
				Gone.Add(Index);
				continue;
			}
			Reshape(Lot, Left[Largest].GetOuter().GetVertices());
		}
		for (int32 Index = Gone.Num() - 1; Index >= 0; --Index)
		{
			Lots.RemoveAt(Gone[Index]);
		}
	}
}
