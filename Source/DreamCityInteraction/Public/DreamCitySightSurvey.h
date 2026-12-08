// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class FDreamCitySightField;
class FDreamCityWalkGraph;
class UDreamCityData;

// Whether a city's landmark can be seen from where its player is (Far.md, Sightlines): from a window, round a plaza, down its
// main streets, from its trains' windows; and how far anyone on its streets walks to where it can be.

/** What a survey looks at and from where. */
struct FDreamCitySightSurveyOptions
{
	/** The anchor at the top of what is looked for, and another landmark, looked for too, that might be taken for it. */
	FName Landmark = TEXT("CLOCK_TOWER_TOP");
	FName Other = TEXT("BROADCAST");

	/** How far down from its top its crown reaches, cm; how many points of it are looked for, and of the whole of it. */
	double CrownDepth = 2000.0;
	int32 CrownPoints = 5;
	int32 BodyPoints = 10;

	/** The windows looked from, by their anchors: each must see the crown. */
	TArray<FName> Windows = { TEXT("RIN_WINDOW") };

	/** Round the landmark's foot: how far out, how many places, how high a pair of eyes is, cm. */
	double PlazaRadius = 4500.0;
	int32 PlazaPoints = 36;
	double EyeHeight = 170.0;

	/** Down the middle of the main roads -- a class ranked MainRank or more -- and along every walk edge, a place every Spacing;
	 *  of the regions Open only, where it names any. */
	double Spacing = 2500.0;
	int32 MainRank = 3;
	TSet<FName> Open;

	/** Along each raised line, a place every Spacing at either track's window: this high over its deck, cm; and how fast its trains
	 *  run, cm/s, by which how long a rider goes not seeing it is told. */
	double TrainWindow = 200.0;
	double TrainSpeed = 2500.0;

	/** Two landmarks seen within this of each other, degrees, may be taken one for the other. */
	double Confusable = 20.0;
};

/** A place a survey looked from. */
struct FDreamCitySightPlace
{
	enum class EKind : uint8
	{
		Window,
		Plaza,
		MainStreet,
		Street,
		Train,
	};

	EKind Kind = EKind::Street;
	FVector Location = FVector::ZeroVector;
	FName Region;

	/** Whether any of the landmark's crown is seen; how much of the whole of it; whether the other's crown is, and whether the two
	 *  are seen near enough one another to be taken one for the other. */
	bool bCrown = false;
	float Body = 0.0f;
	bool bOtherCrown = false;
	bool bConfusable = false;

	/** A street's: how far it is on foot to the nearest place on the streets the crown is seen from, cm; under 0, none. */
	double ToSeen = -1.0;

	/** A train window's: how far on along its track, the way its trains run, to the nearest place the crown is seen from, cm; 0 where
	 *  it is seen; under 0, none before the line ends or, a loop, comes round again. */
	double Ahead = -1.0;

	/** Where the crown is not seen, the lot of the first box found in the way of its top; none for the ground. */
	FDreamCityId Blocker;
};

/** What a survey found. */
struct DREAMCITYINTERACTION_API FDreamCitySightReport
{
	TArray<FDreamCitySightPlace> Places;

	/** Where the landmark's top and the other's stand. */
	FVector Top = FVector::ZeroVector;
	FVector OtherTop = FVector::ZeroVector;

	/** How fast its trains run, cm/s; and, of all its tracks, the longest way along one run not seeing the crown, cm. */
	double TrainSpeed = 2500.0;
	double LongestDark = 0.0;

	/** Of each kind of place, how many and how many see the crown. */
	int32 Count(FDreamCitySightPlace::EKind Kind) const;
	int32 Seeing(FDreamCitySightPlace::EKind Kind) const;
	double Share(FDreamCitySightPlace::EKind Kind) const;

	/** Of the places on the streets, those further than Walk on foot from any the crown is seen from, or from which none can be
	 *  walked to. */
	int32 FurtherThan(double Walk) const;

	/** Of the places of a kind, the share no more than Walk on foot from where the crown is seen (streets); of the trains' windows,
	 *  the share seeing it within Along on (FDreamCitySightPlace::Ahead). */
	double WithinWalk(FDreamCitySightPlace::EKind Kind, double Walk) const;
	double StreetsWithin(double Walk) const;
	double TrainsSeeingWithin(double Along) const;

	/** Its findings, a line each, against the lines a game asks it to keep (Far.md, Sightlines). */
	TArray<FString> Lines() const;
};

namespace DreamCity::Sight
{
	/** What can be seen of City's landmark from where its player is, over its far view (FDreamCitySightField) and its walk graph.
	 *  Empty where City has no anchor named Options.Landmark. */
	DREAMCITYINTERACTION_API FDreamCitySightReport Survey(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const FDreamCitySightSurveyOptions& Options);

	/** The report as a picture from above, each place a dot: green sees the crown, red does not, the landmarks marked. */
	DREAMCITYINTERACTION_API FString Svg(const FDreamCitySightReport& Report, const UDreamCityData& City);

	/** Places Spacing apart along a track in the way its trains run, whether each sees: how far on each is from the nearest that does
	 *  (0 for one that does; under 0 for none before the end or, a loop, coming round again); and the longest way along it, start
	 *  and end and, a loop, round its join, not seeing (all of it, where none does). */
	DREAMCITYINTERACTION_API TArray<double> AheadAlong(TConstArrayView<bool> Seen, double Spacing, bool bLoop);
	DREAMCITYINTERACTION_API double LongestUnseen(TConstArrayView<bool> Seen, double Spacing, bool bLoop);
}
