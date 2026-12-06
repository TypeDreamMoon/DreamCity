// Copyright DreamMoon. All Rights Reserved.

// A far box's facade (Far.md, Its facades): the storeys, bays and card its building's windows give it; cards alike kept once;
// each window of a baked town lit far away as it is near -- its use and its building's random always, its shop's hours and its
// household nearly always; the far master drawing it by the same code and the collection's parameters; and the far view
// drawing the city's cards.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarFacades.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarFacadesTests
{
	namespace Far = DreamCity::Far;

	/** A window on a box's face, its origin the middle of its bottom Inset cm in: its mesh Width by Height, its X along the
	 *  face. */
	Far::FFarWindow WindowOn(const FDreamCityFarMass& Mass, const int32 Face, const double U, const double Z, const double Width, const double Height,
		const FVector3f& Light, const double Ground)
	{
		Far::FFacePoint At;
		At.Face = Face;
		At.U = U;
		At.Z = Z;
		At.Depth = 15.0;
		const FVector Origin = Far::FacePointOf(Mass, At);
		Far::FFacePoint Next = At;
		Next.U += 100.0;
		const FVector Along = (Far::FacePointOf(Mass, Next) - Origin).GetSafeNormal();
		Far::FFarWindow Window;
		Window.Lot = Mass.Lot;
		Window.Transform = FTransform(FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).Rotator(), Origin);
		Window.Origin = Origin;
		Window.Mesh = FBox(FVector(-Width * 0.5, -5.0, 0.0), FVector(Width * 0.5, 5.0, Height));
		Window.Light = Light;
		Window.Rise = static_cast<float>(Origin.Z - Ground);
		return Window;
	}

	/** A box 20 by 10 m, 15 m high, turned 30 degrees, 50 cm over its lot's ground at 0: a row of shops' fronts along its
	 *  +X face's ground floor, four storeys of homes' windows 3 m apart over it from 5.1 m up on its +X and -Y faces, a bay
	 *  2.5 m from 40 cm along each. */
	FDreamCityFarMass Box(const FDreamCityId& Lot, const FVector3f& Base)
	{
		FDreamCityFarMass Mass;
		Mass.Lot = Lot;
		Mass.Base = Base;
		Mass.Half = FVector2f(1000.0f, 500.0f);
		Mass.Yaw = 30.0f;
		Mass.Height = 1500.0f;
		return Mass;
	}

	void AddWindows(const FDreamCityFarMass& Mass, TArray<Far::FFarWindow>& Out)
	{
		namespace Windows = DreamCity::Windows;
		for (const int32 Face : { 0, 3 })
		{
			const int32 Bays = FMath::FloorToInt32((Far::FaceLength(Mass, Face) - 40.0) / 250.0);
			for (int32 Bay = 0; Bay < Bays; ++Bay)
			{
				const double Middle = 40.0 + Bay * 250.0 + 125.0;
				if (Face == 0)
				{
					Out.Add(WindowOn(Mass, Face, Middle, 30.0, 200.0, 300.0, FVector3f(Windows::Shop, 0.25f, 777.0f), Mass.Base.Z - 50.0));
				}
				for (int32 Row = 0; Row < 4; ++Row)
				{
					Out.Add(WindowOn(Mass, Face, Middle, 510.0 + Row * 300.0, 120.0, 150.0, FVector3f(Windows::Home, 0.25f, 0.5f), Mass.Base.Z - 50.0));
				}
			}
		}
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarFacadeGridTest, "DreamCity.Far.Facades.ABoxsWindowsGiveItsStoreysItsBaysAndItsCard",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarFacadeGridTest::RunTest(const FString& Parameters)
	{
		namespace Windows = DreamCity::Windows;
		TArray<FDreamCityFarMass> Masses = { Box(FDreamCityId(EDreamCityIdKind::Lot, 7), FVector3f(1000.0f, 2000.0f, 50.0f)) };
		TArray<Far::FFarWindow> Placed;
		AddWindows(Masses[0], Placed);
		TArray<FDreamCityFarStoreys> Storeys;
		TArray<uint8> Cards;
		TestEqual(TEXT("two cards: its shops' fronts' and its homes'"), Far::SetFacades(Masses, Placed, Storeys, Cards), 2);
		TestEqual(TEXT("their texels"), Cards.Num(), 2 * Far::CardTexels);
		const FDreamCityFarFacade& Facade = Masses[0].Facade;
		if (!TestEqual(TEXT("two runs of storeys"), Facade.Runs, 2) || !TestEqual(TEXT("the first the city's first"), Facade.First, 0) || !TestEqual(TEXT("kept"), Storeys.Num(), 2))
		{
			return false;
		}
		const FDreamCityFarStoreys& Shops = Storeys[0];
		const FDreamCityFarStoreys& Homes = Storeys[1];
		TestEqual(TEXT("its shops' fronts a storey"), Shops.Count, 1);
		TestEqual(TEXT("on its +X face alone"), static_cast<int32>(Shops.Faces), 1 << 0);
		TestTrue(FString::Printf(TEXT("round its fronts, under its homes' (%.0f from %.0f)"), Shops.Height, Shops.Bottom), Shops.Bottom <= 30.0f && Shops.Bottom + Shops.Height >= 330.0f
			&& Shops.Bottom < Homes.Bottom);
		TestEqual(TEXT("its homes' storeys"), Homes.Count, 4);
		TestEqual(TEXT("3 m apart"), Homes.Height, 300.0f, 1.0f);
		TestEqual(TEXT("its bay"), Homes.Bay, 250.0f, 1.0f);
		TestEqual(TEXT("its bays from 40 cm along"), Homes.Phase.X, 40.0f, 1.0f);
		TestTrue(FString::Printf(TEXT("from under its first windows (%.0f)"), Homes.Bottom), Homes.Bottom >= 360.0f && Homes.Bottom <= 510.0f);
		TestEqual(TEXT("on its +X and -Y faces"), static_cast<int32>(Homes.Faces), (1 << 0) | (1 << 3));
		TestTrue(TEXT("their cards apart"), Shops.Card != Homes.Card && Shops.Card >= 0 && Homes.Card >= 0);
		TestEqual(TEXT("homes"), Facade.Use, Windows::Home);
		TestEqual(TEXT("its shops' hours"), Facade.Hours, 777.0f);
		TestEqual(TEXT("its building's random"), Facade.Random, 0.25f);
		TestEqual(TEXT("its bottom 50 cm over its ground"), Facade.RiseBase, 50.0f, 0.5f);

		// The cards: glass at a window's middle, wall at its cell's edge.
		const auto Texel = [&Cards](const int32 Card, const int32 X, const int32 Y) { return Cards[Card * Far::CardTexels + FMath::Clamp(Y, 0, Far::CardSide - 1) * Far::CardSide + X]; };
		const int32 HomeY = FMath::FloorToInt32((510.0 + 75.0 - Homes.Bottom) / Homes.Height * Far::CardSide);
		TestEqual(TEXT("a home's window's middle glass"), Texel(Homes.Card, Far::CardSide / 2, HomeY), static_cast<uint8>(255));
		TestEqual(TEXT("its cell's edge wall"), Texel(Homes.Card, 1, HomeY), static_cast<uint8>(0));
		TestEqual(TEXT("a shop's front's middle glass"), Texel(Shops.Card, Far::CardSide / 2, FMath::FloorToInt32((180.0 - Shops.Bottom) / Shops.Height * Far::CardSide)),
			static_cast<uint8>(255));

		// Each window found in its cell, its origin and rise as they are, its light as it is.
		int32 Found = 0;
		int32 Off = 0;
		for (const Far::FFarWindow& Window : Placed)
		{
			const FVector Middle = Window.Transform.TransformPosition(Window.Mesh.GetCenter());
			Far::FFacadeCell Cell;
			if (!Far::CellAt(Masses[0], Storeys, Far::OnFace(Masses[0], Middle), Cell))
			{
				continue;
			}
			++Found;
			const Far::FFarWindowLight Lit = Far::WindowAt(Masses[0], Storeys, Cell);
			const bool bShop = Window.Light.X == Windows::Shop;
			const bool bAt = FVector::Dist(Lit.Pivot, Window.Transform.GetLocation()) < 2.0 && FMath::Abs(Lit.Rise - Window.Rise) < 2.0f;
			const bool bLight = Lit.Light.X == Window.Light.X && Lit.Light.Y == Window.Light.Y && (!bShop || Lit.Light.Z == Window.Light.Z);
			Off += bAt && bLight ? 0 : 1;
			if (!(bAt && bLight) && Off <= 3)
			{
				AddInfo(FString::Printf(TEXT("off: %s at %s, rise %.1f, found at %s, rise %.1f, lit %s"), *Window.Light.ToString(), *Window.Transform.GetLocation().ToString(),
					Window.Rise, *Lit.Pivot.ToString(), Lit.Rise, *Lit.Light.ToString()));
			}
		}
		TestEqual(TEXT("every window in a cell"), Found, Placed.Num());
		TestEqual(TEXT("each where it is and lit as it is"), Off, 0);

		// Above its storeys, on a face of none, and on its top: no cell.
		Far::FFacadeCell None;
		Far::FFacePoint High;
		High.Face = 0;
		High.U = 500.0;
		High.Z = 1700.0;
		TestFalse(TEXT("none over its storeys"), Far::CellAt(Masses[0], Storeys, High, None));
		High.Face = 1;
		High.Z = 700.0;
		TestFalse(TEXT("none on a face of no windows"), Far::CellAt(Masses[0], Storeys, High, None));
		High.Face = 3;
		High.Z = 200.0;
		TestFalse(TEXT("none on a face its shops' fronts are not on"), Far::CellAt(Masses[0], Storeys, High, None));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarFacadeCardsTest, "DreamCity.Far.Facades.CardsAlikeAreKeptOnceAndABoxOfNoWindowHasNone",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarFacadeCardsTest::RunTest(const FString& Parameters)
	{
		TArray<FDreamCityFarMass> Masses = {
			Box(FDreamCityId(EDreamCityIdKind::Lot, 1), FVector3f(0.0f, 0.0f, 50.0f)),
			Box(FDreamCityId(EDreamCityIdKind::Lot, 2), FVector3f(5000.0f, 0.0f, 50.0f)),
			Box(FDreamCityId(EDreamCityIdKind::Lot, 3), FVector3f(10000.0f, 0.0f, 50.0f)),
		};
		TArray<Far::FFarWindow> Placed;
		AddWindows(Masses[0], Placed);
		AddWindows(Masses[1], Placed);
		// A window of the third lot's far from its box: none on it.
		Placed.Add(WindowOn(Masses[2], 0, 500.0, 600.0, 120.0, 150.0, FVector3f(DreamCity::Windows::Home, 0.5f, 0.5f), 0.0));
		Placed.Last().Transform.AddToTranslation(FVector(0.0, 0.0, 5000.0));
		TArray<FDreamCityFarStoreys> Storeys;
		TArray<uint8> Cards;
		TestEqual(TEXT("two cards of two boxes alike"), Far::SetFacades(Masses, Placed, Storeys, Cards), 2);
		const FDreamCityFarFacade& First = Masses[0].Facade;
		const FDreamCityFarFacade& Second = Masses[1].Facade;
		bool bAlike = First.Runs == 2 && Second.Runs == 2;
		for (int32 Run = 0; bAlike && Run < First.Runs; ++Run)
		{
			bAlike &= Storeys[First.First + Run].Card == Storeys[Second.First + Run].Card;
		}
		TestTrue(TEXT("both drawn with them"), bAlike);
		TestEqual(TEXT("none of a box no window is on"), Masses[2].Facade.First, static_cast<int32>(INDEX_NONE));

		// Worked out again from the same windows: the same.
		TArray<FDreamCityFarMass> Again = Masses;
		TArray<FDreamCityFarStoreys> StoreysAgain;
		TArray<uint8> CardsAgain;
		Far::SetFacades(Again, Placed, StoreysAgain, CardsAgain);
		TestTrue(TEXT("the same cards"), Cards == CardsAgain);
		bool bSame = StoreysAgain.Num() == Storeys.Num();
		for (int32 Run = 0; bSame && Run < Storeys.Num(); ++Run)
		{
			const FDreamCityFarStoreys& A = Storeys[Run];
			const FDreamCityFarStoreys& B = StoreysAgain[Run];
			bSame &= A.Bottom == B.Bottom && A.Height == B.Height && A.Count == B.Count && A.Card == B.Card && A.Bay == B.Bay && A.Phase == B.Phase && A.Faces == B.Faces
				&& A.PivotU == B.PivotU && A.PivotZ == B.PivotZ;
		}
		const FDreamCityFarFacade& A = Again[0].Facade;
		TestTrue(TEXT("the same facades"), bSame && A.First == First.First && A.Runs == First.Runs && A.Inset == First.Inset && A.RiseBase == First.RiseBase
			&& A.Use == First.Use && A.Hours == First.Hours && A.Random == First.Random);
		return true;
	}

	/** The door town's houses with windows: a shop's front at the end of its ground floor, storeys of 3 m panes over it, a
	 *  shop down and homes up (as the life tests bake it). */
	UDreamCityData* BakeWindowTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Grammar = DreamCityTests::Doors::Grammar;
		Grammar = Grammar.Replace(TEXT("Upper(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)"),
			TEXT("Upper(Size = 1m, Scalable) -> split(Y) \"[Storey]*\"\n    Storey(Size = 3m) -> split(X) \"[Pane]*\"\n    Pane(Size = 3m) -> mesh(Kit.Window, Fit = Stretch)"));
		Grammar = Grammar.Replace(TEXT("Rest(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)"), TEXT("Rest(Size = 1m, Scalable) -> mesh(Kit.Window, Fit = Stretch)"));
		FString Kit = DreamCityTests::Doors::Kit;
		Kit = Kit.Replace(TEXT("    Panel   { Size = (3m, 3m, 20cm); }"), TEXT("    Panel   { Size = (3m, 3m, 20cm); }\n    Window  { Size = (3m, 3m, 10cm); Tags = \"window\"; }"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Grammar;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = Kit;
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };\n        Use = Shop;"));
		const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (Compiled.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarFacadeParityTest, "DreamCity.Far.Facades.EachWindowIsLitFarAwayAsItIsNear",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarFacadeParityTest::RunTest(const FString& Parameters)
	{
		namespace Windows = DreamCity::Windows;
		const TStrongObjectPtr<UDreamCityData> Data(BakeWindowTown(*this));
		if (!Data || !TestFalse(TEXT("its cards"), Data->FarCards.IsEmpty()))
		{
			return false;
		}
		TestEqual(TEXT("whole cards"), Data->FarCards.Num() % Far::CardTexels, 0);
		TMultiMap<FDreamCityId, const FDreamCityFarMass*> OfLot;
		for (const FDreamCityFarMass& Mass : Data->FarMasses)
		{
			OfLot.Add(Mass.Lot, &Mass);
		}
		TArray<FBox> MeshBoxes;
		for (const FDreamCityInstanceGroup& Group : Data->Instances)
		{
			const UStaticMesh* Mesh = Group.Mesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Group.Mesh);
			MeshBoxes.Add(Mesh ? Mesh->GetBoundingBox() : FBox(FVector(-10.0), FVector(10.0)));
		}
		// Each near window in its box's cell, nearest the face its box is: its light there far away.
		int32 Near = 0;
		int32 InCell = 0;
		int32 Shops = 0;
		int32 ShopsSame = 0;
		int32 Homes = 0;
		int32 HomesSame = 0;
		int32 UseOrBuildingOff = 0;
		int32 Hours = 0;
		int32 HoursSame = 0;
		for (int32 GroupIndex = 0; GroupIndex < Data->Instances.Num(); ++GroupIndex)
		{
			const FDreamCityInstanceGroup& Group = Data->Instances[GroupIndex];
			for (int32 Piece = 0; Piece < Group.Lights.Num(); ++Piece)
			{
				const FVector3f& Light = Group.Lights[Piece];
				if (Light.X < 0.5f || Light.X >= 4.5f)
				{
					continue;
				}
				++Near;
				const FVector Middle = Group.Transforms[Piece].TransformPosition(MeshBoxes[GroupIndex].GetCenter());
				TArray<const FDreamCityFarMass*, TInlineAllocator<4>> Boxes;
				OfLot.MultiFind(Group.Lots[Piece], Boxes);
				const FDreamCityFarMass* Best = nullptr;
				Far::FFacePoint BestAt;
				for (const FDreamCityFarMass* Mass : Boxes)
				{
					const Far::FFacePoint At = Far::OnFace(*Mass, Middle);
					if (!Best || FMath::Abs(At.Depth) < FMath::Abs(BestAt.Depth))
					{
						Best = Mass;
						BestAt = At;
					}
				}
				Far::FFacadeCell Cell;
				if (!Best || !Far::CellAt(*Best, Data->FarStoreys, BestAt, Cell))
				{
					continue;
				}
				++InCell;
				const Far::FFarWindowLight Lit = Far::WindowAt(*Best, Data->FarStoreys, Cell);
				UseOrBuildingOff += Lit.Light.X == Light.X && Lit.Light.Y == Light.Y ? 0 : 1;
				const bool bSame = Lit.Light == Light;
				// A front of a lot with no shop keeps a random of its own, which nothing far away has.
				if (Light.X == Windows::Shop && Light.Z >= 1.0f)
				{
					++Shops;
					ShopsSame += bSame ? 1 : 0;
				}
				else if (Light.X == Windows::Home)
				{
					++Homes;
					HomesSame += bSame ? 1 : 0;
					if (!bSame && Homes - HomesSame <= 4)
					{
						UE_LOG(LogTemp, Display, TEXT("DreamCityFarFacadesTests: home near %s rise %.1f at %s; far %s rise %.1f at %s (run %d row %d bay %d face %d)"), *Light.ToString(),
							Group.Grimes.IsValidIndex(Piece) ? Group.Grimes[Piece].Y : -1.0f, *Group.Transforms[Piece].GetLocation().ToString(), *Lit.Light.ToString(), Lit.Rise,
							*Lit.Pivot.ToString(), Cell.Run, Cell.Row, Cell.Bay, Cell.Face);
					}
				}
				// Lit hour by hour as it is near.
				const float NearRise = Group.Grimes.IsValidIndex(Piece) ? Group.Grimes[Piece].Y : 0.0f;
				for (int32 Hour = 0; Hour < 24; ++Hour)
				{
					++Hours;
					HoursSame += DreamCity::Night::WindowLit(Light, NearRise, Hour + 0.5) == DreamCity::Night::WindowLit(Lit.Light, Lit.Rise, Hour + 0.5) ? 1 : 0;
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCityFarFacadesTests: %d windows near, %d in a cell far; shops %d of %d alike, homes %d of %d; hours %d of %d alike"), Near, InCell,
			ShopsSame, Shops, HomesSame, Homes, HoursSame, Hours);
		TestTrue(TEXT("windows of shops and homes"), Shops > 0 && Homes > 0);
		TestTrue(TEXT("nearly every window in a cell far away"), InCell >= Near * 95 / 100);
		TestEqual(TEXT("each what it is for and of its building, far as near"), UseOrBuildingOff, 0);
		TestEqual(TEXT("each shop's front its hours"), ShopsSame, Shops);
		TestTrue(TEXT("nearly every home its household"), HomesSame >= Homes * 95 / 100);
		TestTrue(TEXT("lit as near nearly every hour"), HoursSame >= Hours * 95 / 100);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarFacadeMasterTest, "DreamCity.Far.Facades.TheFarMasterDrawsThemByTheCollectionsHour",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarFacadeMasterTest::RunTest(const FString& Parameters)
	{
		const UMaterial* Master = LoadObject<UMaterial>(nullptr, Far::MasterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!TestNotNull(TEXT("the far master"), Master) || !TestNotNull(TEXT("the collection"), Collection))
		{
			return false;
		}
		bool bCode = false;
		TSet<FName> Read;
		int32 Unknown = 0;
		for (const UMaterialExpression* Expression : Master->GetExpressions())
		{
			if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression); Custom && Custom->Description == TEXT("Far facade"))
			{
				bCode = Custom->Code == Far::FacadeCode() && Custom->AdditionalOutputs.Num() == 1;
			}
			if (const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression))
			{
				Read.Add(Parameter->ParameterName);
				Unknown += Parameter->Collection == Collection && Parameter->ParameterId == Collection->GetParameterId(Parameter->ParameterName) ? 0 : 1;
			}
		}
		TestTrue(TEXT("its facades drawn by the code as it is now: made again when it changes"), bCode);
		// A box of no facade lit at night as the light view lights it: never darker by night at full than at light.
		bool bUnfaced = false;
		for (const UMaterialExpression* Expression : Master->GetExpressions())
		{
			if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression); Custom && Custom->Description == TEXT("Far unfaced at night"))
			{
				const UMaterialExpressionCustom* Lite = Custom->Inputs.IsValidIndex(2) ? Cast<UMaterialExpressionCustom>(Custom->Inputs[2].Input.Expression) : nullptr;
				const UMaterialExpressionCustom* Faced = Custom->Inputs.IsValidIndex(1) ? Cast<UMaterialExpressionCustom>(Custom->Inputs[1].Input.Expression) : nullptr;
				bUnfaced = Lite && Lite->Description == TEXT("Far light windows") && Faced && Faced->Description == TEXT("Far facade") && Custom->Inputs[1].Input.OutputIndex == 1
					&& Custom->Code.Contains(TEXT("First < -0.5 ? LiteLit"));
			}
		}
		TestTrue(TEXT("a box of no facade lit at night by the share of its windows, as the light view lights it"), bUnfaced);
		TestTrue(TEXT("a household's random worked out by the code near windows have, as it is"), !Far::HouseholdInline().IsEmpty() && Far::FacadeCode().Contains(Far::HouseholdInline()));
		TestTrue(TEXT("by the hour, the night and the glows"), Read.Contains(DreamCity::Night::HourParameter) && Read.Contains(DreamCity::Night::Parameter)
			&& Read.Contains(DreamCity::Night::ShopGlowParameter) && Read.Contains(DreamCity::Night::WindowGlowParameter));
		TestEqual(TEXT("each the collection's own, as it is"), Unknown, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarFacadeDrawnTest, "DreamCity.Far.Facades.TheFarViewDrawsItsCitysCards",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarFacadeDrawnTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeWindowTown(*this));
		if (!Data)
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		if (!TestNotNull(TEXT("the city's far view"), Far))
		{
			return false;
		}
		for (int32 Step = 0; Step < 100 && Far->NumBoxes() == 0; ++Step)
		{
			World.Tick(0.05f);
			Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
		}
		TestTrue(TEXT("its boxes"), Far->NumBoxes() > 0);
		TestEqual(TEXT("its cards"), Far->NumCards(), Data->FarCards.Num() / Far::CardTexels);
		TestTrue(TEXT("some"), Far->NumCards() > 0);
		return true;
	}
}

#endif
