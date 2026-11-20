// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStationHandles.h"

#include "ComponentVisualizer.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityReevaluation.h"
#include "DreamCityTrafficDrawingComponent.h"
#include "DreamCityTransit.h"
#include "DreamCityWorldCompile.h"
#include "Editor/UnrealEdEngine.h"
#include "InputCoreTypes.h"
#include "Misc/CoreDelegates.h"
#include "SceneManagement.h"
#include "ScopedTransaction.h"
#include "UnrealEdGlobals.h"

#define LOCTEXT_NAMESPACE "DreamCityStationHandles"

namespace DreamCityStationHandlesPrivate
{
	/** A handle stands this far over its station's deck, cm. */
	constexpr double Over = 400.0;

	/** Muted, as the traffic's lines are: an amber handle, and a paler one picked. */
	const FLinearColor HandleColour(FColor(196, 156, 92));
	const FLinearColor PickedColour(FColor(232, 210, 160));

	struct HDreamCityStationProxy : public HComponentVisProxy
	{
		DECLARE_HIT_PROXY();

		HDreamCityStationProxy(const UActorComponent* InComponent, const int32 InStation)
			: HComponentVisProxy(InComponent, HPP_Wireframe)
			, Station(InStation)
		{
		}

		int32 Station = INDEX_NONE;
	};

	IMPLEMENT_HIT_PROXY(HDreamCityStationProxy, HComponentVisProxy);

	const UDreamCityData* CityOf(const UActorComponent* Component)
	{
		const ADreamCityActor* Actor = Component ? Cast<ADreamCityActor>(Component->GetOwner()) : nullptr;
		return Actor ? Actor->City.Get() : nullptr;
	}

	/** Where a station's handle stands, its middle Along its line or, given none, where it is. */
	bool HandleAt(const FDreamCityTransit& Transit, const int32 Station, const double Along, FVector& OutLocation)
	{
		if (!Transit.Stations.IsValidIndex(Station) || !Transit.Lines.IsValidIndex(Transit.Stations[Station].Line))
		{
			return false;
		}
		const FDreamCityRail& Line = Transit.Lines[Transit.Stations[Station].Line];
		OutLocation = DreamCity::Transit::PointAt(Line, Along >= 0.0 ? Along : Transit.Stations[Station].Along) + FVector(0.0, 0.0, Over);
		return true;
	}

	class FStationVisualizer final : public FComponentVisualizer
	{
	public:
		virtual void DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI) override
		{
			const UDreamCityData* Data = CityOf(Component);
			if (!Data)
			{
				return;
			}
			const FDreamCityTransit& Transit = Data->Transit;
			for (int32 Station = 0; Station < Transit.Stations.Num(); ++Station)
			{
				const bool bPicked = Component == Editing.Get() && Station == Picked;
				FVector Where;
				if (!HandleAt(Transit, Station, bPicked && bDragging ? DragAlong : -1.0, Where))
				{
					continue;
				}
				PDI->SetHitProxy(new HDreamCityStationProxy(Component, Station));
				PDI->DrawPoint(Where, bPicked ? PickedColour : HandleColour, 22.0f, SDPG_Foreground);
				PDI->DrawLine(Where, Where - FVector(0.0, 0.0, Over), bPicked ? PickedColour : HandleColour, SDPG_Foreground, 2.0f);
				PDI->SetHitProxy(nullptr);
			}
		}

		virtual bool VisProxyHandleClick(FEditorViewportClient* ViewportClient, HComponentVisProxy* Proxy, const FViewportClick& Click) override
		{
			if (!Proxy || !Proxy->IsA(HDreamCityStationProxy::StaticGetType()))
			{
				return false;
			}
			Editing = Proxy->Component;
			Picked = static_cast<HDreamCityStationProxy*>(Proxy)->Station;
			bDragging = false;
			return true;
		}

		virtual bool GetWidgetLocation(const FEditorViewportClient* ViewportClient, FVector& OutLocation) const override
		{
			const UDreamCityData* Data = CityOf(Editing.Get());
			return Data && HandleAt(Data->Transit, Picked, bDragging ? DragAlong : -1.0, OutLocation);
		}

		virtual bool HandleInputDelta(FEditorViewportClient* ViewportClient, FViewport* Viewport, FVector& DeltaTranslate, FRotator& DeltaRotate, FVector& DeltaScale) override
		{
			const UDreamCityData* Data = CityOf(Editing.Get());
			FVector Where;
			if (!Data || !HandleAt(Data->Transit, Picked, bDragging ? DragAlong : -1.0, Where))
			{
				return false;
			}
			// Held on its line, as far along it as the drag comes nearest.
			const FDreamCityRail& Line = Data->Transit.Lines[Data->Transit.Stations[Picked].Line];
			DragAlong = DreamCity::Transit::AlongNearest(Line, FVector2D(Where + DeltaTranslate));
			bDragging = true;
			return true;
		}

		virtual bool HandleInputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, FKey Key, EInputEvent Event) override
		{
			if (bDragging && Key == EKeys::LeftMouseButton && Event == IE_Released)
			{
				Commit();
			}
			return false;
		}

		virtual void EndEditing() override
		{
			if (bDragging)
			{
				Commit();
			}
			Editing.Reset();
			Picked = INDEX_NONE;
		}

		virtual UActorComponent* GetEditedComponent() const override
		{
			return const_cast<UActorComponent*>(Editing.Get());
		}

	private:
		/** The drag let go of: the station moved by hand, in one step, and the city made again. */
		void Commit()
		{
			bDragging = false;
			ADreamCityActor* City = Editing.IsValid() ? Cast<ADreamCityActor>(Editing->GetOwner()) : nullptr;
			const UDreamCityData* Data = CityOf(Editing.Get());
			FVector Where;
			if (City && Data && HandleAt(Data->Transit, Picked, DragAlong, Where))
			{
				DreamCityEditor::MoveStation(*City, Picked, Where);
			}
		}

		TWeakObjectPtr<const UActorComponent> Editing;
		int32 Picked = INDEX_NONE;
		bool bDragging = false;
		double DragAlong = 0.0;
	};

	FDelegateHandle PostEngineInit;
	bool bRegistered = false;

	void RegisterNow()
	{
		if (GUnrealEd && !bRegistered)
		{
			GUnrealEd->RegisterComponentVisualizer(UDreamCityTrafficDrawingComponent::StaticClass()->GetFName(), MakeShared<FStationVisualizer>());
			bRegistered = true;
		}
	}
}

namespace DreamCityEditor
{
	double ShareNearest(const FDreamCityTransit& Transit, const int32 Station, const FVector& Point)
	{
		if (!Transit.Stations.IsValidIndex(Station) || !Transit.Lines.IsValidIndex(Transit.Stations[Station].Line))
		{
			return 0.0;
		}
		const FDreamCityRail& Line = Transit.Lines[Transit.Stations[Station].Line];
		const double Length = DreamCity::Transit::LengthOf(Line);
		return Length > 0.0 ? FMath::Clamp(DreamCity::Transit::AlongNearest(Line, FVector2D(Point)) / Length, 0.0, 1.0) : 0.0;
	}

	bool MoveStation(ADreamCityActor& City, const int32 Station, const FVector& Point)
	{
		const UDreamCityData* Data = City.City;
		if (!Data || !Data->Transit.Stations.IsValidIndex(Station))
		{
			return false;
		}
		const FDreamCityStation& Moved = Data->Transit.Stations[Station];
		const double Share = ShareNearest(Data->Transit, Station, Point);
		const FScopedTransaction Transaction(FText::Format(LOCTEXT("MoveStation", "Move Station {0}"), FText::FromName(Moved.Name)));
		UDreamCityOverrides* Overrides = OverridesOf(City);
		if (!Overrides)
		{
			return false;
		}
		Overrides->SetFlags(RF_Transactional);
		Overrides->Modify();
		Overrides->FindOrAddStation(Moved.Id).Share = float(Share);
		Overrides->MarkPackageDirty();
		DreamCity::Reevaluation::MarkDirty(*Overrides);
		return true;
	}

	void RegisterStationHandles()
	{
		using namespace DreamCityStationHandlesPrivate;
		if (GUnrealEd)
		{
			RegisterNow();
		}
		else
		{
			PostEngineInit = FCoreDelegates::GetOnPostEngineInit().AddStatic(&RegisterNow);
		}
	}

	void UnregisterStationHandles()
	{
		using namespace DreamCityStationHandlesPrivate;
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInit);
		if (GUnrealEd && bRegistered)
		{
			GUnrealEd->UnregisterComponentVisualizer(UDreamCityTrafficDrawingComponent::StaticClass()->GetFName());
		}
		bRegistered = false;
	}
}

#undef LOCTEXT_NAMESPACE
