// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmallRoads.h"

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLayout.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCitySplineActor.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "Logging/MessageLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "DreamCitySmallRoads"

namespace DreamCitySmallRoadsPrivate
{
	/** Drawn everywhere with nothing selected, at most this many roads: more are drawn a selection at a time. */
	constexpr int32 MostEverywhere = 500;

	bool InRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& P = Ring[Index];
			const FVector2D& Q = Ring[Previous];
			if ((P.Y > Point.Y) != (Q.Y > Point.Y) && Point.X < (Q.X - P.X) * (Point.Y - P.Y) / (Q.Y - P.Y) + P.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** The point halfway along a line. */
	FVector2D Halfway(const TArray<FVector2D>& Points)
	{
		double Length = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(Points[Index - 1], Points[Index]);
		}
		double Left = Length * 0.5;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double Step = FVector2D::Distance(Points[Index - 1], Points[Index]);
			if (Step >= Left && Step > 0)
			{
				return FMath::Lerp(Points[Index - 1], Points[Index], Left / Step);
			}
			Left -= Step;
		}
		return Points.IsEmpty() ? FVector2D::ZeroVector : Points.Last();
	}

	/** Where the text's network block opens and closes, its braces; false where it has none. Strings and comments skipped. */
	bool FindNetwork(const FString& Text, int32& OutOpen, int32& OutClose)
	{
		OutOpen = INDEX_NONE;
		int32 Depth = 0;
		for (int32 At = 0; At < Text.Len(); ++At)
		{
			const TCHAR Char = Text[At];
			if (Char == TEXT('"'))
			{
				for (++At; At < Text.Len() && Text[At] != TEXT('"'); ++At)
				{
					At += Text[At] == TEXT('\\') ? 1 : 0;
				}
				continue;
			}
			if (Char == TEXT('/') && At + 1 < Text.Len() && Text[At + 1] == TEXT('/'))
			{
				while (At < Text.Len() && Text[At] != TEXT('\n'))
				{
					++At;
				}
				continue;
			}
			if (OutOpen == INDEX_NONE)
			{
				const bool bWordStart = At == 0 || !(FChar::IsAlnum(Text[At - 1]) || Text[At - 1] == TEXT('_'));
				if (bWordStart && Text.Mid(At, 7) == TEXT("network") && (At + 7 >= Text.Len() || !(FChar::IsAlnum(Text[At + 7]) || Text[At + 7] == TEXT('_'))))
				{
					int32 Brace = At + 7;
					while (Brace < Text.Len() && FChar::IsWhitespace(Text[Brace]))
					{
						++Brace;
					}
					if (Brace < Text.Len() && Text[Brace] == TEXT('{'))
					{
						OutOpen = Brace;
						Depth = 1;
						At = Brace;
					}
				}
				continue;
			}
			if (Char == TEXT('{'))
			{
				++Depth;
			}
			else if (Char == TEXT('}') && --Depth == 0)
			{
				OutClose = At;
				return true;
			}
		}
		return false;
	}

	/**
	 * The .dct at File given Name = streets("Folder", Class = Class) as the last thing its network holds, unless something
	 * there reads the folder already. False, said, where it cannot be read or written or has no network.
	 */
	bool ReadStreetsIn(const FString& File, const FString& Folder, const FName Class, bool& bOutAdded, FText& OutError)
	{
		bOutAdded = false;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			OutError = FText::Format(LOCTEXT("NoText", "could not read {0}"), FText::FromString(File));
			return false;
		}
		if (Text.Contains(FString::Printf(TEXT("streets(\"%s\""), *Folder)))
		{
			return true;
		}
		int32 Open = INDEX_NONE;
		int32 Close = INDEX_NONE;
		if (!FindNetwork(Text, Open, Close))
		{
			OutError = FText::Format(LOCTEXT("NoNetwork", "{0} has no network to read the small roads drawn by hand in"), FText::FromString(File));
			return false;
		}
		const FString Newline = Text.Contains(TEXT("\r\n")) ? TEXT("\r\n") : TEXT("\n");
		// Named as nothing else is.
		FString Name = TEXT("HandStreets");
		for (int32 Suffix = 2; Text.Contains(Name + TEXT(" =")) || Text.Contains(Name + TEXT("=")); ++Suffix)
		{
			Name = FString::Printf(TEXT("HandStreets%d"), Suffix);
		}
		// Indented one step in from the line the network closes on.
		int32 LineStart = Close;
		while (LineStart > 0 && Text[LineStart - 1] != TEXT('\n'))
		{
			--LineStart;
		}
		const FString Before = Text.Mid(LineStart, Close - LineStart);
		const bool bOwnLine = Before.TrimStart().IsEmpty();
		const FString Indent = (bOwnLine ? Before : FString()) + TEXT("    ");
		const FString Statement = FString::Printf(TEXT("%s%s = streets(\"%s\", Class = %s);"), *Indent, *Name, *Folder, *Class.ToString());
		const FString Drawn = bOwnLine ? Text.Left(LineStart) + Statement + Newline + Text.Mid(LineStart)
			: Text.Left(Close) + Newline + Statement + Newline + Text.Mid(Close);
		if (!FFileHelper::SaveStringToFile(Drawn, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			OutError = FText::Format(LOCTEXT("NoWrite", "could not write {0}"), FText::FromString(File));
			return false;
		}
		bOutAdded = true;
		return true;
	}
}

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

	FDreamCityDrawnSmallRoads DrawSmallRoadsIn(ADreamCityActor& Actor, const FBox2D& Box, const FDreamCityLayout* AsBuilt)
	{
		using namespace DreamCitySmallRoadsPrivate;
		FDreamCityDrawnSmallRoads Out;
		const UDreamCityData* City = Actor.City;
		UWorld* World = Actor.GetWorld();
		if (!City || !World)
		{
			Out.Error = LOCTEXT("DrawNoCity", "compile the city before drawing its small roads.");
			return Out;
		}
		if (!AsBuilt && !City->KeepsFills())
		{
			Out.Error = LOCTEXT("DrawOlderBake", "it was baked by an older DreamCity, which did not keep the small roads its fills laid: compile it, then draw them.");
			return Out;
		}
		const TArray<FDreamCityKeptArea>& FilledAreas = AsBuilt ? AsBuilt->FilledAreas : City->FilledAreas;
		const TArray<FDreamCityKeptStreet>& FilledStreets = AsBuilt ? AsBuilt->Filled : City->FilledStreets;
		const FDreamCityNetwork& Network = AsBuilt ? AsBuilt->Network : City->Network;
		const FString File = DreamCity::Project::ResolveCity(Actor.Source);
		Out.Folder = FPaths::GetBaseFilename(File) + TEXT("/Streets");

		// The blocks the box touches, and the roads the fills laid in them.
		TArray<FDreamCityKeptArea> Areas;
		for (const FDreamCityKeptArea& Area : FilledAreas)
		{
			if (Area.Polygon.Num() >= 3 && FBox2D(Area.Polygon).Intersect(Box))
			{
				Areas.Add(Area);
			}
		}
		// A street along a landmark's ground follows the ground, not a hand: it is kept as it is, not drawn.
		TArray<const FDreamCityKeptStreet*> Streets;
		TArray<const FDreamCityKeptStreet*> Along;
		for (const FDreamCityKeptStreet& Street : FilledStreets)
		{
			const FVector2D Middle = Halfway(Street.Points);
			if (Street.Points.Num() >= 2 && Areas.ContainsByPredicate([&Street, &Middle](const FDreamCityKeptArea& Area)
			{
				return Area.Pass == Street.Pass && InRing(Middle, Area.Polygon);
			}))
			{
				(Street.Along.IsValid() ? Along : Streets).Add(&Street);
			}
		}
		if (Streets.IsEmpty())
		{
			Out.Error = LOCTEXT("DrawNone", "its fills laid no small roads there.");
			return Out;
		}

		// The text reads the folder.
		TMap<FName, int32> Classes;
		for (const FDreamCityKeptStreet* Street : Streets)
		{
			++Classes.FindOrAdd(Street->Class);
		}
		FName Most;
		for (const TPair<FName, int32>& Each : Classes)
		{
			if (Most.IsNone() || Each.Value > Classes[Most] || (Each.Value == Classes[Most] && Each.Key.LexicalLess(Most)))
			{
				Most = Each.Key;
			}
		}
		if (!ReadStreetsIn(File, Out.Folder, Most, Out.bStatementAdded, Out.Error))
		{
			return Out;
		}

		// The roads' heights where the city laid them.
		TMap<FDreamCityId, TArray<FVector>> Laid;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Laid.FindOrAdd(Edge.Parent).Append(Edge.Points);
		}
		const FScopedTransaction Transaction(LOCTEXT("Draw", "Draw Small Roads As Splines"));
		for (const FDreamCityKeptStreet* Street : Streets)
		{
			FActorSpawnParameters Spawning;
			Spawning.bDeferConstruction = true;
			ADreamCitySplineActor* Spline = World->SpawnActor<ADreamCitySplineActor>(ADreamCitySplineActor::StaticClass(), FTransform::Identity, Spawning);
			if (!Spline)
			{
				continue;
			}
			Spline->SourceId = DreamCity::Kept::DrawnGuid(*Street);
			Spline->Road.bClass = true;
			Spline->Road.Class = Street->Class;
			USplineComponent& Curve = *Spline->Spline;
			Curve.ClearSplinePoints(false);
			const TArray<FVector>* Heights = Laid.Find(Street->Id);
			for (const FVector2D& Point : Street->Points)
			{
				double Z = 0;
				double Nearest = TNumericLimits<double>::Max();
				for (const FVector& Each : Heights ? *Heights : TArray<FVector>())
				{
					const double Distance = FVector2D::DistSquared(FVector2D(Each), Point);
					if (Distance < Nearest)
					{
						Nearest = Distance;
						Z = Each.Z;
					}
				}
				Curve.AddSplinePoint(FVector(Point, Z), ESplineCoordinateSpace::World, false);
			}
			for (int32 Index = 0; Index < Curve.GetNumberOfSplinePoints(); ++Index)
			{
				Curve.SetSplinePointType(Index, ESplinePointType::Linear, false);
			}
			Curve.SetClosedLoop(Street->bClosed, false);
			Curve.UpdateSpline();
			Spline->FinishSpawning(FTransform::Identity);
			Spline->SetActorLabel(FString::Printf(TEXT("%s_%06llx"), *Street->Class.ToString(), Street->Id.Value & 0xffffffull));
			Spline->SetFolderPath(FName(*Out.Folder));
			++Out.Streets;
		}

		// Their blocks kept, so the fills lay nothing again there; what was kept of their roads is the splines' now.
		UDreamCityOverrides* Overrides = OverridesOf(Actor);
		if (Overrides)
		{
			Overrides->Modify();
			TSet<FDreamCityId> Drawn;
			for (const FDreamCityKeptStreet* Street : Streets)
			{
				Drawn.Add(Street->Id);
			}
			Overrides->KeptStreets.RemoveAll([&Drawn](const FDreamCityKeptStreet& Each) { return Drawn.Contains(Each.Id); });
			for (const FDreamCityKeptStreet* Street : Along)
			{
				if (!Overrides->KeptStreets.ContainsByPredicate([Street](const FDreamCityKeptStreet& Each) { return Each.Id == Street->Id; }))
				{
					Overrides->KeptStreets.Add(*Street);
				}
			}
			for (const FDreamCityKeptArea& Area : Areas)
			{
				if (!Overrides->KeptAreas.ContainsByPredicate([&Area](const FDreamCityKeptArea& Each) { return Each.Block == Area.Block && Each.Pass == Area.Pass; }))
				{
					Overrides->KeptAreas.Add(Area);
					++Out.Blocks;
				}
			}
			Overrides->MarkPackageDirty();
		}
		return Out;
	}

	int32 DrawSmallRoads(ADreamCityActor& Actor)
	{
		using namespace DreamCitySmallRoadsPrivate;
		FMessageLog Log(TEXT("DreamCity"));
		const FText Label = FText::FromString(Actor.GetActorLabel());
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
		if (!Selected.IsValid && Actor.City && Actor.City->FilledStreets.Num() > MostEverywhere)
		{
			Log.Warning(FText::Format(LOCTEXT("DrawTooMany", "{0} has {1} small roads: select something to draw the ones in its box as splines, a part of the city at a time."),
				Label, Actor.City->FilledStreets.Num()));
			Log.Open(EMessageSeverity::Warning);
			return 0;
		}
		const FBox2D Box = Selected.IsValid ? FBox2D(FVector2D(Selected.Min), FVector2D(Selected.Max)) : FBox2D(FVector2D(-1e12), FVector2D(1e12));
		const FDreamCityDrawnSmallRoads Drawn = DrawSmallRoadsIn(Actor, Box);
		if (!Drawn.Error.IsEmpty())
		{
			Log.Error(FText::Format(LOCTEXT("DrawFailed", "{0}: {1}"), Label, Drawn.Error));
			Log.Open(EMessageSeverity::Error);
			return 0;
		}
		Log.Info(FText::Format(LOCTEXT("Drew", "{0}: drew {1} small roads as splines in {2}, their {3} blocks kept{4}. Shape them, add to them or draw new ones there."),
			Label, Drawn.Streets, FText::FromString(Drawn.Folder), Drawn.Blocks,
			Drawn.bStatementAdded ? LOCTEXT("Added", "; the .dct reads the folder with streets() now") : FText::GetEmpty()));
		CompileActor(Actor);
		return Drawn.Streets;
	}
}

#undef LOCTEXT_NAMESPACE
