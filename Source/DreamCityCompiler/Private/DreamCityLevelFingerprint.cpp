// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLevelFingerprint.h"

#include "Components/ActorComponent.h"
#include "DreamCityActor.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityPlotActor.h"
#include "DreamCityZoneActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Hash/xxhash.h"
#include "UObject/UnrealType.h"

namespace DreamCityLevelFingerprintPrivate
{
	void Put(FXxHash64Builder& Hash, const FString& Text)
	{
		Hash.Update(*Text, Text.Len() * sizeof(TCHAR));
		const TCHAR End = 0;
		Hash.Update(&End, sizeof(End));
	}

	/** An object's class and every property it keeps that is not transient, as text -- an object it names by its path --
	 *  or, for an array of plain numbers, as its bytes. */
	void PutObject(FXxHash64Builder& Hash, const UObject& Object)
	{
		Put(Hash, Object.GetClass()->GetPathName());
		for (TFieldIterator<FProperty> It(Object.GetClass()); It; ++It)
		{
			const FProperty* Property = *It;
			// An identity -- a road's, a plot's -- is left out as it always was: it is not copied as text, and it once was
			// not copied by a duplicate either.
			if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient | CPF_NonPIEDuplicateTransient | CPF_TextExportTransient | CPF_Deprecated))
			{
				continue;
			}
			// An object made for the session -- a material instance made to draw it -- has another name in the next.
			if (const FObjectPropertyBase* Reference = CastField<FObjectPropertyBase>(Property))
			{
				const UObject* Named = Reference->GetObjectPropertyValue_InContainer(&Object);
				if (Named && Named->GetPackage() == GetTransientPackage())
				{
					continue;
				}
			}
			Put(Hash, Property->GetName());
			const FArrayProperty* Array = CastField<FArrayProperty>(Property);
			if (Array && Array->Inner->IsA<FNumericProperty>())
			{
				FScriptArrayHelper Helper(Array, Array->ContainerPtrToValuePtr<void>(&Object));
				Hash.Update(Helper.GetRawPtr(), static_cast<uint64>(Helper.Num()) * Array->Inner->GetElementSize());
				continue;
			}
			for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
			{
				FString Text;
				Property->ExportText_InContainer(Index, Text, &Object, nullptr, const_cast<UObject*>(&Object), PPF_None);
				Put(Hash, Text);
			}
		}
	}

	/** An actor: its path as a .dct names it, its properties, then each of its components', by name. */
	void PutActor(FXxHash64Builder& Hash, const AActor& Actor)
	{
		Put(Hash, FDreamCityLevelSplines::PathOf(Actor));
		PutObject(Hash, Actor);
		TInlineComponentArray<UActorComponent*> Components(&Actor);
		Components.Sort([](const UActorComponent& A, const UActorComponent& B) { return A.GetName() < B.GetName(); });
		for (const UActorComponent* Component : Components)
		{
			Put(Hash, Component->GetName());
			PutObject(Hash, *Component);
		}
	}
}

namespace DreamCity::Project
{
	uint64 LevelFingerprint(const UWorld& World, const ADreamCityActor* For, const TConstArrayView<FString> LevelPaths)
	{
		using namespace DreamCityLevelFingerprintPrivate;
		TArray<const AActor*> Read;
		for (TActorIterator<AActor> It(const_cast<UWorld*>(&World)); It; ++It)
		{
			const AActor* Actor = *It;
			if (!Actor || !IsValid(Actor) || Actor->IsTemplate())
			{
				continue;
			}
			if (const ADreamCityZoneActor* Zone = Cast<ADreamCityZoneActor>(Actor))
			{
				if (Zone->Serves(For))
				{
					Read.Add(Actor);
				}
				continue;
			}
			if (const ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(Actor))
			{
				if (Plot->PlotId.IsValid() && Plot->Serves(For))
				{
					Read.Add(Actor);
				}
				continue;
			}
			// At a path read, or in a folder read: a spline, the paint, an actor of the ground.
			const FString Path = FDreamCityLevelSplines::PathOf(*Actor);
			if (LevelPaths.ContainsByPredicate([&Path](const FString& Each) { return !Each.IsEmpty() && (Path == Each || Path.StartsWith(Each + TEXT("/"))); }))
			{
				Read.Add(Actor);
			}
		}
		if (Read.IsEmpty())
		{
			return 0;
		}
		Read.Sort([](const AActor& A, const AActor& B)
		{
			const FString PathA = FDreamCityLevelSplines::PathOf(A);
			const FString PathB = FDreamCityLevelSplines::PathOf(B);
			return PathA != PathB ? PathA < PathB : A.GetName() < B.GetName();
		});
		FXxHash64Builder Hash;
		for (const AActor* Actor : Read)
		{
			PutActor(Hash, *Actor);
		}
		const uint64 Value = Hash.Finalize().Hash;
		return Value == 0 ? 1 : Value;
	}
}
