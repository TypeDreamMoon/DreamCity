// Copyright DreamMoon. All Rights Reserved.

// A kit's materials: each slot says what its mesh's material slots are made of -- a path, a palette, or the mesh's own
// -- and a palette is drawn once per building, so every piece naming it agrees; the rule's Material goes over the
// first. A bake groups pieces by mesh and materials, so a mesh made of two palettes draws as two groups.

#include "DreamCityBuildings.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKitMaterialTests
{
	using namespace DreamCityTests::Grammar;

	/** No meshes; the materials there are. */
	class FMaterialTable final : public IDreamCityDckMeshes
	{
	public:
		TSet<FString> Materials;

		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			return false;
		}

		virtual bool MaterialExists(const FString& Path) const override
		{
			return Materials.Contains(Path);
		}
	};

	struct FMaterialProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
	};

	const TCHAR* const ShopSource = TEXT(R"DCG(
grammar Shop
{
    Lot    -> extrude(6m) Mass
    Mass   -> comp(Faces) { Front: Facade  Side: Facade }
    Facade -> split(Y) "[Storey]*"
    Storey(Size = 3m) -> split(X) "[Bay]*"
    Bay(Size = 1m) when scope.first -> mesh(Kit.Sign)
    Bay when scope.last -> mesh(Kit.Bare, Material = "/Game/Kit/MI_Red")
    Bay when scope.index == 1 -> mesh(Kit.Panel, Material = "Trim")
    Bay -> mesh(Kit.Panel)
}
)DCG");

	FDreamCityKit ShopKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Shop");
		Kit.AddSlot(TEXT("Panel"), FVector(100, 300, 20)).Materials = { TEXT("/Game/Kit/MI_Frame"), TEXT("Plaster") };
		Kit.AddSlot(TEXT("Sign"), FVector(100, 300, 20)).Materials = { TEXT(""), TEXT("Plaster") };
		Kit.AddSlot(TEXT("Bare"), FVector(100, 300, 20));
		FDreamCityKitPalette& Plaster = Kit.Palettes.AddDefaulted_GetRef();
		Plaster.Name = TEXT("Plaster");
		Plaster.Materials = { TEXT("/Game/Kit/MI_White"), TEXT("/Game/Kit/MI_Cream"), TEXT("/Game/Kit/MI_Grey"), TEXT("/Game/Kit/MI_Black") };
		Plaster.Weights = { 1.0, 1.0, 1.0, 1.0 };
		FDreamCityKitPalette& Trim = Kit.Palettes.AddDefaulted_GetRef();
		Trim.Name = TEXT("Trim");
		Trim.Materials = { TEXT("/Game/Kit/MI_Steel"), TEXT("/Game/Kit/MI_Brass") };
		Trim.Weights = { 1.0, 1.0 };
		return Kit;
	}
}

namespace DreamCityKitMaterialTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitMaterialsWrittenTest, "DreamCity.Grammar.Kit.MaterialsAndPalettesAreWrittenInTheKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitMaterialsWrittenTest::RunTest(const FString& Parameters)
{
	FMaterialTable Table;
	Table.Materials = { TEXT("/Game/Kit/MI_White"), TEXT("/Game/Kit/MI_Cream"), TEXT("/Game/Kit/MI_Glass"), TEXT("/Game/Kit/MI_Frame") };
	const TCHAR* Source = TEXT(R"DCK(
kit "@studio/kits/Shop"
{
    palette Plaster = { "/Game/Kit/MI_White": 3, "/Game/Kit/MI_Cream" };
    palette Glass = { "/Game/Kit/MI_Glass" };

    Window { Size = (5m, 5m, 20cm); Materials = ("/Game/Kit/MI_Frame", Glass, ""); }
    Wall   { Size = (5m, 5m, 20cm); Material = Plaster; }
    Plain  { Size = (5m, 5m, 20cm); }
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source, &Table);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@studio/kits/Shop"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("three slots"), Kit->Slots.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("a window's frame is a path, its glass a palette, its third slot the mesh's own"),
		Kit->Slots[0].Materials == TArray<FString>{ TEXT("/Game/Kit/MI_Frame"), TEXT("Glass"), TEXT("") });
	TestTrue(TEXT("Material is the first of Materials"), Kit->Slots[1].Materials == TArray<FString>{ TEXT("Plaster") });
	TestTrue(TEXT("a slot that says nothing keeps the mesh's own"), Kit->Slots[2].Materials.IsEmpty());
	const int32 Plaster = Kit->FindPalette(TEXT("Plaster"));
	if (TestTrue(TEXT("two palettes, plaster among them"), Kit->Palettes.Num() == 2 && Plaster != INDEX_NONE))
	{
		TestTrue(TEXT("plaster is white three times in four"), Kit->Palettes[Plaster].Materials == TArray<FString>{ TEXT("/Game/Kit/MI_White"), TEXT("/Game/Kit/MI_Cream") }
			&& Kit->Palettes[Plaster].Weights == TArray<double>{ 3.0, 1.0 });
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitMaterialProblemsTest, "DreamCity.Grammar.Kit.MaterialProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitMaterialProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DckCodes;
	FMaterialTable Table;
	Table.Materials = { TEXT("/Game/M_A") };
	const FMaterialProblem Problems[] =
	{
		{ TEXT("kit \"@a/k\" {\n  palette P = { \"/Game/M_A\" };\n  Wall { Materials = (\"/Game/M_A\", Q); }\n}"), UnknownName, 3, 36 },
		{ TEXT("kit \"@a/k\" {\n  palette P = { Brick };\n}"), WrongArgument, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  palette P = { \"/Game/M_Gone\": 2 };\n}"), MaterialNotFound, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  palette P = { \"/Game/M_A\" };\n  palette P = { \"/Game/M_A\" };\n}"), DuplicateName, 3, 11 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Material = \"/Game/M_Gone\"; }\n}"), MaterialNotFound, 2, 21 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Material = (\"/Game/M_A\", \"/Game/M_A\"); }\n}"), WrongArgument, 2, 21 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Material = \"/Game/M_A\"; Materials = (\"/Game/M_A\"); }\n}"), DuplicateArgument, 2, 34 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Materials = \"Brick\"; }\n}"), WrongArgument, 2, 22 },
		{ TEXT("kit \"@a/k\" {\n  Wall { }\n  category Any = { \"Wall\" };\n}"), UnknownName, 3, 20 },
	};
	for (const FMaterialProblem& Problem : Problems)
	{
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Problem.Source, &Table);
		const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Problem.Code && Diagnostic.Line == Problem.Line && Diagnostic.Column == Problem.Column;
		});
		if (!TestNotNull(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "))), Found))
		{
			for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
			{
				AddInfo(Diagnostic.ToString());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitPaletteDrawTest, "DreamCity.Grammar.Kit.APaletteIsDrawnOncePerBuilding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitPaletteDrawTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = ShopKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, ShopSource, TEXT("Shop"), Grammar, &Kit))
	{
		return false;
	}
	const FName Frame(TEXT("/Game/Kit/MI_Frame"));
	const FName Red(TEXT("/Game/Kit/MI_Red"));
	const TArray<FName> Plasters = { TEXT("/Game/Kit/MI_White"), TEXT("/Game/Kit/MI_Cream"), TEXT("/Game/Kit/MI_Grey"), TEXT("/Game/Kit/MI_Black") };
	const TArray<FName> Trims = { TEXT("/Game/Kit/MI_Steel"), TEXT("/Game/Kit/MI_Brass") };
	TSet<FName> Drawn;
	for (int32 Index = 0; Index < 12; ++Index)
	{
		const FDreamCityLot Lot = MakeRectLot(FString::Printf(TEXT("Shop%d"), Index), FVector2D(Index * 2000.0, 0), 0, 800, 1000, 600);
		const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
		const FDreamCityGrammarOutput Again = ExpandForTest(Lot, Grammar, Kit);
		FName Plaster;
		FName Trim;
		bool bAgree = true;
		bool bShaped = !Output.Instances.IsEmpty();
		for (int32 Piece = 0; Piece < Output.Instances.Num(); ++Piece)
		{
			const FDreamCityGrammarInstance& Instance = Output.Instances[Piece];
			const TArray<FName>& Materials = Instance.Materials;
			bShaped &= Again.Instances.IsValidIndex(Piece) && Again.Instances[Piece].Materials == Materials;
			if (Instance.Slot == TEXT("Bare"))
			{
				bShaped &= Materials == TArray<FName>{ Red };
				continue;
			}
			if (!TestEqual(TEXT("two material slots"), Materials.Num(), 2))
			{
				return false;
			}
			if (Instance.Slot == TEXT("Sign"))
			{
				bShaped &= Materials[0].IsNone();
			}
			else if (Plasters.Contains(Materials[1]) && Trims.Contains(Materials[0]))
			{
				bAgree &= Trim.IsNone() || Trim == Materials[0];
				Trim = Materials[0];
			}
			else
			{
				bShaped &= Materials[0] == Frame;
			}
			bShaped &= Plasters.Contains(Materials[1]);
			bAgree &= Plaster.IsNone() || Plaster == Materials[1];
			Plaster = Materials[1];
		}
		TestTrue(FString::Printf(TEXT("lot %d: frames, signs and bare panels as their slots and rules say, the same each time"), Index), bShaped);
		TestTrue(FString::Printf(TEXT("lot %d: every piece of the building has the same plaster and the same trim"), Index), bAgree && !Trim.IsNone());
		Drawn.Add(Plaster);
	}
	AddInfo(FString::Printf(TEXT("%d plasters over twelve buildings"), Drawn.Num()));
	TestTrue(TEXT("buildings draw plasters of their own"), Drawn.Num() > 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitMaterialGroupsTest, "DreamCity.Grammar.Kit.PiecesOfOtherMaterialsAreGroupedApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitMaterialGroupsTest::RunTest(const FString& Parameters)
{
	FDreamCityKit Kit;
	Kit.Name = TEXT("Walls");
	Kit.AddSlot(TEXT("Wall"), FVector(100, 300, 20)).Mesh = TEXT("/Game/Kit/SM_Wall");
	TArray<FDreamCityGrammarInstance> Instances;
	const auto Add = [&Instances](const TArray<FName>& Materials, const int32 Index)
	{
		FDreamCityGrammarInstance& Instance = Instances.AddDefaulted_GetRef();
		Instance.Slot = TEXT("Wall");
		Instance.Materials = Materials;
		Instance.Instance = FDreamCityId(EDreamCityIdKind::Instance, static_cast<uint64>(Index + 1));
		Instance.Transform = FTransform(FVector(Index * 100.0, 0, 0));
	};
	Add({ TEXT("/Game/Kit/MI_White") }, 0);
	Add({ TEXT("/Game/Kit/MI_Cream") }, 1);
	Add({ TEXT("/Game/Kit/MI_White") }, 2);
	Add({}, 3);
	FDreamCityInstanceOverride Swapped;
	Swapped.Instance = FDreamCityId(EDreamCityIdKind::Instance, 5);
	Swapped.Mesh = TEXT("/Game/Kit/SM_Door");
	Add({ TEXT("/Game/Kit/MI_White") }, 4);
	const TArray<FDreamCityPlacedPiece> Pieces = DreamCity::PlacePieces(Instances, &Kit,
		[&Swapped](const FDreamCityId& Instance) { return Instance == Swapped.Instance ? &Swapped : nullptr; }, [](const FString&) { return true; });
	if (!TestEqual(TEXT("five pieces"), Pieces.Num(), 5))
	{
		return false;
	}
	TestTrue(TEXT("a piece keeps its materials"), Pieces[0].Materials == TArray<FString>{ TEXT("/Game/Kit/MI_White") });
	TestTrue(TEXT("a mesh given by hand keeps its own"), Pieces[4].Mesh == Swapped.Mesh && Pieces[4].Materials.IsEmpty());

	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	for (const FDreamCityPlacedPiece& Piece : Pieces)
	{
		Target.AddPiece(Piece, FDreamCityId(EDreamCityIdKind::Lot, 9));
	}
	const auto Count = [&Groups](const FString& Mesh, const TArray<FString>& Materials)
	{
		const FDreamCityInstanceGroup* Group = Groups.FindByPredicate([&](const FDreamCityInstanceGroup& Each) { return Each.Mesh == Mesh && Each.Materials == Materials; });
		return Group ? Group->Transforms.Num() : 0;
	};
	TestEqual(TEXT("four groups: white, cream, the mesh's own, the door"), Groups.Num(), 4);
	TestEqual(TEXT("both white walls together"), Count(TEXT("/Game/Kit/SM_Wall"), { TEXT("/Game/Kit/MI_White") }), 2);
	TestEqual(TEXT("the cream one apart"), Count(TEXT("/Game/Kit/SM_Wall"), { TEXT("/Game/Kit/MI_Cream") }), 1);
	TestEqual(TEXT("the one of the mesh's own apart"), Count(TEXT("/Game/Kit/SM_Wall"), {}), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTopTextureTest, "DreamCity.Grammar.KitMaterials.APieceTopTextureIsReadFromItsMesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTopTextureTest::RunTest(const FString& Parameters)
{
	// A plane through samples, and none where they are on a line or stray from it.
	FVector2D U;
	FVector2D V;
	FVector2D Origin;
	const TArray<TPair<FVector2D, FVector2D>> Plane = {
		{ FVector2D(0, 0), FVector2D(0.5, 1.0) }, { FVector2D(400, 0), FVector2D(1.5, 1.0) }, { FVector2D(0, 400), FVector2D(0.5, 0.0) }, { FVector2D(400, 400), FVector2D(1.5, 0.0) } };
	if (TestTrue(TEXT("a texture laid flat across the top is a plane"), DreamCity::Project::FitTexture(Plane, U, V, Origin)))
	{
		TestTrue(TEXT("a unit a piece along it, down it the other way"), U.Equals(FVector2D(1.0 / 400.0, 0), 1e-12) && V.Equals(FVector2D(0, -1.0 / 400.0), 1e-12)
			&& Origin.Equals(FVector2D(0.5, 1.0), 1e-9));
	}
	TestFalse(TEXT("samples on a line are no plane"), DreamCity::Project::FitTexture({ { FVector2D(0, 0), FVector2D(0, 0) }, { FVector2D(1, 1), FVector2D(1, 1) }, { FVector2D(2, 2), FVector2D(2, 2) } }, U, V, Origin));
	TArray<TPair<FVector2D, FVector2D>> Islands = Plane;
	Islands.Add({ FVector2D(200, 200), FVector2D(0.9, 0.9) });
	TestFalse(TEXT("islands are no plane"), DreamCity::Project::FitTexture(Islands, U, V, Origin));

	// The Kyoto kit's tile, modelled lying down: its top textured a metre to a unit, along X and down Y.
	if (TestTrue(TEXT("the tile's top is read"), DreamCity::Project::AssetMeshes().TopTexture(TEXT("/DreamCity/Kits/Kyoto/SM_RoofTile"), FQuat::Identity, FVector::ZeroVector, U, V, Origin)))
	{
		TestTrue(FString::Printf(TEXT("as the kit lays its texture (u %s, v %s, from %s)"), *U.ToString(), *V.ToString(), *Origin.ToString()),
			U.Equals(FVector2D(0.01, 0), 1e-6) && V.Equals(FVector2D(0, -0.01), 1e-6) && Origin.Equals(FVector2D::ZeroVector, 1e-6));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCutPieceTest, "DreamCity.Grammar.KitMaterials.APieceCutOfflineKeepsWhatLiesOverItsClip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCutPieceTest::RunTest(const FString& Parameters)
{
	// The Kyoto roof tile, 91 cm square and modelled lying down, cut to the half of it below its diagonal.
	FDreamCityPlacedPiece Piece;
	Piece.Mesh = TEXT("/DreamCity/Kits/Kyoto/SM_RoofTile");
	Piece.Transform = FTransform(FVector(1000, 2000, 300));
	const FVector Origin = Piece.Transform.GetLocation();
	Piece.Clip = { Origin, Origin + FVector(91, 0, 0), Origin + FVector(0, 91, 0) };
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	if (!TestTrue(TEXT("the tile's mesh has a source to cut"), DreamCity::Project::CutPiece(Piece, Target)))
	{
		return false;
	}
	TestEqual(TEXT("no piece is laid"), Groups.Num(), 0);
	if (!TestEqual(TEXT("one surface, the tile's own material"), Surfaces.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("drawn in it"), Surfaces[0].Material, FString(TEXT("/DreamCity/Kits/Materials/MI_RoofTile")));
	double Up = 0;
	double Down = 0;
	const FDreamCitySurfaceMesh& Surface = Surfaces[0];
	for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
	{
		const FVector A(Surface.Positions[Surface.Indices[Index]]);
		const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
		const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
		for (const FVector& Corner : { A, B, C })
		{
			const FVector Local = Corner - Origin;
			if (Local.X < -1e-3 || Local.Y < -1e-3 || Local.X + Local.Y > 91.0 + 1e-3)
			{
				AddError(FString::Printf(TEXT("a corner at %s lies outside the clip"), *Local.ToString()));
				return false;
			}
		}
		// Wound out: what faces up is the tile's top, what faces down its bed.
		const FVector Out = FVector::CrossProduct(B - A, C - A) * 0.5;
		(Out.Z > 0 ? Up : Down) += FMath::Abs(Out.Z);
	}
	const double Half = 91.0 * 91.0 * 0.5;
	TestEqual(TEXT("its top covers the clip once"), Up, Half, Half * 1e-3);
	TestEqual(TEXT("and so does its bed"), Down, Half, Half * 1e-3);

	// A piece with no clip, or a mesh with no source, is not cut.
	Piece.Clip.Reset();
	TestFalse(TEXT("no clip, no cut"), DreamCity::Project::CutPiece(Piece, Target));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
