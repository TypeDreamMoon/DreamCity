// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityEnvironmentPCG.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGSpatialData.h"
#include "DreamCityData.h"
#include "Metadata/PCGMetadata.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "DreamCityEnvironmentPCG"

const FName UDreamCityEnvironmentSettings::OccupancyAttribute = TEXT("CityOccupancy");
const FName UDreamCityEnvironmentSettings::DistanceAttribute = TEXT("CityDistance");
const FName UDreamCityEnvironmentSettings::EdgeDistanceAttribute = TEXT("CityEdgeDistance");
const FName UDreamCityEnvironmentSettings::GroundHeightAttribute = TEXT("CityGroundHeight");

namespace DreamCityEnvironmentPCGPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;

		/** The city's environment, owned by the context: no pointers into the mutable asset. */
		FDreamCityEnvironment Environment;
	};

	class FElement : public IPCGElementWithCustomContext<FContext>
	{
	protected:
		virtual bool PrepareDataInternal(FPCGContext* InContext) const override
		{
			FContext* Context = static_cast<FContext*>(InContext);
			const UDreamCityEnvironmentSettings* Settings = Context->GetInputSettings<UDreamCityEnvironmentSettings>();
			check(Settings);
			if (!Context->WasLoadRequested() && !Settings->City.IsNull())
			{
				if (!Context->RequestResourceLoad(Context, { Settings->City.ToSoftObjectPath() }, !Settings->bSynchronousLoad))
				{
					return false;
				}
			}
			// The editor can bake the shared asset again while Execute runs on a worker: the environment is taken here, on the
			// game thread.
			if (const UDreamCityData* City = Settings->City.Get())
			{
				Context->bHasCity = City->Environment.IsSet();
				Context->Environment = City->Environment;
			}
			return true;
		}

		virtual bool ExecuteInternal(FPCGContext* InContext) const override;

		virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override
		{
			return !Context || Context->CurrentPhase == EPCGExecutionPhase::PrepareData;
		}

		/** What it gives depends on the city's asset, which a bake changes under the same path. */
		virtual bool IsCacheable(const UPCGSettings* InSettings) const override
		{
			return false;
		}
	};

	bool FElement::ExecuteInternal(FPCGContext* InContext) const
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCityEnvironmentElement::Execute);
		FContext* Context = static_cast<FContext*>(InContext);
		const UDreamCityEnvironmentSettings* Settings = Context->GetInputSettings<UDreamCityEnvironmentSettings>();
		check(Settings);
		if (!Context->bHasCity)
		{
			PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoCity", "No city's asset with an environment: bake the city again."));
			return true;
		}
		for (const FPCGTaggedData& Input : Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
		{
			const UPCGSpatialData* Spatial = Cast<UPCGSpatialData>(Input.Data);
			const UPCGBasePointData* In = Spatial ? Spatial->ToBasePointData(Context) : nullptr;
			if (!In)
			{
				PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoPoints", "The input is no points."));
				continue;
			}
			UPCGBasePointData* Out = FPCGContext::NewPointData_AnyThread(Context);
			FPCGInitializeFromDataParams Initialize(In);
			// Some points may go.
			Initialize.bInheritSpatialData = false;
			Out->InitializeFromDataWithParams(Initialize);
			Out->SetNumPoints(In->GetNumPoints(), /*bInitializeValues=*/false);
			Out->AllocateProperties(In->GetAllocatedProperties() | EPCGPointNativeProperties::Transform | EPCGPointNativeProperties::Density | EPCGPointNativeProperties::MetadataEntry);
			Out->CopyUnallocatedPropertiesFrom(In);

			UPCGMetadata* Metadata = Out->MutableMetadata();
			FPCGMetadataAttribute<float>* Occupancy = Metadata->FindOrCreateAttribute<float>(UDreamCityEnvironmentSettings::OccupancyAttribute, 0.0f, true, true);
			FPCGMetadataAttribute<float>* Distance = Metadata->FindOrCreateAttribute<float>(UDreamCityEnvironmentSettings::DistanceAttribute, 0.0f, true, true);
			FPCGMetadataAttribute<float>* EdgeDistance = Metadata->FindOrCreateAttribute<float>(UDreamCityEnvironmentSettings::EdgeDistanceAttribute, 0.0f, true, true);
			FPCGMetadataAttribute<float>* GroundHeight = Metadata->FindOrCreateAttribute<float>(UDreamCityEnvironmentSettings::GroundHeightAttribute, 0.0f, true, true);

			const FConstPCGPointValueRanges Read(In);
			FPCGPointValueRanges Write(Out, /*bAllocate=*/false);
			int32 Written = 0;
			for (int32 Index = 0; Index < In->GetNumPoints(); ++Index)
			{
				const FTransform& Transform = Read.TransformRange[Index];
				const FDreamCityEnvironmentSample Here = Context->Environment.Sample(FVector2D(Transform.GetLocation()));
				if (Settings->bRemoveOnBuilt && Here.Occupancy > Settings->BuiltShare)
				{
					continue;
				}
				if (Here.DistanceToBuilt < Settings->Clearance)
				{
					continue;
				}
				float Thinning = 1.0f;
				if (Settings->ThinOut > 0.0f)
				{
					Thinning = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp((Here.DistanceToBuilt - Settings->Clearance) / Settings->ThinOut, 0.0f, 1.0f));
					if (Thinning <= 0.0f)
					{
						continue;
					}
				}
				Write.SetFromValueRanges(Written, Read, Index);
				Write.DensityRange[Written] = Read.DensityRange[Index] * Thinning;
				if (Settings->bOnCityGround && Here.bGround)
				{
					FTransform Placed = Transform;
					Placed.SetLocation(FVector(Transform.GetLocation().X, Transform.GetLocation().Y, Here.GroundHeight));
					Write.TransformRange[Written] = Placed;
				}
				Metadata->InitializeOnSet(Write.MetadataEntryRange[Written]);
				const PCGMetadataEntryKey Entry = Write.MetadataEntryRange[Written];
				Occupancy->SetValue(Entry, Here.Occupancy);
				Distance->SetValue(Entry, Here.DistanceToBuilt);
				EdgeDistance->SetValue(Entry, Here.DistanceToEdge);
				GroundHeight->SetValue(Entry, Here.bGround ? Here.GroundHeight : 0.0f);
				++Written;
			}
			Out->SetNumPoints(Written);
			FPCGTaggedData& Output = Context->OutputData.TaggedData.Add_GetRef(Input);
			Output.Data = Out;
			Output.Pin = PCGPinConstants::DefaultOutputLabel;
		}
		return true;
	}
}

#if WITH_EDITOR
FText UDreamCityEnvironmentSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "City Environment");
}

FText UDreamCityEnvironmentSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "Gives each point what a Dream City is where it stands -- how built, how far from what is built and from the city's edge, how high its ground -- and removes, thins out or sets on the ground what grows round the city.");
}
#endif

TArray<FPCGPinProperties> UDreamCityEnvironmentSettings::InputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PCGPinConstants::DefaultInputLabel, EPCGDataType::Point);
	return Pins;
}

TArray<FPCGPinProperties> UDreamCityEnvironmentSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PCGPinConstants::DefaultOutputLabel, EPCGDataType::Point);
	return Pins;
}

FPCGElementPtr UDreamCityEnvironmentSettings::CreateElement() const
{
	return MakeShared<DreamCityEnvironmentPCGPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
