// Copyright DreamMoon. All Rights Reserved.

// What a body meets of each kit piece the host imported from its modelling tool (DreamCityImportMeshes, into
// /Game/DreamCity/Kits): something -- the collision its file brought, else boxes storey by storey -- and below two metres,
// where a car or a person is, nothing wider than the piece has there; or nothing at all where its import was told so
// (-NoCollision), as its package says -- and every piece a kit's list of them names (DCity/kits/<kit>.nocollision.txt, what
// the host imports its kits with) told so. A piece with none and not told so is one a player walks straight through.
//
// Each thing a body meets is judged as it is, not as the box round it: a roof's convex that slopes down to its posts, or a
// box turned so, is wide only above them, where the box round it is wide all the way down.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Algo/MinElement.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "EditorFramework/AssetImportData.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

namespace DreamCityImportedCollisionTest
{
	/** Where a car or a person is, up from a piece's foot, cm. */
	constexpr double LowHeight = 200.0;

	/** How far what a body meets may reach past what it is round, cm. */
	constexpr double Leeway = 1.0;

	/** Round what a mesh has from its foot up to Height above it, across: its faces cut there; and its foot. */
	FBox2D Below(const FMeshDescription& Description, const double Height, double& OutFoot)
	{
		const TVertexAttributesConstRef<FVector3f> Positions = FStaticMeshConstAttributes(Description).GetVertexPositions();
		OutFoot = TNumericLimits<double>::Max();
		for (const FVertexID Vertex : Description.Vertices().GetElementIDs())
		{
			OutFoot = FMath::Min(OutFoot, static_cast<double>(Positions[Vertex].Z));
		}
		const double Top = OutFoot + Height;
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

	/** Round what the convex these points span has up to Top, across: the points there, and where the line between two of
	 *  them crosses Top. The line between any two lies inside it, and its edges are among them, so this is it, no wider. */
	FBox2D BelowOf(TConstArrayView<FVector> Points, const double Top)
	{
		FBox2D Out(ForceInit);
		for (int32 A = 0; A < Points.Num(); ++A)
		{
			if (Points[A].Z <= Top)
			{
				Out += FVector2D(Points[A]);
			}
			for (int32 B = A + 1; B < Points.Num(); ++B)
			{
				if ((Points[A].Z < Top) != (Points[B].Z < Top) && !FMath::IsNearlyEqual(Points[A].Z, Points[B].Z))
				{
					Out += FVector2D(FMath::Lerp(Points[A], Points[B], (Top - Points[A].Z) / (Points[B].Z - Points[A].Z)));
				}
			}
		}
		return Out;
	}

	/** A box's eight corners, where it is. */
	TArray<FVector> CornersOf(const FBox& Box, const FTransform& Where)
	{
		TArray<FVector> Out;
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			Out.Add(Where.TransformPosition(FVector(Corner & 1 ? Box.Max.X : Box.Min.X, Corner & 2 ? Box.Max.Y : Box.Min.Y, Corner & 4 ? Box.Max.Z : Box.Min.Z)));
		}
		return Out;
	}

	/** Each thing a body meets of a mesh, as the points whose convex it is: a box's corners as it is turned, a convex's own
	 *  points where it is; a sphere's or a capsule's, the corners of the box round it. */
	TArray<TArray<FVector>> ElementsOf(const FKAggregateGeom& Geom)
	{
		TArray<TArray<FVector>> Out;
		for (const FKBoxElem& Each : Geom.BoxElems)
		{
			const FVector Half(Each.X * 0.5, Each.Y * 0.5, Each.Z * 0.5);
			Out.Add(CornersOf(FBox(-Half, Half), Each.GetTransform()));
		}
		for (const FKConvexElem& Each : Geom.ConvexElems)
		{
			const FTransform Where = Each.GetTransform();
			TArray<FVector> Points;
			for (const FVector& Point : Each.VertexData)
			{
				Points.Add(Where.TransformPosition(Point));
			}
			if (!Points.IsEmpty())
			{
				Out.Add(MoveTemp(Points));
			}
		}
		for (const FKSphereElem& Each : Geom.SphereElems)
		{
			Out.Add(CornersOf(Each.CalcAABB(FTransform::Identity, 1.0f), FTransform::Identity));
		}
		for (const FKSphylElem& Each : Geom.SphylElems)
		{
			Out.Add(CornersOf(Each.CalcAABB(FTransform::Identity, 1.0f), FTransform::Identity));
		}
		return Out;
	}

	/** Of what a body meets of a piece that stands round Stands below two metres up from Foot, the first reaching wider there,
	 *  as said; else empty. */
	FString WiderOf(const TArray<TArray<FVector>>& Elements, const FBox2D& Stands, const double Foot)
	{
		const double Top = Foot + LowHeight;
		for (const TArray<FVector>& Points : Elements)
		{
			double Lowest = TNumericLimits<double>::Max();
			for (const FVector& Point : Points)
			{
				Lowest = FMath::Min(Lowest, Point.Z);
			}
			if (Lowest >= Top - Leeway)
			{
				continue;
			}
			const FBox2D Reach = BelowOf(Points, Top);
			if (!Stands.bIsValid || Reach.Min.X < Stands.Min.X - Leeway || Reach.Min.Y < Stands.Min.Y - Leeway || Reach.Max.X > Stands.Max.X + Leeway
				|| Reach.Max.Y > Stands.Max.Y + Leeway)
			{
				return FString::Printf(TEXT("%.0f..%.0f by %.0f..%.0f against %.0f..%.0f by %.0f..%.0f"), Reach.Min.X, Reach.Max.X, Reach.Min.Y, Reach.Max.Y, Stands.Min.X,
					Stands.Max.X, Stands.Min.Y, Stands.Max.Y);
			}
		}
		return FString();
	}

	/** The pieces the host's kits' lists name to collide with nothing: DCity/kits/*.nocollision.txt, a name a line, # a comment. */
	TSet<FString> ListedBare()
	{
		TSet<FString> Names;
		const FString Kits = FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity"), TEXT("kits"));
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Kits, TEXT("*.nocollision.txt")), true, false);
		for (const FString& File : Files)
		{
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *FPaths::Combine(Kits, File));
			for (FString& Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (!Line.IsEmpty() && !Line.StartsWith(TEXT("#")))
				{
					Names.Add(Line);
				}
			}
		}
		return Names;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostImportedCollisionTest, "DreamCityHost.ImportedKitPiecesCollideNoWiderThanTheyStand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityHostImportedCollisionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityImportedCollisionTest;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/Game/DreamCity/Kits"), Assets, /*bRecursive=*/true);
	Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
	int32 Imported = 0;
	int32 Colliding = 0;
	TArray<FString> Bare;
	TArray<FString> None;
	TArray<FString> Wider;
	TArray<FString> Contrary;
	TArray<FString> Unheeded;
	const TSet<FString> Listed = ListedBare();
	for (const FAssetData& Asset : Assets)
	{
		if (!Asset.IsInstanceOf(UStaticMesh::StaticClass()))
		{
			continue;
		}
		UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		const UAssetImportData* Import = Mesh ? Mesh->GetAssetImportData() : nullptr;
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		// Only what was imported from a file: a mesh made in the editor is its maker's.
		if (!Import || Import->GetFirstFilename().IsEmpty() || !Description)
		{
			continue;
		}
		++Imported;
		const FString Name = Mesh->GetName();
		const UBodySetup* Body = Mesh->GetBodySetup();
		const TArray<TArray<FVector>> Elements = Body ? ElementsOf(Body->AggGeom) : TArray<TArray<FVector>>();
		FMetaData& MetaData = Mesh->GetOutermost()->GetMetaData();
		const bool bTold = MetaData.HasValue(Mesh, TEXT("DreamCity.Collision")) && MetaData.GetValue(Mesh, TEXT("DreamCity.Collision")) == TEXT("None");
		if (Listed.Contains(Name) && !(bTold && Elements.IsEmpty()))
		{
			Unheeded.Add(Name);
		}
		if (bTold)
		{
			(Elements.IsEmpty() ? None : Contrary).Add(Name);
			continue;
		}
		if (Elements.IsEmpty())
		{
			Bare.Add(Name);
			continue;
		}
		++Colliding;
		double Foot = 0.0;
		const FBox2D Stands = Below(*Description, LowHeight, Foot);
		const FString Why = WiderOf(Elements, Stands, Foot);
		if (!Why.IsEmpty())
		{
			Wider.Add(FString::Printf(TEXT("%s (%s)"), *Name, *Why));
		}
	}
	AddInfo(FString::Printf(TEXT("%d kit pieces imported: %d collide, %d told to collide with nothing (%s)"), Imported, Colliding, None.Num(),
		None.IsEmpty() ? TEXT("none") : *FString::Join(None, TEXT(", "))));
	TestTrue(FString::Printf(TEXT("every piece collides or was told not to: %s"), Bare.IsEmpty() ? TEXT("so") : *FString::Join(Bare, TEXT(", "))), Bare.IsEmpty());
	TestTrue(FString::Printf(TEXT("one told not to collides with nothing: %s"), Contrary.IsEmpty() ? TEXT("so") : *FString::Join(Contrary, TEXT(", "))), Contrary.IsEmpty());
	TestTrue(FString::Printf(TEXT("each a kit's list names (%d) was told so: %s"), Listed.Num(), Unheeded.IsEmpty() ? TEXT("so") : *FString::Join(Unheeded, TEXT(", "))),
		Unheeded.IsEmpty());
	TestTrue(FString::Printf(TEXT("none collides below two metres wider than it stands: %s"), Wider.IsEmpty() ? TEXT("so") : *FString::Join(Wider, TEXT(", "))), Wider.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostSlopedCollisionTest, "DreamCityHost.ImportedKitPieceCollision.ASlopeIsJudgedAsItIsNotAsTheBoxRoundIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityHostSlopedCollisionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityImportedCollisionTest;
	// A shelter 5 m long whose posts stand 4..200 cm across, its roof sloping from 2.3 m at the open side down to 1.94 m over
	// the posts: the roof's profile across as a bike shelter's is.
	const FBox2D Stands(FVector2D(0.0, 4.0), FVector2D(500.0, 200.0));
	const TArray<FVector2D> Profile = { {0.0, 218.0}, {0.0, 230.0}, {14.0, 230.0}, {192.0, 194.0}, {200.0, 194.0}, {200.0, 208.0} };
	auto Roof = [&Profile](const double Shift)
	{
		FKConvexElem Out;
		for (const double X : {0.0, 500.0})
		{
			for (const FVector2D& Corner : Profile)
			{
				Out.VertexData.Add(FVector(X, Corner.X + Shift, Corner.Y));
			}
		}
		Out.UpdateElemBox();
		return Out;
	};

	FKAggregateGeom Sloping;
	Sloping.ConvexElems.Add(Roof(0.0));
	TestTrue(TEXT("the box round the sloping roof reaches wider than the posts below two metres"), Sloping.ConvexElems[0].ElemBox.Min.Y < Stands.Min.Y - Leeway);
	const FString SlopingWhy = WiderOf(ElementsOf(Sloping), Stands, 0.0);
	TestTrue(FString::Printf(TEXT("the sloping roof itself does not: %s"), SlopingWhy.IsEmpty() ? TEXT("so") : *SlopingWhy), SlopingWhy.IsEmpty());

	// The same roof moved 20 cm out past the posts does, and is said to.
	FKAggregateGeom Out;
	Out.ConvexElems.Add(Roof(20.0));
	TestFalse(TEXT("a roof reaching past the posts below two metres is wider"), WiderOf(ElementsOf(Out), Stands, 0.0).IsEmpty());

	// A slab turned so, 2 m across and 10 cm thick, low over the posts and high over the open side.
	FKBoxElem Slab(500.0f, 200.0f, 10.0f);
	Slab.Center = FVector(250.0, 100.0, 210.0);
	Slab.Rotation = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-10.0)).Rotator();
	FKAggregateGeom Turned;
	Turned.BoxElems.Add(Slab);
	const TArray<TArray<FVector>> TurnedElements = ElementsOf(Turned);
	const FVector* Low = Algo::MinElementBy(TurnedElements[0], [](const FVector& Point) { return Point.Z; });
	TestTrue(TEXT("the turned slab is low over the posts"), Low && Low->Y > 100.0 && Low->Z < LowHeight);
	TestTrue(TEXT("the box round the turned slab reaches wider than the posts below two metres"),
		Slab.CalcAABB(FTransform::Identity, 1.0f).Min.Y < Stands.Min.Y - Leeway);
	const FString TurnedWhy = WiderOf(TurnedElements, Stands, 0.0);
	TestTrue(FString::Printf(TEXT("the turned slab itself does not: %s"), TurnedWhy.IsEmpty() ? TEXT("so") : *TurnedWhy), TurnedWhy.IsEmpty());
	return true;
}

#endif
