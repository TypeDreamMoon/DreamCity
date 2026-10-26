// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmallRoads.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityOverrides.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Logging/MessageLog.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "DreamCitySmallRoads"

namespace DreamCityEditor
{
	int32 KeepSmallRoads(ADreamCityActor& Actor)
	{
		FMessageLog Log(TEXT("DreamCity"));
		const FText Label = FText::FromString(Actor.GetActorLabel());
		const UDreamCityData* City = Actor.City;
		if (!City)
		{
			Log.Error(FText::Format(LOCTEXT("NoCity", "{0}: compile the city before keeping its small roads."), Label));
			Log.Open(EMessageSeverity::Error);
			return 0;
		}
		if (!City->KeepsFills())
		{
			Log.Error(FText::Format(LOCTEXT("OlderBake", "{0} was baked by an older DreamCity, which did not keep the small roads its fills laid: compile it, then keep them."), Label));
			Log.Open(EMessageSeverity::Error);
			return 0;
		}
		if (City->FilledStreets.IsEmpty() && City->FilledAreas.IsEmpty())
		{
			Log.Warning(FText::Format(LOCTEXT("NoFills", "{0} has no small roads to keep: none of its districts fills its blocks with roads (Fill)."), Label));
			Log.Open(EMessageSeverity::Warning);
			return 0;
		}
		const FScopedTransaction Transaction(LOCTEXT("Keep", "Keep Small Roads"));
		UDreamCityOverrides* Overrides = OverridesOf(Actor);
		if (!Overrides)
		{
			return 0;
		}
		Overrides->Modify();
		Overrides->KeptStreets = City->FilledStreets;
		Overrides->KeptAreas = City->FilledAreas;
		Overrides->MarkPackageDirty();
		Log.Info(FText::Format(LOCTEXT("Kept", "{0}: kept {1} small roads in {2} blocks; those blocks are not filled again when the roads round them change."),
			Label, City->FilledStreets.Num(), City->FilledAreas.Num()));
		return City->FilledStreets.Num();
	}

	int32 ReplanSmallRoads(ADreamCityActor& Actor)
	{
		FMessageLog Log(TEXT("DreamCity"));
		const FText Label = FText::FromString(Actor.GetActorLabel());
		UDreamCityOverrides* Overrides = Actor.Overrides;
		if (!Overrides || (Overrides->KeptStreets.IsEmpty() && Overrides->KeptAreas.IsEmpty()))
		{
			Log.Info(FText::Format(LOCTEXT("NoneKept", "{0} keeps no small roads."), Label));
			return 0;
		}
		// The box of whatever else is selected, in plan; with nothing else, everywhere.
		FBox Selected(ForceInit);
		if (GEditor)
		{
			for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
			{
				const AActor* Other = Cast<AActor>(*It);
				if (Other && Other != &Actor)
				{
					Selected += Other->GetComponentsBoundingBox(true);
				}
			}
		}
		const FBox2D Box = Selected.IsValid ? FBox2D(FVector2D(Selected.Min), FVector2D(Selected.Max)) : FBox2D(FVector2D(-1e12), FVector2D(1e12));
		const FScopedTransaction Transaction(LOCTEXT("Replan", "Replan Small Roads"));
		Overrides->Modify();
		const int32 Gone = DreamCity::Kept::Replan(Overrides->KeptStreets, Overrides->KeptAreas, Box);
		Overrides->MarkPackageDirty();
		Log.Info(FText::Format(LOCTEXT("Replanned", "{0}: {1} kept small roads and blocks let go {2}; their blocks are filled again."),
			Label, Gone, Selected.IsValid ? LOCTEXT("InBox", "in the selection's box") : LOCTEXT("Everywhere", "everywhere")));
		CompileActor(Actor);
		return Gone;
	}
}

#undef LOCTEXT_NAMESPACE
