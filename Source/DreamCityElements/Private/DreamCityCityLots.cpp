// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCityLots.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGPolygon2DData.h"
#include "DreamCityData.h"
#include "DreamCityLotData.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGGraphExecutionStateInterface.h"
#include "PCGModule.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "DreamCityCityLots"

const FName UDreamCityCityLotsSettings::LotsPin = TEXT("Lots");

namespace DreamCityCityLotsPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;
		TArray<FDreamCityLot> Lots;

		/** The tag the lots are handed on with: the asset's bake they were taken from. */
		FString Revision;
	};

	class FElement : public IPCGElementWithCustomContext<FContext>
	{
	protected:
		virtual bool PrepareDataInternal(FPCGContext* InContext) const override
		{
			FContext* Context = static_cast<FContext*>(InContext);
			const UDreamCityCityLotsSettings* Settings = Context->GetInputSettings<UDreamCityCityLotsSettings>();
			check(Settings);
			if (!Context->WasLoadRequested() && !Settings->City.IsNull())
			{
				if (!Context->RequestResourceLoad(Context, { Settings->City.ToSoftObjectPath() }, !Settings->bSynchronousLoad))
				{
					return false;
				}
			}
			// The editor can rebake the shared asset while Execute runs on a worker. Freeze the selected lots here,
			// on the game thread; the context holds values only, with no pointers into the mutable asset.
			if (const UDreamCityData* City = Settings->City.Get())
			{
				Context->bHasCity = true;
				Context->Revision = DreamCity::RevisionTag(*City);
				FBox Bounds(ForceInit);
				if (Settings->bInBounds && Context->ExecutionSource.IsValid())
				{
					Bounds = Context->ExecutionSource->GetExecutionState().GetBounds();
				}
				for (const int32 Index : DreamCity::LotsInBounds(*City, Bounds))
				{
					Context->Lots.Add(City->Lots[Index]);
				}
			}
			return true;
		}

		virtual bool ExecuteInternal(FPCGContext* InContext) const override;

		/** Loading the city's asset happens on the game thread; the rest on any. */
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
		TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCityCityLotsElement::Execute);
		FContext* Context = static_cast<FContext*>(InContext);
		if (!Context->bHasCity)
		{
			PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoCity", "No city's asset to take the lots from."));
			return true;
		}

		for (const FDreamCityLot& Lot : Context->Lots)
		{
			FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
			Output.Data = DreamCity::LotToPolygon(Lot, Context);
			Output.Pin = UDreamCityCityLotsSettings::LotsPin;
			Output.Tags.Add(Context->Revision);
		}
		return true;
	}
}

namespace DreamCity
{
	namespace
	{
		const TCHAR* const RevisionPrefix = TEXT("DC/Revision=");
	}

	FString RevisionTag(const UDreamCityData& City)
	{
		return FString::Printf(TEXT("%s%d %s"), RevisionPrefix, City.Revision, *City.GetPathName());
	}

	bool RevisionOfTags(const TSet<FString>& Tags, int32& OutRevision, FString& OutCity)
	{
		for (const FString& Tag : Tags)
		{
			if (!Tag.StartsWith(RevisionPrefix, ESearchCase::CaseSensitive))
			{
				continue;
			}
			FString Number;
			if (Tag.RightChop(FCString::Strlen(RevisionPrefix)).Split(TEXT(" "), &Number, &OutCity) && Number.IsNumeric())
			{
				OutRevision = FCString::Atoi(*Number);
				return true;
			}
		}
		return false;
	}

	TArray<int32> LotsInBounds(const UDreamCityData& City, const FBox& Bounds)
	{
		const bool bEverywhere = !Bounds.IsValid || Bounds.GetSize().X <= 0 || Bounds.GetSize().Y <= 0;
		TArray<int32> Lots;
		for (int32 Index = 0; Index < City.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = City.Lots[Index];
			if (Lot.Polygon.IsEmpty() || City.IsDetached(Lot.Id))
			{
				continue;
			}
			FVector2D Centre = FVector2D::ZeroVector;
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Centre += Corner;
			}
			Centre /= Lot.Polygon.Num();
			if (bEverywhere || (Centre.X >= Bounds.Min.X && Centre.X < Bounds.Max.X && Centre.Y >= Bounds.Min.Y && Centre.Y < Bounds.Max.Y))
			{
				Lots.Add(Index);
			}
		}
		return Lots;
	}
}

#if WITH_EDITOR
FText UDreamCityCityLotsSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "City Lots");
}

FText UDreamCityCityLotsSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "A Dream City's lots out of its asset: those in the bounds the graph runs in -- a partition's cell -- as Polygon2D data, for Expand Building.");
}
#endif

TArray<FPCGPinProperties> UDreamCityCityLotsSettings::InputPinProperties() const
{
	return {};
}

TArray<FPCGPinProperties> UDreamCityCityLotsSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(LotsPin, EPCGDataType::Polygon2D);
	return Pins;
}

FPCGElementPtr UDreamCityCityLotsSettings::CreateElement() const
{
	return MakeShared<DreamCityCityLotsPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
