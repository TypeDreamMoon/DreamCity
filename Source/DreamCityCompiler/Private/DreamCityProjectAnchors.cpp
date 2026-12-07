// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAnchors.h"
#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityLotReshape.h"
#include "DreamCityProject.h"
#include "Misc/PackageName.h"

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
				case EDreamCityAnchorKind::Gate:
				{
					// The nearest of its wall's gates to where it says, else its first, as the layout orders them.
					const FDreamCityGate* Gate = nullptr;
					for (const FDreamCityGate& Each : Layout.Gates)
					{
						if (Each.Wall == Said.Of && (!Gate || (Said.bNear && FVector2D::DistSquared(FVector2D(Each.Position), Said.At) < FVector2D::DistSquared(FVector2D(Gate->Position), Said.At))))
						{
							Gate = &Each;
						}
					}
					if (Gate)
					{
						Lot = Layout.FindLot(Gate->Id);
						Point = FVector2D(Gate->Position);
					}
					Why = FString::Printf(TEXT("no road passes through wall %s"), *Said.Of.ToString());
					break;
				}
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

namespace DreamCityProjectReservesPrivate
{
	/** Where along From -> To, as a part of the way, a lot comes into a corridor HalfWidth either side of it, and how high the
	 *  line runs there at the lowest: false where it does not come into it. Its outline is walked every half metre. */
	bool LowestOver(const FDreamCityLot& Lot, const FVector& From, const FVector& To, const double HalfWidth, double& OutZ)
	{
		const FVector2D Start(From);
		const FVector2D Way = FVector2D(To) - Start;
		const double Squared = Way.SizeSquared();
		if (Squared < 1.0 || Lot.Polygon.Num() < 3)
		{
			return false;
		}
		const double Length = FMath::Sqrt(Squared);
		bool bIn = false;
		OutZ = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Lot.Polygon.Num(); ++Index)
		{
			const FVector2D& A = Lot.Polygon[Index];
			const FVector2D& B = Lot.Polygon[(Index + 1) % Lot.Polygon.Num()];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 50.0));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const FVector2D Point = FMath::Lerp(A, B, double(Step) / Steps);
				const double Along = FVector2D::DotProduct(Point - Start, Way) / Squared;
				if (Along < 0.0 || Along > 1.0 || FMath::Abs(FVector2D::CrossProduct(Way, Point - Start)) / Length > HalfWidth)
				{
					continue;
				}
				bIn = true;
				OutZ = FMath::Min(OutZ, FMath::Lerp(From.Z, To.Z, Along));
			}
		}
		return bIn;
	}
}

namespace DreamCity::Project
{
	TMap<FName, FDreamCityId> ShapeReserves(const FDreamCityCompiledCity& City, FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		const bool bAny = City.Definition.Reserves.ContainsByPredicate([](const FDreamCityReserveDefinition& Said) { return Said.OutlineSize.X > 0.0 && Said.OutlineSize.Y > 0.0; });
		TMap<FName, FDreamCityId> Drawn;
		if (!bAny)
		{
			return Drawn;
		}
		// The lots the anchors are bound to as the city cut them; what binding says is said when they are bound for good.
		TArray<FDreamCityDiagnostic> Unheard;
		const TArray<FDreamCityAnchor> Anchors = BindAnchors(City, Layout, Unheard);
		TArray<int32> Reshaped;
		for (const FDreamCityReserveDefinition& Said : City.Definition.Reserves)
		{
			const FDreamCityAnchor* Anchor = Said.OutlineSize.X > 0.0 && Said.OutlineSize.Y > 0.0 ? DreamCity::Anchors::Find(Anchors, Said.Anchor) : nullptr;
			const int32 Index = Anchor ? Layout.FindLot(Anchor->Lot) : INDEX_NONE;
			if (Index == INDEX_NONE || Reshaped.Contains(Index) || Layout.Lots[Index].Values.FindRef(DreamCity::LotValues::Landmark) == 1.0)
			{
				continue;
			}
			// Its front first, along the frame's X, nearest the street.
			FDreamCityLot& Lot = Layout.Lots[Index];
			const FTransform Frame = DreamCity::Anchors::LotFrame(Lot);
			const FVector2D Half = Said.OutlineSize * 0.5;
			TArray<FVector2D> Outline;
			for (const FVector2D& Corner : { FVector2D(-Half.X, -Half.Y), FVector2D(Half.X, -Half.Y), FVector2D(Half.X, Half.Y), FVector2D(-Half.X, Half.Y) })
			{
				Outline.Add(FVector2D(Frame.TransformPosition(FVector(Said.OutlineCenter + Corner, 0.0))));
			}
			if (DreamCity::Lots::Reshape(Lot, Outline))
			{
				Reshaped.Add(Index);
				Drawn.Add(Said.Id, Lot.Id);
			}
		}
		// The lots beside them give way.
		if (!Reshaped.IsEmpty())
		{
			DreamCity::Lots::GiveWay(Layout.Lots, Reshaped, OutDiagnostics);
		}
		return Drawn;
	}

	void StageReserves(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built, const TMap<FName, FDreamCityId>& Drawn)
	{
		using namespace DreamCityProjectAnchorsPrivate;

		for (const FDreamCityReserveDefinition& Said : City.Definition.Reserves)
		{
			const FDreamCityAnchor* Anchor = DreamCity::Anchors::Find(Built.Anchors, Said.Anchor);
			const int32 Index = Anchor ? Built.Layout.FindLot(Anchor->Lot) : INDEX_NONE;
			if (Index == INDEX_NONE || Built.Layout.Lots[Index].Values.FindRef(DreamCity::LotValues::Landmark) == 1.0)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::ReserveUnbound, City.File, Said.Position,
					FString::Printf(TEXT("reserve %s reserves no lot: anchor %s is bound %s"), *Said.Id.ToString(), *Said.Anchor.ToString(),
						Index == INDEX_NONE ? TEXT("to none") : TEXT("to a landmark's, which stands as the city places it")));
				continue;
			}
			// Drawn anew, its anchor on the lot drawn: a point the outline leaves out binds it to another.
			const FDreamCityId* DrawnLot = Drawn.Find(Said.Id);
			if (DrawnLot && *DrawnLot != Anchor->Lot)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::ReserveUnbound, City.File, Said.Position,
					FString::Printf(TEXT("reserve %s draws lot %s anew, but anchor %s is bound to %s now: its point lies outside the Outline"), *Said.Id.ToString(),
						*DrawnLot->ToString(), *Said.Anchor.ToString(), *Anchor->Lot.ToString()));
				continue;
			}
			// Nothing grows on it; as tall as what stands there, to the lots beside it and the far view.
			FDreamCityLot& Lot = Built.Layout.Lots[Index];
			Lot.Grammar = NAME_None;
			Lot.Values.Add(DreamCity::LotValues::Staged, 1.0);
			Lot.Values.Add(DreamCity::LotValues::Height, Said.Height);
			FDreamCityReserve& Reserve = Built.Reserves.AddDefaulted_GetRef();
			Reserve.Id = Said.Id;
			Reserve.Lot = Lot.Id;
			// A level's package, as the .dct names it, is the world of its name in it.
			Reserve.Level = FSoftObjectPath(Said.Level.IsEmpty() || Said.Level.Contains(TEXT(".")) ? Said.Level : Said.Level + TEXT(".") + FPackageName::GetShortName(Said.Level));
			Reserve.Height = Said.Height;
			Reserve.Transform = FTransform(FRotator(0.0, Said.Yaw, 0.0), Said.Offset) * DreamCity::Anchors::LotFrame(Lot);
		}
	}

	void StageVariants(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built)
	{
		using namespace DreamCityProjectAnchorsPrivate;

		for (const FDreamCityVariantDefinition& Said : City.Definition.Variants)
		{
			const FDreamCityAnchor* Anchor = DreamCity::Anchors::Find(Built.Anchors, Said.Anchor);
			const int32 Index = Anchor ? Built.Layout.FindLot(Anchor->Lot) : INDEX_NONE;
			const FDreamCityGrammarIR* Own = Index == INDEX_NONE ? nullptr : City.Grammars.Find(Built.Layout.Lots[Index].Grammar);
			if (!Own)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::VariantUnbound, City.File, Said.Position,
					FString::Printf(TEXT("variant %s varies no lot: anchor %s is bound %s"), *Said.Id.ToString(), *Said.Anchor.ToString(),
						Index == INDEX_NONE ? TEXT("to none") : TEXT("to a lot nothing grows on")));
				continue;
			}
			// Laid with its lot's kit, the one its pieces are found in.
			bool bLaid = true;
			for (const FName Laid : { Said.Grammar, Said.Overlay })
			{
				const FDreamCityGrammarIR* Grammar = Laid.IsNone() ? nullptr : City.Grammars.Find(Laid);
				if (!Laid.IsNone() && (!Grammar || Grammar->bProfile || !Grammar->Kit.Equals(Own->Kit, ESearchCase::IgnoreCase)))
				{
					Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::VariantGrammar, City.File, Said.Position,
						!Grammar || Grammar->bProfile ? FString::Printf(TEXT("variant %s lays %s, a grammar the city has not"), *Said.Id.ToString(), *Laid.ToString())
							: FString::Printf(TEXT("variant %s lays %s, grown with %s, on a lot grown with %s: it lays a grammar of its lot's kit"), *Said.Id.ToString(),
								*Laid.ToString(), *Grammar->Kit, *Own->Kit));
					bLaid = false;
				}
			}
			if (!bLaid || (Said.Rounds & DreamCity::Rounds::All) == 0)
			{
				continue;
			}
			FDreamCityLot& Lot = Built.Layout.Lots[Index];
			if (!Said.Grammar.IsNone())
			{
				Lot.VariantGrammar = Said.Grammar;
				Lot.VariantRounds = Said.Rounds & DreamCity::Rounds::All;
			}
			if (!Said.Overlay.IsNone())
			{
				Lot.OverlayGrammar = Said.Overlay;
				Lot.OverlayRounds = Said.Rounds & DreamCity::Rounds::All;
			}
		}
	}

	void HoldSightlines(const FDreamCityCompiledCity& City, FDreamCityBuiltCity& Built)
	{
		using namespace DreamCityProjectAnchorsPrivate;
		using namespace DreamCityProjectReservesPrivate;

		for (const FDreamCitySightlineDefinition& Said : City.Definition.Sightlines)
		{
			const FDreamCityAnchor* From = DreamCity::Anchors::Find(Built.Anchors, Said.From);
			const FDreamCityAnchor* To = DreamCity::Anchors::Find(Built.Anchors, Said.To);
			if (!From || !To)
			{
				Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Error, DreamCity::DctCodes::SightlineUnbound, City.File, Said.Position,
					FString::Printf(TEXT("sightline %s runs from or to an anchor bound to no lot: %s"), *Said.Id.ToString(), *(!From ? Said.From : Said.To).ToString()));
				continue;
			}
			const FVector Start = From->World.GetLocation();
			const FVector End = To->World.GetLocation() - FVector(0.0, 0.0, Said.Down);
			int32 Held = 0;
			double Most = 0.0;
			for (FDreamCityLot& Lot : Built.Layout.Lots)
			{
				// Not the lots the line runs from and to, nor a landmark's: those stand as they are.
				double* Height = Lot.Values.Find(DreamCity::LotValues::Height);
				double Lowest = 0.0;
				if (!Height || Lot.Id == From->Lot || Lot.Id == To->Lot || Lot.Values.FindRef(DreamCity::LotValues::Landmark) == 1.0
					|| !LowestOver(Lot, Start, End, Said.Width * 0.5, Lowest))
				{
					continue;
				}
				const double Under = FMath::Max(0.0, Lowest - Lot.BaseZ - Said.Margin);
				if (*Height > Under)
				{
					Most = FMath::Max(Most, *Height - Under);
					*Height = Under;
					Lot.Values.Add(DreamCity::LotValues::Capped, 1.0);
					++Held;
				}
			}
			Say(Built.Diagnostics, EDreamCityDiagnosticSeverity::Info, DreamCity::DctCodes::SightlineCapped, City.File, Said.Position,
				Held == 0 ? FString::Printf(TEXT("sightline %s: no lot stands in its way"), *Said.Id.ToString())
					: FString::Printf(TEXT("sightline %s holds %d lots below it, the most by %.1f m"), *Said.Id.ToString(), Held, Most / 100.0));
		}
	}
}

namespace DreamCityProjectAnchorGatePrivate
{
	bool IsGated(const FDreamCityDiagnostic& Diagnostic)
	{
		namespace Codes = DreamCity::DctCodes;
		return Diagnostic.Code == Codes::AnchorMoved || Diagnostic.Code == Codes::AnchorUnbound || Diagnostic.Code == Codes::ReserveUnbound
			|| Diagnostic.Code == Codes::SightlineUnbound;
	}
}

namespace DreamCity::Project
{
	bool AnchorsStopTheBake(const FDreamCityBuiltCity& Built)
	{
		return Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && DreamCityProjectAnchorGatePrivate::IsGated(Diagnostic);
		});
	}

	int32 AcceptAnchorMoves(FDreamCityBuiltCity& Built)
	{
		int32 Accepted = 0;
		for (FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && DreamCityProjectAnchorGatePrivate::IsGated(Diagnostic))
			{
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
				Diagnostic.Message += TEXT(" (accepted: baked where it stands now)");
				++Accepted;
			}
		}
		return Accepted;
	}
}
