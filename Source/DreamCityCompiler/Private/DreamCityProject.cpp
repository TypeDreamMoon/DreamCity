// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityProject.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityCeilings.h"
#include "DreamCityConnections.h"
#include "DreamCityDoors.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityFields.h"
#include "DreamCityFingerprint.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityLevelZones.h"
#include "DreamCityLines.h"
#include "DreamCityLog.h"
#include "DreamCityLotReshape.h"
#include "DreamCityNodes.h"
#include "DreamCityLots.h"
#include "DreamCityOverrides.h"
#include "DreamCityPlay.h"
#include "DreamCityPolygon.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityStreetNames.h"
#include "DreamCitySettle.h"
#include "DreamCitySkybridges.h"
#include "DreamCityTerrain.h"
#include "DreamCityYards.h"
#include "Hash/xxhash.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"

namespace DreamCityProjectWords
{
	TAutoConsoleVariable<bool> CVarWordAtlas(TEXT("DreamCity.WordAtlas"), true,
		TEXT("Lay out a city's signs' and ads' words in its atlas of words (City.md, The atlas of words); false writes them all as triangles, as a city baked before atlases."));
	TAutoConsoleVariable<bool> CVarShapeWords(TEXT("DreamCity.ShapeWords"), true,
		TEXT("Shape a city's signs' and ads' words along a line as the engine writes text (City.md, The atlas of words): kerned, a ligature's characters one glyph; false writes them by their glyphs' own advances, as a city baked before."));

	/** Whether Material reads its words from an atlas (DreamCity::Words::AtlasParameter), as Known remembers: one that does not,
	 *  a project's own, would draw a quad of a cell whole. A material not found is taken to. */
	bool ReadsAtlas(const FString& Material, TMap<FString, bool>& Known)
	{
		if (const bool* Found = Known.Find(Material))
		{
			return *Found;
		}
		const UMaterialInterface* Loaded = LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UTexture* Atlas = nullptr;
		const bool bReads = !Loaded || Loaded->GetTextureParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::AtlasParameter), Atlas);
		return Known.Add(Material, bReads);
	}
}

namespace DreamCityProjectPrivate
{
	/** How an import of the library's own begins: its package, the plugin's Library (FDreamCityPackages::Default). */
	const TCHAR* const LibraryPackage = TEXT("@dreamcity/");

	class FDiskFiles final : public IDreamCityTextFiles
	{
	public:
		virtual bool Read(const FString& File, FString& OutText) const override
		{
			return FFileHelper::LoadFileToString(OutText, *File);
		}
	};

	/** Adds diagnostics, those that name no file of their own said to be about File. */
	void Attribute(TArray<FDreamCityDiagnostic>& Into, TArray<FDreamCityDiagnostic> From, const FString& File)
	{
		for (FDreamCityDiagnostic& Diagnostic : From)
		{
			if (Diagnostic.File.IsEmpty())
			{
				Diagnostic.File = File;
			}
			Into.Add(MoveTemp(Diagnostic));
		}
	}

	void Report(TArray<FDreamCityDiagnostic>& Into, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& File, const FString& Message,
		const FDreamCitySourcePosition& At = FDreamCitySourcePosition())
	{
		FDreamCityDiagnostic& Diagnostic = Into.AddDefaulted_GetRef();
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.File = File;
		Diagnostic.Line = At.Line;
		Diagnostic.Column = At.Column;
		Diagnostic.Message = Message;
	}

	/** How a city records a source it read: as its package where a root holds it, so it is found again wherever the
	 *  roots are; as the file otherwise. */
	FString SourceOf(const FDreamCityPackages& Packages, const FString& File)
	{
		const FString Package = Packages.PackageOf(File);
		return Package.IsEmpty() ? File : Package;
	}

	/** Reads the file a package names; false, reported against From where it names the package, when it cannot. */
	bool ReadPackage(const FDreamCityProjectSources& Sources, const IDreamCityTextFiles& Files, const FString& Package, const TCHAR* Extension, const FString& From,
		const FDreamCitySourcePosition& NamedAt, FString& OutFile, FString& OutText, FDreamCityCompiledCity& Out)
	{
		using namespace DreamCity::DctCodes;
		if (!Sources.Packages.Resolve(Package, Extension, OutFile))
		{
			Report(Out.Diagnostics, PackageNotFound, EDreamCityDiagnosticSeverity::Error, From, FString::Printf(TEXT("%s is in no package root the compile knows"), *Package),
				NamedAt);
			return false;
		}
		if (!Files.Read(OutFile, OutText))
		{
			Report(Out.Diagnostics, FileNotFound, EDreamCityDiagnosticSeverity::Error, From, FString::Printf(TEXT("%s names %s, and there is no such file"), *Package, *OutFile),
				NamedAt);
			return false;
		}
		Out.Sources.Add(SourceOf(Sources.Packages, OutFile), DreamCity::Project::Fingerprint(OutText));
		return true;
	}

	/**
	 * Where the .dct makes what its layout found a problem with: a road drawn -- line(...) and the like, spline("...") or
	 * splines("..."), the boundary, water or a wall, or a piece of one -- at the statement drawing it; a road a fill laid
	 * at its district's Fill; a block or a lot at the Lots it is cut by, else its district; a landmark's lot at the
	 * landmark; a sub-edge as its road, and a node as the first road through it that has a place.
	 */
	class FLayoutPlaces
	{
	public:
		FLayoutPlaces(const FDreamCityDefinition& InDefinition, const FDreamCityLayout& InLayout, const FDreamCityOrigins& InOrigins)
			: Definition(InDefinition)
			, Layout(InLayout)
			, Origins(InOrigins)
		{
			for (int32 Index = 0; Index < Definition.Districts.Num(); ++Index)
			{
				Districts.Add(DreamCity::DistrictId(Layout.City, Definition.Districts[Index].Name), Index);
			}
			for (int32 Index = 0; Index < Definition.Landmarks.Num(); ++Index)
			{
				Landmarks.Add(DreamCity::LandmarkId(Layout.City, Definition.Landmarks[Index].Name), Index);
			}
			// The lines in the order the definition draws them; the stations by name.
			for (int32 Index = 0; Index < Layout.Transit.Lines.Num() && Index < Definition.Rails.Num(); ++Index)
			{
				Rails.Add(Layout.Transit.Lines[Index].Id, Index);
			}
			for (const FDreamCityStation& Station : Layout.Transit.Stations)
			{
				const int32 Drawn = Definition.Stations.IndexOfByPredicate([&Station](const FDreamCityStationDefinition& Candidate) { return Candidate.Name == Station.Name; });
				if (Drawn != INDEX_NONE)
				{
					Stations.Add(Station.Id, Drawn);
				}
			}
			for (const TPair<FGuid, FDreamCitySourcePosition>& Drawn : Definition.DrawnAt)
			{
				Sources.Add(DreamCity::SourceId(Drawn.Key), Drawn.Key);
			}
			for (const FDreamCityParentEdge& Parent : Layout.Network.ParentEdges)
			{
				if (const FGuid* Whole = Parent.Source.IsValid() ? Origins.Drawn.Find(Parent.Id) : nullptr)
				{
					Sources.Add(Parent.Source, *Whole);
				}
			}
		}

		/** Unset where the .dct makes nothing Id names. */
		FDreamCitySourcePosition Of(const FDreamCityId& Id) const
		{
			switch (Id.Kind)
			{
			case EDreamCityIdKind::Source:
			{
				const FGuid* Whole = Sources.Find(Id);
				return Whole ? Definition.DrawnAt.FindRef(*Whole) : FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::Edge:
			{
				// A sub-edge, or a parent edge: laid out or not.
				const int32 SubEdge = Layout.Network.FindSubEdge(Id);
				return OfRoad(SubEdge != INDEX_NONE ? Layout.Network.SubEdges[SubEdge].Parent : Id);
			}
			case EDreamCityIdKind::Node:
			{
				const int32 Node = Layout.Network.FindNode(Id);
				if (Node == INDEX_NONE)
				{
					return FDreamCitySourcePosition();
				}
				for (const FDreamCityId& Parent : Layout.Network.Nodes[Node].Parents)
				{
					const FDreamCitySourcePosition Road = OfRoad(Parent);
					if (Road.IsSet())
					{
						return Road;
					}
				}
				return FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::Face:
			{
				const int32* District = Origins.Zoned.Find(Id);
				return District ? CutBy(*District) : FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::Lot:
			{
				if (const int32* Landmark = Landmarks.Find(Id))
				{
					return Definition.Landmarks[*Landmark].Position;
				}
				const int32 Lot = Layout.FindLot(Id);
				const int32* District = Lot != INDEX_NONE ? Districts.Find(Layout.Lots[Lot].District) : nullptr;
				return District ? CutBy(*District) : FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::District:
			{
				const int32* District = Districts.Find(Id);
				return District ? Definition.Districts[*District].Position : FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::Rail:
			{
				const int32* Rail = Rails.Find(Id);
				return Rail ? Definition.Rails[*Rail].Position : FDreamCitySourcePosition();
			}
			case EDreamCityIdKind::Station:
			{
				const int32* Station = Stations.Find(Id);
				return Station ? Definition.Stations[*Station].Position : FDreamCitySourcePosition();
			}
			default:
				return FDreamCitySourcePosition();
			}
		}

	private:
		const FDreamCityDefinition& Definition;
		const FDreamCityLayout& Layout;
		const FDreamCityOrigins& Origins;

		/** By identity, the districts' and the landmarks' indices, and the source GUID of each road, water and wall drawn
		 *  as the .dct draws it, its pieces' among them. */
		TMap<FDreamCityId, int32> Districts;
		TMap<FDreamCityId, int32> Landmarks;
		TMap<FDreamCityId, FGuid> Sources;
		TMap<FDreamCityId, int32> Rails;
		TMap<FDreamCityId, int32> Stations;

		/** A parent edge: where it is drawn, or the Fill of the district that laid it. */
		FDreamCitySourcePosition OfRoad(const FDreamCityId& Parent) const
		{
			if (const FGuid* Whole = Origins.Drawn.Find(Parent))
			{
				return Definition.DrawnAt.FindRef(*Whole);
			}
			if (const int32* District = Origins.Laid.Find(Parent))
			{
				const FDreamCityDistrictRules& Rules = Definition.Districts[*District];
				return Rules.FillPosition.IsSet() ? Rules.FillPosition : Rules.Position;
			}
			return FDreamCitySourcePosition();
		}

		FDreamCitySourcePosition CutBy(const int32 District) const
		{
			const FDreamCityDistrictRules& Rules = Definition.Districts[District];
			return Rules.LotsPosition.IsSet() ? Rules.LotsPosition : Rules.Position;
		}
	};

	/** The layout's diagnostics said against the .dct, each at the first thing it is about that has a place there. */
	void PlaceLayoutDiagnostics(TArray<FDreamCityDiagnostic>& Diagnostics, const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout, const FDreamCityOrigins& Origins)
	{
		const FLayoutPlaces Places(City.Definition, Layout, Origins);
		for (FDreamCityDiagnostic& Diagnostic : Diagnostics)
		{
			if (!Diagnostic.File.IsEmpty())
			{
				continue;
			}
			Diagnostic.File = City.File;
			for (const FDreamCityId& Id : Diagnostic.Ids)
			{
				const FDreamCitySourcePosition At = Places.Of(Id);
				if (At.IsSet())
				{
					Diagnostic.Line = At.Line;
					Diagnostic.Column = At.Column;
					break;
				}
			}
		}
	}

	/** A struct as reflection writes it -- every field, whatever is added to it later -- boiled down into Hash. */
	template <typename T>
	void Absorb(FXxHash64Builder& Hash, T Item)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		T::StaticStruct()->SerializeBin(Writer, &Item);
		const int32 Size = Bytes.Num();
		Hash.Update(&Size, sizeof(Size));
		Hash.Update(Bytes.GetData(), Bytes.Num());
	}

	/** What growing a lot reads of its grammar: the grammar, whole, and the kit it names, whole. */
	uint64 GrammarFingerprint(const FDreamCityGrammarIR& Grammar, const FDreamCityKit* Kit)
	{
		FXxHash64Builder Hash;
		Absorb(Hash, Grammar);
		const bool bKit = Kit != nullptr;
		Hash.Update(&bKit, sizeof(bKit));
		if (Kit)
		{
			Absorb(Hash, *Kit);
		}
		return Hash.Finalize().Hash;
	}

	/**
	 * Everything growing a lot reads: the lot, field by field, its grammar and kit (GrammarFingerprint), and whether it is
	 * grown for an offline render, the only option a build sets. A field added to a lot or to an edge of it has to go in
	 * here too.
	 */
	uint64 LotFingerprint(const FDreamCityLot& Lot, const uint64 Grammar, const uint64 Variants, const bool bOffline)
	{
		FDreamCityFingerprint Fingerprint;
		Fingerprint.Put(Lot.Id);
		Fingerprint.Put(Lot.Face);
		Fingerprint.Put(Lot.District);
		Fingerprint.Put(Lot.FrontageEdge);
		Fingerprint.Put(Lot.Ordinal);
		Fingerprint.Put(Lot.bInner);
		Fingerprint.Put(Lot.bPositionAnchored);
		Fingerprint.Put(Lot.Seed);
		Fingerprint.Put(Lot.Building);
		Fingerprint.Put(Lot.Polygon);
		Fingerprint.Put(Lot.Edges.Num());
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			Fingerprint.Put(static_cast<uint8>(Edge.Category));
			Fingerprint.Put(Edge.Neighbor);
			Fingerprint.Put(Edge.Party);
			Fingerprint.Put(Edge.PartySeed);
			Fingerprint.Put(Edge.bOwnsParty);
			Fingerprint.Put(Edge.PartyBottom);
			Fingerprint.Put(Edge.PartyTop);
			Fingerprint.Put(Edge.Tags);
		}
		Fingerprint.Put(Lot.BaseZ);
		Fingerprint.Put(Lot.Grammar);
		Fingerprint.Put(Lot.Yard);
		Fingerprint.Put(Lot.Values);
		Fingerprint.Put(Lot.Fields);
		Fingerprint.Put(Lot.Use);
		Fingerprint.Put(Lot.Story);
		// Not its Address: a lot is numbered once its building's doors meet their streets, after it has grown, and no grammar
		// reads it. Nor its Region or FacesRegions: what keeps its doors locked while its region is shut, and no grammar reads
		// them -- a region drawn anew grows nothing again. A grammar that comes to read them puts them here.
		Fingerprint.Put(Grammar);
		Fingerprint.Put(bOffline);
		return Fingerprint.Finish();
	}

	/** How long a piece of street may be before it is cut, so that set on the ground it follows it, cm. */
	constexpr double GroundStep = 500.0;

	void SetOnGround(FVector& Point, const IDreamCityGround& Ground)
	{
		double Z = 0;
		if (Ground.Height(FVector2D(Point), Z))
		{
			Point.Z = Z;
		}
	}

	/** How far past where its junction cuts it a road eases from its junction's face to the ground's height, cm, at least; and
	 *  how much further for each unit the road's grade there parts from the face's along it, up to MostEase in all: a road
	 *  meeting a face steeply eases in over a longer vertical curve. */
	constexpr double JunctionEase = 1500.0;
	constexpr double EaseGrowth = 25000.0;
	constexpr double MostEase = 4000.0;

	/** How far either way of a node a junction reads the ground's slope, and a road its grade past its cut, cm. */
	constexpr double SlopeReach = 1500.0;

	/** How steeply a junction's face may lean with the main road straight through it, and with the ground where none runs
	 *  straight through; and how nearly two roads must run on from each other to be one road through it. */
	constexpr double MostTilt = 0.08;
	constexpr double MostLean = 0.03;
	const double StraightThrough = FMath::Cos(FMath::DegreesToRadians(30.0));

	/** The steepest a road on the ground may climb, by its class, cm per cm: a freeway's gently, a main road's less steeply
	 *  than a street's; 0 for none, a way for people on foot, which climbs in steps. */
	double MaxGrade(const FDreamCityStreetClass& Class)
	{
		return Class.bFoot ? 0.0 : Class.bControlled ? 0.06 : Class.Rank >= 3 ? 0.10 : 0.15;
	}

	/**
	 * The heights along a road on the ground, the one source every part of its surface takes them from. On ground of the
	 * city's own, which is fitted to the roads after: the ground under its centreline, measured every GroundStep and held to
	 * its class's grade, eased past where its junctions cut it to their faces' heights there -- over a longer stretch the more
	 * its grade parts from theirs -- and one height across, the road level from kerb to kerb with its sidewalks, but where it
	 * meets a face that leans across it, leaning with it at its cut and less as it eases away. On ground a level actor gives,
	 * which nothing reshapes: draped, each point at the ground's height under it.
	 */
	struct FRoadHeights
	{
		TArray<FVector2D> Line;
		TArray<double> Along;
		TArray<double> Terrain;
		double StartZ = 0;
		double EndZ = 0;
		double StartCut = 0;
		double EndCut = 0;
		double StartEase = JunctionEase;
		double EndEase = JunctionEase;
		TFunction<double(const FVector2D&)> StartFace;
		TFunction<double(const FVector2D&)> EndFace;
		/** The middle's heights at the samples once eased and held (HoldCentre); empty until then. */
		TArray<double> Centre;
		const IDreamCityGround& Draped;
		bool bDrape = false;

		FRoadHeights(const TArray<FVector>& Centreline, const double InStartZ, const double InEndZ, const IDreamCityGround& Ground, const bool bInDrape)
			: StartZ(InStartZ)
			, EndZ(InEndZ)
			, Draped(Ground)
			, bDrape(bInDrape)
		{
			for (int32 Index = 0; Index < Centreline.Num(); ++Index)
			{
				const FVector2D Point(Centreline[Index]);
				if (Index > 0)
				{
					const FVector2D From(Centreline[Index - 1]);
					const int32 Pieces = FMath::Max(1, FMath::CeilToInt(FVector2D::Distance(From, Point) / GroundStep));
					for (int32 Piece = 1; Piece < Pieces; ++Piece)
					{
						Add(FMath::Lerp(From, Point, static_cast<double>(Piece) / Pieces), Ground);
					}
				}
				Add(Point, Ground);
			}
		}

		void Add(const FVector2D& Point, const IDreamCityGround& Ground)
		{
			Along.Add(Line.IsEmpty() ? 0.0 : Along.Last() + FVector2D::Distance(Line.Last(), Point));
			Line.Add(Point);
			double Z = 0;
			Ground.Height(Point, Z);
			Terrain.Add(Z);
		}

		/** A sample at a station, on the centreline between the two either side of it and at the ground's height between theirs,
		 *  where none lies within a centimetre: the road's heights run straight between its samples and turn only at them, so a
		 *  junction's cut made one is a place they turn, and the road meets its face there as its every strip does. */
		void AddKnot(const double S)
		{
			if (Line.Num() < 2 || S <= Along[0] + 1.0 || S >= Along.Last() - 1.0)
			{
				return;
			}
			const int32 After = Algo::UpperBound(Along, S);
			if (Along[After - 1] > S - 1.0 || Along[After] < S + 1.0)
			{
				return;
			}
			const double T = (S - Along[After - 1]) / (Along[After] - Along[After - 1]);
			const FVector2D Point = FMath::Lerp(Line[After - 1], Line[After], T);
			const double Ground = FMath::Lerp(Terrain[After - 1], Terrain[After], T);
			Line.Insert(Point, After);
			Terrain.Insert(Ground, After);
			Along.Insert(S, After);
		}

		/** Where to cut the piece of a line or a strip of the road from one place to the next, as fractions of the way there, in
		 *  order: where it passes each of the road's samples, so that between two of its points the road's heights run straight;
		 *  draped, every GroundStep. */
		void CutsBetween(const FVector2D& From, const FVector2D& To, TArray<double>& OutCuts) const
		{
			OutCuts.Reset();
			if (bDrape)
			{
				const int32 Pieces = FMath::Max(1, FMath::CeilToInt(FVector2D::Distance(From, To) / GroundStep));
				for (int32 Piece = 1; Piece < Pieces; ++Piece)
				{
					OutCuts.Add(static_cast<double>(Piece) / Pieces);
				}
				return;
			}
			const double A = Station(From);
			const double B = Station(To);
			const double Run = FMath::Abs(B - A);
			if (Run < 2.0)
			{
				return;
			}
			for (const double S : Along)
			{
				const double T = (S - A) / (B - A);
				if (T * Run > 1.0 && (1.0 - T) * Run > 1.0)
				{
					OutCuts.Add(T);
				}
			}
			OutCuts.Sort();
		}

		/** How far along the centreline a point lies, where it comes nearest. */
		double Station(const FVector2D& Point) const
		{
			double Best = TNumericLimits<double>::Max();
			double Station = 0;
			for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
			{
				const FVector2D Segment = Line[Index + 1] - Line[Index];
				const double Length2 = Segment.SizeSquared();
				const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - Line[Index], Segment) / Length2, 0.0, 1.0) : 0.0;
				const double Distance = FVector2D::DistSquared(Point, Line[Index] + Segment * T);
				if (Distance < Best)
				{
					Best = Distance;
					Station = FMath::Lerp(Along[Index], Along[Index + 1], T);
				}
			}
			return Station;
		}

		/** Where on the centreline a station lies. */
		FVector2D PointAt(const double S) const
		{
			if (Line.Num() < 2)
			{
				return Line.IsEmpty() ? FVector2D::ZeroVector : Line[0];
			}
			const int32 After = FMath::Clamp(Algo::UpperBound(Along, S), 1, Along.Num() - 1);
			const double Span = Along[After] - Along[After - 1];
			return FMath::Lerp(Line[After - 1], Line[After], Span > 0 ? FMath::Clamp((S - Along[After - 1]) / Span, 0.0, 1.0) : 0.0);
		}

		/** Holds the ground's samples to a grade, pinned at its start node's height and its end's: forward from the one, then back
		 *  from the other, so no two samples part by more than the grade allows where its nodes are held to it. */
		void HoldToGrade(const double Grade, const double StartNodeZ, const double EndNodeZ)
		{
			if (Grade <= 0 || Terrain.Num() < 2)
			{
				return;
			}
			Terrain[0] = StartNodeZ;
			Terrain.Last() = EndNodeZ;
			for (int32 Index = 1; Index + 1 < Terrain.Num(); ++Index)
			{
				const double Most = Grade * (Along[Index] - Along[Index - 1]);
				Terrain[Index] = FMath::Clamp(Terrain[Index], Terrain[Index - 1] - Most, Terrain[Index - 1] + Most);
			}
			for (int32 Index = Terrain.Num() - 2; Index > 0; --Index)
			{
				const double Most = Grade * (Along[Index + 1] - Along[Index]);
				Terrain[Index] = FMath::Clamp(Terrain[Index], Terrain[Index + 1] - Most, Terrain[Index + 1] + Most);
			}
		}

		/** How far past its cut the road eases from a face to the ground: further the more its grade there parts from the
		 *  face's along it. Toward is 1 from its start, -1 from its end. */
		double EaseFrom(const double Cut, const double Toward, const TFunction<double(const FVector2D&)>& Face) const
		{
			if (Along.IsEmpty())
			{
				return JunctionEase;
			}
			const double Far = FMath::Clamp(Cut + Toward * SlopeReach, 0.0, Along.Last());
			const double Run = FMath::Abs(Far - Cut);
			if (Run < 1.0)
			{
				return JunctionEase;
			}
			const double RoadGrade = (GroundAt(Far) - GroundAt(Cut)) / Run;
			const double FaceGrade = Face ? (Face(PointAt(Far)) - Face(PointAt(Cut))) / Run : 0.0;
			return FMath::Clamp(JunctionEase + EaseGrowth * FMath::Abs(RoadGrade - FaceGrade), JunctionEase, MostEase);
		}

		/** The ground's height at a station, between the samples. */
		double GroundAt(const double S) const
		{
			if (Line.Num() < 2)
			{
				return Terrain.IsEmpty() ? StartZ : Terrain[0];
			}
			const int32 After = FMath::Clamp(Algo::UpperBound(Along, S), 1, Along.Num() - 1);
			const double Span = Along[After] - Along[After - 1];
			return FMath::Lerp(Terrain[After - 1], Terrain[After], Span > 0 ? FMath::Clamp((S - Along[After - 1]) / Span, 0.0, 1.0) : 0.0);
		}

		/** How far the road has eased away from its start's face at a station: 0 to its cut, 1 past its ease. */
		double AwayFromStart(const double S) const
		{
			const double Room = FMath::Max((EndCut - StartCut) * 0.5, 1.0);
			return FMath::SmoothStep(0.0, 1.0, FMath::Clamp((S - StartCut) / FMath::Max(FMath::Min(StartEase, Room), 1.0), 0.0, 1.0));
		}

		double AwayFromEnd(const double S) const
		{
			const double Room = FMath::Max((EndCut - StartCut) * 0.5, 1.0);
			return FMath::SmoothStep(0.0, 1.0, FMath::Clamp((EndCut - S) / FMath::Max(FMath::Min(EndEase, Room), 1.0), 0.0, 1.0));
		}

		/** The middle's height at a station as it eases: its faces' at either end, carried on along it as far as its junctions
		 *  reach, easing to the ground's beyond. */
		double Eased(const double S) const
		{
			double Z = GroundAt(S);
			Z = FMath::Lerp(StartFace ? StartFace(PointAt(S)) : StartZ, Z, AwayFromStart(S));
			Z = FMath::Lerp(EndFace ? EndFace(PointAt(S)) : EndZ, Z, AwayFromEnd(S));
			return Z;
		}

		/** The middle, eased, held again to a grade between its cuts, where it meets its faces: easing from a face that climbs
		 *  more gently than the ground would otherwise climb faster than either, mid-way. */
		void HoldCentre(const double Grade)
		{
			Centre.Reset();
			for (const double S : Along)
			{
				Centre.Add(Eased(S));
			}
			if (Grade <= 0)
			{
				return;
			}
			const auto Inside = [this](const int32 Index) { return Along[Index] > StartCut && Along[Index] < EndCut; };
			for (int32 Index = 1; Index < Centre.Num(); ++Index)
			{
				if (Inside(Index))
				{
					const double Most = Grade * (Along[Index] - Along[Index - 1]);
					Centre[Index] = FMath::Clamp(Centre[Index], Centre[Index - 1] - Most, Centre[Index - 1] + Most);
				}
			}
			for (int32 Index = Centre.Num() - 2; Index >= 0; --Index)
			{
				if (Inside(Index))
				{
					const double Most = Grade * (Along[Index + 1] - Along[Index]);
					Centre[Index] = FMath::Clamp(Centre[Index], Centre[Index + 1] - Most, Centre[Index + 1] + Most);
				}
			}
		}

		/** The road's height at a station, along its middle: as it eases, held where it has been. */
		double At(const double S) const
		{
			if (Centre.Num() != Along.Num() || Along.Num() < 2 || S <= StartCut || S >= EndCut)
			{
				return Eased(S);
			}
			const int32 After = FMath::Clamp(Algo::UpperBound(Along, S), 1, Along.Num() - 1);
			const double Span = Along[After] - Along[After - 1];
			return FMath::Lerp(Centre[After - 1], Centre[After], Span > 0 ? FMath::Clamp((S - Along[After - 1]) / Span, 0.0, 1.0) : 0.0);
		}

		/** How much of a face's lean across the road is left at a station: all of it up to the cut, none past the ease; straight
		 *  between the samples, as the middle's height is. */
		double LeanLeft(const double S, const bool bStart) const
		{
			const auto Left = [this, bStart](const double At) { return 1.0 - (bStart ? AwayFromStart(At) : AwayFromEnd(At)); };
			if (Along.Num() < 2 || S <= StartCut || S >= EndCut)
			{
				return Left(S);
			}
			const int32 After = FMath::Clamp(Algo::UpperBound(Along, S), 1, Along.Num() - 1);
			const double Span = Along[After] - Along[After - 1];
			return FMath::Lerp(Left(Along[After - 1]), Left(Along[After]), Span > 0 ? FMath::Clamp((S - Along[After - 1]) / Span, 0.0, 1.0) : 0.0);
		}

		/** Its height at a point of its surface: its middle's there, and where a face it meets leans across it, the lean across
		 *  with it, fading as the road eases away. Between two samples it runs straight along the road, and across it too. */
		double AtPoint(const FVector2D& Point) const
		{
			const double S = Station(Point);
			double Z = At(S);
			const FVector2D Middle = PointAt(S);
			if (StartFace)
			{
				Z += (StartFace(Point) - StartFace(Middle)) * LeanLeft(S, true);
			}
			if (EndFace)
			{
				Z += (EndFace(Point) - EndFace(Middle)) * LeanLeft(S, false);
			}
			return Z;
		}

		void Set(FVector& Point) const
		{
			if (bDrape)
			{
				double Z = Point.Z;
				Draped.Height(FVector2D(Point), Z);
				Point.Z = Z;
				return;
			}
			Point.Z = AtPoint(FVector2D(Point));
		}

		void Set(TArray<FVector>& Points) const
		{
			for (FVector& Point : Points)
			{
				Set(Point);
			}
		}
	};

	/** A line cut where it passes the road's samples (FRoadHeights::CutsBetween) and given the road's heights: it lies on every
	 *  strip of the road, cut there too, not through them where the road turns between two of its points. */
	void SetOnRoad(TArray<FVector>& Line, const FRoadHeights& Heights)
	{
		TArray<FVector> Cut;
		TArray<double> Cuts;
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			if (Index > 0)
			{
				Heights.CutsBetween(FVector2D(Line[Index - 1]), FVector2D(Line[Index]), Cuts);
				for (const double Along : Cuts)
				{
					Cut.Add(FMath::Lerp(Line[Index - 1], Line[Index], Along));
				}
			}
			Cut.Add(Line[Index]);
		}
		Heights.Set(Cut);
		Line = MoveTemp(Cut);
	}

	/** A strip cut across where its rows' middles pass the road's samples (FRoadHeights::CutsBetween), its texture coordinates
	 *  following, and given the road's heights: one strip laid over another, the paint over the carriageway, lies on it. */
	void SetOnRoad(FDreamCityRoadStrip& Strip, const FRoadHeights& Heights)
	{
		const int32 Count = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		const bool bUVs = Strip.LeftUV.Num() >= Count && Strip.RightUV.Num() >= Count;
		FDreamCityRoadStrip Cut;
		TArray<double> Cuts;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Index > 0)
			{
				Heights.CutsBetween(FVector2D(Strip.Left[Index - 1] + Strip.Right[Index - 1]) * 0.5, FVector2D(Strip.Left[Index] + Strip.Right[Index]) * 0.5, Cuts);
				for (const double Along : Cuts)
				{
					Cut.Left.Add(FMath::Lerp(Strip.Left[Index - 1], Strip.Left[Index], Along));
					Cut.Right.Add(FMath::Lerp(Strip.Right[Index - 1], Strip.Right[Index], Along));
					if (bUVs)
					{
						Cut.LeftUV.Add(FMath::Lerp(Strip.LeftUV[Index - 1], Strip.LeftUV[Index], Along));
						Cut.RightUV.Add(FMath::Lerp(Strip.RightUV[Index - 1], Strip.RightUV[Index], Along));
					}
				}
			}
			Cut.Left.Add(Strip.Left[Index]);
			Cut.Right.Add(Strip.Right[Index]);
			if (bUVs)
			{
				Cut.LeftUV.Add(Strip.LeftUV[Index]);
				Cut.RightUV.Add(Strip.RightUV[Index]);
			}
		}
		// Each row at the road's heights: level across, but leaning with a face that leans across it near its junction; or
		// draped.
		Heights.Set(Cut.Left);
		Heights.Set(Cut.Right);
		Strip = MoveTemp(Cut);
	}

	/** The lowest ground under a polygon's corners; Fallback where there is none. */
	double LowestGround(TConstArrayView<FVector2D> Polygon, const IDreamCityGround& Ground, const double Fallback)
	{
		double Lowest = TNumericLimits<double>::Max();
		for (const FVector2D& Corner : Polygon)
		{
			double Z = 0;
			if (Ground.Height(Corner, Z))
			{
				Lowest = FMath::Min(Lowest, Z);
			}
		}
		return Lowest == TNumericLimits<double>::Max() ? Fallback : Lowest;
	}

	/**
	 * Node heights held so no road on the ground climbs faster than its class allows from one end to the other: a road too
	 * steep for it brings its ends toward each other, the excess shared between them, until none is too steep, a few dozen
	 * rounds at most. A node a raised or sunken road meets stays where it is.
	 */
	void HoldNodesToGrade(FDreamCityNetwork& Network, const TFunctionRef<double(FName)> MaxGradeOf)
	{
		TArray<bool> bFixed;
		bFixed.Init(false, Network.Nodes.Num());
		for (const FDreamCitySubEdge& Sub : Network.SubEdges)
		{
			if (Sub.Layer != 0)
			{
				for (const int32 Node : { Sub.StartNode, Sub.EndNode })
				{
					if (bFixed.IsValidIndex(Node))
					{
						bFixed[Node] = true;
					}
				}
			}
		}
		for (int32 Round = 0; Round < 32; ++Round)
		{
			bool bMoved = false;
			for (const FDreamCitySubEdge& Sub : Network.SubEdges)
			{
				const double Grade = Sub.Layer == 0 ? MaxGradeOf(Sub.Class) : 0.0;
				if (Grade <= 0 || !Network.Nodes.IsValidIndex(Sub.StartNode) || !Network.Nodes.IsValidIndex(Sub.EndNode) || Sub.StartNode == Sub.EndNode
					|| (bFixed[Sub.StartNode] && bFixed[Sub.EndNode]))
				{
					continue;
				}
				double Length = 0;
				for (int32 Index = 1; Index < Sub.Points.Num(); ++Index)
				{
					Length += FVector2D::Distance(FVector2D(Sub.Points[Index - 1]), FVector2D(Sub.Points[Index]));
				}
				double& StartZ = Network.Nodes[Sub.StartNode].Position.Z;
				double& EndZ = Network.Nodes[Sub.EndNode].Position.Z;
				const double Rise = EndZ - StartZ;
				const double Excess = FMath::Abs(Rise) - Grade * Length;
				if (Excess <= 1.0)
				{
					continue;
				}
				const double Share = bFixed[Sub.StartNode] ? 0.0 : bFixed[Sub.EndNode] ? 1.0 : 0.5;
				StartZ += FMath::Sign(Rise) * Excess * Share;
				EndZ -= FMath::Sign(Rise) * Excess * (1.0 - Share);
				bMoved = true;
			}
			if (!bMoved)
			{
				break;
			}
		}
	}

	/**
	 * On ground of its own, each junction on the ground leans with the main road straight through it -- the two roads of the
	 * highest rank that run on from each other -- at the ground's grade along it, MostTilt at most, so that road carries on at
	 * its grade through it and only the roads crossing it ease in; a road's dead end, or the bend where one road becomes the
	 * next, leans along it the same way; elsewhere, where none runs straight through, it leans gently with the ground, MostLean
	 * at most. A node a raised or sunken road meets, and a taper, stay level.
	 */
	void TiltJunctions(FDreamCityLayout& Layout, const IDreamCityGround& Ground, const TFunctionRef<int32(FName)> RankOf)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		FDreamCityStreets& Streets = Layout.Streets;
		const auto GroundAt = [&Ground](const FVector2D& Point)
		{
			double Z = 0;
			Ground.Height(Point, Z);
			return Z;
		};
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityNode& Here = Network.Nodes[Node];
			FDreamCityJunction& Junction = Streets.Junctions[Node];
			Junction.Tilt = FVector2D::ZeroVector;
			if (Here.Layer != 0 || Junction.bMerge)
			{
				continue;
			}
			const FVector2D Center(Here.Position);
			TArray<TPair<FVector2D, int32>> Ways;
			bool bOff = false;
			for (const FDreamCityNodeLink& Link : Here.Links)
			{
				if (!Network.SubEdges.IsValidIndex(Link.SubEdge) || !Streets.Roads.IsValidIndex(Link.SubEdge) || Streets.Roads[Link.SubEdge].Carriageway.IsEmpty())
				{
					continue;
				}
				const FDreamCitySubEdge& Sub = Network.SubEdges[Link.SubEdge];
				if (Sub.Layer != 0)
				{
					bOff = true;
					continue;
				}
				// The way it leaves: toward where it is SlopeReach along, or its far end where it is shorter.
				TArray<FVector> FromNode = Sub.Points;
				if (!Link.bLeaves)
				{
					Algo::Reverse(FromNode);
				}
				FVector2D Toward = FVector2D(FromNode.Last());
				double Walked = 0;
				for (int32 Index = 1; Index < FromNode.Num(); ++Index)
				{
					const double Step = FVector2D::Distance(FVector2D(FromNode[Index - 1]), FVector2D(FromNode[Index]));
					if (Walked + Step >= SlopeReach && Step > 0)
					{
						Toward = FMath::Lerp(FVector2D(FromNode[Index - 1]), FVector2D(FromNode[Index]), (SlopeReach - Walked) / Step);
						break;
					}
					Walked += Step;
				}
				const FVector2D Way = (Toward - Center).GetSafeNormal();
				if (!Way.IsNearlyZero())
				{
					Ways.Emplace(Way, RankOf(Sub.Class));
				}
			}
			if (bOff || Ways.IsEmpty())
			{
				continue;
			}
			// The main road straight through: the pair running on from each other of the highest rank, the straighter first.
			int32 BestA = INDEX_NONE;
			int32 BestB = INDEX_NONE;
			int32 BestRank = TNumericLimits<int32>::Lowest();
			double BestDot = 0;
			for (int32 A = 0; A < Ways.Num(); ++A)
			{
				for (int32 B = A + 1; B < Ways.Num(); ++B)
				{
					const double Dot = FVector2D::DotProduct(Ways[A].Key, Ways[B].Key);
					const int32 Rank = FMath::Min(Ways[A].Value, Ways[B].Value);
					if (Dot <= -StraightThrough && (Rank > BestRank || (Rank == BestRank && Dot < BestDot)))
					{
						BestA = A;
						BestB = B;
						BestRank = Rank;
						BestDot = Dot;
					}
				}
			}
			if (BestA == INDEX_NONE && Ways.Num() <= 2)
			{
				BestA = 0;
				BestB = Ways.Num() - 1;
			}
			if (BestA != INDEX_NONE)
			{
				const FVector2D Through = BestA == BestB ? Ways[BestA].Key : (Ways[BestA].Key - Ways[BestB].Key).GetSafeNormal();
				const double Grade = (GroundAt(Center + Through * SlopeReach) - GroundAt(Center - Through * SlopeReach)) / (2.0 * SlopeReach);
				Junction.Tilt = Through * FMath::Clamp(Grade, -MostTilt, MostTilt);
			}
			else
			{
				const FVector2D Slope((GroundAt(Center + FVector2D(SlopeReach, 0.0)) - GroundAt(Center - FVector2D(SlopeReach, 0.0))) / (2.0 * SlopeReach),
					(GroundAt(Center + FVector2D(0.0, SlopeReach)) - GroundAt(Center - FVector2D(0.0, SlopeReach))) / (2.0 * SlopeReach));
				Junction.Tilt = Slope.GetClampedToMaxSize(MostLean);
			}
		}
	}

	/**
	 * A layout set on the ground: the ground layer's nodes and roads at its height (their points only moved, since a
	 * place along a road is counted in its points), their surfaces and paint cut so they follow it, and each piece of
	 * town wall at the lowest ground under its corners. Lots were projected before zoning drew their heights.
	 * Raised and sunken layers keep their own heights. On ground of its own, which is fitted to the roads after, the roads are
	 * held to their classes' grades and their junctions lean with the main roads through them.
	 */
	void SetOnGround(FDreamCityLayout& Layout, const IDreamCityGround& Ground, const bool bFitted, const TFunctionRef<double(FName)> MaxGradeOf,
		const TFunctionRef<int32(FName)> RankOf)
	{
		FDreamCityNetwork& Network = Layout.Network;
		for (FDreamCityNode& Node : Network.Nodes)
		{
			if (Node.Layer == 0)
			{
				SetOnGround(Node.Position, Ground);
			}
		}
		if (bFitted)
		{
			HoldNodesToGrade(Network, MaxGradeOf);
			TiltJunctions(Layout, Ground, RankOf);
		}
		TSet<FDreamCityId> Raised;
		for (FDreamCityParentEdge& Parent : Network.ParentEdges)
		{
			for (FVector& Point : Parent.Points)
			{
				if (Parent.Layer == 0)
				{
					SetOnGround(Point, Ground);
				}
			}
		}
		for (FDreamCitySubEdge& Sub : Network.SubEdges)
		{
			const bool bOnGround = !Network.ParentEdges.IsValidIndex(Sub.ParentIndex) || Network.ParentEdges[Sub.ParentIndex].Layer == 0;
			if (!bOnGround)
			{
				Raised.Add(Sub.Id);
				continue;
			}
			for (FVector& Point : Sub.Points)
			{
				SetOnGround(Point, Ground);
			}
		}
		// Every part of a road's surface takes its heights from the road's one profile.
		for (int32 Index = 0; Index < Layout.Streets.Roads.Num() && Index < Network.SubEdges.Num(); ++Index)
		{
			FDreamCityRoadSurface& Road = Layout.Streets.Roads[Index];
			const FDreamCitySubEdge& Sub = Network.SubEdges[Index];
			if (Raised.Contains(Road.SubEdge) || Sub.Points.Num() < 2 || !Network.Nodes.IsValidIndex(Sub.StartNode) || !Network.Nodes.IsValidIndex(Sub.EndNode))
			{
				continue;
			}
			const double StartNodeZ = Network.Nodes[Sub.StartNode].Position.Z;
			const double EndNodeZ = Network.Nodes[Sub.EndNode].Position.Z;
			FRoadHeights Heights(Sub.Points, StartNodeZ, EndNodeZ, Ground, !bFitted);
			Heights.EndCut = Heights.Along.IsEmpty() ? 0.0 : Heights.Along.Last();
			const FDreamCityRoadStrip& Face = Road.Carriageway.Left.IsEmpty() ? Road.LeftSidewalk : Road.Carriageway;
			if (!Face.Left.IsEmpty() && !Face.Right.IsEmpty())
			{
				Heights.StartCut = Heights.Station(FVector2D((Face.Left[0] + Face.Right[0]) * 0.5));
				Heights.EndCut = Heights.Station(FVector2D((Face.Left.Last() + Face.Right.Last()) * 0.5));
				Heights.AddKnot(Heights.StartCut);
				Heights.AddKnot(Heights.EndCut);
			}
			if (bFitted)
			{
				// Held to its class's grade; meeting its junctions' faces at their heights where it is cut, leaning with them.
				Heights.HoldToGrade(MaxGradeOf(Sub.Class), StartNodeZ, EndNodeZ);
				const FDreamCityStreets& Streets = Layout.Streets;
				const int32 StartNode = Sub.StartNode;
				const int32 EndNode = Sub.EndNode;
				Heights.StartFace = [&Streets, StartNode, StartNodeZ](const FVector2D& Point) { return Streets.FaceHeight(StartNode, StartNodeZ, Point); };
				Heights.EndFace = [&Streets, EndNode, EndNodeZ](const FVector2D& Point) { return Streets.FaceHeight(EndNode, EndNodeZ, Point); };
				Heights.StartZ = Heights.StartFace(Heights.PointAt(Heights.StartCut));
				Heights.EndZ = Heights.EndFace(Heights.PointAt(Heights.EndCut));
				Heights.StartEase = Heights.EaseFrom(Heights.StartCut, 1.0, Heights.StartFace);
				Heights.EndEase = Heights.EaseFrom(Heights.EndCut, -1.0, Heights.EndFace);
				Heights.HoldCentre(MaxGradeOf(Sub.Class));
			}
			Road.ForEachStrip([&Heights](FDreamCityRoadStrip& Strip) { SetOnRoad(Strip, Heights); });
			for (FDreamCityRoadMarking& Marking : Road.Markings)
			{
				SetOnRoad(Marking.Points, Heights);
			}
			for (FDreamCityRoadLane& Lane : Road.Lanes)
			{
				SetOnRoad(Lane.Points, Heights);
			}
		}
		// A ramp on the ground meets its freeway level at its nose, as a raised one does; and a raised road meets the faces of
		// the junctions on the ground it comes down to as they now lean.
		DreamCity::FitMerges(Network, Layout.Streets);
		DreamCity::FitLandings(Network, Layout.Streets);
		for (FDreamCityWallPiece& Wall : Layout.Walls)
		{
			Wall.BaseZ = LowestGround(Wall.Area.Outer.Points, Ground, Wall.BaseZ);
		}
		for (FDreamCityGate& Gate : Layout.Gates)
		{
			SetOnGround(Gate.Position, Ground);
		}
	}
}

bool FDreamCityPackages::Resolve(const FStringView Package, const FStringView Extension, FString& OutFile) const
{
	FString Scope;
	FString Rest;
	if (Package.StartsWith(TEXT('@')))
	{
		int32 Slash = INDEX_NONE;
		if (!Package.FindChar(TEXT('/'), Slash))
		{
			return false;
		}
		Scope = FString(Package.Mid(1, Slash - 1));
		Rest = FString(Package.Mid(Slash + 1));
	}
	else if (Package.StartsWith(TEXT("/Game/")))
	{
		Scope = TEXT("Game");
		Rest = FString(Package.Mid(6));
	}
	else
	{
		return false;
	}
	const FString* Root = Roots.Find(Scope);
	if (!Root || Rest.IsEmpty())
	{
		return false;
	}
	OutFile = FPaths::Combine(*Root, Rest);
	if (FPaths::GetExtension(OutFile).IsEmpty())
	{
		OutFile += Extension;
	}
	return true;
}

FString FDreamCityPackages::PackageOf(const FString& File) const
{
	FString Full = FPaths::ConvertRelativePathToFull(File);
	FPaths::NormalizeFilename(Full);
	FString Best;
	int32 BestLength = 0;
	for (const TPair<FString, FString>& Root : Roots)
	{
		FString Directory = FPaths::ConvertRelativePathToFull(Root.Value);
		FPaths::NormalizeDirectoryName(Directory);
		Directory += TEXT("/");
		if (Directory.Len() > BestLength && Full.StartsWith(Directory, ESearchCase::IgnoreCase))
		{
			Best = FString::Printf(TEXT("@%s/%s"), *Root.Key, *Full.Mid(Directory.Len()));
			BestLength = Directory.Len();
		}
	}
	return Best;
}

FDreamCityPackages FDreamCityPackages::Default()
{
	FDreamCityPackages Packages;
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity")))
	{
		Packages.Roots.Add(TEXT("dreamcity"), FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library")));
	}
	Packages.Roots.Add(TEXT("Game"), FPaths::Combine(FPaths::ProjectDir(), TEXT("DCity")));
	return Packages;
}

bool FDreamCityCompiledCity::HasErrors() const
{
	return Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
}

namespace DreamCity::Project
{
	FString Fingerprint(const FStringView Text)
	{
		const FTCHARToUTF8 Utf8(Text.GetData(), Text.Len());
		return FString::Printf(TEXT("%016llx"), FXxHash64::HashBuffer(Utf8.Get(), Utf8.Length()).Hash);
	}

	TArray<FDreamCitySourceChange> ChangedSources(const TMap<FString, FString>& Compiled, const FDreamCityProjectSources& Sources)
	{
		using namespace DreamCityProjectPrivate;
		const FDiskFiles Disk;
		const IDreamCityTextFiles& Files = Sources.Files ? *Sources.Files : static_cast<const IDreamCityTextFiles&>(Disk);
		TArray<FDreamCitySourceChange> Out;
		for (const TPair<FString, FString>& Each : Compiled)
		{
			FString File = Each.Key;
			if (Each.Key.StartsWith(TEXT("@")) && !Sources.Packages.Resolve(Each.Key, FStringView(), File))
			{
				Out.Add({ Each.Key, Each.Key, true });
				continue;
			}
			FString Text;
			if (!Files.Read(File, Text))
			{
				Out.Add({ Each.Key, File, true });
			}
			else if (Fingerprint(Text) != Each.Value)
			{
				Out.Add({ Each.Key, File, false });
			}
		}
		Out.Sort([](const FDreamCitySourceChange& A, const FDreamCitySourceChange& B) { return A.Source < B.Source; });
		return Out;
	}

	FDreamCityCompiledCity CompileCity(const FString& File, const FDreamCityProjectSources& Sources)
	{
		using namespace DreamCityProjectPrivate;
		using namespace DreamCity::DctCodes;
		const FDiskFiles Disk;
		const IDreamCityTextFiles& Files = Sources.Files ? *Sources.Files : static_cast<const IDreamCityTextFiles&>(Disk);
		FDreamCityCompiledCity Out;
		Out.File = File;

		FString Text;
		if (!Files.Read(File, Text))
		{
			Report(Out.Diagnostics, FileNotFound, EDreamCityDiagnosticSeverity::Error, File, TEXT("there is no such file"));
			return Out;
		}
		Out.Sources.Add(SourceOf(Sources.Packages, File), Fingerprint(Text));
		FDreamCityDctResult City = Dct::Compile(Text, Sources.Splines);

		// The grammars it imports, and where each names its kit; and the presets they hold, by names of their own (City.md,
		// Presets): a grammar may be called as a preset is, whichever is imported first. A preset of the city's own -- in a file
		// imported from anywhere but the library -- hides the library's of its name, whichever is imported first, and says so;
		// two of the city's own of one name, or two of the library's, are one too many.
		struct FImportedPreset
		{
			FDreamCityPresetSource Source;
			bool bLibrary = false;
			FDreamCitySourcePosition At;
		};
		TMap<FName, FDreamCitySourcePosition> KitNamedAt;
		TMap<FName, FImportedPreset> Presets;
		for (const FDreamCityDctImport& Import : City.Imports)
		{
			const bool bLibrary = Import.Path.StartsWith(LibraryPackage, ESearchCase::IgnoreCase);
			FString GrammarFile;
			FString GrammarText;
			if (!ReadPackage(Sources, Files, Import.Path, TEXT(".dcg"), File, Import.Position, GrammarFile, GrammarText, Out))
			{
				continue;
			}
			FDreamCityDcgResult Grammars = Dcg::Compile(GrammarText, GrammarFile);
			Attribute(Out.Diagnostics, MoveTemp(Grammars.Diagnostics), GrammarFile);
			for (FDreamCityGrammarIR& Grammar : Grammars.Grammars)
			{
				if (Out.Grammars.Contains(Grammar.Name))
				{
					Report(Out.Diagnostics, DuplicateName, EDreamCityDiagnosticSeverity::Error, GrammarFile,
						FString::Printf(TEXT("grammar %s comes from two imports"), *Grammar.Name.ToString()), Grammars.GrammarPositions.FindRef(Grammar.Name));
					continue;
				}
				KitNamedAt.Add(Grammar.Name, Grammars.KitPositions.FindRef(Grammar.Name));
				Out.Grammars.Add(Grammar.Name, MoveTemp(Grammar));
			}
			for (FDreamCityPresetSource& Preset : Grammars.Presets)
			{
				const FName Name = Preset.Name;
				FImportedPreset Imported{ MoveTemp(Preset), bLibrary, Grammars.PresetPositions.FindRef(Name) };
				FImportedPreset* Earlier = Presets.Find(Name);
				if (!Earlier)
				{
					Presets.Add(Name, MoveTemp(Imported));
					continue;
				}
				if (Earlier->bLibrary == Imported.bLibrary)
				{
					Report(Out.Diagnostics, DuplicateName, EDreamCityDiagnosticSeverity::Error, GrammarFile,
						FString::Printf(TEXT("preset %s comes from two imports"), *Imported.Source.Name.ToString()), Imported.At);
					continue;
				}
				// The city's own stands, said where it is written, naming the library's it hides.
				const FImportedPreset& Own = Imported.bLibrary ? *Earlier : Imported;
				const FImportedPreset& Hidden = Imported.bLibrary ? Imported : *Earlier;
				Report(Out.Diagnostics, PresetHidden, EDreamCityDiagnosticSeverity::Info, Own.Source.File,
					FString::Printf(TEXT("preset %s is the city's own and hides the library's preset %s (%s:%d): Preset = %s takes this one"), *Own.Source.Name.ToString(),
						*Hidden.Source.Name.ToString(), *FPaths::GetCleanFilename(Hidden.Source.File), Hidden.At.Line, *Own.Source.Name.ToString()), Own.At);
				if (!Imported.bLibrary)
				{
					*Earlier = MoveTemp(Imported);
				}
			}
		}

		// The preset it takes (City.md, Presets): written into its text where it says none of it, and the city compiled again as
		// that, as if a hand had written it so; what is said of what the preset wrote is said at the preset's lines.
		const FDreamCityPresetSource* Taken = nullptr;
		if (!City.City.Preset.IsNone())
		{
			const FImportedPreset* Found = Presets.Find(City.City.Preset);
			Taken = Found ? &Found->Source : nullptr;
			if (!Taken)
			{
				Report(Out.Diagnostics, PresetNotFound, EDreamCityDiagnosticSeverity::Warning, File, Out.Grammars.Contains(City.City.Preset)
					? FString::Printf(TEXT("%s is a grammar, a profile or a settle table, not a preset: the city takes none"), *City.City.Preset.ToString())
					: FString::Printf(TEXT("no import holds a preset %s: the city takes none"), *City.City.Preset.ToString()), City.City.PresetPosition);
			}
			else
			{
				TArray<FDreamCityPresetSpan> Spans;
				City = Dct::Compile(Dct::WithPreset(Text, *Taken, Spans), Sources.Splines);
				for (FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
				{
					for (const FDreamCityPresetSpan& Span : Spans)
					{
						if (Diagnostic.Line >= Span.Line && Diagnostic.Line < Span.Line + Span.Lines)
						{
							Diagnostic.File = Taken->File;
							Diagnostic.Line = Span.PresetLine + (Diagnostic.Line - Span.Line);
							break;
						}
					}
				}
			}
		}
		// The imports are resolved here, so the front end's word that they are not is moot.
		City.Diagnostics.RemoveAll([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == ImportNotResolved; });
		Attribute(Out.Diagnostics, MoveTemp(City.Diagnostics), File);
		Out.Definition = MoveTemp(City.City);

		// The kits those grammars are built from.
		TArray<FName> Names;
		Out.Grammars.GetKeys(Names);
		Names.Sort(FNameLexicalLess());
		for (const FName Name : Names)
		{
			const FDreamCityGrammarIR& Grammar = Out.Grammars[Name];
			if (Grammar.Kit.IsEmpty() || Out.Kits.Contains(Grammar.Kit))
			{
				continue;
			}
			FString KitFile;
			FString KitText;
			if (!ReadPackage(Sources, Files, Grammar.Kit, TEXT(".dck"), Grammar.SourceFile, KitNamedAt.FindRef(Name), KitFile, KitText, Out))
			{
				continue;
			}
			FDreamCityDckResult Kits = Dck::Compile(KitText, Sources.Meshes);
			Attribute(Out.Diagnostics, MoveTemp(Kits.Diagnostics), KitFile);
			for (FDreamCityKit& Kit : Kits.Kits)
			{
				const FString KitName = Kit.Name;
				Out.Kits.FindOrAdd(KitName) = MoveTemp(Kit);
			}
			if (!Out.Kits.Contains(Grammar.Kit))
			{
				Report(Out.Diagnostics, PackageNotFound, EDreamCityDiagnosticSeverity::Error, KitFile, FString::Printf(TEXT("there is no kit %s here"), *Grammar.Kit));
			}
		}
		// Each kit as it is drawn in the season the city is dressed for (Kits.md, Seasons): the kit the city keeps, so a city
		// grown at run time draws its pieces as the bake did.
		for (TPair<FString, FDreamCityKit>& Kit : Out.Kits)
		{
			DreamCity::Kit::InSeason(Kit.Value, Out.Definition.Season);
		}
		// And drawn with the palettes and colours the preset gives it, each over the kit's own of that name.
		if (Taken)
		{
			for (const FDreamCityKit& Given : Dct::PresetKits(*Taken, Out.Diagnostics))
			{
				FDreamCityKit* Kit = Out.Kits.Find(Given.Name);
				if (!Kit)
				{
					Report(Out.Diagnostics, PresetNotFound, EDreamCityDiagnosticSeverity::Warning, File,
						FString::Printf(TEXT("preset %s gives kit %s palettes and colours, and the city draws nothing with it"), *Taken->Name.ToString(), *Given.Name), Out.Definition.PresetPosition);
					continue;
				}
				for (const FDreamCityKitPalette& Palette : Given.Palettes)
				{
					const int32 Index = Kit->FindPalette(Palette.Name);
					if (Index == INDEX_NONE)
					{
						Report(Out.Diagnostics, PresetNotFound, EDreamCityDiagnosticSeverity::Warning, File, FString::Printf(TEXT("preset %s gives kit %s a palette %s it does not have"),
							*Taken->Name.ToString(), *Given.Name, *Palette.Name.ToString()), Out.Definition.PresetPosition);
						continue;
					}
					Kit->Palettes[Index] = Palette;
				}
				for (const FDreamCityKitColor& Color : Given.Colors)
				{
					const int32 Index = Kit->FindColor(Color.Name);
					if (Index == INDEX_NONE)
					{
						Report(Out.Diagnostics, PresetNotFound, EDreamCityDiagnosticSeverity::Warning, File, FString::Printf(TEXT("preset %s gives kit %s a colour %s it does not have"),
							*Taken->Name.ToString(), *Given.Name, *Color.Name.ToString()), Out.Definition.PresetPosition);
						continue;
					}
					Kit->Colors[Index] = Color;
				}
			}
		}

		// Grammars the city names that no import holds, said where it first names each; and of them those it builds with,
		// which are run before the city knows its ways out -- a plaza's and a park's dress open ground once it does.
		TArray<FName> Named;
		TMap<FName, FDreamCitySourcePosition> NamedAt;
		TMap<FName, FDreamCitySourcePosition> BuildsAt;
		const auto Note = [&Named, &NamedAt, &BuildsAt](const TArray<TPair<FName, double>>& Grammars, const FDreamCitySourcePosition& At, const bool bBuilds = true)
		{
			for (const TPair<FName, double>& Grammar : Grammars)
			{
				if (!Named.Contains(Grammar.Key))
				{
					Named.Add(Grammar.Key);
					NamedAt.Add(Grammar.Key, At);
				}
				if (bBuilds && !BuildsAt.Contains(Grammar.Key))
				{
					BuildsAt.Add(Grammar.Key, At);
				}
			}
		};
		for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
		{
			Note(District.Grammars, District.GrammarPosition);
		}
		for (const FDreamCityLandmark& Landmark : Out.Definition.Landmarks)
		{
			Note(Landmark.Grammars, Landmark.GrammarPosition);
		}
		for (const FDreamCityWall& Wall : Out.Definition.Walls)
		{
			Note(Wall.Grammars, Out.Definition.DrawnAt.FindRef(Wall.Source));
		}
		for (const FDreamCityRoundaboutDefinition& Roundabout : Out.Definition.Roundabouts)
		{
			Note(Roundabout.Island, Roundabout.IslandPosition);
		}
		for (const FDreamCityRailClass& Rail : Out.Definition.RailClasses)
		{
			if (!Rail.Hall.IsNone())
			{
				Note({ { Rail.Hall, 1.0 } }, Rail.HallPosition);
			}
		}
		if (!Out.Definition.PlazaGrammar.IsNone())
		{
			Note({ { Out.Definition.PlazaGrammar, 1.0 } }, Out.Definition.PlazaGrammarPosition, false);
		}
		if (!Out.Definition.ParkGrammar.IsNone())
		{
			Note({ { Out.Definition.ParkGrammar, 1.0 } }, Out.Definition.ParkGrammarPosition, false);
		}
		for (const FName Name : Named)
		{
			const FDreamCityGrammarIR* Grammar = Out.Grammars.Find(Name);
			if (!Grammar)
			{
				Report(Out.Diagnostics, GrammarNotFound, EDreamCityDiagnosticSeverity::Warning, File,
					FString::Printf(TEXT("no import holds grammar %s: its lots are left open"), *Name.ToString()), NamedAt[Name]);
			}
			else if (Grammar->bProfile)
			{
				Report(Out.Diagnostics, ProfileNotFound, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is a street profile, which a road class names as its Profile; a district, a landmark or a wall names a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (Grammar->bSettle)
			{
				Report(Out.Diagnostics, SettleNotFound, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is a settle table, which a city names as its Settle; a district, a landmark or a wall names a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (Grammar->bBrands)
			{
				Report(Out.Diagnostics, BrandsNotFound, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is a brands table, which a city names as its Brands; a district, a landmark or a wall names a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (Grammar->bAdverts)
			{
				Report(Out.Diagnostics, AdvertsNotFound, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is an adverts table, which a city names as its Adverts; a district, a landmark or a wall names a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (Grammar->bNames)
			{
				Report(Out.Diagnostics, NamesNotFound, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is a names table, which a city or a district names as its Names; a district, a landmark or a wall names a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (Grammar->bYard)
			{
				Report(Out.Diagnostics, NotAYardGrammar, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is a yard grammar, which dresses the ground round buildings and a district names as its Yard; its lots are built with a grammar"), *Name.ToString()),
					NamedAt[Name]);
			}
			else if (BuildsAt.Contains(Name) && DreamCity::Grammar::ReadsNodes(*Grammar))
			{
				Report(Out.Diagnostics, BuildingReadsNodes, EDreamCityDiagnosticSeverity::Warning, File,
					FString::Printf(TEXT("%s reads near.* or vista, which its lots read as nothing near: a building is built before the city knows its ways out; open ground and yards read them"), *Name.ToString()),
					BuildsAt[Name]);
			}
		}

		// The settle table the city names, and the limits its grammars and profiles count against that it does not declare.
		if (!Out.Definition.Settle.IsNone())
		{
			const FName Name = Out.Definition.Settle;
			const FDreamCityGrammarIR* Table = Out.Grammars.Find(Name);
			if (!Table || !Table->bSettle)
			{
				Report(Out.Diagnostics, SettleNotFound, EDreamCityDiagnosticSeverity::Warning, File, !Table
					? FString::Printf(TEXT("no import holds settle table %s: the dressing is settled by the built-in table"), *Name.ToString())
					: FString::Printf(TEXT("%s is a %s, not a settle table: the dressing is settled by the built-in table"), *Name.ToString(), Table->bProfile ? TEXT("profile") : TEXT("grammar")),
					Out.Definition.SettlePosition);
			}
			else
			{
				TArray<FString> Undeclared;
				for (const TPair<FName, FDreamCityGrammarIR>& Grammar : Out.Grammars)
				{
					for (const FDreamCityGrammarRule& Rule : Grammar.Value.Rules)
					{
						for (const FName Limit : Rule.Terminal.Limits)
						{
							if (!Table->Settle.FindLimit(Limit))
							{
								Undeclared.AddUnique(FString::Printf(TEXT("%s, which %s counts against"), *Limit.ToString(), *Grammar.Key.ToString()));
							}
						}
					}
				}
				Undeclared.Sort();
				for (const FString& Each : Undeclared)
				{
					Report(Out.Diagnostics, SettleNotFound, EDreamCityDiagnosticSeverity::Warning, File,
						FString::Printf(TEXT("settle table %s declares no limit %s: nothing holds it"), *Name.ToString(), *Each), Out.Definition.SettlePosition);
				}
			}
		}

		// The names tables the city and its districts name their streets from, and the classes of road a table names the city does
		// not declare.
		{
			TSet<FName> Classes;
			for (const FDreamCityRoadClass& Class : Out.Definition.Classes)
			{
				Classes.Add(Class.Name);
			}
			TSet<FName> Checked;
			const auto CheckNames = [&Out, &File, &Classes, &Checked](const FName Name, const FDreamCitySourcePosition& At)
			{
				if (Name.IsNone())
				{
					return;
				}
				const FDreamCityGrammarIR* Table = Out.Grammars.Find(Name);
				if (!Table || !Table->bNames)
				{
					Report(Out.Diagnostics, NamesNotFound, EDreamCityDiagnosticSeverity::Error, File, !Table
						? FString::Printf(TEXT("no import holds names table %s: the streets it would name have only the names their roads' Titles and the streets block give them"), *Name.ToString())
						: FString::Printf(TEXT("%s is not a names table: the streets it would name have only the names their roads' Titles and the streets block give them"), *Name.ToString()),
						At);
					return;
				}
				if (Checked.Contains(Name))
				{
					return;
				}
				Checked.Add(Name);
				for (const TPair<FName, FString>& Format : Table->Names.Formats)
				{
					if (!Classes.Contains(Format.Key))
					{
						Report(Out.Diagnostics, NamesClassUnknown, EDreamCityDiagnosticSeverity::Warning, File,
							FString::Printf(TEXT("names table %s names the streets of class %s, which the city does not declare: it names none"), *Name.ToString(), *Format.Key.ToString()),
							At);
					}
				}
			};
			CheckNames(Out.Definition.Names, Out.Definition.NamesPosition);
			for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
			{
				CheckNames(District.Names, District.NamesPosition);
			}
		}

		// The brands table the city names; what its districts' shops sell that no brand of it does; and the limits its chains
		// count against that the city's settle table does not declare.
		if (!Out.Definition.Brands.IsNone())
		{
			const FName Name = Out.Definition.Brands;
			const FDreamCityGrammarIR* Table = Out.Grammars.Find(Name);
			if (!Table || !Table->bBrands)
			{
				Report(Out.Diagnostics, BrandsNotFound, EDreamCityDiagnosticSeverity::Warning, File, !Table
					? FString::Printf(TEXT("no import holds brands table %s: its shops are of no brand, their signs written with its words"), *Name.ToString())
					: FString::Printf(TEXT("%s is a %s, not a brands table: its shops are of no brand, their signs written with its words"), *Name.ToString(),
						Table->bSettle ? TEXT("settle table") : Table->bProfile ? TEXT("profile") : TEXT("grammar")),
					Out.Definition.BrandsPosition);
			}
			else
			{
				TSet<FName> Sold;
				for (const FDreamCityBrand& Brand : Table->Brands)
				{
					Sold.Add(Brand.Category);
				}
				TSet<FString> Said;
				for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
				{
					for (const TPair<FName, double>& Shop : District.Shops)
					{
						// A patch takes its district's Shops, and where it said them: said once.
						const FString Key = FString::Printf(TEXT("%d:%d:%s"), District.ShopsPosition.Line, District.ShopsPosition.Column, *Shop.Key.ToString());
						if (!Sold.Contains(Shop.Key) && !Said.Contains(Key))
						{
							Said.Add(Key);
							Report(Out.Diagnostics, NoBrandSells, EDreamCityDiagnosticSeverity::Warning, File,
								FString::Printf(TEXT("no brand of %s sells %s, which %s's Shops names: no shop of it sells that"), *Name.ToString(), *Shop.Key.ToString(), *District.Name.ToString()),
								District.ShopsPosition);
						}
					}
				}
				const FDreamCityGrammarIR* Settle = Out.Definition.Settle.IsNone() ? nullptr : Out.Grammars.Find(Out.Definition.Settle);
				for (const FDreamCityBrand& Brand : Table->Brands)
				{
					if (!Brand.Limit.IsNone() && (!Settle || !Settle->bSettle || !Settle->Settle.FindLimit(Brand.Limit)))
					{
						Report(Out.Diagnostics, SettleNotFound, EDreamCityDiagnosticSeverity::Warning, File, Settle && Settle->bSettle
							? FString::Printf(TEXT("settle table %s declares no limit %s, which brand %s counts against: nothing holds it"), *Out.Definition.Settle.ToString(), *Brand.Limit.ToString(), *Brand.Name.ToString())
							: FString::Printf(TEXT("the city has no settle table to hold limit %s, which brand %s counts against: nothing holds it"), *Brand.Limit.ToString(), *Brand.Name.ToString()),
							Out.Definition.BrandsPosition);
					}
				}
			}
		}

		// The adverts tables the city names, their brands the city's own: an ad of another table's brand has no word to write.
		for (const FName Name : Out.Definition.Adverts)
		{
			const FDreamCityGrammarIR* Table = Out.Grammars.Find(Name);
			if (!Table || !Table->bAdverts)
			{
				Report(Out.Diagnostics, AdvertsNotFound, EDreamCityDiagnosticSeverity::Warning, File, !Table
					? FString::Printf(TEXT("no import holds adverts table %s: none of its pictures is shown"), *Name.ToString())
					: FString::Printf(TEXT("%s is a %s, not an adverts table: none of its pictures is shown"), *Name.ToString(),
						Table->bSettle ? TEXT("settle table") : Table->bBrands ? TEXT("brands table") : Table->bProfile ? TEXT("profile") : TEXT("grammar")),
					Out.Definition.AdvertsPosition);
				continue;
			}
			const FDreamCityGrammarIR* Brands = Out.Definition.Brands.IsNone() ? nullptr : Out.Grammars.Find(Out.Definition.Brands);
			if (Table->Adverts.Brands != Out.Definition.Brands || !Brands || !Brands->bBrands)
			{
				Report(Out.Diagnostics, AdvertOfNoBrand, EDreamCityDiagnosticSeverity::Warning, File, Out.Definition.Brands.IsNone()
					? FString::Printf(TEXT("adverts table %s is of brands table %s, and the city's shops are of none: none of its pictures is shown"), *Name.ToString(), *Table->Adverts.Brands.ToString())
					: FString::Printf(TEXT("adverts table %s is of brands table %s, not the city's %s: none of its pictures is shown"), *Name.ToString(),
						*Table->Adverts.Brands.ToString(), *Out.Definition.Brands.ToString()),
					Out.Definition.AdvertsPosition);
				continue;
			}
			TArray<FString> Strangers;
			for (const FDreamCityAd& Ad : Table->Adverts.Ads)
			{
				if (!Brands->Brands.ContainsByPredicate([&Ad](const FDreamCityBrand& Brand) { return Brand.Name == Ad.Brand; }))
				{
					Strangers.AddUnique(Ad.Brand.ToString());
				}
			}
			for (const FString& Stranger : Strangers)
			{
				Report(Out.Diagnostics, AdvertOfNoBrand, EDreamCityDiagnosticSeverity::Warning, File,
					FString::Printf(TEXT("adverts table %s has an ad of %s, which is no brand of %s: it is not shown"), *Name.ToString(), *Stranger, *Out.Definition.Brands.ToString()),
					Out.Definition.AdvertsPosition);
			}
		}

		// The yard grammars the districts and the landmarks name, said where each first names one.
		TSet<FName> YardsSaid;
		const auto SayYard = [&](const FName Yard, const FDreamCitySourcePosition& Position, const TCHAR* Whose)
		{
			if (Yard.IsNone() || YardsSaid.Contains(Yard))
			{
				return;
			}
			YardsSaid.Add(Yard);
			const FDreamCityGrammarIR* Grammar = Out.Grammars.Find(Yard);
			if (!Grammar)
			{
				Report(Out.Diagnostics, GrammarNotFound, EDreamCityDiagnosticSeverity::Warning, File,
					FString::Printf(TEXT("no import holds yard grammar %s: the ground round its buildings is left as it is"), *Yard.ToString()), Position);
			}
			else if (!Grammar->bYard)
			{
				Report(Out.Diagnostics, NotAYardGrammar, EDreamCityDiagnosticSeverity::Error, File,
					FString::Printf(TEXT("%s is not a yard grammar: a %s's Yard names one written grammar %s(..., Yard = true)"), *Yard.ToString(), Whose, *Yard.ToString()),
					Position);
			}
		};
		for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
		{
			SayYard(District.Yard, District.YardPosition, TEXT("district"));
		}
		for (const FDreamCityLandmark& Landmark : Out.Definition.Landmarks)
		{
			SayYard(Landmark.Yard, Landmark.YardPosition, TEXT("landmark"));
		}

		// The profiles the road classes name, said where each class names it: a street profile for its roads, a corner profile
		// for its corners, a gore profile for its gores.
		enum class EDresses : uint8 { Roads, Corners, Gores };
		const auto Dresses = [](const FDreamCityGrammarIR& Profile)
		{
			return Profile.bCorner ? EDresses::Corners : Profile.bGore ? EDresses::Gores : EDresses::Roads;
		};
		const auto WhatOf = [](const EDresses What)
		{
			return What == EDresses::Corners ? TEXT("corners") : What == EDresses::Gores ? TEXT("gores") : TEXT("roads");
		};
		for (const FDreamCityRoadClass& Class : Out.Definition.Classes)
		{
			for (const EDresses Wanted : { EDresses::Roads, EDresses::Corners, EDresses::Gores })
			{
				const FName Name = Wanted == EDresses::Corners ? Class.Corners : Wanted == EDresses::Gores ? Class.Gores : Class.Profile;
				const FDreamCityGrammarIR* Profile = Name.IsNone() ? nullptr : Out.Grammars.Find(Name);
				if (Name.IsNone() || (Profile && Profile->bProfile && Dresses(*Profile) == Wanted))
				{
					continue;
				}
				const TCHAR* Kind = Wanted == EDresses::Corners ? TEXT("corner profile") : Wanted == EDresses::Gores ? TEXT("gore profile") : TEXT("street profile");
				const TCHAR* Property = Wanted == EDresses::Corners ? TEXT("Corners") : Wanted == EDresses::Gores ? TEXT("Gores") : TEXT("Profile");
				FDreamCityDiagnostic& Diagnostic = Out.Diagnostics.AddDefaulted_GetRef();
				Diagnostic.Code = ProfileNotFound;
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
				Diagnostic.File = File;
				Diagnostic.Line = Wanted == EDresses::Corners ? Class.CornersLine : Wanted == EDresses::Gores ? Class.GoresLine : Class.ProfileLine;
				Diagnostic.Column = Wanted == EDresses::Corners ? Class.CornersColumn : Wanted == EDresses::Gores ? Class.GoresColumn : Class.ProfileColumn;
				Diagnostic.Message = !Profile ? FString::Printf(TEXT("no import holds %s %s, which class %s names"), Kind, *Name.ToString(), *Class.Name.ToString())
					: !Profile->bProfile ? FString::Printf(TEXT("%s is a grammar, not a %s: class %s cannot be dressed with it"), *Name.ToString(), Kind, *Class.Name.ToString())
					: FString::Printf(TEXT("%s dresses %s, not %s: class %s names it as its %s; a corner profile says Corner = true, a gore profile Gore = true"),
						*Name.ToString(), WhatOf(Dresses(*Profile)), WhatOf(Wanted), *Class.Name.ToString(), Property);
			}
		}

		// The profiles the bridges between buildings name, a district's and one drawn by hand: a street profile each.
		const auto BridgeProfile = [&Out, &File](const FName Name, const FDreamCitySourcePosition& Where, const FString& Whose)
		{
			const FDreamCityGrammarIR* Profile = Name.IsNone() ? nullptr : Out.Grammars.Find(Name);
			if (Name.IsNone() || (Profile && Profile->bProfile && !Profile->bCorner && !Profile->bGore))
			{
				return;
			}
			FDreamCityDiagnostic& Diagnostic = Out.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = ProfileNotFound;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
			Diagnostic.File = File;
			Diagnostic.Line = Where.Line;
			Diagnostic.Column = Where.Column;
			Diagnostic.Message = !Profile ? FString::Printf(TEXT("no import holds street profile %s, which %s names"), *Name.ToString(), *Whose)
				: FString::Printf(TEXT("%s is no street profile: %s cannot be dressed with it"), *Name.ToString(), *Whose);
		};
		for (const FDreamCityDistrictRules& District : Out.Definition.Districts)
		{
			BridgeProfile(District.Skybridges.Profile, District.Position, FString::Printf(TEXT("the bridges of district %s"), *District.Name.ToString()));
		}
		for (const FDreamCitySkybridgeDefinition& Bridge : Out.Definition.Skybridges)
		{
			BridgeProfile(Bridge.Profile, Bridge.Position, FString::Printf(TEXT("skybridge %s"), *Bridge.Name.ToString()));
		}
		// And the bus and tram lines their stops.
		for (const FDreamCityLineDefinition& Line : Out.Definition.Routes)
		{
			BridgeProfile(Line.Stop, Line.StopPosition, FString::Printf(TEXT("the stops of line %s"), *Line.Name.ToString()));
		}
		// And the blockades of each kind theirs.
		for (int32 Kind = 0; Kind < UE_ARRAY_COUNT(Out.Definition.BlockadeProfiles); ++Kind)
		{
			static const TCHAR* const Kinds[] = { TEXT("road"), TEXT("walkway"), TEXT("fence"), TEXT("gate") };
			BridgeProfile(Out.Definition.BlockadeProfiles[Kind], Out.Definition.BlockadeProfilePositions[Kind], FString::Printf(TEXT("the %s blockades"), Kinds[Kind]));
		}

		// The zones the level lays over it.
		if (Sources.Zones)
		{
			Zones::Take(*Sources.Zones, Out, File);
		}
		return Out;
	}

	FDreamCityBuiltCity BuildCity(const FDreamCityCompiledCity& City, FDreamCityPCGRunner* Runner, const IDreamCityGround* Ground, const UDreamCityOverrides* Overrides, const bool bOffline,
		FDreamCityBuildCache* Cache)
	{
		using namespace DreamCityProjectPrivate;
		using namespace DreamCity::DctCodes;
		FDreamCityBuiltCity Out;
		Out.bOffline = bOffline;
		double Started = FPlatformTime::Seconds();
		FDreamCityOrigins Origins;
		// Ground the .dct gives as an expression stands in for a level's, where there is none.
		const FDreamCityGroundField Field(City.Definition);
		struct FFieldGround final : IDreamCityGround
		{
			const FDreamCityGroundField& Field;
			explicit FFieldGround(const FDreamCityGroundField& InField) : Field(InField) {}
			virtual bool Height(const FVector2D& Point, double& OutZ) const override
			{
				OutZ = Field.At(Point);
				return true;
			}
		};
		const FFieldGround FieldGround(Field);
		if (Field.IsSet() && City.Definition.Ground.IsEmpty())
		{
			Ground = &FieldGround;
		}
		Out.bOnGround = Ground && (!City.Definition.Ground.IsEmpty() || Field.IsSet());
		TFunction<double(const FDreamCityLot&)> LotBaseZ;
		if (Out.bOnGround)
		{
			LotBaseZ = [Ground](const FDreamCityLot& Lot) { return LowestGround(Lot.Polygon, *Ground, Lot.BaseZ); };
		}
		// Stations moved by hand stand where they were put before the city is laid out, and what is laid with them -- their
		// stairs -- goes with them: as far along their lines as they were put.
		TOptional<FDreamCityDefinition> Moved;
		// The small roads kept are the city's fills where they were kept.
		if (Overrides && (!Overrides->KeptStreets.IsEmpty() || !Overrides->KeptAreas.IsEmpty()))
		{
			Moved.Emplace(City.Definition);
			Moved->KeptStreets = Overrides->KeptStreets;
			Moved->KeptAreas = Overrides->KeptAreas;
		}
		if (Overrides && !Overrides->Stations.IsEmpty())
		{
			if (!Moved)
			{
				Moved.Emplace(City.Definition);
			}
			const FDreamCityId CityId = DreamCity::CityId(City.Definition.City);
			for (FDreamCityStationDefinition& Station : Moved->Stations)
			{
				if (const FDreamCityStationOverride* Put = Overrides->FindStation(DreamCity::Transit::StationId(CityId, Station.Name)))
				{
					Station.Share = Put->Share;
					Station.Along = INDEX_NONE;
					Station.bNear = false;
				}
			}
		}
		Out.Layout = DreamCity::BuildCity(Moved ? *Moved : City.Definition, Runner, &Origins, MoveTemp(LotBaseZ), Cache ? &Cache->Lots : nullptr, Cache ? &Cache->Layout : nullptr);
		if (Out.bOnGround)
		{
			const auto ClassOf = [&City](const FName Name) -> const FDreamCityStreetClass*
			{
				const FDreamCityRoadClass* Found = City.Definition.Classes.FindByPredicate([Name](const FDreamCityRoadClass& Class) { return Class.Name == Name; });
				return Found ? &Found->Street : nullptr;
			};
			SetOnGround(Out.Layout, *Ground, Field.IsSet() && City.Definition.Ground.IsEmpty(),
				[&ClassOf](const FName Name) { const FDreamCityStreetClass* Class = ClassOf(Name); return MaxGrade(Class ? *Class : FDreamCityStreetClass()); },
				[&ClassOf](const FName Name) { const FDreamCityStreetClass* Class = ClassOf(Name); return Class ? Class->Rank : FDreamCityStreetClass().Rank; });
			// What moves along the streets, made again from them as they now lie: on the ground, not at the heights they were
			// drawn at.
			TArray<FName> Controlled;
			for (const FDreamCityRoadClass& Class : City.Definition.Classes)
			{
				if (Class.Street.bControlled)
				{
					Controlled.Add(Class.Name);
				}
			}
			TArray<FDreamCityDeck> Walked = Out.Layout.Decks;
			Walked.Append(Out.Layout.Platforms);
			Out.Layout.Traffic = DreamCity::BuildTraffic(Out.Layout.Network, Out.Layout.Streets, City.Definition.bKeepRight, Controlled, Walked, Out.Layout.Lifts).Traffic;
			// And the lines along them, as they now lie; what the layout said of them it says still.
			Out.Layout.Traffic.Lines = DreamCity::Lines::PlanLines(Out.Layout.Traffic, Out.Layout.Network, Out.Layout.Streets, City.Definition.Routes,
				DreamCity::CityId(City.Definition.City), City.Definition.bKeepRight).Lines;

			// On ground of its own, each lot is a terrace, level at the height its street meets it, the ground fitted to the
			// streets; what stands on a deck stays on it, and the pieces of a building under and over a way through it where
			// the way leaves room.
			if (Field.IsSet() && City.Definition.Ground.IsEmpty())
			{
				const FDreamCityFittedGround Fitted(Out.Layout);
				for (FDreamCityLot& Lot : Out.Layout.Lots)
				{
					FVector2D Middle = FVector2D::ZeroVector;
					for (const FVector2D& Corner : Lot.Polygon)
					{
						Middle += Corner / FMath::Max(Lot.Polygon.Num(), 1);
					}
					if (DreamCity::DeckAt(Out.Layout.Decks, FVector(Middle, Lot.BaseZ), 100.0) != INDEX_NONE || Lot.Values.Contains(DreamCity::LotValues::Through))
					{
						continue;
					}
					const double BaseZ = DreamCity::TerraceHeight(Lot, Fitted);
					if (double* Clearance = Lot.Values.Find(DreamCity::LotValues::Clearance))
					{
						*Clearance += Lot.BaseZ - BaseZ;
					}
					Lot.BaseZ = BaseZ;
				}
			}
		}
		Out.Diagnostics = Out.Layout.Diagnostics;
		PlaceLayoutDiagnostics(Out.Diagnostics, City, Out.Layout, Origins);

		// The lots the city's rules of play keep open (City.md, Rules of play): laid out with nothing to grow on them, before
		// anything grows -- so no way out opens from them, and what is dressed and settled round them is as round open ground. A
		// lot a hand changed is the hand's, kept as it changed it.
		Out.Played.SetNum(City.Definition.Rules.Num());
		if (City.Definition.Rules.ContainsByPredicate([](const FDreamCityPlayRule& Rule) { return Rule.Play == EDreamCityPlay::Open; }))
		{
			TSet<FDreamCityId> Held;
			if (Overrides)
			{
				for (const TPair<FDreamCityId, const FDreamCityLotOverride*>& Each : Overrides->LotsById())
				{
					Held.Add(Each.Key);
				}
				for (const TPair<FDreamCityId, FDreamCityId>& Follows : DreamCity::FollowLots(*Overrides, Out.Layout.Lots))
				{
					Held.Add(Follows.Value);
				}
			}
			DreamCity::Play::OpenLots(Out.Layout, City.Definition.Rules, Held, Out.Played);
		}

		// Lots overridden by hand: another grammar, other lot.* values, or claimed for a building made by hand. An override
		// whose lot is gone applies to the lot like it that stands where its anchor says it stood, as that lot's own.
		TSet<FDreamCityId> LotsMade;
		TMap<FDreamCityId, FDreamCityId> LotsFollowed;
		TMap<FDreamCityId, FDreamCityId> FollowedBy;
		if (Overrides)
		{
			TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides->LotsById();
			LotsFollowed = DreamCity::FollowLots(*Overrides, Out.Layout.Lots);
			for (const TPair<FDreamCityId, FDreamCityId>& Follows : LotsFollowed)
			{
				if (const FDreamCityLotOverride* Override = LotOverrides.FindRef(Follows.Key))
				{
					LotOverrides.Add(Follows.Value, Override);
				}
				FollowedBy.Add(Follows.Value, Follows.Key);
			}
			Out.Followed = LotsFollowed;
			TArray<int32> Reshaped;
			for (int32 LotIndex = 0; LotIndex < Out.Layout.Lots.Num(); ++LotIndex)
			{
				FDreamCityLot& Lot = Out.Layout.Lots[LotIndex];
				LotsMade.Add(Lot.Id);
				const FDreamCityLotOverride* const* Found = LotOverrides.Find(Lot.Id);
				if (!Found)
				{
					continue;
				}
				if (!(*Found)->Grammar.IsNone())
				{
					Lot.Grammar = (*Found)->Grammar;
				}
				Lot.Values.Append((*Found)->Values);
				if ((*Found)->bClaimed)
				{
					// The lot stays where it was cut, with nothing grown on it. It has no height, so that no wall is shared with a
					// building that is not there: the lots beside it build their own.
					Lot.Grammar = NAME_None;
					Lot.Values.Add(DreamCity::LotValues::Height, 0.0);
					Lot.Values.Add(DreamCity::LotValues::Claimed, 1.0);
				}
				// Reshaped by hand: grown on the outline drawn, as itself.
				if ((*Found)->Outline.Num() >= 3 && DreamCity::Lots::Reshape(Lot, (*Found)->Outline))
				{
					Reshaped.Add(LotIndex);
				}
			}
			// And the lots beside those give way.
			if (!Reshaped.IsEmpty())
			{
				DreamCity::Lots::GiveWay(Out.Layout.Lots, Reshaped, Out.Diagnostics);
			}
		}

		// The places the .dct names, each bound to a lot and held to where the bake before put it (City.md, Anchors); the lots
		// it reserves for levels made by hand on them, and the lots its sightlines hold down -- before the lots' heights are
		// shared between their walls and their buildings grow. A reserve drawn anew has its lot reshaped first.
		const TMap<FName, FDreamCityId> ReservesDrawn = ShapeReserves(City, Out.Layout, Out.Diagnostics);
		Out.Anchors = BindAnchors(City, Out.Layout, Out.Diagnostics);
		if (!City.Definition.AnchorsBefore.IsEmpty())
		{
			KeepAnchors(City, City.Definition.AnchorsBefore, Out);
		}
		StageReserves(City, Out, ReservesDrawn);
		HoldSightlines(City, Out);

		if (!City.Definition.ClaimedPlaces.IsEmpty())
		{
			for (FDreamCityLot& Lot : Out.Layout.Lots)
			{
				const TPair<FName, FName>* Place = City.Definition.ClaimedPlaces.Find(Lot.Id);
				const FDreamCityId* Was = Place ? nullptr : FollowedBy.Find(Lot.Id);
				Place = Was ? City.Definition.ClaimedPlaces.Find(*Was) : Place;
				if (Place)
				{
					if (!Place->Key.IsNone())
					{
						Lot.Use = Place->Key;
					}
					Lot.Story = Place->Value;
				}
			}
		}

		// Each lot's shops and their brands (DreamCity::Brands): before the buildings grow, so that their grammars read them.
		{
			const FDreamCityGrammarIR* Brands = City.Definition.Brands.IsNone() ? nullptr : City.Grammars.Find(City.Definition.Brands);
			const FDreamCityGrammarIR* Settle = City.Definition.Settle.IsNone() ? nullptr : City.Grammars.Find(City.Definition.Settle);
			TMap<FDreamCityId, const TArray<TPair<FName, double>>*> ShopsOf;
			for (const FDreamCityDistrictRules& District : City.Definition.Districts)
			{
				if (!District.Shops.IsEmpty())
				{
					ShopsOf.Add(DreamCity::DistrictId(Out.Layout.City, District.Name), &District.Shops);
				}
			}
			DreamCity::Brands::Assign(Out.Layout.Lots, Brands && Brands->bBrands ? TConstArrayView<FDreamCityBrand>(Brands->Brands) : TConstArrayView<FDreamCityBrand>(),
				[&ShopsOf](const FDreamCityLot& Lot)
				{
					const TArray<TPair<FName, double>>* const* Found = ShopsOf.Find(Lot.District);
					return Found ? *Found : nullptr;
				},
				Settle && Settle->bSettle ? &Settle->Settle : nullptr);
		}

		// Where the city numbers its streets from, chained from there: the same streets, each starting at its end nearer it.
		if (City.Definition.bAddressFrom)
		{
			Out.Layout.NamedStreets = DreamCity::NamedStreets::Chain(Out.Layout.Network, false, nullptr, City.Definition.AddressFrom);
		}
		// The streets' names, once the lots say which district each street fronts (City.md, Streets and names); and on their plates
		// and ways out, as a title drawn by hand is.
		DreamCity::StreetNames::Name(City, Out.Layout, Out.Diagnostics);
		DreamCity::StreetNames::TitleParents(Out.Layout);
		// The stops the city gives no title, called by their streets as the names tables say.
		DreamCity::StreetNames::NameStops(City, Out.Layout);

		// The stations the city has, for those moved by hand that it no longer has to be said.
		TSet<FDreamCityId> StationsMade;
		for (const FDreamCityStation& Station : Out.Layout.Transit.Stations)
		{
			StationsMade.Add(Station.Id);
		}

		// Ground placement and hand-edited heights change the shared interval both neighbours build against.
		ResolvePartyTops(Out.Layout.Lots);

		// The city's fields, each lot given those its grammar reads before it grows, as it has them: a pure function of the
		// lot, so a city grown at run time reads what the bake read. The streets read them later, with what the buildings'
		// ways out open among them.
		FDreamCityFields Fields(City.Definition, Out.Layout);
		if (!Fields.IsEmpty())
		{
			TMap<FName, TArray<FName>> ReadBy;
			for (const TPair<FName, FDreamCityGrammarIR>& Each : City.Grammars)
			{
				if (!Each.Value.bProfile)
				{
					ReadBy.Add(Each.Key, Grammar::FieldsRead(Each.Value));
				}
			}
			ParallelFor(Out.Layout.Lots.Num(), [&Out, &Fields, &ReadBy](const int32 Index)
			{
				FDreamCityLot& Lot = Out.Layout.Lots[Index];
				// How far it may advertise, as a value of its own that a grammar reads whether or not its city has the field.
				double Advertising = 0;
				if (Fields.SampleLot(Grammar::AdvertisingField, Lot, Advertising) && Advertising > 0)
				{
					Lot.Values.Add(DreamCity::LotValues::Advertising, Advertising);
				}
				const TArray<FName>* Read = ReadBy.Find(Lot.Grammar);
				if (Read && !Read->IsEmpty())
				{
					Fields.FillLot(Lot, *Read);
				}
			});
		}
		Out.LayoutSeconds = FPlatformTime::Seconds() - Started;
		Started = FPlatformTime::Seconds();

		// What some lots lay in some rounds alone, once nothing more changes what grows on them.
		StageVariants(City, Out);

		// Every lot whose grammar the city holds, each a pure function of the lot, the grammar and the kit.
		static const FDreamCityKit NoKit;
		const TArray<FDreamCityLot>& Lots = Out.Layout.Lots;
		Out.Buildings.SetNum(Lots.Num());
		FDreamCityExpandOptions Options;
		Options.bOffline = bOffline;
		const auto GrammarOf = [&City](const FName Name) { return City.Grammars.Find(Name); };
		FDreamCityGrowCache* Grown = Cache ? &Cache->Buildings : nullptr;
		if (!Grown)
		{
			ParallelFor(Lots.Num(), [&City, &Lots, &Out, &Options, &GrammarOf](const int32 Index)
			{
				const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lots[Index].Grammar);
				if (Grammar)
				{
					const FDreamCityKit* Kit = City.Kits.Find(Grammar->Kit);
					Out.Buildings[Index] = Grammar::ExpandLot(Lots[Index], *Grammar, Kit ? *Kit : NoKit, GrammarOf, Options);
				}
			});
		}
		else
		{
			// A lot whose grammar, kit and own shape are as they were is not grown again: the building it made is taken, and
			// the buildings of the lots a change reaches are grown and kept in their place.
			Grown->BeginBuild();
			ON_SCOPE_EXIT
			{
				Grown->EndBuild();
			};
			TArray<FName> Names;
			for (const FDreamCityLot& Lot : Lots)
			{
				if (City.Grammars.Contains(Lot.Grammar))
				{
					Names.AddUnique(Lot.Grammar);
				}
				for (const FName Laid : { Lot.VariantGrammar, Lot.OverlayGrammar })
				{
					if (!Laid.IsNone() && City.Grammars.Contains(Laid))
					{
						Names.AddUnique(Laid);
					}
				}
			}
			TArray<uint64> NameFingerprints;
			NameFingerprints.SetNumUninitialized(Names.Num());
			ParallelFor(Names.Num(), [&City, &Names, &NameFingerprints](const int32 Index)
			{
				const FDreamCityGrammarIR& Grammar = City.Grammars[Names[Index]];
				NameFingerprints[Index] = GrammarFingerprint(Grammar, City.Kits.Find(Grammar.Kit));
			});
			TMap<FName, uint64> GrammarFingerprints;
			for (int32 Index = 0; Index < Names.Num(); ++Index)
			{
				GrammarFingerprints.Add(Names[Index], NameFingerprints[Index]);
			}

			TArray<uint64> Fingerprints;
			Fingerprints.Init(0, Lots.Num());
			ParallelFor(Lots.Num(), [&Lots, &GrammarFingerprints, &Fingerprints, bOffline](const int32 Index)
			{
				const uint64* Grammar = GrammarFingerprints.Find(Lots[Index].Grammar);
				if (Grammar)
				{
					// And what its variant and overlay grow, if it has them.
					const uint64* Variant = GrammarFingerprints.Find(Lots[Index].VariantGrammar);
					const uint64* Overlay = GrammarFingerprints.Find(Lots[Index].OverlayGrammar);
					Fingerprints[Index] = LotFingerprint(Lots[Index], *Grammar, (Variant ? *Variant : 0) * 31 + (Overlay ? *Overlay : 0), bOffline);
				}
			});

			TArray<FDreamCityGrowCache::FEntry> Fresh;
			Fresh.SetNum(Lots.Num());
			TArray<uint8> Taken;
			Taken.Init(0, Lots.Num());
			ParallelFor(Lots.Num(), [&City, &Lots, &Out, &Options, &GrammarOf, Grown, &Fingerprints, &Fresh, &Taken](const int32 Index)
			{
				const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lots[Index].Grammar);
				if (!Grammar)
				{
					return;
				}
				const uint64 Fingerprint = Fingerprints[Index];
				const FDreamCityGrowCache::FEntry* Kept = Grown->Lots.Find(Lots[Index].Id);
				if (Kept && Kept->Fingerprint == Fingerprint)
				{
					Out.Buildings[Index] = Kept->Building;
					Taken[Index] = 1;
					return;
				}
				const FDreamCityKit* Kit = City.Kits.Find(Grammar->Kit);
				Out.Buildings[Index] = Grammar::ExpandLot(Lots[Index], *Grammar, Kit ? *Kit : NoKit, GrammarOf, Options);
				Fresh[Index].Fingerprint = Fingerprint;
				Fresh[Index].Building = Out.Buildings[Index];
			});
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				if (!City.Grammars.Contains(Lots[Index].Grammar))
				{
					continue;
				}
				if (Taken[Index])
				{
					Grown->Lots[Lots[Index].Id].Build = Grown->Build;
					++Grown->Kept;
					continue;
				}
				Fresh[Index].Build = Grown->Build;
				Grown->Lots.Add(Lots[Index].Id, MoveTemp(Fresh[Index]));
				++Grown->Grown;
			}
		}
		Out.BuildingsSeconds = FPlatformTime::Seconds() - Started;
		Started = FPlatformTime::Seconds();

		// Every road whose class's profile the city holds, and every corner whose roads' classes name a corner profile it
		// holds, each a pure function of its piece of street, the profile and the kit.
		// The bridges between buildings, walked across: from a door at one end to the door at the other.
		DreamCity::WalkSkybridges(Out.Layout.Traffic, Out.Layout.Skybridges);

		const auto ProfileOf = [&City](const FName Profile) { return City.Grammars.Find(Profile); };
		const auto KitOf = [&City](const FString& Kit) { return City.Kits.Find(Kit); };
		// Dressed with their paths, so that what reaches something over a street goes with what stands with it; the paths are
		// let go once that is done.
		FDreamCityExpandOptions Dressing;
		Dressing.bRecordPaths = true;
		// The ways out marked on the buildings made by hand, each its lot's as a grammar's doors are: a landmark's on its lot, a
		// claimed lot's on it, or on the lot it follows.
		{
			TMap<FDreamCityId, const TArray<FDreamCityHandDoor>*> HandDoors;
			for (const FDreamCityLandmark& Landmark : City.Definition.Landmarks)
			{
				if (!Landmark.Doors.IsEmpty())
				{
					HandDoors.Add(DreamCity::LandmarkId(Out.Layout.City, Landmark.Name), &Landmark.Doors);
				}
			}
			for (const TPair<FDreamCityId, TArray<FDreamCityHandDoor>>& Claimed : City.Definition.ClaimedDoors)
			{
				HandDoors.Add(Claimed.Key, &Claimed.Value);
			}
			for (int32 Index = 0; !HandDoors.IsEmpty() && Index < Out.Buildings.Num() && Index < Out.Layout.Lots.Num(); ++Index)
			{
				const FDreamCityId& Lot = Out.Layout.Lots[Index].Id;
				const TArray<FDreamCityHandDoor>* const* Doors = HandDoors.Find(Lot);
				const FDreamCityId* Was = Doors ? nullptr : FollowedBy.Find(Lot);
				Doors = Was ? HandDoors.Find(*Was) : Doors;
				for (const FDreamCityHandDoor& Door : Doors ? **Doors : TArray<FDreamCityHandDoor>())
				{
					FDreamCityGrammarPoint& Point = Out.Buildings[Index].Points.AddDefaulted_GetRef();
					Point.Tags = { Door.bGarage ? DreamCity::PointTags::Drive : DreamCity::PointTags::Door };
					Point.Transform = Door.Transform;
					Point.Instance = FDreamCityIdBuilder(EDreamCityIdKind::Instance, Lot).Text(TEXT("door by hand")).Text(Door.Name).Build();
				}
			}
		}
		// The buildings' ways out, each met to its street: a garage's driveway, a door's path. What they open the profiles read.
		{
			TArray<FDreamCityConnectionAnchor> Anchors;
			for (int32 Index = 0; Index < Out.Buildings.Num() && Index < Out.Layout.Lots.Num(); ++Index)
			{
				for (const FDreamCityGrammarPoint& Point : Out.Buildings[Index].Points)
				{
					const bool bDrive = Point.Tags.Contains(DreamCity::PointTags::Drive);
					if (!bDrive && !Point.Tags.Contains(DreamCity::PointTags::Door))
					{
						continue;
					}
					FDreamCityConnectionAnchor& Anchor = Anchors.AddDefaulted_GetRef();
					const FDreamCityLot& Lot = Out.Layout.Lots[Index];
					Anchor.Source = Point.Instance;
					Anchor.Lot = Lot.Id;
					Anchor.Kind = bDrive ? EDreamCityConnectionKind::Vehicle : EDreamCityConnectionKind::Foot;
					// What a door opens into: as its point says, else a shop where its lot has shops -- it is for Shop, or its district
					// says what its shops sell (DreamCity::Brands) -- else as its lot is for.
					using namespace DreamCity::PointTags;
					Anchor.Door = bDrive ? EDreamCityDoorKind::Other
						: Point.Tags.Contains(Shop) ? EDreamCityDoorKind::Shop
						: Point.Tags.Contains(Home) ? EDreamCityDoorKind::Home
						: Lot.Use == DreamCity::Doors::ShopUse || Lot.Values.FindRef(DreamCity::LotValues::Shops) > 0.0 ? EDreamCityDoorKind::Shop
						: Lot.Use == DreamCity::Doors::HomeUse ? EDreamCityDoorKind::Home
						: EDreamCityDoorKind::Other;
					Anchor.Location = Point.Transform.GetLocation();
					Anchor.Facing = Point.Transform.GetUnitAxis(EAxis::X);
				}
			}
			Out.Layout.Connections = DreamCity::Connections::Connect(Out.Layout, City.Definition.Classes, Anchors, Out.Diagnostics);
			// And how many open onto each side of each street, for the profiles to read.
			Out.Layout.StreetDoors = DreamCity::Doors::Count(Out.Layout);
		}
		// The doors' addresses, now that each meets its street (City.md, Addresses).
		{
			TArray<DreamCity::Addresses::FCrowded> Crowded;
			DreamCity::Addresses::Number(Out.Layout, &Crowded);
			for (const DreamCity::Addresses::FCrowded& Each : Crowded)
			{
				const FDreamCityNamedStreet& Street = Out.Layout.NamedStreets[Each.Street];
				FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
				Said.Code = DreamCity::DctCodes::NumbersCrowded;
				Said.Severity = EDreamCityDiagnosticSeverity::Warning;
				Said.File = City.File;
				Said.Message = FString::Printf(TEXT("%d doors on one side of street %s share the number %d: a Step narrower than %.0f m numbers them apart"),
					Each.Doors, Street.Name.IsEmpty() ? *Street.Id.ToString() : *FString::Printf(TEXT("\"%s\" (%s)"), *Street.Name, *Street.Id.ToString()), Each.Number,
					Street.Numbering.Step / 100.0);
				Said.Ids.Add(Street.Id);
			}
		}
		// Each shop's room (City.md, Rooms): the front of its ground floor, cut from what its building's grammar marked with
		// interior() -- or its footprint -- from its main door in, as deep as what it sells has it. Shops whose grammars mark none
		// said once, counting them.
		{
			const FDreamCityGrammarIR* BrandsGrammar = City.Definition.Brands.IsNone() ? nullptr : City.Grammars.Find(City.Definition.Brands);
			const TConstArrayView<FDreamCityBrand> Brands = BrandsGrammar && BrandsGrammar->bBrands ? TConstArrayView<FDreamCityBrand>(BrandsGrammar->Brands) : TConstArrayView<FDreamCityBrand>();
			TMap<FDreamCityId, const TArray<TPair<FName, double>>*> ShopsOf;
			for (const FDreamCityDistrictRules& District : City.Definition.Districts)
			{
				if (!District.Shops.IsEmpty())
				{
					ShopsOf.Add(DreamCity::DistrictId(Out.Layout.City, District.Name), &District.Shops);
				}
			}
			const TMap<FDreamCityId, TArray<int32>> DoorsByLot = DreamCity::DoorsByLot(Out.Layout.Network, Out.Layout.Connections);
			// The city's life over the library's; and the name of each district, for its shops' hours.
			Out.Life = DreamCity::Life::LibraryDefault();
			DreamCity::Life::Over(Out.Life, City.Definition.Life);
			TMap<FDreamCityId, FName> DistrictNames;
			for (const FDreamCityDistrictRules& District : City.Definition.Districts)
			{
				DistrictNames.Add(DreamCity::DistrictId(Out.Layout.City, District.Name), District.Name);
			}
			// Hours the city gives a category none of its brands sells: no shop keeps them.
			if (!Brands.IsEmpty())
			{
				TSet<FName> Sold;
				for (const FDreamCityBrand& Brand : Brands)
				{
					Sold.Add(Brand.Category);
				}
				for (const FDreamCityOpenHours& Hours : City.Definition.Life.Hours)
				{
					if (!Sold.Contains(Hours.Category) && Hours.Category != DreamCity::Life::Retail)
					{
						FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
						Said.Code = DreamCity::DctCodes::LifeHoursUnsold;
						Said.Severity = EDreamCityDiagnosticSeverity::Warning;
						Said.File = City.File;
						Said.Message = FString::Printf(TEXT("the life block gives %s its hours, but none of the city's brands sells it: no shop keeps them"), *Hours.Category.ToString());
					}
				}
			}
			TArray<FDreamCityId> Guessed;
			for (int32 Index = 0; Index < Out.Layout.Lots.Num() && Index < Out.Buildings.Num(); ++Index)
			{
				const FDreamCityLot& Lot = Out.Layout.Lots[Index];
				const TArray<int32>* Doors = DoorsByLot.Find(Lot.Id);
				if (Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0 || !Doors)
				{
					continue;
				}
				const FName Category = DreamCity::Brands::CategoryOf(Lot, Brands, [&ShopsOf](const FDreamCityLot& Of)
				{
					const TArray<TPair<FName, double>>* const* Found = ShopsOf.Find(Of.District);
					return Found ? *Found : nullptr;
				});
				// Its shop: what it sells, when it is open -- its category's hours in its district, a little late as its seed says
				// -- and its doors into it, the main door first.
				FDreamCityShop Shop;
				Shop.Shop.Lot = Lot.Id;
				Shop.Seed = DreamCity::Life::ShopSeed(Shop.Shop);
				Shop.Category = Category;
				const FDreamCityOpenHours* Hours = DreamCity::Life::HoursOf(Out.Life, Category, DistrictNames.FindRef(Lot.District));
				Shop.Hours = Hours ? DreamCity::Life::HoursCode(Hours->Spans, DreamCity::Life::LateQuarters(Shop.Seed)) : 0;
				for (const int32 Door : *Doors)
				{
					if (Out.Layout.Connections.IsValidIndex(Door) && Out.Layout.Connections[Door].Door == EDreamCityDoorKind::Shop)
					{
						Shop.Doors.Add(Door);
					}
				}
				if (!Shop.Doors.IsEmpty())
				{
					DreamCity::Life::StampHours(Out.Buildings[Index].Instances, Shop.Hours, Lot.Id);
					Out.Shops.Add(MoveTemp(Shop));
				}
				const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lot.Grammar);
				const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
				FDreamCityRoom Room;
				if (DreamCity::Rooms::Cut(Lot, Out.Buildings[Index], Kit, Out.Layout.Connections, *Doors, Category, Room))
				{
					if (Room.bFallback)
					{
						Guessed.Add(Lot.Id);
					}
					// Furnished by the city's room grammar of what its shop sells, else its GenericShop.
					for (const FName Name : { Category, DreamCity::Rooms::GenericShop })
					{
						const FDreamCityGrammarIR* Furnishing = Name.IsNone() ? nullptr : City.Grammars.Find(Name);
						if (Furnishing && Furnishing->bRoom)
						{
							Room.Grammar = Name;
							break;
						}
					}
					Out.Rooms.Add(MoveTemp(Room));
				}
			}
			if (!Guessed.IsEmpty())
			{
				FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
				Said.Code = DreamCity::DctCodes::RoomsGuessed;
				Said.Severity = EDreamCityDiagnosticSeverity::Info;
				Said.File = City.File;
				Said.Message = FString::Printf(TEXT("%d shops' rooms are cut from their buildings' footprints, %.0f cm high: their grammars mark no room with interior()"),
					Guessed.Num(), DreamCity::GrammarIR::RoomHeight);
				Said.Ids = MoveTemp(Guessed);
			}
			// Pieces shown by their shop's hours on a lot with no shop -- no door into one -- keep none: a shutter stays rolled
			// up, what is out while a shop is open stays out (Life.md, Shutters).
			TSet<FDreamCityId> WithShops;
			for (const FDreamCityShop& Shop : Out.Shops)
			{
				WithShops.Add(Shop.Shop.Lot);
			}
			TArray<FDreamCityId> Astray;
			for (int32 Index = 0; Index < Out.Layout.Lots.Num() && Index < Out.Buildings.Num(); ++Index)
			{
				const FDreamCityLot& Lot = Out.Layout.Lots[Index];
				if (!WithShops.Contains(Lot.Id) && Out.Buildings[Index].Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Instance)
					{ return Instance.Shown == EDreamCityShown::Closed || Instance.Shown == EDreamCityShown::Open; }))
				{
					Astray.Add(Lot.Id);
				}
			}
			if (!Astray.IsEmpty())
			{
				FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
				Said.Code = DreamCity::DctCodes::LifeShownNoShop;
				Said.Severity = EDreamCityDiagnosticSeverity::Warning;
				Said.File = City.File;
				Said.Message = FString::Printf(TEXT("%d lots have pieces shown while their shop is shut or open (Shown = Closed, Open) but no shop, no door into one: "
					"their shutters stay rolled up"), Astray.Num());
				Said.Ids = MoveTemp(Astray);
			}
		}
		// The ground round the buildings where zoning dresses it (DreamCityYards.h): each lot's yards and ways out, with the yard
		// grammar its district, a zone over it or its landmark names, and each block's land no lot holds, with its block's. A lot
		// let go of is the hands' now, all of it.
		{
			const auto IsYard = [&City](const FName Name)
			{
				const FDreamCityGrammarIR* Grammar = Name.IsNone() ? nullptr : City.Grammars.Find(Name);
				return Grammar && Grammar->bYard;
			};
			TMap<FDreamCityId, FName> YardBlocks;
			for (const FDreamCityOpenLand& Land : Out.Layout.OpenLand)
			{
				if (IsYard(Land.Yard))
				{
					YardBlocks.Add(Land.Block, Land.Yard);
				}
			}
			if (!YardBlocks.IsEmpty() || Lots.ContainsByPredicate([&IsYard](const FDreamCityLot& Lot) { return IsYard(Lot.Yard); }))
			{
				const TMap<FDreamCityId, const FDreamCityLotOverride*> LotOverrides = Overrides ? Overrides->LotsById() : TMap<FDreamCityId, const FDreamCityLotOverride*>();
				TArray<FDreamCityYardLot> YardLots;
				YardLots.SetNum(Lots.Num());
				for (int32 Index = 0; Index < Lots.Num(); ++Index)
				{
					const FDreamCityLot& Lot = Lots[Index];
					const FDreamCityGrammarOutput& Building = Out.Buildings[Index];
					FDreamCityYardLot& Yard = YardLots[Index];
					for (const FDreamCityGrammarFootprint& Footprint : Building.Footprints)
					{
						Yard.Footprints.Add(Footprint.Points);
					}
					const FDreamCityId* Was = FollowedBy.Find(Lot.Id);
					const FDreamCityLotOverride* Override = LotOverrides.FindRef(Was ? *Was : Lot.Id);
					if (!IsYard(Lot.Yard) || (Override && Override->bDetached))
					{
						continue;
					}
					Yard.Yard = Lot.Yard;
					Yard.bEmpty = Building.Instances.IsEmpty() && Building.Polygons.IsEmpty() && Building.Footprints.IsEmpty();
				}
				TArray<FDreamCityIdentityRecord> Records;
				Out.Layout.Yards = DreamCity::Yards::Lay(Out.Layout, YardLots, YardBlocks, &Records);
				if (!Records.IsEmpty())
				{
					Out.Layout.Identities.Append(MoveTemp(Records));
					Out.Layout.Identities.Sort([](const FDreamCityIdentityRecord& A, const FDreamCityIdentityRecord& B)
					{
						return A.Id != B.Id ? A.Id < B.Id : A.Recipe < B.Recipe;
					});
				}
			}
		}
		// The city's fields, as its profiles read them where they lay a piece: what the ways out and the crossings between
		// junctions open among them.
		TArray<FDreamCityFieldStamp> Openings = DreamCity::Connections::OpeningStamps(Out.Layout.Connections);
		Openings.Append(DreamCity::Connections::CrossingStamps(Out.Layout));
		Fields.AddStamps(MoveTemp(Openings));
		Dressing.Fields = Fields.IsEmpty() ? nullptr : &Fields;
		// What the profiles read as near.<what>: the ways out, crossings, stops, junctions and stations made so far.
		const FDreamCityNodes Nodes(Out.Layout, City.Definition.bKeepRight, City.Definition.Classes);
		Dressing.Nodes = Nodes.IsEmpty() ? nullptr : &Nodes;
		Out.Streets = DreamCity::DressStreets(Out.Layout, City.Definition.Classes, ProfileOf, KitOf, Dressing);
		Out.Streets.Append(DreamCity::DressCorners(Out.Layout, City.Definition.Classes, ProfileOf, KitOf, Dressing));
		Out.Streets.Append(DreamCity::DressGores(Out.Layout, City.Definition.Classes, ProfileOf, KitOf, Dressing));
		Out.Streets.Append(DreamCity::DressSkybridges(Out.Layout, ProfileOf, KitOf, Dressing));
		// The bus and tram stops, each dressed with its line's profile.
		Out.Streets.Append(DreamCity::DressStops(Out.Layout, City.Definition.Routes, City.Definition.bKeepRight, ProfileOf, KitOf, Dressing));
		// The open ground dressed with the city's grammars (City.md, PlazaGrammar and ParkGrammar), each piece of it as a lot of its
		// own; what each grammar said of it is said with the expansions' diagnostics below, at the city's PlazaGrammar or
		// ParkGrammar.
		{
			int32 Open = 0;
			TArray<FDreamCityDressedStreet> Grounds = DreamCity::DressOpenGround(Out.Layout, City.Definition, ProfileOf, KitOf, Dressing, &Open);
			int32 Placed = 0;
			for (const FDreamCityDressedStreet& Piece : Grounds)
			{
				Placed += Piece.Output.Instances.Num();
			}
			if (Open > 0)
			{
				UE_LOG(LogDreamCity, Display, TEXT("Dressed %d of %d pieces of open ground with the city's grammars: %d pieces placed"), Grounds.Num(), Open, Placed);
			}
			Out.Streets.Append(MoveTemp(Grounds));
		}
		// And the ground round the buildings, each yard, way out and piece of a block's open land with the yard grammar it was laid
		// for.
		if (!Out.Layout.Yards.IsEmpty())
		{
			Out.Streets.Append(DreamCity::Yards::Dress(Out.Layout, ProfileOf, KitOf, Dressing));
		}
		// All of it settled among itself as the city's table says (City.md, Settling): what stands where a zone keeps clear,
		// under what is over a street, or too near what was placed before it, moved along its row or left out.
		{
			const auto SlotOf = [&ProfileOf, &KitOf](const FName Profile, const FName Slot) -> const FDreamCityKitSlot*
			{
				const FDreamCityGrammarIR* Grammar = ProfileOf(Profile);
				const FDreamCityKit* Kit = Grammar ? KitOf(Grammar->Kit) : nullptr;
				const int32 Index = Kit ? Kit->FindSlot(Slot) : INDEX_NONE;
				return Index != INDEX_NONE ? &Kit->Slots[Index] : nullptr;
			};
			const FDreamCityCeilings Over = DreamCity::Ceilings(Out.Layout);
			const FDreamCityGrammarIR* Table = City.Definition.Settle.IsNone() ? nullptr : City.Grammars.Find(City.Definition.Settle);
			FDreamCitySettleInputs Settling;
			Settling.Rules = Table && Table->bSettle ? &Table->Settle : nullptr;
			Settling.Table = Settling.Rules ? City.Definition.Settle : NAME_None;
			Settling.Ceilings = &Over;
			Settling.Fields = Dressing.Fields;
			Settling.Classes = City.Definition.Classes;
			Settling.bKeepRight = City.Definition.bKeepRight;
			// The cover the rules of play keep along their roads laid first, as anchors the rest gives way to; and once all is
			// settled, what stands too high where a rule lowers the dressing taken away. Hands come after, at the bake.
			DreamCity::Play::LayCover(Out.Streets, Out.Layout, City.Definition.Rules, SlotOf, Out.Played);
			Out.Settled = DreamCity::Settle(Out.Streets, Out.Layout, Settling, SlotOf);
			DreamCity::Play::CountCover(Out.Streets, City.Definition.Rules, Out.Played);
			DreamCity::Play::Lower(Out.Streets, City.Definition.Rules, SlotOf, Out.Played);
			// The buildings' pieces to carry that stand in the dressing as it stands now left out of them: the two were laid
			// apart and neither saw the other (City.md, Settling).
			{
				TArray<FDreamCityId> LotIds;
				LotIds.Reserve(Out.Layout.Lots.Num());
				for (const FDreamCityLot& Lot : Out.Layout.Lots)
				{
					LotIds.Add(Lot.Id);
				}
				const auto BuildingSlotOf = [&City, &Out](const int32 Building, const FName Slot) -> const FDreamCityKitSlot*
				{
					const FDreamCityGrammarIR* Grammar = Out.Layout.Lots.IsValidIndex(Building) ? City.Grammars.Find(Out.Layout.Lots[Building].Grammar) : nullptr;
					const FDreamCityKit* Kit = Grammar ? City.Kits.Find(Grammar->Kit) : nullptr;
					const int32 Index = Kit ? Kit->FindSlot(Slot) : INDEX_NONE;
					return Index != INDEX_NONE ? &Kit->Slots[Index] : nullptr;
				};
				DreamCity::SettleCarried(Out.Buildings, LotIds, Out.Streets, BuildingSlotOf, SlotOf, Out.Settled);
				for (const FDreamCitySettleCarried& Each : Out.Settled.Carried)
				{
					UE_LOG(LogDreamCity, Log, TEXT("A piece to carry of lot %s at %s left out: it stood %s %s %s"), *Each.Lot.ToString(), *Each.At.ToCompactString(),
						Each.bDoor ? TEXT("in the way of the point") : TEXT("in the dressing's"), *Each.OtherSlot.ToString(), *Each.Other.ToString());
				}
			}
			for (int32 Index = 0; Index < City.Definition.Rules.Num(); ++Index)
			{
				const FDreamCityPlayRule& Rule = City.Definition.Rules[Index];
				FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
				Said.Code = DreamCity::DctCodes::RulePlayed;
				Said.Severity = EDreamCityDiagnosticSeverity::Info;
				Said.File = City.File;
				Said.Line = Rule.Position.Line;
				Said.Column = Rule.Position.Column;
				Said.Message = Out.Played[Index].Summary(Rule);
			}
			UE_LOG(LogDreamCity, Display, TEXT("%s (%.2f s)"), *Out.Settled.Summary(), Out.Settled.Seconds);
			if (Settling.Rules)
			{
				FDreamCityDiagnostic& Said = Out.Diagnostics.AddDefaulted_GetRef();
				Said.Code = Settled;
				Said.Severity = EDreamCityDiagnosticSeverity::Info;
				Said.File = City.File;
				Said.Line = City.Definition.SettlePosition.Line;
				Said.Column = City.Definition.SettlePosition.Column;
				Said.Message = Out.Settled.Summary();
			}
		}
		for (FDreamCityDressedStreet& Street : Out.Streets)
		{
			for (FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Instance.Path.Empty();
			}
			for (FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				Point.Path.Empty();
			}
			for (FDreamCityGrammarPolygon& Polygon : Street.Output.Polygons)
			{
				Polygon.Path.Empty();
			}
		}
		Out.StreetsSeconds = FPlatformTime::Seconds() - Started;

		// The expansions' diagnostics, one per place in a grammar or a profile: a rule that meets the same problem on
		// many lots or roads is said once, counting them all and naming every one, and saying where the first is. What the
		// grammar a city names for its open ground says is said At the city's naming of it -- PlazaGrammar or ParkGrammar --
		// its place in the grammar, if it has one, put before the message: a piece of ground the cut left that no grammar
		// can take has no place in the grammar to be said at.
		TMap<FString, int32> Said;
		TArray<int32> HowMany;
		TArray<const TCHAR*> What;
		const int32 First = Out.Diagnostics.Num();
		const auto Say = [&Said, &HowMany, &What, &Out, &City, First](FDreamCityDiagnostic Diagnostic, const FDreamCityGrammarIR* Grammar, const FDreamCityId& About, const TCHAR* Things,
			const FVector2D& Where, const FDreamCitySourcePosition* At = nullptr)
		{
			Diagnostic.File = Grammar ? Grammar->SourceFile : FString();
			FString Place = FString::Printf(TEXT("%s|%d|%d"), *Diagnostic.File, Diagnostic.Line, Diagnostic.Column);
			if (At && At->IsSet())
			{
				if (Diagnostic.Line > 0)
				{
					Diagnostic.Message = FString::Printf(TEXT("%s:%d:%d: %s"), *FPaths::GetCleanFilename(Diagnostic.File), Diagnostic.Line, Diagnostic.Column, *Diagnostic.Message);
				}
				Diagnostic.File = City.File;
				Diagnostic.Line = At->Line;
				Diagnostic.Column = At->Column;
			}
			const FString Key = FString::Printf(TEXT("%s|%s|%d|%d|%d|%s"), *Diagnostic.File, *Diagnostic.Code, Diagnostic.Line, Diagnostic.Column, static_cast<int32>(Diagnostic.Severity), *Place);
			if (const int32* Found = Said.Find(Key))
			{
				FDreamCityDiagnostic& Earlier = Out.Diagnostics[*Found];
				Earlier.Count += Diagnostic.Count;
				if (!Earlier.Ids.Contains(About))
				{
					Earlier.Ids.Add(About);
					++HowMany[*Found - First];
				}
				return;
			}
			Diagnostic.Ids.AddUnique(About);
			Diagnostic.Message += FString::Printf(TEXT(" (near %.0f m, %.0f m)"), Where.X / 100.0, Where.Y / 100.0);
			Said.Add(Key, Out.Diagnostics.Num());
			HowMany.Add(1);
			What.Add(Things);
			Out.Diagnostics.Add(MoveTemp(Diagnostic));
		};
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(Lots[Index].Grammar);
			for (const FDreamCityDiagnostic& Diagnostic : Out.Buildings[Index].Diagnostics)
			{
				Say(Diagnostic, Grammar, Lots[Index].Id, TEXT("lots"), DreamCity::Polygon::Centroid(Lots[Index].Polygon));
			}
		}
		for (const FDreamCityDressedStreet& Street : Out.Streets)
		{
			const FDreamCityGrammarIR* Profile = City.Grammars.Find(Street.Profile);
			for (const FDreamCityDiagnostic& Diagnostic : Street.Output.Diagnostics)
			{
				if (Street.Source == EDreamCityDressingSource::Yard)
				{
					Say(Diagnostic, Profile, Street.Lot, TEXT("yards"), Street.Ground.Rings.IsEmpty() ? FVector2D::ZeroVector : DreamCity::Polygon::Centroid(Street.Ground.Rings[0]));
				}
				else if (Street.IsGround())
				{
					FVector2D Middle = FVector2D::ZeroVector;
					const TArray<FVector2D>* Ring = Street.Ground.Rings.IsEmpty() ? nullptr : &Street.Ground.Rings[0];
					for (const FVector2D& Point : Ring ? *Ring : TArray<FVector2D>())
					{
						Middle += Point / Ring->Num();
					}
					const FDreamCitySourcePosition* Named = Street.Source == EDreamCityDressingSource::Plaza ? &City.Definition.PlazaGrammarPosition
						: Street.Source == EDreamCityDressingSource::Park ? &City.Definition.ParkGrammarPosition : nullptr;
					Say(Diagnostic, Profile, Street.Lot, TEXT("pieces of ground"), Middle, Named);
				}
				else if (Street.IsBridge())
				{
					const FDreamCitySkybridge& Bridge = Out.Layout.Skybridges[Street.Bridge];
					Say(Diagnostic, Profile, Bridge.Id, TEXT("bridges"), FVector2D((Bridge.From + Bridge.To) * 0.5));
				}
				else if (Street.IsCorner())
				{
					const FDreamCityNode& Node = Out.Layout.Network.Nodes[Street.Node];
					Say(Diagnostic, Profile, Node.Id, TEXT("corners"), FVector2D(Node.Position));
				}
				else if (Street.IsGore())
				{
					const FDreamCityNode& Node = Out.Layout.Network.Nodes[Street.GoreNode];
					Say(Diagnostic, Profile, Node.Id, TEXT("gores"), FVector2D(Node.Position));
				}
				else
				{
					const FDreamCitySubEdge& Road = Out.Layout.Network.SubEdges[Street.SubEdge];
					Say(Diagnostic, Profile, Road.Id, TEXT("roads"), Road.Points.IsEmpty() ? FVector2D::ZeroVector : FVector2D(Road.Points[Road.Points.Num() / 2]));
				}
			}
		}
		for (int32 Index = First; Index < Out.Diagnostics.Num(); ++Index)
		{
			if (HowMany[Index - First] > 1)
			{
				Out.Diagnostics[Index].Message += FString::Printf(TEXT(" (and on %d more %s)"), HowMany[Index - First] - 1, What[Index - First]);
			}
		}

		// Overrides whose lot or piece the city no longer makes: following one like it where their anchor says it stood, else
		// said, and kept for when it makes them again.
		if (Overrides)
		{
			TMap<FDreamCityId, const FDreamCityGrammarInstance*> PiecesMade;
			for (const FDreamCityGrammarOutput& Building : Out.Buildings)
			{
				for (const FDreamCityGrammarInstance& Instance : Building.Instances)
				{
					PiecesMade.Add(Instance.Instance, &Instance);
				}
			}
			const TMap<FDreamCityId, FDreamCityId> PiecesFollowed = DreamCity::FollowPieces(*Overrides, Out.Layout.Lots, Out.Buildings, LotsFollowed);
			Out.Followed.Append(PiecesFollowed);
			for (const FDreamCityLotOverride& Override : Overrides->Lots)
			{
				const FDreamCityId* Now = LotsFollowed.Find(Override.Lot);
				const int32 NowLot = Now ? Out.Layout.FindLot(*Now) : INDEX_NONE;
				if (NowLot != INDEX_NONE)
				{
					Report(Out.Diagnostics, OverrideFollows, EDreamCityDiagnosticSeverity::Info, Overrides->GetPathName(),
						FString::Printf(TEXT("lot %s was %s by hand, and the city no longer makes it: the override follows lot %s, %.1f m from where it stood"),
							*Override.Lot.ToString(), Override.bClaimed ? TEXT("claimed for a building made") : TEXT("overridden"), *Now->ToString(),
							FVector2D::Distance(FVector2D(DreamCity::AnchorOf(Out.Layout.Lots[NowLot]).Where), FVector2D(Override.Anchor.Where)) / 100.0));
					Out.Diagnostics.Last().Ids.Add(Override.Lot);
					Out.Diagnostics.Last().Ids.Add(*Now);
				}
				else if (!LotsMade.Contains(Override.Lot))
				{
					Report(Out.Diagnostics, Override.bClaimed ? ClaimedLotGone : OverriddenLotGone, EDreamCityDiagnosticSeverity::Warning, Overrides->GetPathName(),
						FString::Printf(TEXT("lot %s was %s by hand, and the city no longer makes it"), *Override.Lot.ToString(),
							Override.bClaimed ? TEXT("claimed for a building made") : TEXT("overridden")));
					Out.Diagnostics.Last().Ids.Add(Override.Lot);
				}
			}
			for (const FDreamCityInstanceOverride& Override : Overrides->Instances)
			{
				const FDreamCityId* Now = PiecesFollowed.Find(Override.Instance);
				const FDreamCityGrammarInstance* const* NowPiece = Now ? PiecesMade.Find(*Now) : nullptr;
				if (NowPiece)
				{
					Report(Out.Diagnostics, OverrideFollows, EDreamCityDiagnosticSeverity::Info, Overrides->GetPathName(),
						FString::Printf(TEXT("piece %s was overridden by hand, and the city no longer makes it: the override follows piece %s, %.0f cm from where it stood"),
							*Override.Instance.ToString(), *Now->ToString(), FVector::Distance((*NowPiece)->Transform.GetLocation(), Override.Anchor.Where)));
					Out.Diagnostics.Last().Ids.Add(Override.Instance);
					Out.Diagnostics.Last().Ids.Add(*Now);
				}
				else if (!PiecesMade.Contains(Override.Instance))
				{
					const FString Why = !Override.Lot.IsValid() ? FString()
						: LotsMade.Contains(Override.Lot) ? FString::Printf(TEXT(": its lot %s is grown without it"), *Override.Lot.ToString())
						: FString::Printf(TEXT(", nor its lot %s"), *Override.Lot.ToString());
					Report(Out.Diagnostics, OverriddenPieceGone, EDreamCityDiagnosticSeverity::Warning, Overrides->GetPathName(),
						FString::Printf(TEXT("piece %s was overridden by hand, and the city no longer makes it%s"), *Override.Instance.ToString(), *Why));
					Out.Diagnostics.Last().Ids.Add(Override.Instance);
				}
			}
			for (const FDreamCityStationOverride& Override : Overrides->Stations)
			{
				if (!StationsMade.Contains(Override.Station))
				{
					Report(Out.Diagnostics, MovedStationGone, EDreamCityDiagnosticSeverity::Warning, Overrides->GetPathName(),
						FString::Printf(TEXT("station %s was moved by hand, and the city no longer has it"), *Override.Station.ToString()));
					Out.Diagnostics.Last().Ids.Add(Override.Station);
				}
			}
		}

		// The faces marked point("ad") that show no picture -- no ad of the city's tables of their shape, or of the brand they
		// want -- said once, with how many, at the city's Adverts.
		{
			const TArray<FDreamCityBrand> Brands = BrandsOf(City);
			const TArray<FDreamCityAdverts> Tables = AdvertsOf(City, Brands);
			int32 Faces = 0;
			int32 Bare = 0;
			const auto Look = [&](const TConstArrayView<FDreamCityGrammarPoint> Points, const FDreamCityBrand* Shop)
			{
				const TArray<FDreamCityAdPick> Picks = DreamCity::Adverts::Choose(Points, Shop, Tables, Brands);
				for (int32 Index = 0; Index < Points.Num(); ++Index)
				{
					if (Points[Index].Tags.Contains(DreamCity::Grammar::AdTag))
					{
						++Faces;
						Bare += Picks[Index].IsSet() ? 0 : 1;
					}
				}
			};
			for (int32 Index = 0; Index < Out.Buildings.Num() && Index < Out.Layout.Lots.Num(); ++Index)
			{
				Look(Out.Buildings[Index].Points, DreamCity::Brands::BrandOf(Out.Layout.Lots[Index], Brands));
			}
			for (const FDreamCityDressedStreet& Street : Out.Streets)
			{
				Look(Street.Output.Points, nullptr);
			}
			if (Bare > 0)
			{
				FDreamCityDiagnostic& Unshown = Out.Diagnostics.AddDefaulted_GetRef();
				Unshown.Code = DreamCity::DctCodes::NoAdvert;
				Unshown.Severity = EDreamCityDiagnosticSeverity::Warning;
				Unshown.File = City.File;
				Unshown.Line = City.Definition.AdvertsPosition.Line;
				Unshown.Column = City.Definition.AdvertsPosition.Column;
				Unshown.Count = Bare;
				Unshown.Message = Tables.IsEmpty()
					? FString::Printf(TEXT("%d face(s) marked point(\"ad\") show no picture: the city shows no adverts table of its brands"), Bare)
					: FString::Printf(TEXT("%d of %d face(s) marked point(\"ad\") show no picture: no ad of the city's tables is of their shape, or of the brand they want"), Bare, Faces);
			}
		}

		// The words its signs and its ads write, each drawn once in its atlas of words; those it has no room for said once, by
		// name, at its Brands -- or its Adverts, or the top of the .dct.
		Out.Words = LayWords(City, Out, &Out.WordMaterials);
		const FDreamCitySourcePosition& WordsAt = City.Definition.BrandsPosition.Line > 0 ? City.Definition.BrandsPosition : City.Definition.AdvertsPosition;
		const auto Why = [](const DreamCity::Words::FWord& Word)
		{
			return !DreamCity::Words::FitsACell(Word) ? FString(TEXT("upright, too long for a cell: more than 16 characters")) : Word.bUpright ? FString(TEXT("upright, no room")) : FString(TEXT("no room"));
		};
		// An engine face's words left out of the atlas are written as triangles, said once; a file face's cannot be, nor one
		// with a character its face lacks: each an error.
		TArray<FString> Named;
		TArray<FString> Unwritten;
		for (const DreamCity::Words::FWord& Word : Out.Words.Left)
		{
			if (DreamCity::Lettering::IsFileFace(Word.Font))
			{
				Unwritten.Add(FString::Printf(TEXT("\"%s\" in %s (%s)"), *Word.Text, *Word.Font, *Why(Word)));
				continue;
			}
			Named.Add(FString::Printf(TEXT("\"%s\"%s"), *Word.Text, !DreamCity::Words::FitsACell(Word) ? TEXT(" (upright, too long for a cell: more than 16 characters)")
				: Word.bUpright ? TEXT(" (upright)") : TEXT("")));
		}
		TSet<TPair<FString, FString>> Asked;
		const auto Lacking = [&Asked, &Unwritten](const FString& Text, const FString& Font)
		{
			if (!DreamCity::Lettering::IsFileFace(Font) || Asked.Contains({ Text, Font }))
			{
				return;
			}
			Asked.Add({ Text, Font });
			const FString Missing = DreamCity::Lettering::MissingOf(Text, Font);
			if (!Missing.IsEmpty())
			{
				Unwritten.Add(FString::Printf(TEXT("\"%s\" in %s (no glyph for %s)"), *Text, *Font, *Missing));
			}
		};
		for (const FDreamCityWordCell& Cell : Out.Words.Cells)
		{
			Lacking(Cell.Text, Cell.Font);
		}
		for (const DreamCity::Words::FWord& Word : Out.Words.Left)
		{
			Lacking(Word.Text, Word.Font);
		}
		if (!Named.IsEmpty())
		{
			FDreamCityDiagnostic& Left = Out.Diagnostics.AddDefaulted_GetRef();
			Left.Code = DreamCity::DctCodes::WordsLeft;
			Left.Severity = EDreamCityDiagnosticSeverity::Warning;
			Left.File = City.File;
			Left.Line = WordsAt.Line;
			Left.Column = WordsAt.Column;
			Left.Count = Named.Num();
			Left.Message = FString::Printf(TEXT("the city's atlas of words holds %d words; %d more of its signs and ads, for no room or no cell long enough, are written as triangles: %s"),
				Out.Words.Cells.Num(), Named.Num(), *FString::Join(Named, TEXT(", ")));
		}
		if (!Unwritten.IsEmpty())
		{
			FDreamCityDiagnostic& Bad = Out.Diagnostics.AddDefaulted_GetRef();
			Bad.Code = DreamCity::DctCodes::WordsUnwritten;
			Bad.Severity = EDreamCityDiagnosticSeverity::Error;
			Bad.File = City.File;
			Bad.Line = WordsAt.Line;
			Bad.Column = WordsAt.Column;
			Bad.Count = Unwritten.Num();
			Bad.Message = FString::Printf(TEXT("%d of the city's words in a font file cannot be written: a file face's words are drawn from the atlas alone, every character of them its own: %s"),
				Unwritten.Num(), *FString::Join(Unwritten, TEXT(", ")));
		}

		// Its raised signs' words, each of its look once: made into meshes beside the city when it is baked.
		Out.RaisedWords = LayRaised(City, Out);

		// The characters its door plates write, each drawn once in its atlas of plates; those it has no room for said once, at
		// its Names, the plates with them written as triangles.
		Out.Plates = LayPlates(City, Out, &Out.PlateMaterials);
		if (!Out.Plates.Left.IsEmpty())
		{
			FDreamCityDiagnostic& Left = Out.Diagnostics.AddDefaulted_GetRef();
			Left.Code = DreamCity::DctCodes::PlatesLeft;
			Left.Severity = EDreamCityDiagnosticSeverity::Warning;
			Left.File = City.File;
			Left.Line = City.Definition.NamesPosition.Line;
			Left.Column = City.Definition.NamesPosition.Column;
			Left.Count = Out.Plates.Left.Num();
			Left.Message = FString::Printf(TEXT("the city's atlas of plates holds %d characters; the door plates with any of %d more are written as triangles: %s"),
				DreamCity::Words::MostPlateGlyphs, Out.Plates.Left.Num(), *FString::Join(Out.Plates.Left, TEXT(" ")));
		}
		return Out;
	}

	TArray<FDreamCitySignWords> SignWordsOf(const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout)
	{
		TArray<FDreamCitySignWords> SignWords;
		// The city's, and each district's that says any of its signs' words, face or colour, or whether they are raised.
		const auto Add = [&SignWords](const FDreamCityId& District, const TArray<FString>& Words, const FString& Font, const TOptional<FColor>& Ink, const TOptional<bool>& Raised)
		{
			if (Words.IsEmpty() && Font.IsEmpty() && !Ink.IsSet() && !Raised.IsSet())
			{
				return;
			}
			FDreamCitySignWords& Each = SignWords.AddDefaulted_GetRef();
			Each.District = District;
			Each.Words = Words;
			Each.Font = Font;
			Each.bInk = Ink.IsSet();
			Each.Ink = Ink.Get(FColor::White);
			Each.bRaisedSaid = Raised.IsSet();
			Each.bRaised = Raised.Get(false);
		};
		// The city says only where it raises them: one that does not reads as a city made before.
		Add(FDreamCityId(), City.Definition.SignWords, City.Definition.SignFont, City.Definition.SignInk,
			City.Definition.bRaisedSigns ? TOptional<bool>(true) : TOptional<bool>());
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			Add(DreamCity::DistrictId(Layout.City, District.Name), District.SignWords, District.SignFont, District.SignInk, District.RaisedSigns);
		}
		return SignWords;
	}

	TArray<FDreamCityBrand> BrandsOf(const FDreamCityCompiledCity& City)
	{
		const FDreamCityGrammarIR* Table = City.Definition.Brands.IsNone() ? nullptr : City.Grammars.Find(City.Definition.Brands);
		return Table && Table->bBrands ? Table->Brands : TArray<FDreamCityBrand>();
	}

	TArray<FDreamCityAdverts> AdvertsOf(const FDreamCityCompiledCity& City, const TConstArrayView<FDreamCityBrand> Brands)
	{
		return Brands.IsEmpty() ? TArray<FDreamCityAdverts>()
			: DreamCity::Adverts::TablesOf(City.Definition.Adverts, City.Definition.Brands, [&City](const FName Name) { return City.Grammars.Find(Name); });
	}

	DreamCity::Words::FAtlas LayWords(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, TArray<FDreamCityWordMaterial>* OutMaterials)
	{
		using DreamCity::Words::FWord;
		// Its words as triangles, as a city baked before there were atlases: for setting the two side by side. And, as one baked
		// before they were shaped, by their glyphs' own advances.
		const bool bAtlas = DreamCityProjectWords::CVarWordAtlas.GetValueOnAnyThread();
		const bool bShape = DreamCityProjectWords::CVarShapeWords.GetValueOnAnyThread();
		if (!bAtlas && OutMaterials)
		{
			OutMaterials->Reset();
		}
		if (!bAtlas && !bShape)
		{
			return DreamCity::Words::FAtlas();
		}
		const TArray<FDreamCityBrand> Brands = BrandsOf(City);
		const TArray<FDreamCityAdverts> Tables = AdvertsOf(City, Brands);
		const TArray<FDreamCitySignWords> SignWords = SignWordsOf(City, Built.Layout);
		// Each lot's, and each street's, apart, then all of them in order: the same whatever runs them.
		const int32 Lots = FMath::Min(Built.Buildings.Num(), Built.Layout.Lots.Num());
		TArray<TArray<FWord>> Each;
		TArray<TArray<TPair<FWord, FString>>> Signs;
		TArray<TArray<FString>> Pictures;
		TArray<TArray<TPair<FWord, FString>>> Texts;
		Each.SetNum(Lots + Built.Streets.Num());
		Signs.SetNum(Each.Num());
		Pictures.SetNum(Each.Num());
		Texts.SetNum(Each.Num());
		ParallelFor(Each.Num(), [&](const int32 Index)
		{
			if (Index < Lots)
			{
				const FDreamCityLot& Lot = Built.Layout.Lots[Index];
				const TConstArrayView<FDreamCityGrammarPoint> Points = Built.Buildings[Index].Points;
				TArray<FWord> SignsWords;
				// A sign of no brand in the face its district or city gives.
				const FString Font = DreamCity::SignFontFor(SignWords, Lot);
				DreamCity::SignWordsOf(Lot, Points, DreamCity::SignWordsFor(SignWords, Lot), Brands, SignsWords, &Signs[Index], DreamCity::FDreamCitySignStyle{ Font, {} });
				DreamCity::Adverts::WordsOf(Points, DreamCity::Brands::BrandOf(Lot, Brands), Tables, Brands, Each[Index], &Pictures[Index], &Texts[Index]);
				return;
			}
			// A street's or open ground's signs as signs of the lots they are written as (DreamCity::DressingSignLot).
			const FDreamCityDressedStreet& Street = Built.Streets[Index - Lots];
			TArray<FWord> SignsWords;
			DreamCity::DressingSignWordsOf(Built.Layout, Street, SignWords, Brands, SignsWords, &Signs[Index]);
			DreamCity::Adverts::WordsOf(Street.Output.Points, nullptr, Tables, Brands, Each[Index], &Pictures[Index], &Texts[Index]);
		});
		// A sign's word only where its material reads words from an atlas.
		TMap<FString, bool> Reads;
		const auto ReadsWords = [&Reads](const FString& Material) { return DreamCityProjectWords::ReadsAtlas(Material, Reads); };
		// Every word along a line its signs and ads write, once each, shaped here, on the game thread, as the engine writes text:
		// those the atlas lays and those written as triangles alike, sorted, so the bake writes the same whatever runs it.
		TArray<FDreamCityShapedLine> Shaped;
		if (bShape)
		{
			TArray<TPair<FString, FString>> Lines;
			TSet<TPair<FString, FString>> Seen;
			const auto Add = [&Lines, &Seen](const FWord& Word)
			{
				const TPair<FString, FString> Line(Word.Text.TrimStartAndEnd(), Word.Font);
				if (!Word.bUpright && !Seen.Contains(Line))
				{
					Seen.Add(Line);
					Lines.Add(Line);
				}
			};
			for (int32 Index = 0; Index < Each.Num(); ++Index)
			{
				for (const TPair<FWord, FString>& Sign : Signs[Index])
				{
					Add(Sign.Key);
				}
				for (const FWord& Word : Each[Index])
				{
					Add(Word);
				}
			}
			Shaped = DreamCity::Lettering::ShapeWithEngine(Lines);
			Shaped.Sort([](const FDreamCityShapedLine& A, const FDreamCityShapedLine& B)
			{
				const int32 ByText = A.Text.Compare(B.Text, ESearchCase::CaseSensitive);
				return ByText != 0 ? ByText < 0 : A.Font.Compare(B.Font, ESearchCase::CaseSensitive) < 0;
			});
		}
		if (!bAtlas)
		{
			DreamCity::Words::FAtlas Lines;
			Lines.Shaped = MoveTemp(Shaped);
			return Lines;
		}
		TArray<FWord> All;
		for (int32 Index = 0; Index < Each.Num(); ++Index)
		{
			for (TPair<FWord, FString>& Sign : Signs[Index])
			{
				if (ReadsWords(Sign.Value))
				{
					All.AddUnique(Sign.Key);
				}
			}
			All.Append(Each[Index]);
		}
		DreamCity::Words::FAtlas Laid = DreamCity::Words::Lay(All, Shaped);
		// What reads the atlas: the signs whose words it has, and, where it has any, every picture -- each table keeps one
		// layout of surface, its faces with words and without alike.
		if (OutMaterials)
		{
			// Each material, and each less bold a file face's dense words are drawn in it (DreamCity::Words::BoldenOf).
			TSet<TTuple<FString, float, bool>> Materials;
			for (int32 Index = 0; Index < Each.Num() && !Laid.Cells.IsEmpty(); ++Index)
			{
				for (const TPair<FWord, FString>& Sign : Signs[Index])
				{
					const FDreamCityWordCell* Cell = ReadsWords(Sign.Value) ? DreamCity::Words::Find(Laid.Cells, Sign.Key) : nullptr;
					if (Cell)
					{
						Materials.Add({ Sign.Value, DreamCity::Words::BoldenOf(*Cell), false });
					}
				}
				for (const FString& Picture : Pictures[Index])
				{
					Materials.Add({ Picture, -1.0f, false });
				}
				for (const TPair<FWord, FString>& Text : Texts[Index])
				{
					if (const FDreamCityWordCell* Cell = DreamCity::Words::Find(Laid.Cells, Text.Key))
					{
						Materials.Add({ Text.Value, DreamCity::Words::BoldenOf(*Cell), false });
					}
				}
				// And a raised sign's quad, drawn only far, its letters standing up near (City.md, Raised signs).
				const FDreamCityLot* Lot = Index < Lots ? &Built.Layout.Lots[Index] : nullptr;
				if (Lot && DreamCity::RaisesSigns(SignWords, *Lot))
				{
					TArray<FDreamCityRaisedWord> Raised;
					TArray<TPair<FWord, FString>> RaisedSigns;
					DreamCity::RaisedWordsOf(*Lot, Built.Buildings[Index].Points, DreamCity::SignWordsFor(SignWords, *Lot), Brands, Laid.Cells, Shaped,
						DreamCity::FDreamCitySignStyle{ DreamCity::SignFontFor(SignWords, *Lot), {}, true, {} }, Raised, &RaisedSigns);
					for (const TPair<FWord, FString>& Sign : RaisedSigns)
					{
						const FDreamCityWordCell* Cell = ReadsWords(Sign.Value) ? DreamCity::Words::Find(Laid.Cells, Sign.Key) : nullptr;
						if (Cell)
						{
							Materials.Add({ Sign.Value, DreamCity::Words::BoldenOf(*Cell), true });
						}
					}
				}
			}
			OutMaterials->Reset();
			for (const TTuple<FString, float, bool>& Material : Materials)
			{
				FDreamCityWordMaterial& Made = OutMaterials->AddDefaulted_GetRef();
				Made.Material = Material.Get<0>();
				Made.Bolden = Material.Get<1>();
				Made.bNear = Material.Get<2>();
			}
			OutMaterials->Sort([](const FDreamCityWordMaterial& A, const FDreamCityWordMaterial& B)
			{
				return A.Material != B.Material ? A.Material < B.Material : A.Bolden != B.Bolden ? A.Bolden < B.Bolden : !A.bNear && B.bNear;
			});
		}
		return Laid;
	}

	TArray<FDreamCityRaisedWord> LayRaised(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built)
	{
		TArray<FDreamCityRaisedWord> Out;
		if (Built.Words.Cells.IsEmpty())
		{
			return Out;
		}
		const TArray<FDreamCityBrand> Brands = BrandsOf(City);
		const TArray<FDreamCitySignWords> SignWords = SignWordsOf(City, Built.Layout);
		// Each lot's apart, then all in order.
		const int32 Lots = FMath::Min(Built.Buildings.Num(), Built.Layout.Lots.Num());
		TArray<TArray<FDreamCityRaisedWord>> Each;
		Each.SetNum(Lots);
		ParallelFor(Lots, [&Built, &Brands, &SignWords, &Each](const int32 Index)
		{
			const FDreamCityLot& Lot = Built.Layout.Lots[Index];
			DreamCity::RaisedWordsOf(Lot, Built.Buildings[Index].Points, DreamCity::SignWordsFor(SignWords, Lot), Brands, Built.Words.Cells, Built.Words.Shaped,
				DreamCity::FDreamCitySignStyle{ DreamCity::SignFontFor(SignWords, Lot), {}, DreamCity::RaisesSigns(SignWords, Lot), {} }, Each[Index]);
		});
		for (const TArray<FDreamCityRaisedWord>& Lot : Each)
		{
			for (const FDreamCityRaisedWord& Word : Lot)
			{
				if (!DreamCity::Raised::Find(Out, Word.Text, Word.Font, Word.bUpright, DreamCity::Raised::LookOf(Word)))
				{
					Out.Add(Word);
				}
			}
		}
		Out.Sort([](const FDreamCityRaisedWord& A, const FDreamCityRaisedWord& B)
		{
			const int32 ByText = A.Text.Compare(B.Text, ESearchCase::CaseSensitive);
			if (ByText != 0)
			{
				return ByText < 0;
			}
			const int32 ByFont = A.Font.Compare(B.Font, ESearchCase::CaseSensitive);
			if (ByFont != 0)
			{
				return ByFont < 0;
			}
			if (A.bUpright != B.bUpright)
			{
				return !A.bUpright;
			}
			return A.BevelEm != B.BevelEm ? A.BevelEm < B.BevelEm : A.Steps != B.Steps ? A.Steps < B.Steps : A.BevelDepth < B.BevelDepth;
		});
		return Out;
	}

	DreamCity::Words::FPlateAtlas LayPlates(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, TArray<FString>* OutMaterials)
	{
		if (OutMaterials)
		{
			OutMaterials->Reset();
		}
		if (!DreamCityProjectWords::CVarWordAtlas.GetValueOnAnyThread())
		{
			return DreamCity::Words::FPlateAtlas();
		}
		// What the plate by each door says, and what each building's plates write, each lot's apart, then in order.
		const TArray<FDreamCityDoorPlate> Plates = DreamCity::Addresses::PlatesOf(Built.Layout.Connections, Built.Layout.Addresses, Built.Layout.NamedStreets);
		if (Plates.IsEmpty())
		{
			return DreamCity::Words::FPlateAtlas();
		}
		const int32 Lots = FMath::Min(Built.Buildings.Num(), Built.Layout.Lots.Num());
		TArray<TArray<TPair<FString, FString>>> Each;
		Each.SetNum(Lots);
		ParallelFor(Lots, [&Built, &Plates, &Each](const int32 Index)
		{
			DreamCity::PlateTextsOf(Built.Buildings[Index].Points, Plates, Each[Index]);
		});
		// Those drawn in a material that reads an atlas.
		TMap<FString, bool> Reads;
		TArray<FString> Texts;
		TSet<FString> Materials;
		for (const TArray<TPair<FString, FString>>& Lot : Each)
		{
			for (const TPair<FString, FString>& Plate : Lot)
			{
				if (DreamCityProjectWords::ReadsAtlas(Plate.Value, Reads))
				{
					Texts.Add(Plate.Key);
					Materials.Add(Plate.Value);
				}
			}
		}
		DreamCity::Words::FPlateAtlas Laid = DreamCity::Words::LayPlates(Texts);
		if (OutMaterials && Laid.Glyphs.ContainsByPredicate([](const FDreamCityPlateGlyph& Glyph) { return Glyph.Size.X > 0.0f; }))
		{
			*OutMaterials = Materials.Array();
			OutMaterials->Sort();
		}
		return Laid;
	}
}
