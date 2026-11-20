// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDctPatch.h"
#include "DreamCityRoadEdits.h"
#include "UObject/Object.h"
#include "DreamCityRoadsEditing.generated.h"

class ADreamCityActor;
class FPrimitiveDrawInterface;
class FViewport;
class UDreamCityData;

// What the Dream City Roads mode does to a city, apart from how it draws and is clicked (DreamCityRoadsMode.h): reads what
// a city's roads are -- the network its last bake made, the roads its fills laid as kept, its edits and the roads its text
// draws -- works out the edit a drag makes, and writes the city's .dct, one step to undo. Nothing is kept in the level.

/**
 * A city's .dct as the Roads mode wrote it, for undo and redo: Text is what the file is to hold after each step, written
 * back when a step is undone or redone -- unless the file holds something else than what was last written there, changed
 * outside the editor since, which is not written over. One for each file, held for the session.
 */
UCLASS(Transient)
class UDreamCityRoadsText : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FString File;

	UPROPERTY()
	FString Text;

	/** What was last written to the file -- by a step, or by undoing or redoing one -- itself never undone. */
	FString Written;

	/** The file began with a byte order mark: it is written with one. */
	bool bMarked = false;

	/** The city made again when the file is written. */
	TWeakObjectPtr<ADreamCityActor> City;

	virtual void PostEditUndo() override;
};

namespace DreamCityEditor::Roads
{
	/** What the Roads mode reads of a city: the network and the roads its fills laid as its last bake made them, and what its
	 *  text says -- its edits, and the roads it draws with line(...), by name and point. */
	struct FIndex
	{
		TWeakObjectPtr<const UDreamCityData> Data;
		int32 Revision = INDEX_NONE;

		FString File;
		FString Text;
		FDreamCityDefinition Definition;

		/** Text hashed as it is read, to tell one reading of it from another (FHandlesFrom). */
		uint64 TextHash = 0;

		/** Of each road a fill laid, its record as kept (UDreamCityData::FilledStreets), by identity. */
		TMap<FDreamCityId, int32> Laid;

		/** The roads the text draws with line(...), by their parent edge's identity: each one's name and its points as written. */
		TMap<FDreamCityId, FString> Lines;
		TMap<FDreamCityId, TArray<FDreamCityDctLinePoint>> LinePoints;

		/** Why there is nothing to read, when there is not. */
		FString Error;

		bool IsValid() const
		{
			return Error.IsEmpty() && Data.IsValid();
		}
	};

	/** Reads Text, a city's .dct, and Data, what its last bake made of it, into an index. */
	bool Read(const FString& Text, const UDreamCityData& Data, FIndex& Out);

	/** Reads a city actor's .dct and asset; false, with Out.Error, where it has no asset yet or its file cannot be read. */
	bool Read(const ADreamCityActor& City, FIndex& Out);

	/** Whether a road of the network is one a fill laid, held or not. */
	bool IsLaid(const FDreamCityNetwork& Network, int32 SubEdge);

	/** Whether the city's asset holds no record of the roads its fills laid, though its network has some: made by a DreamCity
	 *  that kept none (UDreamCityData::KeepsFills), so none of them can be bent or taken out until it is made again. */
	bool HoldsNoFills(const FIndex& Index);

	/** Where the + of a road picked go on one of its sub-edges, to bend it there: halfway along each stretch of it between two
	 *  points 4 m apart or more; on a sub-edge with none, as a road drawn point by point close together has, halfway along
	 *  it -- unless it is shorter than 2 m. */
	TArray<FVector> BendAddPoints(const FDreamCitySubEdge& Edge);

	/** Whether a hand can move a junction with an edit: a road a fill laid reaches it. One where only roads the text draws meet
	 *  is moved in their lines instead (MovedLineJunction). */
	bool IsMovable(const FDreamCityNetwork& Network, int32 Node);

	/** The edit that moves junction Node of the network to To, in plan: the edit of it the text has, moved on as far again;
	 *  else one from where the network has it. */
	FDreamCityJunctionEdit MovedJunction(const FIndex& Index, int32 Node, const FVector2D& To);

	/**
	 * The edit that bends Road -- a road a fill laid -- through To: its bend Bend, where it is one of the edit's, moved there;
	 * else a bend added. Along it as kept, where To falls on it, and Left of it as far as To lies. False, with why, where the
	 * index has no such road as kept, or To falls within a metre of an end of it.
	 */
	bool BentRoad(const FIndex& Index, const FDreamCityId& Road, int32 Bend, const FVector2D& To, FDreamCityRoadEdit& Out, FString& OutWhy);

	/** The edit of Road with its bend Bend taken out; bEmpty where it was the last, and the edit is to go. */
	bool UnbentRoad(const FIndex& Index, const FDreamCityId& Road, int32 Bend, FDreamCityRoadEdit& Out, bool& bOutEmpty);

	/** The edit that takes Road, a road a fill laid, out: where its middle stands and the way it runs there. */
	bool RemovedRoad(const FIndex& Index, const FDreamCityId& Road, FDreamCityRoadEdit& Out);

	/** The edit of a road the text has, or null. */
	const FDreamCityRoadEdit* EditOf(const FIndex& Index, const FDreamCityId& Road);

	/** Where each bend of an edit puts its road, in plan: as kept, Along it, Left of it. */
	TArray<FVector2D> BendPoints(const FIndex& Index, const FDreamCityRoadEdit& Edit);

	/** The text with a junction where only roads the text draws meet moved to To in each of their lines: the point of each
	 *  that stands at it moved, else one added there. Refused, with why, where a road there is not drawn in the text. */
	FDreamCityDctEdit MovedLineJunction(const FIndex& Index, int32 Node, const FVector2D& To);

	/** What an edit is said to move, in words, for its note in the text. */
	FString NoteOf(const FIndex& Index, const FDreamCityJunctionEdit& Edit);
	FString NoteOf(const FIndex& Index, const FDreamCityRoadEdit& Edit);
	FString StreetNote();

	/** A name for a street added that the edits do not have yet: Lane1, Lane2, ... */
	FString NewStreetName(const FIndex& Index);

	/** The class a lane drawn is of: Chosen where the city has a class of that name; else its Local; else its narrowest, the
	 *  first of those declared; none where it has no classes. */
	FName LaneClassOf(const FDreamCityDefinition& Definition, FName Chosen);

	/**
	 * Writes City's .dct as NewText, one step to undo named What, and has the city made again. Refused, with why, bOutStale
	 * set, where the file's text is not what the city was last made from -- changed outside since: the city the mode works the
	 * edit out on is not that text's, so the edit is not written, and the city is to be made again first. Refused too where
	 * the file holds something else than what the mode read of it, or NewText is what it holds, or it cannot be written.
	 */
	bool Write(ADreamCityActor& City, const FString& Read, const FString& NewText, const FText& What, FString& OutWhy, bool* bOutStale = nullptr);

	/** Whether City's .dct holds other text than the city was last made from, and OutWhy that in words; never for a city
	 *  not made yet. */
	bool IsStale(const ADreamCityActor& City, FString* OutWhy = nullptr);

	/** How wide a line of the mode's is drawn for picking, in pixels: a road a few pixels wide is found near the cursor. */
	constexpr float PickWidth = 10.0f;

	/** A drag shorter than this either way, in pixels, is a click. */
	constexpr int32 LeastDrag = 3;

	/** Whether a press on a handle at From, the mouse now at To, is a drag: further than LeastDrag either way. The mode asks it
	 *  as the mouse moves and again where the button is let go -- a short or quick drag may bring no move the editor
	 *  captures before then. */
	bool IsDrag(const FIntPoint& From, const FIntPoint& To);

	/** What the mode says of a press on a handle let go at To short of a drag: a click, and nothing written. */
	FString ClickNote(const FIntPoint& From, const FIntPoint& To);

	/** What the mode's handles are drawn from, for picking as for the eye: the city as read -- its asset, how often it has been
	 *  made, its text -- the road picked, whose points and + are handles, and whether a handle is held, drawn where it is
	 *  dragged to. Not the view: a viewport's view moved, the engine draws its map of what lies under the cursor again itself. */
	struct FHandlesFrom
	{
		TWeakObjectPtr<const UDreamCityData> Data;
		int32 Revision = INDEX_NONE;
		uint64 Text = 0;
		bool bRead = false;
		FDreamCityId Picked;
		bool bHeld = false;

		bool operator==(const FHandlesFrom& Other) const;
	};

	FHandlesFrom HandlesFrom(const FIndex& Index, const FDreamCityId& Picked, bool bHeld);

	/**
	 * A viewport draws its map of what lies under each of its pixels (FViewport::GetHitProxy), which a click is found in, when
	 * first asked for it, and keeps it until it is invalidated -- as the engine does when the view moves, not when a mode's
	 * handles come, go or move: the + of a road just picked, or a junction put back where it stood, is not found under the
	 * cursor until the view moves. The mode shows each viewport here as it ticks, and its map is invalidated whenever its
	 * handles are drawn from something else than when it was shown last -- and the first time: drawn before then, it holds
	 * none of them.
	 */
	class FHitProxies
	{
	public:
		/** Invalidates Viewport's map, and its pixels, where Now is not what it was last seen with; true where it did. */
		bool See(FViewport& Viewport, const FHandlesFrom& Now);

		/** Forgets every viewport seen: the mode is left. */
		void Forget();

	private:
		/** By viewport, what its handles were drawn from when it was last seen. One opened where one closed stood is taken for
		 *  it, which does no harm: a viewport just opened draws its map when first asked anyway. */
		TMap<const FViewport*, FHandlesFrom> Seen;
	};

	/** A line of the mode's drawing, Pixels wide on the screen whatever the view, over what it is drawn on; PickWidth wide
	 *  when it is drawn for picking. */
	void DrawLine(FPrimitiveDrawInterface* PDI, const FVector& Start, const FVector& End, const FLinearColor& Colour, float Pixels);

	/** Where a handle at At is drawn: By nearer the viewer along the line it is seen on -- towards Eye in a perspective view,
	 *  back against Looking in an orthographic one -- so that it covers the roads' lines through it, drawn for picking too,
	 *  where it stands on the screen as it was. Never past halfway to the eye. */
	FVector TowardViewer(const FVector& At, bool bPerspective, const FVector& Eye, const FVector& Looking, double By);
}
