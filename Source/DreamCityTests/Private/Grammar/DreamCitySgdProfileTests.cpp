// Copyright DreamMoon. All Rights Reserved.

// Importing a shape grammar's road cross-section as a street profile: a sidewalk's slots laid across each sidewalk from the
// street line to the kerb, the left one mirrored, what lies past the kerb left out; a carriageway's across the road; each
// slot split along the road by its rules, props at their place across their slot and strips bent along the road. And City
// Sample's own sidewalk and road read and imported where the project has them.

#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCodes.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "DreamCitySgdImport.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySgdProfileTests
{
	FString Squash(const FString& Text)
	{
		FString Out;
		for (const TCHAR Character : Text)
		{
			if (Character != TEXT(' ') || !Out.EndsWith(TEXT(" ")))
			{
				Out.AppendChar(Character);
			}
		}
		return Out;
	}

	/** Whether the text, squashed, has a rule for Symbol that goes on as Rest: with or without the space the files align by. */
	bool Has(const FString& Text, const TCHAR* Symbol, const TCHAR* Rest)
	{
		return Text.Contains(FString(Symbol) + Rest) || Text.Contains(FString(Symbol) + TEXT(" ") + Rest);
	}

	FDreamCitySgdModule Module(const TCHAR* Symbol, const TCHAR* Mesh, const double Size, const FBox& Bounds, const bool bScalable = false)
	{
		FDreamCitySgdModule Out;
		Out.Symbol = Symbol;
		Out.Mesh = Mesh;
		Out.bMeshFound = Bounds.IsValid != 0;
		Out.Bounds = Bounds;
		Out.Size = Size;
		Out.bScalable = bScalable;
		Out.ForwardAxis = EAxis::X;
		return Out;
	}

	FDreamCitySgdModule Gap(const TCHAR* Symbol, const double Size)
	{
		FDreamCitySgdModule Out;
		Out.Symbol = Symbol;
		Out.Size = Size;
		return Out;
	}

	/**
	 * A sidewalk as City Sample draws one, its spline run reversed so its slots run from the street line out: paving and a
	 * lamp every 10 m most of the way across a 3 m sidewalk, a curb, and parked cars past it. The paving's module's name has
	 * a '-', as City Sample's do.
	 */
	FDreamCitySgdDefinition Sidewalk()
	{
		FDreamCitySgdDefinition Definition;
		Definition.Path = TEXT("/Game/Test/SGD_Test_Sidewalk.SGD_Test_Sidewalk");
		Definition.Description = TEXT("A test sidewalk.");
		Definition.Orientation = EDreamCitySgdOrientation::Horizontal;
		Definition.bUseGrammar = false;
		Definition.bReverseSpline = true;

		FDreamCitySgdRule& Paving = Definition.Rules.AddDefaulted_GetRef();
		Paving.Path = TEXT("/Game/Test/RULE_Test_Paving.RULE_Test_Paving");
		Paving.Grammar = TEXT("1-5A*");
		Paving.Modules.Add(Module(TEXT("1-5A"), TEXT("/Game/Test/SM_Paving"), 140, FBox(FVector(0, 0, -12), FVector(140, 300, 0)), true));

		FDreamCitySgdRule& Lamps = Definition.Rules.AddDefaulted_GetRef();
		Lamps.Path = TEXT("/Game/Test/RULE_Test_Lampost.RULE_Test_Lampost");
		Lamps.Grammar = TEXT("[gap, A]*");
		Lamps.PositionOnSlot = 0.84;
		Lamps.Modules.Add(Module(TEXT("A"), TEXT("/Game/Test/SM_Lamp"), 40, FBox(FVector(-20, -20, 0), FVector(20, 20, 800))));
		Lamps.Modules.Add(Gap(TEXT("gap"), 960));

		FDreamCitySgdRule& Curb = Definition.Rules.AddDefaulted_GetRef();
		Curb.Path = TEXT("/Game/Test/RULE_Test_Road_Curb.RULE_Test_Road_Curb");
		Curb.Grammar = TEXT("M*");
		FDreamCitySgdModule Stone = Module(TEXT("M"), TEXT("/Game/Test/SM_Curb"), 500, FBox(ForceInit), true);
		Stone.PivotOffset = FVector(-250, -35, 0);
		Curb.Modules.Add(Stone);

		FDreamCitySgdRule& Cars = Definition.Rules.AddDefaulted_GetRef();
		Cars.Path = TEXT("/Game/Test/RULE_Test_Parked_Cars.RULE_Test_Parked_Cars");
		Cars.Grammar = TEXT("V*");
		Cars.Modules.Add(Module(TEXT("V"), TEXT("/Game/Test/SM_Car"), 726, FBox(FVector(-250, -100, 0), FVector(250, 100, 150))));

		Definition.Slots.Add({ TEXT("Sidewalk"), 300, false, false, FVector(0, 0, 15), false, { 0, 1 } });
		Definition.Slots.Add({ TEXT("Curb"), 70, false, true, FVector(0, 0, 11), false, { 2 } });
		Definition.Slots.Add({ TEXT("Cars"), 200, false, true, FVector(0, 0, 8), false, { 3 } });
		return Definition;
	}

	/** A carriageway: a lane either side of a separator, its yellow lines near either edge of it, a little over the road. */
	FDreamCitySgdDefinition Carriageway()
	{
		FDreamCitySgdDefinition Definition;
		Definition.Path = TEXT("/Game/Test/SGD_Test_Road.SGD_Test_Road");
		Definition.Orientation = EDreamCitySgdOrientation::Horizontal;
		Definition.MainGrammar = TEXT("C,Sep,C");
		Definition.MinimumSize = 841;

		FDreamCitySgdRule& Lane = Definition.Rules.AddDefaulted_GetRef();
		Lane.Path = TEXT("/Game/Test/RULE_Test_Lane.RULE_Test_Lane");
		Lane.Grammar = TEXT("A*");
		Lane.Modules.Add(Module(TEXT("A"), TEXT("/Game/Test/SM_Lane"), 500, FBox(ForceInit), true));
		for (const double Place : { 0.02, 0.98 })
		{
			FDreamCitySgdRule& Line = Definition.Rules.AddDefaulted_GetRef();
			Line.Path = Place < 0.5 ? TEXT("/Game/Test/RULE_Test_Line_L.RULE_Test_Line_L") : TEXT("/Game/Test/RULE_Test_Line_R.RULE_Test_Line_R");
			Line.Grammar = TEXT("Y*");
			Line.PositionOnSlot = Place;
			Line.PositionOffset = FVector(0, 0, 2);
			Line.Scale = FVector(1, 0.08, 1);
			Line.Modules.Add(Module(TEXT("Y"), TEXT("/Game/Test/SM_Line"), 400, FBox(FVector(-200, -50, 0), FVector(200, 50, 1))));
		}
		Definition.Slots.Add({ TEXT("C"), 400, true, false, FVector::ZeroVector, false, { 0 } });
		Definition.Slots.Add({ TEXT("Sep"), 40, false, true, FVector(0, 0, 1.5), false, { 1, 2 } });
		return Definition;
	}

	/** The test definitions' meshes that are in the project; not the curb's or the lane's. */
	class FTestMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const TPair<const TCHAR*, FBox> Known[] = {
				{ TEXT("/Game/Test/SM_Paving"), FBox(FVector(0, 0, -12), FVector(140, 300, 0)) },
				{ TEXT("/Game/Test/SM_Lamp"), FBox(FVector(-20, -20, 0), FVector(20, 20, 800)) },
				{ TEXT("/Game/Test/SM_Line"), FBox(FVector(-200, -50, 0), FVector(200, 50, 1)) },
			};
			for (const TPair<const TCHAR*, FBox>& Each : Known)
			{
				if (Path == Each.Key)
				{
					OutBounds = Each.Value;
					return true;
				}
			}
			return false;
		}
	};

	/** A road section 20 m across: a 12 m carriageway, a 4 m sidewalk either side, 30 m long. */
	FDreamCityRoadSection Section()
	{
		FDreamCityRoadSection Out;
		Out.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("Road")).Build();
		Out.Seed = 7;
		Out.Width = 2000.0;
		Out.Length = 3000.0;
		Out.Values = { { DreamCity::RoadValues::Width, 1200.0 }, { DreamCity::RoadValues::Sidewalk, 400.0 }, { DreamCity::RoadValues::Length, 3000.0 } };
		return Out;
	}

	/** Compiles the kit -- the meshes not in the project its only complaint -- and the profile against it. */
	bool Compile(FAutomationTestBase& Test, const FDreamCitySgdImport& Import, const TCHAR* Kit, const TCHAR* Profile, FDreamCityKit& OutKit, FDreamCityGrammarIR& OutProfile)
	{
		const FTestMeshes Meshes;
		const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Import.Kit, &Meshes);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Code != DreamCity::DckCodes::MeshNotFound)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityKit* Found = Compiled.Find(Kit);
		if (!Test.TestNotNull(TEXT("the kit, by its package"), Found))
		{
			return false;
		}
		OutKit = *Found;
		return DreamCityTests::Grammar::CompileGrammar(Test, Import.Grammar, Profile, OutProfile, Found);
	}
}

using namespace DreamCitySgdProfileTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdSidewalkTest, "DreamCity.Grammar.Sgd.ASidewalksCrossSectionDressesEachSidewalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdSidewalkTest::RunTest(const FString& Parameters)
{
	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Sidewalk(), TEXT("@game/kits/TestWalk"), TEXT("TestWalk"), TEXT("\r\n"));
	for (const FString& Error : Import.Errors)
	{
		AddError(Error);
	}
	if (!Import.IsValid())
	{
		return false;
	}
	TestTrue(TEXT("a profile, of each sidewalk: its slots hold a curb"), Import.bProfile && Import.Part == EDreamCitySgdPart::Sidewalk);

	// Across each sidewalk from the street line to the kerb, the left one the other way round; the cars past the kerb left out.
	const FString Profile = Squash(Import.Grammar);
	TestTrue(TEXT("the header names the kit"), Profile.Contains(TEXT("/// A test sidewalk.\r\nprofile TestWalk(Kit = \"@game/kits/TestWalk\")")));
	TestTrue(TEXT("the section split as the library's are"), Profile.Contains(TEXT("Section -> split(X) \"[RightWalk][Road][LeftWalk]\"")));
	TestTrue(TEXT("the right sidewalk from its street line to its kerb"), Has(Profile, TEXT("RightWalk"), TEXT("(Size = road.sidewalk) -> split(X) \"[Right_Sidewalk][Right_Curb]\"")));
	TestTrue(TEXT("the left one from its kerb to its street line"), Has(Profile, TEXT("LeftWalk"), TEXT("(Size = road.sidewalk) -> split(X) \"[Left_Curb][Left_Sidewalk]\"")));
	TestTrue(TEXT("nothing on the carriageway"), Has(Profile, TEXT("Road"), TEXT("(Size = road.width, Scalable) -> nil")));
	TestFalse(TEXT("no cars"), Profile.Contains(TEXT("Cars_")) || Import.Kit.Contains(TEXT("SM_Car")));
	const FString LeftOut = FString::Join(Import.LeftOut, TEXT("\n"));
	TestTrue(TEXT("which is said"), LeftOut.Contains(TEXT("Slot Cars lies past the kerb")) && Profile.Contains(TEXT("// Left out:")));
	TestTrue(TEXT("the widest slot takes up what is left, and that is said"), Has(Profile, TEXT("Right_Sidewalk"), TEXT("(Size = 300cm, Scalable) -> Right_Sidewalk_R1 Right_Sidewalk_R2"))
		&& LeftOut.Contains(TEXT("Sidewalk, the widest")));

	// Along the road: the paving a strip bent along it, its module's '-' a '_'; the lamps at their place across, mirrored on
	// the left; the curb, a mirrored slot, mirrored on the right and not on the left.
	TestTrue(TEXT("the paving fills its cells, bent along the road"), Profile.Contains(TEXT("Right_Sidewalk_R1 -> split(Y) \"[Right_Sidewalk_R1_1_5A]*\""))
		&& Has(Profile, TEXT("Right_Sidewalk_R1_1_5A"), TEXT("(Size = 140cm, Scalable) -> mesh(Kit.Paving, Fit = Deform)")));
	TestTrue(TEXT("a lamp most of the way across on the right"), Has(Profile, TEXT("Right_Sidewalk_R2_A"), TEXT("(Size = 40cm) -> mesh(Kit.Lamp, Fit = None, Place = 0.84)")));
	TestTrue(TEXT("and as far from the street line on the left, mirrored"), Has(Profile, TEXT("Left_Sidewalk_R2_A"), TEXT("(Size = 40cm) -> mesh(Kit.Lamp, Fit = None, Place = 0.16, Mirror = true)")));
	TestTrue(TEXT("a gap is a gap"), Has(Profile, TEXT("Right_Sidewalk_R2_gap"), TEXT("(Size = 960cm) -> nil")));
	TestTrue(TEXT("the curb, 4 cm below the sidewalk's top"), Has(Profile, TEXT("Right_Curb_M"), TEXT("(Size = 500cm, Scalable) -> mesh(Kit.Curb, Fit = Deform, Mirror = true, Offset = (0, 0, -4cm))"))
		&& Has(Profile, TEXT("Left_Curb_M"), TEXT("(Size = 500cm, Scalable) -> mesh(Kit.Curb, Fit = Deform, Offset = (0, 0, -4cm))")));

	// The kit: in the section's axes, the lamp at its own size with its origin where the module puts it, the curb sized from
	// its slot and its module where its mesh is not in the project.
	const FString Kit = Squash(Import.Kit);
	TestTrue(TEXT("the lamp's slot"), Kit.Contains(TEXT("Lamp { Mesh = \"/Game/Test/SM_Lamp\"; Size = (40cm, 40cm, 800cm); Pivot = (33.6cm, 20cm, 0); Forward = -Y; Up = X; }")));
	TestTrue(TEXT("the curb's"), Kit.Contains(TEXT("Curb { Mesh = \"/Game/Test/SM_Curb\"; Size = (70cm, 500cm); Pivot = (70cm, 0, 0); Forward = -Y; Up = X; }")));
	TestEqual(TEXT("the curb's mesh is not in the project"), FString::Join(Import.MissingMeshes, TEXT(" ")), FString(TEXT("/Game/Test/SM_Curb")));

	// Laid on a road: the lamps 0.84 of the way across the 3.3 m of sidewalk the curb leaves, from each street line.
	FDreamCityKit Built;
	FDreamCityGrammarIR Compiled;
	if (!Compile(*this, Import, TEXT("@game/kits/TestWalk"), TEXT("TestWalk"), Built, Compiled))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::ExpandProfile(Section(), Compiled, Built);
	TestFalse(FString::Printf(TEXT("it dresses the road without errors:\n%s"), *DreamCityTests::Grammar::DescribeDiagnostics(Output.Diagnostics)), Output.HasErrors());
	int32 Right = 0;
	int32 Left = 0;
	int32 Pavings = 0;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		const FVector At = Instance.Transform.GetLocation();
		if (Instance.Slot == TEXT("Lamp"))
		{
			const bool bRight = At.X < 1000.0;
			(bRight ? Right : Left) += 1;
			const double FromLine = bRight ? At.X : 2000.0 - At.X;
			TestTrue(FString::Printf(TEXT("a lamp 2.772 m from its street line (%s)"), *At.ToString()), FMath::IsNearlyEqual(FromLine, 277.2, 0.5));
		}
		Pavings += Instance.Slot == TEXT("Paving") ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("lamps along both sidewalks (%d, %d)"), Right, Left), Right >= 2 && Right == Left);
	TestTrue(TEXT("and paving"), Pavings > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdCarriagewayTest, "DreamCity.Grammar.Sgd.ACarriagewaysCrossSectionDressesTheRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdCarriagewayTest::RunTest(const FString& Parameters)
{
	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Carriageway(), TEXT("@game/kits/TestRoad"), TEXT("TestRoad"), TEXT("\r\n"));
	for (const FString& Error : Import.Errors)
	{
		AddError(Error);
	}
	if (!Import.IsValid())
	{
		return false;
	}
	TestTrue(TEXT("a profile of the carriageway: no slot holds a curb"), Import.bProfile && Import.Part == EDreamCitySgdPart::Road);
	const FString Profile = Squash(Import.Grammar);
	TestTrue(TEXT("no narrower than its shortest width"), Profile.Contains(TEXT("profile TestRoad(Kit = \"@game/kits/TestRoad\", MinWidth = 841cm)")));
	TestTrue(TEXT("the carriageway split as the main grammar says"), Has(Profile, TEXT("Road"), TEXT("(Size = road.width, Scalable) -> split(X) \"[Road_C][Road_Sep][Road_C]\"")));
	TestTrue(TEXT("the sidewalks bare"), Has(Profile, TEXT("RightWalk"), TEXT("(Size = road.sidewalk) -> nil")) && Has(Profile, TEXT("LeftWalk"), TEXT("(Size = road.sidewalk) -> nil")));
	TestTrue(TEXT("the separator's two rules"), Has(Profile, TEXT("Road_Sep"), TEXT("(Size = 40cm) -> Road_Sep_R1 Road_Sep_R2")));
	TestTrue(TEXT("its lines at their places, mirrored as its slot is, 2 cm over the road and 1.5 cm more for the slot"),
		Has(Profile, TEXT("Road_Sep_R1_Y"), TEXT("(Size = 400cm) -> mesh(Kit.Line, Fit = None, Place = 0.98, Mirror = true, Offset = (0, 0, 3.5cm))"))
		&& Has(Profile, TEXT("Road_Sep_R2_Y"), TEXT("(Size = 400cm) -> mesh(Kit.Line_2, Fit = None, Place = 0.02, Mirror = true, Offset = (0, 0, 3.5cm))")));
	const FString Kit = Squash(Import.Kit);
	TestTrue(TEXT("a line's slot scaled as its rule says: 8 cm across"), Kit.Contains(TEXT("Size = (8cm, 400cm, 1cm)")));

	FDreamCityKit Built;
	FDreamCityGrammarIR Compiled;
	if (!Compile(*this, Import, TEXT("@game/kits/TestRoad"), TEXT("TestRoad"), Built, Compiled))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::ExpandProfile(Section(), Compiled, Built);
	TestFalse(FString::Printf(TEXT("it dresses the road without errors:\n%s"), *DreamCityTests::Grammar::DescribeDiagnostics(Output.Diagnostics)), Output.HasErrors());
	int32 Lines = 0;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		const FVector At = Instance.Transform.GetLocation();
		if (Instance.Slot == TEXT("Line") || Instance.Slot == TEXT("Line_2"))
		{
			++Lines;
			TestTrue(FString::Printf(TEXT("a line on the separator, in the road's middle (%s)"), *At.ToString()), FMath::Abs(At.X - 1000.0) < 25.0);
		}
	}
	TestTrue(FString::Printf(TEXT("two lines along the separator (%d)"), Lines), Lines >= 14);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdCitySampleStreetsTest, "DreamCity.Grammar.Sgd.ReadsAndImportsCitySamplesStreets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdCitySampleStreetsTest::RunTest(const FString& Parameters)
{
	// City Sample's content is never part of DreamCity: a project that has its PCG plugin reads the real definitions, any
	// other has nothing to read.
	const FString Walk = TEXT("/CitySamplePCG/PCG/DataAssets/Roads/Sidewalk_A/SGD_Sidewalk_A");
	const FString Road = TEXT("/CitySamplePCG/PCG/DataAssets/Roads/Road_City/SGD_Road_City");
	if (!FPackageName::MountPointExists(TEXT("/CitySamplePCG/")) || !FPackageName::DoesPackageExist(Walk) || !FPackageName::DoesPackageExist(Road))
	{
		AddInfo(TEXT("City Sample's PCG plugin is not in this project, so there is no road cross-section to read: skipped"));
		return true;
	}
	const auto Imported = [this](const FString& Path, const TCHAR* Kit, const TCHAR* Name, FDreamCitySgdImport& Out)
	{
		FDreamCitySgdDefinition Definition;
		FString Error;
		if (!TestTrue(FString::Printf(TEXT("%s reads: %s"), *Path, *Error), DreamCity::Sgd::Read(Path, Definition, Error)))
		{
			return false;
		}
		TestTrue(TEXT("a road's cross-section"), Definition.Orientation == EDreamCitySgdOrientation::Horizontal);
		Out = DreamCity::Sgd::Write(Definition, Kit, Name);
		for (const FString& Each : Out.Errors)
		{
			AddError(Each);
		}
		if (!Out.IsValid())
		{
			return false;
		}
		// The kit compiles with the project's meshes, those not here its only complaint, and the profile against it.
		const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Out.Kit, &DreamCity::Project::AssetMeshes());
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Code != DreamCity::DckCodes::MeshNotFound)
			{
				AddError(Diagnostic.ToString());
			}
		}
		FDreamCityGrammarIR Profile;
		return DreamCityTests::Grammar::CompileGrammar(*this, Out.Grammar, Name, Profile, Compiled.Find(Kit));
	};

	FDreamCitySgdImport Sidewalk;
	if (Imported(Walk, TEXT("@game/kits/Sidewalk_A"), TEXT("Sidewalk_A"), Sidewalk))
	{
		const FString Profile = Squash(Sidewalk.Grammar);
		TestTrue(TEXT("Sidewalk_A dresses each sidewalk"), Sidewalk.Part == EDreamCitySgdPart::Sidewalk);
		TestTrue(TEXT("its sidewalk and its curb, from the street line"), Has(Profile, TEXT("RightWalk"), TEXT("(Size = road.sidewalk) -> split(X) \"[Right_Sidewalk][Right_Curb]\"")));
		TestTrue(TEXT("its parked cars left out"), FString::Join(Sidewalk.LeftOut, TEXT("\n")).Contains(TEXT("Slot Cars lies past the kerb")));
		TestTrue(TEXT("its street lamps most of the way across"), Profile.Contains(TEXT("mesh(Kit.StreetLamp_A_Pole_Large, Fit = None, Place = 0.8421)")));
		TestTrue(TEXT("a scanned mesh's slot named after its folder"), Profile.Contains(TEXT("mesh(Kit.Fire_Hydrant_02, Fit = None, Place = 0.8)")));
		TestTrue(TEXT("a piece whose mesh is not here stands in at its slot's width and its module's length, and that is said"),
			Squash(Sidewalk.Kit).Contains(TEXT("StreetLamp_A_Pole_Large { Mesh = \"/Game/Prop/Kit_StreetLamp_A/Mesh/SM_StreetLamp_A_Pole_Large\"; Size = (300cm, 1500cm);"))
			&& FString::Join(Sidewalk.LeftOut, TEXT("\n")).Contains(TEXT("Run the import again once they are brought in")));
		TestTrue(TEXT("its paving's modules written as a .dcg can"), Profile.Contains(TEXT("_1_5A")));
	}
	FDreamCitySgdImport Carriageway;
	if (Imported(Road, TEXT("@game/kits/Road_City"), TEXT("Road_City"), Carriageway))
	{
		const FString Profile = Squash(Carriageway.Grammar);
		TestTrue(TEXT("Road_City dresses the carriageway"), Carriageway.Part == EDreamCitySgdPart::Road);
		TestTrue(TEXT("a lane either side of the separator"), Profile.Contains(TEXT("split(X) \"[Road_C][Road_Sep][Road_C]\"")));
		TestTrue(TEXT("no narrower than City Sample says"), Profile.Contains(TEXT("MinWidth = 841cm")));
	}
	return true;
}

#endif
