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

	/** A point of a kept small road. */
	struct HDreamCityKeptPointProxy : public HComponentVisProxy
	{
		DECLARE_HIT_PROXY();

		HDreamCityKeptPointProxy(const UActorComponent* InComponent, const int32 InStreet, const int32 InPoint)
			: HComponentVisProxy(InComponent, HPP_Wireframe)
			, Street(InStreet)
			, Point(InPoint)
		{
		}

		int32 Street = INDEX_NONE;
		int32 Point = INDEX_NONE;
	};

	IMPLEMENT_HIT_PROXY(HDreamCityKeptPointProxy, HComponentVisProxy);

	/** How far from the view kept roads' points are handles, cm; and how high over the street they stand. */
	constexpr double KeptReach = 50000.0;
	constexpr double KeptOver = 150.0;

	/** A paler, greener handle for a small road's point, as the paint's: muted. */
	const FLinearColor KeptColour(FColor(132, 168, 120));

	const UDreamCityOverrides* OverridesOf(const UActorComponent* Component)
	{
		const ADreamCityActor* Actor = Component ? Cast<ADreamCityActor>(Component->GetOwner()) : nullptr;
		return Actor ? Actor->Overrides.Get() : nullptr;
	}

	/** How high the street is near a point in plan: the nearest point of the city's network, else its actor's height. */
	double StreetHeight(const UDreamCityData& Data, const FVector2D& Point, const double Otherwise)
	{
		double Best = 3000.0 * 3000.0;
		double Height = Otherwise;
		for (const FDreamCitySubEdge& Edge : Data.Network.SubEdges)
		{
			for (const FVector& Each : Edge.Points)
			{
				const double Distance = FVector2D::DistSquared(FVector2D(Each), Point);
				if (Distance < Best)
				{
					Best = Distance;
					Height = Each.Z;
				}
			}
		}
		return Height;
	}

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
			// The kept small roads' points near the view, each at the height of the street there, once a revision.
			if (const UDreamCityOverrides* Overrides = OverridesOf(Component); Overrides && View)
			{
				if (HeightsFor != Data || HeightsRevision != Data->Revision || Heights.Num() != Overrides->KeptStreets.Num())
				{
					HeightsFor = Data;
					HeightsRevision = Data->Revision;
					Heights.Reset();
					const double Otherwise = Component->GetOwner()->GetActorLocation().Z;
					for (const FDreamCityKeptStreet& Street : Overrides->KeptStreets)
					{
						TArray<double>& Each = Heights.AddDefaulted_GetRef();
						for (const FVector2D& Point : Street.Points)
						{
							Each.Add(StreetHeight(*Data, Point, Otherwise));
						}
					}
				}
				const FVector2D Eye(View->ViewMatrices.GetViewOrigin());
				for (int32 Street = 0; Street < Overrides->KeptStreets.Num(); ++Street)
				{
					const TArray<FVector2D>& Points = Overrides->KeptStreets[Street].Points;
					for (int32 Point = 0; Point < Points.Num() && Heights.IsValidIndex(Street) && Heights[Street].IsValidIndex(Point); ++Point)
					{
						const bool bPicked = Component == Editing.Get() && Street == PickedStreet && Point == PickedPoint;
						const FVector2D Plan = bPicked && bDragging ? DragTo : Points[Point];
						if (FVector2D::DistSquared(Plan, Eye) > KeptReach * KeptReach)
						{
							continue;
						}
						const FVector Where(Plan, Heights[Street][Point] + KeptOver);
						PDI->SetHitProxy(new HDreamCityKeptPointProxy(Component, Street, Point));
						PDI->DrawPoint(Where, bPicked ? PickedColour : KeptColour, 14.0f, SDPG_Foreground);
						PDI->SetHitProxy(nullptr);
					}
				}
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
			if (Proxy && Proxy->IsA(HDreamCityKeptPointProxy::StaticGetType()))
			{
				const HDreamCityKeptPointProxy* Kept = static_cast<HDreamCityKeptPointProxy*>(Proxy);
				Editing = Proxy->Component;
				Picked = INDEX_NONE;
				PickedStreet = Kept->Street;
				PickedPoint = Kept->Point;
				bDragging = false;
				return true;
			}
			if (!Proxy || !Proxy->IsA(HDreamCityStationProxy::StaticGetType()))
			{
				return false;
			}
			Editing = Proxy->Component;
			Picked = static_cast<HDreamCityStationProxy*>(Proxy)->Station;
			PickedStreet = INDEX_NONE;
			PickedPoint = INDEX_NONE;
			bDragging = false;
			return true;
		}

		/** Where the picked kept point's handle stands. */
		bool KeptHandleAt(FVector& OutLocation) const
		{
			const UDreamCityOverrides* Overrides = OverridesOf(Editing.Get());
			if (!Overrides || !Overrides->KeptStreets.IsValidIndex(PickedStreet) || !Overrides->KeptStreets[PickedStreet].Points.IsValidIndex(PickedPoint)
				|| !Heights.IsValidIndex(PickedStreet) || !Heights[PickedStreet].IsValidIndex(PickedPoint))
			{
				return false;
			}
			OutLocation = FVector(bDragging ? DragTo : Overrides->KeptStreets[PickedStreet].Points[PickedPoint], Heights[PickedStreet][PickedPoint] + KeptOver);
			return true;
		}

		virtual bool GetWidgetLocation(const FEditorViewportClient* ViewportClient, FVector& OutLocation) const override
		{
			if (PickedStreet != INDEX_NONE)
			{
				return KeptHandleAt(OutLocation);
			}
			const UDreamCityData* Data = CityOf(Editing.Get());
			return Data && HandleAt(Data->Transit, Picked, bDragging ? DragAlong : -1.0, OutLocation);
		}

		virtual bool HandleInputDelta(FEditorViewportClient* ViewportClient, FViewport* Viewport, FVector& DeltaTranslate, FRotator& DeltaRotate, FVector& DeltaScale) override
		{
			if (PickedStreet != INDEX_NONE)
			{
				FVector Where;
				if (!KeptHandleAt(Where))
				{
					return false;
				}
				// In plan: the street's height is the city's to give.
				DragTo = FVector2D(Where + DeltaTranslate);
				bDragging = true;
				return true;
			}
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
			PickedStreet = INDEX_NONE;
			PickedPoint = INDEX_NONE;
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
			if (PickedStreet != INDEX_NONE)
			{
				if (City)
				{
					DreamCityEditor::MoveKeptPoint(*City, PickedStreet, PickedPoint, DragTo);
				}
				return;
			}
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

		/** The kept point picked, where it is dragged to, and the heights of the kept roads' points over the street. */
		int32 PickedStreet = INDEX_NONE;
		int32 PickedPoint = INDEX_NONE;
		FVector2D DragTo = FVector2D::ZeroVector;
		TArray<TArray<double>> Heights;
		const UDreamCityData* HeightsFor = nullptr;
		int32 HeightsRevision = INDEX_NONE;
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

	bool MoveKeptPoint(ADreamCityActor& City, const int32 Street, const int32 Point, const FVector2D& To)
	{
		UDreamCityOverrides* Overrides = City.Overrides;
		if (!Overrides || !Overrides->KeptStreets.IsValidIndex(Street) || !Overrides->KeptStreets[Street].Points.IsValidIndex(Point))
		{
			return false;
		}
		const FVector2D From = Overrides->KeptStreets[Street].Points[Point];
		const FScopedTransaction Transaction(LOCTEXT("MoveKept", "Move a Small Road's Point"));
		Overrides->SetFlags(RF_Transactional);
		Overrides->Modify();
		// Whether a place lies on the edge of a kept block of a fill.
		const auto OnEdge = [Overrides](const FVector2D& Place, const int32 Pass)
		{
			for (const FDreamCityKeptArea& Area : Overrides->KeptAreas)
			{
				for (int32 Index = 0; Area.Pass == Pass && Index < Area.Polygon.Num(); ++Index)
				{
					const FVector2D& A = Area.Polygon[Index];
					const FVector2D AB = Area.Polygon[(Index + 1) % Area.Polygon.Num()] - A;
					const double T = AB.SizeSquared() > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Place - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
					if (FVector2D::Distance(Place, A + AB * T) <= DreamCity::Kept::MetWithin)
					{
						return true;
					}
				}
			}
			return false;
		};
		for (FDreamCityKeptStreet& Each : Overrides->KeptStreets)
		{
			for (int32 Index = 0; Index < Each.Points.Num(); ++Index)
			{
				if (FVector2D::Distance(Each.Points[Index], From) > 1.0)
				{
					continue;
				}
				Each.Points[Index] = To;
				// An end moved: met where it lies on a kept block's edge, else held where the hand put it.
				if (!Each.bClosed && (Index == 0 || Index == Each.Points.Num() - 1))
				{
					const bool bMet = OnEdge(To, Each.Pass);
					(Index == 0 ? Each.bStartMet : Each.bEndMet) = bMet;
					(Index == 0 ? Each.bStartLocked : Each.bEndLocked) = !bMet;
				}
			}
		}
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
