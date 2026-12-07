// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySightSurvey.h"

#include "Async/ParallelFor.h"
#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCitySight.h"
#include "DreamCityTransit.h"
#include "DreamCityWays.h"
#include "DreamCityWhereIndex.h"

namespace DreamCitySightSurveyPrivate
{
	using EKind = FDreamCitySightPlace::EKind;

	/** The top of a landmark: its anchor, raised to the top of its lot's highest box where that is higher. */
	FVector TopOf(const UDreamCityData& City, const FDreamCityAnchor& Anchor)
	{
		FVector Top = Anchor.World.GetLocation();
		for (const FDreamCityFarMass& Mass : City.FarMasses)
		{
			if (Mass.Lot == Anchor.Lot)
			{
				Top.Z = FMath::Max(Top.Z, static_cast<double>(Mass.Base.Z + Mass.Height + Mass.RoofHeight));
			}
		}
		return Top;
	}

	/** Points down a landmark from its top: Count of them, from its top down to Depth below it, or to the ground. */
	TArray<FVector> Down(const FVector& Top, const double Bottom, const int32 Count)
	{
		TArray<FVector> Out;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double T = Count > 1 ? static_cast<double>(Index) / (Count - 1) : 0.0;
			Out.Add(FVector(Top.X, Top.Y, FMath::Lerp(Top.Z, Bottom, T)));
		}
		return Out;
	}

	/** Places along a polyline every Spacing, half a spacing in from its start, Rise over it. */
	void Along(const TArray<FVector>& Points, const double Spacing, const double Rise, TFunctionRef<void(const FVector&)> Visit)
	{
		double Carry = Spacing * 0.5;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector A = Points[Index];
			const FVector B = Points[Index + 1];
			const double Length = FVector::Dist2D(A, B);
			double At = Carry;
			while (At <= Length)
			{
				Visit(FMath::Lerp(A, B, Length > 0.0 ? At / Length : 0.0) + FVector(0.0, 0.0, Rise));
				At += Spacing;
			}
			Carry = At - Length;
		}
	}

	FString KindName(const EKind Kind)
	{
		switch (Kind)
		{
		case EKind::Window: return TEXT("window");
		case EKind::Plaza: return TEXT("plaza");
		case EKind::MainStreet: return TEXT("main street");
		case EKind::Train: return TEXT("train window");
		default: return TEXT("street");
		}
	}
}

int32 FDreamCitySightReport::Count(const FDreamCitySightPlace::EKind Kind) const
{
	return Places.FilterByPredicate([Kind](const FDreamCitySightPlace& Place) { return Place.Kind == Kind; }).Num();
}

int32 FDreamCitySightReport::Seeing(const FDreamCitySightPlace::EKind Kind) const
{
	return Places.FilterByPredicate([Kind](const FDreamCitySightPlace& Place) { return Place.Kind == Kind && Place.bCrown; }).Num();
}

double FDreamCitySightReport::Share(const FDreamCitySightPlace::EKind Kind) const
{
	const int32 All = Count(Kind);
	return All > 0 ? static_cast<double>(Seeing(Kind)) / All : 0.0;
}

int32 FDreamCitySightReport::FurtherThan(const double Walk) const
{
	return Places.FilterByPredicate([Walk](const FDreamCitySightPlace& Place)
	{
		return (Place.Kind == FDreamCitySightPlace::EKind::Street || Place.Kind == FDreamCitySightPlace::EKind::MainStreet) && (Place.ToSeen < 0.0 || Place.ToSeen > Walk);
	}).Num();
}

TArray<FString> FDreamCitySightReport::Lines() const
{
	using namespace DreamCitySightSurveyPrivate;
	TArray<FString> Out;
	for (const FDreamCitySightPlace& Place : Places)
	{
		if (Place.Kind == EKind::Window)
		{
			Out.Add(FString::Printf(TEXT("window at (%.1f, %.1f, %.1f) m: crown %s, %.0f%% of it seen -- must: %s"), Place.Location.X / 100.0, Place.Location.Y / 100.0,
				Place.Location.Z / 100.0, Place.bCrown ? TEXT("seen") : TEXT("hidden"), Place.Body * 100.0, Place.bCrown ? TEXT("PASS") : TEXT("FAIL")));
		}
	}
	const auto Line = [this, &Out](const EKind Kind, const double Least)
	{
		const int32 All = Count(Kind);
		Out.Add(FString::Printf(TEXT("%s: %d of %d see the crown, %.1f%% -- at least %.0f%%: %s"), *KindName(Kind), Seeing(Kind), All, Share(Kind) * 100.0, Least * 100.0,
			All == 0 ? TEXT("none looked from") : Share(Kind) >= Least ? TEXT("PASS") : TEXT("FAIL")));
	};
	Line(EKind::Plaza, 1.0);
	Line(EKind::MainStreet, 0.7);
	Line(EKind::Train, 0.8);
	const int32 Streets = Count(EKind::Street) + Count(EKind::MainStreet);
	const int32 Far = FurtherThan(10000.0);
	Out.Add(FString::Printf(TEXT("streets: %d places, %d of them (%.1f%%) more than 100 m on foot from where the crown is seen -- none: %s"), Streets, Far,
		Streets > 0 ? Far * 100.0 / Streets : 0.0, Far == 0 ? TEXT("PASS") : TEXT("FAIL")));
	const int32 Other = Places.FilterByPredicate([](const FDreamCitySightPlace& Place) { return Place.bOtherCrown; }).Num();
	const int32 Confusable = Places.FilterByPredicate([](const FDreamCitySightPlace& Place) { return Place.bConfusable; }).Num();
	Out.Add(FString::Printf(TEXT("the other landmark's crown seen from %d places; both seen close together, one taken for the other, from %d"), Other, Confusable));
	return Out;
}

namespace DreamCity::Sight
{
	FDreamCitySightReport Survey(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const FDreamCitySightSurveyOptions& Options)
	{
		using namespace DreamCitySightSurveyPrivate;
		FDreamCitySightReport Report;
		const FDreamCityAnchor* Landmark = DreamCity::Anchors::Find(City, Options.Landmark);
		if (!Landmark)
		{
			return Report;
		}
		const FDreamCityAnchor* Other = Options.Other.IsNone() ? nullptr : DreamCity::Anchors::Find(City, Options.Other);
		TArray<FDreamCityId> Ignored = { Landmark->Lot };
		if (Other)
		{
			Ignored.Add(Other->Lot);
		}
		const FDreamCitySightField Field(City, Ignored);
		const FDreamCityWhereIndex Index(City);
		const auto RegionAt = [&City, &Index](const FVector& At)
		{
			const int32 Block = Index.BlockAt(FVector2D(At));
			return Block != INDEX_NONE ? City.Blocks[Block].Region : FName();
		};
		const auto IsOpen = [&Options](const FName Region) { return Options.Open.IsEmpty() || Region.IsNone() || Options.Open.Contains(Region); };

		Report.Top = TopOf(City, *Landmark);
		const double Foot = Field.GroundAt(FVector2D(Report.Top));
		const TArray<FVector> Crown = Down(Report.Top, Report.Top.Z - Options.CrownDepth, Options.CrownPoints);
		const TArray<FVector> Body = Down(Report.Top, Foot + 100.0, Options.BodyPoints);
		TArray<FVector> OtherCrown;
		if (Other)
		{
			Report.OtherTop = TopOf(City, *Other);
			OtherCrown = Down(Report.OtherTop, Report.OtherTop.Z - Options.CrownDepth, Options.CrownPoints);
		}

		// Where it is looked from.
		const auto Add = [&Report](const EKind Kind, const FVector& At, const FName Region)
		{
			FDreamCitySightPlace& Place = Report.Places.AddDefaulted_GetRef();
			Place.Kind = Kind;
			Place.Location = At;
			Place.Region = Region;
		};
		TArray<FDreamCityId> WindowLots;
		for (const FName Name : Options.Windows)
		{
			if (const FDreamCityAnchor* Window = DreamCity::Anchors::Find(City, Name))
			{
				Add(EKind::Window, Window->World.GetLocation(), RegionAt(Window->World.GetLocation()));
				WindowLots.Add(Window->Lot);
			}
		}
		for (int32 Point = 0; Point < Options.PlazaPoints; ++Point)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Point / FMath::Max(1, Options.PlazaPoints);
			const FVector2D At = FVector2D(Report.Top) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Options.PlazaRadius;
			Add(EKind::Plaza, FVector(At, Field.GroundAt(At) + Options.EyeHeight), RegionAt(FVector(At, 0.0)));
		}
		const FDreamCityNetwork& Network = City.Network;
		for (const FDreamCitySubEdge& Road : Network.SubEdges)
		{
			const FDreamCityBakedRoadClass* Class = City.FindRoadClass(Road.Class);
			const bool bStreet = Network.ParentEdges.IsValidIndex(Road.ParentIndex) && Network.ParentEdges[Road.ParentIndex].Kind == EDreamCityRoadKind::Road;
			if (!bStreet || Road.Layer != 0 || !Class || Class->Rank < Options.MainRank)
			{
				continue;
			}
			const FName* Of = City.RoadRegions.Find(Road.Id);
			Along(Road.Points, Options.Spacing, Options.EyeHeight, [&](const FVector& At)
			{
				const FName Region = Of ? *Of : RegionAt(At);
				if (IsOpen(Region))
				{
					Add(EKind::MainStreet, At, Region);
				}
			});
		}
		for (const FDreamCityWalkEdge& Edge : Walks.GetEdges())
		{
			if (Edge.Start == INDEX_NONE || Edge.IsRidden() || Edge.Kind == EDreamCityWalkwayKind::Lift)
			{
				continue;
			}
			Along(Edge.Points, Options.Spacing, Options.EyeHeight, [&](const FVector& At)
			{
				const FName Region = RegionAt(At);
				if (IsOpen(Region))
				{
					Add(EKind::Street, At, Region);
				}
			});
		}
		for (const FDreamCityRail& Line : City.Transit.Lines)
		{
			if (Line.Layer <= 0)
			{
				continue;
			}
			const double Length = DreamCity::Transit::LengthOf(Line);
			for (double At = Options.Spacing * 0.5; At < Length; At += Options.Spacing)
			{
				for (int32 Track = 0; Track < Line.Tracks; ++Track)
				{
					const FVector Seat = DreamCity::Transit::OffsetAt(Line, At, DreamCity::Transit::TrackOffset(Line, Track));
					Add(EKind::Train, Seat + FVector(0.0, 0.0, DreamCity::RailTop + Options.TrainWindow), RegionAt(Seat));
				}
			}
		}

		// What each sees.
		ParallelFor(Report.Places.Num(), [&](const int32 Index)
		{
			FDreamCitySightPlace& Place = Report.Places[Index];
			const FDreamCityId Own = Place.Kind == EKind::Window ? WindowLots[FMath::Min(Index, WindowLots.Num() - 1)] : FDreamCityId();
			for (const FVector& Point : Crown)
			{
				if (Field.IsClear(Place.Location, Point, Own))
				{
					Place.bCrown = true;
					break;
				}
			}
			if (!Place.bCrown)
			{
				int32 Blocker = INDEX_NONE;
				Field.IsClear(Place.Location, Report.Top, Own, &Blocker);
				Place.Blocker = Blocker != INDEX_NONE ? Field.LotOf(Blocker) : FDreamCityId();
			}
			int32 Seen = 0;
			for (const FVector& Point : Body)
			{
				Seen += Field.IsClear(Place.Location, Point, Own) ? 1 : 0;
			}
			Place.Body = Body.IsEmpty() ? 0.0f : static_cast<float>(Seen) / Body.Num();
			for (const FVector& Point : OtherCrown)
			{
				if (Field.IsClear(Place.Location, Point, Own))
				{
					Place.bOtherCrown = true;
					break;
				}
			}
			if (Place.bCrown && Place.bOtherCrown)
			{
				const FVector2D ToOne = (FVector2D(Report.Top) - FVector2D(Place.Location)).GetSafeNormal();
				const FVector2D ToOther = (FVector2D(Report.OtherTop) - FVector2D(Place.Location)).GetSafeNormal();
				Place.bConfusable = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(ToOne, ToOther), -1.0, 1.0))) < Options.Confusable;
			}
		});

		// How far each place on the streets is on foot from the nearest the crown is seen from.
		TArray<FVector> Seeing;
		for (const FDreamCitySightPlace& Place : Report.Places)
		{
			if (Place.bCrown && (Place.Kind == EKind::Street || Place.Kind == EKind::MainStreet))
			{
				Seeing.Add(Place.Location);
			}
		}
		const FDreamCityWalkField FromSeen(Walks, Seeing);
		for (FDreamCitySightPlace& Place : Report.Places)
		{
			if (Place.Kind == EKind::Street || Place.Kind == EKind::MainStreet)
			{
				Place.ToSeen = Place.bCrown ? 0.0 : FromSeen.DistanceTo(Place.Location);
			}
		}
		return Report;
	}

	FString Svg(const FDreamCitySightReport& Report, const UDreamCityData& City)
	{
		using namespace DreamCitySightSurveyPrivate;
		FBox2D Bounds(ForceInit);
		for (const FDreamCitySightPlace& Place : Report.Places)
		{
			Bounds += FVector2D(Place.Location) / 100.0;
		}
		if (!Bounds.bIsValid)
		{
			return FString();
		}
		Bounds = Bounds.ExpandBy(50.0);
		FString Out = FString::Printf(TEXT("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"%.0f %.0f %.0f %.0f\" style=\"background:#fff\">\n"), Bounds.Min.X, -Bounds.Max.Y,
			Bounds.GetSize().X, Bounds.GetSize().Y);
		for (const FDreamCitySightPlace& Place : Report.Places)
		{
			const TCHAR* Colour = Place.bCrown ? TEXT("#2a9d4b") : (Place.ToSeen >= 0.0 && Place.ToSeen <= 10000.0 ? TEXT("#e0a030") : TEXT("#d03030"));
			const double Radius = Place.Kind == EKind::Window ? 12.0 : Place.Kind == EKind::Street ? 2.0 : 4.0;
			Out += FString::Printf(TEXT("<circle cx=\"%.1f\" cy=\"%.1f\" r=\"%.0f\" fill=\"%s\"%s/>\n"), Place.Location.X / 100.0, -Place.Location.Y / 100.0, Radius, Colour,
				Place.bConfusable ? TEXT(" stroke=\"#3050e0\" stroke-width=\"2\"") : TEXT(""));
		}
		for (const FVector& Top : { Report.Top, Report.OtherTop })
		{
			Out += FString::Printf(TEXT("<rect x=\"%.1f\" y=\"%.1f\" width=\"20\" height=\"20\" fill=\"#000\"/>\n"), Top.X / 100.0 - 10.0, -Top.Y / 100.0 - 10.0);
		}
		Out += TEXT("</svg>\n");
		return Out;
	}
}
