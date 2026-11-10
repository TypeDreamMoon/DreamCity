// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLandscapeWrite.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityEnvironment.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "Logging/MessageLog.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "DreamCityLandscapeWrite"

namespace DreamCityLandscapeWritePrivate
{
	/** How many rows of the landscape are worked on at once: what a huge landscape asks of memory. */
	constexpr int32 RowsAtOnce = 256;
}

namespace DreamCityEditor
{
	bool WriteCityToLandscape(ALandscape& Landscape, const UDreamCityData& City, const FDreamCityLandscapeWrite& Write, FText& OutWhy, TArray<FText>* OutSaid)
	{
		using namespace DreamCityLandscapeWritePrivate;

		const FDreamCityEnvironment& Environment = City.Environment;
		if (!Environment.IsSet())
		{
			OutWhy = LOCTEXT("NoEnvironment", "The city was baked with no environment: bake it again.");
			return false;
		}
		ULandscapeInfo* Info = Landscape.GetLandscapeInfo();
		int32 MinX = 0;
		int32 MinY = 0;
		int32 MaxX = 0;
		int32 MaxY = 0;
		if (!Info || !Info->GetLandscapeExtent(MinX, MinY, MaxX, MaxY))
		{
			OutWhy = LOCTEXT("NoExtent", "The landscape has nothing of itself to write into.");
			return false;
		}
		if (Write.EditLayer.IsNone())
		{
			OutWhy = LOCTEXT("NoLayer", "Name the edit layer the city is written into.");
			return false;
		}

		FScopedTransaction Transaction(LOCTEXT("Write", "Write a Dream City into a landscape"));
		Landscape.Modify();
		int32 OursIndex = Landscape.GetLayerIndex(Write.EditLayer);
		if (OursIndex == INDEX_NONE)
		{
			OursIndex = Landscape.CreateLayer(Write.EditLayer);
		}
		const ULandscapeEditLayerBase* Ours = OursIndex != INDEX_NONE ? Landscape.GetEditLayerConst(OursIndex) : nullptr;
		if (!Ours)
		{
			OutWhy = FText::Format(LOCTEXT("NoNewLayer", "The landscape would not make an edit layer {0}: it may have as many as it can."), FText::FromName(Write.EditLayer));
			return false;
		}
		const FGuid OursGuid = Ours->GetGuid();
		// The other layers that shape it, added up as it adds them.
		TArray<const ULandscapeEditLayerBase*> Others;
		for (const ULandscapeEditLayerBase* Layer : Landscape.GetEditLayersConst())
		{
			if (Layer && Layer->GetGuid() != OursGuid && Layer->IsVisible() && Layer->SupportsTargetType(ELandscapeToolTargetType::Heightmap))
			{
				Others.Add(Layer);
			}
		}
		ULandscapeLayerInfoObject* Paint = nullptr;
		if (!Write.PaintLayer.IsNone())
		{
			Paint = Info->GetLayerInfoByName(Write.PaintLayer);
			if (!Paint && OutSaid)
			{
				OutSaid->Add(FText::Format(LOCTEXT("NoPaint", "The landscape has no layer {0} to paint: nothing is painted."), FText::FromName(Write.PaintLayer)));
			}
		}

		const FDreamCityGroundReach Reach = DreamCity::ReachOfGround(Environment);
		const FTransform ToWorld = Landscape.GetActorTransform();
		const double ScaleZ = FMath::Max(FMath::Abs(ToWorld.GetScale3D().Z), UE_KINDA_SMALL_NUMBER);
		const int32 Width = MaxX - MinX + 1;
		FLandscapeEditDataInterface OursEdit(Info, OursGuid);
		for (int32 FromRow = MinY; FromRow <= MaxY; FromRow += RowsAtOnce)
		{
			const int32 ToRow = FMath::Min(FromRow + RowsAtOnce - 1, MaxY);
			const int32 Count = Width * (ToRow - FromRow + 1);
			TArray<double> Below;
			Below.Init(0.0, Count);
			TArray<uint16> Read;
			Read.SetNumZeroed(Count);
			for (const ULandscapeEditLayerBase* Layer : Others)
			{
				FLandscapeEditDataInterface Edit(Info, Layer->GetGuid());
				int32 X1 = MinX;
				int32 Y1 = FromRow;
				int32 X2 = MaxX;
				int32 Y2 = ToRow;
				Edit.GetHeightData(X1, Y1, X2, Y2, Read.GetData(), 0);
				const double Alpha = Layer->GetAlphaForTargetType(ELandscapeToolTargetType::Heightmap);
				for (int32 Index = 0; Index < Count; ++Index)
				{
					Below[Index] += (double(Read[Index]) - LandscapeDataAccess::MidValue) * Alpha;
				}
			}
			TArray<uint16> Heights;
			Heights.SetNumUninitialized(Count);
			TArray<uint8> Weights;
			if (Paint)
			{
				Weights.SetNumZeroed(Count);
			}
			for (int32 Row = FromRow; Row <= ToRow; ++Row)
			{
				for (int32 Column = MinX; Column <= MaxX; ++Column)
				{
					const int32 Index = (Row - FromRow) * Width + (Column - MinX);
					const FVector World = ToWorld.TransformPosition(FVector(Column, Row, Below[Index] * LANDSCAPE_ZSCALE));
					const FVector2D Plan(World);
					// Under the city's ground, easing back beyond it; and opened in its cuttings, down to their floors.
					const double Target = DreamCity::CutLandscapeAt(City.Cuts, Plan, DreamCity::LandscapeHeightAt(Environment, Reach, Plan, World.Z, Write), Write);
					const double Change = (Target - World.Z) / ScaleZ / LANDSCAPE_ZSCALE;
					Heights[Index] = static_cast<uint16>(FMath::Clamp(FMath::RoundToInt64(LandscapeDataAccess::MidValue + Change), 0ll, 65535ll));
					if (Paint)
					{
						Weights[Index] = static_cast<uint8>(FMath::RoundToInt32(255.0f * FMath::Clamp(Environment.Sample(Plan).Occupancy, 0.0f, 1.0f)));
					}
				}
			}
			OursEdit.SetHeightData(MinX, FromRow, MaxX, ToRow, Heights.GetData(), 0, true);
			if (Paint)
			{
				OursEdit.SetAlphaData(Paint, MinX, FromRow, MaxX, ToRow, Weights.GetData(), 0, ELandscapeLayerPaintingRestriction::None);
			}
		}
		OursEdit.Flush();
		Landscape.RequestLayersContentUpdateForceAll();
		return true;
	}

	void WriteActorToLandscape(ADreamCityActor& Actor)
	{
		FMessageLog Log(TEXT("DreamCity"));
		ALandscape* Landscape = Cast<ALandscape>(Actor.Landscape);
		if (!Landscape)
		{
			Log.Error(FText::Format(LOCTEXT("NoLandscape", "{0}: set Landscape to the landscape to write the city into."), FText::FromString(Actor.GetActorLabel())));
			Log.Open(EMessageSeverity::Error);
			return;
		}
		if (!Actor.City)
		{
			Log.Error(FText::Format(LOCTEXT("NoCity", "{0}: compile the city before writing it into a landscape."), FText::FromString(Actor.GetActorLabel())));
			Log.Open(EMessageSeverity::Error);
			return;
		}
		FText Why;
		TArray<FText> Said;
		if (!WriteCityToLandscape(*Landscape, *Actor.City, Actor.LandscapeWrite, Why, &Said))
		{
			Log.Error(FText::Format(LOCTEXT("Failed", "{0}: {1}"), FText::FromString(Actor.GetActorLabel()), Why));
			Log.Open(EMessageSeverity::Error);
			return;
		}
		for (const FText& Each : Said)
		{
			Log.Warning(FText::Format(LOCTEXT("Said", "{0}: {1}"), FText::FromString(Actor.GetActorLabel()), Each));
		}
		Log.Info(FText::Format(LOCTEXT("Written", "{0}: written into {1}, in its edit layer {2}."), FText::FromString(Actor.GetActorLabel()),
			FText::FromString(Landscape->GetActorLabel()), FText::FromName(Actor.LandscapeWrite.EditLayer)));
		if (!Said.IsEmpty())
		{
			Log.Open(EMessageSeverity::Warning);
		}
	}
}

#undef LOCTEXT_NAMESPACE
