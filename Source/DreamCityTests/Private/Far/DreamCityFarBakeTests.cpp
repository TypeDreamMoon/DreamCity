// Copyright DreamMoon. All Rights Reserved.

// A city's buildings' masses as a bake keeps them for its far view (UDreamCityData::FarMasses): every building with pieces
// has its boxes, in its lots' order, holding its pieces within two metres; their cells as the cell bake says them; and drawn
// by the city's far view a box each.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityFarComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarBakeTests
{
	/** Whether a point lies within Slack cm of one of the boxes of a lot's masses, from its base to its ridge. */
	bool Held(TConstArrayView<const FDreamCityFarMass*> Boxes, const FVector& Point, const double Slack)
	{
		for (const FDreamCityFarMass* Box : Boxes)
		{
			const double Radians = FMath::DegreesToRadians(Box->Yaw);
			const FVector2D X(FMath::Cos(Radians), FMath::Sin(Radians));
			const FVector2D Y(-X.Y, X.X);
			const FVector2D Flat = FVector2D(Point) - FVector2D(Box->Base.X, Box->Base.Y);
			const bool bAcross = FMath::Abs(FVector2D::DotProduct(Flat, X)) <= Box->Half.X + Slack && FMath::Abs(FVector2D::DotProduct(Flat, Y)) <= Box->Half.Y + Slack;
			const bool bUp = Point.Z >= Box->Base.Z - Slack && Point.Z <= Box->Base.Z + Box->Height + Box->RoofHeight + Slack;
			if (bAcross && bUp)
			{
				return true;
			}
		}
		return false;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarBakeTest, "DreamCity.Far.Bake.EveryBuildingKeepsTheBoxesOfItsMassesHoldingItsPieces",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarBakeTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestTrue(TEXT("its buildings' masses kept"), !Data->FarMasses.IsEmpty()))
		{
			return false;
		}
		TestEqual(TEXT("their cells not said before the cells are baked"), Data->FarMassCellSize, 0.0);
		bool bOrdered = true;
		for (int32 Index = 1; Index < Data->FarMasses.Num(); ++Index)
		{
			bOrdered &= !(Data->FarMasses[Index].Lot < Data->FarMasses[Index - 1].Lot);
		}
		TestTrue(TEXT("in their lots' order"), bOrdered);

		// Every lot's pieces held by its boxes, within two metres -- the slack a box stands out of what it draws.
		TMap<FDreamCityId, TArray<const FDreamCityFarMass*>> ByLot;
		for (const FDreamCityFarMass& Mass : Data->FarMasses)
		{
			ByLot.FindOrAdd(Mass.Lot).Add(&Mass);
		}
		int32 Pieces = 0;
		int32 Loose = 0;
		TSet<FDreamCityId> WithPieces;
		for (const FDreamCityInstanceGroup& Group : Data->Instances)
		{
			for (int32 Piece = 0; Piece < Group.Transforms.Num() && Piece < Group.Lots.Num(); ++Piece)
			{
				const TArray<const FDreamCityFarMass*>* Boxes = ByLot.Find(Group.Lots[Piece]);
				WithPieces.Add(Group.Lots[Piece]);
				++Pieces;
				Loose += Boxes && Held(*Boxes, Group.Transforms[Piece].GetLocation(), DreamCity::Far::MostOvershoot) ? 0 : 1;
			}
		}
		TestTrue(TEXT("pieces looked at"), Pieces > 20);
		TestEqual(TEXT("every piece held by its building's boxes"), Loose, 0);
		int32 Unboxed = 0;
		for (const FDreamCityId& Lot : WithPieces)
		{
			Unboxed += ByLot.Contains(Lot) ? 0 : 1;
		}
		TestEqual(TEXT("every building with pieces boxed"), Unboxed, 0);

		// Their cells, as the cell bake says them.
		TArray<FDreamCityFarMass> Celled = Data->FarMasses;
		TestEqual(TEXT("none over more than four cells"), DreamCity::Far::SetCells(Celled, 12800.0), 0);
		for (const FDreamCityFarMass& Mass : Celled)
		{
			const FIntPoint Middle = UDreamCityData::CellOf(FVector(Mass.Base), 12800.0);
			TestTrue(TEXT("its middle in its cells"), Middle.X >= Mass.Cell.X && Middle.X <= Mass.Cell.X + Mass.SpanX && Middle.Y >= Mass.Cell.Y && Middle.Y <= Mass.Cell.Y + Mass.SpanY);
		}

		// Drawn by its far view a box each.
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
		TestEqual(TEXT("its far view draws a box a mass"), CityActor->Far->NumBoxes() - CityActor->Far->NumRoofs(), Data->FarMasses.Num());
		return true;
	}
}

#endif
