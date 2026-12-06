// Copyright DreamMoon. All Rights Reserved.

// A building's masses kept once for its far view, however many of its rules build of one (FDreamCityGrammarOutput::Masses,
// DreamCity::Far::AddMassesOf): a mass a rule hands on to two -- its faces, and a sign's layer over them, as Xindu's offices
// do -- and to a mesh of its own, a box, not three of it; and no lot of the library's cities with a box twice. A box kept
// twice is drawn twice, its windows' lights fighting over its faces.

#include "DreamCityDckCompiler.h"
#include "DreamCityFar.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarMassesOnceTests
{
	/** Whether two of a lot's far boxes are one, to a centimetre and a tenth of a degree. */
	bool Same(const FDreamCityFarMass& A, const FDreamCityFarMass& B)
	{
		return A.Lot == B.Lot && A.Roof == B.Roof && FVector3f::DistSquared(A.Base, B.Base) <= 1.0f && FVector2f::DistSquared(A.Half, B.Half) <= 1.0f
			&& FMath::IsNearlyEqual(A.Yaw, B.Yaw, 0.1f) && FMath::IsNearlyEqual(A.Height, B.Height, 1.0f) && FMath::IsNearlyEqual(A.RoofHeight, B.RoofHeight, 1.0f);
	}

	/** How many of Boxes are another's before them. */
	int32 Twice(TConstArrayView<FDreamCityFarMass> Boxes)
	{
		int32 Out = 0;
		for (int32 Index = 1; Index < Boxes.Num(); ++Index)
		{
			for (int32 Before = 0; Before < Index; ++Before)
			{
				if (Same(Boxes[Index], Boxes[Before]))
				{
					++Out;
					break;
				}
			}
		}
		return Out;
	}

	/** Mesh bounds from the assets, as a bake has them. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarMassHandedOnTest, "DreamCity.Far.Masses.AMassTwoRulesAndAMeshAreBuiltOfIsKeptOnce",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarMassHandedOnTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
		// Its faces, a sign's layer over them, and gear the size of it: each built of the mass the lot is raised into.
		Table.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> setback(Street = 2m, Sides = 1m, Rear = 3m) extrude(20m) Body Signs Gear
    Body  -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Flat }
    Signs -> comp(Faces) { Top: Board }
    Board -> mesh(Kit.Panel)
    Gear  -> mesh(Kit.Panel)
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Flat  -> poly(Material = "/Game/M_Roof")
}
)DCG");
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Table));
		if (!TestFalse(TEXT("the small city compiles"), City.HasErrors()))
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 Looked = 0;
		int32 Kept = 0;
		int32 Doubled = 0;
		for (int32 Index = 0; Index < Built.Layout.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
		{
			const FDreamCityGrammarOutput& Building = Built.Buildings[Index];
			if (Building.Instances.IsEmpty())
			{
				continue;
			}
			++Looked;
			Kept += Building.Masses.Num();
			TArray<FDreamCityFarMass> Boxes;
			DreamCity::Far::AddMassesOf(Built.Layout.Lots[Index].Id, Building.Masses, Boxes);
			Doubled += Twice(Boxes);
		}
		TestTrue(TEXT("buildings looked at"), Looked >= 10);
		TestEqual(TEXT("a mass a building: its faces, its signs and its gear built of the one"), Kept, Looked);
		TestEqual(TEXT("no far box twice"), Doubled, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarMassesLibraryTest, "DreamCity.Far.Masses.NoLotOfTheLibrarysCitiesHasABoxTwice",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarMassesLibraryTest::RunTest(const FString& Parameters)
	{
		const FAssetMeshes Meshes;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &Meshes;
		for (const TCHAR* Package : { TEXT("@dreamcity/cities/Island"), TEXT("@dreamcity/cities/Medieval"), TEXT("@dreamcity/cities/Night"), TEXT("@dreamcity/cities/Wards") })
		{
			FString File;
			FDreamCityPackages::Default().Resolve(Package, TEXT(".dct"), File);
			const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
			if (!TestFalse(FString::Printf(TEXT("%s compiles"), Package), City.HasErrors()))
			{
				continue;
			}
			const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
			int32 Boxes = 0;
			int32 Doubled = 0;
			FString First;
			for (int32 Index = 0; Index < Built.Layout.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
			{
				TArray<FDreamCityFarMass> Lot;
				DreamCity::Far::AddMassesOf(Built.Layout.Lots[Index].Id, Built.Buildings[Index].Masses, Lot);
				Boxes += Lot.Num();
				const int32 Here = Twice(Lot);
				if (Here > 0 && First.IsEmpty())
				{
					First = Built.Layout.Lots[Index].Id.ToString();
				}
				Doubled += Here;
			}
			AddInfo(FString::Printf(TEXT("%s: %d far boxes, %d of them twice%s"), Package, Boxes, Doubled, First.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", the first of lot %s"), *First)));
			TestTrue(FString::Printf(TEXT("%s: boxes looked at"), Package), Boxes > 0);
			TestEqual(FString::Printf(TEXT("%s: no lot with a box twice"), Package), Doubled, 0);
		}
		return true;
	}
}

#endif
