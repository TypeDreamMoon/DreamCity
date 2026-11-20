// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySpawnDecals.h"

#include "Components/DynamicMeshComponent.h"
#include "Data/PCGDynamicMeshData.h"
#include "DreamCityDrawing.h"
#include "GameFramework/Actor.h"
#include "Helpers/PCGHelpers.h"
#include "Materials/MaterialInterface.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGManagedResource.h"
#include "PCGPin.h"
#include "UDynamicMesh.h"

#define LOCTEXT_NAMESPACE "DreamCitySpawnDecals"

namespace DreamCitySpawnDecalsPrivate
{
	class FElement : public IPCGElement
	{
	protected:
		virtual bool ExecuteInternal(FPCGContext* Context) const override
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCitySpawnDecalsElement::Execute);
			const UDreamCitySpawnDecalsSettings* Settings = Context->GetInputSettings<UDreamCitySpawnDecalsSettings>();
			check(Settings);
			AActor* Target = Settings->TargetActor.IsValid() ? Settings->TargetActor.Get() : Context->GetTypedExecutionTarget<AActor>();
			UPCGComponent* Source = Cast<UPCGComponent>(Context->ExecutionSource.Get());
			if (!Target || !Source)
			{
				PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoTarget", "No actor to draw the decals on."));
				return true;
			}
			for (const FPCGTaggedData& Input : Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
			{
				const UPCGDynamicMeshData* Data = Cast<UPCGDynamicMeshData>(Input.Data);
				if (!Data || !Data->GetDynamicMesh())
				{
					PCGE_LOG(Warning, GraphAndLog, LOCTEXT("NotAMesh", "Only dynamic meshes are drawn as decals."));
					continue;
				}

				// Kept by the PCG component, as Spawn Dynamic Mesh keeps what it draws: taken away when it generates again.
				UPCGManagedComponent* Kept = FPCGContext::NewObject_AnyThread<UPCGManagedComponent>(Context, Source);
				Source->AddToManagedResources(Kept);
#if WITH_EDITOR
				Kept->ChangeTransientState(Source->GetEditingMode());
#endif
				UDynamicMeshComponent* Component = FPCGContext::NewObject_AnyThread<UDynamicMeshComponent>(Context, Target);
				if (Source->GetEditingMode() == EPCGEditorDirtyMode::Preview)
				{
					Component->SetFlags(RF_Transient);
				}
				DreamCityDrawing::DrawAsDecals(*Component);
				DreamCityDrawing::SetMesh(*Component, UE::Geometry::FDynamicMesh3(Data->GetDynamicMesh()->GetMeshRef()));
				TArray<UMaterialInterface*> Materials;
				for (const TObjectPtr<UMaterialInterface>& Material : Data->GetMaterials())
				{
					Materials.Add(Material.Get());
				}
				Component->ConfigureMaterialSet(Materials);
				Component->SetTwoSided(true);
				Component->RegisterComponent();
				Target->AddInstanceComponent(Component);
				if (Target->GetRootComponent())
				{
					Component->AttachToComponent(Target->GetRootComponent(), FAttachmentTransformRules(EAttachmentRule::KeepRelative, EAttachmentRule::KeepWorld, EAttachmentRule::KeepWorld, false));
				}
				Kept->GeneratedComponent = Component;
				Component->ComponentTags.AddUnique(Source->GetFName());
				Component->ComponentTags.AddUnique(PCGHelpers::DefaultPCGTag);
				for (const FString& Tag : Input.Tags)
				{
					Component->ComponentTags.AddUnique(*Tag);
				}
				Context->OutputData.TaggedData.Add(Input);
			}
			return true;
		}

		/** It makes components. */
		virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override
		{
			return true;
		}

		/** What it makes lives in the world, not in its output. */
		virtual bool IsCacheable(const UPCGSettings* InSettings) const override
		{
			return false;
		}
	};
}

#if WITH_EDITOR
FText UDreamCitySpawnDecalsSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "Spawn Decals");
}

FText UDreamCitySpawnDecalsSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "Draws each dynamic mesh it is given -- a Dream City's paint, City Surfaces' Decals -- as a decal is drawn: nothing collides with it, it casts no shadow, and neither traced rays nor distance fields know it is there.");
}
#endif

TArray<FPCGPinProperties> UDreamCitySpawnDecalsSettings::InputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PCGPinConstants::DefaultInputLabel, EPCGDataType::DynamicMesh);
	return Pins;
}

TArray<FPCGPinProperties> UDreamCitySpawnDecalsSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PCGPinConstants::DefaultOutputLabel, EPCGDataType::DynamicMesh);
	return Pins;
}

FPCGElementPtr UDreamCitySpawnDecalsSettings::CreateElement() const
{
	return MakeShared<DreamCitySpawnDecalsPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
