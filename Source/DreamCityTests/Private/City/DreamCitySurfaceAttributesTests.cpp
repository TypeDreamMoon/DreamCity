// Copyright DreamMoon. All Rights Reserved.

// What a surface drawn from the triangles of a mesh keeps of each vertex besides its position and first texture
// coordinate: its normal, tangent, colour and the other texture coordinates, as the mesh authored them. A surface of
// polygons keeps only a colour of its own; a surface with some is kept apart from one with others; it is written
// and read back, a cell takes the attributes of the vertices it uses, and data written before reads as it was.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/CoreRedirects.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySurfaceAttributesTests
{
	/** A layout with normals, tangents, colours and two more texture coordinates. */
	FDreamCitySurfaceLayout Everything()
	{
		FDreamCitySurfaceLayout Layout;
		Layout.bNormals = true;
		Layout.bTangents = true;
		Layout.bColors = true;
		Layout.ExtraUVs = 2;
		return Layout;
	}

	/** Corners of Layout for triangles at Points, three at a time; each carries a distinct set of attributes, from its
	 *  place. */
	TArray<FDreamCityMeshCorner> CornersOf(const FDreamCitySurfaceLayout& Layout, const TArray<FVector>& Points)
	{
		TArray<FDreamCityMeshCorner> Corners;
		for (const FVector& Point : Points)
		{
			FDreamCityMeshCorner& Corner = Corners.AddDefaulted_GetRef();
			Corner.Position = Point;
			Corner.Carried[0] = static_cast<float>(Point.X) * 100.0f;
			Corner.Carried[1] = static_cast<float>(Point.Y) * 100.0f;
			if (Layout.bNormals)
			{
				Corner.Normal = FVector(0.0, Point.Y > 0.0 ? 0.6 : 0.0, Point.Y > 0.0 ? 0.8 : 1.0);
			}
			if (Layout.bTangents)
			{
				Corner.Tangent = FVector(1.0, 0.0, 0.0);
				Corner.BinormalSign = Point.X > 0.0 ? -1.0 : 1.0;
			}
			if (Layout.bColors)
			{
				Corner.Carried[Layout.ColorAt()] = 1.0f;
				Corner.Carried[Layout.ColorAt() + 1] = 0.0f;
				Corner.Carried[Layout.ColorAt() + 2] = 0.0f;
				Corner.Carried[Layout.ColorAt() + 3] = 1.0f;
			}
			for (int32 Channel = 0; Channel < Layout.ExtraUVs; ++Channel)
			{
				Corner.Carried[Layout.ExtraUVAt(Channel)] = static_cast<float>(Point.X) + Channel;
				Corner.Carried[Layout.ExtraUVAt(Channel) + 1] = static_cast<float>(Point.Y) - Channel;
			}
		}
		return Corners;
	}

	/** The id the archive's custom version of the data goes by. */
	FGuid DataVersionKey()
	{
		for (const FCustomVersion& Version : FCurrentCustomVersions::GetAll().GetAllVersions())
		{
			if (Version.GetFriendlyName() == TEXT("DreamCityData"))
			{
				return Version.Key;
			}
		}
		return FGuid();
	}
}

using namespace DreamCitySurfaceAttributesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurfaceAttributesGatherTest, "DreamCity.City.Surfaces.ASurfaceDrawnFromAMeshKeepsWhatTheMeshAuthored",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurfaceAttributesGatherTest::RunTest(const FString& Parameters)
{
	const FDreamCitySurfaceLayout Layout = Everything();
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	Target.AddMeshTriangles(TEXT("/Game/M"), Layout, CornersOf(Layout, { FVector(0, 0, 0), FVector(1, 0, 0), FVector(0, 2, 0), FVector(1, 0, 0), FVector(1, 2, 0), FVector(0, 2, 0) }));

	// A polygon of the same material, and a triangle with the position and one texture coordinate only: surfaces of their
	// own, as small as they were.
	FDreamCityGrammarPolygon Polygon;
	Polygon.Material = TEXT("/Game/M");
	Polygon.Points = { FVector(0, 0, 0), FVector(1, 0, 0), FVector(1, 1, 0) };
	Polygon.Normal = FVector::UpVector;
	Target.AddPolygon(Polygon);
	FDreamCitySurfaceLayout Normals;
	Normals.bNormals = true;
	Target.AddMeshTriangles(TEXT("/Game/M"), Normals, CornersOf(Normals, { FVector(0, 0, 0), FVector(1, 0, 0), FVector(0, 2, 0) }));
	// Another mesh with everything, in the same material: the first surface again.
	Target.AddMeshTriangles(TEXT("/Game/M"), Layout, CornersOf(Layout, { FVector(5, 0, 0), FVector(6, 0, 0), FVector(5, 2, 0) }));
	if (!TestEqual(TEXT("a surface for each layout of the material"), Surfaces.Num(), 3))
	{
		return false;
	}

	const FDreamCitySurfaceMesh& Mesh = Surfaces[0];
	TestTrue(TEXT("the first keeps what the layout says"), Mesh.Layout() == Layout);
	TestEqual(TEXT("nine vertices, three triangles of two meshes"), Mesh.Positions.Num(), 9);
	TestTrue(TEXT("a normal, a tangent and a colour to each"), Mesh.Normals.Num() == 9 && Mesh.Tangents.Num() == 9 && Mesh.Colors.Num() == 9);
	TestEqual(TEXT("two channels more, an entry to each vertex and channel"), Mesh.ExtraUVs.Num(), 18);
	TestEqual(TEXT("and the channel count"), Mesh.ExtraUVChannels, 2);
	TestTrue(TEXT("a normal as authored"), Mesh.Normals[2].Equals(FVector3f(0.0f, 0.6f, 0.8f), 1e-6f) && Mesh.Normals[0].Equals(FVector3f(0.0f, 0.0f, 1.0f), 1e-6f));
	TestTrue(TEXT("a tangent with the sign of its binormal in W"), Mesh.Tangents[1].Equals(FVector4f(1.0f, 0.0f, 0.0f, -1.0f), 1e-6f) && Mesh.Tangents[0].W == 1.0f);
	TestTrue(TEXT("a colour as a static mesh keeps it"), Mesh.Colors[0] == FColor(255, 0, 0, 255));
	TestTrue(TEXT("the channels past the first, vertex by vertex"), Mesh.ExtraUVs[2 * 2 + 0].Equals(FVector2f(0.0f, 2.0f), 1e-6f) && Mesh.ExtraUVs[2 * 2 + 1].Equals(FVector2f(1.0f, 1.0f), 1e-6f));
	TestTrue(TEXT("the first texture coordinate is cm, as the surfaces keep it"), Mesh.UVs[1].Equals(FVector2f(100.0f, 0.0f), 1e-6f));
	TestEqual(TEXT("wound as given"), Mesh.Indices.Num(), 9);

	// Polygons keep nothing but a colour of their own: white, and a random from their identity in its alpha.
	const FDreamCitySurfaceMesh& Plain = Surfaces[1];
	FDreamCitySurfaceLayout Coloured;
	Coloured.bColors = true;
	TestTrue(TEXT("a polygon's surface keeps only its colour"), Plain.Layout() == Coloured && Plain.Normals.IsEmpty() && Plain.Tangents.IsEmpty() && Plain.ExtraUVs.IsEmpty());
	TestTrue(TEXT("one to each corner, white"), Plain.Colors.Num() == Plain.Positions.Num() && Plain.Colors[0].R == 255 && Plain.Colors[0].G == 255 && Plain.Colors[0].B == 255);
	TestEqual(TEXT("its alpha its identity's"), Plain.Colors[0].A, static_cast<uint8>((Polygon.Instance.Value >> 24) & 0xFF));
	TestEqual(TEXT("or channel"), Plain.ExtraUVChannels, 0);
	TestTrue(TEXT("the one with normals only keeps those"), Surfaces[2].Layout() == Normals && Surfaces[2].Tangents.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurfaceAttributesSerializeTest, "DreamCity.City.Surfaces.AttributesAreWrittenAndReadAndOlderDataReadsAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurfaceAttributesSerializeTest::RunTest(const FString& Parameters)
{
	const FDreamCitySurfaceLayout Layout = Everything();
	FDreamCitySurfaceMesh Mesh;
	Mesh.Kind = EDreamCitySurfaceKind::StreetPiece;
	Mesh.Material = TEXT("/Game/M");
	Mesh.AddMeshTriangles(Layout, CornersOf(Layout, { FVector(0, 0, 0), FVector(1, 0, 0), FVector(0, 2, 0) }));
	FDreamCitySurfaceMesh Plain;
	Plain.Kind = EDreamCitySurfaceKind::Sidewalk;
	Plain.AddTriangles({ FVector(0, 0, 0), FVector(1, 0, 0), FVector(0, 2, 0) }, { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 2) });

	// Written now and read back: everything there was.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	TestTrue(TEXT("written in bulk"), Mesh.Serialize(Writer) && Plain.Serialize(Writer));
	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersions(Writer.GetCustomVersions());
	FDreamCitySurfaceMesh ReadMesh;
	FDreamCitySurfaceMesh ReadPlain;
	ReadMesh.Serialize(Reader);
	ReadPlain.Serialize(Reader);
	TestTrue(TEXT("read back with all its attributes"), ReadMesh.Kind == Mesh.Kind && ReadMesh.Material == Mesh.Material && ReadMesh.Positions == Mesh.Positions && ReadMesh.UVs == Mesh.UVs
		&& ReadMesh.Indices == Mesh.Indices && ReadMesh.Normals == Mesh.Normals && ReadMesh.Tangents == Mesh.Tangents && ReadMesh.Colors == Mesh.Colors
		&& ReadMesh.ExtraUVs == Mesh.ExtraUVs && ReadMesh.ExtraUVChannels == Mesh.ExtraUVChannels);
	TestTrue(TEXT("a surface without any reads back with none"), ReadPlain.Layout().IsPlain() && ReadPlain.Positions == Plain.Positions && ReadPlain.UVs == Plain.UVs && ReadPlain.ExtraUVChannels == 0);
	TestTrue(TEXT("and nothing is left over"), !Reader.IsError() && Reader.AtEnd());

	// Written before the attributes, as they were: a kind, a material and three arrays, at the version before. It reads as it
	// was written, none of the attributes there, and a surface that has none costs two bytes more written now.
	const FGuid Key = DataVersionKey();
	if (!TestTrue(TEXT("the data's version is registered"), Key.IsValid()))
	{
		return false;
	}
	TArray<uint8> OldBytes;
	FMemoryWriter OldWriter(OldBytes);
	uint8 KindByte = static_cast<uint8>(Plain.Kind);
	FString OldMaterial = Plain.Material;
	FDreamCitySurfaceMesh Copy = Plain;
	OldWriter << KindByte << OldMaterial;
	Copy.Positions.BulkSerialize(OldWriter);
	Copy.UVs.BulkSerialize(OldWriter);
	Copy.Indices.BulkSerialize(OldWriter);
	TArray<uint8> NewBytes;
	FMemoryWriter NewWriter(NewBytes);
	Copy.Serialize(NewWriter);
	TestEqual(TEXT("a surface without attributes costs two bytes more than it did"), NewBytes.Num(), OldBytes.Num() + 2);

	FMemoryReader OldReader(OldBytes);
	OldReader.SetCustomVersion(Key, 5, TEXT("DreamCityData"));
	FDreamCitySurfaceMesh ReadOld;
	ReadOld.Normals = { FVector3f::UpVector };
	ReadOld.Serialize(OldReader);
	TestTrue(TEXT("older data reads as it was written"), !OldReader.IsError() && OldReader.AtEnd() && ReadOld.Positions == Plain.Positions && ReadOld.UVs == Plain.UVs && ReadOld.Indices == Plain.Indices);
	TestTrue(TEXT("with no attribute"), ReadOld.Layout().IsPlain() && ReadOld.ExtraUVChannels == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurfaceAttributesCellsTest, "DreamCity.City.Surfaces.ACellKeepsTheAttributesOfTheVerticesItUses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurfaceAttributesCellsTest::RunTest(const FString& Parameters)
{
	// Two triangles a cell apart, each with attributes of its own, and a polygon's triangle among them.
	const FDreamCitySurfaceLayout Layout = Everything();
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Data->Surfaces, Groups);
	Target.AddMeshTriangles(TEXT("/Game/M"), Layout, CornersOf(Layout, { FVector(10, 10, 0), FVector(20, 10, 0), FVector(10, 30, 0), FVector(1010, 10, 0), FVector(1020, 10, 0), FVector(1010, 30, 0) }));
	FDreamCityGrammarPolygon Polygon;
	Polygon.Material = TEXT("/Game/M");
	Polygon.Points = { FVector(10, 10, 0), FVector(20, 10, 0), FVector(10, 30, 0) };
	Polygon.Normal = FVector::UpVector;
	Target.AddPolygon(Polygon);

	const TArray<FDreamCityCell> Cells = Data->SplitIntoCells(1000.0);
	if (!TestEqual(TEXT("two cells"), Cells.Num(), 2))
	{
		return false;
	}
	for (const FDreamCityCell& Cell : Cells)
	{
		FDreamCitySurfaceLayout Coloured;
		Coloured.bColors = true;
		const FDreamCitySurfaceMesh* Mesh = Cell.Surfaces.FindByPredicate([&Layout](const FDreamCitySurfaceMesh& Each) { return Each.Layout() == Layout; });
		const FDreamCitySurfaceMesh* Plain = Cell.Surfaces.FindByPredicate([&Coloured](const FDreamCitySurfaceMesh& Each) { return Each.Layout() == Coloured; });
		if (!TestNotNull(TEXT("the surface drawn from a mesh in the cell"), Mesh))
		{
			continue;
		}
		TestTrue(TEXT("with what it keeps"), Mesh->Layout() == Layout && Mesh->Positions.Num() == 3);
		bool bAttributesGoWithTheirVertices = Mesh->Normals.Num() == 3 && Mesh->Tangents.Num() == 3 && Mesh->Colors.Num() == 3 && Mesh->ExtraUVs.Num() == 6;
		for (int32 Index = 0; bAttributesGoWithTheirVertices && Index < 3; ++Index)
		{
			const FVector At(Mesh->Positions[Index]);
			// CornersOf makes a vertex's attributes from its place: the same call gives them again.
			const FDreamCityMeshCorner Want = CornersOf(Layout, { At })[0];
			bAttributesGoWithTheirVertices &= Mesh->Normals[Index].Equals(FVector3f(Want.Normal), 1e-6f) && Mesh->Tangents[Index].W == static_cast<float>(Want.BinormalSign)
				&& Mesh->ExtraUVs[Index * 2].Equals(FVector2f(Want.Carried[Layout.ExtraUVAt(0)], Want.Carried[Layout.ExtraUVAt(0) + 1]), 1e-6f)
				&& Mesh->ExtraUVs[Index * 2 + 1].Equals(FVector2f(Want.Carried[Layout.ExtraUVAt(1)], Want.Carried[Layout.ExtraUVAt(1) + 1]), 1e-6f);
		}
		TestTrue(TEXT("each attribute with the vertex it was authored at"), bAttributesGoWithTheirVertices);
		if (Cell.Cell == FIntPoint(0, 0) && TestNotNull(TEXT("a polygon's surface in the same cell"), Plain))
		{
			TestTrue(TEXT("keeps only its colour"), Plain->Normals.IsEmpty() && Plain->Colors.Num() == Plain->Positions.Num() && Plain->ExtraUVChannels == 0);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
