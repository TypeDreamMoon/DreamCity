// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityExpandBuilding.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGDynamicMeshData.h"
#include "Data/PCGPolygon2DData.h"
#include "DreamCityBuildings.h"
#include "DreamCityCityLots.h"
#include "DreamCityData.h"
#include "DreamCityDrawing.h"
#include "DreamCityLotData.h"
#include "DreamCityPieceData.h"
#include "Materials/MaterialInterface.h"
#include "Metadata/PCGMetadata.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGModule.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "DreamCityExpandBuilding"

const FName UDreamCityExpandBuildingSettings::LotsPin = TEXT("Lots");
const FName UDreamCityExpandBuildingSettings::PiecesPin = TEXT("Pieces");
const FName UDreamCityExpandBuildingSettings::PolygonsPin = TEXT("Polygons");

namespace DreamCityExpandBuildingPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;
		TSharedPtr<const FDreamCityExpansion> Expansion;
		TSet<FDreamCityId> Detached;

		/** The input grown next. */
		int32 Next = 0;

		/** The polygons of the lots grown so far, gathered as the bake gathers them; the first material of every mesh a
		 *  polygon may be drawn in, and every material a polygon may be drawn in, found on the game thread. */
		TArray<FDreamCitySurfaceMesh> Polygons;
		TArray<FDreamCityInstanceGroup> NoPieces;
		TUniquePtr<FDreamCityBuildingTarget> Gathered;
		TMap<FString, FString> FirstMaterials;
		TMap<FString, TObjectPtr<UMaterialInterface>> Materials;

		virtual void AddExtraStructReferencedObjects(FReferenceCollector& Collector) override
		{
			for (TPair<FString, TObjectPtr<UMaterialInterface>>& Material : Materials)
			{
				Collector.AddReferencedObject(Material.Value);
			}
		}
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
		DreamCity::WritePieces(Points, Building.Pieces.Num(), [&Building](const int32 Index)
		{
			const FDreamCityPlacedPiece& Piece = Building.Pieces[Index];
			FDreamCityPieceView View;
			View.Mesh = &Piece.Mesh;
			View.Transform = &Piece.Transform;
			View.Instance = Piece.Instance;
			View.Lot = Building.Lot;
			View.Materials = Piece.Materials;
			View.bTinted = Piece.bTinted;
			View.Tint = Piece.Tint;
			View.Grime = Piece.Grime;
			View.Rise = Piece.Rise;
			View.Light = Piece.Light;
			View.Shown = Piece.Shown;
			return View;
		});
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
			// What the polygons may be drawn in, found here so nothing is loaded on a worker: the first material of every mesh
			// a kit or a rule names -- a tiling's cut edge is drawn in its pieces' -- and every material a rule names.
			TSet<FString> Paths;
			const auto AddMesh = [Context, &Paths](const FString& Mesh)
			{
				if (!Mesh.IsEmpty() && !Context->FirstMaterials.Contains(Mesh) && Context->Expansion->MeshExists(Mesh))
				{
					const FString First = DreamCity::FirstMaterialOf(Mesh);
					Context->FirstMaterials.Add(Mesh, First);
					Paths.Add(First);
				}
			};
			for (const FDreamCityKit& Kit : Context->Expansion->Kits)
			{
				for (const FDreamCityKitSlot& Slot : Kit.Slots)
				{
					AddMesh(Slot.Mesh);
				}
			}
			for (const FDreamCityGrammarIR& Grammar : Context->Expansion->Grammars)
			{
				for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
				{
					AddMesh(Rule.Terminal.Asset);
					if (!Rule.Terminal.Material.IsNone())
					{
						Paths.Add(Rule.Terminal.Material.ToString());
					}
				}
			}
			for (const FString& Path : Paths)
			{
				if (!Path.IsEmpty() && !Context->Materials.Contains(Path))
				{
					Context->Materials.Add(Path, LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet));
				}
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

		// A lot at a time, handing control back when the time is up; the polygons gathered as the bake gathers them.
		if (!Context->Gathered)
		{
			Context->Gathered = MakeUnique<FDreamCityBuildingTarget>(Context->Polygons, Context->NoPieces);
			Context->Gathered->KnownMaterials = &Context->FirstMaterials;
		}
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
					for (const FDreamCityGrammarPolygon& Made : Building.Polygons)
					{
						Context->Gathered->AddPolygon(Made);
					}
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
		// The grammars' polygons, every lot's in one dynamic mesh, a section per material.
		if (!Context->Polygons.IsEmpty())
		{
			UPCGDynamicMeshData* Mesh = FPCGContext::NewObject_AnyThread<UPCGDynamicMeshData>(Context);
			TArray<UMaterialInterface*> Materials;
			for (const FDreamCitySurfaceMesh& Surface : Context->Polygons)
			{
				const TObjectPtr<UMaterialInterface>* Found = Context->Materials.Find(DreamCity::SurfaceMaterialPath(Surface));
				Materials.Add(Found ? Found->Get() : nullptr);
			}
			Mesh->Initialize(DreamCityDrawing::MeshOf(Context->Polygons), Materials);
			FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
			Output.Data = Mesh;
			Output.Pin = UDreamCityExpandBuildingSettings::PolygonsPin;
		}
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
	Pins.Emplace(PolygonsPin, EPCGDataType::DynamicMesh);
	return Pins;
}

FPCGElementPtr UDreamCityExpandBuildingSettings::CreateElement() const
{
	return MakeShared<DreamCityExpandBuildingPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
