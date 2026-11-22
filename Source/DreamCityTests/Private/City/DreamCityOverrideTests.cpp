// Copyright DreamMoon. All Rights Reserved.

// What hands change, kept by identity: a lot's lot.* values and the lot let go of, a piece hidden, moved in its own
// frame or given another mesh; overrides whose identity is gone are reported, not dropped -- or follow a lot or a piece
// like their own where their anchor says it stood. Hand edits in a baked cell are found by comparing it with its bake,
// then adopted as overrides, reverted, or their lots let go of. And overrides survive compiles that keep their
// identities, and are accounted for in those that do not.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityHandEdits.h"
#include "DreamCityLayout.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOverrideTests
{
	using namespace DreamCityTests;

	/** Where the bake put a piece, and with which mesh; false when it put it nowhere. */
	bool FindPiece(const UDreamCityData& Data, const FDreamCityId& Instance, FTransform& OutTransform, FString& OutMesh)
	{
		for (const FDreamCityInstanceGroup& Group : Data.Instances)
		{
			const int32 Index = Group.Instances.IndexOfByKey(Instance);
			if (Index != INDEX_NONE)
			{
				OutTransform = Group.Transforms[Index];
				OutMesh = Group.Mesh;
				return true;
			}
		}
		return false;
	}

	int32 CountCode(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; }).Num();
	}

	FDreamCityCompiledCity CompileSmall(const FString& Text)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Small.dct"), Text);
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	}

	/** Lots with a building, in layout order. */
	TArray<int32> BuiltLots(const FDreamCityBuiltCity& Built)
	{
		TArray<int32> Lots;
		for (int32 Index = 0; Index < Built.Buildings.Num(); ++Index)
		{
			if (!Built.Buildings[Index].Instances.IsEmpty())
			{
				Lots.Add(Index);
			}
		}
		return Lots;
	}

	/** A transient editor world, gone with the scope. */
	struct FEditedWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);

		~FEditedWorld()
		{
			World->DestroyWorld(false);
		}
	};
}

namespace DreamCityOverrideTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverridesApplyTest, "DreamCity.City.Overrides.HandsChangeALotAndItsPieces",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverridesApplyTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Before = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Before, [](const FString&) { return false; });
	const TArray<int32> Lots = BuiltLots(Plain);
	if (!TestTrue(TEXT("lots to override"), Lots.Num() >= 3))
	{
		return false;
	}
	const FDreamCityLot& Tall = Plain.Layout.Lots[Lots[0]];
	const FDreamCityLot& Free = Plain.Layout.Lots[Lots[1]];
	const TArray<FDreamCityGrammarInstance>& Pieces = Plain.Buildings[Lots[2]].Instances;
	if (!TestTrue(TEXT("pieces to override"), Pieces.Num() >= 3))
	{
		return false;
	}

	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	Overrides->FindOrAddLot(Tall.Id).Values.Add(TEXT("height"), 3000.0);
	Overrides->FindOrAddLot(Free.Id).bDetached = true;
	Overrides->FindOrAddInstance(Pieces[0].Instance).bHidden = true;
	const FTransform Nudge(FVector(0, 0, 100));
	Overrides->FindOrAddInstance(Pieces[1].Instance).Offset = Nudge;
	Overrides->FindOrAddInstance(Pieces[2].Instance).Mesh = TEXT("/Game/Kit/SM_Other");

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	UDreamCityData* After = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *After, [](const FString& Mesh) { return Mesh == TEXT("/Game/Kit/SM_Other"); }, Overrides);
	TestEqual(TEXT("nothing reported gone"), CountCode(Built.Diagnostics, OverriddenLotGone) + CountCode(Built.Diagnostics, OverriddenPieceGone), 0);

	// The tall lot grows to its height by hand.
	const FDreamCityLot* Grown = Built.Layout.Lots.FindByPredicate([&Tall](const FDreamCityLot& Lot) { return Lot.Id == Tall.Id; });
	TestTrue(TEXT("the lot takes the height given by hand"), Grown && Grown->Values.FindRef(TEXT("height")) == 3000.0);
	double Top = TNumericLimits<double>::Lowest();
	for (const FDreamCityInstanceGroup& Group : After->Instances)
	{
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			if (Group.Lots[Index] == Tall.Id)
			{
				Top = FMath::Max(Top, Group.Transforms[Index].TransformPosition(FVector(0, 0, 50)).Z);
				Top = FMath::Max(Top, Group.Transforms[Index].TransformPosition(FVector(0, 50, 0)).Z);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("and its building reaches it (%.0f cm above its ground)"), Top - Tall.BaseZ), FMath::IsNearlyEqual(Top - Tall.BaseZ, 3000.0, 1.0));

	// The pieces: one gone, one moved in its own frame, one with another mesh.
	FTransform Where;
	FString Mesh;
	TestFalse(TEXT("a hidden piece is not baked"), FindPiece(*After, Pieces[0].Instance, Where, Mesh));
	FTransform Was;
	FString WasMesh;
	if (TestTrue(TEXT("a moved piece is baked"), FindPiece(*After, Pieces[1].Instance, Where, Mesh) && FindPiece(*Before, Pieces[1].Instance, Was, WasMesh)))
	{
		TestTrue(TEXT("moved by its offset in its own frame"), Where.Equals(Nudge * Was, 1e-3));
	}
	TestTrue(TEXT("a piece given another mesh is drawn with it"), FindPiece(*After, Pieces[2].Instance, Where, Mesh) && Mesh == TEXT("/Game/Kit/SM_Other"));

	// The lot let go of is apart from the rest, whole.
	const FDreamCityDetachedLot* Apart = After->Detached.FindByPredicate([&Free](const FDreamCityDetachedLot& Detached) { return Detached.Lot == Free.Id; });
	if (TestNotNull(TEXT("the lot let go of is baked apart"), Apart))
	{
		int32 Count = 0;
		for (const FDreamCityInstanceGroup& Group : Apart->Instances)
		{
			Count += Group.Transforms.Num();
		}
		TestEqual(TEXT("with all its pieces"), Count, Plain.Buildings[Lots[1]].Instances.Num());
		TestFalse(TEXT("and its roof"), Apart->Surfaces.IsEmpty());
	}
	TestFalse(TEXT("and none of it among the city's"), After->Instances.ContainsByPredicate([&Free](const FDreamCityInstanceGroup& Group) { return Group.Lots.Contains(Free.Id); }));

	// Overrides of what the city does not make are said, and kept.
	Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 42));
	Overrides->FindOrAddInstance(FDreamCityId(EDreamCityIdKind::Instance, 42));
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	TestEqual(TEXT("DCT6001 for a lot gone"), CountCode(Again.Diagnostics, OverriddenLotGone), 1);
	TestEqual(TEXT("DCT6002 for a piece gone"), CountCode(Again.Diagnostics, OverriddenPieceGone), 1);
	TestEqual(TEXT("both kept"), Overrides->Lots.Num() + Overrides->Instances.Num(), 2 + 3 + 2);
	return true;
}
}

namespace DreamCityOverrideTests
{
	/** A square lot Side cm across centred at Centre, of a district. */
	FDreamCityLot SquareLot(const uint64 Id, const FVector2D& Centre, const double Side, const FDreamCityId& District)
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, Id);
		Lot.District = District;
		const double Half = Side * 0.5;
		Lot.Polygon = { Centre + FVector2D(-Half, -Half), Centre + FVector2D(Half, -Half), Centre + FVector2D(Half, Half), Centre + FVector2D(-Half, Half) };
		return Lot;
	}

	FDreamCityGrammarInstance PieceAt(const uint64 Id, const FName Slot, const FVector& Where)
	{
		FDreamCityGrammarInstance Piece;
		Piece.Instance = FDreamCityId(EDreamCityIdKind::Instance, Id);
		Piece.Slot = Slot;
		Piece.Transform = FTransform(Where);
		return Piece;
	}
}

namespace DreamCityOverrideTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverridesFollowTest, "DreamCity.City.Overrides.AnOverrideWhoseLotIsGoneFollowsALotLikeItWhereItStood",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverridesFollowTest::RunTest(const FString& Parameters)
{
	// A 10 m lot overridden where it stood, at the origin, now gone: of the lots round there, the one of its district and its
	// size, 5 m off, is taken -- not one three times its size 3 m off, one of another district 1 m off, or one held by an
	// override of its own 2 m off.
	const FDreamCityId Town(EDreamCityIdKind::District, 1);
	const FDreamCityId Field(EDreamCityIdKind::District, 2);
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	FDreamCityLotOverride& Gone = Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 1));
	Gone.Anchor = DreamCity::AnchorOf(SquareLot(1, FVector2D::ZeroVector, 1000.0, Town));
	Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 13));
	TArray<FDreamCityLot> Lots = {
		SquareLot(10, FVector2D(500, 0), 1000.0, Town),
		SquareLot(11, FVector2D(300, 0), 1800.0, Town),
		SquareLot(12, FVector2D(100, 0), 1000.0, Field),
		SquareLot(13, FVector2D(200, 0), 1000.0, Town),
	};
	TMap<FDreamCityId, FDreamCityId> Followed = DreamCity::FollowLots(*Overrides, Lots);
	TestEqual(TEXT("one override follows"), Followed.Num(), 1);
	TestTrue(TEXT("the lot of its district and size nearest where it stood"), Followed.FindRef(Gone.Lot) == FDreamCityId(EDreamCityIdKind::Lot, 10));

	// Further off than 8 m, nothing is taken for it.
	Lots[0] = SquareLot(10, FVector2D(900, 0), 1000.0, Town);
	TestTrue(TEXT("9 m off, it follows none"), DreamCity::FollowLots(*Overrides, Lots).IsEmpty());
	Lots[0] = SquareLot(10, FVector2D(500, 0), 1000.0, Town);

	// A piece hidden on it follows the window on the lot it now follows, 1.5 m off -- not a door nearer, nor a window
	// nearer still on another lot.
	FDreamCityInstanceOverride& Hidden = Overrides->FindOrAddInstance(FDreamCityId(EDreamCityIdKind::Instance, 100), Gone.Lot);
	Hidden.bHidden = true;
	Hidden.Anchor = DreamCity::AnchorOf(PieceAt(100, TEXT("Window"), FVector(0, 0, 300)));
	TArray<FDreamCityGrammarOutput> Buildings;
	Buildings.SetNum(Lots.Num());
	Buildings[0].Instances = { PieceAt(200, TEXT("Window"), FVector(150, 0, 300)), PieceAt(201, TEXT("Door"), FVector(50, 0, 300)) };
	Buildings[3].Instances = { PieceAt(202, TEXT("Window"), FVector(10, 0, 300)) };
	const TMap<FDreamCityId, FDreamCityId> Pieces = DreamCity::FollowPieces(*Overrides, Lots, Buildings, Followed);
	TestTrue(TEXT("the piece follows the window on the lot its own lot became"), Pieces.FindRef(Hidden.Instance) == FDreamCityId(EDreamCityIdKind::Instance, 200));

	// An override that knows nowhere follows nothing.
	Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 2));
	TestFalse(TEXT("no anchor, no follower"), DreamCity::FollowLots(*Overrides, Lots).Contains(FDreamCityId(EDreamCityIdKind::Lot, 2)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverridesFollowBuiltTest, "DreamCity.City.Overrides.ACityGrowsAndBakesAnOverrideOnWhatItFollows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverridesFollowBuiltTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	const TArray<int32> Lots = BuiltLots(Plain);
	if (!TestTrue(TEXT("lots to override"), Lots.Num() >= 3) || !TestTrue(TEXT("pieces"), Plain.Buildings[Lots[1]].Instances.Num() >= 1))
	{
		return false;
	}
	const FDreamCityLot& Tall = Plain.Layout.Lots[Lots[0]];
	const FDreamCityGrammarInstance& Piece = Plain.Buildings[Lots[1]].Instances[0];
	const FDreamCityLot& Plainly = Plain.Layout.Lots[Lots[2]];

	// Overrides as a city that cut its land another way would have left them: under identities it no longer makes, each
	// knowing where its lot or piece stood -- where one now stands.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	FDreamCityLotOverride& Height = Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 42));
	Height.Values.Add(TEXT("height"), 3000.0);
	Height.Anchor = DreamCity::AnchorOf(Tall);
	FDreamCityInstanceOverride& Hidden = Overrides->FindOrAddInstance(FDreamCityId(EDreamCityIdKind::Instance, 42));
	Hidden.bHidden = true;
	Hidden.Anchor = DreamCity::AnchorOf(Piece);
	// And one under its own identity, that knows nowhere yet.
	Overrides->FindOrAddLot(Plainly.Id).Values.Add(TEXT("height"), 900.0);

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
	TestTrue(TEXT("the lot override follows the lot that stands where it stood"), Built.Followed.FindRef(Height.Lot) == Tall.Id);
	TestTrue(TEXT("and the piece's the piece"), Built.Followed.FindRef(Hidden.Instance) == Piece.Instance);
	TestEqual(TEXT("each said once (DCT6005)"), CountCode(Built.Diagnostics, OverrideFollows), 2);
	TestEqual(TEXT("neither said gone"), CountCode(Built.Diagnostics, OverriddenLotGone) + CountCode(Built.Diagnostics, OverriddenPieceGone), 0);
	const FDreamCityLot* Grown = Built.Layout.Lots.FindByPredicate([&Tall](const FDreamCityLot& Lot) { return Lot.Id == Tall.Id; });
	TestTrue(TEXT("the lot it follows takes its height"), Grown && Grown->Values.FindRef(TEXT("height")) == 3000.0);

	UDreamCityData* Baked = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Baked, [](const FString&) { return false; }, Overrides);
	FTransform Where;
	FString Mesh;
	TestFalse(TEXT("the piece it follows is hidden"), FindPiece(*Baked, Piece.Instance, Where, Mesh));
	TestTrue(TEXT("the asset keeps what follows what"), Baked->Followed.FindRef(Height.Lot) == Tall.Id && Baked->FindLotOrFollowed(Height.Lot) == Baked->FindLot(Tall.Id));
	TestTrue(TEXT("growing the lot again at run time finds the piece's override under the one it follows"),
		Baked->Expansion.Pieces.ContainsByPredicate([&Piece](const FDreamCityInstanceOverride& Each) { return Each.Instance == Piece.Instance && Each.bHidden; }));

	// The anchors written after the bake: the one that knew nowhere now knows; those that follow are where they stand.
	TestEqual(TEXT("one anchor written"), DreamCity::Project::AnchorOverrides(Built, *Overrides), 1);
	const FDreamCityLotOverride* Known = Overrides->FindLot(Plainly.Id);
	TestTrue(TEXT("where its lot stands"), Known && DreamCity::SameAnchor(Known->Anchor, DreamCity::AnchorOf(Plainly)));
	TestEqual(TEXT("and none again"), DreamCity::Project::AnchorOverrides(Built, *Overrides), 0);

	// Against the city as last baked, the overrides that follow are made again.
	UDreamCityData* Before = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Before, [](const FString&) { return false; });
	const FDreamCitySurvival Survival = DreamCity::Project::Survival(*Before, Built, Overrides);
	TestEqual(TEXT("every override made again"), Survival.Overrides.Kept, Survival.Overrides.Before);
	TestEqual(TEXT("two of them following"), Survival.Followed, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHandEditsTest, "DreamCity.City.Overrides.AHandEditIsFoundAdoptedOrReverted",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHandEditsTest::RunTest(const FString& Parameters)
{
	FEditedWorld Scratch;
	const FString CityPath = TEXT("/Game/Test/City");

	// A baked cell: six boxes in a row, two lots of three.
	ADreamCityCellActor* Cell = Scratch.World->SpawnActor<ADreamCityCellActor>();
	Cell->City = CityPath;
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Cell);
	Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Component->SetupAttachment(Cell->GetRootComponent());
	Component->RegisterComponent();
	FDreamCityCellPieces& Pieces = Cell->Pieces.AddDefaulted_GetRef();
	Pieces.Component = Component;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Pieces.Baked.Add(FTransform(FVector(Index * 200.0, 0, 0)));
		Pieces.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 100 + Index));
		Pieces.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, Index < 3 ? 1 : 2));
	}
	Component->AddInstances(Pieces.Baked, false, true);
	TestEqual(TEXT("a cell as baked has no hand edits"), DreamCity::HandEdits::Find(*Scratch.World, CityPath).Num(), 0);

	// By hand: the second lifted half a metre, the fifth deleted, one added far off.
	Component->UpdateInstanceTransform(1, FTransform(FVector(200, 0, 50)), true);
	Component->RemoveInstance(4);
	Component->AddInstance(FTransform(FVector(5000, 0, 0)), true);
	TArray<FDreamCityHandEdit> Edits = DreamCity::HandEdits::Find(*Scratch.World, CityPath);
	const auto Has = [&Edits](const EDreamCityHandEdit Kind, const int64 Instance)
	{
		return Edits.ContainsByPredicate([Kind, Instance](const FDreamCityHandEdit& Edit)
		{
			return Edit.Kind == Kind && (Instance < 0 ? !Edit.Instance.IsValid() : Edit.Instance == FDreamCityId(EDreamCityIdKind::Instance, Instance));
		});
	};
	TestEqual(TEXT("three edits"), Edits.Num(), 3);
	TestTrue(TEXT("the second moved"), Has(EDreamCityHandEdit::Moved, 101));
	TestTrue(TEXT("the fifth removed"), Has(EDreamCityHandEdit::Removed, 104));
	TestTrue(TEXT("one added, without an identity"), Has(EDreamCityHandEdit::Added, -1));

	// Adopted: the moved one becomes an offset, the removed one hidden; the added one stays an edit.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	TestEqual(TEXT("two kept"), DreamCity::HandEdits::Adopt(Edits, *Overrides), 2);
	const FDreamCityInstanceOverride* Lifted = Overrides->FindInstance(FDreamCityId(EDreamCityIdKind::Instance, 101));
	TestTrue(TEXT("lifted half a metre in its own frame"), Lifted && Lifted->Offset.Equals(FTransform(FVector(0, 0, 50)), 1e-3));
	const FDreamCityInstanceOverride* Gone = Overrides->FindInstance(FDreamCityId(EDreamCityIdKind::Instance, 104));
	TestTrue(TEXT("the removed one hidden"), Gone && Gone->bHidden);
	Edits = DreamCity::HandEdits::Find(*Scratch.World, CityPath);
	TestTrue(TEXT("only the added piece is left an edit"), Edits.Num() == 1 && Edits[0].Kind == EDreamCityHandEdit::Added);

	// Moved again, and reverted: back where it was last baked, the added piece gone with it.
	Component->UpdateInstanceTransform(0, FTransform(FVector(0, 300, 0)), true);
	Edits = DreamCity::HandEdits::Find(*Scratch.World, CityPath);
	DreamCity::HandEdits::Revert(Edits);
	TestEqual(TEXT("reverted, no hand edits"), DreamCity::HandEdits::Find(*Scratch.World, CityPath).Num(), 0);
	TestEqual(TEXT("five pieces, as adopted"), Component->GetInstanceCount(), 5);

	// Let go of: the lot of the edited piece, adopting the edit on the way.
	Component->UpdateInstanceTransform(4, FTransform(FVector(1000, 100, 0)), true);
	Edits = DreamCity::HandEdits::Find(*Scratch.World, CityPath);
	DreamCity::HandEdits::LetGo(Edits, *Overrides);
	const FDreamCityLotOverride* Let = Overrides->FindLot(FDreamCityId(EDreamCityIdKind::Lot, 2));
	TestTrue(TEXT("its lot is let go of"), Let && Let->bDetached);
	TestNull(TEXT("and only its lot"), Overrides->FindLot(FDreamCityId(EDreamCityIdKind::Lot, 1)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverridesSurviveTest, "DreamCity.City.Overrides.HandEditsSurviveCompilesThatKeepTheirIdentities",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverridesSurviveTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);

	// A third of the lots raised by hand, a fifth of the pieces hidden.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	for (int32 Index = 0; Index < Plain.Layout.Lots.Num(); Index += 3)
	{
		Overrides->FindOrAddLot(Plain.Layout.Lots[Index].Id).Values.Add(TEXT("height"), 2500.0);
	}
	int32 Piece = 0;
	for (const FDreamCityGrammarOutput& Building : Plain.Buildings)
	{
		for (const FDreamCityGrammarInstance& Instance : Building.Instances)
		{
			if (Piece++ % 5 == 0)
			{
				Overrides->FindOrAddInstance(Instance.Instance).bHidden = true;
			}
		}
	}
	const int32 Total = Overrides->Lots.Num() + Overrides->Instances.Num();

	// Every override is either made again or said to be gone: none is lost without a word.
	const auto Account = [this, Overrides, Total](const FDreamCityBuiltCity& Built, const TCHAR* What, int32& OutSurvived)
	{
		TSet<FDreamCityId> Lots;
		TSet<FDreamCityId> Pieces;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			Lots.Add(Lot.Id);
		}
		for (const FDreamCityGrammarOutput& Building : Built.Buildings)
		{
			for (const FDreamCityGrammarInstance& Instance : Building.Instances)
			{
				Pieces.Add(Instance.Instance);
			}
		}
		OutSurvived = 0;
		for (const FDreamCityLotOverride& Override : Overrides->Lots)
		{
			OutSurvived += Lots.Contains(Override.Lot) ? 1 : 0;
		}
		for (const FDreamCityInstanceOverride& Override : Overrides->Instances)
		{
			OutSurvived += Pieces.Contains(Override.Instance) ? 1 : 0;
		}
		const int32 Reported = CountCode(Built.Diagnostics, OverriddenLotGone) + CountCode(Built.Diagnostics, OverriddenPieceGone);
		AddInfo(FString::Printf(TEXT("%s: %d of %d overrides survive (%.0f%%), %d reported gone"), What, OutSurvived, Total, 100.0 * OutSurvived / Total, Reported));
		TestEqual(FString::Printf(TEXT("%s: every override made again or reported"), What), OutSurvived + Reported, Total);
	};

	// Heights move no identity: every override survives.
	int32 Survived = 0;
	const FDreamCityCompiledCity Higher = CompileSmall(FString(SmallCity).Replace(TEXT("Height  = 9m .. 15m"), TEXT("Height  = 12m .. 20m")));
	Account(DreamCity::Project::BuildCity(Higher, nullptr, nullptr, Overrides), TEXT("heights changed"), Survived);
	TestEqual(TEXT("all of them, when only heights change"), Survived, Total);

	// Other frontages cut other lots: what goes is said.
	const FDreamCityCompiledCity Wider = CompileSmall(FString(SmallCity).Replace(TEXT("Frontage = 10m .. 16m"), TEXT("Frontage = 11m .. 17m")));
	Account(DreamCity::Project::BuildCity(Wider, nullptr, nullptr, Overrides), TEXT("frontages changed"), Survived);
	TestTrue(TEXT("some, when the lots are cut again"), Survived > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurvivalReportTest, "DreamCity.City.Overrides.TheSurvivalReportSaysWhatWasMadeAgainAndWhyOverridesWent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurvivalReportTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileSmall(SmallCity);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	UDreamCityData* Before = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Plain, *Before, [](const FString&) { return false; });

	// A third of the lots raised by hand, a fifth of the pieces hidden, each knowing its lot; and one of a lot never made.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	for (int32 Index = 0; Index < Plain.Layout.Lots.Num(); Index += 3)
	{
		Overrides->FindOrAddLot(Plain.Layout.Lots[Index].Id).Values.Add(TEXT("height"), 2500.0);
	}
	int32 Piece = 0;
	for (int32 Index = 0; Index < Plain.Buildings.Num(); ++Index)
	{
		for (const FDreamCityGrammarInstance& Instance : Plain.Buildings[Index].Instances)
		{
			if (Piece++ % 5 == 0)
			{
				Overrides->FindOrAddInstance(Instance.Instance, Plain.Layout.Lots[Index].Id).bHidden = true;
			}
		}
	}
	Overrides->FindOrAddLot(FDreamCityId(EDreamCityIdKind::Lot, 42));
	const int32 Total = Overrides->Lots.Num() + Overrides->Instances.Num();

	const auto Report = [this, Before, Overrides, Total](const FString& Text, const TCHAR* What)
	{
		const FDreamCitySurvival Survival = DreamCity::Project::Survival(*Before, DreamCity::Project::BuildCity(CompileSmall(Text), nullptr, nullptr, Overrides), Overrides);
		AddInfo(FString::Printf(TEXT("%s: %s"), What, *Survival.ToString()));
		TestEqual(FString::Printf(TEXT("%s: every override counted"), What), Survival.Overrides.Before, Total);
		TestEqual(FString::Printf(TEXT("%s: every override made again or said why not"), What), Survival.Overrides.Kept + Survival.Lost.Num(), Total);
		TestEqual(FString::Printf(TEXT("%s: only the lot never made is not placed"), What), Survival.LostTo(EDreamCityOverrideLoss::NotBaked), 1);
		return Survival;
	};

	// Nothing changed: everything made again.
	{
		const FDreamCitySurvival Same = Report(SmallCity, TEXT("the same city"));
		TestTrue(TEXT("every block, lot and piece made again"), Same.Blocks.Rate() == 1.0 && Same.Lots.Rate() == 1.0 && Same.Pieces.Rate() == 1.0
			&& Same.Nodes.Rate() == 1.0 && Same.SubEdges.Rate() == 1.0);
		TestEqual(TEXT("the bake's pieces are all counted"), Same.Pieces.Before, Before->InstanceCount());
		TestEqual(TEXT("only the override of nothing is lost"), Same.Lost.Num(), 1);
	}

	// Other frontages: the blocks stay, the lots are cut again.
	{
		const FDreamCitySurvival Wider = Report(FString(SmallCity).Replace(TEXT("Frontage = 10m .. 16m"), TEXT("Frontage = 11m .. 17m")), TEXT("frontages changed"));
		TestEqual(TEXT("every block made again"), Wider.Blocks.Rate(), 1.0);
		TestTrue(TEXT("some lots are not"), Wider.Lots.Rate() < 1.0);
		TestTrue(TEXT("lots lost are cut again, not gone with their blocks"), Wider.LostTo(EDreamCityOverrideLoss::LotCutAgain) > 0 && Wider.LostTo(EDreamCityOverrideLoss::BlockGone) == 0);
		TestTrue(TEXT("pieces lost went with their lots"), Wider.LostTo(EDreamCityOverrideLoss::LotGone) > 0);
		TestTrue(TEXT("and the report says so"), Wider.ToString().Contains(TEXT("lot cut again")));
	}

	// A road across the town: the blocks it crosses go, and their lots with them.
	{
		const FDreamCitySurvival Crossed = Report(FString(SmallCity).Replace(TEXT("        class Road"), TEXT("        Cross = line((30m, -10m), (170m, 160m), Class = Road);\n        class Road")),
			TEXT("a road across"));
		TestTrue(TEXT("some blocks are not made again"), Crossed.Blocks.Rate() < 1.0);
		TestTrue(TEXT("lots lost with their blocks"), Crossed.LostTo(EDreamCityOverrideLoss::BlockGone) > 0);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
