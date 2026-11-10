// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelPlots.h"

#include "DreamCityActor.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDoorComponent.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityPlotActor.h"
#include "DreamCityProject.h"
#include "Engine/Level.h"
#include "Engine/World.h"

namespace DreamCityLevelPlotsPrivate
{
	/** The ways out marked on a plot and on everything attached to it, where they stand, in order of their names. */
	TArray<FDreamCityHandDoor> DoorsOf(const ADreamCityPlotActor& Plot)
	{
		TArray<AActor*> Holders;
		Plot.GetAttachedActors(Holders, true, true);
		Holders.Insert(const_cast<ADreamCityPlotActor*>(&Plot), 0);
		TArray<FDreamCityHandDoor> Out;
		for (const AActor* Holder : Holders)
		{
			const TInlineComponentArray<UDreamCityDoorComponent*> Doors(Holder, true);
			for (const UDreamCityDoorComponent* Door : Doors)
			{
				FDreamCityHandDoor& Made = Out.AddDefaulted_GetRef();
				Made.Name = FString::Printf(TEXT("%s.%s"), *Holder->GetName(), *Door->GetName());
				Made.Transform = FTransform(Door->GetComponentQuat(), Door->GetComponentLocation());
				Made.bGarage = Door->bGarage;
			}
		}
		Out.Sort([](const FDreamCityHandDoor& A, const FDreamCityHandDoor& B) { return A.Name < B.Name; });
		return Out;
	}
}

FDreamCityLevelPlots::FDreamCityLevelPlots(const UWorld& World, const ADreamCityActor* City)
{
	using namespace DreamCityLevelPlotsPrivate;
	struct FEntry
	{
		FString Path;
		FDreamCityLandmark Landmark;
		double Height = 0;
	};
	TArray<FEntry> Entries;
	for (const ULevel* Level : World.GetLevels())
	{
		if (!Level)
		{
			continue;
		}
		for (const AActor* Actor : Level->Actors)
		{
			const ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(Actor);
			if (!Plot || !IsValid(Plot) || Plot->IsTemplate() || !Plot->PlotId.IsValid() || !Plot->Serves(City))
			{
				continue;
			}
			if (Plot->IsClaimed())
			{
				if (!Plot->Use.IsNone() || !Plot->Story.IsNone())
				{
					Claimed.Add(Plot->ClaimedLot, TPair<FName, FName>(Plot->Use, Plot->Story));
				}
				TArray<FDreamCityHandDoor> Doors = DoorsOf(*Plot);
				if (!Doors.IsEmpty())
				{
					ClaimedDoors.Add(Plot->ClaimedLot, MoveTemp(Doors));
				}
				continue;
			}
			double BaseZ = 0;
			TArray<FVector2D> Ring = Plot->GetFootprint(BaseZ);
			if (Ring.Num() < 3)
			{
				continue;
			}
			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Path = FDreamCityLevelSplines::PathOf(*Plot);
			FDreamCityLandmark& Landmark = Entry.Landmark;
			Landmark.Name = Plot->GetLandmarkName();
			Landmark.DisplayName = Plot->Story.IsNone() ? FString::Printf(TEXT("plot %s"), *Entry.Path) : FString::Printf(TEXT("plot %s [%s]"), *Entry.Path, *Plot->Story.ToString());
			Landmark.Footprint = MoveTemp(Ring);
			Landmark.BaseZ = BaseZ;
			Landmark.Setback = FMath::Max(Plot->Setback, 0.0);
			Landmark.Use = Plot->Use;
			Landmark.Story = Plot->Story;
			Landmark.Doors = DoorsOf(*Plot);
			if (!Plot->Grammar.IsNone())
			{
				Landmark.Grammars = { { Plot->Grammar, 1.0 } };
				Entry.Height = FMath::Max(Plot->Height, 0.0);
			}
		}
	}
	Entries.Sort([](const FEntry& A, const FEntry& B)
	{
		return A.Path != B.Path ? A.Path < B.Path : A.Landmark.Name.LexicalLess(B.Landmark.Name);
	});

	// Two plots loaded from disk with one identity keep it, and so would share a lot: the later takes a suffix, which only
	// that case ever makes anyone's identity depend on the order of the paths.
	TMap<FName, int32> Held;
	for (FEntry& Entry : Entries)
	{
		const int32 Times = ++Held.FindOrAdd(Entry.Landmark.Name);
		if (Times > 1)
		{
			Entry.Landmark.Name = FName(*FString::Printf(TEXT("%s-%d"), *Entry.Landmark.Name.ToString(), Times));
		}
		Landmarks.Add(MoveTemp(Entry.Landmark));
		Heights.Add(Entry.Height);
	}
}

void FDreamCityLevelPlots::AddTo(FDreamCityCompiledCity& City) const
{
	FDreamCityDefinition& Definition = City.Definition;
	Definition.ClaimedPlaces.Append(Claimed);
	Definition.ClaimedDoors.Append(ClaimedDoors);
	for (int32 Index = 0; Index < Landmarks.Num(); ++Index)
	{
		FDreamCityLandmark Landmark = Landmarks[Index];
		for (const TPair<FName, double>& Grammar : Landmark.Grammars)
		{
			const FDreamCityGrammarIR* Held = City.Grammars.Find(Grammar.Key);
			if (Held && !Held->bProfile)
			{
				continue;
			}
			FDreamCityDiagnostic& Diagnostic = City.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = DreamCity::DctCodes::GrammarNotFound;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.File = City.File;
			Diagnostic.Message = Held
				? FString::Printf(TEXT("%s names %s, which is a street profile, not a grammar: its lot is left empty"), *Landmark.DisplayName, *Grammar.Key.ToString())
				: FString::Printf(TEXT("%s names grammar %s, and no import holds it: its lot is left empty"), *Landmark.DisplayName, *Grammar.Key.ToString());
		}
		if (Heights[Index] > 0.0)
		{
			FDreamCityExprNode& Constant = Definition.Expressions.AddDefaulted_GetRef();
			Constant.Op = EDreamCityExprOp::Constant;
			Constant.Value = Heights[Index];
			Landmark.Height = Definition.Expressions.Num() - 1;
		}
		Definition.Landmarks.Add(MoveTemp(Landmark));
	}
}
