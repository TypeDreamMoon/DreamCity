// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPopulation.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/UnrealType.h"

namespace DreamCityPopulationPrivate
{
	/** The object a property of a struct holds, by its name: hard, or soft and loaded now; none where there is no such
	 *  property, it holds no object, or what it holds is not a T. */
	template <typename T>
	T* ObjectNamed(const UStruct* Struct, const void* Container, const TCHAR* Name)
	{
		const FProperty* Property = Struct->FindPropertyByName(FName(Name));
		UObject* Object = nullptr;
		if (const FSoftObjectProperty* Soft = CastField<FSoftObjectProperty>(Property))
		{
			Object = Soft->GetPropertyValue_InContainer(Container).LoadSynchronous();
		}
		else if (const FObjectPropertyBase* Hard = CastField<FObjectPropertyBase>(Property))
		{
			Object = Hard->GetObjectPropertyValue_InContainer(Container);
		}
		return Cast<T>(Object);
	}

	/** The path a soft object property of a struct holds, by its name; none where it is no soft property or holds none. */
	FSoftObjectPath PathNamed(const UStruct* Struct, const void* Container, const TCHAR* Name)
	{
		const FSoftObjectProperty* Soft = CastField<FSoftObjectProperty>(Struct->FindPropertyByName(FName(Name)));
		return Soft ? Soft->GetPropertyValue_InContainer(Container).ToSoftObjectPath() : FSoftObjectPath();
	}

	/**
	 * Why a variant's body is no body to walk in, or nothing where it is one or there is none: it does not load from where
	 * the variant says it is; or it cannot be moved, and worn would stand in its bind pose -- it has no skeleton, or the anim
	 * blueprint it runs after its animation has none (it could not be compiled).
	 */
	FString WhyNoBody(const USkeletalMesh* Body, const FSoftObjectPath& Path)
	{
		if (!Body)
		{
			return Path.IsNull() ? FString() : FString::Printf(TEXT("its skeletal mesh %s does not load"), *Path.ToString());
		}
		if (!Body->GetSkeleton())
		{
			return FString::Printf(TEXT("its skeletal mesh %s has no skeleton to move it by, and worn would stand in its bind pose"), *Body->GetPathName());
		}
		const UClass* After = Body->GetPostProcessAnimBlueprint().Get();
		const IAnimClassInterface* Anim = IAnimClassInterface::GetFromClass(After);
		if (Anim && !Anim->GetTargetSkeleton())
		{
			return FString::Printf(TEXT("the anim blueprint %s its skeletal mesh %s runs after its animation has no skeleton (it could not be compiled), and worn it would stand in its bind pose"),
				*After->GetPathName(), *Body->GetPathName());
		}
		return FString();
	}

	/** A number property of a struct by its name, Default where there is none. */
	double NumberNamed(const UStruct* Struct, const void* Container, const TCHAR* Name, const double Default)
	{
		const FNumericProperty* Property = CastField<FNumericProperty>(Struct->FindPropertyByName(FName(Name)));
		if (!Property)
		{
			return Default;
		}
		const void* Value = Property->ContainerPtrToValuePtr<void>(Container);
		return Property->IsFloatingPoint() ? Property->GetFloatingPointPropertyValue(Value) : static_cast<double>(Property->GetSignedIntPropertyValue(Value));
	}

	/** A name property of a struct by its name; a string one read as a name. None where there is neither. */
	FName NameNamed(const UStruct* Struct, const void* Container, const TCHAR* Name)
	{
		const FProperty* Property = Struct->FindPropertyByName(FName(Name));
		if (const FNameProperty* Named = CastField<FNameProperty>(Property))
		{
			return Named->GetPropertyValue_InContainer(Container);
		}
		if (const FStrProperty* Text = CastField<FStrProperty>(Property))
		{
			return FName(*Text->GetPropertyValue_InContainer(Container));
		}
		return NAME_None;
	}

	/** Whether an array of names, a property of a struct by its name, holds Wanted. */
	bool NamesHold(const UStruct* Struct, const void* Container, const TCHAR* Name, const FName Wanted)
	{
		const FArrayProperty* Array = CastField<FArrayProperty>(Struct->FindPropertyByName(FName(Name)));
		const FNameProperty* Inner = Array ? CastField<FNameProperty>(Array->Inner) : nullptr;
		if (!Inner || Wanted.IsNone())
		{
			return false;
		}
		FScriptArrayHelper Items(Array, Array->ContainerPtrToValuePtr<void>(Container));
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			if (Inner->GetPropertyValue(Items.GetRawPtr(Index)) == Wanted)
			{
				return true;
			}
		}
		return false;
	}
}

namespace DreamCity
{
	TArray<FDreamCityPersonType> ReadPopulation(const UObject* Population, const FName Platform, TArray<FString>* OutSaid)
	{
		using namespace DreamCityPopulationPrivate;

		TArray<FDreamCityPersonType> Types;
		const auto Say = [OutSaid](FString Text)
		{
			if (OutSaid)
			{
				OutSaid->Add(MoveTemp(Text));
			}
		};
		if (!Population)
		{
			return Types;
		}
		const UClass* Class = Population->GetClass();
		const FArrayProperty* Variants = CastField<FArrayProperty>(Class->FindPropertyByName(TEXT("Variants")));
		const FStructProperty* Variant = Variants ? CastField<FStructProperty>(Variants->Inner) : nullptr;
		if (!Variant)
		{
			Say(FString::Printf(TEXT("%s has no Variants: it is no population"), *Population->GetPathName()));
			return Types;
		}
		UPhysicsAsset* Physics = ObjectNamed<UPhysicsAsset>(Class, Population, TEXT("PhysicsAsset"));
		UAnimSequenceBase* Walk = ObjectNamed<UAnimSequenceBase>(Class, Population, TEXT("WalkAnimation"));
		UAnimSequenceBase* Idle = ObjectNamed<UAnimSequenceBase>(Class, Population, TEXT("IdleAnimation"));
		// What they carry in the rain, in which hand, and played under it.
		UStaticMesh* Umbrella = ObjectNamed<UStaticMesh>(Class, Population, TEXT("Umbrella"));
		const FName UmbrellaSocket = NameNamed(Class, Population, TEXT("UmbrellaSocket"));
		UAnimSequenceBase* UmbrellaPose = ObjectNamed<UAnimSequenceBase>(Class, Population, TEXT("UmbrellaPose"));
		// How its people are at the points someone uses: each a kind, a loop, and sitting down and getting up where given.
		TArray<FDreamCityPersonPose> Poses;
		const FArrayProperty* PoseArray = CastField<FArrayProperty>(Class->FindPropertyByName(TEXT("Poses")));
		if (const FStructProperty* PoseStruct = PoseArray ? CastField<FStructProperty>(PoseArray->Inner) : nullptr)
		{
			FScriptArrayHelper Each(PoseArray, PoseArray->ContainerPtrToValuePtr<void>(Population));
			for (int32 Index = 0; Index < Each.Num(); ++Index)
			{
				const void* Item = Each.GetRawPtr(Index);
				FDreamCityPersonPose Pose;
				Pose.Kind = NameNamed(PoseStruct->Struct, Item, TEXT("Kind"));
				Pose.Loop = ObjectNamed<UAnimSequenceBase>(PoseStruct->Struct, Item, TEXT("Loop"));
				Pose.Enter = ObjectNamed<UAnimSequenceBase>(PoseStruct->Struct, Item, TEXT("Enter"));
				Pose.Leave = ObjectNamed<UAnimSequenceBase>(PoseStruct->Struct, Item, TEXT("Leave"));
				if (!Pose.Kind.IsNone() && Pose.Loop)
				{
					Poses.Add(MoveTemp(Pose));
				}
			}
		}
		FScriptArrayHelper Items(Variants, Variants->ContainerPtrToValuePtr<void>(Population));
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			const void* Item = Items.GetRawPtr(Index);
			const UScriptStruct* Struct = Variant->Struct;
			const FName Id = NameNamed(Struct, Item, TEXT("Id"));
			const FString Called = Id.IsNone() ? FString::Printf(TEXT("variant %d"), Index) : Id.ToString();
			if (NamesHold(Struct, Item, TEXT("OverBudgetPlatforms"), Platform))
			{
				Say(FString::Printf(TEXT("%s of %s is over the budget of %s: left out"), *Called, *Population->GetName(), *Platform.ToString()));
				continue;
			}
			UStaticMesh* Far = ObjectNamed<UStaticMesh>(Struct, Item, TEXT("FarMesh"));
			if (!Far)
			{
				Say(FString::Printf(TEXT("%s of %s has no far mesh to be drawn by: left out"), *Called, *Population->GetName()));
				continue;
			}
			USkeletalMesh* Body = ObjectNamed<USkeletalMesh>(Struct, Item, TEXT("SkeletalMesh"));
			if (const FString Why = WhyNoBody(Body, PathNamed(Struct, Item, TEXT("SkeletalMesh"))); !Why.IsEmpty())
			{
				Say(FString::Printf(TEXT("%s of %s is left out, the others coming instead: %s"), *Called, *Population->GetName(), *Why));
				continue;
			}
			FDreamCityPersonType& Type = Types.AddDefaulted_GetRef();
			Type.Name = Id;
			Type.Mesh = Far;
			Type.Weight = static_cast<float>(FMath::Max(NumberNamed(Struct, Item, TEXT("Weight"), 1.0), 0.0));
			Type.Body = Body;
			Type.PhysicsAsset = Physics;
			Type.WalkAnimation = Walk;
			Type.IdleAnimation = Idle;
			Type.Poses = Poses;
			Type.Umbrella = Umbrella;
			Type.UmbrellaSocket = UmbrellaSocket;
			Type.UmbrellaPose = UmbrellaPose;
		}
		return Types;
	}
}
