// Copyright DreamMoon. All Rights Reserved.

// A city follows what it reads of its level: a compile remembers the paths it read -- a spline's folder and label, a
// folder of them, its ground -- and a change to an actor at one of them, or in a folder of them, marks the cities that
// read it. While it is dragged, only the cities drawn as previews follow it; a city baked into cells waits for the end.

#include "Components/SplineComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityProject.h"
#include "DreamCityReevaluation.h"
#include "DreamCitySplineActor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityLevelEditTests
{
	/** Draws Spline in World at Path, "Folder/Label", as a straight-segmented spline actor. */
	ADreamCitySplineActor* DrawSpline(UWorld& World, const FString& Path, const FDreamCityDctSpline& Spline)
	{
		ADreamCitySplineActor* Actor = World.SpawnActor<ADreamCitySplineActor>();
		FString Folder;
		FString Label = Path;
		Path.Split(TEXT("/"), &Folder, &Label, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(*Folder);
		Actor->Spline->ClearSplinePoints(false);
		for (const FVector& Point : Spline.Points)
		{
			Actor->Spline->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
		}
		for (int32 Index = 0; Index < Spline.Points.Num(); ++Index)
		{
			Actor->Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Actor->Spline->SetClosedLoop(Spline.bClosed, false);
		Actor->Spline->UpdateSpline();
		Actor->SourceId = Spline.Guid;
		return Actor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelPathsTest, "DreamCity.City.LevelEdits.ACompileRemembersWhatOfTheLevelItRead",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelPathsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	for (const TPair<FString, TArray<FDreamCityDctSpline>>& Entry : DreamCityTests::IslandSplines().Paths)
	{
		DreamCityLevelEditTests::DrawSpline(*World, Entry.Key, Entry.Value[0]);
	}

	// Every path read counts, found or not: a spline drawn there later is something the city reads.
	const FDreamCityLevelSplines Level(*World);
	TArray<FDreamCityDctSpline> Read;
	Level.Read(TEXT("/Island/A/"), Read);
	Level.Read(TEXT("Island"), Read);
	Level.Read(TEXT("Mainland/Coast"), Read);
	TArray<FString> Paths = Level.PathsRead().Array();
	Paths.Sort();
	TestTrue(TEXT("the paths read, as a .dct names them, found or not"), Paths == TArray<FString>{ TEXT("Island"), TEXT("Island/A"), TEXT("Mainland/Coast") });

	// The island compiled from the level remembers its splines, and its asset keeps them.
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	const FString File = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests/City/Island.dct"));
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!TestTrue(TEXT("the island compiles from the level"), DreamCity::Project::CompileAndBuild(File, World, nullptr, City, Built)))
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		return false;
	}
	TestTrue(TEXT("it read its coast and its two arterials"), City.LevelPaths == TArray<FString>{ TEXT("Island/A"), TEXT("Island/B"), TEXT("Island/Coast") });
	UDreamCityData* Data = NewObject<UDreamCityData>();
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
	TestTrue(TEXT("the asset keeps what it read"), Data->LevelPaths == City.LevelPaths);
	TestTrue(TEXT("a spline it read is one it reads"), Data->Reads(TEXT("Island/A")) && Data->Reads(TEXT("Island/Coast")));
	TestFalse(TEXT("a spline elsewhere is not"), Data->Reads(TEXT("Island/C")) || Data->Reads(TEXT("Island/AB")) || Data->Reads(TEXT("Island")));

	// An actor in no folder is named by its label alone.
	FDreamCityDctSpline Loose;
	Loose.Points = { FVector(0, 0, 0), FVector(1000, 0, 0) };
	Loose.Guid = FGuid::NewGuid();
	TestEqual(TEXT("an actor in no folder is its label"), FDreamCityLevelSplines::PathOf(*DreamCityLevelEditTests::DrawSpline(*World, TEXT("Loose"), Loose)), FString(TEXT("Loose")));

	// A folder read is everything in it, however deep, and nothing beside it.
	Data->LevelPaths = { TEXT("Town/Roads") };
	TestTrue(TEXT("in a folder read, at any depth"), Data->Reads(TEXT("Town/Roads/Main")) && Data->Reads(TEXT("Town/Roads/Old/Lane")));
	TestFalse(TEXT("but not a folder whose name only starts the same"), Data->Reads(TEXT("Town/RoadsWest/Main")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLevelReadersTest, "DreamCity.City.LevelEdits.AChangeMarksTheCitiesThatReadIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLevelReadersTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UDreamCityData* Town = NewObject<UDreamCityData>();
	Town->LevelPaths = { TEXT("Town/Coast"), TEXT("Town/Roads") };
	UDreamCityData* Elsewhere = NewObject<UDreamCityData>();
	Elsewhere->LevelPaths = { TEXT("Elsewhere/Roads") };

	ADreamCityActor* Previewed = World->SpawnActor<ADreamCityActor>();
	Previewed->City = Town;
	ADreamCityActor* Baked = World->SpawnActor<ADreamCityActor>();
	Baked->City = Town;
	Baked->bPreview = false;
	ADreamCityActor* Unfollowing = World->SpawnActor<ADreamCityActor>();
	Unfollowing->City = Town;
	Unfollowing->bRemakeWhenLevelChanges = false;
	ADreamCityActor* Other = World->SpawnActor<ADreamCityActor>();
	Other->City = Elsewhere;

	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Kept = SetHandler([&Made](ADreamCityActor& Remade) { Made.Add(&Remade); });
	ON_SCOPE_EXIT { SetHandler(MoveTemp(Kept)); };
	Flush();
	Made.Reset();

	TestEqual(TEXT("a road dragged in a folder the town reads marks the town drawn as a preview"), MarkReaders(*World, { TEXT("Town/Roads/Main") }, true), 1);
	MarkReaders(*World, { TEXT("Town/Roads/Main") }, true);
	TestEqual(TEXT("dragged again in the same frame, it is still one city to make"), NumDirty(), 1);
	TestEqual(TEXT("made once at the end of the frame"), Flush(), 1);
	TestTrue(TEXT("the previewed town"), Made.Num() == 1 && Made[0] == Previewed);

	Made.Reset();
	TestEqual(TEXT("the drag's end marks the baked town too"), MarkReaders(*World, { TEXT("Town/Roads/Main") }, false), 2);
	Flush();
	TestTrue(TEXT("both towns that follow their level, not the one that does not, nor the other city"),
		Made.Num() == 2 && Made.Contains(Previewed) && Made.Contains(Baked));

	TestEqual(TEXT("an actor nothing reads marks nothing"), MarkReaders(*World, { TEXT("Park/Bench") }, false), 0);
	TestEqual(TEXT("a road renamed out of what the town reads marks it, by where it was"),
		MarkReaders(*World, { TEXT("Park/Main"), TEXT("Town/Roads/Main") }, false), 2);
	TestEqual(TEXT("the coast, read by its own path"), MarkReaders(*World, { TEXT("Town/Coast") }, false), 2);
	Flush();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityIdentityToolsTest, "DreamCity.City.LevelEdits.ARoadDrawnAgainTakesTheOldOnesIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityIdentityToolsTest::RunTest(const FString& Parameters)
{
	if (!GIsEditor || !GEngine)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UDreamCitySourceRegistry* Registry = World->GetSubsystem<UDreamCitySourceRegistry>();
	FDreamCityDctSpline Line;
	Line.Points = { FVector(0, 0, 0), FVector(10000, 0, 0) };
	Line.Guid = FGuid::NewGuid();
	ADreamCitySplineActor* Old = DreamCityLevelEditTests::DrawSpline(*World, TEXT("Town/Old"), Line);
	Line.Guid = FGuid::NewGuid();
	ADreamCitySplineActor* Again = DreamCityLevelEditTests::DrawSpline(*World, TEXT("Town/Again"), Line);
	Registry->Reindex();
	const FGuid OldId = Old->SourceId;
	const FGuid AgainId = Again->SourceId;

	// The road drawn again takes the old one's identity; the old one is a new road.
	GEngine->BeginTransaction(TEXT("DreamCityTests"), FText::FromString(TEXT("Take an identity")), nullptr);
	Again->TakeIdentityFrom(*Old);
	GEngine->EndTransaction();
	TestEqual(TEXT("the road drawn again stands for the old one"), Again->SourceId, OldId);
	TestTrue(TEXT("the old one is a new road"), Old->SourceId.IsValid() && Old->SourceId != OldId && Old->SourceId != AgainId);
	TestTrue(TEXT("each held by its own"), Registry->Find(OldId) == TArray<ADreamCitySplineActor*>{ Again } && Registry->Find(Old->SourceId) == TArray<ADreamCitySplineActor*>{ Old });

	// One undo puts both back, and the registry with them.
	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestTrue(TEXT("the undo gives each its own back"), Old->SourceId == OldId && Again->SourceId == AgainId);
	TestTrue(TEXT("and holds them so"), Registry->Find(OldId) == TArray<ADreamCitySplineActor*>{ Old } && Registry->Find(AgainId) == TArray<ADreamCitySplineActor*>{ Again });

	// A road given a new identity by hand gives up the one it had.
	Again->IssueNewIdentity();
	TestTrue(TEXT("a new identity, and the one it had free"), Again->SourceId.IsValid() && Again->SourceId != AgainId && Registry->Find(AgainId).IsEmpty());

	// A copy that comes with the original's identity, made some other way than the editor copies -- which never
	// takes it along -- is given one of its own once its properties are in, and that is said.
	TArray<FGuid> Said;
	const FDelegateHandle Listening = UDreamCitySourceRegistry::OnIssued.AddLambda([&Said](ADreamCitySplineActor&, const FGuid& Before) { Said.Add(Before); });
	ON_SCOPE_EXIT { UDreamCitySourceRegistry::OnIssued.Remove(Listening); };
	ADreamCitySplineActor* Copy = DreamCityLevelEditTests::DrawSpline(*World, TEXT("Town/Copy"), Line);
	Copy->SourceId = OldId;
	Copy->PostEditImport();
	TestTrue(TEXT("the copy is a new road, the original keeps its own"), Copy->SourceId.IsValid() && Copy->SourceId != OldId && Old->SourceId == OldId);
	TestTrue(TEXT("each held by its own"), Registry->Find(OldId) == TArray<ADreamCitySplineActor*>{ Old } && Registry->Find(Copy->SourceId) == TArray<ADreamCitySplineActor*>{ Copy });
	TestTrue(TEXT("and it is said, with the identity the copy came with"), Said == TArray<FGuid>{ OldId });

	// A road duplicated or pasted in the editor comes without one and was given its own when it registered: it keeps
	// that, and that it is a new road is said.
	Said.Reset();
	ADreamCitySplineActor* Pasted = DreamCityLevelEditTests::DrawSpline(*World, TEXT("Town/Pasted"), Line);
	Pasted->SourceId = FGuid::NewGuid();
	Registry->Reindex();
	const FGuid Given = Pasted->SourceId;
	Pasted->PostEditImport();
	TestTrue(TEXT("a road pasted keeps the identity it was given"), Pasted->SourceId == Given && Registry->Find(Given) == TArray<ADreamCitySplineActor*>{ Pasted });
	TestTrue(TEXT("and that it is a new road is said"), Said.Num() == 1 && !Said[0].IsValid());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
