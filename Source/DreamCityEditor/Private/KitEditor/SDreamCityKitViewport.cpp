// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/SDreamCityKitViewport.h"

#include "AdvancedPreviewScene.h"
#include "CanvasTypes.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityInteraction.h"
#include "EditorViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "KitEditor/DreamCityKitFiles.h"
#include "Materials/MaterialInterface.h"
#include "PrimitiveDrawingUtils.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityKitEditor"

namespace DreamCityKitViewportPrivate
{
	/**
	 * The scope everything is shown in: a building's front face standing on the ground along the world's X, so its X
	 * runs along +X, its Y up +Z and its Z out of it, towards -Y -- the frame the grammar gives a lot's front face. A
	 * mesh with the default axes stands in it as it was modelled.
	 */
	const FQuat FaceRotation(FMatrix(FVector::XAxisVector, FVector::ZAxisVector, -FVector::YAxisVector, FVector::ZeroVector));

	FVector ToWorld(const FVector& InFace)
	{
		return FaceRotation.RotateVector(InFace);
	}

	// Muted, so the meshes stay what the eye goes to.
	const FLinearColor BoxColor(0.62f, 0.62f, 0.56f);
	const FLinearColor BoundsColor(0.66f, 0.54f, 0.34f);
	const FLinearColor PivotColor(0.80f, 0.76f, 0.62f);
	const FLinearColor CellColor(0.36f, 0.46f, 0.52f);
	const FLinearColor PointColor(0.56f, 0.62f, 0.64f);
	const FLinearColor EnterColor(0.48f, 0.52f, 0.46f);
	const FLinearColor AxisColors[] = { FLinearColor(0.70f, 0.38f, 0.34f), FLinearColor(0.42f, 0.62f, 0.40f), FLinearColor(0.38f, 0.48f, 0.72f) };
	const TCHAR* const AxisNames[] = { TEXT("X along"), TEXT("Y up"), TEXT("Z out") };

	/** A row is shown this far; a repetition the fitter stops only at thousands of pieces would take the editor with it. */
	constexpr int32 MaxRowPieces = 512;

	/** A piece shown: its mesh where it goes, and what is drawn over it, in the face's axes. */
	struct FShownPiece
	{
		FString Label;
		/** The mesh as a bake places it; null for a slot with no mesh, or one whose mesh is not there. */
		UStaticMeshComponent* Component = nullptr;
		/** The mesh's own bounds, and where they are turned and moved to. */
		FBox MeshBounds = FBox(ForceInit);
		FTransform MeshTransform;
		/** The slot's box as the piece fills it. */
		FBox Box = FBox(ForceInit);
		/** Where the mesh's origin goes. */
		FVector Pivot = FVector::ZeroVector;
		/** A fitted row's cell; not valid for a slot shown alone. */
		FBox Cell = FBox(ForceInit);
		/** Where it is used, as a city made of it has it (DreamCity::Interaction::SpotsOf): each point where it stands, the way someone
		 *  there faces, the sides it is come to from, its room. */
		struct FPoint
		{
			FName Kind;
			FVector Where = FVector::ZeroVector;
			FVector Ahead = FVector::ForwardVector;
			FVector Up = FVector::UpVector;
			TArray<FVector> Enter;
			double Width = 0.0;
			double Length = 0.0;
		};
		TArray<FPoint> Points;
	};

	/** The 8 corners of a box, in the order DrawBoxEdges joins them. */
	void Corners(const FBox& Box, FVector (&Out)[8])
	{
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			Out[Corner] = FVector((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y, (Corner & 4) ? Box.Max.Z : Box.Min.Z);
		}
	}

	/** The 12 edges of a box given by its corners, solid or dashed. */
	void DrawBoxEdges(FPrimitiveDrawInterface* PDI, const FVector (&Corner)[8], const FLinearColor& Color, const bool bDashed, const double DashSize)
	{
		static const int32 Edges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
		for (const int32 (&Edge)[2] : Edges)
		{
			if (bDashed)
			{
				DrawDashedLine(PDI, Corner[Edge[0]], Corner[Edge[1]], Color, DashSize, SDPG_Foreground);
			}
			else
			{
				PDI->DrawLine(Corner[Edge[0]], Corner[Edge[1]], Color, SDPG_Foreground, 1.5f);
			}
		}
	}
}

/** Draws what SDreamCityKitViewport shows: the pieces' meshes in its preview scene, and the boxes, pivots and axes over them. */
class FDreamCityKitViewportClient final : public FEditorViewportClient
{
public:
	FDreamCityKitViewportClient(FAdvancedPreviewScene& InScene, const TSharedRef<SDreamCityKitViewport>& InViewport)
		: FEditorViewportClient(nullptr, &InScene, StaticCastSharedRef<SEditorViewport>(InViewport))
	{
		DrawHelper.bDrawPivot = false;
		DrawHelper.bDrawWorldBox = false;
		DrawHelper.bDrawKillZ = false;
		DrawHelper.bDrawGrid = true;
		DrawHelper.GridColorAxis = FColor(110, 110, 110);
		DrawHelper.GridColorMajor = FColor(90, 90, 90);
		DrawHelper.GridColorMinor = FColor(72, 72, 72);
		DrawHelper.PerspectiveGridSize = 4096.0f;
		DrawHelper.NumCells = 64;
		SetViewMode(VMI_Lit);
		EngineShowFlags.SetSnap(0);
		EngineShowFlags.SetCompositeEditorPrimitives(true);
		OverrideNearClipPlane(1.0f);
		SetRealtime(true);
		// From in front of the face, a little to one side and above, so its three axes show.
		SetViewLocation(FVector(-300.0, -450.0, 250.0));
		SetViewRotation(FRotator(-18.0, 55.0, 0.0));
	}

	FText Caption;

	// Nothing in the view is moved by hand: no transform gizmo.
	virtual UE::Widget::EWidgetMode GetWidgetMode() const override
	{
		return UE::Widget::WM_None;
	}

	virtual bool CanSetWidgetMode(UE::Widget::EWidgetMode NewMode) const override
	{
		return false;
	}

	void ShowSlot(const FDreamCityKit& Kit, const FName SlotName)
	{
		using namespace DreamCityKitViewportPrivate;
		const int32 Index = Kit.FindSlot(SlotName);
		if (Index == INDEX_NONE)
		{
			ShowNothing(FText::Format(LOCTEXT("NoSuchSlot", "Kit {0} does not compile a slot {1}"), FText::FromString(Kit.Name), FText::FromName(SlotName)));
			return;
		}
		const FDreamCityKitSlot& Slot = Kit.Slots[Index];
		Clear();
		bRow = false;
		// At its own size with its box from the scope's origin, as mesh(Kit.<Slot>, Fit = None) would stand it.
		const FTransform Placed = DreamCity::Grammar::PlaceInBox(FVector::ZeroVector, Slot.Size, &Slot, EDreamCityMeshFit::None);
		const FShownPiece& Piece = AddPiece(Kit, &Slot, Placed, Slot.Name.ToString(), FBox(ForceInit));
		Caption = Slot.Mesh.IsEmpty()
			? FText::Format(LOCTEXT("SlotWithoutMesh", "{0}: no mesh, the slot's box alone"), FText::FromName(Slot.Name))
			: Piece.Component
			? FText::Format(LOCTEXT("SlotWithMesh", "{0}: {1}"), FText::FromName(Slot.Name), FText::FromString(Slot.Mesh))
			: FText::Format(LOCTEXT("SlotMeshMissing", "{0}: its mesh {1} is not there, the slot's box alone"), FText::FromName(Slot.Name), FText::FromString(Slot.Mesh));
		if (!Slot.Interaction.IsEmpty())
		{
			Caption = FText::Format(LOCTEXT("SlotUsed", "{0}; used: {1}"), Caption, FText::FromString(DreamCity::KitEditor::DescribeUse(Slot.Interaction)));
		}
		Finish(FString::Printf(TEXT("slot:%s:%s"), *Kit.Name, *Slot.Name.ToString()));
	}

	void ShowRow(const FDreamCityKit& Kit, const FDreamCityKitFit& Fit, const FDreamCityKitRow& Row)
	{
		using namespace DreamCityKitViewportPrivate;
		Clear();
		bRow = true;
		const int32 Count = FMath::Min(Row.Pieces.Num(), Fit.Result.Pieces.Num());
		for (int32 Index = 0; Index < Count && Index < MaxRowPieces; ++Index)
		{
			const FDreamCityGrammarInstance& Instance = Row.Pieces[Index];
			const FDreamCityFitPiece& Fitted = Fit.Result.Pieces[Index];
			const int32 Slot = Kit.FindSlot(Instance.Slot);
			const FString Label = Instance.Rule == Instance.Slot || Instance.Slot.IsNone()
				? Instance.Rule.ToString()
				: FString::Printf(TEXT("%s: %s"), *Instance.Rule.ToString(), *Instance.Slot.ToString());
			AddPiece(Kit, Slot == INDEX_NONE ? nullptr : &Kit.Slots[Slot], Instance.Transform, Label,
				FBox(FVector(Fitted.Start, 0.0, 0.0), FVector(Fitted.Start + Fitted.Size, Row.Height, 0.0)));
		}
		Caption = Count > MaxRowPieces
			? FText::Format(LOCTEXT("RowCaptionCut", "The fit row: the first {0} of {1} pieces, in a face {2} cm tall, the first at the scope's origin"),
				FText::AsNumber(MaxRowPieces), FText::AsNumber(Count), FText::AsNumber(FMath::RoundToInt(Row.Height)))
			: FText::Format(LOCTEXT("RowCaption", "The fit row: {0} pieces in a face {1} cm tall, the first at the scope's origin"),
				FText::AsNumber(Count), FText::AsNumber(FMath::RoundToInt(Row.Height)));
		Finish(TEXT("row"));
	}

	void ShowNothing(const FText& Why)
	{
		Clear();
		bRow = false;
		Caption = Why;
		Finish(FString());
	}

	/** Frames what is shown. */
	void Frame()
	{
		if (Bounds.IsValid)
		{
			PendingFocus = Bounds.ExpandBy(FMath::Max(Bounds.GetSize().GetMax() * 0.08, 5.0));
		}
	}

	virtual void Tick(const float DeltaSeconds) override
	{
		FEditorViewportClient::Tick(DeltaSeconds);
		PreviewScene->GetWorld()->Tick(LEVELTICK_All, DeltaSeconds);
		if (PendingFocus.IsSet() && Viewport && Viewport->GetSizeXY().X > 0 && Viewport->GetSizeXY().Y > 0)
		{
			FocusViewportOnBox(PendingFocus.GetValue(), true);
			PendingFocus.Reset();
		}
	}

	virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
	{
		using namespace DreamCityKitViewportPrivate;
		FEditorViewportClient::Draw(View, PDI);
		for (const FShownPiece& Piece : Pieces)
		{
			FVector Corner[8];
			if (Piece.Cell.IsValid)
			{
				// A cell of the face: a rectangle in its plane.
				const FBox& Cell = Piece.Cell;
				const FVector A = ToWorld(FVector(Cell.Min.X, Cell.Min.Y, 0.0));
				const FVector B = ToWorld(FVector(Cell.Max.X, Cell.Min.Y, 0.0));
				const FVector C = ToWorld(FVector(Cell.Max.X, Cell.Max.Y, 0.0));
				const FVector D = ToWorld(FVector(Cell.Min.X, Cell.Max.Y, 0.0));
				PDI->DrawLine(A, B, CellColor, SDPG_Foreground, 1.0f);
				PDI->DrawLine(B, C, CellColor, SDPG_Foreground, 1.0f);
				PDI->DrawLine(C, D, CellColor, SDPG_Foreground, 1.0f);
				PDI->DrawLine(D, A, CellColor, SDPG_Foreground, 1.0f);
			}
			if (Piece.Box.IsValid)
			{
				Corners(Piece.Box, Corner);
				for (FVector& Point : Corner)
				{
					Point = ToWorld(Point);
				}
				DrawBoxEdges(PDI, Corner, BoxColor, false, 0.0);
			}
			if (Piece.Component && !bRow)
			{
				Corners(Piece.MeshBounds, Corner);
				for (FVector& Point : Corner)
				{
					Point = Piece.MeshTransform.TransformPosition(Point);
				}
				DrawBoxEdges(PDI, Corner, BoundsColor, true, FMath::Clamp(Bounds.GetSize().GetMax() * 0.02, 0.5, 8.0));
			}
			// The pivot: a cross through the mesh's origin and a ring round it.
			const FVector Pivot = ToWorld(Piece.Pivot);
			const double Reach = PivotSize();
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const FVector Along = ToWorld(FVector(Axis == 0, Axis == 1, Axis == 2)) * Reach;
				PDI->DrawLine(Pivot - Along, Pivot + Along, PivotColor, SDPG_Foreground, 1.5f);
			}
			DrawWireSphere(PDI, Pivot, PivotColor, Reach * 0.5, 12, SDPG_Foreground, 1.0f);
			// Where it is used: each point's room, flat -- across its width a hand deep, or a body's length lying -- an arrow the way
			// someone there faces, and a line out of each side it is come to from.
			for (const FShownPiece::FPoint& Point : Piece.Points)
			{
				const bool bLie = Point.Kind == DreamCity::Interaction::Lie;
				const double Long = bLie ? Point.Length : 20.0;
				const double Wide = bLie ? 50.0 : Point.Width;
				const FVector Side = FVector::CrossProduct(Point.Up, Point.Ahead);
				const FVector Pad[4] = { Point.Where + Point.Ahead * Long * 0.5 + Side * Wide * 0.5, Point.Where + Point.Ahead * Long * 0.5 - Side * Wide * 0.5,
					Point.Where - Point.Ahead * Long * 0.5 - Side * Wide * 0.5, Point.Where - Point.Ahead * Long * 0.5 + Side * Wide * 0.5 };
				for (int32 Edge = 0; Edge < 4; ++Edge)
				{
					PDI->DrawLine(Pad[Edge], Pad[(Edge + 1) % 4], PointColor, SDPG_Foreground, 1.5f);
				}
				DrawDirectionalArrow(PDI, FRotationMatrix::MakeFromX(Point.Ahead) * FTranslationMatrix(Point.Where), PointColor, 30.0f, 4.0f, SDPG_Foreground, 1.5f);
				for (const FVector& Way : Point.Enter)
				{
					DrawDashedLine(PDI, Point.Where + Way * 15.0, Point.Where + Way * 55.0, EnterColor, 5.0, SDPG_Foreground);
				}
			}
		}
		if (!Pieces.IsEmpty())
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const FVector Direction = ToWorld(FVector(Axis == 0, Axis == 1, Axis == 2));
				DrawDirectionalArrow(PDI, FRotationMatrix::MakeFromX(Direction), AxisColors[Axis], static_cast<float>(AxisLength), static_cast<float>(AxisLength * 0.06),
					SDPG_Foreground, 2.0f);
			}
		}
	}

	virtual void DrawCanvas(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) override
	{
		using namespace DreamCityKitViewportPrivate;
		FEditorViewportClient::DrawCanvas(InViewport, View, Canvas);
		if (Pieces.IsEmpty())
		{
			return;
		}
		const double Scale = FMath::Max(Canvas.GetDPIScale(), 0.01f);
		const auto Label = [&View, &Canvas, Scale](const FVector& At, const FString& Text, const FLinearColor& Color)
		{
			FVector2D Pixel;
			if (View.WorldToPixel(At, Pixel))
			{
				Pixel /= Scale;
				Canvas.DrawShadowedString(Pixel.X + 4.0, Pixel.Y - 7.0, Text, GEngine->GetSmallFont(), Color);
			}
		};
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Label(ToWorld(FVector(Axis == 0, Axis == 1, Axis == 2)) * AxisLength * 1.04, AxisNames[Axis], AxisColors[Axis]);
		}
		for (const FShownPiece& Piece : Pieces)
		{
			if (Piece.Cell.IsValid)
			{
				Label(ToWorld(FVector(Piece.Cell.Min.X + 2.0, Piece.Cell.Max.Y + PivotSize(), 0.0)), Piece.Label, CellColor * 1.6f);
			}
			else
			{
				Label(ToWorld(Piece.Pivot), TEXT("pivot"), PivotColor);
			}
		}
	}

private:
	TArray<DreamCityKitViewportPrivate::FShownPiece> Pieces;
	bool bRow = false;

	/** What is shown, in the world: where the camera goes when it frames it. */
	FBox Bounds = FBox(ForceInit);
	double AxisLength = 50.0;

	/** What was shown last, so the camera frames something new and stays where it is while the same thing changes. */
	FString Subject;
	TOptional<FBox> PendingFocus;

	double PivotSize() const
	{
		return FMath::Clamp(Bounds.IsValid ? Bounds.GetSize().GetMax() * 0.025 : 4.0, 1.5, 12.0);
	}

	/** Takes the shown meshes out of the scene. */
	void Clear()
	{
		for (const DreamCityKitViewportPrivate::FShownPiece& Piece : Pieces)
		{
			if (Piece.Component && PreviewScene)
			{
				PreviewScene->RemoveComponent(Piece.Component);
			}
		}
		Pieces.Reset();
		Bounds = FBox(ForceInit);
	}

	/**
	 * A piece Placed in the face as the grammar placed it: its mesh where a bake puts it, through DreamCity::PlacePiece,
	 * made of the slot's materials -- a palette's first -- and the slot's box as the piece fills it.
	 */
	const DreamCityKitViewportPrivate::FShownPiece& AddPiece(const FDreamCityKit& Kit, const FDreamCityKitSlot* Slot, const FTransform& Placed, const FString& Label, const FBox& Cell)
	{
		using namespace DreamCityKitViewportPrivate;
		FShownPiece& Piece = Pieces.AddDefaulted_GetRef();
		Piece.Label = Label;
		Piece.Cell = Cell;
		const FVector Scale = Placed.GetScale3D();
		Piece.Pivot = Placed.GetTranslation();
		if (Slot)
		{
			FVector Corner = Piece.Pivot - Scale * Slot->Pivot;
			if (Scale.X < 0.0)
			{
				// Mirrored within its box: the origin stands at the mirror image of the pivot.
				Corner.X = Piece.Pivot.X + Scale.X * (Slot->Size.X - Slot->Pivot.X);
			}
			Piece.Box = FBox(Corner, Corner + Scale.GetAbs() * Slot->Size);
		}

		FDreamCityGrammarInstance Instance;
		Instance.Slot = Slot ? Slot->Name : NAME_None;
		Instance.Transform = FTransform(FaceRotation, ToWorld(Placed.GetTranslation()), Scale);
		FString Mesh;
		FTransform MeshTransform;
		const auto MeshExists = [](const FString& Path) { return DreamCity::KitEditor::LoadKitAsset<UStaticMesh>(Path) != nullptr; };
		UStaticMesh* StaticMesh = nullptr;
		const bool bPlaced = Slot && DreamCity::PlacePiece(Instance, &Kit, nullptr, MeshExists, Mesh, MeshTransform);
		if (bPlaced && !Mesh.IsEmpty())
		{
			StaticMesh = DreamCity::KitEditor::LoadKitAsset<UStaticMesh>(Mesh);
		}
		// Where it is used: its points laid out as a city made of it lays them, by the transform it is drawn with. A piece whose
		// points all face along its X and Y stands on level ground, Z up, as the street kit's do: laid out so, then turned into
		// the view as its mesh is, standing on the face; one facing out of its face -- a door -- stands in the face.
		if (bPlaced && !Slot->Interaction.IsEmpty())
		{
			const bool bOnGround = !Slot->Interaction.Door.bSaid && !Slot->Interaction.Points.ContainsByPredicate([](const FDreamCityKitPoint& Point) { return FMath::Abs(Point.Facing.Z) > 0.5; });
			FTransform Drawn = MeshTransform;
			if (bOnGround)
			{
				FDreamCityGrammarInstance Level = Instance;
				Level.Transform = FTransform(FQuat::Identity, Placed.GetTranslation(), Scale);
				FString LevelMesh;
				DreamCity::PlacePiece(Level, &Kit, nullptr, MeshExists, LevelMesh, Drawn);
			}
			const auto Shown = [&](const FVector& Way) { return bOnGround ? ToWorld(Way) : Way; };
			FDreamCityInteractionData Used;
			Used.Templates.Add(DreamCity::Interaction::TemplateOf(Kit, *Slot, Mesh.IsEmpty()));
			FDreamCityInteractionItems& Items = Used.Items;
			Items.Pieces.Add(FDreamCityId(EDreamCityIdKind::Instance, 1));
			Items.Locations.Add(FVector3f(Drawn.GetLocation()));
			Items.Rotations.Add(FQuat4f(Drawn.GetRotation()));
			Items.Scales.Add(FVector3f(Drawn.GetScale3D()));
			Items.Templates.Add(0);
			Items.Flags.Add(DreamCity::Interaction::ItemFlags::Points);
			Items.Owners.AddDefaulted();
			Items.FirstLinks.Add(INDEX_NONE);
			Items.LinkCounts.Add(0);
			TArray<FDreamCitySpot> Spots;
			DreamCity::Interaction::SpotsOf(Used, 0, Spots);
			for (const FDreamCitySpot& Spot : Spots)
			{
				FShownPiece::FPoint& Point = Piece.Points.AddDefaulted_GetRef();
				Point.Kind = Spot.Kind;
				Point.Where = Shown(Spot.Transform.GetLocation());
				Point.Ahead = Shown(Spot.Transform.GetUnitAxis(EAxis::X));
				Point.Up = Shown(FVector::UpVector);
				for (const FVector& Way : Spot.Enter)
				{
					Point.Enter.Add(Shown(Way));
				}
				Point.Width = Spot.Width;
				Point.Length = Spot.Length;
			}
		}
		if (StaticMesh)
		{
			UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
			Component->SetStaticMesh(StaticMesh);
			for (int32 Index = 0; Index < Slot->Materials.Num(); ++Index)
			{
				FString Material = Slot->Materials[Index];
				if (!Material.IsEmpty() && !Material.StartsWith(TEXT("/")))
				{
					const int32 Palette = Kit.FindPalette(FName(Material));
					Material = Palette != INDEX_NONE && !Kit.Palettes[Palette].Materials.IsEmpty() ? Kit.Palettes[Palette].Materials[0] : FString();
				}
				if (UMaterialInterface* Found = Material.IsEmpty() ? nullptr : DreamCity::KitEditor::LoadKitAsset<UMaterialInterface>(Material))
				{
					Component->SetMaterial(Index, Found);
				}
			}
			PreviewScene->AddComponent(Component, MeshTransform);
			Piece.Component = Component;
			Piece.MeshBounds = StaticMesh->GetBoundingBox();
			Piece.MeshTransform = MeshTransform;
		}
		return Piece;
	}

	/** Measures what was added, and frames it when it is something new. */
	void Finish(const FString& NewSubject)
	{
		using namespace DreamCityKitViewportPrivate;
		Bounds = FBox(ForceInit);
		for (const FShownPiece& Piece : Pieces)
		{
			for (const FBox& Box : { Piece.Box, Piece.Cell })
			{
				if (Box.IsValid)
				{
					Bounds += ToWorld(Box.Min);
					Bounds += ToWorld(Box.Max);
				}
			}
			Bounds += ToWorld(Piece.Pivot);
			if (Piece.Component)
			{
				Bounds += Piece.MeshBounds.TransformBy(Piece.MeshTransform);
			}
		}
		if (Bounds.IsValid)
		{
			Bounds += FVector::ZeroVector;
			AxisLength = FMath::Clamp(Bounds.GetSize().GetMax() * (bRow ? 0.2 : 0.45), 20.0, 250.0);
		}
		if (!NewSubject.IsEmpty() && NewSubject != Subject)
		{
			Frame();
		}
		Subject = NewSubject;
		Invalidate();
	}
};

void SDreamCityKitViewport::Construct(const FArguments& InArgs)
{
	PreviewScene = MakeShareable(new FAdvancedPreviewScene(FPreviewScene::ConstructionValues()));
	// The grid is the ground; the floor would hide the foot of every box.
	PreviewScene->SetFloorVisibility(false, true);
	SEditorViewport::Construct(SEditorViewport::FArguments());
}

void SDreamCityKitViewport::ShowSlot(const FDreamCityKit& Kit, const FName Slot)
{
	ViewportClient->ShowSlot(Kit, Slot);
}

void SDreamCityKitViewport::ShowRow(const FDreamCityKit& Kit, const FDreamCityKitFit& Fit, const FDreamCityKitRow& Row)
{
	ViewportClient->ShowRow(Kit, Fit, Row);
}

void SDreamCityKitViewport::ShowNothing(const FText& Why)
{
	ViewportClient->ShowNothing(Why);
}

TSharedRef<FEditorViewportClient> SDreamCityKitViewport::MakeEditorViewportClient()
{
	ViewportClient = MakeShared<FDreamCityKitViewportClient>(*PreviewScene, SharedThis(this));
	return ViewportClient.ToSharedRef();
}

void SDreamCityKitViewport::PopulateViewportOverlays(const TSharedRef<SOverlay> Overlay)
{
	using namespace DreamCityKitViewportPrivate;
	const auto Key = [](const FText& Text, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text(Text)
			.TextStyle(FAppStyle::Get(), "TextBlock.ShadowedText")
			.ColorAndOpacity(Color);
	};
	Overlay->AddSlot()
		.VAlign(VAlign_Top)
		.HAlign(HAlign_Left)
		.Padding(8.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this] { return ViewportClient ? ViewportClient->Caption : FText::GetEmpty(); })
			.TextStyle(FAppStyle::Get(), "TextBlock.ShadowedText")
			.AutoWrapText(true)
		];
	Overlay->AddSlot()
		.VAlign(VAlign_Bottom)
		.HAlign(HAlign_Left)
		.Padding(8.0f)
		[
			SNew(SHorizontalBox)
			.ToolTipText(LOCTEXT("LegendTip", "The scope is a building's front face: X along it, Y up, Z out of it. F frames what is shown."))
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)[Key(LOCTEXT("LegendBox", "the slot's box"), BoxColor)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)[Key(LOCTEXT("LegendBounds", "the mesh's bounds, dashed"), BoundsColor)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)[Key(LOCTEXT("LegendPivot", "the pivot"), PivotColor)]
			+ SHorizontalBox::Slot().AutoWidth()[Key(LOCTEXT("LegendCells", "a row's cells"), CellColor * 1.6f)]
		];
}

void SDreamCityKitViewport::OnFocusViewportToSelection()
{
	ViewportClient->Frame();
}

#undef LOCTEXT_NAMESPACE
