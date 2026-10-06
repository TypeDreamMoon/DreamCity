// Copyright DreamMoon. All Rights Reserved.

#include "Grammar/DreamCityGrammarTestUtils.h"

#include "DreamCityDcgCompiler.h"
#include "DreamCityRandom.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DreamCityTests::Grammar
{
	namespace
	{
		bool SameQuat(const FQuat& A, const FQuat& B)
		{
			return A.X == B.X && A.Y == B.Y && A.Z == B.Z && A.W == B.W;
		}
	}

	FString GrammarDirectory()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		return Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Grammar")) : FString();
	}

	bool LoadSource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource)
	{
		const FString Path = FPaths::Combine(GrammarDirectory(), FileName);
		if (!FFileHelper::LoadFileToString(OutSource, *Path))
		{
			Test.AddError(FString::Printf(TEXT("Could not read %s"), *Path));
			return false;
		}
		return true;
	}

	bool CompileGrammar(FAutomationTestBase& Test, const FString& Source, const FName Grammar, FDreamCityGrammarIR& OutGrammar, const FDreamCityKit* Kit)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Source, Grammar.ToString(), Kit);
		if (Result.HasErrors())
		{
			Test.AddError(FString::Printf(TEXT("%s does not compile:\n%s"), *Grammar.ToString(), *DescribeDiagnostics(Result.Diagnostics)));
			return false;
		}
		const FDreamCityGrammarIR* Found = Result.Find(Grammar);
		if (!Found)
		{
			Test.AddError(FString::Printf(TEXT("The source has no grammar %s"), *Grammar.ToString()));
			return false;
		}
		OutGrammar = *Found;
		return true;
	}

	uint64 CityRoot(const int64 Seed)
	{
		return DreamCity::SeedRoot(FDreamCityIdBuilder(EDreamCityIdKind::City).Text(TEXT("TestCity")).Build(), Seed);
	}

	FDreamCityLot MakeLot(const FString& Name, const TArray<FVector2D>& Polygon, const TArray<EDreamCityEdgeCategory>& Categories, const double Height, const int64 Seed)
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(Name).Build();
		Lot.Face = FDreamCityIdBuilder(EDreamCityIdKind::Face).Text(TEXT("TestBlock")).Build();
		Lot.Seed = DreamCity::SeedFor(CityRoot(Seed), Lot.Id);
		Lot.Polygon = Polygon;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			FDreamCityLotEdge& Edge = Lot.Edges.AddDefaulted_GetRef();
			Edge.Category = Categories.IsValidIndex(Index) ? Categories[Index] : EDreamCityEdgeCategory::Side;
			if (Edge.Category == EDreamCityEdgeCategory::Front)
			{
				Edge.Neighbor = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(FString::Printf(TEXT("road %s %d"), *Name, Index)).Build();
			}
		}
		Lot.Values.Add(TEXT("height"), Height);
		return Lot;
	}

	FDreamCityLot MakeRectLot(const FString& Name, const FVector2D& Origin, const double AngleDegrees, const double Width, const double Depth, const double Height,
		const TArray<EDreamCityEdgeCategory>& Categories, const int64 Seed)
	{
		const double Radians = FMath::DegreesToRadians(AngleDegrees);
		const FVector2D Along(FMath::Cos(Radians), FMath::Sin(Radians));
		const FVector2D Inward(-Along.Y, Along.X);
		const TArray<FVector2D> Polygon = { Origin, Origin + Along * Width, Origin + Along * Width + Inward * Depth, Origin + Inward * Depth };
		const TArray<EDreamCityEdgeCategory> Defaults = { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side };
		return MakeLot(Name, Polygon, Categories.IsEmpty() ? Defaults : Categories, Height, Seed);
	}

	FDreamCityKit KyotoKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Kyoto_A");
		// Posts are modelled with their origin at the foot of their centre line.
		Kit.AddSlot(TEXT("Post"), FVector(12, 280, 12), FVector(6, 0, 6));
		Kit.AddSlot(TEXT("NorenDoor"), FVector(182, 220, 6));
		Kit.AddSlot(TEXT("ShojiPanel"), FVector(91, 220, 4));
		Kit.AddSlot(TEXT("KoshiWindow"), FVector(91, 280, 8));
		Kit.AddSlot(TEXT("RoofTile"), FVector(91, 91, 6));
		return Kit;
	}

	FDreamCityKit NyKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("CitySample_CHA");
		Kit.AddSlot(TEXT("L00_CornerEx"), FVector(60, 480, 40));
		Kit.AddSlot(TEXT("L00_Foundation_02"), FVector(300, 480, 30));
		Kit.AddSlot(TEXT("L01_CornerEx"), FVector(60, 420, 40));
		Kit.AddSlot(TEXT("L01_WindowSmall_01"), FVector(150, 420, 30));
		Kit.AddSlot(TEXT("L01_Window_01"), FVector(300, 420, 30));
		for (int32 Level = 2; Level <= 9; ++Level)
		{
			Kit.AddSlot(*FString::Printf(TEXT("L%02d_CornerEx"), Level), FVector(60, 360, 40));
			Kit.AddSlot(*FString::Printf(TEXT("L%02d_Window_01"), Level), FVector(300, 360, 30));
		}
		Kit.AddSlot(TEXT("L02_Pilaster"), FVector(40, 360, 35));
		Kit.AddSlot(TEXT("L03_Window_02"), FVector(450, 360, 30));
		Kit.AddSlot(TEXT("L05_Window_02"), FVector(200, 360, 30));
		Kit.AddSlot(TEXT("L10_Cornice"), FVector(250, 300, 60));
		Kit.AddSlot(TEXT("L20_Parapet"), FVector(200, 120, 25));
		Kit.AddSlot(TEXT("RoofDeck"), FVector(400, 400, 10));
		return Kit;
	}

	TArray<FNamedLot> KyotoLots()
	{
		using ECategory = EDreamCityEdgeCategory;
		TArray<FNamedLot> Lots;
		Lots.Add({ TEXT("KyotoNarrow"), MakeRectLot(TEXT("KyotoNarrow"), FVector2D(2000, 1000), 0, 550, 1500, 560) });
		Lots.Add({ TEXT("KyotoStandard"), MakeRectLot(TEXT("KyotoStandard"), FVector2D(-5000, 3000), 30, 650, 1800, 700) });
		TArray<FVector2D> Corner = { FVector2D(0, 0), FVector2D(1100, 0), FVector2D(1100, 700), FVector2D(500, 900), FVector2D(0, 800) };
		for (FVector2D& Point : Corner)
		{
			Point += FVector2D(8000, -4000);
		}
		Lots.Add({ TEXT("KyotoCorner"), MakeLot(TEXT("KyotoCorner"), Corner, { ECategory::Front, ECategory::Front, ECategory::Back, ECategory::Back, ECategory::Side }, 560) });
		return Lots;
	}

	TArray<FNamedLot> NyLots()
	{
		using ECategory = EDreamCityEdgeCategory;
		TArray<FNamedLot> Lots;
		Lots.Add({ TEXT("NyBlock"), MakeRectLot(TEXT("NyBlock"), FVector2D(20000, 20000), -15, 1400, 1600, 4000) });
		TArray<FVector2D> Corner = { FVector2D(0, 0), FVector2D(1600, 0), FVector2D(1500, 1400), FVector2D(0, 1400) };
		for (FVector2D& Point : Corner)
		{
			Point += FVector2D(-20000, 5000);
		}
		Lots.Add({ TEXT("NyCorner"), MakeLot(TEXT("NyCorner"), Corner, { ECategory::Front, ECategory::Front, ECategory::Back, ECategory::Side }, 3600) });
		return Lots;
	}

	FDreamCityGrammarOutput ExpandForTest(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, const int64 Seed)
	{
		FDreamCityExpandOptions Options;
		Options.CitySeedRoot = CityRoot(Seed);
		Options.bRecordPaths = true;
		Options.bRecordScopes = true;
		return DreamCity::Grammar::Expand(Lot, Grammar, Kit, Options);
	}

	bool AreBitIdentical(const FDreamCityGrammarOutput& A, const FDreamCityGrammarOutput& B, FString& OutDifference)
	{
		if (A.Instances.Num() != B.Instances.Num() || A.Polygons.Num() != B.Polygons.Num() || A.RoofLines.Num() != B.RoofLines.Num()
			|| A.Diagnostics.Num() != B.Diagnostics.Num() || A.Scopes.Num() != B.Scopes.Num())
		{
			OutDifference = FString::Printf(TEXT("counts differ: %d/%d instances, %d/%d polygons, %d/%d roof lines, %d/%d diagnostics, %d/%d scopes"),
				A.Instances.Num(), B.Instances.Num(), A.Polygons.Num(), B.Polygons.Num(), A.RoofLines.Num(), B.RoofLines.Num(),
				A.Diagnostics.Num(), B.Diagnostics.Num(), A.Scopes.Num(), B.Scopes.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Instances.Num(); ++Index)
		{
			const FDreamCityGrammarInstance& Left = A.Instances[Index];
			const FDreamCityGrammarInstance& Right = B.Instances[Index];
			if (Left.Slot != Right.Slot || Left.Scope != Right.Scope || Left.Instance != Right.Instance || Left.Path != Right.Path
				|| Left.Transform.GetTranslation() != Right.Transform.GetTranslation() || Left.Transform.GetScale3D() != Right.Transform.GetScale3D()
				|| !SameQuat(Left.Transform.GetRotation(), Right.Transform.GetRotation()))
			{
				OutDifference = FString::Printf(TEXT("instance %d (%s) differs"), Index, *Left.Path);
				return false;
			}
		}
		for (int32 Index = 0; Index < A.Polygons.Num(); ++Index)
		{
			const FDreamCityGrammarPolygon& Left = A.Polygons[Index];
			const FDreamCityGrammarPolygon& Right = B.Polygons[Index];
			if (Left.Points != Right.Points || Left.Instance != Right.Instance || Left.Material != Right.Material)
			{
				OutDifference = FString::Printf(TEXT("polygon %d (%s) differs"), Index, *Left.Path);
				return false;
			}
		}
		for (int32 Index = 0; Index < A.RoofLines.Num(); ++Index)
		{
			if (A.RoofLines[Index].A != B.RoofLines[Index].A || A.RoofLines[Index].B != B.RoofLines[Index].B)
			{
				OutDifference = FString::Printf(TEXT("roof line %d differs"), Index);
				return false;
			}
		}
		for (int32 Index = 0; Index < A.Diagnostics.Num(); ++Index)
		{
			if (A.Diagnostics[Index].ToString() != B.Diagnostics[Index].ToString() || A.Diagnostics[Index].Count != B.Diagnostics[Index].Count)
			{
				OutDifference = FString::Printf(TEXT("diagnostic %d differs"), Index);
				return false;
			}
		}
		for (int32 Index = 0; Index < A.Scopes.Num(); ++Index)
		{
			if (A.Scopes[Index].Id != B.Scopes[Index].Id || A.Scopes[Index].Path != B.Scopes[Index].Path)
			{
				OutDifference = FString::Printf(TEXT("scope %d (%s) differs"), Index, *A.Scopes[Index].Path);
				return false;
			}
		}
		return true;
	}

	bool HasDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const int32 Line, const int32 Column)
	{
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (Diagnostic.Code == Code && (Line == 0 || Diagnostic.Line == Line) && (Column == 0 || Diagnostic.Column == Column))
			{
				return true;
			}
		}
		return false;
	}

	FString DescribeDiagnostics(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		TArray<FString> Lines;
		for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			Lines.Add(Diagnostic.ToString());
		}
		return Lines.IsEmpty() ? FString(TEXT("(no diagnostics)")) : FString::Join(Lines, TEXT("\n"));
	}
}
