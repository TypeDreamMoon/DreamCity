// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityLayoutBytes.h"

#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreets.h"
#include "Hash/xxhash.h"

namespace DreamCityLayoutBytesPrivate
{
	/** An archive that writes nowhere: it digests what is written to it, so a city of hundreds of megabytes is never held. */
	class FDigestWriter final : public FArchive
	{
	public:
		FDigestWriter()
		{
			SetIsSaving(true);
		}

		virtual void Serialize(void* Data, const int64 Num) override
		{
			Hash.Update(Data, Num);
		}

		virtual FString GetArchiveName() const override
		{
			return TEXT("FDigestWriter");
		}

		uint64 Digest()
		{
			return Hash.Finalize().Hash;
		}

	private:
		FXxHash64Builder Hash;
	};

	void Put(FArchive& Ar, const FDreamCityId& Id);
	void Put(FArchive& Ar, double Item);
	void Put(FArchive& Ar, int32 Item);
	void Put(FArchive& Ar, bool Item);
	void Put(FArchive& Ar, const FVector2D& Item);
	void Put(FArchive& Ar, const FVector& Item);
	void Put(FArchive& Ar, const FString& Item);
	void Put(FArchive& Ar, const FDreamCityJunctionCut& Cut);
	void Put(FArchive& Ar, const FDreamCityJunctionIssue& Issue);
	void Put(FArchive& Ar, const FDreamCityJunction& Junction);
	void Put(FArchive& Ar, const FDreamCityRoadStrip& Strip);
	void Put(FArchive& Ar, const FDreamCityRoadMarking& Marking);
	void Put(FArchive& Ar, const FDreamCityRoadIssue& Issue);
	void Put(FArchive& Ar, const FDreamCityRoadSurface& Road);
	void Put(FArchive& Ar, const FDreamCityDiagnostic& Diagnostic);

	template <typename T>
	void Put(FArchive& Ar, const TArray<T>& Items)
	{
		Put(Ar, Items.Num());
		for (const T& Item : Items)
		{
			Put(Ar, Item);
		}
	}

	// An identity is written field by field: the bytes after its kind are padding, and padding is not the identity's.
	void Put(FArchive& Ar, const FDreamCityId& Id)
	{
		uint64 Value = Id.Value;
		uint8 Kind = static_cast<uint8>(Id.Kind);
		Ar << Value << Kind;
	}

	void Put(FArchive& Ar, const double Item)
	{
		double Copy = Item;
		Ar << Copy;
	}

	void Put(FArchive& Ar, const int32 Item)
	{
		int32 Copy = Item;
		Ar << Copy;
	}

	void Put(FArchive& Ar, const bool Item)
	{
		uint8 Copy = Item ? 1 : 0;
		Ar << Copy;
	}

	void Put(FArchive& Ar, const FVector2D& Item)
	{
		Put(Ar, Item.X);
		Put(Ar, Item.Y);
	}

	void Put(FArchive& Ar, const FVector& Item)
	{
		Put(Ar, Item.X);
		Put(Ar, Item.Y);
		Put(Ar, Item.Z);
	}

	void Put(FArchive& Ar, const FString& Item)
	{
		FString Copy = Item;
		Ar << Copy;
	}

	void Put(FArchive& Ar, const FDreamCityJunctionCut& Cut)
	{
		Put(Ar, Cut.SubEdge);
		Put(Ar, Cut.Setback);
		Put(Ar, Cut.Needed);
		Put(Ar, Cut.bClamped);
		Put(Ar, Cut.Left);
		Put(Ar, Cut.Right);
		Put(Ar, Cut.StreetLeft);
		Put(Ar, Cut.StreetRight);
	}

	void Put(FArchive& Ar, const FDreamCityJunctionIssue& Issue)
	{
		Put(Ar, static_cast<int32>(Issue.Kind));
		Put(Ar, Issue.Leg);
		Put(Ar, Issue.Message);
	}

	void Put(FArchive& Ar, const FDreamCityJunction& Junction)
	{
		Put(Ar, Junction.Node);
		Put(Ar, Junction.Polygon);
		Put(Ar, Junction.Cuts);
		Put(Ar, Junction.Kerbs);
		Put(Ar, Junction.StreetLines);
		Put(Ar, Junction.Issues);
	}

	void Put(FArchive& Ar, const FDreamCityRoadStrip& Strip)
	{
		Put(Ar, Strip.Left);
		Put(Ar, Strip.Right);
		Put(Ar, Strip.LeftUV);
		Put(Ar, Strip.RightUV);
	}

	void Put(FArchive& Ar, const FDreamCityRoadMarking& Marking)
	{
		Put(Ar, static_cast<int32>(Marking.Kind));
		Put(Ar, Marking.Points);
	}

	void Put(FArchive& Ar, const FDreamCityRoadIssue& Issue)
	{
		Put(Ar, static_cast<int32>(Issue.Kind));
		Put(Ar, Issue.Message);
	}

	void Put(FArchive& Ar, const FDreamCityRoadSurface& Road)
	{
		Put(Ar, Road.SubEdge);
		for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk, &Road.StartCrossing, &Road.EndCrossing, &Road.Median,
			&Road.LeftParking, &Road.RightParking })
		{
			Put(Ar, *Strip);
		}
		Put(Ar, Road.Markings);
		Put(Ar, Road.Issues);
	}

	void PutStruct(FArchive& Ar, UScriptStruct* Type, const void* Data)
	{
		Type->SerializeBin(Ar, const_cast<void*>(Data));
	}

	void Put(FArchive& Ar, const FDreamCityDiagnostic& Diagnostic)
	{
		PutStruct(Ar, FDreamCityDiagnostic::StaticStruct(), &Diagnostic);
	}

	void Put(FArchive& Ar, const FDreamCityStreets& Streets)
	{
		Put(Ar, Streets.Junctions);
		Put(Ar, Streets.LegLinks);
		Put(Ar, Streets.NodeCenters);
		Put(Ar, Streets.Roads);
		Put(Ar, Streets.Diagnostics);
	}
}

namespace DreamCityTests
{
	uint64 StreetsHash(const FDreamCityStreets& Streets)
	{
		DreamCityLayoutBytesPrivate::FDigestWriter Writer;
		DreamCityLayoutBytesPrivate::Put(Writer, Streets);
		return Writer.Digest();
	}

	uint64 LayoutHash(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityLayoutBytesPrivate;
		FDigestWriter Writer;
		PutStruct(Writer, FDreamCityLayout::StaticStruct(), &Layout);
		Put(Writer, Layout.Streets);
		return Writer.Digest();
	}

	uint64 BuildingsHash(const FDreamCityBuiltCity& Built)
	{
		using namespace DreamCityLayoutBytesPrivate;
		FDigestWriter Writer;
		Put(Writer, Built.Buildings.Num());
		for (const FDreamCityGrammarOutput& Building : Built.Buildings)
		{
			PutStruct(Writer, FDreamCityGrammarOutput::StaticStruct(), &Building);
		}
		Put(Writer, Built.Streets.Num());
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			Put(Writer, Street.SubEdge);
			Put(Writer, Street.Profile.ToString());
			PutStruct(Writer, FDreamCityGrammarOutput::StaticStruct(), &Street.Output);
		}
		Put(Writer, Built.Diagnostics);
		return Writer.Digest();
	}
}
