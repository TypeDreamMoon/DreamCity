// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityBakedTown.h"

#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

namespace DreamCityTests
{
	const TCHAR* const PanelMesh = TEXT("/Game/Kit/SM_Panel");
	const TCHAR* const OtherMesh = TEXT("/Game/Kit/SM_Other");
	const TCHAR* const GoneMesh = TEXT("/Game/Kit/SM_Gone");

	bool FBakedTown::Make(FAutomationTestBase& Test)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), FString(BoxKit).Replace(TEXT("Panel { "), TEXT("Panel { Mesh = \"/Game/Kit/SM_Panel\"; ")));
		City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		if (!Test.TestFalse(TEXT("the town compiles"), City.HasErrors()))
		{
			return false;
		}
		const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
		TArray<int32> Lots;
		for (int32 Index = 0; Index < Plain.Buildings.Num(); ++Index)
		{
			if (Plain.Buildings[Index].Instances.Num() >= 4)
			{
				Lots.Add(Index);
			}
		}
		if (!Test.TestTrue(TEXT("lots to change"), Lots.Num() >= 3))
		{
			return false;
		}
		Overrides.Reset(NewObject<UDreamCityOverrides>());
		Overrides->FindOrAddLot(Plain.Layout.Lots[Lots[0]].Id).Values.Add(TEXT("height"), 2400.0);
		Overrides->FindOrAddLot(Plain.Layout.Lots[Lots[1]].Id).bDetached = true;
		const TArray<FDreamCityGrammarInstance>& Pieces = Plain.Buildings[Lots[2]].Instances;
		Overrides->FindOrAddInstance(Pieces[0].Instance).bHidden = true;
		Overrides->FindOrAddInstance(Pieces[1].Instance).Offset = FTransform(FRotator(0, 5, 0), FVector(0, -30, 10));
		Overrides->FindOrAddInstance(Pieces[2].Instance).Mesh = OtherMesh;
		Overrides->FindOrAddInstance(Pieces[3].Instance).Mesh = GoneMesh;

		Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
		Data.Reset(NewObject<UDreamCityData>());
		DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return Mesh == PanelMesh || Mesh == OtherMesh; }, Overrides.Get());
		return true;
	}

	bool SameBits(const FTransform& A, const FTransform& B)
	{
		const FQuat RotationA = A.GetRotation();
		const FQuat RotationB = B.GetRotation();
		const FVector TranslationA = A.GetTranslation();
		const FVector TranslationB = B.GetTranslation();
		const FVector ScaleA = A.GetScale3D();
		const FVector ScaleB = B.GetScale3D();
		return FMemory::Memcmp(&RotationA, &RotationB, sizeof(FQuat)) == 0 && FMemory::Memcmp(&TranslationA, &TranslationB, sizeof(FVector)) == 0
			&& FMemory::Memcmp(&ScaleA, &ScaleB, sizeof(FVector)) == 0;
	}

	bool SameGroups(const TConstArrayView<FDreamCityInstanceGroup> A, const TConstArrayView<FDreamCityInstanceGroup> B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Group = 0; Group < A.Num(); ++Group)
		{
			if (A[Group].Mesh != B[Group].Mesh || A[Group].Instances != B[Group].Instances || A[Group].Lots != B[Group].Lots || A[Group].Transforms.Num() != B[Group].Transforms.Num())
			{
				return false;
			}
			for (int32 Index = 0; Index < A[Group].Transforms.Num(); ++Index)
			{
				if (!SameBits(A[Group].Transforms[Index], B[Group].Transforms[Index]))
				{
					return false;
				}
			}
		}
		return true;
	}

	bool SameSurfaces(const TConstArrayView<FDreamCitySurfaceMesh> A, const TConstArrayView<FDreamCitySurfaceMesh> B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (A[Index].Kind != B[Index].Kind || A[Index].Material != B[Index].Material || A[Index].Indices != B[Index].Indices || A[Index].UVs != B[Index].UVs
				|| A[Index].Positions.Num() != B[Index].Positions.Num()
				|| FMemory::Memcmp(A[Index].Positions.GetData(), B[Index].Positions.GetData(), A[Index].Positions.Num() * sizeof(FVector3f)) != 0)
			{
				return false;
			}
		}
		return true;
	}
}
