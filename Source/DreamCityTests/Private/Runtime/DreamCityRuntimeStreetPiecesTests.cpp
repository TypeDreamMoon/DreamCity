// Copyright DreamMoon. All Rights Reserved.

// What the street profiles placed, drawn by a city grown at run time: each cell draws, with its streets, the pieces the
// bake placed there, piece for piece and to the bit, with their meshes and the materials their roads drew; and they go
// with the cell.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRuntimeStreetPiecesTests
{
	using namespace DreamCityTests;

	/** Meshes and materials every project has, for the town's posts to be drawn with. */
	const TCHAR* const Cylinder = TEXT("/Engine/BasicShapes/Cylinder");
	const TCHAR* const Paints[] = { TEXT("/Engine/BasicShapes/BasicShapeMaterial"), TEXT("/Engine/EngineMaterials/WorldGridMaterial") };

	/** The small town's roads dressed with posts, baked: the posts an engine mesh painted with engine materials. */
	bool BakeDressedTown(FAutomationTestBase& Test, UDreamCityData& Out)
	{
		FFileTable Files = DressedFiles();
		FString& Kit = Files.Texts[TEXT("Lib/kits/Street.dck")];
		Kit = Kit.Replace(PostMesh, Cylinder).Replace(TEXT("/Game/Street/MI_Green"), Paints[0]).Replace(TEXT("/Game/Street/MI_Black"), Paints[1]);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		if (!Test.TestFalse(TEXT("the town compiles"), City.HasErrors()))
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		DreamCity::Project::Bake(City, Built, Out, [](const FString& Mesh) { return Mesh == Cylinder; });
		return true;
	}

	/** Updates until everything in range is drawn, as frames would; false if it never is. */
	bool Settle(UDreamCityRuntimeComponent& Runtime)
	{
		const double Started = FPlatformTime::Seconds();
		Runtime.Update();
		while (!Runtime.IsSettled())
		{
			if (FPlatformTime::Seconds() - Started > 60.0)
			{
				return false;
			}
			FPlatformProcess::Sleep(0.0005f);
			Runtime.Update();
		}
		return true;
	}

	/** The instanced meshes of an actor drawing the mesh at Path. */
	int32 ComponentsDrawing(const AActor& Actor, const TCHAR* Path)
	{
		TArray<UInstancedStaticMeshComponent*> Components;
		Actor.GetComponents(Components);
		int32 Count = 0;
		for (const UInstancedStaticMeshComponent* Component : Components)
		{
			Count += Component->GetStaticMesh() && Component->GetStaticMesh()->GetPathName().StartsWith(Path) ? 1 : 0;
		}
		return Count;
	}
}

namespace StreetPiecesTests = DreamCityRuntimeStreetPiecesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeStreetPiecesTest, "DreamCity.Runtime.Stream.StreetPiecesAreDrawnWithTheirStreetsAsTheBakePlacedThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeStreetPiecesTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	if (!StreetPiecesTests::BakeDressedTown(*this, *Data))
	{
		return false;
	}
	const int32 Placed = Data->StreetPieceCount();
	if (!TestTrue(FString::Printf(TEXT("posts along the roads (%d)"), Placed), Placed > 50))
	{
		return false;
	}

	// The 200 m by 150 m town in 50 m cells, every one in range of its middle.
	constexpr double CellSize = 5000.0;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
	Runtime->City = Data.Get();
	Runtime->CellSize = CellSize;
	Runtime->LoadingRange = 20000.0;
	Holder->SetRootComponent(Runtime);
	Runtime->RegisterComponent();
	Holder->SetActorTransform(FTransform(FRotator(10, 35, -5), FVector(90000, -40000, 3000), FVector(1.5, 0.75, 2.0)));
	Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Runtime->Update();
	Runtime->WaitForAssets();
	const bool bSettled = StreetPiecesTests::Settle(*Runtime);
	TestTrue(TEXT("the town grows and settles"), bSettled);
	// Moving the holder after the components were made must not move its posts away from their baked world positions.
	Holder->SetActorTransform(FTransform(FRotator(-15, -55, 20), FVector(-60000, 70000, -1000), FVector(0.5, 2.0, 1.25)));

	// Every piece the bake placed, once, with its mesh, materials and road, where the bake put it, in the cell its origin
	// lies in, drawn there by an instanced mesh painted as its group is; none among the lots' pieces.
	struct FBakedPiece
	{
		const FDreamCityInstanceGroup* Group = nullptr;
		int32 Index = INDEX_NONE;
	};
	TMap<FDreamCityId, FBakedPiece> Baked;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			Baked.Add(Group.Instances[Index], { &Group, Index });
		}
	}
	int32 Pieces = 0;
	int32 Wrong = 0;
	int32 Drawn = 0;
	int32 Misdrawn = 0;
	int32 AmongLots = 0;
	TSet<FDreamCityId> Seen;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Runtime->GetCells())
	{
		for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
		{
			AmongLots += Group.Mesh == StreetPiecesTests::Cylinder ? 1 : 0;
		}
		for (const FDreamCityCellPieces& Group : Cell.Value.StreetPieces)
		{
			const UMaterialInterface* Paint = Group.Component ? Group.Component->GetMaterial(0) : nullptr;
			Misdrawn += Group.Component && Paint && Group.Materials.Num() > 0 && Paint->GetPathName().StartsWith(Group.Materials[0])
				&& Group.Component->GetInstanceCount() == Group.Instances.Num() ? 0 : 1;
			Drawn += Group.Component ? Group.Component->GetInstanceCount() : 0;
			for (int32 Index = 0; Index < Group.Instances.Num(); ++Index, ++Pieces)
			{
				const FBakedPiece* Piece = Baked.Find(Group.Instances[Index]);
				bool bAlready = false;
				Seen.Add(Group.Instances[Index], &bAlready);
				FTransform Instance;
				const bool bInstance = Group.Component && Group.Component->GetInstanceTransform(Index, Instance, true);
				const bool bRight = Piece && !bAlready && Piece->Group->Mesh == Group.Mesh && Piece->Group->Materials == Group.Materials
					&& Piece->Group->Lots[Piece->Index] == Group.Lots[Index] && DreamCityTests::SameBits(Piece->Group->Transforms[Piece->Index], Group.Baked[Index])
					&& UDreamCityData::CellOf(Group.Baked[Index].GetLocation(), CellSize) == Cell.Key && bInstance && Instance.Equals(Group.Baked[Index], 0.01);
				Wrong += bRight ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("every piece the profiles placed"), Pieces, Placed);
	TestEqual(TEXT("each once, as the bake placed it, with its mesh, materials and road, in the cell of its origin"), Wrong, 0);
	TestEqual(TEXT("each drawn"), Drawn, Placed);
	TestEqual(TEXT("by an instanced mesh painted as its group is"), Misdrawn, 0);
	TestEqual(TEXT("none among the lots' pieces"), AmongLots, 0);

	// Out of range, they go with their cells.
	TestTrue(TEXT("drawn by instanced meshes of the post"), StreetPiecesTests::ComponentsDrawing(*Holder, StreetPiecesTests::Cylinder) > 0);
	Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Runtime->Update();
	TestEqual(TEXT("no cells far from the town"), Runtime->GetCells().Num(), 0);
	TestEqual(TEXT("and no instanced mesh of the post left"), StreetPiecesTests::ComponentsDrawing(*Holder, StreetPiecesTests::Cylinder), 0);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
