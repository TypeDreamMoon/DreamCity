// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreetPieces.h"

#include "Async/PCGAsyncLoadingContext.h"
#include "Data/PCGBasePointData.h"
#include "DreamCityPieceData.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGGraphExecutionStateInterface.h"
#include "PCGModule.h"
#include "PCGPin.h"

#define LOCTEXT_NAMESPACE "DreamCityStreetPieces"

const FName UDreamCityStreetPiecesSettings::PiecesPin = TEXT("Pieces");

namespace DreamCityStreetPiecesPrivate
{
	struct FContext : public FPCGContext, public IPCGAsyncLoadingContext
	{
		bool bHasCity = false;

		/** The pieces taken, owned by the context: no pointers into the mutable asset. */
		TArray<FDreamCityInstanceGroup> Groups;
	};

	class FElement : public IPCGElementWithCustomContext<FContext>
	{
	protected:
		virtual bool PrepareDataInternal(FPCGContext* InContext) const override
		{
			FContext* Context = static_cast<FContext*>(InContext);
			const UDreamCityStreetPiecesSettings* Settings = Context->GetInputSettings<UDreamCityStreetPiecesSettings>();
			check(Settings);
			if (!Context->WasLoadRequested() && !Settings->City.IsNull())
			{
				if (!Context->RequestResourceLoad(Context, { Settings->City.ToSoftObjectPath() }, !Settings->bSynchronousLoad))
				{
					return false;
				}
			}
			// The editor can bake the shared asset again while Execute runs on a worker: the pieces are taken here, on the
			// game thread.
			if (const UDreamCityData* City = Settings->City.Get())
			{
				Context->bHasCity = true;
				FBox Bounds(ForceInit);
				if (Settings->bInBounds && Context->ExecutionSource.IsValid())
				{
					Bounds = Context->ExecutionSource->GetExecutionState().GetBounds();
				}
				Context->Groups = DreamCity::StreetPiecesInBounds(*City, Bounds);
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
		TRACE_CPUPROFILER_EVENT_SCOPE(FDreamCityStreetPiecesElement::Execute);
		FContext* Context = static_cast<FContext*>(InContext);
		if (!Context->bHasCity)
		{
			PCGE_LOG(Error, GraphAndLog, LOCTEXT("NoCity", "No city's asset to take the street pieces from."));
			return true;
		}

		// A point per piece, group after group in the asset's order.
		TArray<TPair<int32, int32>> Pieces;
		for (int32 Group = 0; Group < Context->Groups.Num(); ++Group)
		{
			for (int32 Index = 0; Index < Context->Groups[Group].Transforms.Num(); ++Index)
			{
				Pieces.Emplace(Group, Index);
			}
		}
		if (Pieces.IsEmpty())
		{
			return true;
		}
		UPCGBasePointData* Points = FPCGContext::NewPointData_AnyThread(Context);
		DreamCity::WritePieces(*Points, Pieces.Num(), [Context, &Pieces](const int32 Point)
		{
			const FDreamCityInstanceGroup& Group = Context->Groups[Pieces[Point].Key];
			const int32 Index = Pieces[Point].Value;
			FDreamCityPieceView View;
			View.Mesh = &Group.Mesh;
			View.Transform = &Group.Transforms[Index];
			View.Instance = Group.Instances.IsValidIndex(Index) ? Group.Instances[Index] : FDreamCityId();
			View.Lot = Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId();
			View.Materials = Group.Materials;
			View.bTinted = Group.Tints.IsValidIndex(Index);
			if (View.bTinted)
			{
				View.Tint = FLinearColor(Group.Tints[Index].X, Group.Tints[Index].Y, Group.Tints[Index].Z);
			}
			if (Group.Grimes.IsValidIndex(Index))
			{
				View.Grime = Group.Grimes[Index].X;
				View.Rise = Group.Grimes[Index].Y;
			}
			if (Group.Lights.IsValidIndex(Index))
			{
				View.Light = Group.Lights[Index];
			}
			View.Shown = Group.Shown;
			return View;
		});
		FPCGTaggedData& Output = Context->OutputData.TaggedData.Emplace_GetRef();
		Output.Data = Points;
		Output.Pin = UDreamCityStreetPiecesSettings::PiecesPin;
		return true;
	}
}

namespace DreamCity
{
	TArray<FDreamCityInstanceGroup> StreetPiecesInBounds(const UDreamCityData& City, const FBox& Bounds)
	{
		const bool bEverywhere = !Bounds.IsValid || Bounds.GetSize().X <= 0 || Bounds.GetSize().Y <= 0;
		TArray<FDreamCityInstanceGroup> Taken;
		for (const FDreamCityInstanceGroup& Group : City.StreetPieces)
		{
			FDreamCityInstanceGroup* Into = nullptr;
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				const FVector Origin = Group.Transforms[Index].GetLocation();
				if (!bEverywhere && !(Origin.X >= Bounds.Min.X && Origin.X < Bounds.Max.X && Origin.Y >= Bounds.Min.Y && Origin.Y < Bounds.Max.Y))
				{
					continue;
				}
				if (!Into)
				{
					Into = &Taken.AddDefaulted_GetRef();
					Into->Mesh = Group.Mesh;
					Into->Materials = Group.Materials;
					Into->bDecal = Group.bDecal;
					Into->Shown = Group.Shown;
					Into->Rounds = Group.Rounds;
					Into->Collision = Group.Collision;
				}
				Into->Transforms.Add(Group.Transforms[Index]);
				if (Group.Instances.IsValidIndex(Index))
				{
					Into->Instances.Add(Group.Instances[Index]);
				}
				if (Group.Lots.IsValidIndex(Index))
				{
					Into->Lots.Add(Group.Lots[Index]);
				}
				if (!Group.Tints.IsEmpty())
				{
					Into->Tints.Add(Group.Tints.IsValidIndex(Index) ? Group.Tints[Index] : FVector3f::OneVector);
				}
				if (!Group.Grimes.IsEmpty())
				{
					Into->Grimes.Add(Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index] : FVector2f::ZeroVector);
				}
				if (!Group.Lights.IsEmpty())
				{
					Into->Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
				}
			}
		}
		return Taken;
	}
}

#if WITH_EDITOR
FText UDreamCityStreetPiecesSettings::GetDefaultNodeTitle() const
{
	return LOCTEXT("NodeTitle", "City Street Pieces");
}

FText UDreamCityStreetPiecesSettings::GetNodeTooltipText() const
{
	return LOCTEXT("NodeTooltip", "A Dream City's street pieces out of its asset -- what its street profiles placed along the roads -- those in the bounds the graph runs in, as the points Expand Building gives a lot's pieces as.");
}
#endif

TArray<FPCGPinProperties> UDreamCityStreetPiecesSettings::InputPinProperties() const
{
	return {};
}

TArray<FPCGPinProperties> UDreamCityStreetPiecesSettings::OutputPinProperties() const
{
	TArray<FPCGPinProperties> Pins;
	Pins.Emplace(PiecesPin, EPCGDataType::Point);
	return Pins;
}

FPCGElementPtr UDreamCityStreetPiecesSettings::CreateElement() const
{
	return MakeShared<DreamCityStreetPiecesPrivate::FElement>();
}

#undef LOCTEXT_NAMESPACE
