// Copyright DreamMoon. All Rights Reserved.

// What a body meets of each piece of the library's kits, as committed: below two metres -- where a car is -- nothing wider
// than the piece has there. A box round all of a signal's post and its arm over the road stood on the road under the arm,
// unseen, and a car driving there stopped against it for good.

#include "Engine/StaticMesh.h"
#include "KitMeshes/DreamCityKitPieces.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKitCollisionTests
{
	/** Where a car is, up from a piece's foot, cm. */
	constexpr double CarHeight = 200.0;

	/** How far a box may reach past what it is round, cm. */
	constexpr double Leeway = 1.0;

	/** Round what a mesh has from its foot up to Height above it, across: its faces cut there. Invalid where it has nothing. */
	FBox2D Below(const FMeshDescription& Description, const double Height)
	{
		const TVertexAttributesConstRef<FVector3f> Positions = FStaticMeshConstAttributes(Description).GetVertexPositions();
		double Foot = TNumericLimits<double>::Max();
		for (const FVertexID Vertex : Description.Vertices().GetElementIDs())
		{
			Foot = FMath::Min(Foot, static_cast<double>(Positions[Vertex].Z));
		}
		const double Top = Foot + Height;
		FBox2D Out(ForceInit);
		for (const FTriangleID Triangle : Description.Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> Corners = Description.GetTriangleVertices(Triangle);
			for (int32 Index = 0; Index < 3; ++Index)
			{
				const FVector From(Positions[Corners[Index]]);
				const FVector To(Positions[Corners[(Index + 1) % 3]]);
				if (From.Z <= Top)
				{
					Out += FVector2D(From);
				}
				if ((From.Z < Top) != (To.Z < Top) && !FMath::IsNearlyEqual(From.Z, To.Z))
				{
					Out += FVector2D(FMath::Lerp(From, To, (Top - From.Z) / (To.Z - From.Z)));
				}
			}
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitCollisionTest, "DreamCity.Editor.KitMeshes.NoPieceCollidesBelowTwoMetresWiderThanItStands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitCollisionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::KitMeshes;
	using namespace DreamCityKitCollisionTests;
	TArray<FKitPiece> Pieces = TowerPieces();
	Pieces.Append(KyotoPieces());
	Pieces.Append(MedievalPieces());
	Pieces.Append(StreetPieces());
	Pieces.Append(InteriorPieces());
	int32 Checked = 0;
	TArray<FString> Wider;
	for (const FKitPiece& Piece : Pieces)
	{
		if (Piece.bDecal)
		{
			continue;
		}
		const FString Path = Piece.MeshPath();
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)));
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		const UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
		if (!TestTrue(FString::Printf(TEXT("%s is there, with what it collides with"), *Path), Description && Body))
		{
			continue;
		}
		++Checked;
		const FBox Bounds = Mesh->GetBoundingBox();
		const FBox2D Stands = Below(*Description, CarHeight);
		for (const FKBoxElem& Box : Body->AggGeom.BoxElems)
		{
			// The part of the box below a car's height, across.
			if (Box.Center.Z - Box.Z * 0.5 >= Bounds.Min.Z + CarHeight - Leeway)
			{
				continue;
			}
			const FBox2D Across(FVector2D(Box.Center.X - Box.X * 0.5, Box.Center.Y - Box.Y * 0.5), FVector2D(Box.Center.X + Box.X * 0.5, Box.Center.Y + Box.Y * 0.5));
			if (!Stands.bIsValid || Across.Min.X < Stands.Min.X - Leeway || Across.Min.Y < Stands.Min.Y - Leeway || Across.Max.X > Stands.Max.X + Leeway
				|| Across.Max.Y > Stands.Max.Y + Leeway)
			{
				Wider.Add(FString::Printf(TEXT("%s (%.0f..%.0f by %.0f..%.0f against %.0f..%.0f by %.0f..%.0f)"), *FPackageName::GetShortName(Path), Across.Min.X, Across.Max.X,
					Across.Min.Y, Across.Max.Y, Stands.Min.X, Stands.Max.X, Stands.Min.Y, Stands.Max.Y));
				break;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the kits' pieces checked (%d)"), Checked), Checked > 50);
	TestTrue(FString::Printf(TEXT("none collides below two metres wider than it stands: %s"), Wider.IsEmpty() ? TEXT("none") : *FString::Join(Wider, TEXT(", "))),
		Wider.IsEmpty());
	return true;
}

#endif
