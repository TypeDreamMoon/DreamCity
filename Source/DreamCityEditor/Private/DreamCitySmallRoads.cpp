// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmallRoads.h"

#include "DreamCityActor.h"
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
	int32 LetKeptSmallRoadsGo(ADreamCityActor& Actor)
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
		const FScopedTransaction Transaction(LOCTEXT("LetGo", "Let Kept Small Roads Go"));
		Overrides->Modify();
		const int32 Gone = DreamCity::Kept::Replan(Overrides->KeptStreets, Overrides->KeptAreas, Box);
		Overrides->MarkPackageDirty();
		Log.Info(FText::Format(LOCTEXT("LetGone", "{0}: {1} kept small roads and blocks let go {2}; their blocks are filled again, and their roads are moved with edits from now on."),
			Label, Gone, Selected.IsValid ? LOCTEXT("InBox", "in the selection's box") : LOCTEXT("Everywhere", "everywhere")));
		CompileActor(Actor);
		return Gone;
	}
}

#undef LOCTEXT_NAMESPACE
