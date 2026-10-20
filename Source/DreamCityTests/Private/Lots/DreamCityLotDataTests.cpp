// Copyright DreamMoon. All Rights Reserved.

// Lots as the engine's PCG polygons: a lot goes out and comes back field for field, and an engine polygon node
// can work on it without losing whose lot it is.

#include "DreamCityLotData.h"
#include "Data/PCGPolygon2DData.h"
#include "Elements/Polygon/PCGOffsetPolygon2D.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Metadata/PCGMetadataDomain.h"
#include "Misc/AutomationTest.h"
#include "PCGCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotDataTests
{
	FDreamCityLotEdge MakeEdge(const EDreamCityEdgeCategory Category, const FDreamCityId Neighbor)
	{
		FDreamCityLotEdge Edge;
		Edge.Category = Category;
		Edge.Neighbor = Neighbor;
		return Edge;
	}

	/** A corner lot with two fronts, a shared wall it builds, a back onto a town wall, and a bare side. */
	FDreamCityLot CornerLot()
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 0x8000000000000123ull);
		Lot.Face = FDreamCityId(EDreamCityIdKind::Face, 0x1234);
		Lot.District = FDreamCityId(EDreamCityIdKind::District, 0x5678);
		Lot.FrontageEdge = FDreamCityId(EDreamCityIdKind::Edge, 0xE1);
		Lot.Ordinal = 3;
		Lot.bPositionAnchored = true;
		Lot.Seed = 0xFEDCBA9876543210ull;
		Lot.Building = FDreamCityId(EDreamCityIdKind::Lot, 0x8000000000000777ull);
		Lot.Polygon = { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1400, 900), FVector2D(600, 1500), FVector2D(-100, 800) };
		Lot.Edges = {
			MakeEdge(EDreamCityEdgeCategory::Front, FDreamCityId(EDreamCityIdKind::Edge, 0xE1)),
			MakeEdge(EDreamCityEdgeCategory::Front, FDreamCityId(EDreamCityIdKind::Edge, 0xE2)),
			MakeEdge(EDreamCityEdgeCategory::Party, FDreamCityId(EDreamCityIdKind::Lot, 0x9000000000000456ull)),
			MakeEdge(EDreamCityEdgeCategory::Back, FDreamCityId(EDreamCityIdKind::Lot, 0x789)),
			MakeEdge(EDreamCityEdgeCategory::Side, FDreamCityId()),
		};
		Lot.Edges[2].Party = FDreamCityId(EDreamCityIdKind::Party, 0xABC);
		Lot.Edges[2].PartySeed = 0xF00DF00DF00DF00Dull;
		Lot.Edges[2].bOwnsParty = true;
		Lot.Edges[2].PartyBottom = 150;
		Lot.Edges[2].PartyTop = 900;
		Lot.Edges[3].Tags = { TEXT("wall"), TEXT("gate") };
		Lot.BaseZ = 250;
		Lot.Grammar = TEXT("Kyoto");
		Lot.Values = { { TEXT("area"), 1527500.0 }, { TEXT("height"), 1500.0 }, { TEXT("floors"), 5.0 } };
		return Lot;
	}

	double FootprintArea(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}
}

using namespace DreamCityLotDataTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotDataRoundTripTest, "DreamCity.Lots.ALotLeavesForPCGAndComesBackFieldForField",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotDataRoundTripTest::RunTest(const FString& Parameters)
{
	const FDreamCityLot Lot = CornerLot();
	const TStrongObjectPtr<UPCGPolygon2DData> Data(DreamCity::LotToPolygon(Lot));

	// What PCG sees: the footprint vertex for vertex, standing at the lot's base, with the lot's identity.
	const TArray<FVector2D>& Outer = Data->GetPolygon().GetOuter().GetVertices();
	TestEqual(TEXT("the footprint's vertices, in order"), Outer, Lot.Polygon);
	TestEqual(TEXT("at the lot's base"), Data->GetTransform().GetLocation().Z, 250.0);
	const FPCGMetadataAttribute<int64>* LotId = Data->ConstMetadata()->GetConstMetadataDomain(PCGMetadataDomainID::Data)->GetConstTypedAttribute<int64>(DreamCity::LotAttributes::LotId);
	TestTrue(TEXT("the identity's bits on the data"), LotId && static_cast<uint64>(LotId->GetValueFromItemKey(PCGFirstEntryKey)) == Lot.Id.Value);

	FDreamCityLot Back;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("read back (%s)"), *Error), DreamCity::PolygonToLot(*Data, Back, &Error)))
	{
		return false;
	}
	TestTrue(TEXT("identities"), Back.Id == Lot.Id && Back.Face == Lot.Face && Back.District == Lot.District && Back.FrontageEdge == Lot.FrontageEdge);
	TestTrue(TEXT("ordinal and marks"), Back.Ordinal == Lot.Ordinal && Back.bInner == Lot.bInner && Back.bPositionAnchored == Lot.bPositionAnchored);
	TestEqual(TEXT("seed, all 64 bits"), Back.Seed, Lot.Seed);
	TestTrue(TEXT("the building it is a piece of"), Back.Building == Lot.Building);
	TestEqual(TEXT("footprint"), Back.Polygon, Lot.Polygon);
	TestEqual(TEXT("base"), Back.BaseZ, Lot.BaseZ);
	TestEqual(TEXT("grammar"), Back.Grammar, Lot.Grammar);
	TestTrue(TEXT("values"), Back.Values.OrderIndependentCompareEqual(Lot.Values));
	if (TestEqual(TEXT("edges"), Back.Edges.Num(), Lot.Edges.Num()))
	{
		for (int32 Index = 0; Index < Lot.Edges.Num(); ++Index)
		{
			const FDreamCityLotEdge& A = Lot.Edges[Index];
			const FDreamCityLotEdge& B = Back.Edges[Index];
			TestTrue(FString::Printf(TEXT("edge %d"), Index), A.Category == B.Category && A.Neighbor == B.Neighbor && A.Party == B.Party && A.PartySeed == B.PartySeed
				&& A.bOwnsParty == B.bOwnsParty && A.PartyBottom == B.PartyBottom && A.PartyTop == B.PartyTop && A.Tags == B.Tags);
		}
	}

	// Older PCG lots have no lower bound; their shared walls still start at their own base.
	Data->MutableMetadata()->GetMetadataDomain(PCGMetadataDomainID::Elements)->DeleteAttribute(DreamCity::LotAttributes::PartyBottom);
	TestTrue(TEXT("an older polygon still reads"), DreamCity::PolygonToLot(*Data, Back, &Error));
	TestEqual(TEXT("an absent lower bound defaults to the lot base"), Back.Edges[2].PartyBottom, 0.0);

	// A polygon that is not a lot says so.
	const TStrongObjectPtr<UPCGPolygon2DData> Plain(NewObject<UPCGPolygon2DData>());
	UE::Geometry::FPolygon2d Square;
	for (const FVector2D& Point : { FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100), FVector2D(0, 100) })
	{
		Square.AppendVertex(Point);
	}
	Plain->SetPolygon(UE::Geometry::FGeneralPolygon2d(Square));
	TestFalse(TEXT("a plain polygon is no lot"), DreamCity::PolygonToLot(*Plain, Back, &Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotDataEngineNodeTest, "DreamCity.Lots.AnEnginePolygonNodeWorksOnALotAndKeepsItsIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotDataEngineNodeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	// PCG's own Offset Polygon node insets the lot by a metre.
	const FDreamCityLot Lot = CornerLot();
	const TStrongObjectPtr<UPCGPolygon2DData> Data(DreamCity::LotToPolygon(Lot));
	const TStrongObjectPtr<UPCGOffsetPolygon2DSettings> Offset(NewObject<UPCGOffsetPolygon2DSettings>());
	Offset->Offset = -100.0;
	FPCGDataCollection Inputs;
	AddInput(Inputs, PCGPinConstants::DefaultInputLabel, Data.Get());
	const FPCGElementRun Run = RunPCGElement(Offset.Get(), Inputs);
	if (!TestTrue(TEXT("the node ran"), Run.bCompleted))
	{
		return false;
	}

	const UPCGPolygon2DData* Inset = nullptr;
	for (const FPCGTaggedData& Tagged : Run.Output.TaggedData)
	{
		Inset = Inset ? Inset : Cast<UPCGPolygon2DData>(Tagged.Data);
	}
	if (!TestNotNull(TEXT("it gave a polygon back"), Inset))
	{
		return false;
	}
	FDreamCityLot Back;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("still a lot (%s)"), *Error), DreamCity::PolygonToLot(*Inset, Back, &Error)))
	{
		return false;
	}
	TestTrue(TEXT("the same lot"), Back.Id == Lot.Id && Back.Seed == Lot.Seed && Back.Grammar == Lot.Grammar);
	TestTrue(FString::Printf(TEXT("smaller (%.0f < %.0f)"), FootprintArea(Back.Polygon), FootprintArea(Lot.Polygon)), FootprintArea(Back.Polygon) < FootprintArea(Lot.Polygon) - 100000.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
