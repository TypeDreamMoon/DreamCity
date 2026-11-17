// Copyright DreamMoon. All Rights Reserved.

// A city's preview drawn again after a change draws only what changed, and ends up drawing what drawing it afresh
// would: square by square, mesh by mesh, the same pieces where they stood. Its pieces come without collision and get
// it once settled; its ground collides from the start. Editing the city or undoing an edit leaves the drawing up.

#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ScopedTransaction.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPreviewRedrawTests
{
	/** The disk, but one file with a piece of its text changed. */
	class FNudged final : public IDreamCityTextFiles
	{
	public:
		FString File;
		FString From;
		FString To;

		virtual bool Read(const FString& Path, FString& OutText) const override
		{
			if (!FFileHelper::LoadFileToString(OutText, *Path))
			{
				return false;
			}
			if (!From.IsEmpty() && FPaths::IsSamePath(Path, File))
			{
				OutText.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
			}
			return true;
		}
	};

	void Bake(const FString& File, const IDreamCityTextFiles& Files, UDreamCityData& Data)
	{
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Meshes = &DreamCity::Project::AssetMeshes();
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		DreamCity::Project::Bake(City, Built, Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); });
	}

	/** Square by square, group by group, where each piece stands, sorted; and how many surfaces each square has. */
	TMap<FString, TArray<FString>> Drawing(const ADreamCityActor& Actor)
	{
		TMap<FString, TArray<FString>> Out;
		for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : Actor.GetPreviewCells())
		{
			const int32 Triangles = Cell.Value.Surfaces && Cell.Value.Surfaces->GetMesh() ? Cell.Value.Surfaces->GetMesh()->TriangleCount() : 0;
			Out.FindOrAdd(FString::Printf(TEXT("%d,%d surfaces"), Cell.Key.X, Cell.Key.Y)).Add(FString::FromInt(Triangles));
			for (const TPair<FString, FDreamCityPreviewPieces>& Pieces : Cell.Value.Pieces)
			{
				TArray<FString>& Placed = Out.FindOrAdd(FString::Printf(TEXT("%d,%d %s"), Cell.Key.X, Cell.Key.Y, *Pieces.Key));
				const UInstancedStaticMeshComponent* Component = Pieces.Value.Component;
				for (int32 Index = 0; Component && Index < Component->GetInstanceCount(); ++Index)
				{
					FTransform Transform;
					Component->GetInstanceTransform(Index, Transform);
					Placed.Add(FString::Printf(TEXT("%.3f %.3f %.3f / %.5f %.5f %.5f %.5f / %.4f %.4f %.4f"), Transform.GetLocation().X, Transform.GetLocation().Y, Transform.GetLocation().Z,
						Transform.GetRotation().X, Transform.GetRotation().Y, Transform.GetRotation().Z, Transform.GetRotation().W,
						Transform.GetScale3D().X, Transform.GetScale3D().Y, Transform.GetScale3D().Z));
				}
				Placed.Sort();
			}
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewRedrawTest, "DreamCity.Editor.Preview.DrawingAgainDrawsWhatChangedAndEndsAsDrawingAfresh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewRedrawTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPreviewRedrawTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	const FString File = DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island"));
	FNudged Disk;
	Disk.File = File;
	FNudged Moved = Disk;
	Moved.From = TEXT("(235.3m, 27.7m)");
	Moved.To = TEXT("(235.3m, 31.7m)");

	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	Bake(File, Disk, *Data);
	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
	Actor->City = Data;
	Actor->Rebuild();
	const int32 Pieces = Actor->GetLastDraw().Added;
	TestTrue(TEXT("the city is drawn"), Pieces > 0 && Actor->GetLastDraw().Squares > 1);
	TestFalse(TEXT("its pieces come without collision"), Actor->HasCollision());

	// Unchanged, nothing is drawn again.
	Bake(File, Disk, *Data);
	Actor->Redraw();
	TestEqual(TEXT("unchanged: no piece added"), Actor->GetLastDraw().Added, 0);
	TestEqual(TEXT("unchanged: no piece taken away"), Actor->GetLastDraw().Removed, 0);
	TestEqual(TEXT("unchanged: no surface drawn again"), Actor->GetLastDraw().Surfaces, 0);

	// A point of an arterial moved: some pieces change, most stay, and the drawing is what drawing it afresh is.
	Bake(File, Moved, *Data);
	Actor->Redraw();
	const FDreamCityPreviewDraw Drew = Actor->GetLastDraw();
	AddInfo(FString::Printf(TEXT("moved: %d pieces added, %d taken away, %d kept; %d of %d squares' surfaces drawn again"), Drew.Added, Drew.Removed, Drew.Kept, Drew.Surfaces, Drew.Squares));
	TestTrue(TEXT("moved: some pieces change"), Drew.Added > 0 || Drew.Removed > 0);
	TestTrue(TEXT("moved: most stay as drawn"), Drew.Kept > Pieces / 2);
	ADreamCityActor* Afresh = World->SpawnActor<ADreamCityActor>();
	Afresh->City = Data;
	Afresh->Rebuild();
	const TMap<FString, TArray<FString>> Incremental = Drawing(*Actor);
	const TMap<FString, TArray<FString>> Whole = Drawing(*Afresh);
	int32 Different = 0;
	for (const TPair<FString, TArray<FString>>& Each : Whole)
	{
		const TArray<FString>* Found = Incremental.Find(Each.Key);
		if (!Found || *Found != Each.Value)
		{
			if (++Different <= 5)
			{
				AddError(FString::Printf(TEXT("%s differs from a drawing made afresh (%d pieces, %d drawn again)"), *Each.Key, Each.Value.Num(), Found ? Found->Num() : -1));
			}
		}
	}
	for (const TPair<FString, TArray<FString>>& Each : Incremental)
	{
		if (!Whole.Contains(Each.Key) && !Each.Value.IsEmpty() && ++Different <= 5)
		{
			AddError(FString::Printf(TEXT("%s is drawn again but not afresh"), *Each.Key));
		}
	}
	TestEqual(TEXT("drawn again, the city is what drawing it afresh is"), Different, 0);

	// Collision, once settled -- but for decals, which nothing collides with.
	Actor->SettleCollision(MAX_int32);
	TestTrue(TEXT("settled, every piece has its collision"), Actor->HasCollision());
	bool bAllCollide = true;
	bool bDecalsDoNot = true;
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : Actor->GetPreviewCells())
	{
		for (const TPair<FString, FDreamCityPreviewPieces>& Each : Cell.Value.Pieces)
		{
			const bool bCollides = Each.Value.Component && Each.Value.Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
			if (Each.Key.EndsWith(TEXT("|decal")))
			{
				bDecalsDoNot &= !bCollides;
				continue;
			}
			bAllCollide &= !Each.Value.Component || bCollides;
		}
	}
	TestTrue(TEXT("and every instanced mesh says so"), bAllCollide);
	TestTrue(TEXT("but a decal's, which nothing collides with"), bDecalsDoNot);

	// The ground is there to drop actors on from the start: its surfaces collide as they are.
	bool bGroundCollides = true;
	int32 Grounds = 0;
	for (const TPair<FIntPoint, FDreamCityPreviewCell>& Cell : Afresh->GetPreviewCells())
	{
		if (const UDynamicMeshComponent* Surfaces = Cell.Value.Surfaces)
		{
			++Grounds;
			bGroundCollides &= Surfaces->bEnableComplexCollision && Surfaces->CollisionType == CTF_UseComplexAsSimple && Surfaces->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
		}
	}
	TestTrue(TEXT("the surfaces drawn collide, as the mesh they are"), Grounds > 0 && bGroundCollides);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPreviewKeptUpTest, "DreamCity.Editor.Preview.EditingTheCityOrUndoingItKeepsItsDrawingUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPreviewKeptUpTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPreviewRedrawTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity preview test")));
		World->DestroyWorld(false);
	};

	const FString File = DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island"));
	FNudged Disk;
	Disk.File = File;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	Bake(File, Disk, *Data);
	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>();
	Actor->City = Data;
	Actor->Rebuild();
	Actor->SettleCollision(MAX_int32);
	const TArray<UActorComponent*> Drawing = Actor->GetDrawingComponents();
	const int32 Colliding = Drawing.FilterByPredicate([](const UActorComponent* Component) { return Component->IsPhysicsStateCreated(); }).Num();
	if (!TestTrue(FString::Printf(TEXT("the city is drawn, %d of its %d meshes in the physics scene"), Colliding, Drawing.Num()), Drawing.Num() > 0 && Colliding > 0))
	{
		return false;
	}

	// Each mesh taken down leaves the physics scene.
	int32 TakenDown = 0;
	const FDelegateHandle Watch = UActorComponent::GlobalDestroyPhysicsDelegate.AddLambda([&Drawing, &TakenDown](UActorComponent* Component)
	{
		TakenDown += Drawing.Contains(Component) ? 1 : 0;
	});
	ON_SCOPE_EXIT { UActorComponent::GlobalDestroyPhysicsDelegate.Remove(Watch); };

	// A property edited in the details, as the details edit it: told before and after.
	{
		FProperty* Property = FindFProperty<FProperty>(ADreamCityActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityActor, bRemakeWhenLevelChanges));
		const FScopedTransaction Transaction(FText::FromString(TEXT("DreamCity preview edit")));
		Actor->Modify();
		Actor->PreEditChange(Property);
		Actor->bRemakeWhenLevelChanges = false;
		FPropertyChangedEvent Event(Property);
		Actor->PostEditChangeProperty(Event);
	}
	TestEqual(TEXT("an edit takes none of the drawing down"), TakenDown, 0);
	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestTrue(TEXT("undone, the property is back"), Actor->bRemakeWhenLevelChanges);
	TestEqual(TEXT("and undoing it takes none down either"), TakenDown, 0);

	// The drawing is still the actor's, drawn where it was.
	TInlineComponentArray<UActorComponent*> Owned(Actor);
	bool bKept = true;
	for (UActorComponent* Component : Drawing)
	{
		bKept &= Owned.Contains(Component) && Component->IsRegistered();
	}
	TestTrue(TEXT("every mesh is still one of the actor's, registered"), bKept);
	return true;
}

#endif
