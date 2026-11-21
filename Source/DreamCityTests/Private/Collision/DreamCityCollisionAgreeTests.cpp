// Copyright DreamMoon. All Rights Reserved.

// A lot's merged collision meets what its pieces' own bodies met (Runtime.md, A lot's collision): the test town's still pieces
// drawn once with a body each and once merged into their lots' bodies, and the same rays cast through both -- down onto the
// town, every 2 m, and across it at a walker's, a car's and a roof's height -- hit as far off, and the same piece, where the
// pieces are boxes as the town's are; and someone walking across it is stopped where he was. What is walked on, the tops the
// rays down meet, is so the same for the navigation too.

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DreamCityData.h"
#include "DreamCityLotCollision.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCollisionAgreeTests
{
	struct FDrawnGroup
	{
		const FDreamCityInstanceGroup* Group = nullptr;
		UStaticMesh* Mesh = nullptr;
		UInstancedStaticMeshComponent* Component = nullptr;
	};

	/** Each of Rays cast in World: whether it hit, how far, and the piece it hit by PieceOf a hit. */
	struct FCast
	{
		bool bHit = false;
		double Distance = 0.0;
		FDreamCityId Piece;
		FVector At = FVector::ZeroVector;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionAgreeTest, "DreamCity.Collision.Agree.ALotsBodiesMeetWhatItsPiecesOwnBodiesMet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionAgreeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionAgreeTests;
	DreamCityTests::FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	// The town's lots' still pieces, each group's mesh loaded: a slot with no mesh, or one no test has, the engine's cube.
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, DreamCity::BoxMesh);
	TArray<FDrawnGroup> Groups;
	FBox Bounds(ForceInit);
	TArray<const FDreamCityInstanceGroup*> Still;
	for (const TArray<FDreamCityInstanceGroup>* Of : { &Town.Data->Instances, &Town.Data->StreetPieces })
	{
		for (const FDreamCityInstanceGroup& Group : *Of)
		{
			Still.Add(&Group);
		}
	}
	for (const FDreamCityInstanceGroup* Each : Still)
	{
		const FDreamCityInstanceGroup& Group = *Each;
		if (DreamCity::Collision::ModeOf(Group, false) != EDreamCityCollision::Merged || Group.Transforms.IsEmpty())
		{
			continue;
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		Mesh = Mesh ? Mesh : Cube;
		if (!Mesh)
		{
			continue;
		}
		Groups.Add({ &Group, Mesh, nullptr });
		for (const FTransform& Where : Group.Transforms)
		{
			Bounds += Where.GetLocation();
		}
	}
	if (!TestTrue(TEXT("the town has still pieces to merge"), !Groups.IsEmpty() && Bounds.IsValid))
	{
		return false;
	}
	Bounds = Bounds.ExpandBy(FVector(500.0, 500.0, 0.0));

	// Down onto the town every 2 m, and across it every 2 m along X and along Y at half a metre, a metre and a half, five and
	// twenty metres up.
	TArray<TPair<FVector, FVector>> Rays;
	const double Step = 200.0;
	for (double X = Bounds.Min.X; X <= Bounds.Max.X; X += Step)
	{
		for (double Y = Bounds.Min.Y; Y <= Bounds.Max.Y; Y += Step)
		{
			Rays.Emplace(FVector(X, Y, Bounds.Max.Z + 10000.0), FVector(X, Y, Bounds.Min.Z - 1000.0));
		}
	}
	for (const double Z : { 50.0, 150.0, 500.0, 2000.0 })
	{
		for (double Y = Bounds.Min.Y; Y <= Bounds.Max.Y; Y += Step)
		{
			Rays.Emplace(FVector(Bounds.Min.X, Y, Z), FVector(Bounds.Max.X, Y, Z));
		}
		for (double X = Bounds.Min.X; X <= Bounds.Max.X; X += Step)
		{
			Rays.Emplace(FVector(X, Bounds.Min.Y, Z), FVector(X, Bounds.Max.Y, Z));
		}
	}

	// And someone walking across it every 4 m along X and along Y, a standing man's capsule just off the ground.
	const int32 FirstWalk = Rays.Num();
	const FCollisionShape Walker = FCollisionShape::MakeCapsule(34.0f, 88.0f);
	for (double Y = Bounds.Min.Y; Y <= Bounds.Max.Y; Y += 2.0 * Step)
	{
		Rays.Emplace(FVector(Bounds.Min.X, Y, 92.0), FVector(Bounds.Max.X, Y, 92.0));
	}
	for (double X = Bounds.Min.X; X <= Bounds.Max.X; X += 2.0 * Step)
	{
		Rays.Emplace(FVector(X, Bounds.Min.Y, 92.0), FVector(X, Bounds.Max.Y, 92.0));
	}

	const auto CastAll = [&Rays, FirstWalk, &Walker](const UWorld& World, TFunctionRef<FDreamCityId(const FHitResult&)> PieceOf)
	{
		TArray<FCast> Out;
		Out.Reserve(Rays.Num());
		for (int32 Index = 0; Index < Rays.Num(); ++Index)
		{
			const TPair<FVector, FVector>& Ray = Rays[Index];
			FHitResult Hit;
			FCast& Cast = Out.AddDefaulted_GetRef();
			Cast.bHit = Index < FirstWalk ? World.LineTraceSingleByChannel(Hit, Ray.Key, Ray.Value, ECC_WorldStatic)
				: World.SweepSingleByChannel(Hit, Ray.Key, Ray.Value, FQuat::Identity, ECC_WorldStatic, Walker);
			Cast.Distance = Hit.Distance;
			Cast.At = Hit.ImpactPoint;
			Cast.Piece = Cast.bHit ? PieceOf(Hit) : FDreamCityId();
		}
		return Out;
	};

	// A body each, as every piece had.
	TArray<FCast> Own;
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		TMap<const UPrimitiveComponent*, const FDreamCityInstanceGroup*> GroupOf;
		for (FDrawnGroup& Drawn : Groups)
		{
			UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
			Component->SetupAttachment(Root);
			Component->SetStaticMesh(Drawn.Mesh);
			Component->AddInstances(Drawn.Group->Transforms, false, true);
			Component->RegisterComponent();
			GroupOf.Add(Component, Drawn.Group);
		}
		World.Tick(0.02f);
		Own = CastAll(World.Get(), [&GroupOf](const FHitResult& Hit)
		{
			const FDreamCityInstanceGroup* const* Group = GroupOf.Find(Hit.GetComponent());
			return Group && (*Group)->Instances.IsValidIndex(Hit.Item) ? (*Group)->Instances[Hit.Item] : FDreamCityId();
		});
	}

	// Merged into the lots' bodies.
	TArray<FCast> Merged;
	int32 Bodies = 0;
	int32 Pieces = 0;
	{
		DreamCity::Collision::FMeshShapesCache Shapes;
		TArray<FDreamCityMergeGroup> Merging;
		for (const FDrawnGroup& Drawn : Groups)
		{
			Merging.Add({ &Shapes.Of(*Drawn.Mesh, Drawn.Group->Materials), Drawn.Group->Transforms, Drawn.Group->Instances, Drawn.Group->Lots });
			Pieces += Drawn.Group->Transforms.Num();
		}
		const TArray<FDreamCityLotBody> Made = DreamCity::Collision::MergeLots(Merging, FTransform::Identity);
		Bodies = Made.Num();
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		TArray<TObjectPtr<UDreamCityLotCollisionComponent>> Collision;
		DreamCity::Collision::SetLotCollision(*Holder, Root, Collision, Made, TEXT("/Temp/DreamCityAgree"), /*bWorldSpace=*/true);
		World.Tick(0.02f);
		Merged = CastAll(World.Get(), [](const FHitResult& Hit) { return DreamCity::Collision::PieceOf(Hit); });
	}
	AddInfo(FString::Printf(TEXT("%d pieces in %d bodies; %d rays, %d of them walked"), Pieces, Bodies, Rays.Num(), Rays.Num() - FirstWalk));
	TestTrue(TEXT("fewer bodies than pieces"), Bodies < Pieces);

	int32 Hits = 0;
	int32 Missed = 0;
	int32 Farther = 0;
	int32 Otherwise = 0;
	int32 Stopped = 0;
	for (int32 Index = 0; Index < Rays.Num(); ++Index)
	{
		const FCast& A = Own[Index];
		const FCast& B = Merged[Index];
		Hits += A.bHit ? 1 : 0;
		Stopped += Index >= FirstWalk && A.bHit ? 1 : 0;
		if (A.bHit != B.bHit)
		{
			if (Missed++ < 5)
			{
				AddInfo(FString::Printf(TEXT("ray %d hits %s with a body each, %s merged, at %s"), Index, A.bHit ? TEXT("") : TEXT("nothing"), B.bHit ? TEXT("") : TEXT("nothing"),
					*(A.bHit ? A.At : B.At).ToString()));
			}
			continue;
		}
		if (!A.bHit)
		{
			continue;
		}
		// A walker stops where he did, a centimetre about it; a ray hits as far off, half of one.
		if (FMath::Abs(A.Distance - B.Distance) > (Index >= FirstWalk ? 1.0 : 0.5))
		{
			if (Farther++ < 5)
			{
				AddInfo(FString::Printf(TEXT("ray %d hits %.2f cm off with a body each, %.2f merged, at %s"), Index, A.Distance, B.Distance, *A.At.ToString()));
			}
			continue;
		}
		Otherwise += A.Piece != B.Piece ? 1 : 0;
	}
	TestTrue(TEXT("the rays hit the town"), Hits > Rays.Num() / 10);
	TestTrue(FString::Printf(TEXT("and walkers are stopped by it (%d)"), Stopped), Stopped > 0);
	TestEqual(TEXT("every ray that hit a piece's own body hits a lot's, and none other"), Missed, 0);
	TestEqual(TEXT("each as far off, half a centimetre"), Farther, 0);
	// A ray on the seam between two panels may be told of either.
	TestTrue(FString::Printf(TEXT("the same piece, but for seams (%d of %d otherwise)"), Otherwise, Hits), Otherwise * 100 <= Hits);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
