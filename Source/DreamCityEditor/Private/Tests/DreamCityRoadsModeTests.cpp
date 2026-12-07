// Copyright DreamMoon. All Rights Reserved.

// What the Dream City Roads mode does to a city (Roads/DreamCityRoadsEditing.h): a junction dragged is written into the
// city's .dct as its edit, one step that an undo takes back and a redo makes again -- but never over what was written into the
// file elsewhere since, nor where the file is not what the city was made from; a point dragged bends the road through where
// it was let go of; and where two roads the text draws meet, both their lines move. And how it is seen and clicked: its lines
// as wide on the screen whatever the view, its handles over them and taken before the road through them, a click that finds
// no handle picking nothing the city made, a press let go more than 3 pixels away a drag, nearer a click that says it
// wrote nothing, and what a click finds drawn again whenever the handles change.

#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityDctPatch.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityReevaluation.h"
#include "DummyViewport.h"
#include "Engine/EngineTypes.h"
#include "HitProxies.h"
#include "PrimitiveDrawInterface.h"
#include "Roads/DreamCityRoadsMode.h"
#include "UnrealClient.h"
#include "ViewportClient.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Roads/DreamCityRoadsEditing.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoadsModeTests
{
	const TCHAR* const Town = TEXT(
		"city Dragged(Seed = 4)\r\n"
		"{\r\n"
		"    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));\r\n"
		"    network {\r\n"
		"        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);\r\n"
		"        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);\r\n"
		"        class Avenue { Width = 12m; Sidewalk = 4m; }\r\n"
		"        class Lane   { Width = 6m; Sidewalk = 2m; }\r\n"
		"    }\r\n"
		"    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }\r\n"
		"}\r\n");

	/** A city's text built, and what a bake of it holds of its roads. */
	UDreamCityData* Baked(FAutomationTestBase& Test, const FString& Text, FDreamCityLayout& OutLayout)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		if (Compiled.HasErrors())
		{
			for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
			{
				Test.AddInfo(Diagnostic.ToString());
			}
			Test.AddError(TEXT("the town compiles"));
			return nullptr;
		}
		OutLayout = DreamCity::BuildCity(Compiled.City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		Data->Network = OutLayout.Network;
		Data->FilledStreets = OutLayout.Filled;
		return Data;
	}

	bool IsLaid(const FDreamCityNetwork& Network, const FDreamCitySubEdge& Edge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
		return !Parent.Source.IsValid() && Parent.Kind == EDreamCityRoadKind::Road;
	}

	/** A crossing of two of the grid's streets. */
	int32 Crossing(const FDreamCityNetwork& Network)
	{
		for (int32 Index = 0; Index < Network.Nodes.Num(); ++Index)
		{
			const FDreamCityNode& Node = Network.Nodes[Index];
			if (Node.Parents.Num() == 2 && Node.Links.Num() == 4
				&& !Node.Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return !IsLaid(Network, Network.SubEdges[Link.SubEdge]); }))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	double ToRoad(const FDreamCityNetwork& Network, const FDreamCityId& Road, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			for (int32 Index = 0; Edge.Parent == Road && Index + 1 < Edge.Points.Num(); ++Index)
			{
				const FVector2D A(Edge.Points[Index]);
				const FVector2D AB = FVector2D(Edge.Points[Index + 1]) - A;
				const double T = AB.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
				Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
			}
		}
		return Best;
	}

	FString ReadFile(const FString& File)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *File);
		return Text;
	}

	/** What a line was drawn as. */
	struct FDrawnLine
	{
		uint8 Group = 0;
		float Thickness = 0.0f;
		float DepthBias = 0.0f;
		bool bScreenSpace = false;
	};

	/** A drawing that keeps the lines drawn on it and draws nothing. */
	class FRecordingDraw final : public FPrimitiveDrawInterface
	{
	public:
		bool bHitTesting = false;
		TArray<FDrawnLine> Lines;

		FRecordingDraw()
			: FPrimitiveDrawInterface(nullptr)
		{
		}

		virtual bool IsHitTesting() override { return bHitTesting; }
		virtual void SetHitProxy(HHitProxy* HitProxy) override {}
		virtual void RegisterDynamicResource(FDynamicPrimitiveResource* DynamicResource) override {}
		virtual void AddReserveLines(uint8 DepthPriorityGroup, int32 NumLines, bool bDepthBiased, bool bThickLines) override {}
		virtual void DrawSprite(const FVector& Position, float SizeX, float SizeY, const FTexture* Sprite, const FLinearColor& Color, uint8 DepthPriorityGroup, float U, float UL,
			float V, float VL, uint8 BlendMode, float OpacityMaskRefVal) override {}
		virtual void DrawLine(const FVector& Start, const FVector& End, const FLinearColor& Color, uint8 DepthPriorityGroup, float Thickness, float DepthBias, bool bScreenSpace) override
		{
			Lines.Add({ DepthPriorityGroup, Thickness, DepthBias, bScreenSpace });
		}
		virtual void DrawTranslucentLine(const FVector& Start, const FVector& End, const FLinearColor& Color, uint8 DepthPriorityGroup, float Thickness, float DepthBias,
			bool bScreenSpace) override {}
		virtual void DrawPoint(const FVector& Position, const FLinearColor& Color, float PointSize, uint8 DepthPriorityGroup) override {}
		virtual int32 DrawMesh(const FMeshBatch& Mesh) override { return 0; }
	};

	/** A viewport's client, seen from above in an orthographic view or not. */
	class FPickingClient final : public FViewportClient
	{
	public:
		bool bOrtho = false;

		virtual bool IsOrtho() const override
		{
			return bOrtho;
		}
	};

	/** A viewport whose hit proxies are painted in by hand, pixel by pixel, as the viewport would draw them: what a click is
	 *  found in, as the engine finds it (FViewport::GetHitProxy). */
	class FPaintedViewport final : public FDummyViewport
	{
	public:
		explicit FPaintedViewport(const TSharedRef<FPickingClient>& Client)
		{
			SetViewportClient(Client);
			SizeX = 64;
			SizeY = 64;
			CachedHitProxyData.Init(FHitProxyId().GetColor(), SizeX * SizeY);
			bHitProxiesCached = true;
		}

		/** Proxy drawn over the pixels from Min to Max, both included. */
		void Paint(const HHitProxy& Proxy, const FIntPoint& Min, const FIntPoint& Max)
		{
			for (int32 Y = FMath::Max(Min.Y, 0); Y <= FMath::Min(Max.Y, static_cast<int32>(SizeY) - 1); ++Y)
			{
				for (int32 X = FMath::Max(Min.X, 0); X <= FMath::Min(Max.X, static_cast<int32>(SizeX) - 1); ++X)
				{
					CachedHitProxyData[Y * SizeX + X] = Proxy.Id.GetColor();
				}
			}
		}
	};

	/** A viewport that counts how often its map of what lies under each pixel is invalidated: what an editor's viewport hands
	 *  its client, to draw the map again after its next frame (FSceneViewport::DeferInvalidateHitProxy). */
	class FCountingViewport final : public FDummyViewport
	{
	public:
		int32 Invalidated = 0;

		explicit FCountingViewport(const TSharedRef<FPickingClient>& Client)
		{
			SetViewportClient(Client);
		}

		virtual void DeferInvalidateHitProxy() override
		{
			++Invalidated;
		}
	};

	/** What a click at the middle of the viewport takes, and of which kind. */
	FDreamCityRoadsMode::EHandle Clicked(FPaintedViewport& Viewport)
	{
		const FDreamCityRoadsMode::FHandle* Handle = FDreamCityRoadsMode::HandleOf(Viewport.GetHitProxy(32, 32));
		return Handle ? Handle->Kind : FDreamCityRoadsMode::EHandle::None;
	}
}

namespace DreamCityRoadsModeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsWriteTest, "DreamCity.Editor.RoadEdits.AJunctionDraggedIsWrittenAsItsEditAndUndoneAsOneStep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsWriteTest::RunTest(const FString& Parameters)
{
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/RoadsMode") / FGuid::NewGuid().ToString(EGuidFormats::Digits)) + TEXT("/");
	const FString File = Directory + TEXT("Dragged.dct");
	IFileManager::Get().MakeDirectory(*Directory, true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity roads mode test")));
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		DreamCityEditorTests::DeleteFixtureDirectory(Directory);
	};
	TestTrue(TEXT("the town written"), FFileHelper::SaveStringToFile(FString(Town), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	FDreamCityLayout Layout;
	const TStrongObjectPtr<UDreamCityData> Data(Baked(*this, Town, Layout));
	if (!Data)
	{
		return false;
	}
	DreamCityEditor::Roads::FIndex Index;
	DreamCityEditor::Roads::Read(Town, *Data, Index);
	const int32 Node = Crossing(Data->Network);
	if (!TestTrue(TEXT("a crossing of the grid's streets"), Node != INDEX_NONE))
	{
		return false;
	}
	TestTrue(TEXT("one a hand can move"), DreamCityEditor::Roads::IsMovable(Data->Network, Node));
	const FVector2D Was(Data->Network.Nodes[Node].Position);
	const FDreamCityJunctionEdit Edit = DreamCityEditor::Roads::MovedJunction(Index, Node, Was + FVector2D(400.0, -300.0));
	TestTrue(TEXT("its edit: where it stood, and how far it moved"), Edit.Node == Data->Network.Nodes[Node].Id && Edit.Near.Equals(Was) && Edit.By.Equals(FVector2D(400.0, -300.0)));
	const FDreamCityDctEdit Written = DreamCity::Dct::SetEdit(Town, Edit, DreamCityEditor::Roads::NoteOf(Index, Edit));
	if (!TestTrue(TEXT("written into the text"), Written.Succeeded()))
	{
		return false;
	}

	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->Source = File;
	FString Why;
	TestTrue(*FString::Printf(TEXT("written into the file (%s)"), *Why), DreamCityEditor::Roads::Write(*City, Town, Written.Text, FText::FromString(TEXT("Move a Junction")), Why));
	TestEqual(TEXT("the file holds the edit"), ReadFile(File), Written.Text);
	TestFalse(TEXT("nothing written over a text read before it"), DreamCityEditor::Roads::Write(*City, Town, Written.Text + TEXT("\r\n"), FText::FromString(TEXT("Again")), Why));

	// One step: undone, the file as it was; redone, as written.
	GEditor->UndoTransaction();
	TestEqual(TEXT("undone, the file as it was"), ReadFile(File), FString(Town));
	GEditor->RedoTransaction();
	TestEqual(TEXT("redone, as written"), ReadFile(File), Written.Text);

	// Written elsewhere since: undoing does not write over it.
	const FString Elsewhere = Written.Text + TEXT("// a hand's\r\n");
	FFileHelper::SaveStringToFile(Elsewhere, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	AddExpectedMessage(TEXT("was changed outside the editor"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	GEditor->UndoTransaction();
	TestEqual(TEXT("what was written elsewhere stays"), ReadFile(File), Elsewhere);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsStaleTest, "DreamCity.Editor.RoadEdits.AFileChangedSinceTheCityWasMadeIsNotWrittenOver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsStaleTest::RunTest(const FString& Parameters)
{
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("writing a step needs the editor"));
		return true;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/RoadsMode") / FGuid::NewGuid().ToString(EGuidFormats::Digits)) + TEXT("/");
	const FString File = Directory + TEXT("Made.dct");
	IFileManager::Get().MakeDirectory(*Directory, true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	// The city is not made again here: what is to be is let go of.
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([](ADreamCityActor&) {});
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity roads mode test")));
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		DreamCityEditorTests::DeleteFixtureDirectory(Directory);
	};
	TestTrue(TEXT("the town written"), FFileHelper::SaveStringToFile(FString(Town), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	// A city made from the town as the file holds it.
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->Source = File;
	City->City = NewObject<UDreamCityData>(City);
	City->City->Sources.Add(File, DreamCity::Project::Fingerprint(Town));
	FString Why;
	TestFalse(TEXT("the file is what the city was made from"), DreamCityEditor::Roads::IsStale(*City, &Why));

	// Written outside since, and read as it is now: what the mode worked out on the city as made is not written over it.
	const FString Changed = FString(Town) + TEXT("// a hand's\r\n");
	const FString Mine = Changed + TEXT("// the mode's\r\n");
	FFileHelper::SaveStringToFile(Changed, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	TestTrue(TEXT("changed since the city was made, and said of which file"), DreamCityEditor::Roads::IsStale(*City, &Why) && Why.Contains(TEXT("Made.dct")));
	bool bStale = false;
	TestFalse(TEXT("not written"), DreamCityEditor::Roads::Write(*City, Changed, Mine, FText::FromString(TEXT("Move a Junction")), Why, &bStale));
	TestTrue(TEXT("the city to be made again first"), bStale);
	TestEqual(TEXT("what the hand wrote stays"), ReadFile(File), Changed);

	// Made again from it, it is written.
	City->City->Sources.Add(File, DreamCity::Project::Fingerprint(Changed));
	TestTrue(*FString::Printf(TEXT("written once the city is made from it (%s)"), *Why), DreamCityEditor::Roads::Write(*City, Changed, Mine, FText::FromString(TEXT("Move a Junction")), Why, &bStale));
	TestFalse(TEXT("nothing to make again"), bStale);
	TestEqual(TEXT("the file holds it"), ReadFile(File), Mine);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsLineWidthTest, "DreamCity.Editor.RoadEdits.TheModesLinesAreAsWideOnTheScreenWhateverTheView",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsLineWidthTest::RunTest(const FString& Parameters)
{
	// A road a hundred metres long, drawn three pixels wide: seen, then drawn again for picking.
	FRecordingDraw Draw;
	DreamCityEditor::Roads::DrawLine(&Draw, FVector::ZeroVector, FVector(10000.0, 0.0, 0.0), FLinearColor::White, 3.0f);
	Draw.bHitTesting = true;
	DreamCityEditor::Roads::DrawLine(&Draw, FVector::ZeroVector, FVector(10000.0, 0.0, 0.0), FLinearColor::White, 3.0f);
	if (!TestEqual(TEXT("two lines drawn"), Draw.Lines.Num(), 2))
	{
		return false;
	}
	const FDrawnLine& Seen = Draw.Lines[0];
	TestTrue(TEXT("seen: wide in pixels, not in centimetres"), Seen.bScreenSpace);
	TestEqual(TEXT("seen: as wide as asked"), Seen.Thickness, 3.0f);
	TestEqual(TEXT("over what it is drawn on"), Seen.Group, static_cast<uint8>(SDPG_Foreground));
	TestEqual(TEXT("not pushed into it"), Seen.DepthBias, 0.0f);
	const FDrawnLine& Picking = Draw.Lines[1];
	TestTrue(TEXT("picked: wide in pixels too"), Picking.bScreenSpace);
	TestTrue(*FString::Printf(TEXT("picked: found near the cursor (%.1f px)"), Picking.Thickness), Picking.Thickness >= DreamCityEditor::Roads::PickWidth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsSelectionTest, "DreamCity.Editor.RoadEdits.AClickInTheModePicksNothingTheCityMade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsSelectionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	ADreamCityCellActor* Cell = World->SpawnActor<ADreamCityCellActor>();
	ADreamCityLotActor* Lot = World->SpawnActor<ADreamCityLotActor>();
	if (!TestTrue(TEXT("a city, a cell of it and a lot"), City && Cell && Lot))
	{
		return false;
	}
	const TSharedRef<FDreamCityRoadsMode> Mode = MakeShared<FDreamCityRoadsMode>();
	TestFalse(TEXT("not a cell's buildings and streets"), Mode->IsSelectionAllowed(Cell, true));
	TestFalse(TEXT("not a lot's"), Mode->IsSelectionAllowed(Lot, true));
	TestTrue(TEXT("a cell picked before let go of"), Mode->IsSelectionAllowed(Cell, false));
	TestTrue(TEXT("the city itself"), Mode->IsSelectionAllowed(City, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsPickJunctionTest, "DreamCity.Editor.RoadEdits.AClickOnAJunctionTakesTheJunctionNotTheRoadThroughIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsPickJunctionTest::RunTest(const FString& Parameters)
{
	using EHandle = FDreamCityRoadsMode::EHandle;
	FDreamCityRoadsMode::FHandle Road;
	Road.Kind = EHandle::Road;
	FDreamCityRoadsMode::FHandle Junction;
	Junction.Kind = EHandle::Junction;
	Junction.Node = 0;
	const TRefCountPtr<HHitProxy> RoadProxy(FDreamCityRoadsMode::NewHitProxy(Road));
	const TRefCountPtr<HHitProxy> JunctionProxy(FDreamCityRoadsMode::NewHitProxy(Junction));
	for (const bool bOrtho : { false, true })
	{
		const TSharedRef<FPickingClient> Client = MakeShared<FPickingClient>();
		Client->bOrtho = bOrtho;
		const FString View = bOrtho ? TEXT("seen from the top") : TEXT("in perspective");
		{
			// The junction, 12 pixels across, under a road's line drawn for picking, 10 across, through the pixel clicked.
			FPaintedViewport Viewport(Client);
			Viewport.Paint(*JunctionProxy, FIntPoint(26, 26), FIntPoint(37, 37));
			Viewport.Paint(*RoadProxy, FIntPoint(0, 27), FIntPoint(63, 36));
			TestTrue(*(View + TEXT(": the junction, under the road's line through it")), Clicked(Viewport) == EHandle::Junction);
		}
		{
			// A click on the road, a few pixels short of the junction.
			FPaintedViewport Viewport(Client);
			Viewport.Paint(*RoadProxy, FIntPoint(0, 27), FIntPoint(63, 36));
			Viewport.Paint(*JunctionProxy, FIntPoint(35, 26), FIntPoint(46, 37));
			TestTrue(*(View + TEXT(": the junction, a few pixels off")), Clicked(Viewport) == EHandle::Junction);
		}
		{
			FPaintedViewport Viewport(Client);
			Viewport.Paint(*RoadProxy, FIntPoint(0, 27), FIntPoint(63, 36));
			TestTrue(*(View + TEXT(": the road, where no junction is near")), Clicked(Viewport) == EHandle::Road);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsHandleOverTest, "DreamCity.Editor.RoadEdits.AHandleIsDrawnOverTheRoadsWhereItStandsOnTheScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsHandleOverTest::RunTest(const FString& Parameters)
{
	using DreamCityEditor::Roads::TowardViewer;
	const FVector At(3000.0, 2000.0, 150.0);
	const FVector Eye(-1000.0, 500.0, 20000.0);
	const FVector Looking = FVector(0.3, 0.2, -1.0).GetSafeNormal();
	const FVector Drawn = TowardViewer(At, true, Eye, Looking, 100.0);
	TestTrue(TEXT("in perspective: as much nearer the eye"), FMath::IsNearlyEqual(FVector::Distance(Eye, At) - FVector::Distance(Eye, Drawn), 100.0, 0.01));
	TestTrue(TEXT("in perspective: where it stood on the screen"), FVector::CrossProduct((At - Eye).GetSafeNormal(), (Drawn - Eye).GetSafeNormal()).Size() < 1e-6);
	TestTrue(TEXT("seen from the top: back against the way the view looks"), TowardViewer(At, false, Eye, Looking, 100.0).Equals(At - Looking * 100.0, 0.01));
	TestTrue(TEXT("never past halfway to the eye"), TowardViewer(At, true, At + FVector(0.0, 0.0, 50.0), Looking, 100.0).Equals(At + FVector(0.0, 0.0, 25.0), 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsBendAddTest, "DreamCity.Editor.RoadEdits.ARoadPickedCanBeBentBetweenEveryTwoOfItsJunctions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsBendAddTest::RunTest(const FString& Parameters)
{
	using DreamCityEditor::Roads::BendAddPoints;
	FDreamCitySubEdge Straight;
	Straight.Points = { FVector(0.0, 0.0, 0.0), FVector(6000.0, 0.0, 0.0) };
	TArray<FVector> Points = BendAddPoints(Straight);
	TestTrue(TEXT("a straight one: halfway along it"), Points.Num() == 1 && Points[0].Equals(FVector(3000.0, 0.0, 0.0), 0.01));

	// Drawn point by point 2 m apart, as a road on a slope or round a curve is: no stretch of it long enough for a + of its own.
	FDreamCitySubEdge Close;
	for (int32 Index = 0; Index <= 30; ++Index)
	{
		Close.Points.Add(FVector(Index * 200.0, 0.0, Index * 10.0));
	}
	Points = BendAddPoints(Close);
	TestTrue(TEXT("one drawn close together: one, halfway along it"), Points.Num() == 1 && Points[0].Equals(FVector(3000.0, 0.0, 150.0), 0.01));

	FDreamCitySubEdge Long;
	Long.Points = { FVector(0.0, 0.0, 0.0), FVector(1000.0, 0.0, 0.0), FVector(1200.0, 0.0, 0.0), FVector(1200.0, 2000.0, 0.0) };
	TestEqual(TEXT("one with long stretches: one on each of those"), BendAddPoints(Long).Num(), 2);

	FDreamCitySubEdge Short;
	Short.Points = { FVector(0.0, 0.0, 0.0), FVector(100.0, 0.0, 0.0), FVector(150.0, 0.0, 0.0) };
	TestEqual(TEXT("one shorter than 2 m: none"), BendAddPoints(Short).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsNoFillsTest, "DreamCity.Editor.RoadEdits.ACityThatKeptNoRecordOfItsFillsRoadsIsToBeMadeAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsNoFillsTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Layout;
	const TStrongObjectPtr<UDreamCityData> Data(Baked(*this, Town, Layout));
	if (!Data)
	{
		return false;
	}
	DreamCityEditor::Roads::FIndex Index;
	DreamCityEditor::Roads::Read(Town, *Data, Index);
	TestFalse(TEXT("made now: the roads its fills laid, kept"), DreamCityEditor::Roads::HoldsNoFills(Index));

	// As a DreamCity made it that kept none: its roads as they were laid, no record of them.
	Data->FilledStreets.Reset();
	DreamCityEditor::Roads::Read(Town, *Data, Index);
	TestTrue(TEXT("made by one that kept none: to be made again"), DreamCityEditor::Roads::HoldsNoFills(Index));

	// A city whose fills lay nothing has nothing to keep.
	const FString Unfilled = FString(Town).Replace(TEXT("    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }\r\n"), TEXT(""));
	FDreamCityLayout Bare;
	const TStrongObjectPtr<UDreamCityData> Plain(Baked(*this, Unfilled, Bare));
	if (!Plain)
	{
		return false;
	}
	DreamCityEditor::Roads::Read(Unfilled, *Plain, Index);
	TestFalse(TEXT("nothing laid: nothing to make again for"), DreamCityEditor::Roads::HoldsNoFills(Index));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsUnlitTest, "DreamCity.Editor.RoadEdits.AFillsRoadsAreSeenOverTheStreetLitOrUnlit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsUnlitTest::RunTest(const FString& Parameters)
{
	// A street is pale in the light and dark unlit, its asphalt's own colour: the lines are the other way round.
	const float Lit = FDreamCityRoadsMode::FillRoadColour(true).GetLuminance();
	const float Unlit = FDreamCityRoadsMode::FillRoadColour(false).GetLuminance();
	TestTrue(*FString::Printf(TEXT("lit: dark (%.3f)"), Lit), Lit < 0.1f);
	TestTrue(*FString::Printf(TEXT("unlit: pale (%.3f)"), Unlit), Unlit > 0.4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsLaneClassTest, "DreamCity.Editor.RoadEdits.ALaneDrawnIsLocalUnlessAnotherClassIsChosen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsLaneClassTest::RunTest(const FString& Parameters)
{
	using DreamCityEditor::Roads::LaneClassOf;
	const auto Of = [](const TArray<TPair<const TCHAR*, double>>& Classes)
	{
		FDreamCityDefinition Definition;
		for (const TPair<const TCHAR*, double>& Each : Classes)
		{
			FDreamCityRoadClass& Class = Definition.Classes.AddDefaulted_GetRef();
			Class.Name = Each.Key;
			Class.Width = Each.Value;
		}
		return Definition;
	};
	// The island's classes, the widest first, and an alley narrower than its Local.
	const FDreamCityDefinition Island = Of({ { TEXT("Arterial"), 1800.0 }, { TEXT("Collector"), 1400.0 }, { TEXT("Local"), 1000.0 }, { TEXT("Alley"), 600.0 } });
	TestEqual(TEXT("none chosen: Local"), LaneClassOf(Island, NAME_None), FName(TEXT("Local")));
	TestEqual(TEXT("one chosen: that"), LaneClassOf(Island, TEXT("Collector")), FName(TEXT("Collector")));
	TestEqual(TEXT("one chosen the city has not: Local"), LaneClassOf(Island, TEXT("Gone")), FName(TEXT("Local")));
	const FDreamCityDefinition OldTown = Of({ { TEXT("Ring"), 2000.0 }, { TEXT("Arterial"), 1800.0 }, { TEXT("Lane"), 500.0 }, { TEXT("Path"), 500.0 } });
	TestEqual(TEXT("no Local: the narrowest, the first of those"), LaneClassOf(OldTown, NAME_None), FName(TEXT("Lane")));
	TestEqual(TEXT("no classes: none"), LaneClassOf(FDreamCityDefinition(), NAME_None), FName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsBendTest, "DreamCity.Editor.RoadEdits.APointDraggedBendsTheRoadThroughWhereItWasLetGo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsBendTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Layout;
	const TStrongObjectPtr<UDreamCityData> Data(Baked(*this, Town, Layout));
	if (!Data)
	{
		return false;
	}
	DreamCityEditor::Roads::FIndex Index;
	DreamCityEditor::Roads::Read(Town, *Data, Index);
	// The longest stretch of a street of the grid, and a point 3 m to one side of its middle.
	const FDreamCitySubEdge* Longest = nullptr;
	double Most = 0;
	for (const FDreamCitySubEdge& Edge : Data->Network.SubEdges)
	{
		const double Span = FVector2D::Distance(FVector2D(Edge.Points[0]), FVector2D(Edge.Points.Last()));
		if (IsLaid(Data->Network, Edge) && Index.Laid.Contains(Edge.Parent) && Span > Most)
		{
			Most = Span;
			Longest = &Edge;
		}
	}
	if (!TestNotNull(TEXT("a street of the grid"), Longest))
	{
		return false;
	}
	const FVector2D Middle = (FVector2D(Longest->Points[0]) + FVector2D(Longest->Points.Last())) * 0.5;
	const FVector2D Way = (FVector2D(Longest->Points.Last()) - FVector2D(Longest->Points[0])).GetSafeNormal();
	const FVector2D To = Middle + FVector2D(-Way.Y, Way.X) * 300.0;
	FDreamCityRoadEdit Edit;
	FString Why;
	if (!TestTrue(*FString::Printf(TEXT("a bend there (%s)"), *Why), DreamCityEditor::Roads::BentRoad(Index, Longest->Parent, INDEX_NONE, To, Edit, Why)))
	{
		return false;
	}
	TestEqual(TEXT("one bend"), Edit.Bends.Num(), 1);
	const FDreamCityDctEdit Written = DreamCity::Dct::SetEdit(Town, Edit, DreamCityEditor::Roads::NoteOf(Index, Edit));
	FDreamCityLayout Bent;
	const TStrongObjectPtr<UDreamCityData> After(Baked(*this, Written.Text, Bent));
	if (!After)
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("the road runs through where it was let go of (%.2f cm off)"), ToRoad(Bent.Network, Longest->Parent, To)), ToRoad(Bent.Network, Longest->Parent, To) < 2.0);

	// Dragged again: the bend moves, and no other is added.
	DreamCityEditor::Roads::FIndex Again;
	DreamCityEditor::Roads::Read(Written.Text, *After, Again);
	const FVector2D Further = Middle + FVector2D(-Way.Y, Way.X) * 500.0;
	FDreamCityRoadEdit Moved;
	TestTrue(TEXT("the bend dragged again"), DreamCityEditor::Roads::BentRoad(Again, Longest->Parent, 0, Further, Moved, Why) && Moved.Bends.Num() == 1
		&& FMath::IsNearlyEqual(Moved.Bends[0].Left, 500.0, 1.0));
	bool bEmpty = false;
	TestTrue(TEXT("taken out, the edit is to go"), DreamCityEditor::Roads::UnbentRoad(Again, Longest->Parent, 0, Moved, bEmpty) && bEmpty);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsLinesTest, "DreamCity.Editor.RoadEdits.WhereTwoRoadsOfTheTextMeetBothTheirLinesMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsLinesTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Layout;
	const TStrongObjectPtr<UDreamCityData> Data(Baked(*this, Town, Layout));
	if (!Data)
	{
		return false;
	}
	DreamCityEditor::Roads::FIndex Index;
	DreamCityEditor::Roads::Read(Town, *Data, Index);
	TestEqual(TEXT("the two roads the text draws"), Index.Lines.Num(), 2);
	const FDreamCityId Main = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Main"))));
	const FDreamCityId Cross = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Cross"))));
	const int32 Node = Data->Network.Nodes.IndexOfByPredicate([&Main, &Cross](const FDreamCityNode& Each) { return Each.Parents.Contains(Main) && Each.Parents.Contains(Cross); });
	if (!TestTrue(TEXT("where the two meet"), Node != INDEX_NONE))
	{
		return false;
	}
	TestFalse(TEXT("no edit's to move: no road a fill laid meets there"), DreamCityEditor::Roads::IsMovable(Data->Network, Node));
	const FVector2D To(20500.0, 14800.0);
	const FDreamCityDctEdit Moved = DreamCityEditor::Roads::MovedLineJunction(Index, Node, To);
	if (!TestTrue(*FString::Printf(TEXT("both lines moved (%s)"), *Moved.Error), Moved.Succeeded()))
	{
		return false;
	}
	TestTrue(TEXT("a point added to each, where they now meet"), Moved.Text.Contains(TEXT("Main  = line((-10m, 150m), (205m, 148m), (410m, 150m)"))
		&& Moved.Text.Contains(TEXT("Cross = line((200m, -10m), (205m, 148m), (200m, 310m)")));
	FDreamCityLayout After;
	const TStrongObjectPtr<UDreamCityData> Built(Baked(*this, Moved.Text, After));
	const int32 Now = After.Network.Nodes.IndexOfByPredicate([&Main, &Cross](const FDreamCityNode& Each) { return Each.Parents.Contains(Main) && Each.Parents.Contains(Cross); });
	TestTrue(TEXT("and they meet there"), Now != INDEX_NONE && FVector2D(After.Network.Nodes[Now].Position).Equals(To, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsLetGoTest, "DreamCity.Editor.RoadEdits.APressLetGoMoreThanThreePixelsAwayIsADragAndOneNearerSaysItWroteNothing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsLetGoTest::RunTest(const FString& Parameters)
{
	// Let go where it was let go, whatever moves the editor captured on the way: 6 pixels is a drag, either way and
	// either axis; 3 or fewer is a click, which says so and that nothing was written.
	using DreamCityEditor::Roads::IsDrag;
	const FIntPoint Pressed(400, 300);
	TestTrue(TEXT("6 pixels right, a drag"), IsDrag(Pressed, Pressed + FIntPoint(6, 0)));
	TestTrue(TEXT("6 pixels up, a drag"), IsDrag(Pressed, Pressed + FIntPoint(0, -6)));
	TestTrue(TEXT("4 pixels left, a drag"), IsDrag(Pressed, Pressed + FIntPoint(-4, 1)));
	TestFalse(TEXT("3 pixels, a click"), IsDrag(Pressed, Pressed + FIntPoint(3, -3)));
	TestFalse(TEXT("where it was pressed, a click"), IsDrag(Pressed, Pressed));
	const FString Said = DreamCityEditor::Roads::ClickNote(Pressed, Pressed + FIntPoint(2, 1));
	TestTrue(*FString::Printf(TEXT("a click says it wrote nothing (%s)"), *Said), Said.Contains(TEXT("2 pixels")) && Said.Contains(TEXT("nothing is written")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadsHitProxiesTest, "DreamCity.Editor.RoadEdits.WhatAClickFindsIsDrawnAgainWheneverTheHandlesChangeNotOnlyWhenTheViewMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadsHitProxiesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityEditor::Roads;
	FDreamCityLayout Layout;
	const TStrongObjectPtr<UDreamCityData> Data(Baked(*this, Town, Layout));
	if (!Data)
	{
		return false;
	}
	FIndex Index;
	Read(Town, *Data, Index);
	TArray<FDreamCityId> Laid;
	Index.Laid.GetKeys(Laid);
	const int32 Node = Crossing(Data->Network);
	if (!TestTrue(TEXT("roads a fill laid, and a crossing of them"), !Laid.IsEmpty() && Node != INDEX_NONE))
	{
		return false;
	}
	const TSharedRef<FPickingClient> Client = MakeShared<FPickingClient>();
	FCountingViewport Viewport(Client);
	FHitProxies Proxies;
	const auto Seen = [&Proxies, &Index](FCountingViewport& Each, const FDreamCityId& Picked = FDreamCityId(), const bool bHeld = false)
	{
		Proxies.See(Each, HandlesFrom(Index, Picked, bHeld));
		return Each.Invalidated;
	};

	// Seen first: its map was drawn before, without the handles. Then not drawn again tick after tick for nothing.
	TestEqual(TEXT("seen first: drawn again"), Seen(Viewport), 1);
	TestEqual(TEXT("nothing changed: not drawn again"), Seen(Viewport), 1);

	// A road picked: its points and + are handles now; picked again, nothing changes; another, they move.
	TestEqual(TEXT("a road picked"), Seen(Viewport, Laid[0]), 2);
	TestEqual(TEXT("the same road still picked"), Seen(Viewport, Laid[0]), 2);
	TestEqual(TEXT("another road picked"), Seen(Viewport, Laid.Last()), 3);
	TestEqual(TEXT("none picked"), Seen(Viewport), 4);

	// A handle held, drawn where it is dragged to; let go of.
	TestEqual(TEXT("a handle held"), Seen(Viewport, FDreamCityId(), true), 5);
	TestEqual(TEXT("let go of"), Seen(Viewport), 6);

	// The junction's edit written, and the text read again: the junction where it was moved to.
	const FDreamCityJunctionEdit Edit = MovedJunction(Index, Node, FVector2D(Data->Network.Nodes[Node].Position) + FVector2D(400.0, -300.0));
	const FDreamCityDctEdit Written = DreamCity::Dct::SetEdit(Town, Edit, NoteOf(Index, Edit));
	if (!TestTrue(TEXT("the edit written into the text"), Written.Succeeded()))
	{
		return false;
	}
	Read(Written.Text, *Data, Index);
	TestEqual(TEXT("the text written, read again"), Seen(Viewport), 7);
	Read(Written.Text, *Data, Index);
	TestEqual(TEXT("read again as it is"), Seen(Viewport), 7);

	// The city made again from it; the edit taken out, as an undo or Take Out does, and the city made again from that.
	++Data->Revision;
	Read(Written.Text, *Data, Index);
	TestEqual(TEXT("the city made again"), Seen(Viewport), 8);
	Read(Town, *Data, Index);
	TestEqual(TEXT("the edit taken out"), Seen(Viewport), 9);
	++Data->Revision;
	Read(Town, *Data, Index);
	TestEqual(TEXT("and the city made again without it"), Seen(Viewport), 10);

	// Another viewport is seen on its own: first, it is drawn again; the first one is not, nothing having changed for it.
	FCountingViewport Other(Client);
	TestEqual(TEXT("another viewport, seen first"), Seen(Other), 1);
	TestEqual(TEXT("the first, nothing changed for it"), Seen(Viewport), 10);

	// No city to read: drawn again once, not every tick that there is none.
	Index = FIndex();
	Index.Error = TEXT("the level has no city");
	TestEqual(TEXT("no city"), Seen(Viewport), 11);
	TestEqual(TEXT("still none"), Seen(Viewport), 11);

	// The mode left and entered again: every viewport seen first again.
	Proxies.Forget();
	TestEqual(TEXT("the mode entered again"), Seen(Viewport), 12);
	return true;
}
}

#endif
