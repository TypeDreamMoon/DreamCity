// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCollision.h"

#include "Algo/Sort.h"
#include "DreamCityData.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

namespace DreamCityCollisionPrivate
{
	using namespace DreamCity::Collision;

	/** A convex shape's volume: its hull's, from its triangles where it keeps them, else from those of the engine's hull; zero
	 *  where neither is there. */
	double VolumeOf(const FKConvexElem& Convex)
	{
		const TArray<FVector>& Vertices = Convex.VertexData;
		TArray<int32> Made;
		if (Convex.IndexData.Num() < 12 && Convex.GetChaosConvexMesh())
		{
			Made = Convex.GetChaosConvexIndices();
		}
		const TArray<int32>& Indices = Made.IsEmpty() ? Convex.IndexData : Made;
		if (Indices.Num() >= 12 && Indices.Num() % 3 == 0)
		{
			// Each triangle and the origin a tetrahedron, signed: their sum is the hull's, whichever way its triangles wind.
			double Sum = 0.0;
			for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
			{
				if (!Vertices.IsValidIndex(Indices[Index]) || !Vertices.IsValidIndex(Indices[Index + 1]) || !Vertices.IsValidIndex(Indices[Index + 2]))
				{
					return 0.0;
				}
				Sum += FVector::DotProduct(Vertices[Indices[Index]], FVector::CrossProduct(Vertices[Indices[Index + 1]], Vertices[Indices[Index + 2]]));
			}
			return FMath::Abs(Sum) / 6.0;
		}
		return 0.0;
	}

	/** A box round Element's corners, Element standing in a frame Elem from Piece: in the frame Element turns to as the piece
	 *  stands, its middle and its sizes along that frame's axes. */
	struct FTurnedBox
	{
		FQuat Rotation = FQuat::Identity;
		FVector Center = FVector::ZeroVector;
		FVector Size = FVector::ZeroVector;
	};

	FTurnedBox BoxRound(const FVector& HalfSize, const FTransform& Elem, const FTransform& Piece)
	{
		FTurnedBox Out;
		Out.Rotation = Piece.GetRotation() * Elem.GetRotation();
		FBox Local(ForceInit);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector At((Corner & 1) ? HalfSize.X : -HalfSize.X, (Corner & 2) ? HalfSize.Y : -HalfSize.Y, (Corner & 4) ? HalfSize.Z : -HalfSize.Z);
			Local += Out.Rotation.UnrotateVector(Piece.TransformPosition(Elem.TransformPosition(At)));
		}
		Out.Center = Out.Rotation.RotateVector(Local.GetCenter());
		Out.Size = Local.GetSize();
		return Out;
	}

	bool IsUniform(const FVector& Scale)
	{
		const FVector Abs = Scale.GetAbs();
		return Abs.GetMax() - Abs.GetMin() <= 1e-3 * FMath::Max(Abs.GetMax(), UE_SMALL_NUMBER);
	}

	enum class EKind : uint8
	{
		Sphere,
		Box,
		Capsule,
	};

	struct FPart
	{
		FDreamCityId Piece;
		FBox3f Where;
	};

	/**
	 * A shape of a lot as merging holds it. A box in its canonical frame -- the frame its axes turn to with the first two, in
	 * the order of the world axis each runs most along, pointing that axis's way and the third their cross -- its middle U
	 * along those axes and its sizes E; a sphere or capsule as the engine keeps it.
	 */
	struct FShape
	{
		EKind Kind = EKind::Box;
		FVector Axes[3] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
		double U[3] = { 0.0, 0.0, 0.0 };
		double E[3] = { 0.0, 0.0, 0.0 };
		FKSphereElem Sphere;
		FKSphylElem Capsule;
		FBox Bounds = FBox(ForceInit);
		int32 Lot = INDEX_NONE;
		int32 Material = INDEX_NONE;
		bool bGone = false;
		bool bApart = false;
		TArray<FPart> Parts;

		FVector Center() const
		{
			return Axes[0] * U[0] + Axes[1] * U[1] + Axes[2] * U[2];
		}

		FQuat Rotation() const
		{
			return FQuat(FMatrix(Axes[0], Axes[1], Axes[2], FVector::ZeroVector));
		}

		void UpdateBounds()
		{
			Bounds = FBox(ForceInit);
			const FVector Middle = Center();
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Bounds += Middle + Axes[0] * (((Corner & 1) ? 0.5 : -0.5) * E[0]) + Axes[1] * (((Corner & 2) ? 0.5 : -0.5) * E[1]) + Axes[2] * (((Corner & 4) ? 0.5 : -0.5) * E[2]);
			}
		}
	};

	/** Box, a turned box, in its canonical frame (FShape), one piece's whole. */
	FShape CanonicalBox(const FTurnedBox& Box, const FDreamCityId& Piece)
	{
		FVector Axes[3] = { Box.Rotation.GetAxisX(), Box.Rotation.GetAxisY(), Box.Rotation.GetAxisZ() };
		const double Sizes[3] = { Box.Size.X, Box.Size.Y, Box.Size.Z };
		int32 Order[3] = { 0, 1, 2 };
		const auto Dominant = [&Axes](const int32 Axis)
		{
			const FVector Abs = Axes[Axis].GetAbs();
			return Abs.X >= Abs.Y && Abs.X >= Abs.Z ? 0 : Abs.Y >= Abs.Z ? 1 : 2;
		};
		Algo::Sort(Order, [&](const int32 A, const int32 B)
		{
			const int32 DA = Dominant(A);
			const int32 DB = Dominant(B);
			return DA != DB ? DA < DB : A < B;
		});
		FShape Out;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FVector Axis = Axes[Order[Index]];
			if (Axis[Dominant(Order[Index])] < 0.0)
			{
				Axis = -Axis;
			}
			Out.Axes[Index] = Axis;
			Out.E[Index] = Sizes[Order[Index]];
		}
		Out.Axes[2] = FVector::CrossProduct(Out.Axes[0], Out.Axes[1]).GetSafeNormal();
		Out.E[2] = Sizes[Order[2]];
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Out.U[Axis] = FVector::DotProduct(Box.Center, Out.Axes[Axis]);
		}
		Out.UpdateBounds();
		const FVector3f Half(static_cast<float>(Out.E[0] * 0.5), static_cast<float>(Out.E[1] * 0.5), static_cast<float>(Out.E[2] * 0.5));
		Out.Parts.Add({ Piece, FBox3f(-Half, Half) });
		return Out;
	}

	/** Which boxes may be made one along an axis: the same turn, and the same sizes and middle along the other two. */
	struct FMergeKey
	{
		int64 Values[10] = {};

		bool operator==(const FMergeKey& Other) const
		{
			return FMemory::Memcmp(Values, Other.Values, sizeof(Values)) == 0;
		}

		friend uint32 GetTypeHash(const FMergeKey& Key)
		{
			return FCrc::MemCrc32(Key.Values, sizeof(Key.Values));
		}
	};

	int64 Step(const double Value, const double By)
	{
		return FMath::RoundToInt64(Value / By);
	}

	FMergeKey KeyOf(const FShape& Box, const int32 Along)
	{
		FMergeKey Key;
		int32 Next = 0;
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			for (int32 Component = 0; Component < 3; ++Component)
			{
				Key.Values[Next++] = Step(Box.Axes[Axis][Component], 1e-4);
			}
		}
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (Axis != Along)
			{
				Key.Values[Next++] = Step(Box.E[Axis], Tolerance);
				Key.Values[Next++] = Step(Box.U[Axis], Tolerance);
			}
		}
		return Key;
	}

	/** Boxes (of one lot and material) that meet face to face along Along, with the same cross-section there, made one: each
	 *  run of them is its first, grown to the last, and the rest gone. */
	void MergeAlong(TArray<FShape>& Shapes, TConstArrayView<int32> Boxes, const int32 Along)
	{
		// While runs are made, each part's place along Along is where it stands, not about its box's middle.
		const auto MoveParts = [&Shapes, Along](const int32 Index, const double By)
		{
			for (FPart& Part : Shapes[Index].Parts)
			{
				Part.Where.Min[Along] += static_cast<float>(By);
				Part.Where.Max[Along] += static_cast<float>(By);
			}
		};
		TMap<FMergeKey, TArray<int32>> Lines;
		for (const int32 Index : Boxes)
		{
			if (!Shapes[Index].bGone)
			{
				Lines.FindOrAdd(KeyOf(Shapes[Index], Along)).Add(Index);
				MoveParts(Index, Shapes[Index].U[Along]);
			}
		}
		for (TPair<FMergeKey, TArray<int32>>& Line : Lines)
		{
			TArray<int32>& Members = Line.Value;
			Members.Sort([&Shapes, Along](const int32 A, const int32 B)
			{
				const double StartA = Shapes[A].U[Along] - Shapes[A].E[Along] * 0.5;
				const double StartB = Shapes[B].U[Along] - Shapes[B].E[Along] * 0.5;
				return StartA != StartB ? StartA < StartB : A < B;
			});
			int32 Run = Members[0];
			double RunStart = Shapes[Run].U[Along] - Shapes[Run].E[Along] * 0.5;
			double RunEnd = RunStart + Shapes[Run].E[Along];
			const auto Close = [&Shapes, Along](const int32 Into, const double Start, const double End)
			{
				FShape& Box = Shapes[Into];
				Box.U[Along] = (Start + End) * 0.5;
				Box.E[Along] = End - Start;
				Box.UpdateBounds();
			};
			for (int32 Member = 1; Member < Members.Num(); ++Member)
			{
				FShape& Next = Shapes[Members[Member]];
				const double Start = Next.U[Along] - Next.E[Along] * 0.5;
				if (FMath::Abs(Start - RunEnd) <= Tolerance)
				{
					Shapes[Run].Parts.Append(Next.Parts);
					RunEnd = Start + Next.E[Along];
					Next.bGone = true;
					Next.Parts.Reset();
					continue;
				}
				Close(Run, RunStart, RunEnd);
				Run = Members[Member];
				RunStart = Start;
				RunEnd = Start + Next.E[Along];
			}
			Close(Run, RunStart, RunEnd);
		}
		// Each part about its box's middle again, as it now stands.
		for (const int32 Index : Boxes)
		{
			if (!Shapes[Index].bGone)
			{
				MoveParts(Index, -Shapes[Index].U[Along]);
			}
		}
	}

	/** Whether Inner's every corner lies in Outer, Tolerance about it. */
	bool Holds(const FShape& Outer, const FShape& Inner)
	{
		const FBox Room = Outer.Bounds.ExpandBy(Tolerance);
		if (!Room.IsInsideOrOn(Inner.Bounds.Min) || !Room.IsInsideOrOn(Inner.Bounds.Max))
		{
			return false;
		}
		const FVector Middle = Inner.Center();
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector At = Middle + Inner.Axes[0] * (((Corner & 1) ? 0.5 : -0.5) * Inner.E[0]) + Inner.Axes[1] * (((Corner & 2) ? 0.5 : -0.5) * Inner.E[1])
				+ Inner.Axes[2] * (((Corner & 4) ? 0.5 : -0.5) * Inner.E[2]);
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (FMath::Abs(FVector::DotProduct(At, Outer.Axes[Axis]) - Outer.U[Axis]) > Outer.E[Axis] * 0.5 + Tolerance)
				{
					return false;
				}
			}
		}
		return true;
	}
}

namespace DreamCity::Collision
{
	EDreamCityCollision ModeOf(const FDreamCityInstanceGroup& Group, const bool bMoves)
	{
		using namespace DreamCityCollisionPrivate;
		if (Group.bDecal)
		{
			return EDreamCityCollision::None;
		}
		if (bMoves)
		{
			return EDreamCityCollision::Own;
		}
		// Shown in some rounds alone: switched on its own, whatever its slot says, but that nothing collides with it.
		if (DreamCity::Rounds::Normal(Group.Rounds) != DreamCity::Rounds::Every)
		{
			return Group.Collision == EDreamCityCollision::None ? EDreamCityCollision::None : EDreamCityCollision::Own;
		}
		if (Group.Collision != EDreamCityCollision::Unsaid)
		{
			return Group.Collision;
		}
		if (Group.Shown != EDreamCityShown::Always)
		{
			return EDreamCityCollision::Own;
		}
		return EDreamCityCollision::Merged;
	}

	EDreamCityCollision AsMergeable(const EDreamCityCollision Mode, const EDreamCityMergeable Mergeable)
	{
		if (!IsMerged(Mode))
		{
			return Mode;
		}
		switch (Mergeable)
		{
		case EDreamCityMergeable::Yes:
			return Mode;
		case EDreamCityMergeable::Nothing:
			return EDreamCityCollision::None;
		default:
			return EDreamCityCollision::Own;
		}
	}

	FDreamCityMeshShapes ShapesOf(const FKAggregateGeom& Geometry, const bool bTriangles, UPhysicalMaterial* Material)
	{
		using namespace DreamCityCollisionPrivate;
		FDreamCityMeshShapes Out;
		Out.Material = Material;
		if (bTriangles)
		{
			Out.Mergeable = EDreamCityMergeable::Triangles;
			return Out;
		}
		Out.Shapes.SphereElems = Geometry.SphereElems;
		Out.Shapes.BoxElems = Geometry.BoxElems;
		Out.Shapes.SphylElems = Geometry.SphylElems;
		// A tapered capsule as the box round it, along its Z as a capsule is.
		for (const FKTaperedCapsuleElem& Tapered : Geometry.TaperedCapsuleElems)
		{
			const float Radius = FMath::Max(Tapered.Radius0, Tapered.Radius1);
			FKBoxElem Box(2.0f * Radius, 2.0f * Radius, Tapered.Length + Tapered.Radius0 + Tapered.Radius1);
			Box.Center = Tapered.Center;
			Box.Rotation = Tapered.Rotation;
			Out.Shapes.BoxElems.Add(Box);
		}
		for (const FKConvexElem& Convex : Geometry.ConvexElems)
		{
			const FBox Bounds = Convex.ElemBox;
			if (!Bounds.IsValid || Bounds.GetVolume() <= UE_SMALL_NUMBER)
			{
				continue;
			}
			if (VolumeOf(Convex) < LeastConvexFill * Bounds.GetVolume())
			{
				Out.Shapes = FKAggregateGeom();
				Out.Mergeable = EDreamCityMergeable::Hollow;
				return Out;
			}
			const FTransform At = FTransform(Bounds.GetCenter()) * Convex.GetTransform();
			FKBoxElem Box(static_cast<float>(Bounds.GetSize().X), static_cast<float>(Bounds.GetSize().Y), static_cast<float>(Bounds.GetSize().Z));
			Box.Center = At.GetLocation();
			Box.Rotation = At.Rotator();
			Out.Shapes.BoxElems.Add(Box);
		}
		Out.Mergeable = Out.Shapes.GetElementCount() > 0 ? EDreamCityMergeable::Yes : EDreamCityMergeable::Nothing;
		return Out;
	}

	FDreamCityMeshShapes ShapesOf(const UStaticMesh& Mesh)
	{
		const UBodySetup* Body = Mesh.GetBodySetup();
		if (!Body)
		{
			return FDreamCityMeshShapes();
		}
		return ShapesOf(Body->AggGeom, Body->GetCollisionTraceFlag() == CTF_UseComplexAsSimple, Body->PhysMaterial);
	}

	TArray<FDreamCityLotBody> MergeLots(const TConstArrayView<FDreamCityMergeGroup> Groups, const FTransform& ToLocal)
	{
		using namespace DreamCityCollisionPrivate;
		// Every shape of every piece, where the piece stands; each lot and material told by the order it first comes in.
		TArray<FShape> Shapes;
		TArray<FDreamCityId> LotOrder;
		TMap<FDreamCityId, int32> LotIndex;
		TArray<UPhysicalMaterial*> MaterialOrder;
		for (const FDreamCityMergeGroup& Group : Groups)
		{
			if (!Group.Mesh || Group.Mesh->Mergeable != EDreamCityMergeable::Yes)
			{
				continue;
			}
			const int32 Material = MaterialOrder.AddUnique(Group.Mesh->Material);
			const FKAggregateGeom& Geometry = Group.Mesh->Shapes;
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				const FDreamCityId Piece = Group.Pieces.IsValidIndex(Index) ? Group.Pieces[Index] : FDreamCityId();
				const FDreamCityId Lot = Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId();
				int32* FoundLot = LotIndex.Find(Lot);
				const int32 LotOf = FoundLot ? *FoundLot : LotIndex.Add(Lot, LotOrder.Add(Lot));
				const FTransform Piecewise = Group.Transforms[Index] * ToLocal;
				const FVector Scale = Piecewise.GetScale3D();
				const double ScaleBy = Scale.GetAbs().GetMax();
				const bool bApart = Group.bApart;
				const auto Add = [&Shapes, LotOf, Material, bApart](FShape&& Shape)
				{
					Shape.Lot = LotOf;
					Shape.Material = Material;
					Shape.bApart = bApart;
					Shapes.Add(MoveTemp(Shape));
				};
				for (const FKSphereElem& Sphere : Geometry.SphereElems)
				{
					if (IsUniform(Scale))
					{
						FShape Shape;
						Shape.Kind = EKind::Sphere;
						Shape.Sphere = Sphere;
						Shape.Sphere.Center = Piecewise.TransformPosition(Sphere.Center);
						Shape.Sphere.Radius = static_cast<float>(Sphere.Radius * ScaleBy);
						Shape.Bounds = FBox::BuildAABB(Shape.Sphere.Center, FVector(Shape.Sphere.Radius));
						Shape.Parts.Add({ Piece, FBox3f(FVector3f(-Shape.Sphere.Radius), FVector3f(Shape.Sphere.Radius)) });
						Add(MoveTemp(Shape));
					}
					else
					{
						Add(CanonicalBox(BoxRound(FVector(Sphere.Radius), FTransform(Sphere.Center), Piecewise), Piece));
					}
				}
				for (const FKBoxElem& Box : Geometry.BoxElems)
				{
					Add(CanonicalBox(BoxRound(FVector(Box.X, Box.Y, Box.Z) * 0.5, FTransform(Box.Rotation, Box.Center), Piecewise), Piece));
				}
				for (const FKSphylElem& Sphyl : Geometry.SphylElems)
				{
					const FTransform Elem(Sphyl.Rotation, Sphyl.Center);
					if (IsUniform(Scale))
					{
						FShape Shape;
						Shape.Kind = EKind::Capsule;
						Shape.Capsule = Sphyl;
						Shape.Capsule.Center = Piecewise.TransformPosition(Sphyl.Center);
						Shape.Capsule.Rotation = (Piecewise.GetRotation() * Sphyl.Rotation.Quaternion()).Rotator();
						Shape.Capsule.Radius = static_cast<float>(Sphyl.Radius * ScaleBy);
						Shape.Capsule.Length = static_cast<float>(Sphyl.Length * ScaleBy);
						const FVector Half = Shape.Capsule.Rotation.Quaternion().RotateVector(FVector(0.0, 0.0, Shape.Capsule.Length * 0.5));
						Shape.Bounds = FBox::BuildAABB(Shape.Capsule.Center + Half, FVector(Shape.Capsule.Radius)) + FBox::BuildAABB(Shape.Capsule.Center - Half, FVector(Shape.Capsule.Radius));
						const FVector3f Extent(Shape.Capsule.Radius, Shape.Capsule.Radius, Shape.Capsule.Length * 0.5f + Shape.Capsule.Radius);
						Shape.Parts.Add({ Piece, FBox3f(-Extent, Extent) });
						Add(MoveTemp(Shape));
					}
					else
					{
						Add(CanonicalBox(BoxRound(FVector(Sphyl.Radius, Sphyl.Radius, Sphyl.Length * 0.5 + Sphyl.Radius), Elem, Piecewise), Piece));
					}
				}
			}
		}

		// Each lot's shapes of each material: boxes made one, along each axis and again, then those held by another left out.
		TMap<TPair<int32, int32>, TArray<int32>> Sets;
		TArray<TPair<int32, int32>> SetOrder;
		for (int32 Index = 0; Index < Shapes.Num(); ++Index)
		{
			const TPair<int32, int32> Key(Shapes[Index].Lot, Shapes[Index].Material);
			TArray<int32>* Found = Sets.Find(Key);
			if (!Found)
			{
				SetOrder.Add(Key);
				Found = &Sets.Add(Key);
			}
			Found->Add(Index);
		}
		SetOrder.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });

		TArray<FDreamCityLotBody> Bodies;
		for (const TPair<int32, int32>& Key : SetOrder)
		{
			const TArray<int32>& Set = Sets[Key];
			// A piece kept apart is neither made one with another nor left out within one, nor does it leave another out: hidden,
			// it takes nothing of the others with it.
			TArray<int32> Boxes;
			for (const int32 Index : Set)
			{
				if (Shapes[Index].Kind == EKind::Box && !Shapes[Index].bApart)
				{
					Boxes.Add(Index);
				}
			}
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					MergeAlong(Shapes, Boxes, Axis);
				}
			}
			for (const int32 Inner : Boxes)
			{
				if (Shapes[Inner].bGone)
				{
					continue;
				}
				for (const int32 Outer : Boxes)
				{
					if (Outer != Inner && !Shapes[Outer].bGone && Holds(Shapes[Outer], Shapes[Inner]))
					{
						// Of two the same, the first stays.
						if (!(Holds(Shapes[Inner], Shapes[Outer]) && Inner < Outer))
						{
							Shapes[Inner].bGone = true;
							break;
						}
					}
				}
			}

			// From the ground up, in bodies a hit can tell the shapes of apart.
			TArray<int32> Kept;
			for (const int32 Index : Set)
			{
				if (!Shapes[Index].bGone)
				{
					Kept.Add(Index);
				}
			}
			Kept.Sort([&Shapes](const int32 A, const int32 B)
			{
				const FVector& MinA = Shapes[A].Bounds.Min;
				const FVector& MinB = Shapes[B].Bounds.Min;
				if (MinA.Z != MinB.Z)
				{
					return MinA.Z < MinB.Z;
				}
				if (MinA.X != MinB.X)
				{
					return MinA.X < MinB.X;
				}
				return MinA.Y != MinB.Y ? MinA.Y < MinB.Y : A < B;
			});
			for (int32 Start = 0; Start < Kept.Num(); Start += MaxShapesPerBody)
			{
				const int32 End = FMath::Min(Start + MaxShapesPerBody, Kept.Num());
				FDreamCityLotBody& Body = Bodies.AddDefaulted_GetRef();
				Body.Material = MaterialOrder[Key.Value];
				Body.Table.Lot = LotOrder[Key.Key];
				// As the body's elements go: its spheres, its boxes, then its capsules.
				for (const EKind Kind : { EKind::Sphere, EKind::Box, EKind::Capsule })
				{
					for (int32 Each = Start; Each < End; ++Each)
					{
						const FShape& Shape = Shapes[Kept[Each]];
						if (Shape.Kind != Kind)
						{
							continue;
						}
						if (Kind == EKind::Sphere)
						{
							Body.Shapes.SphereElems.Add(Shape.Sphere);
						}
						else if (Kind == EKind::Box)
						{
							FKBoxElem Box(static_cast<float>(Shape.E[0]), static_cast<float>(Shape.E[1]), static_cast<float>(Shape.E[2]));
							Box.Center = Shape.Center();
							Box.Rotation = Shape.Rotation().Rotator();
							Body.Shapes.BoxElems.Add(Box);
						}
						else
						{
							Body.Shapes.SphylElems.Add(Shape.Capsule);
						}
						Body.Table.First.Add(Body.Table.Pieces.Num());
						for (const FPart& Part : Shape.Parts)
						{
							Body.Table.Pieces.Add(Part.Piece);
							Body.Table.Where.Add(Part.Where);
						}
					}
				}
				Body.Table.First.Add(Body.Table.Pieces.Num());
			}
		}
		return Bodies;
	}

	FDreamCityId PieceAt(const FKAggregateGeom& Shapes, const FDreamCityLotShapes& Table, const int32 Shape, const FVector& Where)
	{
		using namespace DreamCityCollisionPrivate;
		if (Shape < 0 || Shape >= Table.Num() || Shape >= Shapes.GetElementCount())
		{
			return FDreamCityId();
		}
		const int32 First = Table.First[Shape];
		const int32 Last = Table.First[Shape + 1];
		if (Last - First <= 1)
		{
			return Last > First && Table.Pieces.IsValidIndex(First) ? Table.Pieces[First] : FDreamCityId();
		}
		// Only boxes are made of more than one piece.
		const int32 Box = Shape - Shapes.SphereElems.Num();
		if (!Shapes.BoxElems.IsValidIndex(Box))
		{
			return Table.Pieces[First];
		}
		const FKBoxElem& Elem = Shapes.BoxElems[Box];
		const FVector3f Local(FTransform(Elem.Rotation, Elem.Center).InverseTransformPosition(Where));
		int32 Nearest = First;
		double Least = TNumericLimits<double>::Max();
		for (int32 Part = First; Part < Last && Table.Where.IsValidIndex(Part); ++Part)
		{
			const double Distance = Table.Where[Part].ComputeSquaredDistanceToPoint(Local);
			if (Distance < Least)
			{
				Least = Distance;
				Nearest = Part;
			}
		}
		return Table.Pieces[Nearest];
	}
}
