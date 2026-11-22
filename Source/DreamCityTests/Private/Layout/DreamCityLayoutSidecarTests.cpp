// Copyright DreamMoon. All Rights Reserved.

// The identity sidecar: every identity the layout made, with a recipe that names it, its kind, whether it is
// position-anchored, and what it belongs to.

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "DreamCityIdentitySidecar.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutSidecarTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutSidecarTest, "DreamCity.Layout.Sidecar.EveryIdentityIsRecordedWithARecipeThatNamesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutSidecarTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = RunLayout(*this, MixedInput());
	const FString Text = DreamCity::WriteIdentitySidecar(Layout.City, Layout.Identities);

	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("the sidecar is JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("format"), Root->GetStringField(TEXT("format")), FString(TEXT("dreamcity-identities")));
	TestEqual(TEXT("city"), Root->GetStringField(TEXT("city")), Layout.City.ToString());
	const TArray<TSharedPtr<FJsonValue>>& Entries = Root->GetArrayField(TEXT("identities"));

	TMap<FDreamCityId, TSharedPtr<FJsonObject>> ById;
	FDreamCityId Previous;
	for (const TSharedPtr<FJsonValue>& Value : Entries)
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		FDreamCityId Id;
		if (!TestTrue(TEXT("an identity reads back"), FDreamCityId::Parse(Entry->GetStringField(TEXT("id")), Id)))
		{
			continue;
		}
		TestTrue(TEXT("identities are written in order"), !Previous.IsValid() || Previous < Id);
		Previous = Id;
		TestEqual(TEXT("the kind is the identity's"), Entry->GetStringField(TEXT("kind")), FString(FDreamCityId::KindName(Id.Kind)));
		TestTrue(TEXT("the recipe starts with the kind"), Entry->GetStringField(TEXT("recipe")).StartsWith(FString(FDreamCityId::KindName(Id.Kind)) + TEXT("(")));
		ById.Add(Id, Entry);
	}

	// Every thing the layout made is there, and what is anchored to positions says so.
	const auto Check = [&](const FDreamCityId& Id, const bool bAnchored, const FDreamCityId& Parent)
	{
		const TSharedPtr<FJsonObject>* Entry = ById.Find(Id);
		if (!TestNotNull(FString::Printf(TEXT("%s is in the sidecar"), *Id.ToString()), Entry))
		{
			return;
		}
		TestEqual(TEXT("position-anchored as it is"), (*Entry)->GetBoolField(TEXT("positionAnchored")), bAnchored);
		FString ParentText;
		(*Entry)->TryGetStringField(TEXT("parent"), ParentText);
		TestEqual(TEXT("with its parent"), ParentText, Parent.IsValid() ? Parent.ToString() : FString());
	};
	Check(Layout.City, false, FDreamCityId());
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		Check(Edge.Id, false, Edge.Source);
		Check(Edge.Source, false, FDreamCityId());
	}
	for (const FDreamCityNode& Node : Layout.Network.Nodes)
	{
		Check(Node.Id, false, FDreamCityId());
	}
	for (const FDreamCitySubEdge& SubEdge : Layout.Network.SubEdges)
	{
		Check(SubEdge.Id, false, SubEdge.Parent);
	}
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		Check(Block.Id, Block.bPositionAnchored, FDreamCityId());
	}
	int32 Walls = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		Check(Lot.Id, Lot.bPositionAnchored, Lot.Face);
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Party.IsValid() && Edge.bOwnsParty)
			{
				++Walls;
				Check(Edge.Party, false, FDreamCityId());
			}
		}
	}
	TestTrue(TEXT("shared walls are recorded too"), Walls > 0);
	TestEqual(TEXT("nothing else"), ById.Num(), Layout.Identities.Num());

	// A recipe names the identity: the lot recipe printed is the one FDreamCityIdBuilder writes.
	const FDreamCityLot& Lot = Layout.Lots[0];
	const FDreamCityIdBuilder Builder = Lot.bInner
		? FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), true).Id(Lot.Face).Text(TEXT("inner")).Int(Lot.Ordinal)
		: FDreamCityIdBuilder(EDreamCityIdKind::Lot, FDreamCityId(), true).Id(Lot.Face).Id(Lot.FrontageEdge).Int(Lot.Ordinal);
	TestEqual(TEXT("the recipe of a lot"), ById.FindChecked(Lot.Id)->GetStringField(TEXT("recipe")), Builder.Recipe());
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
