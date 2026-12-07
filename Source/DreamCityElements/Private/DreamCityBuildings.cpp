// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBuildings.h"

#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityConnections.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLayout.h"
#include "DreamCityLife.h"
#include "DreamCityLettering.h"
#include "DreamCityRandom.h"
#include "DreamCityStreetProfiles.h"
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

void FDreamCityBuildingTarget::AddLetters(const TConstArrayView<FDreamCityLetters> Letters)
{
	// Each sign's words a mesh of their own glyphs, or a quad of their atlas's cell, their corners shared.
	for (const FDreamCityLetters& Sign : Letters)
	{
		if (!Sign.Colour.IsSet() && !Sign.Cell.IsSet())
		{
			SurfaceFor(Sign.Material, FDreamCitySurfaceLayout(), /*bLetters=*/true).AddWeldedTriangles(Sign.Corners, Sign.UVs);
			continue;
		}
		// A brand's letters in its colour, its corners' colour linear as a material reads it; a quad's corners each with its
		// cell.
		FDreamCitySurfaceLayout Layout;
		Layout.bColors = Sign.Colour.IsSet();
		Layout.ExtraUVs = Sign.Cell.IsSet() ? 2 : 0;
		FDreamCitySurfaceMesh& Surface = SurfaceFor(Sign.Material, Layout, /*bLetters=*/true);
		Surface.AddWeldedTriangles(Sign.Corners, Sign.UVs);
		if (Sign.Colour.IsSet())
		{
			const FColor Colour = FLinearColor::FromSRGBColor(Sign.Colour.GetValue()).ToFColor(false);
			while (Surface.Colors.Num() < Surface.Positions.Num())
			{
				Surface.Colors.Add(Colour);
			}
		}
		if (Sign.Cell.IsSet())
		{
			const FVector4f& Cell = Sign.Cell.GetValue();
			Surface.ExtraUVChannels = 2;
			while (Surface.ExtraUVs.Num() < Surface.Positions.Num() * 2)
			{
				Surface.ExtraUVs.Emplace(Cell.X, Cell.Y);
				Surface.ExtraUVs.Emplace(Cell.Z, Cell.W);
			}
		}
	}
}

void FDreamCityBuildingTarget::AddAdverts(const TConstArrayView<FDreamCityAdvert> Adverts)
{
	FDreamCitySurfaceLayout Pictured;
	Pictured.ExtraUVs = 2;
	// Where its city lays its words in an atlas, each corner also where it falls in its word's cell, the cell, and the ink.
	FDreamCitySurfaceLayout Worded;
	Worded.ExtraUVs = 5;
	Worded.bColors = true;
	for (const FDreamCityAdvert& Advert : Adverts)
	{
		FDreamCitySurfaceMesh& Surface = SurfaceFor(Advert.Material, Advert.bWordsLaid ? Worded : Pictured);
		const int32 First = Surface.Positions.Num();
		Surface.ExtraUVChannels = Advert.bWordsLaid ? 5 : 2;
		Surface.AddTriangles(Advert.Corners, Advert.UVs);
		const FColor Ink = FLinearColor::FromSRGBColor(Advert.Ink).ToFColor(false);
		for (int32 Vertex = First; Vertex < Surface.Positions.Num(); ++Vertex)
		{
			Surface.ExtraUVs.Add(Advert.Cells);
			Surface.ExtraUVs.Add(Advert.Span);
			if (Advert.bWordsLaid)
			{
				const int32 Corner = Vertex - First;
				Surface.ExtraUVs.Add(Advert.WordUVs.IsValidIndex(Corner) ? Advert.WordUVs[Corner] : FVector2f(-1.0f, -1.0f));
				Surface.ExtraUVs.Emplace(Advert.WordCell.X, Advert.WordCell.Y);
				Surface.ExtraUVs.Emplace(Advert.WordCell.Z, Advert.WordCell.W);
				Surface.Colors.Add(Ink);
			}
		}
	}
	TArray<FDreamCityLetters, TInlineAllocator<8>> Words;
	for (const FDreamCityAdvert& Advert : Adverts)
	{
		if (!Advert.Words.Corners.IsEmpty())
		{
			Words.Add(Advert.Words);
		}
		// And its texts, printed over it.
		Words.Append(Advert.Texts);
	}
	AddLetters(Words);
}

void FDreamCityBuildingTarget::AddMeshTriangles(const FString& Material, const FDreamCitySurfaceLayout& Layout, const TConstArrayView<FDreamCityMeshCorner> Corners)
{
	SurfaceFor(Material, Layout).AddMeshTriangles(Layout, Corners);
}

FDreamCitySurfaceMesh& FDreamCityBuildingTarget::SurfaceFor(const FString& Material, const FDreamCitySurfaceLayout& Layout, const bool bLetters)
{
	// A surface keeps one layout: what a mesh authored is not made up for a polygon, a polygon's colour is its own, and a
	// mesh without colours is not given them; and words are a surface of their own. The key adds the layout, and the words,
	// to the material by a character no path has.
	const FString Key = (Layout.IsPlain() ? Material : Material + TEXT('|') + Layout.Key()) + (bLetters ? TEXT("|letters") : TEXT(""));
	int32* Found = SurfaceOf.Find(Key);
	if (!Found)
	{
		FDreamCitySurfaceMesh& Surface = Surfaces->AddDefaulted_GetRef();
		Surface.Kind = Kind;
		Surface.Material = Material;
		Surface.bLetters = bLetters;
		Found = &SurfaceOf.Add(Key, Surfaces->Num() - 1);
	}
	return (*Surfaces)[*Found];
}

FDreamCityInstanceGroup& FDreamCityBuildingTarget::GroupFor(const FString& Mesh, const TConstArrayView<FString> Materials, const bool bDecal, const EDreamCityShown Shown,
	const EDreamCityCollision Collision, const float CullDistance, const uint8 Rounds)
{
	// A group is a mesh made of given materials, drawn as a decal or not, by day, by night or always, colliding as its slots
	// say where they say, drawn near alone or at any distance: the key holds them all, a character no path has between them. A
	// slot that says nothing of how it collides adds nothing, so a city whose kits say nothing gathers its pieces as it always
	// did; and so does a piece drawn at any distance.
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
		Key += DreamCity::ShownKey(Shown);
	}
	Key += DreamCity::Rounds::Key(Rounds);
	if (Collision != EDreamCityCollision::Unsaid)
	{
		Key += Collision == EDreamCityCollision::Own ? TEXT("|own") : Collision == EDreamCityCollision::Merged ? TEXT("|merged")
			: Collision == EDreamCityCollision::Apart ? TEXT("|apart") : TEXT("|nocollision");
	}
	if (CullDistance > 0.0f)
	{
		Key += FString::Printf(TEXT("|near%d"), FMath::RoundToInt32(CullDistance));
	}
	int32* Found = GroupOf.Find(Key);
	if (!Found)
	{
		FDreamCityInstanceGroup& Added = Instances->AddDefaulted_GetRef();
		Added.Mesh = Mesh;
		Added.Materials = TArray<FString>(Materials.GetData(), Materials.Num());
		Added.bDecal = bDecal;
		Added.Shown = Shown;
		Added.Rounds = DreamCity::Rounds::Normal(Rounds);
		Added.Collision = Collision;
		Added.CullDistance = CullDistance;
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
	FDreamCityInstanceGroup& Group = GroupFor(Piece.Mesh, Piece.Materials, Piece.bDecal, Piece.Shown, Piece.Collision, Piece.CullDistance, Piece.Rounds);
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
	// A window keeps how high it stands, grimy or not: its material tells its floor by it. A shop's sign's letters keep its
	// hours as a window's light.
	const bool bLit = Piece.Light.X > 0.0f || Piece.Light.Z > 0.0f;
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
		SurfaceFor(Part.Material, Part.Layout(), Part.bLetters).Append(Part);
	}
	for (const FDreamCityInstanceGroup& Part : OtherGroups)
	{
		FDreamCityInstanceGroup& Group = GroupFor(Part.Mesh, Part.Materials, Part.bDecal, Part.Shown, Part.Collision, Part.CullDistance, Part.Rounds);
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
		using namespace DreamCityBuildingsPrivate;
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
				Piece.Rounds = Instance.Rounds;
				Piece.Collision = SlotOf != INDEX_NONE ? Kit->Slots[SlotOf].Collision : EDreamCityCollision::Unsaid;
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

	/** What a sign of a lot's building writes, in what face, along a line or upright; false where it writes nothing. */
	static bool SignWordAt(const FDreamCityLot& Lot, const FDreamCityGrammarPoint& Point, const TConstArrayView<FString> Words, const FDreamCityBrand* Brand, const FString& Font,
		DreamCity::Words::FWord& Out)
	{
		if (!Point.Tags.Contains(Grammar::SignTag) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
		{
			return false;
		}
		Out.Text = Brand ? Brand->Word : SignWord(Lot, Point.Word, Words);
		if (Out.Text.TrimStartAndEnd().IsEmpty())
		{
			return false;
		}
		// A brand's word its face can write none of -- Chinese, Japanese -- in the face that writes every script.
		Out.Font = Brand ? Lettering::FaceFor(Out.Text, Font) : Font;
		Out.bUpright = Lettering::SignUpright(Out.Text, Point.Size.X, Point.Size.Y);
		return true;
	}

	/** What a door's number plate of a lot's building writes -- the plate of the lot's door nearest it, within NumberReach -- in
	 *  the default face, along a line or upright; false where it writes nothing, and at a sign's point. */
	static bool PlateWordAt(const FDreamCityGrammarPoint& Point, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FDreamCityDoorPlate> Plates,
		DreamCity::Words::FWord& Out)
	{
		if (Plates.IsEmpty() || !Point.Tags.Contains(Grammar::NumberTag) || Point.Tags.Contains(Grammar::SignTag) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
		{
			return false;
		}
		const FDreamCityDoorPlate* Plate = nullptr;
		double Nearest = Grammar::NumberReach;
		for (const FDreamCityGrammarPoint& Door : Points)
		{
			if (!Door.Tags.Contains(DreamCity::PointTags::Door))
			{
				continue;
			}
			const double Distance = FVector::Distance(Door.Transform.GetLocation(), Point.Transform.GetLocation());
			const FDreamCityDoorPlate* Found = Distance <= Nearest ? Addresses::FindPlate(Plates, Door.Instance) : nullptr;
			if (Found && (!Plate || Distance < Nearest))
			{
				Plate = Found;
				Nearest = Distance;
			}
		}
		if (!Plate || Plate->Text.TrimStartAndEnd().IsEmpty())
		{
			return false;
		}
		Out.Text = Plate->Text;
		Out.Font = Lettering::DefaultFont();
		Out.bUpright = Lettering::SignUpright(Out.Text, Point.Size.X, Point.Size.Y);
		return true;
	}

	/** A plate along a line written from its city's atlas of plates, into Out: a quad of each of its characters' cells but a
	 *  space's, side by side as the pen moves along it (DreamCity::Words::PlateQuads), in the city's own child of Material,
	 *  every corner the plate's one light -- false, writing nothing, where Material has no child, a character no glyph, or the
	 *  plate's face does not stand. */
	static bool PlateGlyphsAt(const FDreamCityGrammarPoint& Point, const FString& Text, const FString& Material, const FDreamCityPlates& Plates, const FDreamCitySignStyle& Style,
		TArray<FDreamCityLetters>& Out)
	{
		const FString& Drawn = Words::MaterialFor(Plates.Materials, Material);
		TArray<Words::FPlateQuad> Quads;
		if (Drawn == Material || !Words::PlateQuads(Text, Plates.Glyphs, Point.Size, Quads))
		{
			return false;
		}
		const FVector Location = Point.Transform.GetLocation();
		const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
		// A plate one light, as a sign's quad is: H(its identity) on every corner (NightShare).
		FColor Colour = Style.Ink.Get(FColor::White);
		Colour.A = static_cast<uint8>((Point.Instance.Value >> 24) & 0xFF);
		const int32 First = Out.Num();
		for (const Words::FPlateQuad& Quad : Quads)
		{
			const FVector2D Corners[] = { Quad.Low, { Quad.High.X, Quad.Low.Y }, Quad.High, Quad.Low, Quad.High, { Quad.Low.X, Quad.High.Y } };
			FDreamCityLetters Glyph;
			TArray<FVector2D> Flats;
			if (!Lettering::Stand(Corners, Location, Forward, Lettering::SignWordsLift, Glyph.Corners, Flats, Point.bLeans))
			{
				Out.SetNum(First);
				return false;
			}
			for (const FVector2D& Flat : Flats)
			{
				Glyph.UVs.Add(100.0 * FVector2D(Words::PlateLocalAt(Quad, Flat)));
			}
			Glyph.Material = Drawn;
			Glyph.Cell = FVector4f(Quad.Glyph->Origin.X, Quad.Glyph->Origin.Y, Quad.Glyph->Size.X, Quad.Glyph->Size.Y);
			Glyph.Colour = Colour;
			Out.Add(MoveTemp(Glyph));
		}
		return true;
	}

	static TSet<FDreamCityId> RaisedPointsOf(const FDreamCityLot& Lot, TConstArrayView<FDreamCityGrammarPoint> Points, TConstArrayView<FString> Words,
		TConstArrayView<FDreamCityBrand> Brands, TConstArrayView<FDreamCityWordCell> Cells, TConstArrayView<FDreamCityShapedLine> Shaped, const FDreamCitySignStyle& Style);

	TArray<FDreamCityLetters> LetterSigns(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped,
		const FDreamCitySignStyle& Style, const FDreamCityPlates& Plates)
	{
		TArray<FDreamCityLetters> Out;
		// The signs whose letters stand up near: their quads drawn only farther off.
		const TSet<FDreamCityId> Near = RaisedPointsOf(Lot, Points, Words, Brands, Cells, Shaped, Style);
		const FDreamCityBrand* LotBrand = Brands::BrandOf(Lot, Brands);
		const FString LotFont = LotBrand ? Brands::FaceOf(*LotBrand) : Style.Font.IsEmpty() ? Lettering::DefaultFont() : Style.Font;
		for (const FDreamCityGrammarPoint& Point : Points)
		{
			// A plate is written as a sign of no brand is, in the default face.
			DreamCity::Words::FWord Word;
			const bool bSign = SignWordAt(Lot, Point, Words, LotBrand, LotFont, Word);
			if (!bSign && !PlateWordAt(Point, Points, Plates.Plates, Word))
			{
				continue;
			}
			const FDreamCityBrand* Brand = bSign ? LotBrand : nullptr;
			FDreamCityLetters Sign;
			Sign.Material = !Point.Material.IsNone() ? Point.Material.ToString() : FString(Brand ? BrandLettersMaterial : SignLettersMaterial);
			// Along a line from its city's atlas of plates where that has all its characters; else as triangles.
			if (!bSign && !Word.bUpright && PlateGlyphsAt(Point, Word.Text, Sign.Material, Plates, Style, Out))
			{
				continue;
			}
			const FVector Location = Point.Transform.GetLocation();
			const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
			FString Missing;
			bool bStood = false;
			const FDreamCityWordCell* Cell = Cells.IsEmpty() || !bSign ? nullptr : DreamCity::Words::Find(Cells, Word);
			const FDreamCityShapedLine* Line = DreamCity::Words::FindShaped(Shaped, Word.Text, Word.Font);
			// A file face's word from its cell alone, its font never read; any other as ShapeSign writes it, measured against
			// its cell.
			const bool bFileFace = Lettering::IsFileFace(Word.Font);
			TArray<FVector2D> Glyphs;
			if (Cell && (bFileFace || (Lettering::ShapeSign(Word.Text, Word.Font, Point.Size.X, Point.Size.Y, Glyphs, &Missing, Line) && !Glyphs.IsEmpty())))
			{
				// The word's cell as big as the word is written on the face, cut to the face, its corners where they fall in it.
				const double Scale = bFileFace ? DreamCity::Words::ScaleOnFace(*Cell, Point.Size) : DreamCity::Words::ScaleOf(*Cell, Glyphs);
				const FVector2D Half = 0.5 * Point.Size;
				const FVector2D Box = 0.5 * Scale * DreamCity::Words::CellBox(*Cell);
				const FVector2D Low(FMath::Max(-Half.X, -Box.X), FMath::Max(-Half.Y, -Box.Y));
				const FVector2D High(FMath::Min(Half.X, Box.X), FMath::Min(Half.Y, Box.Y));
				const FVector2D Quad[] = { Low, { High.X, Low.Y }, High, Low, High, { Low.X, High.Y } };
				TArray<FVector2D> Flats;
				if (Scale > 0.0 && Lettering::Stand(Quad, Location, Forward, Lettering::SignWordsLift, Sign.Corners, Flats, Point.bLeans))
				{
					for (const FVector2D& Flat : Flats)
					{
						Sign.UVs.Add(100.0 * FVector2D(DreamCity::Words::LocalAt(*Cell, Scale, FVector2D::ZeroVector, Flat)));
					}
					Sign.Cell = FVector4f(Cell->Origin.X, Cell->Origin.Y, Cell->Size.X, Cell->Size.Y);
					Sign.Bolden = DreamCity::Words::BoldenOf(*Cell);
					Sign.bNear = Near.Contains(Point.Instance);
					bStood = true;
				}
			}
			// A file face's word the atlas has not -- the bake said so (DCT2106), or a city grown without its atlas -- is not
			// written: its font is not read to write it as triangles.
			else if (!bFileFace)
			{
				Missing.Reset();
				bStood = Lettering::StandSign(Word.Text, Location, Forward, Point.Size.X, Point.Size.Y, Word.Font, Sign.Corners, Sign.UVs, &Missing, Line, Point.bLeans);
			}
			if (OutMissing)
			{
				OutMissing->Append(Missing);
			}
			if (Brand)
			{
				Sign.Colour = Brand->Colour;
			}
			else if (Style.Ink.IsSet())
			{
				Sign.Colour = Style.Ink.GetValue();
			}
			// A quad's four corners one random of the sign's own, H(its identity) as a polygon's, where a material reads which of
			// its kind are lit (NightShare): a word one light, as its glyphs were.
			if (Sign.Cell.IsSet())
			{
				FColor Colour = Sign.Colour.Get(FColor::White);
				Colour.A = static_cast<uint8>((Point.Instance.Value >> 24) & 0xFF);
				Sign.Colour = Colour;
			}
			if (bStood && !Sign.Corners.IsEmpty())
			{
				Out.Add(MoveTemp(Sign));
			}
		}
		return Out;
	}

	void SignWordsOf(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutMaterials,
		const FDreamCitySignStyle& Style)
	{
		const FDreamCityBrand* Brand = Brands::BrandOf(Lot, Brands);
		const FString Font = Brand ? Brands::FaceOf(*Brand) : Style.Font.IsEmpty() ? Lettering::DefaultFont() : Style.Font;
		for (const FDreamCityGrammarPoint& Point : Points)
		{
			DreamCity::Words::FWord Word;
			if (!SignWordAt(Lot, Point, Words, Brand, Font, Word))
			{
				continue;
			}
			// What LetterSigns draws it in.
			if (OutMaterials)
			{
				OutMaterials->AddUnique({ Word, !Point.Material.IsNone() ? Point.Material.ToString() : FString(Brand ? BrandLettersMaterial : SignLettersMaterial) });
			}
			Out.AddUnique(MoveTemp(Word));
		}
	}

	void PlateTextsOf(const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FDreamCityDoorPlate> Plates, TArray<TPair<FString, FString>>& Out)
	{
		for (const FDreamCityGrammarPoint& Point : Points)
		{
			DreamCity::Words::FWord Word;
			if (PlateWordAt(Point, Points, Plates, Word) && !Word.bUpright)
			{
				Out.AddUnique({ Word.Text, !Point.Material.IsNone() ? Point.Material.ToString() : FString(SignLettersMaterial) });
			}
		}
	}

	Raised::FLook RaisedLookOf(const FDreamCityWordCell& Cell, const double Advance, const FVector2D& Face, const float Depth, const float Bevel, const int32 Steps)
	{
		const double Em = Lettering::SignEm(Cell.bUpright, Lettering::CharactersOf(Cell.Text.TrimStartAndEnd()), Advance, Face.X, Face.Y);
		const double Width = Bevel < 0.0f ? Depth * 0.25 : Bevel;
		Raised::FLook Look;
		Look.BevelEm = Em > 0.0 ? static_cast<float>(FMath::Max(FMath::RoundToDouble(Width / Em * 200.0), 1.0) / 200.0) : 0.0f;
		Look.BevelDepth = Depth > 0.0f ? static_cast<float>(FMath::Clamp(FMath::RoundToDouble(Width / Depth * 20.0), 1.0, 20.0) / 20.0) : 0.0f;
		Look.Steps = Steps;
		return Look;
	}

	/** Each raised sign of a lot's building, where it raises them: the point, its word, its word's cell, how far along its line
	 *  the word runs, ems, its look, and its brand where its shops are one's. */
	static void ForEachRaised(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped,
		const FDreamCitySignStyle& Style,
		TFunctionRef<void(const FDreamCityGrammarPoint&, const DreamCity::Words::FWord&, const FDreamCityWordCell&, double, const Raised::FLook&, const FDreamCityBrand*)> Each)
	{
		if (!Style.bRaises || Cells.IsEmpty())
		{
			return;
		}
		const FDreamCityBrand* Brand = Brands::BrandOf(Lot, Brands);
		const FString Font = Brand ? Brands::FaceOf(*Brand) : Style.Font.IsEmpty() ? Lettering::DefaultFont() : Style.Font;
		for (const FDreamCityGrammarPoint& Point : Points)
		{
			DreamCity::Words::FWord Word;
			if (Point.Raised <= 0.0f || !SignWordAt(Lot, Point, Words, Brand, Font, Word))
			{
				continue;
			}
			const FDreamCityWordCell* Cell = DreamCity::Words::Find(Cells, Word);
			if (!Cell)
			{
				continue;
			}
			// As far along its line as the quad writes it: a file face's as its cell keeps it, any other's as the engine shaped it.
			const double Advance = Cell->Advance > 0.0f ? Cell->Advance : Lettering::AdvanceOf(Word.Text, Word.Font, Word.bUpright ? nullptr : DreamCity::Words::FindShaped(Shaped, Word.Text, Word.Font));
			Each(Point, Word, *Cell, Advance, RaisedLookOf(*Cell, Advance, Point.Size, Point.Raised, Point.Bevel, Point.BevelSteps), Brand);
		}
	}

	/** The points of a lot's signs RaiseSigns stands letters up on: those whose raised word has a mesh. */
	static TSet<FDreamCityId> RaisedPointsOf(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped,
		const FDreamCitySignStyle& Style)
	{
		TSet<FDreamCityId> Out;
		if (Style.RaisedWords.IsEmpty())
		{
			return Out;
		}
		ForEachRaised(Lot, Points, Words, Brands, Cells, Shaped, Style,
			[&Out, &Style](const FDreamCityGrammarPoint& Point, const DreamCity::Words::FWord& Word, const FDreamCityWordCell&, double, const Raised::FLook& Look,
				const FDreamCityBrand*)
		{
			const FDreamCityRaisedWord* Made = Raised::Find(Style.RaisedWords, Word.Text, Word.Font, Word.bUpright, Look);
			if (Made && !Made->Mesh.IsEmpty())
			{
				Out.Add(Point.Instance);
			}
		});
		return Out;
	}

	void RaisedWordsOf(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped,
		const FDreamCitySignStyle& Style, TArray<FDreamCityRaisedWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutSigns)
	{
		ForEachRaised(Lot, Points, Words, Brands, Cells, Shaped, Style,
			[&Out, OutSigns](const FDreamCityGrammarPoint& Point, const DreamCity::Words::FWord& Word, const FDreamCityWordCell&, double, const Raised::FLook& Look,
				const FDreamCityBrand* Brand)
		{
			// What its quad is drawn in, as LetterSigns draws it.
			if (OutSigns)
			{
				OutSigns->AddUnique({ Word, !Point.Material.IsNone() ? Point.Material.ToString() : FString(Brand ? BrandLettersMaterial : SignLettersMaterial) });
			}
			if (Raised::Find(Out, Word.Text, Word.Font, Word.bUpright, Look))
			{
				return;
			}
			FDreamCityRaisedWord& Added = Out.AddDefaulted_GetRef();
			Added.Text = Word.Text;
			Added.Font = Word.Font;
			Added.bUpright = Word.bUpright;
			Added.BevelEm = Look.BevelEm;
			Added.Steps = Look.Steps;
			Added.BevelDepth = Look.BevelDepth;
		});
	}

	TArray<FDreamCityPlacedPiece> RaiseSigns(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityGrammarPoint> Points, const TConstArrayView<FString> Words,
		const TConstArrayView<FDreamCityBrand> Brands, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped,
		const FDreamCitySignStyle& Style)
	{
		TArray<FDreamCityPlacedPiece> Out;
		if (Style.RaisedWords.IsEmpty())
		{
			return Out;
		}
		ForEachRaised(Lot, Points, Words, Brands, Cells, Shaped, Style,
			[&Out, &Style, &Lot](const FDreamCityGrammarPoint& Point, const DreamCity::Words::FWord& Word, const FDreamCityWordCell& Cell, const double Advance,
				const Raised::FLook& Look, const FDreamCityBrand* Brand)
		{
			const FDreamCityRaisedWord* Made = Raised::Find(Style.RaisedWords, Word.Text, Word.Font, Word.bUpright, Look);
			const FVector Forward = Point.Transform.GetUnitAxis(EAxis::X);
			const FVector Facing = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal();
			if (!Made || Made->Mesh.IsEmpty() || Facing.IsZero())
			{
				return;
			}
			// As big as the quad writes the word: the em on the face over the em in its cell's box.
			const FVector2D Box = DreamCity::Words::CellBox(Cell);
			const int32 Characters = Lettering::CharactersOf(Word.Text.TrimStartAndEnd());
			const double InBox = Lettering::SignEm(Word.bUpright, Characters, Advance, Box.X, Box.Y);
			const double Scale = InBox > 0.0 ? Lettering::SignEm(Word.bUpright, Characters, Advance, Point.Size.X, Point.Size.Y) / InBox : 0.0;
			if (Scale <= 0.0)
			{
				return;
			}
			// Standing as the quad stands (DreamCity::Lettering::Stand): X to the reader's right, Y out of the face, Z up it.
			const FVector Right = FVector::CrossProduct(Facing, FVector::UpVector);
			const FVector Way = Point.bLeans ? Forward.GetSafeNormal() : Facing;
			const FVector Up = Point.bLeans ? FVector::CrossProduct(Right, Way) : FVector::UpVector;
			FDreamCityPlacedPiece& Piece = Out.AddDefaulted_GetRef();
			Piece.Mesh = Made->Mesh;
			Piece.Transform = FTransform(FMatrix(Right, Way, Up, FVector::ZeroVector).ToQuat(), Point.Transform.GetLocation(), FVector(Scale, Point.Raised, Scale));
			Piece.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance, Point.Instance).Text(TEXT("raised")).Build();
			// Its sign's colour, linear: lit at night as a piece is that is no window, by a random of its own (NightShare).
			const FColor Colour = Brand ? Brand->Colour : Style.Ink.Get(FColor::White);
			Piece.bTinted = true;
			Piece.Tint = FLinearColor::FromSRGBColor(Colour);
			Piece.Collision = EDreamCityCollision::None;
			Piece.CullDistance = RaisedNear;
			// Lit while its shop is open, and half of them all night (DreamCity::Night::WindowLit).
			if (Style.ShopHours != 0)
			{
				Piece.Light = FVector3f(0.0f, DreamCity::Life::SignRandom(Lot.Id), static_cast<float>(Style.ShopHours));
			}
		});
		return Out;
	}

	namespace DreamCityBuildingsSigns
	{
		/** How far from a lot a sign of no lot still takes its district, cm: as far as a field does (FDreamCityFields). */
		constexpr double NearestLot = 2000.0;

		/** Whether a point lies within a polygon (even-odd). */
		static bool Inside(const TConstArrayView<FVector2D> Polygon, const FVector2D& Point)
		{
			bool bIn = false;
			for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
			{
				const FVector2D& A = Polygon[Index];
				const FVector2D& B = Polygon[Previous];
				if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
				{
					bIn = !bIn;
				}
			}
			return bIn;
		}

		/** How far a point is from a polygon's nearest edge. */
		static double DistanceTo(const TConstArrayView<FVector2D> Polygon, const FVector2D& Point)
		{
			double Least = TNumericLimits<double>::Max();
			for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
			{
				const FVector2D& A = Polygon[Previous];
				const FVector2D Edge = Polygon[Index] - A;
				const double Length2 = Edge.SizeSquared();
				const double T = Length2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Edge) / Length2, 0.0, 1.0) : 0.0;
				Least = FMath::Min(Least, FVector2D::Distance(Point, A + Edge * T));
			}
			return Least;
		}

		/** The district of the lot of a district that holds a point, else of the one nearest within NearestLot; none for none. */
		static FDreamCityId DistrictNear(const FDreamCityLayout& Layout, const FVector2D& Point)
		{
			FDreamCityId Best;
			double BestDistance = NearestLot;
			for (const FDreamCityLot& Lot : Layout.Lots)
			{
				if (!Lot.District.IsValid() || Lot.Polygon.Num() < 3)
				{
					continue;
				}
				if (!FBox2D(Lot.Polygon).ExpandBy(BestDistance).IsInside(Point))
				{
					continue;
				}
				if (Inside(Lot.Polygon, Point))
				{
					return Lot.District;
				}
				const double Distance = DistanceTo(Lot.Polygon, Point);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Lot.District;
				}
			}
			return Best;
		}
	}

	FDreamCityLot DressingSignLot(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, const FDreamCityGrammarPoint& Point)
	{
		using namespace DreamCityBuildingsSigns;
		const FVector2D Where(Point.Transform.GetLocation());
		if (Street.IsGround())
		{
			// Open ground dressed as a lot: that lot's; a square's, in no district, in the district of the lot nearest.
			const int32 Index = Layout.FindLot(Street.Lot);
			if (Layout.Lots.IsValidIndex(Index))
			{
				FDreamCityLot Lot = Layout.Lots[Index];
				if (!Lot.District.IsValid())
				{
					Lot.District = DistrictNear(Layout, Where);
				}
				return Lot;
			}
		}
		else
		{
			// On the ground a door holds: the door's lot.
			const FDreamCityGrammarSettle* Said = Street.Output.Settles.FindByPredicate([&Point](const FDreamCityGrammarSettle& Each) { return Each.bPoint && Each.Of == Point.Instance; });
			const FDreamCityGrammarTerritory* Held = Said && Street.Output.Territories.IsValidIndex(Said->Territory) ? &Street.Output.Territories[Said->Territory] : nullptr;
			const FDreamCityConnection* Door = Held && Held->Kind == EDreamCityTerritoryKind::Door
				? Layout.Connections.FindByPredicate([Held](const FDreamCityConnection& Each) { return Each.Id == Held->Owner; }) : nullptr;
			const int32 Index = Door ? Layout.FindLot(Door->Lot) : INDEX_NONE;
			if (Layout.Lots.IsValidIndex(Index))
			{
				return Layout.Lots[Index];
			}
		}
		// No lot's: of no brand, its words drawn from the dressing's own seed, in the district of the lot nearest.
		FDreamCityLot None;
		None.Id = Street.IsGround() ? Street.Lot : Street.Piece.Section.Id;
		None.Seed = Street.Piece.Section.Seed != 0 ? Street.Piece.Section.Seed : DreamCity::SeedFor(Layout.SeedRoot, Street.Lot);
		None.District = DistrictNear(Layout, Where);
		return None;
	}

	TArray<FDreamCityLetters> LetterDressingSigns(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, const TConstArrayView<FDreamCitySignWords> SignWords,
		const TConstArrayView<FDreamCityBrand> Brands, FString* OutMissing, const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped)
	{
		TArray<FDreamCityLetters> Out;
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (!Point.Tags.Contains(Grammar::SignTag))
			{
				continue;
			}
			const FDreamCityLot Lot = DressingSignLot(Layout, Street, Point);
			Out.Append(LetterSigns(Lot, MakeArrayView(&Point, 1), SignWordsFor(SignWords, Lot), Brands, OutMissing, Cells, Shaped,
				FDreamCitySignStyle{ SignFontFor(SignWords, Lot), SignInkFor(SignWords, Lot) }));
		}
		return Out;
	}

	void DressingSignWordsOf(const FDreamCityLayout& Layout, const FDreamCityDressedStreet& Street, const TConstArrayView<FDreamCitySignWords> SignWords,
		const TConstArrayView<FDreamCityBrand> Brands, TArray<DreamCity::Words::FWord>& Out, TArray<TPair<DreamCity::Words::FWord, FString>>* OutMaterials)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (!Point.Tags.Contains(Grammar::SignTag))
			{
				continue;
			}
			const FDreamCityLot Lot = DressingSignLot(Layout, Street, Point);
			SignWordsOf(Lot, MakeArrayView(&Point, 1), SignWordsFor(SignWords, Lot), Brands, Out, OutMaterials, FDreamCitySignStyle{ SignFontFor(SignWords, Lot), {} });
		}
	}

	void UseWordMaterials(const TArrayView<FDreamCityLetters> Letters, const TArrayView<FDreamCityAdvert> Adverts, const TConstArrayView<FDreamCityWordMaterial> Materials)
	{
		if (Materials.IsEmpty())
		{
			return;
		}
		for (FDreamCityLetters& Sign : Letters)
		{
			if (Sign.Cell.IsSet())
			{
				Sign.Material = DreamCity::Words::MaterialFor(Materials, Sign.Material, Sign.Bolden, Sign.bNear);
			}
		}
		for (FDreamCityAdvert& Advert : Adverts)
		{
			if (Advert.bWordsLaid)
			{
				Advert.Material = DreamCity::Words::MaterialFor(Materials, Advert.Material);
			}
			// Its texts' lines, each of a cell; a rule, of a cell of no size, solid in the printed material as it is.
			for (FDreamCityLetters& Text : Advert.Texts)
			{
				if (Text.Cell.IsSet() && Text.Cell.GetValue().Z > 0.0f)
				{
					Text.Material = DreamCity::Words::MaterialFor(Materials, Text.Material, Text.Bolden);
				}
			}
		}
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
		FDreamCityGrammarOutput Expanded = Grammar::ExpandLot(Lot, *Grammar, Kit ? *Kit : NoKit, [&Expansion](const FName Name) { return Expansion.FindGrammar(Name); });
		// Its shop's hours on its front's windows, as the bake gave them.
		const uint32 ShopHours = Expansion.HoursOf(Lot.Id);
		DreamCity::Life::StampHours(Expanded.Instances, ShopHours, Lot.Id);
		Building.Pieces = PlacePieces(Expanded.Instances, Kit, [&Expansion](const FDreamCityId& Instance) { return Expansion.FindPiece(Instance); },
			[&Expansion](const FString& Mesh) { return Expansion.MeshExists(Mesh); });
		// Its signs' raised letters, after its pieces, as the bake gathers them.
		const FDreamCitySignStyle Style{ DreamCity::SignFontFor(Expansion.SignWords, Lot), DreamCity::SignInkFor(Expansion.SignWords, Lot),
			DreamCity::RaisesSigns(Expansion.SignWords, Lot), Expansion.RaisedWords, ShopHours };
		Building.Pieces.Append(RaiseSigns(Lot, Expanded.Points, Expansion.WordsFor(Lot), Expansion.Brands, Expansion.Words, Expansion.Shaped, Style));
		// What the bake dropped as no one can see it, left out as it was.
		if (!Expansion.Culled.IsEmpty())
		{
			Building.Pieces.RemoveAll([&Expansion](const FDreamCityPlacedPiece& Piece) { return Expansion.IsCulled(Piece.Instance); });
		}
		Building.Polygons = MoveTemp(Expanded.Polygons);
		Building.Letters = LetterSigns(Lot, Expanded.Points, Expansion.WordsFor(Lot), Expansion.Brands, nullptr, Expansion.Words, Expansion.Shaped, Style,
			FDreamCityPlates{ Expansion.Plates, Expansion.PlateGlyphs, Expansion.PlateMaterials });
		Building.Adverts = Adverts::AdvertSigns(Lot, Expanded.Points, Expansion.Adverts, Expansion.Brands, nullptr, Expansion.Words, Expansion.Shaped);
		UseWordMaterials(Building.Letters, Building.Adverts, Expansion.WordMaterials);
		Building.Diagnostics = MoveTemp(Expanded.Diagnostics);
		return Building;
	}
}
