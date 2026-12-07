// Copyright DreamMoon. All Rights Reserved.

#include "Async/ParallelFor.h"
#include "DreamCityAdverts.h"
#include "DreamCityArrows.h"
#include "DreamCityAudit.h"
#include "DreamCityBakeCache.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDirections.h"
#include "DreamCityFarFacades.h"
#include "DreamCityFingerprint.h"
#include "DreamCityGroundLeaves.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLettering.h"
#include "DreamCityLines.h"
#include "DreamCityLoc.h"
#include "DreamCityLog.h"
#include "DreamCityOverrides.h"
#include "DreamCityParks.h"
#include "DreamCityProject.h"
#include "DreamCityRegions.h"
#include "DreamCityRoadPaint.h"
#include "DreamCitySkybridges.h"
#include "DreamCityStationHalls.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTerrain.h"
#include "DreamCityWeather.h"
#include "Algo/Reverse.h"
#include "Algo/StableSort.h"
#include "Engine/StaticMesh.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Hash/CityHash.h"
#include "Misc/ScopeExit.h"

namespace DreamCityBakePrivate
{
	/** What placing a kit's pieces reads of it: its slots, whole, but how they are used and the ground they take as the
	 *  dressing is settled, which place nothing in a lot -- the ground left out as if there were none, so that a lot's cache
	 *  taken before a slot could say it is kept. */
	uint64 KitFingerprint(const FDreamCityKit& Kit)
	{
		static const FName Leaving[] = { GET_MEMBER_NAME_CHECKED(FDreamCityKitSlot, Footprint) };
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Put(Kit.Slots.Num());
		for (FDreamCityKitSlot Slot : Kit.Slots)
		{
			Slot.Interaction = FDreamCityKitInteraction();
			Fingerprint.Put(FDreamCityKitSlot::StaticStruct(), &Slot, Leaving);
		}
		return Fingerprint.Finish();
	}

	/** A point a grammar marked that someone uses: one whose tags name a seat, a lean, a lie, a use or a stand. */
	bool IsUsed(const FDreamCityGrammarPoint& Marked)
	{
		return Marked.Tags.ContainsByPredicate([](const FName& Tag) { return DreamCity::Interaction::IsKnownKind(Tag); });
	}

	/** A point a grammar marked for someone to use, kept until the bake lays the city's items, with what it stands on. */
	struct FMarkedUse
	{
		const FDreamCityGrammarPoint* Point = nullptr;
		FDreamCityId Owner;
	};


	/** A point a grammar marked, as an item's template: the point alone, at its item's origin, facing along its X. */
	FDreamCityInteractionTemplate TemplateOf(const FDreamCityGrammarPoint& Marked)
	{
		FDreamCityInteractionTemplate Template;
		FDreamCityKitPoint& Point = Template.Interaction.Points.AddDefaulted_GetRef();
		const FTransform Frame(Marked.Transform.GetRotation(), Marked.Transform.GetLocation());
		for (const FName& Tag : Marked.Tags)
		{
			if (Point.Kind.IsNone() && DreamCity::Interaction::IsKnownKind(Tag))
			{
				Point.Kind = Tag;
			}
			else
			{
				Point.Tags.Add(Tag.ToString());
			}
		}
		for (const FVector& Way : Marked.Enter)
		{
			Point.Enter.Add(Frame.InverseTransformVectorNoScale(Way).GetSafeNormal());
		}
		Point.Width = Marked.Width;
		Point.Length = Marked.Length;
		Point.bTouch = Marked.bTouch;
		Point.Touch = Marked.bTouch ? Frame.InverseTransformPosition(Marked.Touch) : FVector::ZeroVector;
		Point.Users = Marked.Users;
		Point.Event = Marked.Event;
		Point.Anim = Marked.Anim;
		return Template;
	}

	/** What a template is: DreamCity::Interaction::ItemFlags. A door has points of its own, its ways through, whatever its slot
	 *  says (DreamCity::Interaction::TemplateOf). */
	uint16 FlagsOf(const FDreamCityKitInteraction& Interaction)
	{
		using namespace DreamCity::Interaction::ItemFlags;
		return (Interaction.Points.IsEmpty() && !Interaction.Door.bSaid ? 0 : Points) | (Interaction.React.bSaid ? Reacts : 0) | (Interaction.Carry.bSaid ? Carried : 0)
			| (Interaction.Door.bSaid ? Door : 0);
	}

	/** Two templates of points a grammar marked that say the same of them are one. */
	FString KeyOf(const FDreamCityInteractionTemplate& Template)
	{
		const FDreamCityKitPoint& Point = Template.Interaction.Points[0];
		FString Key = FString::Printf(TEXT("%s|%s|%.3f|%.3f|%d|%s|%s|%d"), *Point.Kind.ToString(), *FString::Join(Point.Tags, TEXT(",")), Point.Width, Point.Length,
			static_cast<int32>(Point.Users), *Point.Event, *Point.Anim.ToString(), Point.bTouch ? 1 : 0);
		for (const FVector& Way : Point.Enter)
		{
			Key += FString::Printf(TEXT("|%.4f,%.4f,%.4f"), Way.X, Way.Y, Way.Z);
		}
		if (Point.bTouch)
		{
			Key += FString::Printf(TEXT("|t%.2f,%.2f,%.2f"), Point.Touch.X, Point.Touch.Y, Point.Touch.Z);
		}
		return Key;
	}

	/**
	 * The city's items (UDreamCityData::Interaction): every piece of the lots and of the dressing whose slot says how it is used,
	 * where it is drawn, and every point the grammars marked for someone to use, where it was marked; each with the points of the
	 * city's that stand in its box and are its own -- a lamp's light, an ad's face, the door a door opens -- sorted into cells.
	 * A lot let go of is the hands', and has none.
	 */
	void BakeInteraction(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, const TConstArrayView<const FDreamCityKit*> LotKits,
		const TConstArrayView<FMarkedUse> Marked, UDreamCityData& Out)
	{
		using namespace DreamCity::Interaction;
		FDreamCityInteractionData& Data = Out.Interaction;
		Data.Reset();
		FDreamCityInteractionItems& Items = Data.Items;

		// What each piece that is used is a piece of: its kit and slot, by identity; and what the grammar placing it tagged it
		// with besides its slot's tags, its points' too.
		struct FUsedPiece
		{
			const FDreamCityKit* Kit = nullptr;
			int32 Slot = INDEX_NONE;
			TArray<FString> Tags;
		};
		TMap<FDreamCityId, FUsedPiece> Used;
		// Pieces that move bent onto a curve, by their kits' slots: drawn as triangles, they cannot move (DCG5082).
		TMap<FString, int32> Bent;
		const auto Note = [&Used, &Bent](const FDreamCityGrammarOutput& Output, const FDreamCityKit* Kit)
		{
			if (!Kit)
			{
				return;
			}
			TMap<FDreamCityId, const FDreamCityGrammarSettle*> Tagged;
			for (const FDreamCityGrammarSettle& Settle : Output.Settles)
			{
				if (!Settle.bPoint && !Settle.Tags.IsEmpty())
				{
					Tagged.Add(Settle.Of, &Settle);
				}
			}
			for (const FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				const int32 Slot = Instance.Slot.IsNone() ? INDEX_NONE : Kit->FindSlot(Instance.Slot);
				if (Slot == INDEX_NONE || Kit->Slots[Slot].Interaction.IsEmpty())
				{
					continue;
				}
				FUsedPiece& Piece = Used.Add(Instance.Instance, FUsedPiece{ Kit, Slot });
				if (const FDreamCityGrammarSettle* const* Said = Tagged.Find(Instance.Instance))
				{
					for (const FName Tag : (*Said)->Tags)
					{
						Piece.Tags.AddUnique(Tag.ToString());
					}
				}
				const FDreamCityKitInteraction& Its = Kit->Slots[Slot].Interaction;
				if (Instance.Deform != INDEX_NONE && (Its.React.bSaid || Its.Carry.bSaid || Its.Door.bSaid))
				{
					++Bent.FindOrAdd(FString::Printf(TEXT("%s.%s"), *Kit->Name, *Instance.Slot.ToString()));
				}
			}
		};
		for (int32 Index = 0; Index < FMath::Min(Built.Buildings.Num(), LotKits.Num()); ++Index)
		{
			Note(Built.Buildings[Index], LotKits[Index]);
		}
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			const FDreamCityGrammarIR* Profile = City.Grammars.Find(Street.Profile);
			Note(Street.Output, Profile ? City.Kits.Find(Profile->Kit) : nullptr);
		}
		for (const TPair<FString, int32>& Each : Bent)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("DCG5082: %d piece(s) of %s, which react, are carried or are doors, are bent onto a curve (Fit = Deform): drawn as triangles, they do not move and are no items to use"),
				Each.Value, *Each.Key);
		}

		TMap<FString, int32> TemplateAt;
		const auto Add = [&Items](const FDreamCityId& Piece, const FTransform& Transform, const int32 Template, const uint16 Flags, const FDreamCityId& Owner)
		{
			Items.Pieces.Add(Piece);
			Items.Locations.Add(FVector3f(Transform.GetLocation()));
			Items.Rotations.Add(FQuat4f(Transform.GetRotation()));
			Items.Scales.Add(FVector3f(Transform.GetScale3D()));
			Items.Templates.Add(static_cast<uint16>(Template));
			Items.Flags.Add(Flags);
			Items.Owners.Add(Owner);
			Items.FirstLinks.Add(INDEX_NONE);
			Items.LinkCounts.Add(0);
		};
		// The pieces as they are drawn, after whatever settling, hands and the audit left of them.
		for (const TArray<FDreamCityInstanceGroup>* Groups : { &Out.Instances, &Out.StreetPieces })
		{
			for (const FDreamCityInstanceGroup& Group : *Groups)
			{
				for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
				{
					const FUsedPiece* Piece = Used.Find(Group.Instances[Index]);
					if (!Piece)
					{
						continue;
					}
					const FDreamCityKitSlot& Slot = Piece->Kit->Slots[Piece->Slot];
					const bool bBox = Group.Mesh.IsEmpty();
					// Of one slot, a template each for the tags its pieces were placed with and when they are drawn.
					const FString Key = FString::Printf(TEXT("%s|%s|%d|%d|%d|%s"), *Piece->Kit->Name, *Slot.Name.ToString(), bBox ? 1 : 0, static_cast<int32>(Group.Shown), static_cast<int32>(Group.Rounds),
						*FString::Join(Piece->Tags, TEXT(",")));
					int32* Template = TemplateAt.Find(Key);
					if (!Template)
					{
						FDreamCityInteractionTemplate Made = DreamCity::Interaction::TemplateOf(*Piece->Kit, Slot, bBox);
						Made.Tags = Piece->Tags;
						Made.Shown = Group.Shown;
						Made.Rounds = Group.Rounds;
						for (FDreamCityKitPoint& Point : Made.Interaction.Points)
						{
							for (const FString& Tag : Made.Tags)
							{
								Point.Tags.AddUnique(Tag);
							}
						}
						Template = &TemplateAt.Add(Key, Data.Templates.Add(MoveTemp(Made)));
					}
					Add(Group.Instances[Index], Group.Transforms[Index], *Template, FlagsOf(Slot.Interaction), Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId());
				}
			}
		}
		// The points the grammars marked for someone to use, each its own item.
		for (const FMarkedUse& Mark : Marked)
		{
			FDreamCityInteractionTemplate Template = DreamCityBakePrivate::TemplateOf(*Mark.Point);
			const FString Key = TEXT("marked|") + KeyOf(Template);
			int32* Index = TemplateAt.Find(Key);
			if (!Index)
			{
				Index = &TemplateAt.Add(Key, Data.Templates.Add(MoveTemp(Template)));
			}
			Add(Mark.Point->Instance, FTransform(Mark.Point->Transform.GetRotation(), Mark.Point->Transform.GetLocation()), *Index, ItemFlags::Points | ItemFlags::Marked, Mark.Owner);
		}
		if (Data.Templates.Num() > TNumericLimits<uint16>::Max())
		{
			UE_LOG(LogDreamCity, Error, TEXT("%d kinds of used piece are more than a city keeps (%d): how its pieces are used is not kept"), Data.Templates.Num(), TNumericLimits<uint16>::Max());
			Data.Reset();
			return;
		}

		// Each piece's own points of the city's: the lights, ads' faces and screens standing in a piece that reacts -- they go
		// with it -- and the door point before a door.
		TMultiMap<FIntPoint, int32> PointsNear;
		const double LinkCell = 400.0;
		for (int32 Index = 0; Index < Out.Points.Num(); ++Index)
		{
			PointsNear.Add(UDreamCityData::CellOf(Out.Points[Index].Location, LinkCell), Index);
		}
		TArray<FDreamCityId> Own;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			const uint16 Flags = Items.Flags[Item];
			if (!(Flags & (ItemFlags::Reacts | ItemFlags::Door)))
			{
				continue;
			}
			const FBox Box = WorldBox(Data, Item).ExpandBy(Flags & ItemFlags::Door ? 150.0 : 50.0);
			const FIntPoint Low = UDreamCityData::CellOf(Box.Min, LinkCell);
			const FIntPoint High = UDreamCityData::CellOf(Box.Max, LinkCell);
			Own.Reset();
			for (int32 Y = Low.Y; Y <= High.Y; ++Y)
			{
				for (int32 X = Low.X; X <= High.X; ++X)
				{
					TArray<int32, TInlineAllocator<8>> Here;
					PointsNear.MultiFind(FIntPoint(X, Y), Here);
					for (const int32 Index : Here)
					{
						const FDreamCityPoint& Point = Out.Points[Index];
						const bool bGoesWith = (Flags & ItemFlags::Reacts) && (Point.HasTag(DreamCity::PointTags::Light) || Point.HasTag(DreamCity::PointTags::Ad) || Point.HasTag(DreamCity::PointTags::Screen));
						const bool bWayIn = (Flags & ItemFlags::Door) && (Point.HasTag(DreamCity::PointTags::Door) || Point.HasTag(DreamCity::PointTags::Entry));
						if ((bGoesWith || bWayIn) && Box.IsInsideOrOn(Point.Location))
						{
							Own.AddUnique(Point.Id);
						}
					}
				}
			}
			if (!Own.IsEmpty())
			{
				Own.Sort();
				Items.FirstLinks[Item] = Items.Links.Num();
				Items.LinkCounts[Item] = static_cast<uint8>(FMath::Min(Own.Num(), 255));
				Items.Links.Append(Own.GetData(), Items.LinkCounts[Item]);
			}
		}

		// How far a point may stand from its item, for a search to look as much further.
		TArray<FDreamCitySpot> Spots;
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			Spots.Reset();
			SpotsOf(Data, Item, Spots);
			for (const FDreamCitySpot& Spot : Spots)
			{
				Items.Reach = FMath::Max(Items.Reach, FVector2D::Distance(FVector2D(Spot.Transform.GetLocation()), FVector2D(FVector(Items.Locations[Item]))) + 1.0);
			}
		}
		SortIntoCells(Items);
		UE_LOG(LogDreamCity, Display, TEXT("Kept how %d of its pieces and marked points are used, %d kinds of them, in %d cells"), Items.Num(), Data.Templates.Num(), Items.Cells.Num());
	}

	/**
	 * Everything baking one lot reads: its polygons and the pieces its grammar placed -- the fields the bake gathers them
	 * by, and no others -- the slots of the kit that places them, its signs and the words they are written with, and what
	 * hands changed in those pieces. A field the bake starts to read has to go in here too.
	 */
	/** The pictures a city's ads' faces may show and the words written over them: its adverts tables and its brands. */
	uint64 AdvertsFingerprint(const TConstArrayView<FDreamCityAdverts> Adverts, const TConstArrayView<FDreamCityBrand> Brands)
	{
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Put(Adverts.Num());
		for (const FDreamCityAdverts& Table : Adverts)
		{
			FDreamCityAdverts Plain = Table;
			Fingerprint.Put(FDreamCityAdverts::StaticStruct(), &Plain);
		}
		Fingerprint.Put(Brands.Num());
		for (const FDreamCityBrand& Brand : Brands)
		{
			FDreamCityBrand Plain = Brand;
			Fingerprint.Put(FDreamCityBrand::StaticStruct(), &Plain);
		}
		return Fingerprint.Finish();
	}

	uint64 LotFingerprint(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const uint64 Kit, const TMap<FDreamCityId, const FDreamCityInstanceOverride*>& InstanceOverrides,
		const TConstArrayView<FString> Words, const DreamCity::FDreamCitySignStyle& Style, const FDreamCityBrand* Brand, const uint64 Adverts, const uint64 WordAtlas,
		const TConstArrayView<FDreamCityDoorPlate> Plates, const uint64 PlateAtlas, const bool bRaises, const uint64 Raised)
	{
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Reserve(Building.Instances.Num() * 160 + Building.Polygons.Num() * 160);
		Fingerprint.Put(Kit);
		// Its ads' faces, and what they may show where it has any: the pictures, and its brand for those that show its own.
		int32 Ads = 0;
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::AdTag))
			{
				++Ads;
				Fingerprint.Put(Point.Transform);
				Fingerprint.Put(Point.Size);
				Fingerprint.Put(Point.Instance);
				Fingerprint.Put(static_cast<int32>(Point.Ad));
				Fingerprint.Put(Point.AdBrand);
				Fingerprint.Put(static_cast<int32>(Point.Lit));
				if (Point.AdShape.X > 0.0f)
				{
					Fingerprint.Put(FVector2D(Point.AdShape));
				}
			}
		}
		Fingerprint.Put(Ads);
		if (Ads > 0)
		{
			Fingerprint.Put(Adverts);
			Fingerprint.Put(Brand ? Brand->Name : FName());
			// Where its city's atlas of words draws their words.
			Fingerprint.Put(WordAtlas);
		}
		int32 Signs = 0;
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::SignTag))
			{
				++Signs;
				Fingerprint.Put(Point.Transform);
				Fingerprint.Put(Point.Size);
				Fingerprint.Put(Point.Word);
				Fingerprint.Put(Point.Material);
			}
		}
		Fingerprint.Put(Signs);
		if (Signs > 0)
		{
			Fingerprint.Put(Lot.Seed);
			Fingerprint.Put(Words.Num());
			for (const FString& Word : Words)
			{
				Fingerprint.Put(Word);
			}
			// Its brand's word, face and colour, where its shops are a brand's.
			Fingerprint.Put(Brand ? 1 : 0);
			if (Brand)
			{
				Fingerprint.Put(Brand->Word);
				Fingerprint.Put(static_cast<int32>(Brand->Font));
				Fingerprint.Put(static_cast<int32>(Brand->Colour.ToPackedARGB()));
				if (!Brand->FontPath.IsEmpty())
				{
					Fingerprint.Put(Brand->FontPath);
				}
			}
			// The face and the colour its district gives signs of no brand, where it gives any.
			else if (!Style.Font.IsEmpty() || Style.Ink.IsSet())
			{
				Fingerprint.Put(Style.Font);
				Fingerprint.Put(Style.Ink.IsSet() ? static_cast<int32>(Style.Ink.GetValue().ToPackedARGB()) : 0);
			}
			// Where its city's atlas of words draws its words.
			Fingerprint.Put(WordAtlas);
			// How far its signs' letters stand out where any says, whether it raises them, and its city's raised words: a
			// building of no raised sign reads as it did.
			int32 RaisedSigns = 0;
			for (const FDreamCityGrammarPoint& Point : Building.Points)
			{
				if (Point.Tags.Contains(DreamCity::Grammar::SignTag) && Point.Raised > 0.0f)
				{
					++RaisedSigns;
					Fingerprint.Put(Point.Raised);
					Fingerprint.Put(Point.Bevel);
					Fingerprint.Put(Point.BevelSteps);
				}
			}
			if (RaisedSigns > 0)
			{
				Fingerprint.Put(RaisedSigns);
				Fingerprint.Put(bRaises ? 1 : 0);
				Fingerprint.Put(Raised);
			}
		}
		// Its doors' plates and what each says, where it has any: a building of none reads as it did.
		int32 Numbers = 0;
		for (const FDreamCityGrammarPoint& Point : Building.Points)
		{
			if (Point.Tags.Contains(DreamCity::Grammar::NumberTag))
			{
				++Numbers;
			}
		}
		if (Numbers > 0)
		{
			Fingerprint.Put(Numbers);
			for (const FDreamCityGrammarPoint& Point : Building.Points)
			{
				if (Point.Tags.Contains(DreamCity::Grammar::NumberTag))
				{
					Fingerprint.Put(Point.Transform);
					Fingerprint.Put(Point.Size);
					Fingerprint.Put(Point.Material);
				}
				else if (Point.Tags.Contains(DreamCity::PointTags::Door))
				{
					const FDreamCityDoorPlate* Plate = DreamCity::Addresses::FindPlate(Plates, Point.Instance);
					Fingerprint.Put(Point.Transform);
					Fingerprint.Put(Plate ? Plate->Text : FString());
				}
			}
			// In the default face, in the colour its district gives signs of no brand, from its city's atlas of plates.
			Fingerprint.Put(Style.Ink.IsSet() ? static_cast<int32>(Style.Ink.GetValue().ToPackedARGB()) : 0);
			Fingerprint.Put(PlateAtlas);
		}
		Fingerprint.Put(Building.Polygons.Num());
		for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
		{
			Fingerprint.Put(Polygon.Points);
			Fingerprint.Put(Polygon.Normal);
			Fingerprint.Put(Polygon.Material);
			Fingerprint.Put(Polygon.Mesh);
			Fingerprint.Put(Polygon.UAxis);
			Fingerprint.Put(Polygon.VAxis);
			Fingerprint.Put(Polygon.UVOrigin);
			Fingerprint.Put(Polygon.UVOffset);
		}
		Fingerprint.Put(Building.Instances.Num());
		TArray<int32> Handled;
		for (int32 Index = 0; Index < Building.Instances.Num(); ++Index)
		{
			const FDreamCityGrammarInstance& Instance = Building.Instances[Index];
			Fingerprint.Put(Instance.Slot);
			Fingerprint.Put(Instance.Asset);
			Fingerprint.Put(Instance.Transform);
			Fingerprint.Put(Instance.Instance);
			Fingerprint.Put(Instance.Materials);
			Fingerprint.Put(Instance.bTinted);
			Fingerprint.Put(static_cast<uint8>(Instance.Shown));
			Fingerprint.Put(Instance.Rounds);
			Fingerprint.Put(Instance.Tint);
			Fingerprint.Put(Instance.Grime);
			Fingerprint.Put(Instance.Rise);
			Fingerprint.Put(Instance.Light.X);
			Fingerprint.Put(Instance.Light.Y);
			Fingerprint.Put(Instance.Light.Z);
			Fingerprint.Put(Instance.Clip);
			// What bends its mesh, if anything: by what it is, not by where the table holds it.
			const bool bBent = Building.Deforms.IsValidIndex(Instance.Deform);
			Fingerprint.Put(bBent);
			if (bBent)
			{
				Fingerprint.Put(Building.Deforms[Instance.Deform].Straight);
				Fingerprint.Put(Building.Deforms[Instance.Deform].Curve);
			}
			if (!InstanceOverrides.IsEmpty() && InstanceOverrides.Contains(Instance.Instance))
			{
				Handled.Add(Index);
			}
		}
		// The hands on its pieces come last, so that a lot none of them touches has the same fingerprint whatever hands the
		// rest of the city has.
		Fingerprint.Put(Handled.Num());
		for (const int32 Index : Handled)
		{
			FDreamCityInstanceOverride Plain = *InstanceOverrides[Building.Instances[Index].Instance];
			Fingerprint.Put(Index);
			Fingerprint.Put(FDreamCityInstanceOverride::StaticStruct(), &Plain);
		}
		return Fingerprint.Finish();
	}

	/** The kit a lot's pieces are placed by: its grammar's. */
	const FDreamCityKit* KitOf(const FDreamCityCompiledCity& City, const FDreamCityLot& Lot)
	{
		const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lot.Grammar);
		return Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
	}

	/**
	 * Where the city's trees stand, for their leaves to fall from (DreamCity::PointTags::Tree): a point at the root of every
	 * piece of a mesh a slot tagged "tree" draws -- its own mesh, a season's, a pack member's -- tagged with its kind, the
	 * slot's tag that names one of the library's (DreamCity::Season::Looks), else Deciduous; its Size its crown's width and
	 * height over its root, cm, from its mesh's bounds as it is placed, or a street tree's where the mesh cannot be read.
	 */
	void AddTrees(const FDreamCityCompiledCity& City, UDreamCityData& Out)
	{
		TMap<FString, FName> KindOf;
		for (const TPair<FString, FDreamCityKit>& Kit : City.Kits)
		{
			for (const FDreamCityKitSlot& Slot : Kit.Value.Slots)
			{
				if (!Slot.Tags.Contains(DreamCity::PointTags::Tree.ToString()))
				{
					continue;
				}
				const FName Kind = DreamCity::Season::KindOf(Slot.Tags);
				const auto Draws = [&KindOf, Kind](const FString& Mesh)
				{
					if (!Mesh.IsEmpty())
					{
						KindOf.FindOrAdd(Mesh, Kind);
					}
				};
				Draws(Slot.Mesh);
				for (const FDreamCityKitSeason& Season : Slot.Seasons)
				{
					Draws(Season.Mesh);
				}
				for (const FDreamCityKitPackMember& Member : Slot.Members)
				{
					Draws(Member.Mesh);
				}
			}
		}
		if (KindOf.IsEmpty())
		{
			return;
		}
		TMap<FString, FBox> BoundsOf;
		const auto Visit = [&Out, &KindOf, &BoundsOf](const TConstArrayView<FDreamCityInstanceGroup> Groups)
		{
			for (const FDreamCityInstanceGroup& Group : Groups)
			{
				const FName* Kind = KindOf.Find(Group.Mesh);
				if (!Kind)
				{
					continue;
				}
				const FBox* Bounds = BoundsOf.Find(Group.Mesh);
				if (!Bounds)
				{
					const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
					Bounds = &BoundsOf.Add(Group.Mesh, Mesh ? Mesh->GetBoundingBox() : FBox(ForceInit));
				}
				for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
				{
					const FTransform& Placed = Group.Transforms[Index];
					FDreamCityPoint& Point = Out.Points.AddDefaulted_GetRef();
					Point.Id = Group.Instances.IsValidIndex(Index) ? Group.Instances[Index] : FDreamCityId();
					Point.Tags = { DreamCity::PointTags::Tree, *Kind };
					Point.Location = Placed.GetLocation();
					Point.Forward = Placed.GetUnitAxis(EAxis::X);
					Point.Lot = Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId();
					if (Bounds->IsValid)
					{
						const FBox Crown = Bounds->TransformBy(Placed);
						Point.Size = FVector2D(FMath::Max(Crown.GetSize().X, Crown.GetSize().Y), FMath::Max(Crown.Max.Z - Point.Location.Z, 0.0));
					}
					else
					{
						Point.Size = FVector2D(400.0, 760.0);
					}
				}
			}
		};
		Visit(Out.Instances);
		Visit(Out.StreetPieces);
		for (const FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Visit(Detached.Instances);
		}
	}

	/** One lot's polygons, then the words on its signs, written with Words, then the pictures on its ads' faces, of Adverts,
	 *  then its pieces, into Target, the words its city's atlas of words has (Cells) as quads of their cells; the triangles it
	 *  made pieces of into Made too, each by its piece, and the meshes it made them of into MadeOf. */
	void AddLot(const FDreamCityLot& Lot, const FDreamCityGrammarOutput& Building, const FDreamCityKit* Kit, TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf,
		TFunctionRef<bool(const FString&)> Exists, FDreamCityBuildingTarget& Target, TArray<FDreamCityMadePiece>& Made, const TConstArrayView<FString> Words,
		const DreamCity::FDreamCitySignStyle& Style, const TConstArrayView<FDreamCityBrand> Brands, const TConstArrayView<FDreamCityAdverts> Adverts,
		const TConstArrayView<FDreamCityWordCell> Cells, const TConstArrayView<FDreamCityShapedLine> Shaped, const TConstArrayView<FDreamCityWordMaterial> WordMaterials,
		const DreamCity::FDreamCityPlates& Plates, FString& OutMissing,
		TArray<FString>* MadeOf = nullptr)
	{
		for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
		{
			Target.AddPolygon(Polygon);
		}
		TArray<FDreamCityLetters> Letters = DreamCity::LetterSigns(Lot, Building.Points, Words, Brands, &OutMissing, Cells, Shaped, Style, Plates);
		TArray<FDreamCityAdvert> Pictures = DreamCity::Adverts::AdvertSigns(Lot, Building.Points, Adverts, Brands, &OutMissing, Cells, Shaped);
		DreamCity::UseWordMaterials(Letters, Pictures, WordMaterials);
		Target.AddLetters(Letters);
		Target.AddAdverts(Pictures);
		for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Building.Instances, Kit, OverrideOf, Exists, Building.Deforms))
		{
			if (Piece.Clip.IsEmpty() && !Piece.Bend)
			{
				Target.AddPiece(Piece, Lot.Id);
				continue;
			}
			// Built offline, a piece at a tiling's edge is cut out of its mesh, and one bent along a curve is made of
			// triangles: gathered on their own, kept for growing the lot again, and then gathered here as they would have
			// been. One whose mesh has no source to cut or bend is laid whole, on its chord.
			FDreamCityMadePiece Triangles;
			Triangles.Instance = Piece.Instance;
			TArray<FDreamCityInstanceGroup> None;
			FDreamCityBuildingTarget Own(Triangles.Surfaces, None, Target.Kind);
			Own.KnownMaterials = Target.KnownMaterials;
			if ((!Piece.Clip.IsEmpty() && DreamCity::Project::CutPiece(Piece, Own)) || (Piece.Bend && DreamCity::Project::DeformPiece(Piece, Own)))
			{
				Target.bReadsAssets = true;
				Target.Append(Triangles.Surfaces, {});
				Made.Add(MoveTemp(Triangles));
				if (MadeOf)
				{
					MadeOf->AddUnique(Piece.Mesh);
				}
				continue;
			}
			Target.AddPiece(Piece, Lot.Id);
		}
		// And its signs' raised letters, after its pieces, as a lot grown again gathers them (DreamCity::GrowBuilding).
		for (const FDreamCityPlacedPiece& Piece : DreamCity::RaiseSigns(Lot, Building.Points, Words, Brands, Cells, Shaped, Style))
		{
			Target.AddPiece(Piece, Lot.Id);
		}
	}

	/** Whether what a lot of the cache was baked in the light of is as it was: the meshes it asked about there or missing,
	 *  and the first materials of the meshes its polygons are drawn in. */
	/** A point a rule marked, as the city keeps it. */
	FDreamCityPoint PointOf(const FDreamCityGrammarPoint& Marked)
	{
		FDreamCityPoint Point;
		Point.Id = Marked.Instance;
		Point.Tags = Marked.Tags;
		Point.Location = Marked.Transform.GetLocation();
		Point.Forward = Marked.Transform.GetUnitAxis(EAxis::X);
		// A screen's face keeps its size, for what draws over it; an ad's, for what it shows; and a fare gate's, how wide its way
		// through is.
		if (Marked.Tags.Contains(DreamCity::PointTags::Screen) || Marked.Tags.Contains(DreamCity::PointTags::Ad) || Marked.Tags.Contains(DreamCity::PointTags::Gate))
		{
			Point.Size = Marked.Size;
		}
		// A light keeps how it shines.
		if (Marked.Tags.Contains(DreamCity::PointTags::Light))
		{
			Point.Light = Marked.Light;
		}
		return Point;
	}

	/**
	 * The ways into a lot that marked none: on open ground -- a park, a plaza, a square -- an entry in the middle of each street
	 * side; on a lot with a building, or for one, a door in the middle of its front, at the line its building stands back to.
	 */
	void MakeDoors(const FDreamCityLot& Lot, TArray<FDreamCityPoint>& Out)
	{
		const int32 Count = Lot.Polygon.Num();
		if (Count < 3 || Lot.Edges.Num() != Count)
		{
			return;
		}
		const bool bOpen = Lot.Use == TEXT("Park") || Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Square");
		if (!bOpen && Lot.Grammar.IsNone() && Lot.Use.IsNone())
		{
			return;
		}
		// An edge's middle and the way out of the lot there: the polygon winds counter-clockwise, so out is to the right.
		const auto Add = [&Lot, &Out](const int32 Edge, const FName Tag, const int32 Ordinal, const double Inward)
		{
			const FVector2D A = Lot.Polygon[Edge];
			const FVector2D B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
			const FVector2D Along = (B - A).GetSafeNormal();
			const FVector2D Outward(Along.Y, -Along.X);
			const FVector2D Middle = (A + B) * 0.5 - Outward * Inward;
			FDreamCityPoint& Point = Out.AddDefaulted_GetRef();
			Point.Id = DreamCity::Grammar::InstanceId(DreamCity::Grammar::ScopeId(Lot.Id, FString::Printf(TEXT("%s[%d]"), *Tag.ToString(), Ordinal)));
			Point.Tags = { Tag };
			Point.Location = FVector(Middle, Lot.BaseZ);
			Point.Forward = FVector(Outward, 0.0);
			Point.Lot = Lot.Id;
			Point.bMade = true;
		};
		if (bOpen)
		{
			int32 Ordinal = 0;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front)
				{
					Add(Edge, DreamCity::PointTags::Entry, Ordinal++, 0.0);
				}
			}
			return;
		}
		// The front anchor, Polygon[0], is a front where the lot has one; else the longest edge.
		int32 Front = 0;
		if (Lot.Edges[0].Category != EDreamCityEdgeCategory::Front)
		{
			double Longest = -1.0;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const double Length = FVector2D::Distance(Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Count]);
				if (Length > Longest)
				{
					Longest = Length;
					Front = Edge;
				}
			}
		}
		const double* Setback = Lot.Values.Find(DreamCity::LotValues::StreetSetback);
		Add(Front, DreamCity::PointTags::Door, 0, Setback ? FMath::Max(*Setback, 0.0) : 0.0);
	}

	bool AsBefore(const FDreamCityBakeCache::FLot& Entry, TFunctionRef<bool(const FString&)> Exists, TFunctionRef<const FString&(const FString&)> FirstMaterial,
		TFunctionRef<const FString&(const FString&)> SourceOf)
	{
		for (const TPair<FString, FString>& Mesh : Entry.Sources)
		{
			if (Mesh.Value.IsEmpty() || SourceOf(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		for (const TPair<FString, bool>& Mesh : Entry.Meshes)
		{
			if (Exists(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		for (const TPair<FString, FString>& Mesh : Entry.FirstMaterials)
		{
			if (FirstMaterial(Mesh.Key) != Mesh.Value)
			{
				return false;
			}
		}
		return true;
	}

	/** What the bake was told of a mesh: whether it is there, and which lot asked last. */
	struct FMeshAnswer
	{
		bool bExists = false;
		int32 AskedBy = INDEX_NONE;
	};

	/** Takes the pieces of these identities out of the groups, the rest in their order, and a group left with none out with
	 *  them; how many went. */
	int32 DropPieces(TArray<FDreamCityInstanceGroup>& Groups, const TSet<FDreamCityId>& Dropped)
	{
		if (Dropped.IsEmpty())
		{
			return 0;
		}
		int32 Count = 0;
		for (FDreamCityInstanceGroup& Group : Groups)
		{
			int32 Kept = 0;
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				if (Group.Instances.IsValidIndex(Index) && Dropped.Contains(Group.Instances[Index]))
				{
					++Count;
					continue;
				}
				if (Kept != Index)
				{
					Group.Transforms[Kept] = Group.Transforms[Index];
					Group.Instances[Kept] = Group.Instances[Index];
					if (Group.Lots.IsValidIndex(Index))
					{
						Group.Lots[Kept] = Group.Lots[Index];
					}
					if (Group.Tints.IsValidIndex(Index))
					{
						Group.Tints[Kept] = Group.Tints[Index];
					}
					if (Group.Grimes.IsValidIndex(Index))
					{
						Group.Grimes[Kept] = Group.Grimes[Index];
					}
				}
				++Kept;
			}
			Group.Transforms.SetNum(Kept);
			Group.Instances.SetNum(FMath::Min(Kept, Group.Instances.Num()));
			Group.Lots.SetNum(FMath::Min(Kept, Group.Lots.Num()));
			Group.Tints.SetNum(FMath::Min(Kept, Group.Tints.Num()));
			Group.Grimes.SetNum(FMath::Min(Kept, Group.Grimes.Num()));
		}
		Groups.RemoveAll([](const FDreamCityInstanceGroup& Group) { return Group.Transforms.IsEmpty(); });
		return Count;
	}

	/**
	 * A window's mesh's glass, three corners a triangle, in its own space: what of it is drawn in glass -- its material slot's
	 * name, or the material it is drawn in (one of Materials by its slot, else its own), saying glass or glazing, blending
	 * as glass does, or lit at night (its NightGlow over 0). None where it has none, or no mesh is there.
	 */
	TArray<FVector3f> GlassOf(const FString& MeshPath, const TConstArrayView<FString> Materials)
	{
		TArray<FVector3f> Glass;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FMeshDescription* Source = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Source)
		{
			return Glass;
		}
		const auto IsGlass = [](const FString& Name)
		{
			return Name.Contains(TEXT("glass"), ESearchCase::IgnoreCase) || Name.Contains(TEXT("glazing"), ESearchCase::IgnoreCase);
		};
		const FStaticMeshConstAttributes Attributes(*Source);
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		for (const FPolygonGroupID Group : Source->PolygonGroups().GetElementIDs())
		{
			const FName SlotName = SlotNames.IsValid() ? SlotNames[Group] : NAME_None;
			const int32 Index = Mesh->GetMaterialIndex(SlotName);
			const UMaterialInterface* Material = Index != INDEX_NONE ? Mesh->GetMaterial(Index) : nullptr;
			if (Materials.IsValidIndex(Index) && !Materials[Index].IsEmpty())
			{
				Material = LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Materials[Index]), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			float NightGlow = 0.0f;
			const bool bLit = Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGlow")), NightGlow) && NightGlow > 0.0f;
			if (!IsGlass(SlotName.ToString()) && !(Material && (IsGlass(Material->GetName()) || IsTranslucentBlendMode(Material->GetBlendMode()) || bLit)))
			{
				continue;
			}
			for (const FTriangleID Triangle : Source->GetPolygonGroupTriangles(Group))
			{
				for (const FVertexID Vertex : Source->GetTriangleVertices(Triangle))
				{
					Glass.Add(Positions[Vertex]);
				}
			}
		}
		return Glass;
	}

	/**
	 * The pieces grown on the lots its anchors are bound to that are tagged -- by their slots or by the grammar placing them --
	 * for a story to find by the anchor and the tag (City.md, Story pieces): each lot once, however many anchors it has, in the
	 * order the lots grew them.
	 */
	TArray<FDreamCityStoryPiece> StoryPiecesOf(const FDreamCityLayout& Layout, const FDreamCityBuiltCity& Built, const TConstArrayView<const FDreamCityKit*> LotKits,
		const TConstArrayView<FDreamCityAnchor> Anchors)
	{
		TArray<FDreamCityStoryPiece> Out;
		TSet<int32> Done;
		for (const FDreamCityAnchor& Anchor : Anchors)
		{
			const int32 Lot = Layout.FindLot(Anchor.Lot);
			if (Lot == INDEX_NONE || !Built.Buildings.IsValidIndex(Lot) || Done.Contains(Lot))
			{
				continue;
			}
			Done.Add(Lot);
			const FDreamCityGrammarOutput& Output = Built.Buildings[Lot];
			const FDreamCityKit* Kit = LotKits.IsValidIndex(Lot) ? LotKits[Lot] : nullptr;
			TMap<FDreamCityId, const FDreamCityGrammarSettle*> Tagged;
			for (const FDreamCityGrammarSettle& Settle : Output.Settles)
			{
				if (!Settle.bPoint && !Settle.Tags.IsEmpty())
				{
					Tagged.Add(Settle.Of, &Settle);
				}
			}
			for (const FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				TArray<FName> Tags;
				const int32 Slot = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
				if (Slot != INDEX_NONE)
				{
					for (const FString& Tag : Kit->Slots[Slot].Tags)
					{
						Tags.AddUnique(FName(Tag.ToLower()));
					}
				}
				if (const FDreamCityGrammarSettle* const* Said = Tagged.Find(Instance.Instance))
				{
					for (const FName Tag : (*Said)->Tags)
					{
						Tags.AddUnique(FName(Tag.ToString().ToLower()));
					}
				}
				if (!Tags.IsEmpty())
				{
					Out.Add({ Layout.Lots[Lot].Id, Instance.Instance, MoveTemp(Tags), Instance.Transform.GetLocation() });
				}
			}
		}
		return Out;
	}

}

namespace DreamCity::Project
{
	void Bake(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, UDreamCityData& Out, TFunctionRef<bool(const FString&)> MeshExists, const UDreamCityOverrides* Overrides,
		FDreamCityBuildCache* Cache)
	{
		using namespace DreamCityBakePrivate;
		FDreamCityBakeCache* Baked = Cache ? &Cache->Baked : nullptr;
		// How long each part of the bake took, said once it is done.
		double Lapped = FPlatformTime::Seconds();
		const double BakeStarted = Lapped;
		FString Laps;
		const auto Lap = [&Lapped, &Laps](const TCHAR* Part)
		{
			const double Now = FPlatformTime::Seconds();
			Laps += FString::Printf(TEXT("%s%s %.2f"), Laps.IsEmpty() ? TEXT("") : TEXT(", "), Part, Now - Lapped);
			Lapped = Now;
		};
		if (Baked)
		{
			Baked->BeginBake();
		}
		ON_SCOPE_EXIT
		{
			if (Baked)
			{
				Baked->EndBake();
			}
		};
		// A mesh a piece is cut or bent from is read once for the bake, however many pieces name it.
		const DreamCityBakeSource::FScope Meshes;
		const FDreamCityLayout& Layout = Built.Layout;
		Out.City = City.Definition.City;
		Out.Network = Layout.Network;
		// What reads the streets without the sources needs what the roads took from their classes, and which side traffic
		// keeps to.
		Out.RoadClasses.Reset(City.Definition.Classes.Num());
		for (const FDreamCityRoadClass& Class : City.Definition.Classes)
		{
			FDreamCityBakedRoadClass& Kept = Out.RoadClasses.AddDefaulted_GetRef();
			Kept.Name = Class.Name;
			Kept.Width = Class.Width;
			Kept.Sidewalk = Class.Sidewalk;
			Kept.ForwardLanes = Class.Street.ForwardLanes;
			Kept.BackwardLanes = Class.Street.BackwardLanes;
			Kept.Median = Class.Street.Median;
			Kept.CornerRadius = Class.Street.CornerRadius;
			Kept.CrossingDepth = Class.Street.CrossingDepth;
			Kept.Rank = Class.Street.Rank;
			Kept.Parking = Class.Street.Parking;
			Kept.bControlled = Class.Street.bControlled;
			Kept.Speed = Class.Street.Speed;
			Kept.Control = Class.Street.Control;
			// Painted as the roads are: only by a kerb with no strip to park in, and never on a way for people on foot.
			Kept.NoParking = Class.Street.bFoot || Class.Street.Parking > 0.0 ? uint8(EDreamCityNoParking::None) : uint8(Class.Street.NoParking);
		}
		Out.JunctionControls = Layout.JunctionControls;
		Out.bKeepRight = City.Definition.bKeepRight;
		Out.DistanceFields = City.Definition.DistanceFields;
		Out.NightLight = City.Definition.NightLight;
		Out.Crowd = City.Definition.Crowd;
		Out.SeedRoot = Layout.SeedRoot;
		Out.Traffic = Layout.Traffic;
		Out.Transit = Layout.Transit;
		Out.Blocks = Layout.Blocks;
		Out.Lots = Layout.Lots;
		Out.Anchors = Built.Anchors;
		Out.Reserves = Built.Reserves;
		Out.Regions = Layout.Regions;
		Out.RoadRegions = Layout.RoadRegions;
		Out.Blockades = Layout.Blockades;
		Out.NoneOpens = Layout.NoneOpens;
		Out.Sources = City.Sources;
		Out.LevelPaths = City.LevelPaths;
		Out.LevelFingerprint = City.LevelFingerprint;
		Out.Connections = Layout.Connections;
		Out.Rooms = Built.Rooms;
		Out.Life = Built.Life;
		Out.Shops = Built.Shops;
		Out.StreetDoors = Layout.StreetDoors;
		Out.Streets = Layout.NamedStreets;
		Out.DistrictNames.Reset();
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			Out.DistrictNames.Add(District.Name);
		}
		Out.Addresses = Layout.Addresses;
		Out.Yards = Layout.Yards;
		Out.FilledStreets = Layout.Filled;
		Out.FilledAreas = Layout.FilledAreas;
		TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides ? Overrides->LotsById() : TMap<FDreamCityId, const FDreamCityLotOverride*>();
		TMap<FDreamCityId, const FDreamCityInstanceOverride*> InstanceOverrides = Overrides ? Overrides->InstancesById() : TMap<FDreamCityId, const FDreamCityInstanceOverride*>();
		// An override whose lot or piece is gone applies to the one it follows (FDreamCityBuiltCity::Followed) as that one's own:
		// a piece's under the identity it follows, so that growing the lot again at run time finds it.
		TArray<FDreamCityInstanceOverride> FollowingPieces;
		FollowingPieces.Reserve(Built.Followed.Num());
		for (const TPair<FDreamCityId, FDreamCityId>& Follows : Built.Followed)
		{
			if (const FDreamCityLotOverride* Lot = LotOverrides.FindRef(Follows.Key))
			{
				LotOverrides.Add(Follows.Value, Lot);
			}
			else if (const FDreamCityInstanceOverride* Piece = InstanceOverrides.FindRef(Follows.Key))
			{
				FDreamCityInstanceOverride& Following = FollowingPieces.Add_GetRef(*Piece);
				Following.Instance = Follows.Value;
				InstanceOverrides.Add(Follows.Value, &Following);
			}
		}
		Out.Followed = Built.Followed;

		// The ground and the streets.
		Out.Surfaces.Reset();
		Out.Instances.Reset();
		Out.StreetPieces.Reset();
		Out.Detached.Reset();
		Out.Cuts.Reset();
		Out.MadePieces.Reset();
		DreamCity::BakeStreets(Layout, Out.Surfaces, Baked, &Out.Cuts);
		Lap(TEXT("streets"));
		// A kind the city gives a material of its own: its texture coordinates, drawn in metres, in repeats of the
		// material's tile.
		const auto GiveCityMaterial = [&City](FDreamCitySurfaceMesh& Surface)
		{
			const FName Kind(StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)));
			if (const FDreamCityStreetMaterial* Street = City.Definition.StreetMaterials.Find(Kind))
			{
				Surface.Material = Street->Material;
				for (FVector2f& UV : Surface.UVs)
				{
					UV *= static_cast<float>(100.0 / Street->Tile);
				}
			}
		};
		for (FDreamCitySurfaceMesh& Surface : Out.Surfaces)
		{
			GiveCityMaterial(Surface);
		}
		if (Built.bOnGround && !Built.Layout.Ground.IsSet())
		{
			// The ground the city stands on is its blocks' land; ground the .dct gives is drawn with the city.
			Out.Surfaces.RemoveAll([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
		}

		// Every lot's building: into the city's own surfaces and pieces, or, let go of, into a lot of its own.
		const int32 Count = FMath::Min(Built.Buildings.Num(), Layout.Lots.Num());
		TArray<int32> TargetOf;
		TargetOf.Init(INDEX_NONE, Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLotOverride* const* Override = LotOverrides.Find(Layout.Lots[Index].Id);
			if (Override && (*Override)->bDetached)
			{
				TargetOf[Index] = Out.Detached.Num();
				Out.Detached.AddDefaulted_GetRef().Lot = Layout.Lots[Index].Id;
			}
		}
		FDreamCityBuildingTarget Whole(Out.Surfaces, Out.Instances);
		if (Baked)
		{
			Whole.ExpectedPieces = Baked->PiecesPerGroup;
		}
		TArray<FDreamCityBuildingTarget> Apart;
		for (FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Apart.Emplace(Detached.Surfaces, Detached.Instances);
		}

		// The kit pieces: a mesh turned into its scope's axes, or a box the size of its slot, then moved by hand. A lot made
		// for the cache notes the meshes it asks about, once each, to be taken again only while they are as they were.
		TMap<FString, FMeshAnswer> Known;
		TArray<TPair<FString, bool>>* Asking = nullptr;
		int32 AskedBy = INDEX_NONE;
		const auto Exists = [&Known, &MeshExists, &Asking, &AskedBy](const FString& Mesh)
		{
			FMeshAnswer* Found = Known.Find(Mesh);
			if (!Found)
			{
				Found = &Known.Add(Mesh, FMeshAnswer{ MeshExists(Mesh), INDEX_NONE });
			}
			if (Asking && Found->AskedBy != AskedBy)
			{
				Found->AskedBy = AskedBy;
				Asking->Emplace(Mesh, Found->bExists);
			}
			return Found->bExists;
		};
		const auto OverrideOf = [&InstanceOverrides](const FDreamCityId& Instance)
		{
			const FDreamCityInstanceOverride* const* Found = InstanceOverrides.Find(Instance);
			return Found ? *Found : nullptr;
		};
		// The material a polygon without one is drawn in, found once for every lot of the bake.
		TMap<FString, FString> FirstMaterials;
		const auto FirstMaterial = [&FirstMaterials](const FString& Mesh) -> const FString&
		{
			const FString* Found = FirstMaterials.Find(Mesh);
			return Found ? *Found : FirstMaterials.Add(Mesh, DreamCity::FirstMaterialOf(Mesh));
		};
		// What a mesh a piece is bent or cut from is, read once for every lot of the bake.
		TMap<FString, FString> Sources;
		const auto SourceOf = [&Sources](const FString& Mesh) -> const FString&
		{
			const FString* Found = Sources.Find(Mesh);
			return Found ? *Found : Sources.Add(Mesh, DreamCityBakeSource::SourceOf(Mesh));
		};

		TArray<const FDreamCityKit*> Kits;
		Kits.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Kits[Index] = KitOf(City, Layout.Lots[Index]);
		}
		Out.StoryPieces = DreamCityBakePrivate::StoryPiecesOf(Layout, Built, Kits, Out.Anchors);
		// The brands its shops are of: its brands table's, what their signs say.
		const TArray<FDreamCityBrand> Brands = BrandsOf(City);
		// The pictures its faces show: its adverts tables', in the order it names them, those of its own brands table alone.
		const TArray<FDreamCityAdverts> AdvertTables = AdvertsOf(City, Brands);
		const uint64 AdvertsPrint = AdvertsFingerprint(AdvertTables, Brands);
		// What the plate by each door with an address says.
		TArray<FDreamCityDoorPlate> Plates = DreamCity::Addresses::PlatesOf(Layout.Connections, Layout.Addresses, Layout.NamedStreets);
		// The words the signs are written with: the city's, and each district's that gives its own.
		TArray<FDreamCitySignWords> SignWords = SignWordsOf(City, Layout);
		const auto WordsOf = [&SignWords](const FDreamCityLot& Lot) { return DreamCity::SignWordsFor(SignWords, Lot); };
		// The words its signs and ads write that its atlas of words has: written as quads of their cells; and what the atlas is
		// drawn from, for the lots that write any.
		const TConstArrayView<FDreamCityWordCell> Cells = Built.Words.Cells;
		// And its words along a line as the engine shaped them, which its signs write by, quads and triangles alike.
		const TConstArrayView<FDreamCityShapedLine> Shaped = Built.Words.Shaped;
		// And the city's own children of the materials they are drawn in, beside its asset, which read its atlas: none for an
		// asset in no package of its own.
		const UPackage* Owner = Out.GetOutermost();
		const TArray<FDreamCityWordMaterial> WordMaterials = Cells.IsEmpty() || !Owner || Owner == GetTransientPackage() ? TArray<FDreamCityWordMaterial>()
			: DreamCity::Words::MaterialsOf(Owner->GetName(), Built.WordMaterials);
		uint64 WordsPrint = Cells.IsEmpty() ? 0 : DreamCity::Words::Fingerprint(Cells, Shaped);
		for (const FDreamCityShapedLine& Line : Shaped)
		{
			const FTCHARToUTF8 Utf8(*(Line.Text + TEXT('|') + Line.Font));
			WordsPrint = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), WordsPrint);
			for (const FDreamCityShapedGlyph& Glyph : Line.Glyphs)
			{
				const int32 Values[] = { Glyph.Glyph, Glyph.bFallback ? 1 : 0 };
				WordsPrint = CityHash64WithSeed(reinterpret_cast<const char*>(Values), sizeof(Values), WordsPrint);
				WordsPrint = CityHash64WithSeed(reinterpret_cast<const char*>(&Glyph.At), sizeof(Glyph.At), WordsPrint);
			}
			WordsPrint = CityHash64WithSeed(reinterpret_cast<const char*>(&Line.Advance), sizeof(Line.Advance), WordsPrint);
		}
		for (const FDreamCityWordMaterial& Each : WordMaterials)
		{
			const FTCHARToUTF8 Utf8(*(Each.Material + TEXT('|') + Each.Words));
			WordsPrint = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), WordsPrint);
		}
		// Its plates' characters in their atlas, and the city's own children of what they are drawn in, which read it: none for
		// an asset in no package of its own, its plates written as triangles.
		const TArray<FDreamCityWordMaterial> PlateMaterials = !Owner || Owner == GetTransientPackage() ? TArray<FDreamCityWordMaterial>()
			: DreamCity::Words::PlateMaterialsOf(Owner->GetName(), Built.PlateMaterials);
		const TConstArrayView<FDreamCityPlateGlyph> PlateGlyphs = PlateMaterials.IsEmpty() ? TConstArrayView<FDreamCityPlateGlyph>() : TConstArrayView<FDreamCityPlateGlyph>(Built.Plates.Glyphs);
		uint64 PlatesPrint = PlateGlyphs.IsEmpty() ? 0 : DreamCity::Words::PlateFingerprint(PlateGlyphs);
		for (const FDreamCityWordMaterial& Each : PlateMaterials)
		{
			const FTCHARToUTF8 Utf8(*(Each.Material + TEXT('|') + Each.Words));
			PlatesPrint = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), PlatesPrint);
		}
		const DreamCity::FDreamCityPlates PlatesOfCity{ Plates, PlateGlyphs, PlateMaterials };
		// Its raised words made into meshes beside it -- none for an asset in no package of its own -- those with one what its
		// raised signs stand their letters up with; and what they are, for the lots that raise their signs.
		TArray<FDreamCityRaisedWord> RaisedWords = Built.RaisedWords;
		KeepRaisedWords(Out, RaisedWords, Shaped, DreamCity::RaisedLettersMaterial);
		RaisedWords.RemoveAll([](const FDreamCityRaisedWord& Word) { return Word.Mesh.IsEmpty(); });
		uint64 RaisedPrint = 0;
		for (const FDreamCityRaisedWord& Word : RaisedWords)
		{
			const FTCHARToUTF8 Utf8(*FString::Printf(TEXT("%s|%s|%d|%g|%d|%g|%s"), *Word.Text, *Word.Font, Word.bUpright ? 1 : 0, Word.BevelEm, Word.Steps, Word.BevelDepth, *Word.Mesh));
			RaisedPrint = CityHash64WithSeed(Utf8.Get(), Utf8.Length(), RaisedPrint);
		}
		// And the face and the colour its signs are written in where a district or the city says -- none where nothing does --
		// and whether they stand their letters up, with what.
		const FString DefaultFace = DreamCity::Lettering::DefaultFont();
		// And the hours its shop keeps, for its signs' raised letters (Life.md, Windows and signs).
		FDreamCityExpansion Hours;
		Hours.KeepHours(Built.Shops);
		const auto StyleOf = [&SignWords, &DefaultFace, &RaisedWords, &Hours](const FDreamCityLot& Lot)
		{
			const FString Font = DreamCity::SignFontFor(SignWords, Lot);
			return DreamCity::FDreamCitySignStyle{ Font == DefaultFace ? FString() : Font, DreamCity::SignInkFor(SignWords, Lot), DreamCity::RaisesSigns(SignWords, Lot),
				RaisedWords, Hours.HoursOf(Lot.Id) };
		};
		FString SignsMissing;
		// The lots of a city baked again and again mostly come out as they did: what baking each one reads is boiled down
		// to a fingerprint, and a lot with the fingerprint it had is taken as it was.
		TArray<uint64> Fingerprints;
		if (Baked)
		{
			TMap<const FDreamCityKit*, uint64> KitFingerprints;
			for (const FDreamCityKit* Kit : Kits)
			{
				if (Kit && !KitFingerprints.Contains(Kit))
				{
					KitFingerprints.Add(Kit, KitFingerprint(*Kit));
				}
			}
			Fingerprints.SetNumUninitialized(Count);
			ParallelFor(Count, [&Built, &Layout, &Kits, &KitFingerprints, &InstanceOverrides, &Fingerprints, &WordsOf, &StyleOf, &Brands, &Plates, &SignWords, AdvertsPrint, WordsPrint,
				PlatesPrint, RaisedPrint](const int32 Index)
			{
				const uint64* Kit = Kits[Index] ? KitFingerprints.Find(Kits[Index]) : nullptr;
				Fingerprints[Index] = LotFingerprint(Layout.Lots[Index], Built.Buildings[Index], Kit ? *Kit : 0, InstanceOverrides, WordsOf(Layout.Lots[Index]),
					StyleOf(Layout.Lots[Index]), DreamCity::Brands::BrandOf(Layout.Lots[Index], Brands), AdvertsPrint, WordsPrint, Plates, PlatesPrint,
					DreamCity::RaisesSigns(SignWords, Layout.Lots[Index]), RaisedPrint);
			});
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			FDreamCityBuildingTarget& Target = TargetOf[Index] == INDEX_NONE ? Whole : Apart[TargetOf[Index]];
			if (!Baked)
			{
				AddLot(Lot, Built.Buildings[Index], Kits[Index], OverrideOf, Exists, Target, Out.MadePieces, WordsOf(Lot), StyleOf(Lot), Brands, AdvertTables, Cells, Shaped, WordMaterials, PlatesOfCity,
					SignsMissing);
				continue;
			}

			// Taken from the cache when its lot reads what it read, else made apart, into a target of its own.
			FDreamCityBakeCache::FLot* Entry = Baked->Lots.Find(Lot.Id);
			if (Entry && Entry->Fingerprint == Fingerprints[Index] && AsBefore(*Entry, Exists, FirstMaterial, SourceOf))
			{
				++Baked->LotsKept;
			}
			else
			{
				FDreamCityBakeCache::FLot Made;
				Made.Fingerprint = Fingerprints[Index];
				for (const FDreamCityGrammarPolygon& Polygon : Built.Buildings[Index].Polygons)
				{
					if (Polygon.Material.IsNone() && !Polygon.Mesh.IsEmpty() && !Made.FirstMaterials.ContainsByPredicate([&Polygon](const TPair<FString, FString>& Each) { return Each.Key == Polygon.Mesh; }))
					{
						Made.FirstMaterials.Emplace(Polygon.Mesh, FirstMaterial(Polygon.Mesh));
					}
				}
				FDreamCityBuildingTarget Alone(Made.Surfaces, Made.Groups);
				Alone.KnownMaterials = &FirstMaterials;
				Asking = &Made.Meshes;
				AskedBy = Index;
				TArray<FString> MadeOf;
				AddLot(Lot, Built.Buildings[Index], Kits[Index], OverrideOf, Exists, Alone, Made.Made, WordsOf(Lot), StyleOf(Lot), Brands, AdvertTables, Cells, Shaped, WordMaterials, PlatesOfCity,
					SignsMissing, &MadeOf);
				Asking = nullptr;
				++Baked->LotsMade;
				// What it drew of a mesh's triangles depended on what the mesh holds, which no fingerprint of the lot says: it
				// is kept with what the mesh was as it read it.
				for (const FString& Mesh : MadeOf)
				{
					Made.Sources.Emplace(Mesh, SourceOf(Mesh));
				}
				Entry = &Baked->Lots.Add(Lot.Id, MoveTemp(Made));
			}
			Entry->Bake = Baked->Bake;
			Target.Append(Entry->Surfaces, Entry->Groups);
			Out.MadePieces.Append(Entry->Made);
		}

		Lap(TEXT("lots"));
		if (Baked)
		{
			Baked->PiecesPerGroup = Whole.PiecesPerGroup();
		}
		// Its buildings' masses as its far view draws them (Far.md): as their grammars left them, else -- a landmark of meshes,
		// a lot laid by hand -- round their pieces. Their cells are the cell bake's to say, of the size it bakes.
		{
			TArray<FDreamCityFarMass> Masses;
			TSet<FDreamCityId> Kept;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (!Built.Buildings[Index].Masses.IsEmpty())
				{
					DreamCity::Far::AddMassesOf(Layout.Lots[Index].Id, Built.Buildings[Index].Masses, Masses);
					Kept.Add(Layout.Lots[Index].Id);
				}
			}
			TArray<FBox> MeshBoxes;
			TMap<FString, FBox> Read;
			for (const FDreamCityInstanceGroup& Group : Out.Instances)
			{
				FBox* MeshBox = Read.Find(Group.Mesh);
				if (!MeshBox)
				{
					const UStaticMesh* Mesh = Group.Mesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *Group.Mesh);
					MeshBox = &Read.Add(Group.Mesh, Mesh ? Mesh->GetBoundingBox() : FBox(ForceInit));
				}
				MeshBoxes.Add(*MeshBox);
			}
			int32 RoundPieces = 0;
			FDreamCityId FirstRound;
			for (FDreamCityFarMass& Round : DreamCity::Far::MassesRoundPieces(Out, MeshBoxes, 0.0))
			{
				if (!Kept.Contains(Round.Lot))
				{
					FirstRound = RoundPieces++ == 0 ? Round.Lot : FirstRound;
					Masses.Add(MoveTemp(Round));
				}
			}
			Algo::StableSortBy(Masses, &FDreamCityFarMass::Lot);
			// Their facades, from their buildings' windows (Far.md, Its facades): each where its grammar laid it, as its light is
			// of.
			TMap<FDreamCityId, FVector> Laid;
			for (const FDreamCityGrammarOutput& Building : Built.Buildings)
			{
				for (const FDreamCityGrammarInstance& Instance : Building.Instances)
				{
					if (Instance.Light.X >= 0.5f)
					{
						Laid.Add(Instance.Instance, Instance.Transform.GetLocation());
					}
				}
			}
			// Each window's mesh's glass, as its group draws it (DreamCityBakePrivate::GlassOf).
			TArray<TArray<FVector3f>> GroupGlass;
			GroupGlass.SetNum(Out.Instances.Num());
			TMap<FString, TArray<FVector3f>> GlassKnown;
			TArray<DreamCity::Far::FFarWindow> Windows;
			for (int32 GroupIndex = 0; GroupIndex < Out.Instances.Num(); ++GroupIndex)
			{
				const FDreamCityInstanceGroup& Group = Out.Instances[GroupIndex];
				if (!Group.Lights.IsEmpty() && !Group.Mesh.IsEmpty())
				{
					const FString Key = Group.Mesh + TEXT("|") + FString::Join(Group.Materials, TEXT("|"));
					if (const TArray<FVector3f>* Seen = GlassKnown.Find(Key))
					{
						GroupGlass[GroupIndex] = *Seen;
					}
					else
					{
						GroupGlass[GroupIndex] = GlassKnown.Add(Key, DreamCityBakePrivate::GlassOf(Group.Mesh, Group.Materials));
					}
				}
				for (int32 Piece = 0; Piece < Group.Lights.Num() && Piece < Group.Transforms.Num() && Piece < Group.Lots.Num(); ++Piece)
				{
					if (Group.Lights[Piece].X < 0.5f)
					{
						continue;
					}
					DreamCity::Far::FFarWindow& Window = Windows.AddDefaulted_GetRef();
					Window.Lot = Group.Lots[Piece];
					Window.Transform = Group.Transforms[Piece];
					const FVector* Origin = Group.Instances.IsValidIndex(Piece) ? Laid.Find(Group.Instances[Piece]) : nullptr;
					Window.Origin = Origin ? *Origin : Window.Transform.GetLocation();
					Window.Mesh = MeshBoxes[GroupIndex];
					Window.Glass = GroupGlass[GroupIndex];
					Window.Light = Group.Lights[Piece];
					Window.Rise = Group.Grimes.IsValidIndex(Piece) ? Group.Grimes[Piece].Y : 0.0f;
				}
			}
			DreamCity::Far::SetFacades(Masses, Windows, Out.FarStoreys, Out.FarCards);
			Out.FarMasses = MoveTemp(Masses);
			Out.FarMassCellSize = 0.0;
			if (RoundPieces > 0)
			{
				UE_LOG(LogDreamCity, Display, TEXT("DCF1009: %d buildings of %s were built of no mass their grammars kept, the first lot %s: the far view draws each round its pieces"),
					RoundPieces, *Out.City, *FirstRound.ToString());
			}
		}
		Out.MadePieces.Sort([](const FDreamCityMadePiece& A, const FDreamCityMadePiece& B) { return A.Instance < B.Instance; });
		// The places people and vehicles go to: what each lot's grammar marked, and the doors of those that marked none. What is
		// marked for someone to use is kept apart, with how the city's pieces are used (BakeInteraction).
		Out.Points.Reset();
		TArray<FMarkedUse> MarkedUses;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityLot& Lot = Layout.Lots[Index];
			bool bDoor = false;
			// An ad's face keeps the picture it shows, as its building drew it.
			const TArray<FDreamCityAdPick> Picks = AdvertTables.IsEmpty() ? TArray<FDreamCityAdPick>()
				: DreamCity::Adverts::Choose(Built.Buildings[Index].Points, DreamCity::Brands::BrandOf(Lot, Brands), AdvertTables, Brands);
			for (int32 Marking = 0; Marking < Built.Buildings[Index].Points.Num(); ++Marking)
			{
				const FDreamCityGrammarPoint& Marked = Built.Buildings[Index].Points[Marking];
				// A sign's face is no place to go to: words are written on it; nor is a door's number plate.
				if (Marked.Tags.Contains(DreamCity::Grammar::SignTag) || Marked.Tags.Contains(DreamCity::Grammar::NumberTag))
				{
					continue;
				}
				if (IsUsed(Marked))
				{
					MarkedUses.Add(FMarkedUse{ &Marked, Lot.Id });
					continue;
				}
				FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Marked));
				Point.Lot = Lot.Id;
				if (Picks.IsValidIndex(Marking) && Picks[Marking].IsSet())
				{
					Point.AdTable = Picks[Marking].Table;
					Point.Ad = Picks[Marking].Ad;
					Point.AdVersion = Picks[Marking].Version;
				}
				bDoor |= Point.HasTag(DreamCity::PointTags::Door) || Point.HasTag(DreamCity::PointTags::Entry);
			}
			if (!bDoor)
			{
				MakeDoors(Lot, Out.Points);
			}
		}
		// And the doors the bridges between buildings come to, a floor up or more.
		DreamCity::SkybridgeDoors(Layout.Skybridges, Out.Points);
		// And where people wait at each stop of the bus and tram lines, facing the road.
		for (const FDreamCityLine& Line : Layout.Traffic.Lines)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				FDreamCityPoint& Point = Out.Points.AddDefaulted_GetRef();
				Point.Id = Stop.Id;
				Point.Tags = { DreamCity::PointTags::Stop };
				Point.Location = Stop.Waiting;
				const FVector2D Facing = FVector2D(Stop.Kerb - Stop.Waiting).GetSafeNormal();
				Point.Forward = Facing.IsNearlyZero() ? FVector(-Stop.Direction.Y, Stop.Direction.X, 0.0).GetSafeNormal() : FVector(Facing, 0.0);
				Point.Road = Layout.Traffic.Lanes.IsValidIndex(Stop.Lane) ? Layout.Traffic.Lanes[Stop.Lane].SubEdge : FDreamCityId();
				Point.bMade = true;
			}
		}
		// The stations' fare gates, as their halls' buildings marked them; and where a city with regions shuts its stations,
		// each row of gates -- its flaps -- or, where a station has none, the foot of each of its ways out.
		DreamCity::StationGates(Out.Transit, Out.Points);
		if (!Out.Regions.IsEmpty())
		{
			TMap<FDreamCityId, int32> LotIndex;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				LotIndex.Add(Layout.Lots[Index].Id, Index);
			}
			static const FName FlapSlot(TEXT("FareGateFlap"));
			DreamCity::Regions::StationBlockades(Out.Transit, Out.Regions, [&](const FDreamCityStationGate& Gate)
			{
				TArray<FDreamCityId> Flaps;
				const int32* Index = LotIndex.Find(Gate.Lot);
				if (!Index || !Built.Buildings.IsValidIndex(*Index))
				{
					return Flaps;
				}
				FDreamCityId Nearest;
				double Least = 100.0;
				for (const FDreamCityGrammarInstance& Instance : Built.Buildings[*Index].Instances)
				{
					const double Distance = FVector2D::Distance(FVector2D(Instance.Transform.GetLocation()), FVector2D(Gate.Location));
					if (Instance.Slot == FlapSlot && Distance < Least)
					{
						Least = Distance;
						Nearest = Instance.Instance;
					}
				}
				if (Nearest.IsValid())
				{
					Flaps.Add(Nearest);
				}
				return Flaps;
			}, Out.Blockades);
		}

		Lap(TEXT("places"));
		// What the street profiles placed along the roads, placed as the lots' pieces are and gathered apart from them,
		// each under its road; hands do not change them. A piece bent along its road is surface of its own kind, which
		// goes in with the city's: a city grown at run time grows its buildings again, and draws the streets as baked.
		TArray<FDreamCitySurfaceMesh> StreetSurfaces;
		FDreamCityBuildingTarget Streets(StreetSurfaces, Out.StreetPieces, EDreamCitySurfaceKind::StreetPiece);
		// The name plates' words: the title of the road each face is kept with, written on it; and the stop signs', the city's
		// stop word.
		FDreamCitySurfaceMesh Lettering;
		Lettering.Kind = EDreamCitySurfaceKind::Lettering;
		const FString Font = DreamCity::Lettering::DefaultFont();
		FString Missing;
		bool bFontRead = true;
		// What direction signs call the districts and the landmarks that have titles.
		TMap<FDreamCityId, FString> Titles;
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			if (!District.Title.IsEmpty())
			{
				Titles.Add(DreamCity::DistrictId(Layout.City, District.Name), District.Title);
			}
		}
		for (const FDreamCityLandmark& Landmark : City.Definition.Landmarks)
		{
			if (!Landmark.Title.IsEmpty())
			{
				Titles.Add(DreamCity::LandmarkId(Layout.City, Landmark.Name), Landmark.Title);
			}
		}
		const FDreamCityWaysOutReading WaysReading(Layout, Titles);
		double PlaceSeconds = 0.0;
		double BendSeconds = 0.0;
		double WaysSeconds = 0.0;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			// The open ground's, below.
			if (Street.IsGround())
			{
				continue;
			}
			const FDreamCityGrammarIR* Profile = City.Grammars.Find(Street.Profile);
			const FDreamCityKit* Kit = Profile ? City.Kits.Find(Profile->Kit) : nullptr;
			// A bridge's under the street it crosses, or itself where it crosses none.
			const FDreamCitySkybridge* Bridge = Street.IsBridge() ? &Layout.Skybridges[Street.Bridge] : nullptr;
			const FDreamCityId Road = !Bridge ? Layout.Network.SubEdges[Street.SubEdge].Id : Bridge->Road.IsValid() ? Bridge->Road : Bridge->Id;
			// The pictures its ads' faces show, of no lot's brand.
			const TArray<FDreamCityAdPick> Picks = AdvertTables.IsEmpty() ? TArray<FDreamCityAdPick>() : DreamCity::Adverts::Choose(Street.Output.Points, nullptr, AdvertTables, Brands);
			// A corner's points each by the road whose end it stands nearer, and its junction: a traffic light shows that road's
			// light at that junction.
			for (int32 Index = 0; Index < Street.Output.Points.Num(); ++Index)
			{
				// Where a wire hangs is no place to go to: the wires are hung below.
				const FDreamCityGrammarPoint& Marked = Street.Output.Points[Index];
				if (Marked.Tags.Contains(DreamCity::PointTags::Wire))
				{
					continue;
				}
				// Nor is a name plate's face: the road's title is written on it, where the road has one.
				if (Marked.Tags.Contains(DreamCity::PointTags::Name))
				{
					const int32 SubEdge = Street.PointRoads.IsValidIndex(Index) ? Street.PointRoads[Index] : Bridge ? INDEX_NONE : Street.SubEdge;
					const int32 Parent = Layout.Network.SubEdges.IsValidIndex(SubEdge) ? Layout.Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
					const FString* Title = Layout.Network.ParentEdges.IsValidIndex(Parent) ? &Layout.Network.ParentEdges[Parent].Title : nullptr;
					if (Title && !Title->IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, *Title, Face.Location, Face.Forward, DreamCity::Lettering::NameHeight,
							DreamCity::Lettering::NameWidth, DreamCity::Lettering::NameLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				// Nor is a stop sign's plate: its line's title is written on it.
				if (Marked.Tags.Contains(DreamCity::PointTags::Title))
				{
					const FString* Title = Street.IsStop() && Layout.Traffic.Lines.IsValidIndex(Street.Line) ? &Layout.Traffic.Lines[Street.Line].Title : nullptr;
					if (Title && !Title->IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, *Title, Face.Location, Face.Forward, DreamCity::Lettering::SignHeight,
							DreamCity::Lettering::SignWidth, DreamCity::Lettering::SignLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				// Nor is a stop sign's timetable: its line's title and stops are written on it, the stop it stands at marked.
				if (Marked.Tags.Contains(DreamCity::PointTags::Timetable))
				{
					const FDreamCityLine* Line = Street.IsStop() && Layout.Traffic.Lines.IsValidIndex(Street.Line) ? &Layout.Traffic.Lines[Street.Line] : nullptr;
					if (Line && bFontRead && Marked.Size.X > 0.0 && Marked.Size.Y > 0.0)
					{
						TArray<FString> Stops;
						for (const FDreamCityLineStop& Each : Line->Stops)
						{
							Stops.Add(Each.Title.IsEmpty() ? Each.Name.ToString() : Each.Title);
						}
						TArray<FVector2D> Flat;
						bFontRead = DreamCity::Lettering::ShapeTimetable(Line->Title, Stops, Street.Stop, Font, Marked.Size.X, Marked.Size.Y, Flat, &Missing);
						TArray<FVector> Corners;
						TArray<FVector2D> UVs;
						const FDreamCityPoint Face = PointOf(Marked);
						if (DreamCity::Lettering::Stand(Flat, Face.Location, Face.Forward, DreamCity::Lettering::SignWordsLift, Corners, UVs))
						{
							Lettering.AddWeldedTriangles(Corners, UVs);
						}
					}
					continue;
				}
				// Nor is a direction sign's face: which way leads where is drawn on it, for the traffic coming in by its road.
				if (Marked.Tags.Contains(DreamCity::Grammar::DirectionsTag))
				{
					const int32 Arriving = Street.PointRoads.IsValidIndex(Index) ? Street.PointRoads[Index] : Street.SubEdge;
					if (Street.IsCorner() && bFontRead && Marked.Size.X > 0.0 && Marked.Size.Y > 0.0)
					{
						const double Finding = FPlatformTime::Seconds();
						const FDreamCityDirections Ways = DreamCity::Directions::WaysOut(WaysReading, Street.Node, Arriving);
						WaysSeconds += FPlatformTime::Seconds() - Finding;
						TArray<FVector2D> Flat;
						bFontRead = DreamCity::Directions::ShapeSign(Ways, Marked.Size.X, Marked.Size.Y, Font, Flat, &Missing);
						TArray<FVector> Corners;
						TArray<FVector2D> UVs;
						const FDreamCityPoint Face = PointOf(Marked);
						if (DreamCity::Lettering::Stand(Flat, Face.Location, Face.Forward, DreamCity::Lettering::NameLift, Corners, UVs))
						{
							Lettering.AddWeldedTriangles(Corners, UVs);
						}
					}
					continue;
				}
				if (Marked.Tags.Contains(DreamCity::PointTags::Word))
				{
					const FString& Word = City.Definition.StopWord;
					if (!Word.IsEmpty() && bFontRead)
					{
						const FDreamCityPoint Face = PointOf(Marked);
						bFontRead = DreamCity::Lettering::AddLettering(Lettering, Word, Face.Location, Face.Forward, DreamCity::Lettering::SignHeight,
							DreamCity::Lettering::SignWidth, DreamCity::Lettering::SignLift, Font, &Missing) || FVector(Face.Forward.X, Face.Forward.Y, 0.0).IsNearlyZero();
					}
					continue;
				}
				// Nor is a sign's face: words are written on it, below.
				if (Marked.Tags.Contains(DreamCity::Grammar::SignTag))
				{
					continue;
				}
				const FDreamCityId PointRoad = Street.PointRoads.IsValidIndex(Index) ? Layout.Network.SubEdges[Street.PointRoads[Index]].Id : Road;
				// What is marked for someone to use is kept apart, with how the pieces are used.
				if (IsUsed(Marked))
				{
					MarkedUses.Add(FMarkedUse{ &Marked, PointRoad });
					continue;
				}
				FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Street.Output.Points[Index]));
				Point.Road = PointRoad;
				Point.Junction = Street.IsCorner() ? Layout.Network.Nodes[Street.Node].Id : FDreamCityId();
				// An ad's face shows its picture, and keeps which.
				FDreamCityAdvert Advert;
				if (Picks.IsValidIndex(Index) && DreamCity::Adverts::Draw(Marked, Picks[Index], AdvertTables, Brands, Advert, &Missing, Cells, Shaped))
				{
					DreamCity::UseWordMaterials({}, MakeArrayView(&Advert, 1), WordMaterials);
					Streets.AddAdverts({ Advert });
					Point.AdTable = Picks[Index].Table;
					Point.Ad = Picks[Index].Ad;
					Point.AdVersion = Picks[Index].Version;
				}
			}
			// Its signs' words: each a sign of the lot of the door whose ground it stands on, else of no lot, in the words of the
			// district it stands by (DreamCity::LetterDressingSigns).
			TArray<FDreamCityLetters> Signs = DreamCity::LetterDressingSigns(Layout, Street, SignWords, Brands, &SignsMissing, Cells, Shaped);
			DreamCity::UseWordMaterials(Signs, {}, WordMaterials);
			Streets.AddLetters(Signs);
			const double Placing = FPlatformTime::Seconds();
			for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Street.Output.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Street.Output.Deforms))
			{
				if (Piece.Bend)
				{
					const double Bending = FPlatformTime::Seconds();
					const bool bBent = DeformPiece(Piece, Streets);
					BendSeconds += FPlatformTime::Seconds() - Bending;
					if (bBent)
					{
						continue;
					}
				}
				Streets.AddPiece(Piece, Road);
			}
			PlaceSeconds += FPlatformTime::Seconds() - Placing;
		}
		const FString PlaceNote = FString::Printf(TEXT("; placing the streets' pieces %.2f, of which bending %.2f; finding the ways out direction signs show %.2f"), PlaceSeconds, BendSeconds, WaysSeconds);
		Lap(TEXT("street pieces"));
		// The open ground dressed with the city's grammars (City.md, PlazaGrammar and ParkGrammar) as the city was built: each piece
		// of it a lot of its own, what it placed standing on its ground. Its polygons, then its places, then its pieces, each
		// under its lot.
		for (const FDreamCityDressedStreet& Ground : Built.Streets)
		{
			if (!Ground.IsGround())
			{
				continue;
			}
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Ground.Profile);
			const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
			for (const FDreamCityGrammarPolygon& Polygon : Ground.Output.Polygons)
			{
				Streets.AddPolygon(Polygon);
			}
			const TArray<FDreamCityAdPick> Picks = AdvertTables.IsEmpty() ? TArray<FDreamCityAdPick>() : DreamCity::Adverts::Choose(Ground.Output.Points, nullptr, AdvertTables, Brands);
			for (int32 Index = 0; Index < Ground.Output.Points.Num(); ++Index)
			{
				const FDreamCityGrammarPoint& Marked = Ground.Output.Points[Index];
				// A sign's face is no place to go to: words are written on it, below.
				if (Marked.Tags.Contains(DreamCity::Grammar::SignTag))
				{
					continue;
				}
				if (IsUsed(Marked))
				{
					MarkedUses.Add(FMarkedUse{ &Marked, Ground.Lot });
					continue;
				}
				FDreamCityPoint& Point = Out.Points.Add_GetRef(PointOf(Marked));
				// A light it marks -- a square's column -- is a street light's, over no shop's front: on no lot.
				Point.Lot = Point.HasTag(DreamCity::PointTags::Light) ? FDreamCityId() : Ground.Lot;
				FDreamCityAdvert Advert;
				if (Picks.IsValidIndex(Index) && DreamCity::Adverts::Draw(Marked, Picks[Index], AdvertTables, Brands, Advert, &Missing, Cells, Shaped))
				{
					DreamCity::UseWordMaterials({}, MakeArrayView(&Advert, 1), WordMaterials);
					Streets.AddAdverts({ Advert });
					Point.AdTable = Picks[Index].Table;
					Point.Ad = Picks[Index].Ad;
					Point.AdVersion = Picks[Index].Version;
				}
			}
			// Its signs' words, each a sign of the lot it is dressed as (DreamCity::LetterDressingSigns).
			TArray<FDreamCityLetters> Signs = DreamCity::LetterDressingSigns(Layout, Ground, SignWords, Brands, &SignsMissing, Cells, Shaped);
			DreamCity::UseWordMaterials(Signs, {}, WordMaterials);
			Streets.AddLetters(Signs);
			for (const FDreamCityPlacedPiece& Piece : DreamCity::PlacePieces(Ground.Output.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Ground.Output.Deforms))
			{
				Streets.AddPiece(Piece, Ground.Lot);
			}
		}
		Lap(TEXT("open ground"));
		// The blockades dressed with the city's profiles for their kinds (City.md, Regions): each laid across its way, every
		// piece it places one of its Pieces, under it. A Gate's row of fare gates holds their flaps already: as many ways through.
		{
			static const FDreamCityKit NoKit;
			for (FDreamCityBlockade& Blockade : Out.Blockades)
			{
				const int32 Kind = int32(Blockade.Kind);
				const FName Named = Kind < UE_ARRAY_COUNT(City.Definition.BlockadeProfiles) ? City.Definition.BlockadeProfiles[Kind] : NAME_None;
				const FDreamCityGrammarIR* Profile = Named.IsNone() ? nullptr : City.Grammars.Find(Named);
				FDreamCityStreetPiece Piece;
				if (!Profile || !Profile->bProfile || Profile->bCorner
					|| !DreamCity::Regions::BlockadePiece(Blockade, Blockade.Kind == EDreamCityBlockadeKind::Gate ? Blockade.Pieces.Num() : 0, Layout.SeedRoot, Piece))
				{
					continue;
				}
				const FDreamCityKit* Kit = City.Kits.Find(Profile->Kit);
				const FDreamCityGrammarOutput Dressed = DreamCity::DressStreet(Piece, *Profile, Kit ? *Kit : NoKit);
				for (const FDreamCityGrammarPolygon& Polygon : Dressed.Polygons)
				{
					Streets.AddPolygon(Polygon);
				}
				for (const FDreamCityPlacedPiece& Placed : DreamCity::PlacePieces(Dressed.Instances, Kit, [](const FDreamCityId&) { return nullptr; }, Exists, Dressed.Deforms))
				{
					Streets.AddPiece(Placed, Blockade.Id);
				}
				for (const FDreamCityGrammarInstance& Instance : Dressed.Instances)
				{
					Blockade.Pieces.AddUnique(Instance.Instance);
				}
			}
		}
		Lap(TEXT("blockades"));
		Out.Surfaces.Append(MoveTemp(StreetSurfaces));
		if (!bFontRead)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("No name plate or sign is lettered: the font %s cannot be read."), *Font);
		}
		Missing += SignsMissing;
		if (!Missing.IsEmpty())
		{
			UE_LOG(LogDreamCity, Warning, TEXT("The font %s has no glyph for some of the characters of the roads' titles, the stop word or the signs' words (%s): they are left as spaces."), *Font, *Missing.Left(64));
		}
		if (!Lettering.Indices.IsEmpty())
		{
			GiveCityMaterial(Lettering);
			Out.Surfaces.Add(MoveTemp(Lettering));
		}
		// The overhead wires the profiles hang, one point of a line to the next.
		const TArray<FDreamCityWire> Wires = DreamCity::HangWires(Layout, Built.Streets);
		if (!Wires.IsEmpty())
		{
			FDreamCitySurfaceMesh& Cables = Out.Surfaces.AddDefaulted_GetRef();
			Cables.Kind = EDreamCitySurfaceKind::Cable;
			for (const FDreamCityWire& Wire : Wires)
			{
				DreamCity::AddWire(Cables, Wire);
			}
			GiveCityMaterial(Cables);
		}
		// The word before the stop line of each lane whose road stops before the junction it comes to.
		{
			const FDreamCityJunctionRules Rules = DreamCity::JunctionRulesOf(Layout, City.Definition.Classes);
			TArray<int32> Stopping;
			for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
			{
				const FDreamCityLane& Each = Layout.Traffic.Lanes[Lane];
				if (Rules.Approaches.Contains(Each.ToNode) && Rules.ApproachOf(Each.ToNode, Each.FromNode) == EDreamCityApproach::Stop)
				{
					Stopping.Add(Lane);
				}
			}
			// And along each bus lane, the city's bus word.
			FDreamCitySurfaceMesh Words;
			Words.Kind = EDreamCitySurfaceKind::Marking;
			if (!Stopping.IsEmpty())
			{
				DreamCity::Arrows::AddStopWords(Words, Layout, Stopping, City.Definition.StopWord, DreamCity::Lettering::DefaultFont());
			}
			if (Layout.Traffic.Lanes.ContainsByPredicate([](const FDreamCityLane& Lane) { return Lane.bBus; }))
			{
				DreamCity::Arrows::AddBusWords(Words, Layout, City.Definition.BusWord, DreamCity::Lettering::DefaultFont());
			}
			if (!Words.Indices.IsEmpty())
			{
				GiveCityMaterial(Words);
				Out.Surfaces.Add(MoveTemp(Words));
			}
		}
		Lap(TEXT("words and wires"));
		// The paint laid on what it is painted on, each coat cut away under the coats over it.
		{
			const double Started = FPlatformTime::Seconds();
			const DreamCity::RoadPaint::FLaid Laid = DreamCity::RoadPaint::Lay(Out.Surfaces, Baked);
			UE_LOG(LogDreamCity, Display, TEXT("Laid the paint: %d triangles made %d; %d cut where they lie on the carriageway's, %d where a coat lies over them; %d squares kept, %d laid (%.1f s)"),
				Laid.Before, Laid.After, Laid.Draped, Laid.Covered, Baked ? Baked->PaintKept : 0, Baked ? Baked->PaintMade : 0, FPlatformTime::Seconds() - Started);
		}
		Lap(TEXT("paint"));
		// The rails of the tram lines, along the lanes and through the junctions their ways take.
		if (Layout.Traffic.Lines.ContainsByPredicate([](const FDreamCityLine& Line) { return Line.bTram; }))
		{
			FDreamCitySurfaceMesh Rails;
			Rails.Kind = EDreamCitySurfaceKind::Rail;
			DreamCity::Lines::AddTramRails(Rails, Layout);
			if (!Rails.Indices.IsEmpty())
			{
				GiveCityMaterial(Rails);
				Out.Surfaces.Add(MoveTemp(Rails));
			}
		}

		// What growing the lots again needs: the grammars and kits, the pieces hands changed, the meshes not found. The
		// street profiles, whose pieces are baked, and the kits only they name stay out.
		Out.Expansion = FDreamCityExpansion();
		TSet<FString> Named;
		TSet<FString> NamedByProfiles;
		for (const TPair<FName, FDreamCityGrammarIR>& Grammar : City.Grammars)
		{
			(Grammar.Value.bProfile ? NamedByProfiles : Named).Add(Grammar.Value.Kit.ToLower());
			// A names table names the city's streets as the city is built: nothing grown reads it.
			if (!Grammar.Value.bProfile && !Grammar.Value.bNames)
			{
				Out.Expansion.Grammars.Add(Grammar.Value);
			}
		}
		for (const TPair<FString, FDreamCityKit>& Kit : City.Kits)
		{
			const FString Name = Kit.Key.ToLower();
			if (Named.Contains(Name) || !NamedByProfiles.Contains(Name))
			{
				Out.Expansion.Kits.Add(Kit.Value);
			}
		}
		for (const TPair<FDreamCityId, const FDreamCityInstanceOverride*>& Piece : InstanceOverrides)
		{
			Out.Expansion.Pieces.Add(*Piece.Value);
		}
		for (const TPair<FString, FMeshAnswer>& Mesh : Known)
		{
			if (!Mesh.Value.bExists)
			{
				Out.Expansion.MissingMeshes.Add(Mesh.Key);
			}
		}
		Out.Expansion.SignWords = MoveTemp(SignWords);
		Out.Expansion.Brands = Brands;
		Out.Expansion.Adverts = AdvertTables;
		Out.Expansion.Words = Built.Words.Cells;
		Out.Expansion.WordMaterials = WordMaterials;
		Out.Expansion.Shaped = Built.Words.Shaped;
		Out.Expansion.Plates = Plates;
		Out.Expansion.PlateGlyphs = TArray<FDreamCityPlateGlyph>(PlateGlyphs);
		Out.Expansion.PlateMaterials = PlateMaterials;
		Out.Expansion.RaisedWords = RaisedWords;
		Out.Expansion.KeepHours(Built.Shops);
		// Its atlas of words beside it, drawn again where what it is drawn of changed, and its own children of the materials
		// its words are drawn in, reading it; and its atlas of plates and theirs.
		KeepWordAtlas(Out, Built.Words);
		KeepWordMaterials(Out);
		KeepPlateAtlas(Out, PlateGlyphs.IsEmpty() ? DreamCity::Words::FPlateAtlas() : Built.Plates);
		KeepPlateMaterials(Out);
		// And, baked into a package of its own, the words of its brands, its ads' texts and its names tables written for a
		// localization; and its own words, its streets' names and its places' titles.
		if (Owner && Owner != GetTransientPackage())
		{
			DreamCity::Loc::WriteLists(City);
			DreamCity::Loc::WriteCityList(City, Layout);
		}
		Out.Expansion.Sort();
		// A city that drops what no one can see (DropHidden): what the audit finds shut in a building or sunk under the ground
		// taken out of the lots' pieces and the dressing's, and kept by identity, so that a lot grown again lays none of it
		// (Project.md, Auditing a city). A lot let go of is the hands', and keeps all it has.
		if (City.Definition.bDropHidden)
		{
			FDreamCityAuditOptions Looking;
			Looking.CellSize = 0.0;
			const FDreamCityAudit Audit = DreamCity::Project::AuditCity(Out, Looking);
			TSet<FDreamCityId> Hidden;
			int32 Shut = 0;
			for (const FDreamCityAuditHidden& Each : Audit.Hidden)
			{
				if (Each.Source != EDreamCityAuditSource::Detached)
				{
					Hidden.Add(Each.Instance);
					Out.Expansion.Culled.Add(Each.Instance);
					Shut += Each.Why == EDreamCityAuditHiding::InBuilding ? 1 : 0;
				}
			}
			Out.Expansion.Culled.Sort();
			const int32 Dropped = DropPieces(Out.Instances, Hidden) + DropPieces(Out.StreetPieces, Hidden);
			UE_LOG(LogDreamCity, Display, TEXT("Dropped %d pieces no one can see: %d shut in buildings, %d sunk under the ground (%.2f s)"), Dropped, Shut, Hidden.Num() - Shut,
				Audit.Seconds);
		}
		// Where its trees stand, of the pieces it keeps; and where its ground's fallen leaves lie, a map a cell.
		AddTrees(City, Out);
		// How its pieces are used, of the pieces it keeps, and what was marked for someone to use.
		BakeInteraction(City, Built, Kits, MarkedUses, Out);
		Out.SetGroundLeaves(DreamCity::GroundLeaves::Make(Out.Surfaces, Out.Lots));
		UE_LOG(LogDreamCity, Display, TEXT("Mapped the ground's fallen leaves in %d cells"), Out.GroundLeaves.Num());
		Out.RebuildRuntimeAssets();

		Lap(TEXT("rails and what grows again"));
		// What was said, and how far it reaches.
		Out.Errors = 0;
		Out.Warnings = 0;
		for (const TArray<FDreamCityDiagnostic>* Diagnostics : { &City.Diagnostics, &Built.Diagnostics })
		{
			for (const FDreamCityDiagnostic& Diagnostic : *Diagnostics)
			{
				Out.Errors += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error ? 1 : 0;
				Out.Warnings += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning ? 1 : 0;
			}
		}
		Out.Bounds = FBox(ForceInit);
		const auto Reach = [&Out](TConstArrayView<FDreamCitySurfaceMesh> Surfaces, TConstArrayView<FDreamCityInstanceGroup> Groups)
		{
			for (const FDreamCitySurfaceMesh& Surface : Surfaces)
			{
				for (const FVector3f& Position : Surface.Positions)
				{
					Out.Bounds += FVector(Position);
				}
			}
			for (const FDreamCityInstanceGroup& Group : Groups)
			{
				for (const FTransform& Transform : Group.Transforms)
				{
					Out.Bounds += Transform.GetLocation();
				}
			}
		};
		Reach(Out.Surfaces, Out.Instances);
		Reach({}, Out.StreetPieces);
		for (const FDreamCityDetachedLot& Detached : Out.Detached)
		{
			Reach(Detached.Surfaces, Detached.Instances);
		}
		Lap(TEXT("bounds"));
		// Its ground as its far view draws it (Far.md): the topmost ground over the city, sampled; its raised lines left out, drawn as
		// they are (DreamCityFarResident.h).
		Out.FarGround = Out.Bounds.IsValid ? DreamCity::Far::GroundOf(Out.Surfaces, FBox2D(FVector2D(Out.Bounds.Min), FVector2D(Out.Bounds.Max)), DreamCity::Far::GroundStep,
			Out.Transit.Lines) : FDreamCityFarGround();
		Lap(TEXT("far ground"));
		// What it is to what grows and lies round it.
		Out.Environment = DreamCity::MakeEnvironment(Out);
		Lap(TEXT("environment"));
		UE_LOG(LogDreamCity, Display, TEXT("Baked in %.2f s: %s%s"), FPlatformTime::Seconds() - BakeStarted, *Laps, *PlaceNote);
		++Out.Revision;
		Out.MadeAt = UDreamCityData::LatestVersion();
	}
}
