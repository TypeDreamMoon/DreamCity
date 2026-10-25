// Copyright DreamMoon. All Rights Reserved.

// A city's far cells: each run-time cell's buildings -- polygons, pieces read from their meshes, pieces the bake bent, boxes
// where a slot has no mesh -- as one mesh kept in the asset, every triangle there and facing out before it is simplified,
// fewer after, never beyond the cell's buildings; found by cell at the size they were made at; emptied by a bake.

#include "DreamCityData.h"
#include "DreamCityFarCells.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityRuntimeComponent.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarCellsTests
{
	using namespace DreamCityTests;

	/** Lots along a curved road, their fronts a pane bent along it (Fit = Deform), their other sides a pane each, their roofs
	 *  polygons: every way a far cell gathers a building. */
	FFileTable PanedFiles(const FString& Mesh)
	{
		TArray<FString> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(-10.0 + 110.0 * Step / 24.0);
			Points.Add(FString::Printf(TEXT("(%.2fm, %.2fm)"), 80.0 * FMath::Cos(Angle), 80.0 * FMath::Sin(Angle)));
		}
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Paned.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Paned.dcg";

city Paned(Seed = 4)
{
    Boundary = rect(Size = (240m, 240m), Center = (0m, 0m));
    network {
        Bend = line(%s, Class = Road);
        class Road { Width = 12m; Sidewalk = 4m; }
    }
    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 30m .. 40m, MaxDepth = 25m);
        Grammar = Paned;
    }
}
)DCT"), *FString::Join(Points, TEXT(", "))));
		Files.Texts.Add(TEXT("Lib/grammars/Paned.dcg"), TEXT(R"DCG(grammar Paned(Kit = "@dreamcity/kits/Paned")
{
    Lot   -> extrude(9m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> mesh(Kit.Pane, Fit = Deform)
    Wall  -> mesh(Kit.Pane)
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Paned.dck"), FString::Printf(TEXT(R"DCK(kit "@dreamcity/kits/Paned"
{
    Pane { Mesh = "%s"; Size = (100cm, 30cm, 20cm); Materials = ("/Game/Test/M_Pane"); }
}
)DCK"), *Mesh));
		return Files;
	}

	/** A box piece: where its mesh's corners lie, before it is placed. */
	struct FBoxShape
	{
		FVector Min;
		FVector Max;
	};

	/** The engine's unit cube, what a piece without a mesh to read is drawn as. */
	const FBoxShape EngineCube = { FVector(-50.0), FVector(50.0) };

	/** FTestBoxMesh's corners. */
	FBoxShape TestBox()
	{
		return { FVector::ZeroVector, DreamCityTests::Grammar::FTestBoxMesh::Size() };
	}

	/** Whether a far cell keeps a triangle: one that is not flattened to nothing. */
	bool Kept(const FVector& A, const FVector& B, const FVector& C)
	{
		return FVector::CrossProduct(B - A, C - A).SizeSquared() > UE_SMALL_NUMBER;
	}

	/** How many triangles a box placed by Transform draws: two for each face it does not flatten. */
	int32 BoxTriangles(const FBoxShape& Shape, const FTransform& Transform)
	{
		const FVector Size = Shape.Max - Shape.Min;
		const FVector X = Transform.TransformVector(FVector(Size.X, 0.0, 0.0));
		const FVector Y = Transform.TransformVector(FVector(0.0, Size.Y, 0.0));
		const FVector Z = Transform.TransformVector(FVector(0.0, 0.0, Size.Z));
		const auto Faces = [](const FVector& A, const FVector& B) { return Kept(FVector::ZeroVector, A, B) ? 4 : 0; };
		return Faces(X, Y) + Faces(Y, Z) + Faces(Z, X);
	}

	/** Every triangle of every far cell, as three corners. */
	TArray<TArray<FVector, TFixedAllocator<3>>> TrianglesOf(const UDreamCityData& Data)
	{
		TArray<TArray<FVector, TFixedAllocator<3>>> Triangles;
		for (const FDreamCityFarCell& Far : Data.FarCells)
		{
			for (int32 Index = 0; Index + 2 < Far.Mesh.Indices.Num(); Index += 3)
			{
				Triangles.Add({ FVector(Far.Mesh.Positions[Far.Mesh.Indices[Index]]), FVector(Far.Mesh.Positions[Far.Mesh.Indices[Index + 1]]),
					FVector(Far.Mesh.Positions[Far.Mesh.Indices[Index + 2]]) });
			}
		}
		return Triangles;
	}

	/**
	 * Of the faces of the box pieces -- Shape placed by a transform of the groups IsBox picks -- that are not flattened, how
	 * many there are, and how many the far cells do not cover with triangles facing out of the box, wound as the asset winds
	 * them. A box abutting another shares a face with it, each one's triangles there facing out of its own.
	 */
	void CheckFacing(const UDreamCityData& Data, TFunctionRef<bool(const FDreamCityInstanceGroup&)> IsBox, const FBoxShape& Shape, int32& OutFaces, int32& OutLacking)
	{
		constexpr double Tolerance = 0.05;
		const TArray<TArray<FVector, TFixedAllocator<3>>> Triangles = TrianglesOf(Data);
		for (const FDreamCityInstanceGroup& Group : Data.Instances)
		{
			if (!IsBox(Group))
			{
				continue;
			}
			for (const FTransform& Transform : Group.Transforms)
			{
				// Each face in the world: a plane through its middle, and out of the box -- the cross of the edges along it,
				// turned by a mirror -- which holds for a box flattened to nothing, its two faces there facing apart.
				const FVector Scale = Transform.GetScale3D();
				const double Sign = Scale.X * Scale.Y * Scale.Z < 0.0 ? -1.0 : 1.0;
				const FVector Size = Shape.Max - Shape.Min;
				const FVector Edges[3] = { Transform.TransformVector(FVector(Size.X, 0.0, 0.0)), Transform.TransformVector(FVector(0.0, Size.Y, 0.0)),
					Transform.TransformVector(FVector(0.0, 0.0, Size.Z)) };
				const FVector Middle = Transform.TransformPosition((Shape.Min + Shape.Max) * 0.5);
				FBox World(ForceInit);
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					World += Transform.TransformPosition(FVector(Corner & 1 ? Shape.Max.X : Shape.Min.X, Corner & 2 ? Shape.Max.Y : Shape.Min.Y, Corner & 4 ? Shape.Max.Z : Shape.Min.Z));
				}
				World = World.ExpandBy(1.0);
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					const FVector& U = Edges[(Axis + 1) % 3];
					const FVector& V = Edges[(Axis + 2) % 3];
					if (!Kept(FVector::ZeroVector, U, V))
					{
						continue;
					}
					const double Face = FVector::CrossProduct(U, V).Size();
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const FVector Out = FVector::CrossProduct(U, V).GetSafeNormal() * (Side ? Sign : -Sign);
						const FVector At = Middle + Edges[Axis] * (Side ? 0.5 : -0.5);
						double Outward = 0.0;
						for (const TArray<FVector, TFixedAllocator<3>>& Triangle : Triangles)
						{
							bool bOn = true;
							for (const FVector& Corner : Triangle)
							{
								bOn &= World.IsInside(Corner) && FMath::Abs(FVector::DotProduct(Corner - At, Out)) <= Tolerance;
							}
							const FVector Winds = FVector::CrossProduct(Triangle[1] - Triangle[0], Triangle[2] - Triangle[0]);
							Outward += bOn && FVector::DotProduct(Winds, Out) > 0.0 ? 0.5 * Winds.Size() : 0.0;
						}
						++OutFaces;
						OutLacking += Outward >= Face * 0.999 ? 0 : 1;
					}
				}
			}
		}
	}

	/** How many triangles the far cells hold, cell by cell, and where their corners lie. */
	struct FCounted
	{
		TMap<FIntPoint, int32> Triangles;
		TMap<FIntPoint, FBox> Bounds;
		TMap<FIntPoint, double> Volumes;
		int32 Total = 0;
	};

	FCounted Count(const UDreamCityData& Data)
	{
		FCounted Counted;
		for (const FDreamCityFarCell& Far : Data.FarCells)
		{
			Counted.Triangles.Add(Far.Cell, Far.Mesh.Indices.Num() / 3);
			FBox& Bounds = Counted.Bounds.Add(Far.Cell, FBox(ForceInit));
			for (const int32 Index : Far.Mesh.Indices)
			{
				Bounds += FVector(Far.Mesh.Positions[Index]);
			}
			// What it holds, wound as the asset winds: more than nothing where it is closed and faces out.
			double& Volume = Counted.Volumes.Add(Far.Cell, 0.0);
			for (int32 Index = 0; Index + 2 < Far.Mesh.Indices.Num(); Index += 3)
			{
				const FVector A(Far.Mesh.Positions[Far.Mesh.Indices[Index]]);
				const FVector B(Far.Mesh.Positions[Far.Mesh.Indices[Index + 1]]);
				const FVector C(Far.Mesh.Positions[Far.Mesh.Indices[Index + 2]]);
				Volume += FVector::DotProduct(A - Bounds.Min, FVector::CrossProduct(B - Bounds.Min, C - Bounds.Min)) / 6.0;
			}
			Counted.Total += Far.Mesh.Indices.Num() / 3;
		}
		return Counted;
	}

	/** The triangles the bake drew of the lots' buildings as surfaces -- their polygons and the pieces it bent -- that a
	 *  far cell keeps. */
	int32 BakedBuildingTriangles(const UDreamCityData& Data)
	{
		int32 Triangles = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data.Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Building && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				Triangles += Kept(FVector(Surface.Positions[Surface.Indices[Index]]), FVector(Surface.Positions[Surface.Indices[Index + 1]]),
					FVector(Surface.Positions[Surface.Indices[Index + 2]])) ? 1 : 0;
			}
		}
		return Triangles;
	}

	/**
	 * Simplified towards Target: a cell that had more than it is a shell of no more than a quarter past it, closed and facing
	 * out; one that had no more is as it was. The city fewer, and no corner beyond where the cell's buildings are by more than
	 * two of a shell's voxels (a metre at the cell size the tests use).
	 */
	void CheckSimplified(FAutomationTestBase& Test, const FCounted& Whole, const FCounted& Simplified, const int32 Target)
	{
		int32 Over = 0;
		int32 Inward = 0;
		int32 Shells = 0;
		int32 Beyond = 0;
		for (const TPair<FIntPoint, int32>& Cell : Simplified.Triangles)
		{
			const int32 Had = Whole.Triangles.FindRef(Cell.Key);
			if (Had > Target)
			{
				++Shells;
				Over += Cell.Value > Target + Target / 4 ? 1 : 0;
				Inward += Simplified.Volumes.FindRef(Cell.Key) > 0.0 ? 0 : 1;
			}
			else
			{
				Over += Cell.Value != Had ? 1 : 0;
			}
			const FBox* Bounds = Whole.Bounds.Find(Cell.Key);
			Beyond += Bounds && Bounds->ExpandBy(250.0).IsInside(Simplified.Bounds.FindChecked(Cell.Key)) ? 0 : 1;
		}
		Test.TestEqual(TEXT("as many cells simplified"), Simplified.Triangles.Num(), Whole.Triangles.Num());
		Test.TestTrue(FString::Printf(TEXT("cells to simplify (%d)"), Shells), Shells > 0);
		Test.TestEqual(FString::Printf(TEXT("no cell more than a quarter past %d triangles, or changed when it had no more"), Target), Over, 0);
		Test.TestEqual(TEXT("each shell closed and facing out"), Inward, 0);
		Test.TestTrue(FString::Printf(TEXT("fewer triangles (%d of %d)"), Simplified.Total, Whole.Total), Simplified.Total < Whole.Total);
		Test.TestEqual(TEXT("no cell beyond its buildings"), Beyond, 0);
	}
}

using namespace DreamCityTests;
using namespace DreamCityFarCellsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarCellsTownTest, "DreamCity.Runtime.Far.FarCellsAreEachCellsBuildingsSimplified",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarCellsTownTest::RunTest(const FString& Parameters)
{
	// The small town, its panels slots with no mesh, so each a box; a lot let go of.
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(SmallFiles()));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City);
	if (!TestTrue(TEXT("lots"), Plain.Layout.Lots.Num() > 2))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityOverrides> Overrides(NewObject<UDreamCityOverrides>());
	Overrides->FindOrAddLot(Plain.Layout.Lots[1].Id).bDetached = true;
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	const TStrongObjectPtr<UDreamCityData> Baked(NewObject<UDreamCityData>());
	UDreamCityData& Data = *Baked;
	const auto NoMeshes = [](const FString&) { return false; };
	DreamCity::Project::Bake(City, Built, Data, NoMeshes, Overrides.Get());
	constexpr double CellSize = 5000.0;

	// Not simplified: every lot's cell, the lot let go of left out, and every triangle of every building.
	const int32 Made = DreamCity::Project::MakeFarCells(Data, CellSize, MAX_int32);
	TSet<FIntPoint> WithLots;
	for (const FDreamCityLot& Lot : Data.Lots)
	{
		if (!Data.IsDetached(Lot.Id))
		{
			WithLots.Add(UDreamCityRuntimeComponent::CellOfLot(Lot, CellSize));
		}
	}
	TSet<FIntPoint> Far;
	bool bOrdered = true;
	for (int32 Index = 0; Index < Data.FarCells.Num(); ++Index)
	{
		const FIntPoint& Cell = Data.FarCells[Index].Cell;
		Far.Add(Cell);
		if (Index > 0)
		{
			const FIntPoint& Before = Data.FarCells[Index - 1].Cell;
			bOrdered &= Before.Y != Cell.Y ? Before.Y < Cell.Y : Before.X < Cell.X;
		}
	}
	TestTrue(FString::Printf(TEXT("a far cell for each cell with lots (%d), and no other"), Made), Made > 1 && Far.Num() == Made && Far.Includes(WithLots) && WithLots.Includes(Far));
	TestTrue(TEXT("by Y and then X"), bOrdered);
	TestEqual(TEXT("made at its size"), Data.FarCellSize, CellSize);
	const FCounted Whole = Count(Data);
	int32 Boxes = 0;
	for (const FDreamCityInstanceGroup& Group : Data.Instances)
	{
		for (const FTransform& Transform : Group.Transforms)
		{
			Boxes += BoxTriangles(EngineCube, Transform);
		}
	}
	TestEqual(TEXT("every triangle of the buildings: their polygons and their pieces' boxes"), Whole.Total, BakedBuildingTriangles(Data) + Boxes);
	int32 Faces = 0;
	int32 Lacking = 0;
	CheckFacing(Data, [](const FDreamCityInstanceGroup&) { return true; }, EngineCube, Faces, Lacking);
	TestTrue(FString::Printf(TEXT("the boxes' faces (%d)"), Faces), Faces * 2 == Boxes && Boxes > 0);
	TestEqual(TEXT("each covered facing out"), Lacking, 0);

	// Found by cell, at the size they were made at only.
	int32 Found = 0;
	for (const FDreamCityFarCell& Each : Data.FarCells)
	{
		Found += Data.FindFarCell(Each.Cell, CellSize) == &Each.Mesh ? 1 : 0;
	}
	TestEqual(TEXT("each found by its cell"), Found, Data.FarCells.Num());
	TestNull(TEXT("none at another size"), Data.FindFarCell(Data.FarCells[0].Cell, CellSize * 2.0));
	TestNull(TEXT("none for a cell without lots"), Data.FindFarCell(FIntPoint(1000, 1000), CellSize));

	// Simplified.
	DreamCity::Project::MakeFarCells(Data, CellSize, 60);
	CheckSimplified(*this, Whole, Count(Data), 60);
	// Made again, the same to the bit.
	const TArray<FDreamCityFarCell> Once = Data.FarCells;
	DreamCity::Project::MakeFarCells(Data, CellSize, 60);
	bool bSame = Once.Num() == Data.FarCells.Num();
	for (int32 Index = 0; bSame && Index < Once.Num(); ++Index)
	{
		bSame &= Once[Index].Cell == Data.FarCells[Index].Cell && Once[Index].Mesh.Positions == Data.FarCells[Index].Mesh.Positions
			&& Once[Index].Mesh.Indices == Data.FarCells[Index].Mesh.Indices;
	}
	TestTrue(TEXT("made again, the same to the bit"), bSame);

	// A bake empties them, keeping their size.
	DreamCity::Project::Bake(City, Built, Data, NoMeshes, Overrides.Get());
	TestTrue(TEXT("a bake empties them"), Data.FarCells.IsEmpty());
	TestEqual(TEXT("and keeps their size"), Data.FarCellSize, CellSize);
	TestNull(TEXT("so none is found"), Data.FindFarCell(FIntPoint(0, 0), CellSize));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarCellsMeshesTest, "DreamCity.Runtime.Far.FarCellsReadThePiecesMeshesAndWhatTheBakeBent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarCellsMeshesTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::Grammar::FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to read"), Box.IsValid()))
	{
		return false;
	}
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Paned.dct"), SmallSources(PanedFiles(Box.Path())));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	const FString Path = Box.Path();
	DreamCity::Project::Bake(City, Built, *Data, [&Path](const FString& Mesh) { return Mesh == Path; });
	if (!TestTrue(FString::Printf(TEXT("panes bent (%d) and panes laid (%d)"), Data->MadePieces.Num(), Data->InstanceCount()), Data->MadePieces.Num() > 0 && Data->InstanceCount() > 0))
	{
		return false;
	}

	// Not simplified: the roofs and bent panes as the bake drew them, each laid pane its mesh's triangles where the bake
	// laid it, facing out.
	constexpr double CellSize = 5000.0;
	DreamCity::Project::MakeFarCells(*Data, CellSize, MAX_int32);
	const FCounted Whole = Count(*Data);
	int32 Laid = 0;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		for (const FTransform& Transform : Group.Transforms)
		{
			Laid += BoxTriangles(TestBox(), Transform);
		}
	}
	TestEqual(TEXT("every triangle: roofs, bent panes and the laid panes' meshes"), Whole.Total, BakedBuildingTriangles(*Data) + Laid);
	int32 Faces = 0;
	int32 Lacking = 0;
	CheckFacing(*Data, [&Path](const FDreamCityInstanceGroup& Group) { return Group.Mesh == Path; }, TestBox(), Faces, Lacking);
	TestTrue(FString::Printf(TEXT("the laid panes' faces (%d)"), Faces), Faces * 2 == Laid && Laid > 0);
	TestEqual(TEXT("each covered facing out"), Lacking, 0);

	DreamCity::Project::MakeFarCells(*Data, CellSize, 150);
	CheckSimplified(*this, Whole, Count(*Data), 150);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
