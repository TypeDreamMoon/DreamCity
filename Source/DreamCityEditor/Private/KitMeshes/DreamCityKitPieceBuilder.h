// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MeshDescription.h"

namespace DreamCity::KitMeshes
{
	/** What a piece is made of: each is a material slot of the meshes that use it, and a material instance. */
	enum class ESurface : uint8
	{
		Wall,
		Stone,
		Trim,
		Glass,
		Metal,
		Roof,
		Wood,
		Plaster,
		Shoji,
		Noren,
		RoofTile,
		/** The dark behind a doorway or a lattice. */
		Shadow,
		/** Dressed sandstone: town walls, towers, churches. */
		Ashlar,
		ClayTile,
		Slate,
		Hedge,
		/** Ripe grain in a field. */
		Crop,
		/** Street furniture's paint, a dark charcoal: lamp posts, bollards, bench frames. */
		Paint,
		/** The street kit's other paint, a dark green; a palette's choice, no piece is modelled in it. */
		PaintGreen,
		/** A street tree's crown. */
		Leaves,
		/** A street lamp's lens. */
		Lens,
		/** A modern city's cladding: a smooth, nearly white ceramic, whatever colour a kit tints it. */
		Ceramic,
		/** A modern city's glazing: pale, glossy and a little reflective. */
		PaleGlass,
		/** Satin aluminium: frames, fins, rails. */
		Aluminium,
		/** A traffic light's lens unlit: a smoked glass, nearly black; what is lit is drawn over it as the traffic runs. */
		SignalLens,
		/** A street sign's plate: a dark blue-grey enamel, the bake writing its words over it. */
		SignPlate,
		/** A traffic sign's red enamel: a stop sign's, a give-way sign's border. */
		SignRed,
		/** A traffic sign's white enamel: its letters, a give-way sign's middle. */
		SignWhite,
		/** A stain on the ground, oil dark and glossy, a decal of the ground's decals' master (CreateDecalMaster): solid at the
		 *  piece's middle, ragged towards its edge and gone at it. */
		Stain,
		/** What warns traffic off: a crash cushion's body, a post's bands -- a muted amber. */
		Hazard,
		/** A guide sign's blue enamel: a direction sign's plate, the bake drawing its ways over it. */
		GuideBlue,
		/** A stop's timetable: a dark navy panel lit from behind at night, the bake writing its line's stops over it. */
		Timetable,
		/** A lit advertisement, a shelter's: the screens' master's (M_Screen), its pictures fuller and less bright by day than a
		 *  wall's screen (MI_Lightbox). Not of the surface master. */
		Lightbox,
		/** A column of light's shaft: a milky white by day, every one lit a cool white at night. */
		LightStrip,
		/** What lies dropped on the ground -- paper, fallen leaves, a cigarette's end -- a matte off-white card a kit's colours
		 *  tint. */
		Litter,
		/** A street tree's crown in autumn: rust and ochre, each tree a little warmer or duller than the next. */
		LeavesAutumn,
		/** Snow shovelled into a heap: white a little blue, rough. */
		Snow,
		/** A pane of glass with nothing lit behind it -- a shelter's sides, an escalator's balustrade: PaleGlass by day, and
		 *  dark at night, as no office's window is. */
		Pane,
		/** A window lit from inside all night -- a vending machine's, its wares behind it: PaleGlass by day, every one lit at
		 *  night. */
		Showcase,
		/** A roller shutter's slats: a pale galvanised steel, a little worn, drawn up into its box as its shop opens and down
		 *  as it shuts (Life.md, Shutters; the master's static switch ShownByShop). */
		Shutter,
		/** The same, down whatever its shop's hours: what a shutter is drawn in while a game has its shop shut in its hours
		 *  (Life.md, Shutters). */
		ShutterDown,
		/** A column's wrap of light: the screens' master (M_Screen), its colours full, dim by day and bright at night, each
		 *  picture held six seconds. Not of the surface master. */
		LedWrap,
		/** A hologram's light: drawn added over what is behind (the hologram master, M_DreamCityHologram), its lines climbing,
		 *  its edges brighter than its middle, flickering now and then. Not of the surface master; a piece of nothing else is
		 *  neither Nanite nor solid (FKitPiece::bLightOnly). */
		Hologram,
		Num,
	};

	/** "Wall", "Stone", ...: the material slot's name, and MI_<name> the material instance's. */
	const TCHAR* SurfaceName(ESurface Surface);

	/** The faces of a box, to leave some out. */
	namespace Faces
	{
		constexpr uint8 Left = 1 << 0;
		constexpr uint8 Right = 1 << 1;
		constexpr uint8 Bottom = 1 << 2;
		constexpr uint8 Top = 1 << 3;
		constexpr uint8 Back = 1 << 4;
		constexpr uint8 Front = 1 << 5;
	}

	/**
	 * Builds one kit piece in its slot's axes -- X along the face, Y up it, Z out of it, cm from the box's minimum
	 * corner -- and turns it into the mesh's own axes when it is made a mesh description: the inverse of what a .dck
	 * slot's Forward and Up do, with the mesh's origin at the slot's pivot. A piece built to fill its slot's box
	 * therefore measures exactly the slot's Size and Pivot, whatever axes it is stored in.
	 *
	 * Faces are flat-shaded unless given normals, and their texture coordinates are their positions projected along
	 * the face's main axis, in metres, so a tiling material keeps its scale from piece to piece.
	 */
	class FPieceBuilder
	{
	public:
		/** Forward and Up as the slot gives them (the mesh's axes along and up the face); Pivot in the slot's axes. */
		FPieceBuilder(const FVector& Forward, const FVector& Up, const FVector& Pivot);

		/** A planar convex polygon, corners in order around it either way; Out is the side it faces. */
		void Polygon(TConstArrayView<FVector> Corners, const FVector& Out, ESurface Surface);

		/** A quad with a normal at each corner, for curved surfaces; (B - A) x (C - A) faces out. */
		void SmoothQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
			const FVector& NormalA, const FVector& NormalB, const FVector& NormalC, const FVector& NormalD, ESurface Surface);

		/** An axis-aligned box; the faces in Skip are left out (by default the back, which lies on the wall). */
		void Box(const FVector& Min, const FVector& Max, ESurface Surface, uint8 Skip = Faces::Back);

		/**
		 * A convex profile in the plane of the axes U and V (Profile's X and Y), swept along W from From to To, with both
		 * ends capped.
		 */
		void Prism(TConstArrayView<FVector2D> Profile, const FVector& U, const FVector& V, const FVector& W, double From, double To, ESurface Surface);

		int32 NumTriangles() const;

		/** The mesh description, a polygon group per surface used, named as the surface. */
		FMeshDescription MakeMeshDescription() const;

		/** The surfaces used, in the order of the mesh description's polygon groups. */
		TArray<ESurface> SurfacesUsed() const;

	private:
		struct FCorner
		{
			FVector Position;
			FVector Normal;
		};

		struct FTriangle
		{
			/** (B - A) x (C - A) faces out, in the slot's axes. */
			FCorner Corners[3];
			ESurface Surface = ESurface::Wall;
		};

		FQuat ToMesh;
		FVector Pivot;
		TArray<FTriangle> Triangles;

		void Add(const FCorner& A, const FCorner& B, const FCorner& C, ESurface Surface);
	};
}
