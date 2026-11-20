// Copyright DreamMoon. All Rights Reserved.

#include "Roads/DreamCityRoadsMode.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDctPatch.h"
#include "DreamCityCellActor.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLog.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "EditorModeManager.h"
#include "EditorViewportClient.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Roads/DreamCityRoadsToolkit.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Toolkits/ToolkitManager.h"
#include "UnrealClient.h"

#define LOCTEXT_NAMESPACE "DreamCityRoadsMode"

const FEditorModeID FDreamCityRoadsMode::Id(TEXT("EM_DreamCityRoads"));

namespace DreamCityRoadsModePrivate
{
	using namespace DreamCityEditor::Roads;

	/** How far from the view roads and handles are drawn, cm; and how far over the street. */
	constexpr double Reach = 50000.0;
	constexpr double Lift = 150.0;

	/** How much nearer the viewer than the roads' lines a handle is drawn, cm: over them, drawn for picking too. */
	constexpr double HandleRise = 100.0;

	/** Muted, as the traffic's lines are: the roads a fill laid -- dark, to stand out on a pale street in the light, pale where
	 *  the view is unlit and the street dark -- those a hand moved, those the text draws, what is picked, and an edit that meets
	 *  nothing. Lines are as wide on the screen whatever the view, in pixels (DreamCityEditor::Roads::DrawLine). */
	const FLinearColor LaidColour(FColor(52, 56, 64));
	const FLinearColor UnlitLaidColour(FColor(176, 182, 190));
	const FLinearColor HeldColour(FColor(214, 150, 72));
	const FLinearColor LineColour(FColor(110, 150, 196));
	const FLinearColor PickedColour(FColor(240, 232, 210));
	const FLinearColor HandleColour(FColor(196, 156, 92));
	const FLinearColor AddColour(FColor(132, 168, 120));
	const FLinearColor UnmetColour(FColor(204, 84, 72));

	/** A road's handle ranks under every point's, in a perspective view and an orthographic one alike: of what lies within the
	 *  viewport's reach of the cursor, a click takes the handle that ranks highest (FViewport::GetHitProxy). A road still
	 *  ranks over the level's actors. */
	EHitProxyPriority PriorityOf(const FDreamCityRoadsMode::EHandle Kind)
	{
		return Kind == FDreamCityRoadsMode::EHandle::Road ? HPP_Foreground : HPP_UI;
	}

	struct HDreamCityRoadsProxy : public HHitProxy
	{
		DECLARE_HIT_PROXY();

		explicit HDreamCityRoadsProxy(const FDreamCityRoadsMode::FHandle& InHandle)
			: HHitProxy(PriorityOf(InHandle.Kind))
			, Handle(InHandle)
		{
		}

		virtual EMouseCursor::Type GetMouseCursor() override
		{
			return Handle.Kind == FDreamCityRoadsMode::EHandle::Road ? EMouseCursor::Hand : EMouseCursor::Crosshairs;
		}

		FDreamCityRoadsMode::FHandle Handle;
	};

	IMPLEMENT_HIT_PROXY(HDreamCityRoadsProxy, HHitProxy);

	FDreamCityRoadsMode::FHandle Handle(const FDreamCityRoadsMode::EHandle Kind, const FVector& At, const FDreamCityId& Road = FDreamCityId(), const int32 Node = INDEX_NONE,
		const int32 Point = INDEX_NONE)
	{
		FDreamCityRoadsMode::FHandle Out;
		Out.Kind = Kind;
		Out.At = At;
		Out.Road = Road;
		Out.Node = Node;
		Out.Point = Point;
		return Out;
	}

	bool Near(const FVector& Point, const FVector2D& Eye)
	{
		return FVector2D::DistSquared(FVector2D(Point), Eye) < Reach * Reach;
	}

	/** How high the road is near a point in plan: its nearest point in the network, else the city's own height. */
	double HeightOn(const FDreamCityNetwork& Network, const FDreamCityId& Road, const FVector2D& Point, const double Otherwise)
	{
		double Best = TNumericLimits<double>::Max();
		double Height = Otherwise;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			if (Edge.Parent != Road)
			{
				continue;
			}
			for (const FVector& Each : Edge.Points)
			{
				const double Distance = FVector2D::DistSquared(FVector2D(Each), Point);
				if (Distance < Best)
				{
					Best = Distance;
					Height = Each.Z;
				}
			}
		}
		return Height;
	}

	void DrawCross(FPrimitiveDrawInterface* PDI, const FVector& At, const FLinearColor& Colour)
	{
		constexpr double Size = 250.0;
		DreamCityEditor::Roads::DrawLine(PDI, At + FVector(-Size, -Size, 0.0), At + FVector(Size, Size, 0.0), Colour, 3.0f);
		DreamCityEditor::Roads::DrawLine(PDI, At + FVector(-Size, Size, 0.0), At + FVector(Size, -Size, 0.0), Colour, 3.0f);
	}
}

void FDreamCityRoadsMode::Enter()
{
	FEdMode::Enter();
	if (!Toolkit.IsValid())
	{
		Toolkit = MakeShared<FDreamCityRoadsToolkit>(*this);
		Toolkit->Init(Owner->GetToolkitHost());
	}
}

void FDreamCityRoadsMode::Exit()
{
	CancelLane();
	bDragging = false;
	HitProxies.Forget();
	if (Toolkit.IsValid())
	{
		FToolkitManager::Get().CloseToolkit(Toolkit.ToSharedRef());
		Toolkit.Reset();
	}
	FEdMode::Exit();
}

ADreamCityActor* FDreamCityRoadsMode::Target() const
{
	if (ADreamCityActor* Actor = Chosen.Get(); Actor && Actor->GetWorld() == GetWorld())
	{
		return Actor;
	}
	if (GEditor)
	{
		for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
		{
			if (ADreamCityActor* Selected = Cast<ADreamCityActor>(*It))
			{
				return Selected;
			}
		}
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ADreamCityActor> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void FDreamCityRoadsMode::SetTarget(ADreamCityActor* Actor)
{
	Chosen = Actor;
	Picked = FDreamCityId();
	PickedPoint = FHandle();
	CachedFor.Reset();
}

const DreamCityEditor::Roads::FIndex& FDreamCityRoadsMode::Index() const
{
	const ADreamCityActor* City = Target();
	const bool bStale = !City || CachedFor.Get() != City || !Cached.Data.IsValid() || Cached.Data.Get() != City->City.Get()
		|| Cached.Revision != City->City->Revision;
	if (bStale)
	{
		Cached = DreamCityEditor::Roads::FIndex();
		CachedFor = City;
		if (City)
		{
			DreamCityEditor::Roads::Read(*City, Cached);
		}
		else
		{
			Cached.Error = TEXT("the level has no city");
		}
	}
	return Cached;
}

bool FDreamCityRoadsMode::Aim(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y, const double Height, FVector2D& OutPlan) const
{
	if (!ViewportClient || !Viewport)
	{
		return false;
	}
	FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Viewport, ViewportClient->GetScene(), ViewportClient->EngineShowFlags)
		.SetRealtimeUpdate(ViewportClient->IsRealtime()));
	const FSceneView* View = ViewportClient->CalcSceneView(&Family);
	const FViewportCursorLocation Ray(View, ViewportClient, X, Y);
	const FVector Direction = Ray.GetDirection();
	const FVector Origin = ViewportClient->IsOrtho() ? Ray.GetOrigin() - Direction * HALF_WORLD_MAX : Ray.GetOrigin();
	if (FMath::Abs(Direction.Z) < UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const double Along = (Height - Origin.Z) / Direction.Z;
	if (Along < 0)
	{
		return false;
	}
	OutPlan = FVector2D(Origin + Direction * Along);
	return true;
}

bool FDreamCityRoadsMode::AimAtGround(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y, FVector& OutPoint) const
{
	const ADreamCityActor* City = Target();
	if (!ViewportClient || !Viewport || !City)
	{
		return false;
	}
	FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Viewport, ViewportClient->GetScene(), ViewportClient->EngineShowFlags)
		.SetRealtimeUpdate(ViewportClient->IsRealtime()));
	const FSceneView* View = ViewportClient->CalcSceneView(&Family);
	const FViewportCursorLocation Ray(View, ViewportClient, X, Y);
	const FVector Direction = Ray.GetDirection();
	const FVector Origin = ViewportClient->IsOrtho() ? Ray.GetOrigin() - Direction * HALF_WORLD_MAX : Ray.GetOrigin();
	FHitResult Hit;
	if (UWorld* World = GetWorld(); World && World->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * HALF_WORLD_MAX, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DreamCityRoads), false)))
	{
		OutPoint = Hit.ImpactPoint;
		return true;
	}
	FVector2D Plan;
	if (!Aim(ViewportClient, Viewport, X, Y, City->GetActorLocation().Z, Plan))
	{
		return false;
	}
	OutPoint = FVector(Plan, City->GetActorLocation().Z);
	return true;
}

bool FDreamCityRoadsMode::InputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, const FKey Key, const EInputEvent Event)
{
	using namespace DreamCityRoadsModePrivate;
	if (Event == IE_Pressed && Key == EKeys::Delete)
	{
		DeletePicked();
		return true;
	}
	if (Event == IE_Pressed && Key == EKeys::Enter && bDrawingLane)
	{
		FinishLane();
		return true;
	}
	if (Event == IE_Pressed && Key == EKeys::BackSpace && bDrawingLane && !Lane.IsEmpty())
	{
		Lane.Pop();
		return true;
	}
	if (Event == IE_Pressed && Key == EKeys::Escape)
	{
		bDragging = false;
		CancelLane();
		PickedPoint = FHandle();
		Picked = FDreamCityId();
		return true;
	}
	if (Key != EKeys::LeftMouseButton || !Viewport)
	{
		return false;
	}
	if (Event == IE_Pressed && !Viewport->KeyState(EKeys::LeftAlt) && !Viewport->KeyState(EKeys::RightAlt))
	{
		const int32 X = Viewport->GetMouseX();
		const int32 Y = Viewport->GetMouseY();
		if (const FHandle* Found = HandleOf(Viewport->GetHitProxy(X, Y)))
		{
			const FHandle& Clicked = *Found;
			if (Clicked.Kind == EHandle::Road)
			{
				Picked = Clicked.Road;
				PickedPoint = FHandle();
				return true;
			}
			Held = Clicked;
			PickedPoint = Clicked;
			bDragging = true;
			bMoved = false;
			PressedAt = FIntPoint(X, Y);
			DragTo = FVector2D(Clicked.At);
			return true;
		}
		if (bDrawingLane)
		{
			FVector Point;
			if (AimAtGround(ViewportClient, Viewport, X, Y, Point))
			{
				Lane.Add(Point);
			}
			return true;
		}
		return false;
	}
	if (Event == IE_Released && bDragging)
	{
		bDragging = false;
		// Measured again where it was let go, and aimed there: a short or quick drag may have brought no captured move.
		const FIntPoint At(Viewport->GetMouseX(), Viewport->GetMouseY());
		if (DreamCityEditor::Roads::IsDrag(PressedAt, At))
		{
			FVector2D Plan;
			if (Aim(ViewportClient, Viewport, At.X, At.Y, Held.At.Z, Plan))
			{
				DragTo = Plan;
			}
			bMoved = true;
		}
		if (bMoved)
		{
			Commit();
		}
		else
		{
			Status = DreamCityEditor::Roads::ClickNote(PressedAt, At);
		}
		return true;
	}
	return false;
}

void FDreamCityRoadsMode::Tick(FEditorViewportClient* ViewportClient, const float DeltaTime)
{
	FEdMode::Tick(ViewportClient, DeltaTime);
	// Made by a DreamCity that kept no record of what its fills laid: made again, once, before any of those can be bent.
	const DreamCityEditor::Roads::FIndex& Now = Index();
	ADreamCityActor* City = Target();
	if (City && Now.IsValid() && Now.Data != AskedToMake && DreamCityEditor::Roads::HoldsNoFills(Now))
	{
		AskedToMake = Now.Data;
		MakeAgain(*City, FString::Printf(TEXT("%s was made by a DreamCity that kept no record of the roads its fills laid: it is made again, so they can be bent or taken out"),
			*City->GetActorLabel()));
	}
	// Its handles drawn from something else than when this viewport was last seen -- a road picked, a handle held or let go, the
	// city's text written, the city made again or another chosen -- its map of what lies under the cursor is drawn again.
	if (ViewportClient && ViewportClient->Viewport)
	{
		HitProxies.See(*ViewportClient->Viewport, DreamCityEditor::Roads::HandlesFrom(Index(), Picked, bDragging));
	}
}

FLinearColor FDreamCityRoadsMode::FillRoadColour(const bool bLit)
{
	return bLit ? DreamCityRoadsModePrivate::LaidColour : DreamCityRoadsModePrivate::UnlitLaidColour;
}

HHitProxy* FDreamCityRoadsMode::NewHitProxy(const FHandle& Handle)
{
	return new DreamCityRoadsModePrivate::HDreamCityRoadsProxy(Handle);
}

const FDreamCityRoadsMode::FHandle* FDreamCityRoadsMode::HandleOf(const HHitProxy* Hit)
{
	using DreamCityRoadsModePrivate::HDreamCityRoadsProxy;
	return Hit && Hit->IsA(HDreamCityRoadsProxy::StaticGetType()) ? &static_cast<const HDreamCityRoadsProxy*>(Hit)->Handle : nullptr;
}

bool FDreamCityRoadsMode::IsSelectionAllowed(AActor* InActor, const bool bInSelection) const
{
	return !bInSelection || !(Cast<ADreamCityCellActor>(InActor) || Cast<ADreamCityLotActor>(InActor));
}

bool FDreamCityRoadsMode::MouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y)
{
	if (bDrawingLane)
	{
		bCursor = AimAtGround(ViewportClient, Viewport, X, Y, Cursor);
		ViewportClient->Invalidate(false, false);
	}
	return false;
}

bool FDreamCityRoadsMode::CapturedMouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y)
{
	if (!bDragging)
	{
		return false;
	}
	FVector2D Plan;
	if (Aim(ViewportClient, Viewport, X, Y, Held.At.Z, Plan))
	{
		DragTo = Plan;
	}
	bMoved |= DreamCityEditor::Roads::IsDrag(PressedAt, FIntPoint(X, Y));
	ViewportClient->Invalidate(false, false);
	return true;
}

bool FDreamCityRoadsMode::LostFocus(FEditorViewportClient* ViewportClient, FViewport* Viewport)
{
	// The release will not come here: the drag is given up.
	bDragging = false;
	return FEdMode::LostFocus(ViewportClient, Viewport);
}

bool FDreamCityRoadsMode::WriteText(const FString& NewText, const FText& What)
{
	ADreamCityActor* City = Target();
	const DreamCityEditor::Roads::FIndex& Now = Index();
	if (!City || !Now.IsValid())
	{
		Status = Now.Error.IsEmpty() ? TEXT("no city to write") : Now.Error;
		return false;
	}
	FString Why;
	bool bStale = false;
	if (!DreamCityEditor::Roads::Write(*City, Now.Text, NewText, What, Why, &bStale))
	{
		if (bStale)
		{
			MakeAgain(*City, Why);
			return false;
		}
		Status = Why;
		CachedFor.Reset();
		return false;
	}
	Status = What.ToString();
	// The text as written, the city as last made until it is made again.
	CachedFor.Reset();
	return true;
}

bool FDreamCityRoadsMode::WriteEdit(const FDreamCityDctEdit& Edit, const FText& What)
{
	if (!Edit.Succeeded())
	{
		// Worked out on a text the file does not hold any more, an edit may fail for that: what the file is said first.
		FString Why;
		if (ADreamCityActor* City = Target(); City && DreamCityEditor::Roads::IsStale(*City, &Why))
		{
			MakeAgain(*City, Why);
			return false;
		}
		Status = Edit.Error;
		return false;
	}
	return WriteText(Edit.Text, What);
}

void FDreamCityRoadsMode::MakeAgain(ADreamCityActor& City, const FString& Why)
{
	Status = Why;
	UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Why);
	DreamCity::Reevaluation::MarkDirty(City);
	CachedFor.Reset();
}

void FDreamCityRoadsMode::Commit()
{
	using namespace DreamCityEditor::Roads;
	const FIndex& Now = Index();
	if (!Now.IsValid())
	{
		Status = Now.Error;
		return;
	}
	FString Why;
	switch (Held.Kind)
	{
	case EHandle::Junction:
		if (IsMovable(Now.Data->Network, Held.Node))
		{
			const FDreamCityJunctionEdit Edit = MovedJunction(Now, Held.Node, DragTo);
			WriteEdit(DreamCity::Dct::SetEdit(Now.Text, Edit, NoteOf(Now, Edit)), LOCTEXT("MoveJunction", "Move a Junction"));
		}
		else
		{
			WriteEdit(MovedLineJunction(Now, Held.Node, DragTo), LOCTEXT("MoveLines", "Move Where Two Roads Meet"));
		}
		break;
	case EHandle::Bend:
	case EHandle::BendAdd:
	{
		FDreamCityRoadEdit Edit;
		if (!BentRoad(Now, Held.Road, Held.Kind == EHandle::Bend ? Held.Point : INDEX_NONE, DragTo, Edit, Why))
		{
			Status = Why;
			break;
		}
		WriteEdit(DreamCity::Dct::SetEdit(Now.Text, Edit, NoteOf(Now, Edit)), LOCTEXT("Bend", "Bend a Road"));
		break;
	}
	case EHandle::LinePoint:
		if (const FString* Name = Now.Lines.Find(Held.Road))
		{
			WriteEdit(DreamCity::Dct::SetLinePoint(Now.Text, *Name, Held.Point, DragTo), LOCTEXT("MovePoint", "Move a Road's Point"));
		}
		break;
	case EHandle::LineAdd:
		if (const FString* Name = Now.Lines.Find(Held.Road))
		{
			WriteEdit(DreamCity::Dct::InsertLinePoint(Now.Text, *Name, Held.Point, DragTo), LOCTEXT("AddPoint", "Add a Point to a Road"));
		}
		break;
	default:
		break;
	}
	PickedPoint = FHandle();
}

void FDreamCityRoadsMode::DeletePicked()
{
	using namespace DreamCityEditor::Roads;
	const FIndex& Now = Index();
	if (!Now.IsValid())
	{
		Status = Now.Error;
		return;
	}
	switch (PickedPoint.Kind)
	{
	case EHandle::Bend:
	{
		FDreamCityRoadEdit Edit;
		bool bEmpty = false;
		if (UnbentRoad(Now, PickedPoint.Road, PickedPoint.Point, Edit, bEmpty))
		{
			WriteEdit(bEmpty ? DreamCity::Dct::RemoveEdit(Now.Text, PickedPoint.Road) : DreamCity::Dct::SetEdit(Now.Text, Edit, NoteOf(Now, Edit)), LOCTEXT("Unbend", "Take a Bend Out"));
		}
		break;
	}
	case EHandle::LinePoint:
		if (const FString* Name = Now.Lines.Find(PickedPoint.Road))
		{
			WriteEdit(DreamCity::Dct::RemoveLinePoint(Now.Text, *Name, PickedPoint.Point), LOCTEXT("RemovePoint", "Take a Road's Point Out"));
		}
		break;
	case EHandle::Junction:
		if (Now.Data->Network.Nodes.IsValidIndex(PickedPoint.Node))
		{
			const FDreamCityId Node = Now.Data->Network.Nodes[PickedPoint.Node].Id;
			if (Now.Definition.RoadEdits.Junctions.ContainsByPredicate([&Node](const FDreamCityJunctionEdit& Each) { return Each.Node == Node; }))
			{
				WriteEdit(DreamCity::Dct::RemoveEdit(Now.Text, Node), LOCTEXT("PutBack", "Put a Junction Back"));
			}
		}
		break;
	default:
		// No point picked: the road picked, where a fill laid it, taken out.
		if (Picked.IsValid() && Now.Laid.Contains(Picked))
		{
			FDreamCityRoadEdit Edit;
			if (RemovedRoad(Now, Picked, Edit))
			{
				WriteEdit(DreamCity::Dct::SetEdit(Now.Text, Edit, NoteOf(Now, Edit)), LOCTEXT("TakeOut", "Take a Road Out"));
				Picked = FDreamCityId();
			}
		}
		break;
	}
	PickedPoint = FHandle();
}

void FDreamCityRoadsMode::FinishLane()
{
	using namespace DreamCityEditor::Roads;
	const FIndex& Now = Index();
	if (Lane.Num() >= 2 && Now.IsValid())
	{
		TArray<FVector2D> Points;
		for (const FVector& Point : Lane)
		{
			Points.Add(FVector2D(Point));
		}
		const FName Class = LaneClassOf(Now.Definition, LaneClass);
		WriteEdit(DreamCity::Dct::SetStreet(Now.Text, NewStreetName(Now), Points, Class, false, StreetNote()), LOCTEXT("AddLane", "Add a Lane"));
	}
	CancelLane();
}

void FDreamCityRoadsMode::CancelLane()
{
	Lane.Reset();
	bDrawingLane = false;
	bCursor = false;
}

void FDreamCityRoadsMode::RemoveEdit(const FDreamCityId& Of)
{
	const DreamCityEditor::Roads::FIndex& Now = Index();
	if (Now.IsValid())
	{
		WriteEdit(DreamCity::Dct::RemoveEdit(Now.Text, Of), LOCTEXT("RemoveEdit", "Take an Edit Out"));
	}
}

void FDreamCityRoadsMode::RemoveStreet(const FString& Name)
{
	const DreamCityEditor::Roads::FIndex& Now = Index();
	if (Now.IsValid())
	{
		WriteEdit(DreamCity::Dct::RemoveStreet(Now.Text, Name), LOCTEXT("RemoveStreet", "Take a Lane Out"));
	}
}

void FDreamCityRoadsMode::RemoveUnmet()
{
	const DreamCityEditor::Roads::FIndex& Now = Index();
	const ADreamCityActor* City = Target();
	const FDreamCityCompileRecord* Last = City ? DreamCityEditor::LastCompile(*City) : nullptr;
	if (!Now.IsValid() || !Last)
	{
		return;
	}
	FString Text = Now.Text;
	int32 Taken = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Last->Diagnostics)
	{
		if (Diagnostic.Code == TEXT("DCT5210") && !Diagnostic.Ids.IsEmpty())
		{
			const FDreamCityDctEdit Edit = DreamCity::Dct::RemoveEdit(Text, Diagnostic.Ids[0]);
			if (Edit.Succeeded())
			{
				Text = Edit.Text;
				++Taken;
			}
		}
	}
	if (Taken > 0)
	{
		WriteText(Text, FText::Format(LOCTEXT("RemoveUnmet", "Take Out {0} Edits That Meet Nothing"), FText::AsNumber(Taken)));
	}
	else
	{
		Status = TEXT("no edit meets nothing");
	}
}

FString FDreamCityRoadsMode::StateOf(const FDreamCityId& Of, FString* OutMessage) const
{
	const ADreamCityActor* City = Target();
	const FDreamCityCompileRecord* Last = City ? DreamCityEditor::LastCompile(*City) : nullptr;
	if (!Last)
	{
		return FString();
	}
	for (const FDreamCityDiagnostic& Diagnostic : Last->Diagnostics)
	{
		if ((Diagnostic.Code == TEXT("DCT5210") || Diagnostic.Code == TEXT("DCT5211") || Diagnostic.Code == TEXT("DCT5212")) && Diagnostic.Ids.Contains(Of))
		{
			if (OutMessage)
			{
				*OutMessage = Diagnostic.Message;
			}
			return Diagnostic.Code;
		}
	}
	return FString();
}

void FDreamCityRoadsMode::Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI)
{
	using namespace DreamCityRoadsModePrivate;
	FEdMode::Render(View, Viewport, PDI);
	const FIndex& Now = Index();
	if (!Now.IsValid() || !View)
	{
		return;
	}
	const FDreamCityNetwork& Network = Now.Data->Network;
	const FVector2D Eye(View->ViewMatrices.GetViewOrigin());
	const FVector Up(0.0, 0.0, Lift);
	// Each handle nearer the viewer than the roads' lines, which would else be drawn over it where they meet it: the points of a
	// drawing go down before its thick lines.
	const auto Over = [View](const FVector& At)
	{
		return TowardViewer(At, View->IsPerspectiveProjection(), View->ViewMatrices.GetViewOrigin(), View->GetViewDirection(), HandleRise);
	};

	// The roads, each a line over its street: a fill's, one a hand moved, one the text draws; the one picked paler.
	const FLinearColor Laid = FillRoadColour(!View->Family || (View->Family->EngineShowFlags.Lighting && !View->Family->EngineShowFlags.Wireframe));
	for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		if (Edge.Points.Num() < 2 || (!Near(Edge.Points[0], Eye) && !Near(Edge.Points.Last(), Eye)))
		{
			continue;
		}
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
		const bool bLaid = IsLaid(Network, SubEdge);
		const bool bLine = Now.Lines.Contains(Edge.Parent);
		if (!bLaid && !bLine)
		{
			continue;
		}
		const FLinearColor Colour = Edge.Parent == Picked ? PickedColour : bLine ? LineColour : Parent.bHeld ? HeldColour : Laid;
		PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::Road, Edge.Points[0], Edge.Parent)));
		for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
		{
			DreamCityEditor::Roads::DrawLine(PDI, Edge.Points[Index - 1] + Up, Edge.Points[Index] + Up, Colour, Edge.Parent == Picked ? 6.0f : 3.0f);
		}
		PDI->SetHitProxy(nullptr);
	}

	// The junctions: those a road a fill laid reaches, and those where roads the text draws meet.
	for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
	{
		const FDreamCityNode& Each = Network.Nodes[Node];
		if (!Near(Each.Position, Eye) || Each.Links.Num() < 2)
		{
			continue;
		}
		const bool bMovable = IsMovable(Network, Node);
		const bool bLines = !bMovable && Each.Parents.Num() >= 2 && !Each.Parents.ContainsByPredicate([&Now](const FDreamCityId& Road) { return !Now.Lines.Contains(Road); });
		if (!bMovable && !bLines)
		{
			continue;
		}
		const bool bHeld = bDragging && Held.Kind == EHandle::Junction && Held.Node == Node;
		const FVector At = bHeld ? FVector(DragTo, Each.Position.Z) : Each.Position;
		PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::Junction, Each.Position + Up, FDreamCityId(), Node)));
		PDI->DrawPoint(Over(At + Up), bHeld || PickedPoint.Node == Node ? PickedColour : bLines ? LineColour : HandleColour, bLines ? 14.0f : 12.0f, SDPG_Foreground);
		PDI->SetHitProxy(nullptr);
		if (bHeld)
		{
			DreamCityEditor::Roads::DrawLine(PDI, Each.Position + Up, At + Up, PickedColour, 2.0f);
		}
	}

	// The road picked: its bends and where it can be bent; or its line's points and where one can be added.
	if (Picked.IsValid())
	{
		if (const TArray<FDreamCityDctLinePoint>* Points = Now.LinePoints.Find(Picked))
		{
			const double Otherwise = Target() ? Target()->GetActorLocation().Z : 0.0;
			for (int32 Point = 0; Point < Points->Num(); ++Point)
			{
				const FDreamCityDctLinePoint& Written = (*Points)[Point];
				const FVector2D Plan(Written.Point);
				const FVector At(Plan, HeightOn(Network, Picked, Plan, Otherwise));
				if (Written.bNumbers)
				{
					const bool bHeld = bDragging && Held.Kind == EHandle::LinePoint && Held.Point == Point;
					PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::LinePoint, At + Up, Picked, INDEX_NONE, Point)));
					PDI->DrawPoint(Over((bHeld ? FVector(DragTo, At.Z) : At) + Up), bHeld ? PickedColour : LineColour, 14.0f, SDPG_Foreground);
					PDI->SetHitProxy(nullptr);
				}
				if (Point + 1 < Points->Num())
				{
					const FVector2D Between = (Plan + FVector2D((*Points)[Point + 1].Point)) * 0.5;
					const FVector Mid(Between, HeightOn(Network, Picked, Between, Otherwise));
					PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::LineAdd, Mid + Up, Picked, INDEX_NONE, Point + 1)));
					PDI->DrawPoint(Over(Mid + Up), AddColour, 9.0f, SDPG_Foreground);
					PDI->SetHitProxy(nullptr);
				}
			}
		}
		else if (Now.Laid.Contains(Picked))
		{
			if (const FDreamCityRoadEdit* Edit = EditOf(Now, Picked); Edit && !Edit->bRemove)
			{
				const TArray<FVector2D> Bends = BendPoints(Now, *Edit);
				for (int32 Bend = 0; Bend < Bends.Num(); ++Bend)
				{
					const FVector At(Bends[Bend], HeightOn(Network, Picked, Bends[Bend], 0.0));
					const bool bHeld = bDragging && Held.Kind == EHandle::Bend && Held.Point == Bend;
					PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::Bend, At + Up, Picked, INDEX_NONE, Bend)));
					PDI->DrawPoint(Over((bHeld ? FVector(DragTo, At.Z) : At) + Up), bHeld || (PickedPoint.Kind == EHandle::Bend && PickedPoint.Point == Bend) ? PickedColour : HeldColour, 13.0f,
						SDPG_Foreground);
					PDI->SetHitProxy(nullptr);
				}
			}
			// Along the road as it now runs, between every two junctions at least: a bend added there.
			for (const FDreamCitySubEdge& Edge : Network.SubEdges)
			{
				if (Edge.Parent != Picked)
				{
					continue;
				}
				for (const FVector& Mid : BendAddPoints(Edge))
				{
					PDI->SetHitProxy(new HDreamCityRoadsProxy(Handle(EHandle::BendAdd, Mid + Up, Picked)));
					PDI->DrawPoint(Over(Mid + Up), AddColour, 9.0f, SDPG_Foreground);
					PDI->SetHitProxy(nullptr);
				}
			}
		}
	}

	// A bend or a point dragged: where it goes.
	if (bDragging && Held.Kind != EHandle::Junction && Held.Kind != EHandle::LinePoint && Held.Kind != EHandle::Bend)
	{
		const FVector To(DragTo, Held.At.Z);
		DreamCityEditor::Roads::DrawLine(PDI, Held.At, To, PickedColour, 2.0f);
		PDI->DrawPoint(To, PickedColour, 13.0f, SDPG_Foreground);
	}

	// Edits that meet nothing, where their road or junction stood.
	const ADreamCityActor* City = Target();
	if (const FDreamCityCompileRecord* Last = City ? DreamCityEditor::LastCompile(*City) : nullptr)
	{
		const double Height = City->GetActorLocation().Z + Lift;
		for (const FDreamCityDiagnostic& Diagnostic : Last->Diagnostics)
		{
			if (Diagnostic.Code != TEXT("DCT5210") || Diagnostic.Ids.IsEmpty())
			{
				continue;
			}
			const FDreamCityId& Edited = Diagnostic.Ids[0];
			const FDreamCityJunctionEdit* Junction = Now.Definition.RoadEdits.Junctions.FindByPredicate([&Edited](const FDreamCityJunctionEdit& Each) { return Each.Node == Edited; });
			const FDreamCityRoadEdit* Road = Now.Definition.RoadEdits.Roads.FindByPredicate([&Edited](const FDreamCityRoadEdit& Each) { return Each.Road == Edited; });
			if (Junction || Road)
			{
				DrawCross(PDI, FVector(Junction ? Junction->Near : Road->Near, Height), UnmetColour);
			}
		}
	}

	// The lane being drawn, to the cursor.
	if (bDrawingLane)
	{
		for (int32 Index = 1; Index < Lane.Num(); ++Index)
		{
			DreamCityEditor::Roads::DrawLine(PDI, Lane[Index - 1] + Up, Lane[Index] + Up, AddColour, 3.0f);
		}
		for (const FVector& Point : Lane)
		{
			PDI->DrawPoint(Point + Up, AddColour, 10.0f, SDPG_Foreground);
		}
		if (bCursor && !Lane.IsEmpty())
		{
			DreamCityEditor::Roads::DrawLine(PDI, Lane.Last() + Up, Cursor + Up, AddColour * 0.7f, 2.0f);
		}
	}
}

#undef LOCTEXT_NAMESPACE
