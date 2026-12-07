// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityHandEdits.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"

namespace DreamCityHandEditsPrivate
{
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube");

	/** The mesh a cell's pieces are baked with, as a package path: the box for slots drawn as boxes. */
	FString BakedMesh(const FDreamCityCellPieces& Pieces)
	{
		return Pieces.Mesh.IsEmpty() ? FString(BoxMesh) : Pieces.Mesh;
	}

	FString MeshOf(const UInstancedStaticMeshComponent& Component)
	{
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		return Mesh ? Mesh->GetOutermost()->GetName() : FString();
	}

	FString PackageOf(const FString& Path)
	{
		int32 Dot = INDEX_NONE;
		return Path.FindChar(TEXT('.'), Dot) ? Path.Left(Dot) : Path;
	}

	TArray<FTransform> InstancesOf(const UInstancedStaticMeshComponent& Component)
	{
		TArray<FTransform> Transforms;
		Transforms.SetNum(Component.GetInstanceCount());
		for (int32 Index = 0; Index < Transforms.Num(); ++Index)
		{
			Component.GetInstanceTransform(Index, Transforms[Index], true);
		}
		return Transforms;
	}

	/** Past this many pairs to compare, the middle of two runs is lined up piece by piece instead. */
	constexpr int64 MaxAlignment = 40'000'000;

	/**
	 * Which of the instances now each baked piece is: its index in Now, or INDEX_NONE where it was removed. An
	 * instanced mesh keeps its order as pieces go and come, so the two run side by side. What they share at either end
	 * is matched as it is; in between, the longest run of pieces still where they were baked anchors the rest, and
	 * between two anchors baked pieces and instances pair up in order -- moved -- the baked left over removed, the
	 * instances left over added.
	 */
	TArray<int32> Match(TConstArrayView<FTransform> Now, TConstArrayView<FTransform> Baked, const double Tolerance)
	{
		TArray<int32> NowOf;
		NowOf.Init(INDEX_NONE, Baked.Num());
		const auto Same = [&](const int32 Piece, const int32 Instance) { return Now[Instance].Equals(Baked[Piece], Tolerance); };

		int32 Head = 0;
		while (Head < Baked.Num() && Head < Now.Num() && Same(Head, Head))
		{
			NowOf[Head] = Head;
			++Head;
		}
		int32 BakedEnd = Baked.Num();
		int32 NowEnd = Now.Num();
		while (BakedEnd > Head && NowEnd > Head && Same(BakedEnd - 1, NowEnd - 1))
		{
			NowOf[--BakedEnd] = --NowEnd;
		}
		const int32 Rows = BakedEnd - Head;
		const int32 Columns = NowEnd - Head;
		if (Rows == 0 || Columns == 0)
		{
			return NowOf;
		}

		// The anchors: the longest common run, by dynamic programming over the middle.
		TArray<TPair<int32, int32>> Anchors;
		if (static_cast<int64>(Rows + 1) * (Columns + 1) <= MaxAlignment)
		{
			TArray<int32> Table;
			Table.SetNumZeroed((Rows + 1) * (Columns + 1));
			const auto At = [Columns](const int32 Row, const int32 Column) { return Row * (Columns + 1) + Column; };
			for (int32 Row = Rows - 1; Row >= 0; --Row)
			{
				for (int32 Column = Columns - 1; Column >= 0; --Column)
				{
					Table[At(Row, Column)] = Same(Head + Row, Head + Column)
						? Table[At(Row + 1, Column + 1)] + 1
						: FMath::Max(Table[At(Row + 1, Column)], Table[At(Row, Column + 1)]);
				}
			}
			for (int32 Row = 0, Column = 0; Row < Rows && Column < Columns;)
			{
				if (Same(Head + Row, Head + Column))
				{
					Anchors.Emplace(Head + Row++, Head + Column++);
				}
				else if (Table[At(Row + 1, Column)] >= Table[At(Row, Column + 1)])
				{
					++Row;
				}
				else
				{
					++Column;
				}
			}
		}
		Anchors.Emplace(BakedEnd, NowEnd);

		// Between anchors, pieces and instances pair up in order.
		int32 Piece = Head;
		int32 Instance = Head;
		for (const TPair<int32, int32>& Anchor : Anchors)
		{
			while (Piece < Anchor.Key && Instance < Anchor.Value)
			{
				NowOf[Piece++] = Instance++;
			}
			Piece = Anchor.Key;
			Instance = Anchor.Value;
			if (Piece < BakedEnd)
			{
				NowOf[Piece++] = Instance++;
			}
		}
		return NowOf;
	}

	struct FSelectionGroup
	{
		FDreamCityCellPieces Pieces;
		TArray<FTransform> Now;
		TArray<FVector3f> Tints;
		TArray<FVector2f> Grimes;
		TArray<FVector3f> Lights;
		TArray<int32> NowOf;
		bool bResetMesh = false;
	};

	/** The part of a group made of these pieces and the instances they stand for, laid out as ApplySelection lays a group
	 *  out: the pieces' instances in the pieces' order. With bExtras, the instances no piece of the group stands for follow. */
	FSelectionGroup PartOf(const FSelectionGroup& Group, const TConstArrayView<int32> Pieces, const bool bExtras)
	{
		FSelectionGroup Part;
		Part.Pieces.Mesh = Group.Pieces.Mesh;
		Part.Pieces.Materials = Group.Pieces.Materials;
		Part.Pieces.bDecal = Group.Pieces.bDecal;
		Part.Pieces.Shown = Group.Pieces.Shown;
		Part.Pieces.Rounds = Group.Pieces.Rounds;
		Part.Pieces.Collision = Group.Pieces.Collision;
		Part.bResetMesh = Group.bResetMesh;
		const auto AddNow = [&Group, &Part](const int32 Current)
		{
			Part.Now.Add(Group.Now[Current]);
			if (!Group.Tints.IsEmpty())
			{
				Part.Tints.Add(Group.Tints[Current]);
			}
			if (!Group.Grimes.IsEmpty())
			{
				Part.Grimes.Add(Group.Grimes[Current]);
			}
			if (!Group.Lights.IsEmpty())
			{
				Part.Lights.Add(Group.Lights[Current]);
			}
		};
		for (const int32 Piece : Pieces)
		{
			Part.Pieces.Baked.Add(Group.Pieces.Baked[Piece]);
			Part.Pieces.Instances.Add(Group.Pieces.Instances[Piece]);
			Part.Pieces.Lots.Add(Group.Pieces.Lots[Piece]);
			if (!Group.Pieces.Tints.IsEmpty())
			{
				Part.Pieces.Tints.Add(Group.Pieces.Tints[Piece]);
			}
			if (!Group.Pieces.Grimes.IsEmpty())
			{
				Part.Pieces.Grimes.Add(Group.Pieces.Grimes[Piece]);
			}
			if (!Group.Pieces.Lights.IsEmpty())
			{
				Part.Pieces.Lights.Add(Group.Pieces.Lights[Piece]);
			}
			const int32 Current = Group.NowOf[Piece];
			Part.NowOf.Add(Current == INDEX_NONE ? INDEX_NONE : Part.Now.Num());
			if (Current != INDEX_NONE)
			{
				AddNow(Current);
			}
		}
		if (bExtras)
		{
			TBitArray<> Owned(false, Group.Now.Num());
			for (const int32 Current : Group.NowOf)
			{
				if (Current != INDEX_NONE)
				{
					Owned[Current] = true;
				}
			}
			for (int32 Current = 0; Current < Group.Now.Num(); ++Current)
			{
				if (!Owned[Current])
				{
					AddNow(Current);
				}
			}
		}
		return Part;
	}

	/** How many times a group is looked at again after pieces were taken out of it, before the rest go alone too. */
	constexpr int32 MaxIsolationRounds = 8;

	/**
	 * Adds a group to Groups as the component or components it must be: removing an alignment anchor must not give an
	 * unselected edit another piece's identity. The pieces whose instances the matching would read differently from
	 * the group's own pairing -- two pieces swapped, one moved onto where another was baked -- stand alone, a component
	 * each, with their instances; the rest stay one component for as long as the matching reads them back as they are,
	 * and the instances no piece stands for stay with them. The next bake groups the pieces together again.
	 */
	void AppendStableGroups(TArray<FSelectionGroup>& Groups, FSelectionGroup&& Group)
	{
		TArray<int32> Shared;
		Shared.Reserve(Group.Pieces.Baked.Num());
		for (int32 Piece = 0; Piece < Group.Pieces.Baked.Num(); ++Piece)
		{
			Shared.Add(Piece);
		}
		TArray<int32> Alone;
		for (int32 Round = 0;; ++Round)
		{
			const FSelectionGroup Part = PartOf(Group, Shared, true);
			const TArray<int32> Read = Match(Part.Now, Part.Pieces.Baked, 0.1);
			if (Read == Part.NowOf)
			{
				break;
			}
			TArray<int32> Stays;
			for (int32 Index = 0; Index < Shared.Num(); ++Index)
			{
				(Read[Index] == Part.NowOf[Index] && Round < MaxIsolationRounds ? Stays : Alone).Add(Shared[Index]);
			}
			Shared = MoveTemp(Stays);
		}

		FSelectionGroup Rest = PartOf(Group, Shared, true);
		if (!Rest.Pieces.Baked.IsEmpty() || !Rest.Now.IsEmpty() || Alone.IsEmpty())
		{
			Groups.Add(MoveTemp(Rest));
		}
		Alone.Sort();
		for (const int32 Piece : Alone)
		{
			Groups.Add(PartOf(Group, MakeArrayView(&Piece, 1), false));
		}
	}

	/** Apply selected edits against one snapshot. Mesh selections get a separate group when necessary. */
	void ApplySelection(const TConstArrayView<FDreamCityHandEdit> Edits, const bool bAdopt)
	{
		TSet<ADreamCityCellActor*> Cells;
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (Edit.Cell.IsValid() && (!bAdopt || Edit.Kind != EDreamCityHandEdit::Added))
			{
				Cells.Add(Edit.Cell.Get());
			}
		}
		for (ADreamCityCellActor* Cell : Cells)
		{
			Cell->Modify();
			const int32 GroupCount = Cell->Pieces.Num();
			for (int32 GroupIndex = 0; GroupIndex < GroupCount; ++GroupIndex)
			{
				const FDreamCityCellPieces Old = Cell->Pieces[GroupIndex];
				if (!Old.Component)
				{
					continue;
				}
				TArray<const FDreamCityHandEdit*> Selected;
				for (const FDreamCityHandEdit& Edit : Edits)
				{
					if (Edit.Cell.Get() == Cell && Edit.Pieces == GroupIndex && (!bAdopt || Edit.Kind != EDreamCityHandEdit::Added))
					{
						Selected.Add(&Edit);
					}
				}
				if (Selected.IsEmpty())
				{
					continue;
				}
				const auto Has = [&Selected](const EDreamCityHandEdit Kind, const int32 Piece)
				{
					return Selected.ContainsByPredicate([Kind, Piece](const FDreamCityHandEdit* Edit) { return Edit->Kind == Kind && Edit->Piece == Piece; });
				};
				const TArray<FTransform> Now = InstancesOf(*Old.Component);
				const TArray<int32> NowOf = Match(Now, Old.Baked, 0.1);
				const bool bMeshChanged = MeshOf(*Old.Component) != PackageOf(BakedMesh(Old));
				TBitArray<> Matched(false, Now.Num());
				FSelectionGroup Kept, Split;
				Kept.Pieces.Mesh = Old.Mesh;
				Kept.Pieces.Materials = Old.Materials;
				Kept.Pieces.bDecal = Old.bDecal;
				Split.Pieces.bDecal = Old.bDecal;
				Kept.Pieces.Shown = Old.Shown;
				Split.Pieces.Shown = Old.Shown;
				Kept.Pieces.Rounds = Old.Rounds;
				Split.Pieces.Rounds = Old.Rounds;
				Kept.Pieces.Collision = Old.Collision;
				Split.Pieces.Collision = Old.Collision;
				Kept.Pieces.CullDistance = Old.CullDistance;
				Split.Pieces.CullDistance = Old.CullDistance;
				Split.Pieces.Mesh = bAdopt ? MeshOf(*Old.Component) : Old.Mesh;
				Split.Pieces.Materials = bAdopt ? TArray<FString>() : Old.Materials;
				Split.bResetMesh = true;
				for (int32 Piece = 0; Piece < Old.Baked.Num(); ++Piece)
				{
					const int32 Current = NowOf[Piece];
					if (Current != INDEX_NONE)
					{
						Matched[Current] = true;
					}
					if (bAdopt && Has(EDreamCityHandEdit::Removed, Piece))
					{
						continue;
					}
					const bool bRestoreRemoved = !bAdopt && Current == INDEX_NONE && Has(EDreamCityHandEdit::Removed, Piece);
					// A removed piece has no MeshChanged row, but must return with its own baked mesh.
					const bool bSplit = (Current != INDEX_NONE && Has(EDreamCityHandEdit::MeshChanged, Piece))
						|| (bRestoreRemoved && bMeshChanged);
					FSelectionGroup& Target = bSplit ? Split : Kept;
					const bool bMoved = Has(EDreamCityHandEdit::Moved, Piece);
					Target.Pieces.Baked.Add(bAdopt && bMoved && Current != INDEX_NONE ? Now[Current] : Old.Baked[Piece]);
					Target.Pieces.Instances.Add(Old.Instances.IsValidIndex(Piece) ? Old.Instances[Piece] : FDreamCityId());
					Target.Pieces.Lots.Add(Old.Lots.IsValidIndex(Piece) ? Old.Lots[Piece] : FDreamCityId());
					const FVector3f Tint = Old.Tints.IsValidIndex(Piece) ? Old.Tints[Piece] : FVector3f::OneVector;
					if (!Old.Tints.IsEmpty())
					{
						Target.Pieces.Tints.Add(Tint);
					}
					const FVector2f Grime = Old.Grimes.IsValidIndex(Piece) ? Old.Grimes[Piece] : FVector2f::ZeroVector;
					if (!Old.Grimes.IsEmpty())
					{
						Target.Pieces.Grimes.Add(Grime);
					}
					const FVector3f Light = Old.Lights.IsValidIndex(Piece) ? Old.Lights[Piece] : FVector3f::ZeroVector;
					if (!Old.Lights.IsEmpty())
					{
						Target.Pieces.Lights.Add(Light);
					}
					const bool bPresent = Current != INDEX_NONE || bRestoreRemoved;
					Target.NowOf.Add(bPresent ? Target.Now.Num() : INDEX_NONE);
					if (bPresent)
					{
						Target.Now.Add(!bAdopt && (bMoved || Current == INDEX_NONE) ? Old.Baked[Piece] : Now[Current]);
						if (!Old.Tints.IsEmpty())
						{
							Target.Tints.Add(Tint);
						}
						if (!Old.Grimes.IsEmpty())
						{
							Target.Grimes.Add(Grime);
						}
						if (!Old.Lights.IsEmpty())
						{
							Target.Lights.Add(Light);
						}
					}
				}
				for (int32 Extra = 0; Extra < Now.Num(); ++Extra)
				{
					const bool bRemove = !bAdopt && Selected.ContainsByPredicate([Extra](const FDreamCityHandEdit* Edit)
					{
						return Edit->Kind == EDreamCityHandEdit::Added && Edit->NowIndex == Extra;
					});
					if (!Matched[Extra] && !bRemove)
					{
						Kept.Now.Add(Now[Extra]);
						if (!Old.Tints.IsEmpty())
						{
							Kept.Tints.Add(FVector3f::OneVector);
						}
						if (!Old.Grimes.IsEmpty())
						{
							Kept.Grimes.Add(FVector2f::ZeroVector);
						}
						if (!Old.Lights.IsEmpty())
						{
							Kept.Lights.Add(FVector3f::ZeroVector);
						}
					}
				}
				TArray<FSelectionGroup> Groups;
				if (!Kept.Pieces.Baked.IsEmpty() || !Kept.Now.IsEmpty() || Split.Pieces.Baked.IsEmpty())
				{
					AppendStableGroups(Groups, MoveTemp(Kept));
				}
				if (!Split.Pieces.Baked.IsEmpty())
				{
					AppendStableGroups(Groups, MoveTemp(Split));
				}
				// Clone every new component before changing the source's mesh, materials or instances.
				for (int32 Index = 0; Index < Groups.Num(); ++Index)
				{
					FDreamCityCellPieces& Pieces = Groups[Index].Pieces;
					if (Index == 0)
					{
						Pieces.Component = Old.Component;
					}
					else
					{
						Pieces.Component = NewObject<UInstancedStaticMeshComponent>(Cell, Old.Component->GetClass(),
							MakeUniqueObjectName(Cell, Old.Component->GetClass(), TEXT("Pieces")), RF_Transactional, Old.Component);
						Pieces.Component->SetupAttachment(Cell->GetRootComponent());
						Cell->AddInstanceComponent(Pieces.Component);
						Pieces.Component->RegisterComponent();
						Pieces.Component->SetWorldTransform(Old.Component->GetComponentTransform());
					}
				}
				for (int32 Index = 0; Index < Groups.Num(); ++Index)
				{
					FSelectionGroup& Group = Groups[Index];
					UInstancedStaticMeshComponent& Component = *Group.Pieces.Component;
					Component.Modify();
					if (Group.bResetMesh)
					{
						if (!bAdopt)
						{
							const FString Path = PackageOf(BakedMesh(Group.Pieces));
							Component.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path))));
						}
						Component.EmptyOverrideMaterials();
						DreamCity::ApplyMaterials(Component, Group.Pieces.Materials);
					}
					Component.ClearInstances();
					Component.AddInstances(Group.Now, false, true);
					DreamCity::ApplyCustomData(Component, 0, Group.Tints, Group.Grimes, Group.Lights);
					if (Index == 0)
					{
						Cell->Pieces[GroupIndex] = MoveTemp(Group.Pieces);
					}
					else
					{
						Cell->Pieces.Add(MoveTemp(Group.Pieces));
					}
				}
			}
			Cell->MarkPackageDirty();
		}
	}
}

namespace DreamCity::HandEdits
{
	TArray<FDreamCityHandEdit> Find(UWorld& World, const FString& CityPath, const double Tolerance)
	{
		using namespace DreamCityHandEditsPrivate;
		TArray<FDreamCityHandEdit> Edits;
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			ADreamCityCellActor* Cell = *It;
			if (Cell->City != CityPath)
			{
				continue;
			}
			for (int32 PiecesIndex = 0; PiecesIndex < Cell->Pieces.Num(); ++PiecesIndex)
			{
				const FDreamCityCellPieces& Pieces = Cell->Pieces[PiecesIndex];
				if (!Pieces.Component)
				{
					continue;
				}
				const auto Edit = [&](const EDreamCityHandEdit Kind, const int32 Piece, const FTransform& Now, const int32 NowIndex = INDEX_NONE)
				{
					FDreamCityHandEdit& Added = Edits.AddDefaulted_GetRef();
					Added.Cell = Cell;
					Added.Pieces = PiecesIndex;
					Added.Piece = Piece;
					Added.NowIndex = NowIndex;
					Added.Kind = Kind;
					Added.Now = Now;
					if (Pieces.Baked.IsValidIndex(Piece))
					{
						Added.Baked = Pieces.Baked[Piece];
						Added.Instance = Pieces.Instances.IsValidIndex(Piece) ? Pieces.Instances[Piece] : FDreamCityId();
						Added.Lot = Pieces.Lots.IsValidIndex(Piece) ? Pieces.Lots[Piece] : FDreamCityId();
					}
					return &Added;
				};

				const TArray<FTransform> Now = InstancesOf(*Pieces.Component);
				const TArray<int32> NowOf = Match(Now, Pieces.Baked, Tolerance);
				const FString Mesh = MeshOf(*Pieces.Component);
				const bool bMeshChanged = Mesh != PackageOf(BakedMesh(Pieces));
				TBitArray<> Matched(false, Now.Num());
				for (int32 Piece = 0; Piece < Pieces.Baked.Num(); ++Piece)
				{
					if (NowOf[Piece] == INDEX_NONE)
					{
						Edit(EDreamCityHandEdit::Removed, Piece, Pieces.Baked[Piece]);
						continue;
					}
					Matched[NowOf[Piece]] = true;
					if (!Now[NowOf[Piece]].Equals(Pieces.Baked[Piece], Tolerance))
					{
						Edit(EDreamCityHandEdit::Moved, Piece, Now[NowOf[Piece]], NowOf[Piece]);
					}
					if (bMeshChanged)
					{
						Edit(EDreamCityHandEdit::MeshChanged, Piece, Now[NowOf[Piece]], NowOf[Piece])->Mesh = Mesh;
					}
				}
				for (int32 Extra = 0; Extra < Now.Num(); ++Extra)
				{
					if (!Matched[Extra])
					{
						Edit(EDreamCityHandEdit::Added, INDEX_NONE, Now[Extra], Extra);
					}
				}
			}
		}
		return Edits;
	}

	int32 Adopt(const TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides)
	{
		using namespace DreamCityHandEditsPrivate;
		Overrides.Modify();
		int32 Kept = 0;
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (!Edit.Instance.IsValid() || Edit.Kind == EDreamCityHandEdit::Added)
			{
				continue;
			}
			FDreamCityInstanceOverride& Override = Overrides.FindOrAddInstance(Edit.Instance, Edit.Lot);
			switch (Edit.Kind)
			{
			case EDreamCityHandEdit::Moved:
				// The city grows it at Generated and baked it at Old * Generated; it should be at New * Generated = Now.
				Override.Offset = Edit.Now.GetRelativeTransform(Edit.Baked) * Override.Offset;
				break;
			case EDreamCityHandEdit::Removed:
				Override.bHidden = true;
				break;
			case EDreamCityHandEdit::MeshChanged:
				Override.Mesh = Edit.Mesh;
				break;
			default:
				break;
			}
			++Kept;
		}

		ApplySelection(Edits, true);
		return Kept;
	}

	void Revert(const TConstArrayView<FDreamCityHandEdit> Edits)
	{
		using namespace DreamCityHandEditsPrivate;
		ApplySelection(Edits, false);
	}

	void LetGo(const TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides)
	{
		Adopt(Edits, Overrides);
		for (const FDreamCityHandEdit& Edit : Edits)
		{
			if (Edit.Lot.IsValid())
			{
				Overrides.FindOrAddLot(Edit.Lot).bDetached = true;
			}
		}
	}
}
