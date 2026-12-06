// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAnchors.h"
#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"

namespace DreamCityProjectAnchorsPrivate
{
	/** How far from a lot a point said At may lie -- on the street in front of it -- and still be bound to it, cm. */
	constexpr double AtReach = 3000.0;

	bool Inside(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Before = Ring.Num() - 1; Index < Ring.Num(); Before = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Before];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double ToOutline(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D Near = FMath::ClosestPointOnSegment2D(Point, Ring[Index], Ring[(Index + 1) % Ring.Num()]);
			Best = FMath::Min(Best, FVector2D::Distance(Point, Near));
		}
		return Best;
	}

	/** The middle of a ring by its area; its corners' mean where it has none. */
	FVector2D MiddleOf(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		double Twice = 0.0;
		FVector2D Mean = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const double Cross = FVector2D::CrossProduct(A, B);
			Twice += Cross;
			Sum += (A + B) * Cross;
			Mean += A / Ring.Num();
		}
		return FMath::Abs(Twice) > UE_KINDA_SMALL_NUMBER ? Sum / (3.0 * Twice) : Mean;
	}

	/** The lot a point falls in; else the nearest within AtReach, the smaller identity of two as near. */
	int32 LotAt(const FDreamCityLayout& Layout, const FVector2D& Point)
	{
		int32 Best = INDEX_NONE;
		double Nearest = AtReach;
		for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			if (Lot.Polygon.Num() < 3)
			{
				continue;
			}
			if (Inside(Lot.Polygon, Point))
			{
				return Index;
			}
			const double Distance = ToOutline(Lot.Polygon, Point);
			if (Distance < Nearest || (Distance == Nearest && Best != INDEX_NONE && Lot.Id < Layout.Lots[Best].Id))
			{
				Nearest = Distance;
				Best = Index;
			}
		}
		return Best;
	}

	/** Of the lots fronting a road along its line where it comes nearest Near, the one whose front comes nearest that, and
	 *  the point of that front nearest it. */
	int32 LotFronting(const FDreamCityLayout& Layout, const TArray<TArray<FVector2D>>& Lines, const FVector2D& Near, FVector2D& OutPoint)
	{
		FVector2D OnRoad = Near;
		FVector2D Way = FVector2D::ZeroVector;
		double Closest = TNumericLimits<double>::Max();
		for (const TArray<FVector2D>& Line : Lines)
		{
			for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
			{
				const FVector2D Point = FMath::ClosestPointOnSegment2D(Near, Line[Index], Line[Index + 1]);
				const double Distance = FVector2D::Distance(Point, Near);
				if (Distance < Closest)
				{
					Closest = Distance;
					OnRoad = Point;
					Way = (Line[Index + 1] - Line[Index]).GetSafeNormal();
				}
			}
		}
		int32 Best = INDEX_NONE;
		double Nearest = AtReach;
		for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
			{
				if (Lot.Edges[Edge].Category != EDreamCityEdgeCategory::Front)
				{
					continue;
				}
				const FVector2D& A = Lot.Polygon[Edge];
				const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
				// A front along the road, not one round a corner onto another.
				if (FMath::Abs(FVector2D::DotProduct((B - A).GetSafeNormal(), Way)) < 0.7)
				{
					continue;
				}
				const FVector2D Point = FMath::ClosestPointOnSegment2D(OnRoad, A, B);
				const double Distance = FVector2D::Distance(Point, OnRoad);
				if (Distance < Nearest || (Distance == Nearest && Best != INDEX_NONE && Lot.Id < Layout.Lots[Best].Id))
				{
					Nearest = Distance;
					Best = Index;
					OutPoint = Point;
				}
			}
		}
		return Best;
	}

	void Say(TArray<FDreamCityDiagnostic>& Out, const EDreamCityDiagnosticSeverity Severity, const TCHAR* Code, const FString& File, const FDreamCitySourcePosition& At,
		FString Message)
	{
		FDreamCityDiagnostic& Diagnostic = Out.AddDefaulted_GetRef();
		Diagnostic.Severity = Severity;
		Diagnostic.Code = Code;
		Diagnostic.Message = MoveTemp(Message);
		Diagnostic.File = File;
		Diagnostic.Line = At.Line;
		Diagnostic.Column = At.Column;
	}
}

namespace DreamCity::Project
{
	void PlaceAnchors(const FDreamCityLayout& Layout, TArray<FDreamCityAnchor>& Anchors)
	{
		for (FDreamCityAnchor& Anchor : Anchors)
		{
			const int32 Lot = Layout.FindLot(Anchor.Lot);
			if (Lot != INDEX_NONE)
			{
				Anchor.World = Anchor.InLot * DreamCity::Anchors::LotFrame(Layout.Lots[Lot]);
			}
		}
		// Each facing another turned to where that one stands, in its lot's frame too.
		for (FDreamCityAnchor& Anchor : Anchors)
		{
			const FDreamCityAnchor* Target = DreamCity::Anchors::Find(Anchors, Anchor.FacingTarget);
			const int32 Lot = Layout.FindLot(Anchor.Lot);
			const FVector2D Toward = Target ? FVector2D(Target->World.GetLocation() - Anchor.World.GetLocation()) : FVector2D::ZeroVector;
			if (!Toward.IsNearlyZero() && Lot != INDEX_NONE)
			{
				Anchor.World.SetRotation(FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Toward.Y, Toward.X)), 0.0).Quaternion());
				Anchor.InLot = Anchor.World.GetRelativeTransform(DreamCity::Anchors::LotFrame(Layout.Lots[Lot]));
			}
		}
	}

	TArray<FDreamCityAnchor> BindAnchors(const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityProjectAnchorsPrivate;

		const FDreamCityDefinition& Definition = City.Definition;
		TArray<FDreamCityAnchor> Anchors;
		Anchors.Reserve(Definition.Anchors.Num());
		// Those bound to a lot of their own first, then those sharing another's.
		for (const bool bShared : { false, true })
		{
			for (const FDreamCityAnchorDefinition& Said : Definition.Anchors)
			{
				if ((Said.Kind == EDreamCityAnchorKind::Shared) != bShared)
				{
					continue;
				}
				FDreamCityAnchor Anchor;
				Anchor.Id = Said.Id;
				Anchor.Kind = Said.Kind;
				Anchor.FacingTarget = Said.FacingTarget;
				Anchor.Tags = Said.Tags;
				Anchor.Tolerance = Said.Tolerance;
				Anchor.Definition = Said.Definition;
				int32 Lot = INDEX_NONE;
				FVector2D Point = Said.At;
				FVector Base = FVector::ZeroVector;
				bool bBase = false;
				FString Why;
				switch (Said.Kind)
				{
				case EDreamCityAnchorKind::Lot:
					Lot = LotAt(Layout, Said.At);
					Why = FString::Printf(TEXT("no lot is at (%.1fm, %.1fm), nor within %.0f m of it"), Said.At.X / 100.0, Said.At.Y / 100.0, AtReach / 100.0);
					break;
				case EDreamCityAnchorKind::Landmark:
					Lot = Layout.FindLot(DreamCity::LandmarkId(Layout.City, Said.Of));
					if (Lot != INDEX_NONE)
					{
						Point = MiddleOf(Layout.Lots[Lot].Polygon);
					}
					Why = FString::Printf(TEXT("the city makes no landmark %s"), *Said.Of.ToString());
					break;
				case EDreamCityAnchorKind::Street:
					if (const TArray<TArray<FVector2D>>* Lines = Definition.Lines.Find(Said.Of))
					{
						Lot = LotFronting(Layout, *Lines, Said.At, Point);
					}
					Why = FString::Printf(TEXT("no lot fronts %s within %.0f m of (%.1fm, %.1fm)"), *Said.Of.ToString(), AtReach / 100.0, Said.At.X / 100.0, Said.At.Y / 100.0);
					break;
				case EDreamCityAnchorKind::Shared:
					if (const FDreamCityAnchor* Other = DreamCity::Anchors::Find(Anchors, Said.Of))
					{
						Lot = Layout.FindLot(Other->Lot);
						Base = Other->InLot.GetLocation();
						bBase = true;
					}
					Why = FString::Printf(TEXT("anchor %s, whose lot it shares, is bound to none"), *Said.Of.ToString());
					break;
				}
				if (Lot == INDEX_NONE)
				{
					Say(OutDiagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::AnchorUnbound, City.File, Said.Position,
						FString::Printf(TEXT("anchor %s is bound to no lot: %s"), *Said.Id.ToString(), *Why));
					continue;
				}
				const FDreamCityLot& Bound = Layout.Lots[Lot];
				if (!bBase)
				{
					Base = DreamCity::Anchors::LotFrame(Bound).InverseTransformPosition(FVector(Point, Bound.BaseZ));
					Base.Z = 0.0;
				}
				Anchor.Lot = Bound.Id;
				Anchor.InLot = FTransform(FRotator(0.0, Said.Yaw, 0.0), Base + Said.Offset);
				Anchors.Add(MoveTemp(Anchor));
			}
		}
		// In the order the .dct gives them.
		TMap<FName, int32> Order;
		for (int32 Index = 0; Index < Definition.Anchors.Num(); ++Index)
		{
			Order.Add(Definition.Anchors[Index].Id, Index);
		}
		Anchors.StableSort([&Order](const FDreamCityAnchor& A, const FDreamCityAnchor& B) { return Order.FindRef(A.Id) < Order.FindRef(B.Id); });
		PlaceAnchors(Layout, Anchors);
		return Anchors;
	}

	void KeepAnchors(const FDreamCityCompiledCity& City, const TConstArrayView<FDreamCityAnchor> Before, FDreamCityBuiltCity& Built)
	{
		using namespace DreamCityProjectAnchorsPrivate;

		const FDreamCityLayout& Layout = Built.Layout;
		// Held to where it stood: one said as it was, baked before onto a lot.
		const auto Held = [&Before](const FDreamCityAnchor& Anchor) -> const FDreamCityAnchor*
		{
			const FDreamCityAnchor* Was = DreamCity::Anchors::Find(Before, Anchor.Id);
			return Was && Was->Definition == Anchor.Definition && Was->Lot.IsValid() ? Was : nullptr;
		};
		for (FDreamCityAnchor& Anchor : Built.Anchors)
		{
			// Its lot still made: where it stood in it, wherever its point falls now.
			const FDreamCityAnchor* Was = Held(Anchor);
			if (Was && Layout.FindLot(Was->Lot) != INDEX_NONE)
			{
				Anchor.Lot = Was->Lot;
				Anchor.InLot = Was->InLot;
			}
		}
		PlaceAnchors(Layout, Built.Anchors);
		for (const FDreamCityAnchor& Anchor : Built.Anchors)
		{
			const FDreamCityAnchor* Was = Held(Anchor);
			if (!Was)
			{
				continue;
			}
			const FDreamCityAnchorDefinition* Said = City.Definition.Anchors.FindByPredicate([&Anchor](const FDreamCityAnchorDefinition& Each) { return Each.Id == Anchor.Id; });
			const FDreamCitySourcePosition At = Said ? Said->Position : FDreamCitySourcePosition();
			const double Moved = FVector::Dist(Was->World.GetLocation(), Anchor.World.GetLocation());
			if (Anchor.Lot != Was->Lot)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Warning, DreamCity::DctCodes::AnchorLotGone, City.File, At,
					FString::Printf(TEXT("anchor %s: its lot %s is made no more; it stands on %s now, %.1f m from where it stood"), *Anchor.Id.ToString(),
						*Was->Lot.ToString(), *Anchor.Lot.ToString(), Moved / 100.0));
			}
			if (Moved > Anchor.Tolerance)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::AnchorMoved, City.File, At,
					FString::Printf(TEXT("anchor %s stands %.1f m from where the bake before put it, farther than its Tolerance of %.1f m"), *Anchor.Id.ToString(),
						Moved / 100.0, Anchor.Tolerance / 100.0));
			}
		}
	}
}
