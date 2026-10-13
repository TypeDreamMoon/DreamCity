// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityExpandBuilding.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPolygon2DData.h"
#include "DreamCityBuildings.h"
#include "DreamCityCityLots.h"
#include "DreamCityData.h"
#include "DreamCityLotData.h"
#include "DreamCityPCGAttributes.h"
#include "Metadata/PCGMetadata.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGModule.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "DreamCityExpandBuilding"

const FName UDreamCityExpandBuildingSettings::LotsPin = TEXT("Lots");
const FName UDreamCityExpandBuildingSettings::PiecesPin = TEXT("Pieces");

namespace DreamCityExpandBuildingPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;
		TSharedPtr<const FDreamCityExpansion> Expansion;
		TSet<FDreamCityId> Detached;

		/** The input grown next. */
		int32 Next = 0;

		/** The polygons the lots grown so far made, which this node does not give out. */
		int32 PolygonsLeftOut = 0;
	};

	class FElement : public IPCGElementWithCustomContext<FContext>
	{
	protected:
		virtual bool PrepareDataInternal(FPCGContext* InContext) const override;
		virtual bool ExecuteInternal(FPCGContext* InContext) const override;

		/** Loading the city's asset happens on the game thread; growing lots on any. */
		virtual bool CanExecuteOnlyOnMainThread(FPCGContext* Context) const override
		{
			return !Context || Context->CurrentPhase == EPCGExecutionPhase::PrepareData;
		}

		/** What it makes depends on the city's asset, which a bake changes under the same path. */
		virtual bool IsCacheable(const UPCGSettings* InSettings) const override
		{
			return false;
		}
	};

	/** One point per piece, at the piece's transform. */
	void WritePieces(UPCGBasePointData& Points, const FDreamCityBuilding& Building)
	{
		using namespace DreamCityPCGAttributes;
		using namespace DreamCity::PieceAttributes;
		Points.SetNumPoints(Building.Pieces.Num());
		TPCGValueRange<FTransform> Transforms = Points.GetTransformValueRange();
		TPCGValueRange<int64> Entries = Points.GetMetadataEntryValueRange();
		UPCGMetadata* Metadata = Points.MutableMetadata();
		FPCGMetadataDomain& Domain = *Metadata->GetMetadataDomain(PCGMetadataDomainID::Elements);
		FPCGMetadataAttribute<FSoftObjectPath>* Meshes = Domain.CreateAttribute<FSoftObjectPath>(Mesh, FSoftObjectPath(), false, false);
		FPCGMetadataAttribute<int64>* Instances = Domain.CreateAttribute<int64>(InstanceId, 0, false, false);
		FPCGMetadataAttribute<int64>* Lots = Domain.CreateAttribute<int64>(LotId, 0, false, false);
		FPCGMetadataAttribute<FVector>* Tints = Domain.CreateAttribute<FVector>(Tint, FVector::OneVector, false, false);
		TArray<FPCGMetadataAttribute<FSoftObjectPath>*> Materials;
		int32 Slots = MinimumMaterialAttributes;
		for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
		{
			Slots = FMath::Max(Slots, Piece.Materials.Num());
		}
		while (Materials.Num() < Slots)
		{
			Materials.Add(Domain.CreateAttribute<FSoftObjectPath>(MaterialAttribute(Materials.Num()), FSoftObjectPath(), false, false));
		}
		TMap<FString, FSoftObjectPath> PathOf;
		const auto Find = [&PathOf](const FString& Object) -> const FSoftObjectPath&
		{
			const FSoftObjectPath* Path = PathOf.Find(Object);
			return Path ? *Path : PathOf.Add(Object, FSoftObjectPath(Object));
		};
		for (int32 Index = 0; Index < Building.Pieces.Num(); ++Index)
		{
			const FDreamCityPlacedPiece& Piece = Building.Pieces[Index];
			Transforms[Index] = Piece.Transform;
			Entries[Index] = Metadata->AddEntry();
			Meshes->SetValue(Entries[Index], Find(DreamCity::MeshObjectPath(Piece.Mesh)));
			for (int32 Slot = 0; Slot < Piece.Materials.Num(); ++Slot)
			{
				if (!Piece.Materials[Slot].IsEmpty())
				{
					Materials[Slot]->SetValue(Entries[Index], Find(DreamCity::ObjectPathOf(Piece.Materials[Slot])));
				}
			}
			Instances->SetValue(Entries[Index], Bits(Piece.Instance));
			Lots->SetValue(Entries[Index], Bits(Building.Lot));
			if (Piece.bTinted)
			{
				Tints->SetValue(Entries[Index], FVector(Piece.Tint.R, Piece.Tint.G, Piece.Tint.B));
			}
		}
	}

	bool FElement::PrepareDataInternal(FPCGContext* InContext) const
	{
		FContext* Context = static_cast<FContext*>(InContext);
		const UDreamCityExpandBuildingSettings* Settings = Context->GetInputSettings<UDreamCityExpandBuildingSettings>();
		check(Settings);
		if (!Context->WasLoadRequested() && !Settings->City.IsNull())
		{
			if (!Context->RequestResourceLoad(Context, { Settings->City.ToSoftObjectPath() }, !Settings->bSynchronousLoad))
			{
				return false;
			}
		}
		// A whole execution, including later time slices, grows from one revision. These values contain no UObject
		// references and stay owned by the context while a source write replaces the shared asset's arrays. Every
		// execution of the same revision shares one copy of the expansion.
		if (const UDreamCityData* City = Settings->City.Get())
		{
			Context->bHasCity = true;
			Context->Expansion = City->GetExpansionSnapshot();
			// City Lots took its lots from the asset as it was then; the grammars grown from now are of the asset as it is
			// now. A bake between the two makes new grammars of old lots, which a new execution corrects.
			for (const FPCGTaggedData& Input : Context->InputData.GetInputsByPin(UDreamCityExpandBuildingSettings::LotsPin))
			{
				int32 Revision = INDEX_NONE;
				FString Path;
				if (DreamCity::RevisionOfTags(Input.Tags, Revision, Path) && Revision != City->Revision && Path == City->GetPathName())
				{
					PCGE_LOG(Warning, GraphAndLog, FText::Format(LOCTEXT("BakedAgain", "The city was baked again while the graph ran: the lots are of bake {0}, the grammars of bake {1}. Generate again to grow the lots with the grammars they were baked with."),
						FText::AsNumber(Revision), FText::AsNumber(City->Revision)));
					break;
				}
			}
			for (const FDreamCityDetachedLot& Lot : City->Detached)
			{
				Context->Detached.Add(Lot.Lot);
			}
		}
		return true;
	}

	bool FElement::ExecuteInternal(FPCGContext* InContext) const
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCityExpandBuildingElement::Execute);
		FContext* Context = static_cast<FContext*>(InContext);
		if (!Context->bHasCity)
		{
			PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoCity", "No city's asset to grow the lots from."));
			return true;
		}
		if (Context->Expansion->IsEmpty())
		{
			PCGE_LOG(Warning, GraphAndLog, LOCTEXT("NoGrammars", "The city's asset keeps no grammars: bake it again."));
		}

		// A lot at a time, handing control back when the time is up.
		const TArray<FPCGTaggedData> Inputs = Context->InputData.GetInputsByPin(UDreamCityExpandBuildingSettings::LotsPin);
		while (Context->Next < Inputs.Num())
		{
			const FPCGTaggedData& Input = Inputs[Context->Next++];
			UPCGBasePointData* Points = FPCGContext::NewPointData_AnyThread(Context);
			const UPCGPolygon2DData* Polygon = Cast<UPCGPolygon2DData>(Input.Data);
			FDreamCityLot Lot;
			FString Error;
			if (Polygon && DreamCity::PolygonToLot(*Polygon, Lot, &Error))
			{
				if (!Context->Detached.Contains(Lot.Id))
				{
					const FDreamCityBuilding Building = DreamCity::GrowBuilding(Lot, *Context->Expansion);
					WritePieces(*Points, Building);
					Context->PolygonsLeftOut += Building.Polygons.Num();
				}
			}
			else
			{
				PCGE_LOG(Warning, GraphAndLog, FText::Format(LOCTEXT("NotALot", "An input is not a lot: {0}"), FText::FromString(Polygon ? Error : TEXT("it is not a polygon."))));
			}
			FPCGTaggedData& Output = Context->OutputData.TaggedData.Add_GetRef(Input);
			Output.Data = Points;
			Output.Pin = UDreamCityExpandBuildingSettings::PiecesPin;
			if (Context->Next < Inputs.Num() && Context->ShouldStop())
			{
				return false;
			}
		}
		// The grammars' polygons -- a poly(), a roof -- are drawn by the runtime component and the bake, not given here:
		// said on the node in the graph editor, not in the log, which a game streaming many cells would fill.
#if WITH_EDITOR
		if (Context->PolygonsLeftOut > 0)
		{
			Context->LogVisual(ELogVerbosity::Warning, FText::Format(LOCTEXT("PolygonsLeftOut", "The lots' grammars made {0} polygons (poly(), roofs), which Expand Building does not give out: it gives the pieces only. Grow the city with a Dream City Runtime component, or bake it, to have them drawn."),
				FText::AsNumber(Context->PolygonsLeftOut)));
		}
#endif
		return true;
	}
}

#if WITH_EDITOR
FText UDreamCityExpandBuildingSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "Expand Building");
}

FText UDreamCityExpandBuildingSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "Grows Dream City lots into their kit pieces, from the grammars and kits a city's asset keeps, exactly as the bake grew them.");
}
#endif

TArray<FPCGPinProperties> UDreamCityExpandBuildingSettings::InputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace_GetRef(LotsPin, EPCGDataType::Polygon2D).SetRequiredPin();
	return Pins;
}

TArray<FPCGPinProperties> UDreamCityExpandBuildingSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PiecesPin, EPCGDataType::Point);
	return Pins;
}

FPCGElementPtr UDreamCityExpandBuildingSettings::CreateElement() const
{
	return MakeShared<DreamCityExpandBuildingPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
