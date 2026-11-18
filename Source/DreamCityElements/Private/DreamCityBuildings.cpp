// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBuildings.h"

#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLettering.h"
#include "DreamCityRandom.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace DreamCityBuildingsPrivate
{
	/**
	 * A mesh placed as its instance says: turned into the scope's axes, then scaled, rotated and moved by the instance.
	 * The instance's scale runs along the scope's axes, so each is carried to the mesh axis turned onto it; composing the
	 * two transforms would scale the mesh along its own axes, and a mesh modelled standing on Z would be stretched out
	 * of its face where the scope stretches it up.
	 */
	FTransform MeshTransform(const FQuat& Turn, const FTransform& Instance)
	{
		const FVector Scale = Instance.GetScale3D();
		FVector MeshScale;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const FVector Onto = Turn.RotateVector(FVector(Axis == 0, Axis == 1, Axis == 2)).GetAbs();
			MeshScale[Axis] = Scale[Onto.X >= Onto.Y && Onto.X >= Onto.Z ? 0 : (Onto.Y >= Onto.Z ? 1 : 2)];
		}
		return FTransform(Instance.GetRotation() * Turn, Instance.GetTranslation(), MeshScale);
	}
}

void FDreamCityBuildingTarget::Add(const FDreamCityBuilding& Building)
{
	for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
	{
		AddPolygon(Polygon);
	}
	AddLetters(Building.Letters);
	AddAdverts(Building.Adverts);
	for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
	{
		if (const TArray<FDreamCitySurfaceMesh>* Made = MadeOf ? MadeOf(Piece.Instance) : nullptr)
		{
			Append(*Made, {});
			continue;
		}
		AddPiece(Piece, Building.Lot);
	}
}

void FDreamCityBuildingTarget::AddPolygon(const FDreamCityGrammarPolygon& Polygon)
{
	FString Material = Polygon.Material.IsNone() ? FString() : Polygon.Material.ToString();
	if (Material.IsEmpty() && !Polygon.Mesh.IsEmpty())
	{
		// The cut edge of a tiling, drawn in what its pieces are drawn in.
		const FString* Known = KnownMaterials ? KnownMaterials->Find(Polygon.Mesh) : nullptr;
		if (!Known)
		{
			Known = MaterialOfMesh.Find(Polygon.Mesh);
		}
		if (Known)
		{
			Material = *Known;
		}
		else
		{
			Material = DreamCity::FirstMaterialOf(Polygon.Mesh);
			MaterialOfMesh.Add(Polygon.Mesh, Material);
		}
	}
	// White, and in its corners' alpha a random of its own, from its identity, as an instanced piece has one: of the
	// windows a material lights at night, which are lit (Kits.md).
	FDreamCitySurfaceLayout Coloured;
	Coloured.bColors = true;
	FDreamCitySurfaceMesh& Surface = SurfaceFor(Material, Coloured);
	Surface.AddPolygon(Polygon.Points, Polygon.Normal, Polygon.UAxis, Polygon.VAxis, Polygon.UVOrigin, Polygon.UVOffset);
	const FColor Shade(255, 255, 255, static_cast<uint8>((Polygon.Instance.Value >> 24) & 0xFF));
	while (Surface.Colors.Num() < Surface.Positions.Num())
	{
		Surface.Colors.Add(Shade);
	}
}

void FDreamCityBuildingTarget::AddTriangles(const FString& Material, const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> CornerUVs)
{
	SurfaceFor(Material).AddTriangles(Corners, CornerUVs);
}

void FDreamCityBuildingTarget::AddLetters(const TConstArrayView<FDreamCityLetters> Letters)
{
	for (const FDreamCityLetters& Sign : Letters)
	{
		if (!Sign.Colour.IsSet())
		{
			AddTriangles(Sign.Material, Sign.Corners, Sign.UVs);
			continue;
		}
		// A brand's letters in its colour, its corners' colour linear as a material reads it.
		FDreamCitySurfaceLayout Coloured;
		Coloured.bColors = true;
		FDreamCitySurfaceMesh& Surface = SurfaceFor(Sign.Material, Coloured);
		Surface.AddTriangles(Sign.Corners, Sign.UVs);
		const FColor Colour = FLinearColor::FromSRGBColor(Sign.Colour.GetValue()).ToFColor(false);
		while (Surface.Colors.Num() < Surface.Positions.Num())
		{
			Surface.Colors.Add(Colour);
		}
	}
}

void FDreamCityBuildingTarget::AddAdverts(const TConstArrayView<FDreamCityAdvert> Adverts)
{
	FDreamCitySurfaceLayout Pictured;
	Pictured.ExtraUVs = 2;
	for (const FDreamCityAdvert& Advert : Adverts)
	{
		FDreamCitySurfaceMesh& Surface = SurfaceFor(Advert.Material, Pictured);
		Surface.ExtraUVChannels = 2;
		Surface.AddTriangles(Advert.Corners, Advert.UVs);
		while (Surface.ExtraUVs.Num() < Surface.Positions.Num() * 2)
		{
			Surface.ExtraUVs.Add(Advert.Cells);
			Surface.ExtraUVs.Add(Advert.Span);
		}
	}
	TArray<FDreamCityLetters, TInlineAllocator<8>> Words;
	for (const FDreamCityAdvert& Advert : Adverts)
	{
		if (!Advert.Words.Corners.IsEmpty())
		{
			Words.Add(Advert.Words);
		}
	}
	AddLetters(Words);
}

void FDreamCityBuildingTarget::AddMeshTriangles(const FString& Material, const FDreamCitySurfaceLayout& Layout, const TConstArrayView<FDreamCityMeshCorner> Corners)
{
	SurfaceFor(Material, Layout).AddMeshTriangles(Layout, Corners);
}

FDreamCitySurfaceMesh& FDreamCityBuildingTarget::SurfaceFor(const FString& Material, const FDreamCitySurfaceLayout& Layout)
{
	// A surface keeps one layout: what a mesh authored is not made up for a polygon, a polygon's colour is its own, and a
	// mesh without colours is not given them. The key adds the layout to the material by a character no path has.
	const FString Key = Layout.IsPlain() ? Material : Material + TEXT('|') + Layout.Key();
	int32* Found = SurfaceOf.Find(Key);
	if (!Found)
	{
		FDreamCitySurfaceMesh& Surface = Surfaces->AddDefaulted_GetRef();
		Surface.Kind = Kind;
		Surface.Material = Material;
		Found = &SurfaceOf.Add(Key, Surfaces->Num() - 1);
	}
	return (*Surfaces)[*Found];
}

FDreamCityInstanceGroup& FDreamCityBuildingTarget::GroupFor(const FString& Mesh, const TConstArrayView<FString> Materials, const bool bDecal, const EDreamCityShown Shown)
{
	// A group is a mesh made of given materials, drawn as a decal or not, by day, by night or always: the key holds them all,
	// a character no path has between them.
	FString Key = Mesh;
	for (const FString& Material : Materials)
	{
		Key += TEXT('|');
		Key += Material;
	}
	if (bDecal)
	{
		Key += TEXT("|decal");
	}
	if (Shown != EDreamCityShown::Always)
	{
		Key += Shown == EDreamCityShown::Day ? TEXT("|day") : TEXT("|night");
	}
	int32* Found = GroupOf.Find(Key);
	if (!Found)
	{
		FDreamCityInstanceGroup& Added = Instances->AddDefaulted_GetRef();
		Added.Mesh = Mesh;
		Added.Materials = TArray<FString>(Materials.GetData(), Materials.Num());
		Added.bDecal = bDecal;
		Added.Shown = Shown;
		if (const int32* Expected = ExpectedPieces.Find(Key))
		{
			Added.Transforms.Reserve(*Expected);
			Added.Instances.Reserve(*Expected);
			Added.Lots.Reserve(*Expected);
		}
		Found = &GroupOf.Add(Key, Instances->Num() - 1);
	}
	return (*Instances)[*Found];
}

void FDreamCityBuildingTarget::AddPiece(const FDreamCityPlacedPiece& Piece, const FDreamCityId& Lot)
{
	FDreamCityInstanceGroup& Group = GroupFor(Piece.Mesh, Piece.Materials, Piece.bDecal, Piece.Shown);
	Group.Transforms.Add(Piece.Transform);
	Group.Instances.Add(Piece.Instance);
	Group.Lots.Add(Lot);
	// Tints run beside the transforms once a piece of the group has one, the pieces without white; and grime once one has
	// some, the pieces without none.
	if (Piece.bTinted || !Group.Tints.IsEmpty())
	{
		while (Group.Tints.Num() < Group.Transforms.Num() - 1)
		{
			Group.Tints.Add(FVector3f::OneVector);
		}
		Group.Tints.Add(Piece.bTinted ? FVector3f(Piece.Tint.R, Piece.Tint.G, Piece.Tint.B) : FVector3f::OneVector);
	}
	// A window keeps how high it stands, grimy or not: its material tells its floor by it.
	const bool bLit = Piece.Light.X > 0.0f;
	if (Piece.Grime > 0.0f || bLit || !Group.Grimes.IsEmpty())
	{
		while (Group.Grimes.Num() < Group.Transforms.Num() - 1)
		{
			Group.Grimes.Add(FVector2f::ZeroVector);
		}
		Group.Grimes.Add(Piece.Grime > 0.0f || bLit ? FVector2f(Piece.Grime, Piece.Rise) : FVector2f::ZeroVector);
	}
	// And windows' light once one is a window, the others none.
	if (bLit || !Group.Lights.IsEmpty())
	{
		while (Group.Lights.Num() < Group.Transforms.Num() - 1)
		{
			Group.Lights.Add(FVector3f::ZeroVector);
		}
		Group.Lights.Add(Piece.Light);
	}
}

TMap<FString, int32> FDreamCityBuildingTarget::PiecesPerGroup() const
{
	TMap<FString, int32> Sizes;
	for (const TPair<FString, int32>& Group : GroupOf)
	{
		Sizes.Add(Group.Key, (*Instances)[Group.Value].Transforms.Num());
	}
	return Sizes;
}

void FDreamCityBuildingTarget::Append(const TConstArrayView<FDreamCitySurfaceMesh> OtherSurfaces, const TConstArrayView<FDreamCityInstanceGroup> OtherGroups)
{
	for (const FDreamCitySurfaceMesh& Part : OtherSurfaces)
	{
		SurfaceFor(Part.Material, Part.Layout()).Append(Part);
	}
	for (const FDreamCityInstanceGroup& Part : OtherGroups)
	{
		FDreamCityInstanceGroup& Group = GroupFor(Part.Mesh, Part.Materials, Part.bDecal, Part.Shown);
		const int32 Before = Group.Transforms.Num();
		Group.Transforms.Append(Part.Transforms);
		Group.Instances.Append(Part.Instances);
		Group.Lots.Append(Part.Lots);
		// Tints run beside the transforms once a piece of the group has one, the pieces without white.
		if (!Part.Tints.IsEmpty() || !Group.Tints.IsEmpty())
		{
			while (Group.Tints.Num() < Before)
			{
				Group.Tints.Add(FVector3f::OneVector);
			}
			if (Part.Tints.IsEmpty())
			{
				for (int32 Index = 0; Index < Part.Transforms.Num(); ++Index)
				{
					Group.Tints.Add(FVector3f::OneVector);
				}
			}
			else
			{
				Group.Tints.Append(Part.Tints);
			}
		}
		if (!Part.Grimes.IsEmpty() || !Group.Grimes.IsEmpty())
		{
			Group.Grimes.SetNumZeroed(Before);
			if (Part.Grimes.IsEmpty())
			{
				Group.Grimes.AddZeroed(Part.Transforms.Num());
			}
			else
			{
				Group.Grimes.Append(Part.Grimes);
			}
		}
		if (!Part.Lights.IsEmpty() || !Group.Lights.IsEmpty())
		{
			Group.Lights.SetNumZeroed(Before);
			if (Part.Lights.IsEmpty())
			{
				Group.Lights.AddZeroed(Part.Transforms.Num());
			}
			else
			{
				Group.Lights.Append(Part.Lights);
			}
		}
	}
}

namespace DreamCity
{
	using namespace DreamCityBuildingsPrivate;

	FString FirstMaterialOf(const FString& Mesh)
	{
		const UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UMaterialInterface* First = Loaded ? Loaded->GetMaterial(0) : nullptr;
		if (!First)
		{
			return FString();
		}
		const FString Package = First->GetPackage()->GetName();
		return First->GetName() == FPackageName::GetShortName(Package) ? Package : First->GetPathName();
	}

	bool PlacePiece(const FDreamCityGrammarInstance& Instance, const FDreamCityKit* Kit, const FDreamCityInstanceOverride* Override, TFunctionRef<bool(const FString&)> MeshExists,
		FString& OutMesh, FTransform& OutTransform, const FDreamCityGrammarDeform* Deform, FTransform* OutStraight)
	{
		if (Override && Override->bHidden)
		{
			return false;
		}
		const int32 SlotIndex = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
		const FDreamCityKitSlot* Slot = SlotIndex != INDEX_NONE ? &Kit->Slots[SlotIndex] : nullptr;
		// A mesh given by hand, else the kit's mesh for a slot as the kit says now, else a path the rule named.
		FString Mesh = Override && !Override->Mesh.IsEmpty() ? Override->Mesh : Slot ? Slot->Mesh : Instance.Asset;
		if (!Mesh.IsEmpty() && !MeshExists(Mesh))
		{
			Mesh.Reset();
		}
		FTransform Transform;
		if (Mesh.IsEmpty())
		{
			if (!Slot)
			{
				return false;
			}
			const FVector Size = Slot->Size.ComponentMax(FVector(1.0));
			Transform = FTransform(FQuat::Identity, Size * 0.5 - Slot->Pivot, Size / 100.0) * Instance.Transform;
		}
		else
		{
			const FQuat Turn = Slot ? Slot->MeshRotation : FQuat::Identity;
			Transform = MeshTransform(Turn, Instance.Transform);
			if (OutStraight && Deform)
			{
				*OutStraight = MeshTransform(Turn, Deform->Straight);
				if (Override)
				{
					*OutStraight = Override->Offset * *OutStraight;
				}
			}
		}
		if (Override)
		{
			Transform = Override->Offset * Transform;
		}
		OutMesh = MoveTemp(Mesh);
		OutTransform = Transform;
		return true;
	}

	TArray<FDreamCityPlacedPiece> PlacePieces(const TConstArrayView<FDreamCityGrammarInstance> Instances, const FDreamCityKit* Kit,
		TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf, TFunctionRef<bool(const FString&)> MeshExists,
		const TConstArrayView<FDreamCityGrammarDeform> Deforms)
	{
		TArray<FDreamCityPlacedPiece> Pieces;
		Pieces.Reserve(Instances.Num());
		for (const FDreamCityGrammarInstance& Instance : Instances)
		{
			FDreamCityPlacedPiece Piece;
			const FDreamCityInstanceOverride* Override = OverrideOf(Instance.Instance);
			const FDreamCityGrammarDeform* Deform = Deforms.IsValidIndex(Instance.Deform) ? &Deforms[Instance.Deform] : nullptr;
			FTransform Straight;
			if (PlacePiece(Instance, Kit, Override, MeshExists, Piece.Mesh, Piece.Transform, Deform, &Straight))
			{
				Piece.Instance = Instance.Instance;
				Piece.bTinted = Instance.bTinted;
				Piece.Tint = Instance.Tint;
				Piece.Grime = Instance.Grime;
				Piece.Light = Instance.Light;
				// A piece moved by hand stands as much higher over its ground as it was moved up.
				Piece.Rise = Instance.Rise + (Override ? static_cast<float>(Piece.Transform.GetLocation().Z - Instance.Transform.GetLocation().Z) : 0.0f);
				Piece.Clip = Instance.Clip;
				const int32 SlotOf = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
				Piece.bDecal = SlotOf != INDEX_NONE && Kit->Slots[SlotOf].bDecal;
				Piece.Shown = Instance.Shown;
				if (Deform && !Piece.Mesh.IsEmpty())
				{
					const TSharedRef<FDreamCityPlacedBend> Bend = MakeShared<FDreamCityPlacedBend>();
					Bend->Straight = Straight;
					Bend->Curve = Deform->Curve;
					Piece.Bend = Bend;
				}
				// A mesh given by hand is drawn as it is; so is a box standing in for a mesh not there. A slot that names no mesh
				// is a box by design, in the materials its slot and its rule give it.
				const int32 SlotIndex = Kit && Instance.Asset.IsEmpty() && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
				const bool bBoxByDesign = Piece.Mesh.IsEmpty() && SlotIndex != INDEX_NONE && Kit->Slots[SlotIndex].Mesh.IsEmpty();
				if ((!Piece.Mesh.IsEmpty() || bBoxByDesign) && !(Override && !Override->Mesh.IsEmpty()))
				{
					for (const FName& Material : Instance.Materials)
					{
						Piece.Materials.Add(Material.IsNone() ? FString() : Material.ToString());
					}
				}
				Pieces.Add(MoveTemp(Piece));
			}
		}
		return Pieces;
	}

	FString SignWord(const FDreamCityLot& Lot, const int32 Word, const TConstArrayView<FString> Words)
	{
		if (Words.IsEmpty())
		{
			return FString();
		}
		const uint64 Seed = DreamCity::SeedFor(Lot.Seed, FString::Printf(TEXT("sign/%d"), Word));
		return Words[static_cast<int32>(Seed % static_cast<uint64>(Words.Num()))];
	}

	TArray<FDreamCityLetters> LetterSigns(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing)
	{
		TArray<FDreamCityLetters> Out;
		const FDreamCityBrand* Brand = Brands::BrandOf(Lot, Brands);
		const FString Default = Lettering::DefaultFont();
		const FString Font = Brand ? Brands::FontFile(Brand->Font) : Default;
		for (const FDreamCityGrammarPoint& Point : Points)
		{
			if (!Point.Tags.Contains(Grammar::SignTag) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
			{
				continue;
			}
			const FString Word = Brand ? Brand->Word : SignWord(Lot, Point.Word, Words);
			if (Word.TrimStartAndEnd().IsEmpty())
			{
				continue;
			}
			FDreamCityLetters Sign;
			Sign.Material = !Point.Material.IsNone() ? Point.Material.ToString() : FString(Brand ? BrandLettersMaterial : SignLettersMaterial);
			const FVector Location = Point.Transform.GetLocation();
			const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
			FString Missing;
			bool bStood = Lettering::StandSign(Word, Location, Forward, Point.Size.X, Point.Size.Y, Font, Sign.Corners, Sign.UVs, &Missing);
			// A brand's word its face cannot write all of -- Chinese, Japanese -- in the face that writes every script.
			if (Brand && !Missing.IsEmpty() && Font != Default)
			{
				Sign.Corners.Reset();
				Sign.UVs.Reset();
				Missing.Reset();
				bStood = Lettering::StandSign(Word, Location, Forward, Point.Size.X, Point.Size.Y, Default, Sign.Corners, Sign.UVs, &Missing);
			}
			if (OutMissing)
			{
				OutMissing->Append(Missing);
			}
			if (Brand)
			{
				Sign.Colour = Brand->Colour;
			}
			if (bStood && !Sign.Corners.IsEmpty())
			{
				Out.Add(MoveTemp(Sign));
			}
		}
		return Out;
	}

	FDreamCityBuilding GrowBuilding(const FDreamCityLot& Lot, const FDreamCityExpansion& Expansion)
	{
		static const FDreamCityKit NoKit;
		FDreamCityBuilding Building;
		Building.Lot = Lot.Id;
		const FDreamCityGrammarIR* Grammar = Expansion.FindGrammar(Lot.Grammar);
		if (!Grammar)
		{
			return Building;
		}
		const FDreamCityKit* Kit = Expansion.FindKit(Grammar->Kit);
		FDreamCityGrammarOutput Expanded = Grammar::Expand(Lot, *Grammar, Kit ? *Kit : NoKit);
		Building.Pieces = PlacePieces(Expanded.Instances, Kit, [&Expansion](const FDreamCityId& Instance) { return Expansion.FindPiece(Instance); },
			[&Expansion](const FString& Mesh) { return Expansion.MeshExists(Mesh); });
		// What the bake dropped as no one can see it, left out as it was.
		if (!Expansion.Culled.IsEmpty())
		{
			Building.Pieces.RemoveAll([&Expansion](const FDreamCityPlacedPiece& Piece) { return Expansion.IsCulled(Piece.Instance); });
		}
		Building.Polygons = MoveTemp(Expanded.Polygons);
		Building.Letters = LetterSigns(Lot, Expanded.Points, Expansion.WordsFor(Lot), Expansion.Brands);
		Building.Adverts = Adverts::AdvertSigns(Lot, Expanded.Points, Expansion.Adverts, Expansion.Brands);
		Building.Diagnostics = MoveTemp(Expanded.Diagnostics);
		return Building;
	}
}
