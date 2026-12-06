// Copyright DreamMoon. All Rights Reserved.

#include "Grammar/DreamCityGrammarTestUtils.h"

#include "DreamCityDcgCompiler.h"
#include "DreamCityRandom.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"

namespace DreamCityTests::Grammar
{
	namespace
	{
		FString Number(double Value)
		{
			// No "-0.0000" against "0.0000" noise in the goldens.
			if (FMath::Abs(Value) < 5e-5)
			{
				Value = 0;
			}
			return FString::Printf(TEXT("%.4f"), Value);
		}

		FString Vector(const FVector& Value)
		{
			return FString::Printf(TEXT("[%s, %s, %s]"), *Number(Value.X), *Number(Value.Y), *Number(Value.Z));
		}

		FString Quoted(const FString& Text)
		{
			FString Escaped;
			for (const TCHAR Character : Text)
			{
				if (Character == TEXT('"') || Character == TEXT('\\'))
				{
					Escaped.AppendChar(TEXT('\\'));
					Escaped.AppendChar(Character);
				}
				else if (Character < 0x20)
				{
					Escaped += FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(Character));
				}
				else
				{
					Escaped.AppendChar(Character);
				}
			}
			return TEXT("\"") + Escaped + TEXT("\"");
		}

		bool SameQuat(const FQuat& A, const FQuat& B)
		{
			return A.X == B.X && A.Y == B.Y && A.Z == B.Z && A.W == B.W;
		}

		bool CompareJson(const TSharedPtr<FJsonValue>& Expected, const TSharedPtr<FJsonValue>& Actual, const FString& Where, const double Tolerance, FString& OutDifference)
		{
			if (!Expected.IsValid() || !Actual.IsValid() || Expected->Type != Actual->Type)
			{
				OutDifference = FString::Printf(TEXT("%s: the kinds of value differ"), *Where);
				return false;
			}
			switch (Expected->Type)
			{
			case EJson::Number:
				if (FMath::Abs(Expected->AsNumber() - Actual->AsNumber()) > Tolerance)
				{
					OutDifference = FString::Printf(TEXT("%s: expected %.4f, got %.4f"), *Where, Expected->AsNumber(), Actual->AsNumber());
					return false;
				}
				return true;
			case EJson::String:
				if (!Expected->AsString().Equals(Actual->AsString(), ESearchCase::CaseSensitive))
				{
					OutDifference = FString::Printf(TEXT("%s: expected \"%s\", got \"%s\""), *Where, *Expected->AsString(), *Actual->AsString());
					return false;
				}
				return true;
			case EJson::Boolean:
				if (Expected->AsBool() != Actual->AsBool())
				{
					OutDifference = FString::Printf(TEXT("%s: the flags differ"), *Where);
					return false;
				}
				return true;
			case EJson::Array:
			{
				const TArray<TSharedPtr<FJsonValue>>& Left = Expected->AsArray();
				const TArray<TSharedPtr<FJsonValue>>& Right = Actual->AsArray();
				if (Left.Num() != Right.Num())
				{
					OutDifference = FString::Printf(TEXT("%s: expected %d entries, got %d"), *Where, Left.Num(), Right.Num());
					return false;
				}
				for (int32 Index = 0; Index < Left.Num(); ++Index)
				{
					if (!CompareJson(Left[Index], Right[Index], FString::Printf(TEXT("%s[%d]"), *Where, Index), Tolerance, OutDifference))
					{
						return false;
					}
				}
				return true;
			}
			case EJson::Object:
			{
				const TSharedPtr<FJsonObject>& Left = Expected->AsObject();
				const TSharedPtr<FJsonObject>& Right = Actual->AsObject();
				TArray<FString> Keys;
				for (const auto& Pair : Left->Values)
				{
					Keys.Add(FString(*Pair.Key));
				}
				Keys.Sort();
				for (const FString& Key : Keys)
				{
					// Wording may change without the result changing.
					if (Key == TEXT("message"))
					{
						continue;
					}
					const TSharedPtr<FJsonValue> Got = Right->TryGetField(Key);
					if (!Got.IsValid())
					{
						OutDifference = FString::Printf(TEXT("%s.%s is missing"), *Where, *Key);
						return false;
					}
					if (!CompareJson(Left->TryGetField(Key), Got, Where + TEXT(".") + Key, Tolerance, OutDifference))
					{
						return false;
					}
				}
				if (Right->Values.Num() != Left->Values.Num())
				{
					OutDifference = FString::Printf(TEXT("%s has fields the golden does not"), *Where);
					return false;
				}
				return true;
			}
			default:
				return true;
			}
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

	FDreamCityDeformCurve BentCurve()
	{
		const FVector Corner(400.0, 0.0, 0.0);
		const FVector End = Corner + FVector(FMath::Cos(FMath::DegreesToRadians(60.0)), FMath::Sin(FMath::DegreesToRadians(60.0)), 0.0) * 400.0;
		return FDreamCityDeformCurve::Through({ FVector::ZeroVector, Corner, End }, { 0.0, 400.0, 800.0 });
	}

	bool AreNear(const FVector& A, const FVector& B, const double Tolerance)
	{
		return FVector::Dist(A, B) <= Tolerance;
	}

	FDreamCityGrammarOutput ExpandForTest(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, const int64 Seed)
	{
		FDreamCityExpandOptions Options;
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
				|| !SameQuat(Left.Transform.GetRotation(), Right.Transform.GetRotation()) || Left.Deform != Right.Deform
				|| Left.Grime != Right.Grime || Left.Rise != Right.Rise)
			{
				OutDifference = FString::Printf(TEXT("instance %d (%s) differs"), Index, *Left.Path);
				return false;
			}
		}
		if (A.Deforms.Num() != B.Deforms.Num())
		{
			OutDifference = FString::Printf(TEXT("%d against %d bent pieces"), A.Deforms.Num(), B.Deforms.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Deforms.Num(); ++Index)
		{
			const FDreamCityGrammarDeform& Left = A.Deforms[Index];
			const FDreamCityGrammarDeform& Right = B.Deforms[Index];
			if (Left.Curve.Stations != Right.Curve.Stations || Left.Curve.Points != Right.Curve.Points || Left.Curve.Sides != Right.Curve.Sides
				|| Left.Straight.GetTranslation() != Right.Straight.GetTranslation() || Left.Straight.GetScale3D() != Right.Straight.GetScale3D()
				|| !SameQuat(Left.Straight.GetRotation(), Right.Straight.GetRotation()))
			{
				OutDifference = FString::Printf(TEXT("what bends piece %d differs"), Index);
				return false;
			}
		}
		for (int32 Index = 0; Index < A.Polygons.Num(); ++Index)
		{
			const FDreamCityGrammarPolygon& Left = A.Polygons[Index];
			const FDreamCityGrammarPolygon& Right = B.Polygons[Index];
			if (Left.Points != Right.Points || Left.Instance != Right.Instance || Left.Material != Right.Material || Left.Mesh != Right.Mesh)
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
		if (A.Points.Num() != B.Points.Num())
		{
			OutDifference = FString::Printf(TEXT("%d against %d points"), A.Points.Num(), B.Points.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Points.Num(); ++Index)
		{
			const FDreamCityGrammarPoint& Left = A.Points[Index];
			const FDreamCityGrammarPoint& Right = B.Points[Index];
			if (Left.Tags != Right.Tags || Left.Instance != Right.Instance || Left.Transform.GetTranslation() != Right.Transform.GetTranslation()
				|| !SameQuat(Left.Transform.GetRotation(), Right.Transform.GetRotation()))
			{
				OutDifference = FString::Printf(TEXT("point %d (%s) differs"), Index, *Left.Path);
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

	FString ToGoldenJson(const FString& Grammar, const FString& Lot, const FDreamCityGrammarOutput& Output)
	{
		TStringBuilder<1024> Json;
		Json << TEXT("{\n  \"grammar\": ") << Quoted(Grammar) << TEXT(",\n  \"lot\": ") << Quoted(Lot) << TEXT(",\n  \"instances\": [");
		for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
		{
			const FDreamCityGrammarInstance& Instance = Output.Instances[Index];
			const FMatrix Matrix = Instance.Transform.ToMatrixWithScale();
			Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
				<< TEXT("{\"path\": ") << Quoted(Instance.Path)
				<< TEXT(", \"slot\": ") << Quoted(Instance.Slot.ToString())
				<< TEXT(", \"scope\": ") << Quoted(Instance.Scope.ToString())
				<< TEXT(", \"instance\": ") << Quoted(Instance.Instance.ToString())
				<< TEXT(", \"t\": ") << Vector(Instance.Transform.GetTranslation())
				<< TEXT(", \"x\": ") << Vector(Matrix.GetScaledAxis(EAxis::X))
				<< TEXT(", \"y\": ") << Vector(Matrix.GetScaledAxis(EAxis::Y))
				<< TEXT(", \"z\": ") << Vector(Matrix.GetScaledAxis(EAxis::Z)) << TEXT("}");
		}
		Json << TEXT("\n  ],\n  \"polygons\": [");
		for (int32 Index = 0; Index < Output.Polygons.Num(); ++Index)
		{
			const FDreamCityGrammarPolygon& Polygon = Output.Polygons[Index];
			Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
				<< TEXT("{\"path\": ") << Quoted(Polygon.Path)
				<< TEXT(", \"material\": ") << Quoted(Polygon.Material.ToString());
			if (!Polygon.Mesh.IsEmpty())
			{
				Json << TEXT(", \"mesh\": ") << Quoted(Polygon.Mesh);
			}
			Json << TEXT(", \"instance\": ") << Quoted(Polygon.Instance.ToString())
				<< TEXT(", \"points\": [");
			for (int32 Point = 0; Point < Polygon.Points.Num(); ++Point)
			{
				Json << (Point == 0 ? TEXT("") : TEXT(", ")) << Vector(Polygon.Points[Point]);
			}
			Json << TEXT("]}");
		}
		Json << TEXT("\n  ],\n  \"roofLines\": [");
		for (int32 Index = 0; Index < Output.RoofLines.Num(); ++Index)
		{
			const FDreamCityGrammarRoofLine& Line = Output.RoofLines[Index];
			Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
				<< TEXT("{\"kind\": ") << Quoted(Line.Kind == EDreamCityRoofLineKind::Ridge ? TEXT("ridge") : Line.Kind == EDreamCityRoofLineKind::Hip ? TEXT("hip") : TEXT("valley"))
				<< TEXT(", \"a\": ") << Vector(Line.A) << TEXT(", \"b\": ") << Vector(Line.B) << TEXT("}");
		}
		// Only a grammar that marks points has them in its golden, so the goldens of those that mark none stay as they were.
		if (!Output.Points.IsEmpty())
		{
			Json << TEXT("\n  ],\n  \"points\": [");
			for (int32 Index = 0; Index < Output.Points.Num(); ++Index)
			{
				const FDreamCityGrammarPoint& Point = Output.Points[Index];
				Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
					<< TEXT("{\"path\": ") << Quoted(Point.Path)
					<< TEXT(", \"tags\": ") << Quoted(FString::JoinBy(Point.Tags, TEXT(","), [](const FName Tag) { return Tag.ToString(); }))
					<< TEXT(", \"instance\": ") << Quoted(Point.Instance.ToString())
					<< TEXT(", \"t\": ") << Vector(Point.Transform.GetTranslation())
					<< TEXT(", \"x\": ") << Vector(Point.Transform.GetUnitAxis(EAxis::X)) << TEXT("}");
			}
		}
		// And only one that marks rooms has its rooms.
		if (!Output.Rooms.IsEmpty())
		{
			Json << TEXT("\n  ],\n  \"rooms\": [");
			for (int32 Index = 0; Index < Output.Rooms.Num(); ++Index)
			{
				const FDreamCityGrammarRoom& Room = Output.Rooms[Index];
				Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
					<< TEXT("{\"kind\": ") << Quoted(Room.Kind.ToString())
					<< TEXT(", \"scope\": ") << Quoted(Room.Scope.ToString())
					<< TEXT(", \"base\": ") << Number(Room.Base)
					<< TEXT(", \"height\": ") << Number(Room.Height)
					<< TEXT(", \"wall\": ") << Number(Room.Wall)
					<< TEXT(", \"polygon\": [");
				for (int32 Point = 0; Point < Room.Polygon.Num(); ++Point)
				{
					Json << (Point == 0 ? TEXT("") : TEXT(", ")) << Vector(FVector(Room.Polygon[Point], 0.0));
				}
				Json << TEXT("]}");
			}
		}
		Json << TEXT("\n  ],\n  \"diagnostics\": [");
		for (int32 Index = 0; Index < Output.Diagnostics.Num(); ++Index)
		{
			const FDreamCityDiagnostic& Diagnostic = Output.Diagnostics[Index];
			Json << (Index == 0 ? TEXT("\n    ") : TEXT(",\n    "))
				<< TEXT("{\"code\": ") << Quoted(Diagnostic.Code)
				<< TEXT(", \"severity\": ") << Quoted(FDreamCityDiagnostic::SeverityName(Diagnostic.Severity))
				<< TEXT(", \"line\": ") << Diagnostic.Line << TEXT(", \"column\": ") << Diagnostic.Column << TEXT(", \"count\": ") << Diagnostic.Count
				<< TEXT(", \"message\": ") << Quoted(Diagnostic.Message) << TEXT("}");
		}
		Json << TEXT("\n  ]\n}\n");
		return FString(Json.ToView());
	}

	bool CheckGolden(FAutomationTestBase& Test, const FString& Name, const FString& Json, const double Tolerance)
	{
		const FString Directory = GrammarDirectory();
		if (Directory.IsEmpty())
		{
			Test.AddError(TEXT("The DreamCity plugin directory is unknown, so there is nowhere to look for goldens."));
			return false;
		}
		const FString GoldenPath = FPaths::Combine(Directory, Name + TEXT(".json"));
		const FString ActualPath = GoldenPath + TEXT(".actual");
		const auto WriteActual = [&Json, &ActualPath]()
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(ActualPath), /*Tree=*/true);
			FFileHelper::SaveStringToFile(Json, *ActualPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		};

		FString GoldenText;
		if (!FFileHelper::LoadFileToString(GoldenText, *GoldenPath))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("No golden at %s. Wrote %s: review it and rename it over the golden."), *GoldenPath, *ActualPath));
			return false;
		}

		TSharedPtr<FJsonValue> Golden;
		TSharedPtr<FJsonValue> Actual;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GoldenText), Golden) || !Golden.IsValid())
		{
			Test.AddError(FString::Printf(TEXT("%s is not valid JSON"), *GoldenPath));
			return false;
		}
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Actual) || !Actual.IsValid())
		{
			Test.AddError(TEXT("The result does not serialize to valid JSON"));
			return false;
		}

		FString Difference;
		if (!CompareJson(Golden, Actual, Name, Tolerance, Difference))
		{
			WriteActual();
			Test.AddError(FString::Printf(TEXT("%s differs from its golden: %s. Wrote %s."), *Name, *Difference, *ActualPath));
			return false;
		}
		IFileManager::Get().Delete(*ActualPath, /*RequireExists=*/false, /*EvenReadOnly=*/false, /*Quiet=*/true);
		return true;
	}

	FTestBoxMesh::FTestBoxMesh()
	{
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		const TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		const TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		const TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		const TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		const TVertexInstanceAttributesRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
		const TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		UVs.SetNumChannels(2);
		const TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		const FPolygonGroupID Group = Description.CreatePolygonGroup();
		SlotNames[Group] = TEXT("Face");

		const FVector Box = Size();
		FVertexID Corners[8];
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			Corners[Corner] = Description.CreateVertex();
			Positions[Corners[Corner]] = FVector3f(FVector(Corner & 1 ? Box.X : 0.0, Corner & 2 ? Box.Y : 0.0, Corner & 4 ? Box.Z : 0.0));
		}

		// A face is four corners counter-clockwise seen from outside; the engine winds a mesh the other way round.
		struct FFace
		{
			int32 Corners[4];
			FVector Normal;
			FVector Tangent;
			float Sign;
		};
		const FFace Faces[6] = {
			{ { 0, 2, 3, 1 }, FVector(0, 0, -1), FVector(1, 0, 0), -1.0f }, { { 4, 5, 7, 6 }, FVector(0, 0, 1), FVector(1, 0, 0), 1.0f },
			{ { 0, 1, 5, 4 }, FVector(0, -1, 0), FVector(1, 0, 0), 1.0f }, { { 2, 6, 7, 3 }, FVector(0, 1, 0), FVector(1, 0, 0), 1.0f },
			{ { 0, 4, 6, 2 }, FVector(-1, 0, 0), FVector(0, 1, 0), 1.0f }, { { 1, 3, 7, 5 }, FVector(1, 0, 0), FVector(0, 1, 0), 1.0f } };
		for (const FFace& Face : Faces)
		{
			FVertexInstanceID Instances[4];
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Instances[Index] = Description.CreateVertexInstance(Corners[Face.Corners[Index]]);
				const FVector3f Position = Positions[Corners[Face.Corners[Index]]];
				Normals[Instances[Index]] = FVector3f(Face.Normal);
				Tangents[Instances[Index]] = FVector3f(Face.Tangent);
				Signs[Instances[Index]] = Face.Sign;
				Colors[Instances[Index]] = FVector4f(Position.X / 100.0f, Position.Y / 30.0f, Position.Z / 20.0f, 1.0f);
				UVs.Set(Instances[Index], 0, FVector2f(Position.X / 100.0f, Position.Y / 30.0f));
				UVs.Set(Instances[Index], 1, FVector2f(Position.Z / 20.0f, Position.X / 100.0f));
			}
			Description.CreateTriangle(Group, { Instances[0], Instances[2], Instances[1] });
			Description.CreateTriangle(Group, { Instances[0], Instances[3], Instances[2] });
		}

		UPackage* Package = CreatePackage(TEXT("/Temp/DreamCityTests/SM_DeformBox"));
		Mesh = NewObject<UStaticMesh>(Package, TEXT("SM_DeformBox"), RF_Public | RF_Standalone);
		Mesh->AddToRoot();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Face")));
		Mesh->SetNumSourceModels(1);
		FMeshBuildSettings& Settings = Mesh->GetSourceModel(0).BuildSettings;
		Settings.bRecomputeNormals = false;
		Settings.bRecomputeTangents = false;
		Settings.bGenerateLightmapUVs = false;
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);
	}

	FTestBoxMesh::~FTestBoxMesh()
	{
		if (Mesh)
		{
			Mesh->RemoveFromRoot();
			Mesh->MarkAsGarbage();
		}
	}

	FString FTestBoxMesh::Path() const
	{
		return TEXT("/Temp/DreamCityTests/SM_DeformBox");
	}

	void FTestBoxMesh::Commit() const
	{
		if (Mesh)
		{
			Mesh->CommitMeshDescription(0);
		}
	}
}
