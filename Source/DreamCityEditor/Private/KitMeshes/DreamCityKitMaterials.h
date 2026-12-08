// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityNight.h"
#include "DreamCityWeather.h"
#include "KitMeshes/DreamCityKitPieceBuilder.h"

class UMaterial;
class UMaterialFunction;
class UMaterialInstanceConstant;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTexture;
class UTexture2D;
class UTextureRenderTarget2D;

namespace DreamCity::KitMeshes
{
	/** How a plant follows the season (FDreamCitySeasonLook, DreamCityWeather.h; CreateSeasonFunction): the library's masters'
	 *  instances take its tints, leaves and spreads as parameters of the same names. */
	using FSeasonLook = FDreamCitySeasonLook;

	/** The library's kinds of plant as they follow the season, by name (DreamCity::Season::Looks): one table for the
	 *  materials made here and for what draws the season at run time, the leaves' particles. */
	TArray<TPair<FName, FSeasonLook>> SeasonLooks();

	/** How a surface looks: the master material's parameters. */
	struct FSurfaceLook
	{
		/** sRGB. */
		FColor Colour = FColor(128, 128, 128);
		float Roughness = 0.8f;
		float Metallic = 0.0f;
		float Specular = 0.5f;
		/** How much each piece's brightness differs from the next, at random. */
		float InstanceVariation = 0.0f;
		/** How much it drifts over tens of metres of the world. */
		float WorldVariation = 0.0f;
		/** A fine mottle, a few centimetres across. */
		float Grain = 0.0f;
		/** How brightly it gives light of its own, its colour times this; 0 for none. */
		float Emissive = 0.0f;
		/** How brightly it gives light at night (DreamCity::Night), NightColour times this; 0 for none. Of the pieces drawn in
		 *  it, NightShare are lit, at random -- a lit window here and a dark one there -- each a little brighter or dimmer
		 *  than the next where not all are. */
		float NightGlow = 0.0f;
		float NightShare = 1.0f;
		FColor NightColour = FColor(255, 214, 160);
		/** What it lights at night is, for how brightly a city has it lit (DreamCity::Night::GlowOf): a window, a street lamp,
		 *  a shop's sign. */
		float NightGroup = DreamCity::Night::WindowGroup;
		/** How much of a piece's grime it takes (the master's grime: FDreamCityInstanceGroup::Grimes), 1 for all of it; a lens,
		 *  a lamp or a sign's lit letters none. */
		float Grimy = 1.0f;
		/** How much of the weather it takes (DreamCity::Weather: wet, snow), 1 for all of it; water none. */
		float Weathered = 1.0f;
		/** How much its light at night takes its corners' colour, as its colour by day does: 1 for a brand's letters, painted
		 *  and lit in its colour (DreamCity::Brands); 0, none. */
		float NightTint = 0.0f;
		/** A words master's (CreateWordsMaster): how much of its corners' colour its words are painted in, 0 to 1 -- all of a
		 *  word's ink, its brand's, its district's, its text's; none for chalk, as light whatever a sign's words are inked. */
		float Ink = 1.0f;
		/** Whether its colour follows the season, as Season says: a plant's (the master's static switch Seasonal). */
		bool bSeasonal = false;
		FSeasonLook Season;
		/** How many of the fallen leaves on the ground (DreamCity::Weather::Litter) gather on it, 0 for none (the master's static
		 *  switch Littered and its LitterAmount): the ground's, a sidewalk's, a carriageway's. */
		float Litter = 0.0f;

		/** Whether it is pressed darker and flatter where something treads (the master's static switch Trampled): a lawn. */
		bool bTrampled = false;
		/** A road's: its fallen leaves only within this many cm of a kerb (the master's Gutter, DreamCity::KerbUV); 0 for anywhere. */
		float Gutter = 0.0f;
		/** Whether what of a piece hangs below its pivot is drawn up to it as its shop opens and down as it shuts, as its
		 *  instance's light says (DreamCity::Life::ShownAt; the master's static switch ShownByShop): a shutter's slats. */
		bool bShownByShop = false;
	};

	/** The master every library material instance is made from. */
	constexpr const TCHAR* MasterPath = TEXT("/DreamCity/Materials/M_Surface");

	/** The master the library's street surfaces standing up from the ground are made from -- a kerb's face, a deck's edges,
	 *  a pier, a tunnel's wall (DreamCity::Decals::OfKind, Refuses): the master as it is, answering no DBuffer decal, so frost
	 *  or a puddle a game lays over the ground does not run down them. */
	constexpr const TCHAR* FacesMasterPath = TEXT("/DreamCity/Materials/M_SurfaceFaces");

	/** The same of the roof tiles' master, for a face drawn in courses -- a retaining wall's stone (StreetPatterns). */
	constexpr const TCHAR* RoofFacesMasterPath = TEXT("/DreamCity/Materials/M_RoofTilesFaces");

	/** The parameters every library material reads the time of day from (DreamCity::Night::CollectionPath). */
	UMaterialParameterCollection* CreateParameters(UObject* Outer, FName Name);

	/** The identities of a material function's inputs and outputs, by their names. */
	struct FFunctionIds
	{
		TMap<FName, FGuid> Inputs;
		TMap<FName, FGuid> Outputs;
	};

	/** A function's inputs' and outputs' identities. */
	FFunctionIds IdsOf(const UMaterialFunction& Function);

	/**
	 * Gives a function made again the identities its inputs and outputs had, by name: a material calling a function finds its
	 * inputs and outputs by their identities, not their names, so one made anew -- each input and output a new identity --
	 * would leave every material that called it before, a pack's own or a copy of one, with nothing on those inputs. Call it
	 * before anything calls the function. Inputs and outputs it did not have keep their new ones.
	 */
	void KeepIds(UMaterialFunction& Function, const FFunctionIds& Ids);

	/** Where a pack's own material for a window -- a room seen through its glass -- finds how the library lights it at night. */
	inline constexpr const TCHAR* WindowFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityWindow");

	/** A window as the library's masters light it at night (Kits.md, Lit windows), for a pack's own material to light its glass
	 *  the same: Lit, how bright the window is lit -- Night times its own light, 0 where it is not lit or is no window -- and
	 *  Colour, the colour it is lit in, white for no window. It reads the instance's custom data 4 to 7 and Parameters' Hour
	 *  and Night. */
	UMaterialFunction* CreateWindowFunction(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/** The trodden ground's (DreamCity::Trails; Environment.md, Trodden ground): the map the materials read, RGBA32F, its RGB
	 *  T and Push and its A never used -- the canvas writes a material's A as 0 -- 512 cells across, read blended; the material
	 *  the stamp pass adds a frame's feet and wheels up with; the one the merge pass moves the map and stamps it with; and the
	 *  function a material reads it with, MF_DreamCityTrails -- Age, Direction, Weight, Inside -- of Parameters' Trails and
	 *  TrailsNow. */
	UTextureRenderTarget2D* CreateTrailsMap(UObject* Outer, FName Name);
	UMaterialFunction* CreateTrailsFunction(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UTexture* Map);

	/** A plant bent over where it was trodden on, for its World Position Offset (MF_DreamCityTrailBend): Offset, what it is offset
	 *  by already, with the bend added -- turned about Root the way the ground was trodden, pressed lower, springing back --
	 *  of Trails read at Root; BendMax, Flatten, ReboundTime, Overshoot and BendSteps a material's to set. */
	UMaterialFunction* CreateTrailBendFunction(UObject* Outer, FName Name, UMaterialFunction* Trails);

	/**
	 * A vehicle as the city paints it and lights its lamps (DreamCity::Traffic; Traffic.md, Paint and lights), at
	 * DreamCity::Traffic::VehicleFunctionPath, for a vehicle's own materials and the vehicle masters: its look's seven floats, an
	 * instance's custom data 0 to 6 or else its component's custom primitive data 0 to 6. Out come Paint, Metallic and
	 * Roughness -- the palette's where the vehicle is painted from one, else BodyColour, BodyMetallic and BodyRoughness, its
	 * livery's -- and Random, the vehicle's own; LampEmissive, how its lamp shines (DreamCity::Traffic::LampGlow: which lamp
	 * from VertexColour's red, the mesh's unless given, how brightly from HeadlightIntensity to ExtraIntensity, an extra lamp
	 * in ExtraColour, white unless given, a position lamp's face turned to the vehicle's side amber, a side marker's), and
	 * LampBaseColor, its lens's colour unlit (LampLens, a clear one LampColour, an extra lamp's times ExtraColour, a side
	 * marker's amber). With nothing carried, a livery with no lamp lit.
	 */
	UMaterialFunction* CreateVehicleFunction(UObject* Outer, FName Name);

	/** A vehicle's paint, Vehicle's Paint, Metallic and Roughness under the weather (Weather: wet as it faces the sky, snow on
	 *  what faces up) and a clear coat (ClearCoat, ClearCoatRoughness), its own colour BodyColour, BodyMetallic and
	 *  BodyRoughness; with the static switch Livery on, its livery's picture LiveryTexture over the paint by its alpha, under
	 *  the weather with it (DreamCity::Traffic::LiveryName, LiveryTextureName). The master of a vehicle's Paint slot
	 *  (DreamCity::Traffic::VehiclePaintMasterPath). */
	UMaterial* CreateVehiclePaintMaster(UObject* Outer, FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather);

	/** Every lamp of a vehicle, told apart by its vertex colour: its lens's colour, LampColour for a clear one, and its glow, each
	 *  kind as bright as its parameter of the vehicle function's name says (HeadlightIntensity and on), its extra lamps in
	 *  ExtraColour (DreamCity::Traffic::ExtraColourName), white unless an instance says. The master of a vehicle's Lamps slot
	 *  (DreamCity::Traffic::VehicleLampsMasterPath). */
	UMaterial* CreateVehicleLampsMaster(UObject* Outer, FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather);

	/** A vehicle's windows near by, a thin pane: reflecting as glass does, GlassRoughness 0.05, the light through it GlassTint,
	 *  about a quarter of it, each vehicle's a little more or less by Vehicle's Random; a coat over it of its black base colour
	 *  as much as GlassOpacity says, none unless said. Under the weather: wet, rougher and letting less through; snow on what
	 *  faces up, a coat through which nothing shows. Thin translucent, lit forward at its surface. The master of a vehicle's
	 *  Glass slot (DreamCity::Traffic::VehicleGlassMasterPath). */
	UMaterial* CreateVehicleGlassMaster(UObject* Outer, FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather);

	/** A vehicle's windows far off, opaque: GlassTint darkened, as the near pane looks with the car's dark inside behind it,
	 *  GlassRoughness 0.08, the weather on it as on the near one. Drawn by the far mesh's instances in place of the near
	 *  master, which hundreds of them would each sort and draw over (DreamCity::Traffic::VehicleGlassFarMasterPath). */
	UMaterial* CreateVehicleGlassFarMaster(UObject* Outer, FName Name, UMaterialFunction* Vehicle, UMaterialFunction* Weather);

	/** A shop's front's glass as its room is shown behind it (DreamCity::Interiors::ShopGlassMaterial): an instance of the
	 *  vehicle's near glass, a thin pane reflecting as glass does, letting nearly all the light through, no coat over it. The
	 *  weather on it as on a vehicle's. */
	UMaterialInstanceConstant* CreateShopGlassInstance(UObject* Outer, FName Name, UMaterialInterface* Glass);

	/** Where any material -- the library's masters, a pack's own -- finds the weather the city is drawn in. */
	inline constexpr const TCHAR* WeatherFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityWeather");

	/**
	 * The weather the city is in (DreamCity::Weather), the one place it is worked out: Parameters' Wetness, Snow and Puddles on
	 * a surface's BaseColor, Roughness and Normal (tangent space) before it is lit, as much as its Weathered says -- wet,
	 * darker by WetDarken and smoother by WetRoughness, as much of it as its SurfaceNormal (the vertex normal unless given)
	 * faces the sky; a film of water, FilmRoughness, in sheets over what faces up; water standing where PuddleMask says it
	 * lies low enough for Puddles, none where it is 0, as it is unless given; snow, SnowColour and SnowRoughness, on what
	 * faces up, the flatter the sooner, sooner by SnowFoot at the foot of a piece whose Rise and Rel say where it stands --
	 * the normal flattened under water and snow. Out come the three, how wet, snowy and filmed the point is, each 0 to 1,
	 * and Puddles, for a puddle's decal. With all three 0 every step is a lerp by nothing: what is given is given back.
	 */
	UMaterialFunction* CreateWeatherFunction(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/** Where any material finds the season the city is drawn in; its four seasons' weights, for a material's own use; and the
	 *  season and the weather in one, for a material that takes both. */
	inline constexpr const TCHAR* SeasonFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCitySeason");
	inline constexpr const TCHAR* SeasonWeightsFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCitySeasonWeights");
	inline constexpr const TCHAR* NatureFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityNature");

	/**
	 * The season the city is drawn in (DreamCity::Weather::Season, Litter), the one place it is worked out, on a surface before
	 * it is lit and before the weather (CreateWeatherFunction), so the weather lies over it. With Foliage -- a static bool, true
	 * unless given -- a plant's BaseColor follows the season as its tints and leaves say (FSeasonLook, as inputs of the same
	 * names), at a point's own season: the collection's, Shift, a piece's random times Spread and a clump's noise times
	 * ClumpSpread; its OpacityMask kept only where as many of its leaves as the season leaves are, clump by clump. With Ground
	 * -- false unless given -- the fallen leaves on what faces up, as many as Litter times LitterAmount and LitterMask: the
	 * flatter the sooner, in patches over the world, sooner by LitterFoot at the foot of a piece whose Rise and Rel say where it
	 * stands; leaves of the street kit's browns, a few centimetres each near, their mean far off; where they lie, theirs -- their
	 * roughness, their normal, flat, and no AmbientOcclusion -- so no seam shows through them. Out come BaseColor, Roughness,
	 * Normal, OpacityMask and AmbientOcclusion, and Leaves and Litter, how much of each is at the point.
	 * Each step a lerp by how much of it there is, and the seasons held over the middle half of each: in the middle of summer
	 * with no litter, as the collection is unless set, what is given is given back, to the bit.
	 */
	UMaterialFunction* CreateSeasonFunction(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Trails);

	/** The four seasons' weights at the collection's Season plus Shift, 0 to 1 each, together 1 -- each 1 over the middle half of
	 *  its season -- and the season itself, made 0 to 4: for a material's own season, as Ultra Dynamic Weather's Sample Seasons. */
	UMaterialFunction* CreateSeasonWeightsFunction(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/** Season and then Weather in one function, for a material that would take both from one node: every input of each, once,
	 *  the season's colour, roughness and normal going on to the weather; out come the weather's colour, roughness and normal,
	 *  the season's OpacityMask, how much of each -- leaves, litter, wet, snow, a film of water -- is at the point, and the
	 *  season's AmbientOcclusion. */
	UMaterialFunction* CreateNatureFunction(UObject* Outer, FName Name, UMaterialFunction* Season, UMaterialFunction* Weather);

	/** Where a city's words are read from its atlas (DreamCity::Words; City.md, The atlas of words): the function every material
	 *  that draws them reads them with, the master of a sign's letters, and the atlas a material reads with none of its own. */
	inline constexpr const TCHAR* WordsFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityWords");
	constexpr const TCHAR* WordsMasterPath = TEXT("/DreamCity/Materials/M_DreamCityWords");
	constexpr const TCHAR* NoWordsPath = TEXT("/DreamCity/Materials/T_NoWords");

	/** An atlas of no words, a few texels of nothing, kept as a city's atlas is: what a material reads with none of its own. */
	UTexture2D* CreateNoWords(UObject* Outer, FName Name);

	/**
	 * A word read from a city's atlas of words: of Atlas, the cell Origin and Size say (fractions of the atlas), at Local in it
	 * (0 to 1 across and down it), the distance read inside the cell, half a texel of the mip it is read at in from its edges,
	 * so no texel of a neighbour's is reached; out comes Coverage, 1 inside its glyphs and 0 outside them, the edge a pixel
	 * wide -- 0 where Local is beyond the cell -- and Solid where the material has no atlas of its own (NoWords) or the point
	 * no cell, as it is drawn without words.
	 */
	UMaterialFunction* CreateWordsFunction(UObject* Outer, FName Name, UTexture* NoWords);

	/** A sign's letters' master: the master's look and its light at night, made by the same code as it is (CreateMaster), its
	 *  letters masked where its quad's corners say its word's glyphs are not (CreateWordsFunction, its WordsAtlas): clipped at
	 *  the glyphs' edge, 0.5 of their distance, solid with no atlas. Drawn at any distance, or, as an instance's WordsNear says,
	 *  only far: dithered in pixel by pixel over the WordsNearFade before it, each pixel a raised sign's letters leave there
	 *  one it keeps (CreateRaisedMaster). */
	UMaterial* CreateWordsMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Words, UTexture* NoWords);

	/** A raised sign's letters' master (City.md, Raised signs): the master's look and its light at night, made by the same code
	 *  as it is (CreateMaster), lit in its instance's tint where NightTint says; masked, dithered away pixel by pixel over the
	 *  last RaisedFade before RaisedNear, where its instances are culled (DreamCity::ApplyCullDistance), each pixel the sign's
	 *  quad keeps there one it leaves (CreateWordsMaster). */
	constexpr const TCHAR* RaisedMasterPath = TEXT("/DreamCity/Materials/M_DreamCityRaised");
	UMaterial* CreateRaisedMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season);

	/** The master a tiled roof is drawn flat with: the surface's look, and its tiles drawn into it. */
	constexpr const TCHAR* RoofMasterPath = TEXT("/DreamCity/Materials/M_RoofTiles");

	/** The ground's decals' master (CreateDecalMaster). */
	constexpr const TCHAR* DecalMasterPath = TEXT("/DreamCity/Materials/M_Decal");

	/** The advertisements' master (CreateAdMaster), and the instances for a face lit no way, from behind and from the front
	 *  that each atlas's own are made of (DreamCity::Adverts::MaterialOf; the DreamCityAdAtlas commandlet). */
	constexpr const TCHAR* AdMasterPath = TEXT("/DreamCity/Materials/M_DreamCityAd");
	constexpr const TCHAR* AdPaperPath = TEXT("/DreamCity/Kits/Materials/MI_AdPaper");
	constexpr const TCHAR* AdBackPath = TEXT("/DreamCity/Kits/Materials/MI_AdBack");
	constexpr const TCHAR* AdFrontPath = TEXT("/DreamCity/Kits/Materials/MI_AdFront");

	/** How an advertisement's face looks and is lit, as an instance of the ads' master says. */
	struct FAdLook
	{
		/** Its light of its own by day, and at night times the city's shops' factor. */
		float Day = 0.0f;
		float AtNight = 0.0f;
		/** The hours it is switched off between; the same hour for never. */
		float OffFrom = 0.0f;
		float OffTo = 0.0f;
		/** How much its picture is its colour: 1 printed, 0 a screen's dark glass. */
		float Paper = 1.0f;
		float Saturation = 0.85f;
		/** Seconds a picture holds before it turns to the next version (0 never), seconds it turns over, and how: 0 cut, 1
		 *  rolled as a scrolling lightbox's, 2 faded. */
		float Hold = 0.0f;
		float Turn = 1.2f;
		float Mode = 0.0f;
		float Roughness = 0.35f;
		/** Linear. */
		FLinearColor Tint = FLinearColor::White;
	};

	/** The screens' master (CreateScreenMaster), and the instance kits draw a screen in. */
	constexpr const TCHAR* ScreenMasterPath = TEXT("/DreamCity/Materials/M_Screen");
	constexpr const TCHAR* ScreenPath = TEXT("/DreamCity/Kits/Materials/MI_Screen");

	/** A hologram's master (CreateHologramMaster); kits draw in its instance MI_Hologram (ESurface::Hologram). */
	constexpr const TCHAR* HologramMasterPath = TEXT("/DreamCity/Materials/M_DreamCityHologram");

	/**
	 * How a roof's tiles are drawn into a flat surface whose texture runs along its eaves (U) and up its slope (V), in
	 * cm: courses Course high, each falling CourseLift from its lower edge to the next, and lapped by it; tiles
	 * TileWidth across, each Waves times rounded WaveDepth up and down, or flat, with a Joint between them, every other
	 * course half a tile along when Staggered. The shades darken the troughs, the lap under each course and the joints;
	 * TileVariation is how much one tile's brightness differs from the next.
	 */
	struct FRoofLook
	{
		FSurfaceLook Surface;
		float TileWidth = 100.0f;
		float Course = 25.0f;
		float Waves = 0.0f;
		float WaveDepth = 0.0f;
		float CourseLift = 2.0f;
		float Joint = 0.0f;
		bool bStaggered = false;
		float TroughShade = 0.0f;
		float LapShade = 0.3f;
		float JointShade = 0.0f;
		float TileVariation = 0.0f;
	};

	/** The library's tiled roofs, drawn flat, by their paths under /DreamCity/Kits/Materials: each as its kit's tile
	 *  piece is modelled. */
	TArray<TPair<FString, FRoofLook>> RoofLooks();

	/** /DreamCity/Kits/Materials/MI_<surface> */
	FString SurfaceMaterialPath(ESurface Surface);

	FSurfaceLook LookOf(ESurface Surface);

	/** The streets' surfaces, one per kind of street surface but paint, by their paths under /DreamCity/Materials/Streets. */
	TArray<TPair<FString, FSurfaceLook>> StreetLooks();

	/** The paint master's path (CreatePaintMaster). */
	constexpr const TCHAR* PaintMasterPath = TEXT("/DreamCity/Materials/M_Paint");

	/** How a coat of paint looks: its colour, sRGB, and roughness; a fine mottle; how much of it there is at most, and how
	 *  much of that is worn away in patches over the world, the carriageway showing through. */
	struct FPaintLook
	{
		FColor Colour = FColor(220, 218, 208);
		float Roughness = 0.6f;
		float Grain = 0.06f;
		float Opacity = 0.95f;
		float Wear = 0.3f;
	};

	/** The streets' paint (DreamCity::RoadPaint::CoatOf), one per kind, by their paths under /DreamCity/Materials/Streets. */
	TArray<TPair<FString, FPaintLook>> PaintLooks();

	/**
	 * A decal master for the paint on the streets (DreamCity::RoadPaint): drawn on whatever lies under it, colouring it and
	 * making it smoother but leaving its bumps, and casting no shadow. Its colour mottled finely over the world by Grain; as
	 * much of it there as Opacity says, less where Wear wears it away in patches a few metres across, flecked finer. Under
	 * the weather (Weather, CreateWeatherFunction, as it lies on flat ground) darker and smoother when wet, and gone where
	 * snow lies over the carriageway.
	 */
	UMaterial* CreatePaintMaster(UObject* Outer, FName Name, UMaterialFunction* Weather);

	UMaterialInstanceConstant* CreatePaintInstance(UObject* Outer, FName Name, UMaterialInterface* Master, const FPaintLook& Look);

	/** The letters and panels of signs, by their paths under /DreamCity/Kits/Materials: a colour each, painted by day and
	 *  lit by night as neon is. */
	TArray<TPair<FString, FSurfaceLook>> SignLooks();

	/**
	 * How a decal on the ground looks (CreateDecalMaster): its colour, sRGB, and roughness, a fine mottle in it, and how much
	 * of it there is at its middle; its shape across the piece -- round, or square as Square says, or, as Streak says, a
	 * strip that fades only across X, the way a gutter's grime runs along the kerb -- solid inside and fading over Softness
	 * of the way out to its edge, the edge made ragged by Ragged of a noise over the world.
	 */
	struct FDecalLook
	{
		FColor Colour = FColor(20, 20, 21);
		float Roughness = 0.4f;
		float Grain = 0.15f;
		float Opacity = 0.85f;
		float Square = 0.0f;
		float Streak = 0.0f;
		float Softness = 0.4f;
		float Ragged = 0.45f;
		/** 1 for a puddle, which spreads as the weather's Puddles says (DreamCity::Weather); 0 for what does not. */
		float Pool = 0.0f;
	};

	/** The ground's decals, by their paths under /DreamCity/Kits/Materials: oil (the Stain surface's), grime, an asphalt
	 *  patch, a puddle and a gutter's grime. */
	TArray<TPair<FString, FDecalLook>> DecalLooks();

	/** The street surfaces laid in blocks rather than poured: a retaining wall's coursed stone, a sidewalk's pavers, a
	 *  plaza's flags -- drawn by the roof tiles' master, its tiles their blocks, joints between them and no waves. */
	TArray<TPair<FString, FRoofLook>> StreetPatterns();

	/**
	 * An opaque master: a base colour, roughness, metallic and specular, its brightness varied per instance, over the
	 * world and in a fine grain, by parameters that default to none; light of its own, and light at night as Parameters'
	 * Night says, none by default; and a piece's grime, as its custom data 3 and 4 say -- darker and rougher at its foot
	 * up to GrimeHeight over its ground, dust on what faces up, blotched over the world -- none for a piece without, which
	 * is drawn as it was, to the pixel; the season (Season, CreateSeasonFunction) before the weather -- a plant's colour as its
	 * static switch Seasonal and its tints say, the fallen leaves as Littered and its LitterAmount say, both off unless an
	 * instance says, so a surface of neither is drawn as it was, to the pixel; and the weather (Weather, CreateWeatherFunction)
	 * -- wet, darker and smoother, glossy where it faces up; snow on what faces up, the flatter the sooner -- as its WetDarken,
	 * SnowColour and the rest say, none while it is 0, drawn as it was to the pixel.
	 */
	UMaterial* CreateMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season = nullptr);

	/** The master as CreateMaster makes it, or CreateRoofMaster with bRoofTiles, answering no DBuffer decal (FacesMasterPath,
	 *  RoofFacesMasterPath). */
	UMaterial* CreateFacesMaster(UObject* Outer, FName Name, bool bRoofTiles, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season);

	/** Whether a street surface of StreetLooks, by its path, is of a kind that refuses decals, made from the faces master. */
	bool IsFaceStreet(const FString& Path);

	/** The master as above, with a roof's tiles drawn into it: its normals from their waves and courses, its colour
	 *  shaded by them. */
	UMaterial* CreateRoofMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Weather, UMaterialFunction* Season = nullptr);

	/**
	 * A decal master for what lies on the ground -- oil, grime, a patch, a puddle -- drawn on a flat piece a metre across
	 * modelled from its corner, its texture running a unit to the metre, so its middle is at (0.5, -0.5): it colours what lies
	 * under it and changes its roughness, leaving its bumps, and casts no shadow, as the paint does. Its shape and look are
	 * an FDecalLook's; each piece's edge is ragged where it lies in the world, so two stretched alike differ. Drawn by
	 * instanced meshes, never Nanite, which draws no decal. Under the weather (Weather, CreateWeatherFunction, as it lies on
	 * flat ground) it is as smooth as the wet ground round it, gone where snow lies over the ground, and a puddle's (Pool 1)
	 * spreads from its middle out to the piece's edge as Puddles says, each piece as far as a draw of its own.
	 */
	UMaterial* CreateDecalMaster(UObject* Outer, FName Name, UMaterialFunction* Weather);

	UMaterialInstanceConstant* CreateDecalInstance(UObject* Outer, FName Name, UMaterialInterface* Master, const FDecalLook& Look);

	/**
	 * The master a screen on a wall is drawn with: a dark glass panel showing a picture of its own that changes every Hold
	 * seconds -- two colours of a muted wheel graded down it, a band sweeping across and the grid of its pixels, faded in and
	 * out -- each piece at a time of its own (its per-instance random), lit Day by day and AtNight at night, as Parameters'
	 * Night says.
	 */
	UMaterial* CreateScreenMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/**
	 * The master a hologram's light is drawn with: unlit, both sides, added over what is behind it -- Tint, Glow times its edge
	 * seen side on (a little in its middle), cut into fine lines climbing it, a brighter band sweeping up it every few seconds,
	 * and now and then a flicker, each piece at a time of its own (its per-instance random); Day by day and AtNight at night,
	 * as Parameters' Night says.
	 */
	UMaterial* CreateHologramMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/**
	 * The advertisements' master (DreamCity::Adverts): of its Atlas, Columns by Rows cells Pad texels in from their edges in an
	 * atlas Texels square, the cell its face's corners carry as their second texture coordinates, the face's place on the
	 * picture its first; turned every Hold seconds to the next version's cell, cut, rolled or faded (Mode) over Turn; drawn
	 * towards its grey by Saturation and Tinted; its colour Paper of its picture over a screen's dark glass, its light its
	 * picture Day by day and AtNight times the city's shops' factor at night, out from OffFrom to OffTo. Its brand's word over
	 * it in its ink, its corners' colour, where its city's atlas of words (WordsAtlas) has it: read with Words at its fourth
	 * texture coordinates in the cell its fifth and sixth say.
	 */
	UMaterial* CreateAdMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters, UMaterialFunction* Words = nullptr, UTexture* NoWords = nullptr);

	/** An instance of an ads' material that looks and is lit as Look says. */
	UMaterialInstanceConstant* CreateAdInstance(UObject* Outer, FName Name, UMaterialInterface* Parent, const FAdLook& Look);

	/** The instances for a face lit no way, from behind and from the front, by path. */
	TArray<TPair<FString, FAdLook>> AdLooks();

	/** A shelter's lightbox showing no picture (MI_Lightbox): its panel alone, a warm white, lit. */
	FAdLook BlankLightboxLook();

	/**
	 * The master the crowd's baked walks are drawn with (DreamCity::Crowd::BakeWalk, DreamCity::Crowd::WalkMasterPath): each
	 * vertex, numbered in the mesh's second texture coordinates, moved by its offset in the walk's texture at the frame of
	 * the cycle how far the person has walked comes to, between two frames, by the stride -- the instance's first custom
	 * data float -- and as it stands where they walk no faster than a shuffle -- its second; or, its third a pose of those it
	 * has frames for (Poses) -- sitting, leaning, lying -- at that frame; drawn in the walk's colour.
	 */
	UMaterial* CreateCrowdWalkMaster(UObject* Outer, FName Name);

	/**
	 * The master a baked city's far view draws its buildings' boxes with (DreamCity::Far::MasterPath, Far.md): each box
	 * folded into its own origin where every cell it lies in is drawn now, as DrawnCells says of the cells its custom data
	 * names; else a muted tint by its building's random, darker in a band at each storey its custom data gives -- none where
	 * it gives none, a roof's -- both its faces drawn.
	 */
	UMaterial* CreateFarMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/** The light far view's buildings' material (DreamCity::Far::LiteInstancePath): an instance of Master, its facades off --
	 *  its boxes in bands, lit at night by the share of their windows (DreamCity::Far::LiteWindowsCode). */
	UMaterialInstanceConstant* CreateFarLiteInstance(UObject* Outer, FName Name, UMaterialInterface* Master);

	/**
	 * The master a baked city's far view draws its ground with (DreamCity::Far::GroundMasterPath, Far.md): each cell's flat
	 * patch lifted to the height GroundHeights gives where each vertex stands, folded into its corner where its cell is drawn
	 * now, as DrawnCells says; coloured by what GroundKinds says the ground there is -- a road dark, a way people walk pale,
	 * green, water, a railway's bed, bare earth.
	 */
	UMaterial* CreateFarGroundMaster(UObject* Outer, FName Name);

	/**
	 * The master a baked city's far view draws its lights with (DreamCity::Far::LightsMasterPath, Far.md): each a quad
	 * turned to face the view, as large as its light, LeastPixels to MostPixels on screen, folded into its middle where its
	 * cell is drawn now; round, fading to its edge, added over what is behind it, lit as it is near -- a street light by the
	 * night, a shop's by its hours (DreamCity::Life::ShownCode), a sign as a raised sign's letters
	 * (DreamCity::Night::WindowLitCode) -- by the collection's hour, night and glows. A light of a kind its far view's quality
	 * does not draw is folded too (DreamCity::Far::Parameters::LightKinds).
	 */
	UMaterial* CreateFarLightsMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/**
	 * The master a baked city's far view draws its traffic with (DreamCity::Far::TrafficMasterPath, Far.md): each band of a
	 * lane turned across to face the view, a metre and a half wide or a pixel and a half, onto its start by day or where the
	 * vehicles about the players stand for it, faded in past them; its cars' lamps added over what is behind it, as
	 * DreamCity::Far::TrafficCode lights them, as many as the tide of the collection's hour (TideTable) has out.
	 */
	UMaterial* CreateFarTrafficMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	/** The master the fallen leaves near the view are drawn with (DreamCityLeaves.h), a Niagara mesh's: both its faces, in the
	 *  colour each leaf is given, darker and glossier as Parameters' Wetness says. It casts no shadow -- what draws it says so --
	 *  so leaves moving every frame keep the shadows' pages as they are. */
	constexpr const TCHAR* LeafMasterPath = TEXT("/DreamCity/Materials/M_DreamCityLeaf");
	UMaterial* CreateLeafMaster(UObject* Outer, FName Name, UMaterialParameterCollection* Parameters);

	UMaterialInstanceConstant* CreateInstance(UObject* Outer, FName Name, UMaterialInterface* Master, const FSurfaceLook& Look);
	UMaterialInstanceConstant* CreateRoofInstance(UObject* Outer, FName Name, UMaterialInterface* Master, const FRoofLook& Look);
}
