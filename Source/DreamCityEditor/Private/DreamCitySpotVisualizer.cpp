// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySpotVisualizer.h"

#include "ComponentVisualizer.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityInteraction.h"
#include "DreamCityProject.h"
#include "DreamCitySpotComponent.h"
#include "Editor/UnrealEdEngine.h"
#include "KitEditor/DreamCityPointDrawing.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "UnrealEdGlobals.h"

namespace DreamCitySpotVisualizerPrivate
{
	/** Each of a point component's points, as the kit editor draws them; a line from the component to each. */
	class FSpotVisualizer final : public FComponentVisualizer
	{
	public:
		virtual void DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI) override
		{
			const UDreamCitySpotComponent* Spots = Cast<UDreamCitySpotComponent>(Component);
			if (!Spots)
			{
				return;
			}
			TArray<FDreamCitySpot> Laid;
			Spots->LaySpots(Laid);
			const FVector From = Spots->GetComponentLocation();
			for (const FDreamCitySpot& Spot : Laid)
			{
				const FVector Where = Spot.Transform.GetLocation();
				DreamCity::KitEditor::DrawPoint(PDI, Spot.Kind, Where, Spot.Transform.GetUnitAxis(EAxis::X), FVector::UpVector, Spot.Enter, Spot.Width, Spot.Length);
				PDI->DrawLine(From, Where, DreamCity::KitEditor::EnterColor, SDPG_Foreground, 0.5f);
			}
		}
	};

	/** A kit's slot read from the .dck its name resolves to, as a bake would make its points of it. */
	bool ReadKit(const FString& Kit, const FName Slot, FDreamCityInteractionTemplate& Out)
	{
		FString File;
		FString Text;
		if (Kit.IsEmpty() || Slot.IsNone() || !FDreamCityPackages::Default().Resolve(Kit, TEXT(".dck"), File) || !FFileHelper::LoadFileToString(Text, *File))
		{
			return false;
		}
		const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Text, &DreamCity::Project::AssetMeshes());
		const FDreamCityKit* Found = Compiled.Find(Kit);
		const int32 Index = Found ? Found->FindSlot(Slot) : INDEX_NONE;
		if (Index == INDEX_NONE)
		{
			return false;
		}
		const FDreamCityKitSlot& Each = Found->Slots[Index];
		Out = DreamCity::Interaction::TemplateOf(*Found, Each, Each.Mesh.IsEmpty() || !DreamCity::Project::MeshExists(Each.Mesh));
		return !Out.Interaction.Points.IsEmpty();
	}

	FDelegateHandle PostEngineInit;
	bool bRegistered = false;

	void RegisterNow()
	{
		if (GUnrealEd && !bRegistered)
		{
			GUnrealEd->RegisterComponentVisualizer(UDreamCitySpotComponent::StaticClass()->GetFName(), MakeShared<FSpotVisualizer>());
			bRegistered = true;
		}
	}
}

namespace DreamCityEditor
{
	void RegisterSpotVisualizer()
	{
		using namespace DreamCitySpotVisualizerPrivate;
		UDreamCitySpotComponent::ReadKitInEditor = &ReadKit;
		if (GUnrealEd)
		{
			RegisterNow();
		}
		else
		{
			PostEngineInit = FCoreDelegates::GetOnPostEngineInit().AddStatic(&RegisterNow);
		}
	}

	void UnregisterSpotVisualizer()
	{
		using namespace DreamCitySpotVisualizerPrivate;
		UDreamCitySpotComponent::ReadKitInEditor = nullptr;
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInit);
		if (GUnrealEd && bRegistered)
		{
			GUnrealEd->UnregisterComponentVisualizer(UDreamCitySpotComponent::StaticClass()->GetFName());
		}
		bRegistered = false;
	}
}
