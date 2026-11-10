// Copyright DreamMoon. All Rights Reserved.

#include "Paint/DreamCityPaintMode.h"

#include "DreamCityPaint.h"
#include "DynamicMeshBuilder.h"
#include "Editor.h"
#include "EditorModeManager.h"
#include "EditorModes.h"
#include "EditorViewportClient.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Materials/Material.h"
#include "Paint/DreamCityPaintToolkit.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Toolkits/ToolkitManager.h"
#include "UnrealClient.h"

#define LOCTEXT_NAMESPACE "DreamCityPaintMode"

const FEditorModeID FDreamCityPaintMode::Id(TEXT("EM_DreamCityPaint"));

namespace DreamCityPaintModePrivate
{
	/** Says the paint changed, so what follows it -- a city that reads it -- follows. */
	void Changed(ADreamCityPaintActor& Actor, const EPropertyChangeType::Type How)
	{
		FPropertyChangedEvent Event(FindFProperty<FProperty>(ADreamCityPaintActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityPaintActor, Paint)), How);
		Actor.PostEditChangeProperty(Event);
	}

	/** How the paint is drawn over the level: lifted a little off the ground. */
	constexpr double Lift = 30.0;
}

void FDreamCityPaintMode::Enter()
{
	FEdMode::Enter();
	if (!Toolkit.IsValid())
	{
		Toolkit = MakeShared<FDreamCityPaintToolkit>(*this);
		Toolkit->Init(Owner->GetToolkitHost());
	}
}

void FDreamCityPaintMode::Exit()
{
	EndStroke();
	if (Toolkit.IsValid())
	{
		FToolkitManager::Get().CloseToolkit(Toolkit.ToSharedRef());
		Toolkit.Reset();
	}
	FEdMode::Exit();
}

ADreamCityPaintActor* FDreamCityPaintMode::Target() const
{
	if (ADreamCityPaintActor* Actor = Chosen.Get(); Actor && Actor->GetWorld() == GetWorld())
	{
		return Actor;
	}
	if (GEditor)
	{
		for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
		{
			if (ADreamCityPaintActor* Selected = Cast<ADreamCityPaintActor>(*It))
			{
				return Selected;
			}
		}
	}
	UWorld* World = GetWorld();
	if (World)
	{
		for (TActorIterator<ADreamCityPaintActor> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void FDreamCityPaintMode::SetTarget(ADreamCityPaintActor* Actor)
{
	Chosen = Actor;
	Layer = 0;
}

ADreamCityPaintActor* FDreamCityPaintMode::AddPaint()
{
	UWorld* World = GetWorld();
	if (!World || !GEditor)
	{
		return nullptr;
	}
	GEditor->BeginTransaction(LOCTEXT("AddPaint", "Add Dream City Paint"));
	ADreamCityPaintActor* Actor = World->SpawnActor<ADreamCityPaintActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (Actor)
	{
		Actor->SetActorLabel(TEXT("Zoning"));
		FDreamCityPaintLayer& First = Actor->Paint.Layers.AddDefaulted_GetRef();
		First.Name = TEXT("Zone");
	}
	GEditor->EndTransaction();
	SetTarget(Actor);
	return Actor;
}

void FDreamCityPaintMode::Aim(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y)
{
	bBrush = false;
	const ADreamCityPaintActor* Paint = Target();
	if (!Paint || !ViewportClient || !Viewport)
	{
		return;
	}
	FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Viewport, ViewportClient->GetScene(), ViewportClient->EngineShowFlags)
		.SetRealtimeUpdate(ViewportClient->IsRealtime()));
	const FSceneView* View = ViewportClient->CalcSceneView(&Family);
	const FViewportCursorLocation Cursor(View, ViewportClient, X, Y);
	const FVector Direction = Cursor.GetDirection();
	// An orthographic view's cursor starts on the camera's plane, which may be below what it looks down on.
	const FVector Origin = ViewportClient->IsOrtho() ? Cursor.GetOrigin() - Direction * HALF_WORLD_MAX : Cursor.GetOrigin();

	// What the cursor is on -- a roof, a street -- else where it meets the paint's plane.
	FHitResult Hit;
	if (UWorld* World = GetWorld(); World && World->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * HALF_WORLD_MAX, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DreamCityPaint), false)))
	{
		Brush = Hit.ImpactPoint;
		bBrush = true;
		return;
	}
	const double Height = Paint->GetActorLocation().Z;
	if (FMath::Abs(Direction.Z) < UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	const double Along = (Height - Origin.Z) / Direction.Z;
	if (Along < 0)
	{
		return;
	}
	Brush = Origin + Direction * Along;
	bBrush = true;
}

void FDreamCityPaintMode::Dab(const bool bFirst)
{
	ADreamCityPaintActor* Paint = Target();
	if (!Paint || !bBrush || !Paint->Paint.Layers.IsValidIndex(Layer))
	{
		return;
	}
	if (!bFirst && FVector::Dist2D(Brush, LastDab) < Radius * 0.25)
	{
		return;
	}
	LastDab = Brush;
	const FVector2D Centre = FVector2D(Brush) - FVector2D(Paint->GetActorLocation());
	// A field's layer is painted to the brush's value, and rubbed out back to what the city gives; a weight is added to.
	const bool bField = Paint->Paint.Layers[Layer].Kind != EDreamCityPaintKind::Weight;
	if (bField ? Paint->Paint.Set(Layer, Centre, Radius, Value, Hardness, bRubbing) : Paint->Paint.Dab(Layer, Centre, Radius, bRubbing ? -Strength : Strength, Hardness))
	{
		DreamCityPaintModePrivate::Changed(*Paint, EPropertyChangeType::Interactive);
	}
}

void FDreamCityPaintMode::EndStroke()
{
	if (!bPainting)
	{
		return;
	}
	bPainting = false;
	if (ADreamCityPaintActor* Paint = Target())
	{
		DreamCityPaintModePrivate::Changed(*Paint, EPropertyChangeType::ValueSet);
	}
	if (GEditor)
	{
		GEditor->EndTransaction();
	}
}

bool FDreamCityPaintMode::InputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, const FKey Key, const EInputEvent Event)
{
	if (Key != EKeys::LeftMouseButton)
	{
		return false;
	}
	if (Event == IE_Pressed && Viewport && !Viewport->KeyState(EKeys::LeftAlt) && !Viewport->KeyState(EKeys::RightAlt))
	{
		// A stroke whose release went elsewhere ends here.
		EndStroke();
		ADreamCityPaintActor* Paint = Target();
		Aim(ViewportClient, Viewport, Viewport->GetMouseX(), Viewport->GetMouseY());
		if (!Paint || !bBrush || !Paint->Paint.Layers.IsValidIndex(Layer))
		{
			return false;
		}
		bRubbing = Viewport->KeyState(EKeys::LeftShift) || Viewport->KeyState(EKeys::RightShift);
		GEditor->BeginTransaction(bRubbing ? LOCTEXT("RubOut", "Rub Out Paint") : LOCTEXT("Paint", "Paint a City"));
		Paint->Modify();
		bPainting = true;
		Dab(true);
		return true;
	}
	if (Event == IE_Released && bPainting)
	{
		EndStroke();
		return true;
	}
	return false;
}

bool FDreamCityPaintMode::MouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y)
{
	Aim(ViewportClient, Viewport, X, Y);
	// The brush follows the cursor in a view that does not draw every frame too.
	ViewportClient->Invalidate(false, false);
	return false;
}

bool FDreamCityPaintMode::CapturedMouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, const int32 X, const int32 Y)
{
	Aim(ViewportClient, Viewport, X, Y);
	if (bPainting)
	{
		Dab(false);
	}
	ViewportClient->Invalidate(false, false);
	return bPainting;
}

bool FDreamCityPaintMode::LostFocus(FEditorViewportClient* ViewportClient, FViewport* Viewport)
{
	// The release will not come here: the stroke ends now.
	EndStroke();
	return FEdMode::LostFocus(ViewportClient, Viewport);
}

void FDreamCityPaintMode::Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI)
{
	FEdMode::Render(View, Viewport, PDI);
	const ADreamCityPaintActor* Paint = Target();
	if (!Paint || !GEngine || !GEngine->GeomMaterial)
	{
		return;
	}

	// Each painted cell a square of its layer's colour, the more solid the more it is painted, seen through what
	// stands on it: one draw for each layer and each of a few steps of weight, the chosen layer the strongest.
	const FDreamCityPaint& Grid = Paint->Paint;
	const FVector Where = Paint->GetActorLocation();
	constexpr int32 Steps = 4;
	for (int32 Index = 0; Index < Grid.Layers.Num(); ++Index)
	{
		const FDreamCityPaintLayer& Painted = Grid.Layers[Index];
		const bool bChosen = Index == Layer;
		const double Z = Where.Z + DreamCityPaintModePrivate::Lift + (bChosen ? 5.0 : 0.0);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			FDynamicMeshBuilder Builder(View->GetFeatureLevel());
			int32 Vertices = 0;
			for (const TPair<FIntPoint, uint8>& Cell : Painted.Cells)
			{
				if (FMath::Min(Cell.Value * Steps / 256, Steps - 1) != Step)
				{
					continue;
				}
				const FVector2D Low = FVector2D(Where) + FVector2D(Cell.Key) * Grid.CellSize;
				const FVector2D High = Low + FVector2D(Grid.CellSize, Grid.CellSize);
				Builder.AddVertex(FDynamicMeshVertex(FVector3f(Low.X, Low.Y, Z)));
				Builder.AddVertex(FDynamicMeshVertex(FVector3f(High.X, Low.Y, Z)));
				Builder.AddVertex(FDynamicMeshVertex(FVector3f(High.X, High.Y, Z)));
				Builder.AddVertex(FDynamicMeshVertex(FVector3f(Low.X, High.Y, Z)));
				Builder.AddTriangle(Vertices, Vertices + 1, Vertices + 2);
				Builder.AddTriangle(Vertices, Vertices + 2, Vertices + 3);
				Vertices += 4;
			}
			if (Vertices == 0)
			{
				continue;
			}
			const float Weight = static_cast<float>(Step + 1) / Steps;
			const float Opacity = bChosen ? 0.15f + 0.4f * Weight : 0.06f + 0.14f * Weight;
			FDynamicColoredMaterialRenderProxy* Colour = new FDynamicColoredMaterialRenderProxy(GEngine->GeomMaterial->GetRenderProxy(), FLinearColor(Painted.Colour.R, Painted.Colour.G, Painted.Colour.B, Opacity));
			PDI->RegisterDynamicResource(Colour);
			Builder.Draw(PDI, FMatrix::Identity, Colour, SDPG_Foreground, true, false);
		}
	}

	// The brush, on what it points at: its reach, and inside it how far it paints all it can.
	if (bBrush)
	{
		const FVector Centre(Brush.X, Brush.Y, Brush.Z + DreamCityPaintModePrivate::Lift);
		const FLinearColor Ring = bRubbing && bPainting ? FLinearColor(0.75f, 0.42f, 0.36f) : FLinearColor(0.85f, 0.82f, 0.74f);
		DrawCircle(PDI, Centre, FVector::XAxisVector, FVector::YAxisVector, Ring, Radius, 48, SDPG_Foreground, 2.0f, 0.0f, true);
		if (Hardness > 0.02 && Hardness < 0.98)
		{
			DrawCircle(PDI, Centre, FVector::XAxisVector, FVector::YAxisVector, Ring * 0.6f, Radius * Hardness, 48, SDPG_Foreground, 1.0f, 0.0f, true);
		}
	}
}

#undef LOCTEXT_NAMESPACE
