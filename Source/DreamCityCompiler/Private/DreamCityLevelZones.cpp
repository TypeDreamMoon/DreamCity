// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelZones.h"

#include "DreamCityActor.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityZoneActor.h"
#include "Engine/Level.h"
#include "Engine/World.h"

FDreamCityLevelZones::FDreamCityLevelZones(const UWorld& World, const ADreamCityActor* City, const double Tolerance)
{
	for (const ULevel* Level : World.GetLevels())
	{
		if (!Level)
		{
			continue;
		}
		for (const AActor* Actor : Level->Actors)
		{
			const ADreamCityZoneActor* Drawn = Cast<ADreamCityZoneActor>(Actor);
			if (!Drawn || !IsValid(Drawn) || Drawn->IsTemplate() || !Drawn->Spline || !Drawn->Serves(City))
			{
				continue;
			}
			FDreamCityZone& Zone = Zones.AddDefaulted_GetRef();
			Zone.Path = FDreamCityLevelSplines::PathOf(*Drawn);
			Zone.Object = Drawn->GetPathName();
			Zone.Priority = Drawn->Priority;
			Zone.Ring = Drawn->Outline(Tolerance);
			Zone.Rules = Drawn->Rules;
		}
	}
	Zones.StableSort([](const FDreamCityZone& A, const FDreamCityZone& B)
	{
		const int32 ByPath = A.Path.Compare(B.Path, ESearchCase::CaseSensitive);
		return ByPath != 0 ? ByPath < 0 : A.Object.Compare(B.Object, ESearchCase::CaseSensitive) < 0;
	});
}

void FDreamCityLevelZones::ReadZones(TArray<FDreamCityZone>& OutZones) const
{
	OutZones = Zones;
}

namespace DreamCity::Zones
{
	namespace
	{
		/** Less ground than this, cm2, is none: a zone squashed flat, or with its points in a line. */
		constexpr double LeastArea = 10000.0;

		void Warn(FDreamCityCompiledCity& City, const TCHAR* Code, const FString& File, const FDreamCityZone& Zone, const FString& Message)
		{
			FDreamCityDiagnostic& Diagnostic = City.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = Code;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.File = File;
			Diagnostic.Message = Message;
			// The zone it is about, so that the editor can say it on the zone.
			Diagnostic.Object = Zone.Object;
		}

		double AreaOf(const TArray<FVector2D>& Ring)
		{
			double Twice = 0.0;
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
				Twice += A.X * B.Y - B.X * A.Y;
			}
			return FMath::Abs(Twice) * 0.5;
		}
	}

	void Take(const IDreamCityZoneSource& Source, FDreamCityCompiledCity& City, const FString& File)
	{
		using namespace DctCodes;
		TArray<FDreamCityZone> Read;
		Source.ReadZones(Read);
		for (FDreamCityZone& Zone : Read)
		{
			if (Zone.Ring.Num() < 3 || AreaOf(Zone.Ring) < LeastArea)
			{
				Warn(City, ZoneWithoutArea, File, Zone, FString::Printf(TEXT("zone %s covers no ground -- fewer than three points, or points in a line: it is left out"), *Zone.Path));
				continue;
			}
			if (Zone.Rules.bDistrict && !City.Definition.Districts.ContainsByPredicate([&Zone](const FDreamCityDistrictRules& District) { return District.Name == Zone.Rules.District; }))
			{
				Warn(City, ZoneDistrictNotFound, File, Zone, FString::Printf(TEXT("zone %s names district %s, which %s does not have: it is left out"),
					*Zone.Path, Zone.Rules.District.IsNone() ? TEXT("(none)") : *Zone.Rules.District.ToString(), *City.Definition.City));
				continue;
			}
			bool bGrammarsFound = true;
			if (Zone.Rules.bGrammar)
			{
				for (const FDreamCityZoneGrammar& Grammar : Zone.Rules.Grammars)
				{
					const FDreamCityGrammarIR* Found = City.Grammars.Find(Grammar.Name);
					if (!Found || Found->bProfile || Found->bYard)
					{
						Warn(City, ZoneGrammarNotFound, File, Zone, FString::Printf(TEXT("zone %s names grammar %s, which no import of %s holds: it is left out"),
							*Zone.Path, Grammar.Name.IsNone() ? TEXT("(none)") : *Grammar.Name.ToString(), *City.Definition.City));
						bGrammarsFound = false;
						break;
					}
				}
			}
			// None is a yard rule too: it leaves the ground round the buildings as it is.
			if (bGrammarsFound && Zone.Rules.bYard && !Zone.Rules.Yard.IsNone())
			{
				const FDreamCityGrammarIR* Found = City.Grammars.Find(Zone.Rules.Yard);
				if (!Found || !Found->bYard)
				{
					Warn(City, ZoneYardNotFound, File, Zone, FString::Printf(TEXT("zone %s names yard grammar %s, which no import of %s holds as a yard grammar: it is left out"),
						*Zone.Path, *Zone.Rules.Yard.ToString(), *City.Definition.City));
					bGrammarsFound = false;
				}
			}
			if (bGrammarsFound)
			{
				City.Definition.Zones.Add(MoveTemp(Zone));
			}
		}
	}
}
