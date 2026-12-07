// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySightSurvey.h"

#include "Algo/Reverse.h"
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

double FDreamCitySightReport::WithinWalk(const FDreamCitySightPlace::EKind Kind, const double Walk) const
{
	const int32 All = Count(Kind);
	const int32 Near = Places.FilterByPredicate([Kind, Walk](const FDreamCitySightPlace& Place) { return Place.Kind == Kind && Place.ToSeen >= 0.0 && Place.ToSeen <= Walk; }).Num();
	return All > 0 ? static_cast<double>(Near) / All : 0.0;
}

double FDreamCitySightReport::StreetsWithin(const double Walk) const
{
	const int32 All = Count(FDreamCitySightPlace::EKind::Street) + Count(FDreamCitySightPlace::EKind::MainStreet);
	return All > 0 ? 1.0 - static_cast<double>(FurtherThan(Walk)) / All : 0.0;
}

double FDreamCitySightReport::TrainsSeeingWithin(const double Along) const
{
	const int32 All = Count(FDreamCitySightPlace::EKind::Train);
	const int32 Near = Places.FilterByPredicate([Along](const FDreamCitySightPlace& Place)
	{
		return Place.Kind == FDreamCitySightPlace::EKind::Train && Place.Ahead >= 0.0 && Place.Ahead <= Along;
	}).Num();
	return All > 0 ? static_cast<double>(Near) / All : 0.0;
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
	const auto Verdict = [](const int32 All, const bool bPass) { return All == 0 ? TEXT("none looked from") : bPass ? TEXT("PASS") : TEXT("FAIL"); };

	// Round its foot it must be seen from everywhere. Elsewhere what counts is how soon it is found -- a street between tall
	// blocks sees little of the sky wherever it is, and no height of the landmark makes most of its places see it -- so: how far
	// a walk, or a ride, from where it is seen (Far.md, Sightlines).
	const int32 Plaza = Count(EKind::Plaza);
	Out.Add(FString::Printf(TEXT("plaza: %d of %d see the crown, %.1f%% -- all: %s"), Seeing(EKind::Plaza), Plaza, Share(EKind::Plaza) * 100.0,
		Verdict(Plaza, Seeing(EKind::Plaza) == Plaza)));
	const int32 Main = Count(EKind::MainStreet);
	const double MainNear = WithinWalk(EKind::MainStreet, 10000.0);
	Out.Add(FString::Printf(TEXT("main street: %d places, %.1f%% within 100 m on foot of where the crown is seen (%.1f%% see it) -- at least 85%%: %s"), Main,
		MainNear * 100.0, Share(EKind::MainStreet) * 100.0, Verdict(Main, MainNear >= 0.85)));
	const int32 Train = Count(EKind::Train);
	const double Speed = FMath::Max(TrainSpeed, 1.0);
	const double TrainNear = TrainsSeeingWithin(30.0 * Speed);
	Out.Add(FString::Printf(TEXT("train window: %d places, %.1f%% see the crown within 30 s on at %.0f km/h, the longest not seeing it %.0f s (%.1f%% see it) -- at least 90%%, ")
		TEXT("at most 60 s: %s"), Train, TrainNear * 100.0, Speed * 0.036, LongestDark / Speed, Share(EKind::Train) * 100.0,
		Verdict(Train, TrainNear >= 0.9 && LongestDark <= 60.0 * Speed)));
	const int32 Streets = Count(EKind::Street) + Count(EKind::MainStreet);
	const double StreetsNear = StreetsWithin(20000.0);
	Out.Add(FString::Printf(TEXT("streets: %d places, %.1f%% within 200 m on foot of where the crown is seen, %.1f%% within 100 m (%.1f%% see it) -- at least 95%%: %s"),
		Streets, StreetsNear * 100.0, StreetsWithin(10000.0) * 100.0, Streets > 0 ? (Seeing(EKind::Street) + Seeing(EKind::MainStreet)) * 100.0 / Streets : 0.0,
		Verdict(Streets, StreetsNear >= 0.95)));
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

		Report.TrainSpeed = Options.TrainSpeed;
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
		// Each track's places in the way its trains run, and whether its line comes round.
		TArray<TPair<TArray<int32>, bool>> Runs;
		for (const FDreamCityRail& Line : City.Transit.Lines)
		{
			if (Line.Layer <= 0)
			{
				continue;
			}
			const double Length = DreamCity::Transit::LengthOf(Line);
			const int32 First = Runs.Num();
			for (int32 Track = 0; Track < Line.Tracks; ++Track)
			{
				Runs.Emplace(TArray<int32>(), Line.bLoop);
			}
			for (double At = Options.Spacing * 0.5; At < Length; At += Options.Spacing)
			{
				for (int32 Track = 0; Track < Line.Tracks; ++Track)
				{
					const FVector Seat = DreamCity::Transit::OffsetAt(Line, At, DreamCity::Transit::TrackOffset(Line, Track));
					Runs[First + Track].Key.Add(Report.Places.Num());
					Add(EKind::Train, Seat + FVector(0.0, 0.0, DreamCity::RailTop + Options.TrainWindow), RegionAt(Seat));
				}
			}
			const int32 Forward = DreamCity::Transit::ForwardTrack(City.Transit, Line);
			for (int32 Track = 0; Track < Line.Tracks; ++Track)
			{
				if (Track != Forward)
				{
					Algo::Reverse(Runs[First + Track].Key);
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

		// How far on each train's window is from where it is seen, and the longest way any rides not seeing it.
		for (const TPair<TArray<int32>, bool>& Run : Runs)
		{
			TArray<bool> Seen;
			for (const int32 Place : Run.Key)
			{
				Seen.Add(Report.Places[Place].bCrown);
			}
			const TArray<double> Ahead = AheadAlong(Seen, Options.Spacing, Run.Value);
			for (int32 At = 0; At < Run.Key.Num(); ++At)
			{
				Report.Places[Run.Key[At]].Ahead = Ahead[At];
			}
			Report.LongestDark = FMath::Max(Report.LongestDark, LongestUnseen(Seen, Options.Spacing, Run.Value));
		}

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

	TArray<double> AheadAlong(const TConstArrayView<bool> Seen, const double Spacing, const bool bLoop)
	{
		TArray<double> Out;
		Out.Init(-1.0, Seen.Num());
		// Back from its end, and, a loop, round again, each the next's distance a place on.
		double Next = -1.0;
		for (int32 Pass = 0; Pass < (bLoop ? 2 : 1); ++Pass)
		{
			for (int32 Index = Seen.Num() - 1; Index >= 0; --Index)
			{
				Next = Seen[Index] ? 0.0 : Next >= 0.0 ? Next + Spacing : -1.0;
				Out[Index] = Next;
			}
		}
		return Out;
	}

	double LongestUnseen(const TConstArrayView<bool> Seen, const double Spacing, const bool bLoop)
	{
		const int32 First = Seen.IndexOfByKey(true);
		if (First == INDEX_NONE)
		{
			return Seen.Num() * Spacing;
		}
		int32 Longest = 0;
		int32 Run = 0;
		for (int32 Index = 0; Index < Seen.Num(); ++Index)
		{
			Run = Seen[Index] ? 0 : Run + 1;
			Longest = FMath::Max(Longest, Run);
		}
		if (bLoop)
		{
			// Its end's run goes on into its start's.
			Longest = FMath::Max(Longest, Run + First);
		}
		return Longest * Spacing;
	}
}
