// Copyright DreamMoon. All Rights Reserved.

// Tints: a kit names its colours, a grammar's mesh() tints its pieces with them -- one colour, palette(...) or a weighted
// set -- and each piece draws its own from a stream of its identity, so the colours never move a piece. A bake keeps
// the tints beside the transforms of each instance group, white for the pieces without one, through cells and saving.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKitTintTests
{
	using namespace DreamCityTests::Grammar;

	struct FTintProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
	};

	const TCHAR* const RowSource = TEXT(R"DCG(
grammar Row
{
    Lot    -> extrude(9m) Mass
    Mass   -> comp(Faces) { Front: Facade  Side: Facade }
    Facade -> split(Y) "[Storey]*"
    Storey(Size = 3m) -> split(X) "[Bay]*"
    Bay(Size = 1m) when scope.first -> mesh(Kit.Panel)
    Bay -> mesh(Kit.Panel, Tint = palette(Rust, Slate, Moss, Navy))
}
)DCG");

	FDreamCityKit RowKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Row");
		Kit.AddSlot(TEXT("Panel"), FVector(100, 300, 20));
		const auto Add = [&Kit](const TCHAR* Name, const FColor& Colour)
		{
			FDreamCityKitColor& Color = Kit.Colors.AddDefaulted_GetRef();
			Color.Name = Name;
			Color.Color = FLinearColor(Colour);
		};
		Add(TEXT("Rust"), FColor(0xB7, 0x55, 0x2A));
		Add(TEXT("Slate"), FColor(0x5A, 0x64, 0x70));
		Add(TEXT("Moss"), FColor(0x6B, 0x74, 0x52));
		Add(TEXT("Navy"), FColor(0x34, 0x3E, 0x54));
		return Kit;
	}

	FDreamCityLot RowLot(const int32 Index)
	{
		return MakeRectLot(FString::Printf(TEXT("Row%d"), Index), FVector2D(Index * 2000.0, 0), 0, 1200, 1000, 900);
	}

	bool ReportsProblem(FAutomationTestBase& Test, const FTintProblem& Problem, const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		if (Test.TestTrue(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "))),
			HasDiagnostic(Diagnostics, Problem.Code, Problem.Line, Problem.Column)))
		{
			return true;
		}
		Test.AddInfo(DescribeDiagnostics(Diagnostics));
		return false;
	}
}

namespace DreamCityKitTintTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitColoursWrittenTest, "DreamCity.Grammar.Tint.ColoursAreWrittenInTheKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitColoursWrittenTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source = TEXT(R"DCK(
kit "@studio/kits/Row"
{
    color Rust = "#B7552A";
    color Slate = "#5a6470";
    Panel { Size = (1m, 3m, 20cm); }
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source, nullptr);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@studio/kits/Row"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("two colours"), Kit->Colors.Num(), 2))
	{
		return false;
	}
	const int32 Rust = Kit->FindColor(TEXT("Rust"));
	const int32 Slate = Kit->FindColor(TEXT("Slate"));
	TestTrue(TEXT("each by its name"), Rust == 0 && Slate == 1);
	TestTrue(TEXT("written as sRGB, kept linear"), Rust == 0 && Kit->Colors[0].Color.Equals(FLinearColor(FColor(0xB7, 0x55, 0x2A)), 1.0e-5f));
	TestTrue(TEXT("in either case"), Slate == 1 && Kit->Colors[1].Color.Equals(FLinearColor(FColor(0x5A, 0x64, 0x70)), 1.0e-5f));

	using namespace DreamCity::DckCodes;
	const FTintProblem Problems[] =
	{
		{ TEXT("kit \"@a/k\" {\n  color R = \"B7552A\";\n}"), WrongArgument, 2, 13 },
		{ TEXT("kit \"@a/k\" {\n  color R = \"#B7552\";\n}"), WrongArgument, 2, 13 },
		{ TEXT("kit \"@a/k\" {\n  color R = \"#B7552G\";\n}"), WrongArgument, 2, 13 },
		{ TEXT("kit \"@a/k\" {\n  color R = Rust;\n}"), WrongArgument, 2, 13 },
		{ TEXT("kit \"@a/k\" {\n  color R = \"#000000\";\n  color R = \"#FFFFFF\";\n}"), DuplicateName, 3, 9 },
	};
	for (const FTintProblem& Problem : Problems)
	{
		ReportsProblem(*this, Problem, DreamCity::Dck::Compile(Problem.Source, nullptr).Diagnostics);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTintWrittenTest, "DreamCity.Grammar.Tint.IsWrittenOnAMesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTintWrittenTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = RowKit();
	const TCHAR* Source = TEXT(R"DCG(
grammar Forms
{
    Lot when lot.corner -> mesh(Kit.Panel, Tint = Rust)
    Lot when lot.inner -> mesh(Kit.Panel, Tint = palette(Rust, Slate))
    Lot -> mesh(Kit.Panel, Tint = { Rust: 3, Slate })
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Forms"), Grammar, &Kit) || !TestEqual(TEXT("three rules"), Grammar.Rules.Num(), 3))
	{
		return false;
	}
	const FName Rust(TEXT("Rust"));
	const FName Slate(TEXT("Slate"));
	TestTrue(TEXT("one colour"), Grammar.Rules[0].Terminal.Tints == TArray<FName>{ Rust } && Grammar.Rules[0].Terminal.TintWeights == TArray<double>{ 1.0 });
	TestTrue(TEXT("a palette, evenly"), Grammar.Rules[1].Terminal.Tints == TArray<FName>{ Rust, Slate } && Grammar.Rules[1].Terminal.TintWeights == TArray<double>{ 1.0, 1.0 });
	TestTrue(TEXT("a weighted set"), Grammar.Rules[2].Terminal.Tints == TArray<FName>{ Rust, Slate } && Grammar.Rules[2].Terminal.TintWeights == TArray<double>{ 3.0, 1.0 });

	using namespace DreamCity::GrammarCodes;
	const FTintProblem Problems[] =
	{
		{ TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tint = Ochre)\n}"), UnknownKitSlot, 3, 35 },
		{ TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tint = palette(Rust, Ochre))\n}"), UnknownKitSlot, 3, 49 },
		{ TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tint = 3)\n}"), WrongArgument, 3, 0 },
		{ TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tint = palette(\"Rust\"))\n}"), WrongArgument, 3, 0 },
		{ TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tint = { Rust: 0 })\n}"), WrongArgument, 3, 0 },
	};
	for (const FTintProblem& Problem : Problems)
	{
		ReportsProblem(*this, Problem, DreamCity::Dcg::Compile(Problem.Source, TEXT("G.dcg"), &Kit).Diagnostics);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTintDrawTest, "DreamCity.Grammar.Tint.EachPieceDrawsItsOwnByItsIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTintDrawTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = RowKit();
	FDreamCityGrammarIR Tinted;
	FDreamCityGrammarIR Plain;
	FDreamCityGrammarIR Weighted;
	const FString PlainSource = FString(RowSource).Replace(TEXT(", Tint = palette(Rust, Slate, Moss, Navy)"), TEXT(""));
	const FString WeightedSource = FString(RowSource).Replace(TEXT("palette(Rust, Slate, Moss, Navy)"), TEXT("{ Rust: 50, Slate }"));
	if (!CompileGrammar(*this, RowSource, TEXT("Row"), Tinted, &Kit) || !CompileGrammar(*this, PlainSource, TEXT("Row"), Plain, &Kit)
		|| !CompileGrammar(*this, WeightedSource, TEXT("Row"), Weighted, &Kit))
	{
		return false;
	}

	TSet<uint32> Colours;
	for (const FDreamCityKitColor& Color : Kit.Colors)
	{
		Colours.Add(GetTypeHash(Color.Color));
	}
	const uint32 Rust = GetTypeHash(Kit.Colors[0].Color);
	TSet<uint32> Drawn;
	int32 Pieces = 0;
	int32 Untinted = 0;
	int32 Weighed = 0;
	int32 RustOnes = 0;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const FDreamCityLot Lot = RowLot(Index);
		const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Tinted, Kit);
		const FDreamCityGrammarOutput Again = ExpandForTest(Lot, Tinted, Kit);
		const FDreamCityGrammarOutput Bare = ExpandForTest(Lot, Plain, Kit);
		const FDreamCityGrammarOutput Heavy = ExpandForTest(Lot, Weighted, Kit);
		if (!TestTrue(FString::Printf(TEXT("lot %d: pieces, the same with and without tints"), Index), !Output.Instances.IsEmpty()
			&& Output.Instances.Num() == Bare.Instances.Num() && Output.Instances.Num() == Again.Instances.Num()))
		{
			return false;
		}
		bool bSame = true;
		bool bUnmoved = true;
		bool bKnown = true;
		for (int32 Piece = 0; Piece < Output.Instances.Num(); ++Piece)
		{
			const FDreamCityGrammarInstance& Instance = Output.Instances[Piece];
			bSame &= Again.Instances[Piece].bTinted == Instance.bTinted && Again.Instances[Piece].Tint == Instance.Tint;
			bUnmoved &= Bare.Instances[Piece].Instance == Instance.Instance && Bare.Instances[Piece].Transform.Equals(Instance.Transform, 0.0)
				&& !Bare.Instances[Piece].bTinted;
			++Pieces;
			if (!Instance.bTinted)
			{
				bKnown &= Instance.Tint == FLinearColor::White;
				++Untinted;
				continue;
			}
			bKnown &= Colours.Contains(GetTypeHash(Instance.Tint));
			Drawn.Add(GetTypeHash(Instance.Tint));
		}
		for (const FDreamCityGrammarInstance& Instance : Heavy.Instances)
		{
			Weighed += Instance.bTinted ? 1 : 0;
			RustOnes += Instance.bTinted && GetTypeHash(Instance.Tint) == Rust ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("lot %d: each piece the same tint each time"), Index), bSame);
		TestTrue(FString::Printf(TEXT("lot %d: tints move no piece and change no identity"), Index), bUnmoved);
		TestTrue(FString::Printf(TEXT("lot %d: a tinted piece is one of its rule's colours, an untinted one white"), Index), bKnown);
	}
	AddInfo(FString::Printf(TEXT("%d pieces, %d untinted, %d colours drawn; %d of %d weighted ones rust"), Pieces, Untinted, Drawn.Num(), RustOnes, Weighed));
	TestTrue(TEXT("the first bay of each storey has no tint, the rest have"), Untinted > 0 && Untinted < Pieces);
	TestEqual(TEXT("pieces draw colours of their own, all four of them"), Drawn.Num(), 4);
	TestTrue(TEXT("a colour weighing fifty times another is nearly always drawn"), Weighed > 0 && RustOnes > Weighed * 9 / 10);

	// A kit without the colours tints nothing.
	FDreamCityKit Bare = Kit;
	Bare.Colors.Reset();
	const FDreamCityGrammarOutput Uncoloured = ExpandForTest(RowLot(0), Tinted, Bare);
	TestTrue(TEXT("a kit without the colours leaves the pieces untinted"), !Uncoloured.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Instance) { return Instance.bTinted; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTintGroupsTest, "DreamCity.Grammar.Tint.TintsRunBesideTheTransformsOfAGroup",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTintGroupsTest::RunTest(const FString& Parameters)
{
	const FVector3f White = FVector3f::OneVector;
	const FLinearColor Red(0.5f, 0.1f, 0.05f);
	const FVector3f RedRgb(Red.R, Red.G, Red.B);
	const auto Piece = [](const FString& Mesh, const double X, const bool bTinted, const FLinearColor& Tint, const uint64 Id)
	{
		FDreamCityPlacedPiece Out;
		Out.Mesh = Mesh;
		Out.Transform = FTransform(FVector(X, 0, 0));
		Out.Instance = FDreamCityId(EDreamCityIdKind::Instance, Id);
		Out.bTinted = bTinted;
		Out.Tint = Tint;
		return Out;
	};

	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	const FDreamCityId Lot(EDreamCityIdKind::Lot, 9);
	Target.AddPiece(Piece(TEXT("/Game/Kit/SM_Wall"), 0.0, false, FLinearColor::White, 1), Lot);
	Target.AddPiece(Piece(TEXT("/Game/Kit/SM_Wall"), 100.0, false, FLinearColor::White, 2), Lot);
	Target.AddPiece(Piece(TEXT("/Game/Kit/SM_Wall"), 9000.0, true, Red, 3), Lot);
	Target.AddPiece(Piece(TEXT("/Game/Kit/SM_Wall"), 9100.0, false, FLinearColor::White, 4), Lot);
	Target.AddPiece(Piece(TEXT("/Game/Kit/SM_Door"), 200.0, false, FLinearColor::White, 5), Lot);
	const FDreamCityInstanceGroup* Walls = Groups.FindByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh == TEXT("/Game/Kit/SM_Wall"); });
	const FDreamCityInstanceGroup* Doors = Groups.FindByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh == TEXT("/Game/Kit/SM_Door"); });
	if (!TestTrue(TEXT("walls and doors"), Walls && Doors && Walls->Transforms.Num() == 4))
	{
		return false;
	}
	TestTrue(TEXT("tints beside the walls, white for the untinted ones"), Walls->Tints == TArray<FVector3f>{ White, White, RedRgb, White });
	TestTrue(TEXT("a group with nothing tinted keeps no tints"), Doors->Tints.IsEmpty());

	// Through cells: each cell's walls keep their own tints.
	UDreamCityData* Data = NewObject<UDreamCityData>();
	Data->Instances = Groups;
	const TArray<FDreamCityCell> Cells = Data->SplitIntoCells(5000.0);
	bool bSplit = Cells.Num() == 2;
	for (const FDreamCityCell& Cell : Cells)
	{
		for (const FDreamCityInstanceGroup& Group : Cell.Instances)
		{
			if (Group.Mesh == TEXT("/Game/Kit/SM_Door"))
			{
				bSplit &= Group.Tints.IsEmpty();
			}
			else if (Cell.Cell.X == 0)
			{
				bSplit &= Group.Tints == TArray<FVector3f>{ White, White };
			}
			else
			{
				bSplit &= Group.Tints == TArray<FVector3f>{ RedRgb, White };
			}
		}
	}
	TestTrue(TEXT("split into two cells, the tints with their pieces"), bSplit);

	// Saved and read back.
	FDreamCityInstanceGroup Written = *Walls;
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	Written.Serialize(Writer);
	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersions(Writer.GetCustomVersions());
	FDreamCityInstanceGroup Read;
	Read.Serialize(Reader);
	TestTrue(TEXT("tints saved and read back"), !Reader.IsError() && Reader.AtEnd() && Read.Tints == Written.Tints && Read.Transforms.Num() == Written.Transforms.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTintCustomDataTest, "DreamCity.Grammar.Tint.AnInstancedMeshCarriesTheTintsAsCustomData",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTintCustomDataTest::RunTest(const FString& Parameters)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>();
	Component->AddInstances({ FTransform(FVector(0, 0, 0)), FTransform(FVector(100, 0, 0)) }, false);
	DreamCity::ApplyCustomData(*Component, 0, {});
	TestEqual(TEXT("no tints, no custom data"), Component->NumCustomDataFloats, 0);

	// Two more, the first of them red: the two there before are white.
	const int32 First = Component->GetInstanceCount();
	Component->AddInstances({ FTransform(FVector(200, 0, 0)), FTransform(FVector(300, 0, 0)) }, false);
	DreamCity::ApplyCustomData(*Component, First, { FVector3f(0.5f, 0.1f, 0.05f) });
	const TArray<float> Expected = { 1, 1, 1, 1, 1, 1, 0.5f, 0.1f, 0.05f, 1, 1, 1 };
	TestEqual(TEXT("three floats an instance"), Component->NumCustomDataFloats, 3);
	TestTrue(TEXT("the red one red, the others white"), Component->PerInstanceSMCustomData == Expected);

	// One more without a tint, once the mesh carries them: white, not black.
	const int32 Then = Component->GetInstanceCount();
	Component->AddInstance(FTransform(FVector(400, 0, 0)));
	DreamCity::ApplyCustomData(*Component, Then, {});
	TestTrue(TEXT("an untinted one added later is white"), Component->PerInstanceSMCustomData.Num() == 15
		&& Component->PerInstanceSMCustomData[12] == 1.0f && Component->PerInstanceSMCustomData[13] == 1.0f && Component->PerInstanceSMCustomData[14] == 1.0f);

	// One with grime: five floats an instance from then on, its tint white, the others white and clean as they were.
	const int32 Grimed = Component->GetInstanceCount();
	Component->AddInstance(FTransform(FVector(500, 0, 0)));
	DreamCity::ApplyCustomData(*Component, Grimed, {}, { FVector2f(0.8f, 120.0f) });
	const TArray<float> WithGrime = { 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0.5f, 0.1f, 0.05f, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0.8f, 120.0f };
	TestEqual(TEXT("five floats an instance once one has grime"), Component->NumCustomDataFloats, 5);
	TestTrue(TEXT("its grime and rise in 3 and 4, and the tints the others had kept"), Component->PerInstanceSMCustomData == WithGrime);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
