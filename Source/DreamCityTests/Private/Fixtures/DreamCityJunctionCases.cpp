// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityJunctionCases.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace DreamCityTests
{
	namespace
	{
		constexpr double CentimetresPerMetre = 100.0;

		bool ReadPoint(const TSharedPtr<FJsonValue>& Value, FVector2D& OutPoint)
		{
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (!Value.IsValid() || !Value->TryGetArray(Pair) || Pair->Num() != 2)
			{
				return false;
			}
			double X = 0;
			double Y = 0;
			if (!(*Pair)[0]->TryGetNumber(X) || !(*Pair)[1]->TryGetNumber(Y))
			{
				return false;
			}
			OutPoint = FVector2D(X, Y) * CentimetresPerMetre;
			return true;
		}
	}

	bool LoadJunctionCases(TArray<FJunctionCase>& OutCases, FString& OutError)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		if (!Plugin.IsValid())
		{
			OutError = TEXT("the DreamCity plugin is not known to the plugin manager");
			return false;
		}
		const FString Path = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Cases"), TEXT("Junctions.json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *Path);
			return false;
		}

		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			OutError = FString::Printf(TEXT("%s is not valid JSON"), *Path);
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Cases = nullptr;
		if (!Root->TryGetArrayField(TEXT("cases"), Cases))
		{
			OutError = FString::Printf(TEXT("%s has no \"cases\" array"), *Path);
			return false;
		}

		for (const TSharedPtr<FJsonValue>& CaseValue : *Cases)
		{
			const TSharedPtr<FJsonObject>* CaseObject = nullptr;
			if (!CaseValue.IsValid() || !CaseValue->TryGetObject(CaseObject))
			{
				OutError = TEXT("a case is not an object");
				return false;
			}
			FJunctionCase& Case = OutCases.AddDefaulted_GetRef();
			(*CaseObject)->TryGetStringField(TEXT("name"), Case.Name);
			(*CaseObject)->TryGetStringField(TEXT("summary"), Case.Summary);
			(*CaseObject)->TryGetStringField(TEXT("expected"), Case.Expected);
			if (Case.Name.IsEmpty())
			{
				OutError = TEXT("a case has no name");
				return false;
			}

			const TArray<TSharedPtr<FJsonValue>>* Roads = nullptr;
			if (!(*CaseObject)->TryGetArrayField(TEXT("roads"), Roads))
			{
				OutError = FString::Printf(TEXT("case %s has no roads"), *Case.Name);
				return false;
			}
			for (const TSharedPtr<FJsonValue>& RoadValue : *Roads)
			{
				const TSharedPtr<FJsonObject>* RoadObject = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
				if (!RoadValue.IsValid() || !RoadValue->TryGetObject(RoadObject) || !(*RoadObject)->TryGetArrayField(TEXT("points"), Points))
				{
					OutError = FString::Printf(TEXT("case %s has a road without points"), *Case.Name);
					return false;
				}
				FCaseRoad& Road = Case.Roads.AddDefaulted_GetRef();
				(*RoadObject)->TryGetStringField(TEXT("class"), Road.Class);
				(*RoadObject)->TryGetBoolField(TEXT("closed"), Road.bClosed);
				double Width = 0;
				if ((*RoadObject)->TryGetNumberField(TEXT("width"), Width))
				{
					Road.Width = Width * CentimetresPerMetre;
				}
				for (const TSharedPtr<FJsonValue>& PointValue : *Points)
				{
					FVector2D Point;
					if (!ReadPoint(PointValue, Point))
					{
						OutError = FString::Printf(TEXT("case %s has a point that is not [x, y]"), *Case.Name);
						return false;
					}
					Road.Points.Add(Point);
				}
			}
		}
		return true;
	}

	FBaselineInput ToBaselineInput(const FJunctionCase& Case)
	{
		FBaselineInput Input;
		Input.Name = FString::Printf(TEXT("Cases/%s"), *Case.Name);
		Input.RoadHalfWidth = 600.0;
		for (const FCaseRoad& Road : Case.Roads)
		{
			Input.Roads.Add(Road.Points);
			Input.ClosedRoads.Add(Road.bClosed);
		}
		return Input;
	}
}
