// Copyright DreamMoon. All Rights Reserved.

#include "Roads/DreamCityRoadsEditing.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "DreamCityReevaluation.h"
#include "DreamCityRoadNetwork.h"
#include "Editor.h"
#include "Engine/EngineTypes.h"
#include "Hash/CityHash.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PrimitiveDrawInterface.h"
#include "ScopedTransaction.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityRoadsEditingPrivate
{
	/** Points this near each other are one place, cm. */
	constexpr double SamePlace = 1.0;

	/** The texts the mode wrote, by file: held for the session, so a step to undo always finds its own. */
	TMap<FString, TStrongObjectPtr<UDreamCityRoadsText>>& Texts()
	{
		static TMap<FString, TStrongObjectPtr<UDreamCityRoadsText>> Map;
		return Map;
	}

	/** A file as written, and whether it begins with a byte order mark. */
	bool Load(const FString& File, FString& OutText, bool& bOutMarked)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			return false;
		}
		bOutMarked = Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF;
		return FFileHelper::LoadFileToString(OutText, *File);
	}

	bool Save(const FString& File, const FString& Text, const bool bMarked)
	{
		return FFileHelper::SaveStringToFile(Text, *File, bMarked ? FFileHelper::EEncodingOptions::ForceUTF8 : FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	/** A road as kept, its length, and the point and way of it Along it from its first point. */
	double LengthOf(const FDreamCityKeptStreet& Road)
	{
		const int32 Num = Road.Points.Num();
		const int32 Segments = Num < 2 ? 0 : Road.bClosed ? Num : Num - 1;
		double Sum = 0;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			Sum += FVector2D::Distance(Road.Points[Segment], Road.Points[(Segment + 1) % Num]);
		}
		return Sum;
	}

	void PointAlong(const FDreamCityKeptStreet& Road, const double Along, FVector2D& OutPoint, FVector2D& OutWay)
	{
		const int32 Num = Road.Points.Num();
		const int32 Segments = Num < 2 ? 0 : Road.bClosed ? Num : Num - 1;
		double Walked = 0;
		OutPoint = Num > 0 ? Road.Points[0] : FVector2D::ZeroVector;
		OutWay = FVector2D(1.0, 0.0);
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const FVector2D& From = Road.Points[Segment];
			const FVector2D& To = Road.Points[(Segment + 1) % Num];
			const double Span = FVector2D::Distance(From, To);
			OutWay = (To - From).GetSafeNormal();
			if (Walked + Span >= Along || Segment + 1 == Segments)
			{
				OutPoint = Span > 0 ? FMath::Lerp(From, To, FMath::Clamp((Along - Walked) / Span, 0.0, 1.0)) : From;
				return;
			}
			Walked += Span;
		}
	}

	/** Where a point falls on a road as kept: how far along it, and how far to its left. */
	void Project(const FDreamCityKeptStreet& Road, const FVector2D& Point, double& OutAlong, double& OutLeft)
	{
		const int32 Num = Road.Points.Num();
		const int32 Segments = Num < 2 ? 0 : Road.bClosed ? Num : Num - 1;
		double Best = TNumericLimits<double>::Max();
		double Walked = 0;
		OutAlong = 0;
		OutLeft = 0;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const FVector2D& From = Road.Points[Segment];
			const FVector2D& To = Road.Points[(Segment + 1) % Num];
			const FVector2D AB = To - From;
			const double Span = AB.Size();
			const double T = Span > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - From, AB) / (Span * Span), 0.0, 1.0) : 0.0;
			const FVector2D On = From + AB * T;
			const double Distance = FVector2D::Distance(Point, On);
			if (Distance < Best)
			{
				Best = Distance;
				OutAlong = Walked + Span * T;
				const FVector2D Way = Span > 0 ? AB / Span : FVector2D(1.0, 0.0);
				OutLeft = FVector2D::DotProduct(Point - On, FVector2D(-Way.Y, Way.X));
			}
			Walked += Span;
		}
	}

	/** The middle of a road as kept, and the way it runs there, radians. */
	void Middle(const FDreamCityKeptStreet& Road, FVector2D& OutPoint, double& OutHeading)
	{
		FVector2D Way;
		PointAlong(Road, LengthOf(Road) * 0.5, OutPoint, Way);
		OutHeading = FMath::Atan2(Way.Y, Way.X);
	}

	FString Metres(const FVector2D& Point)
	{
		return FString::Printf(TEXT("(%.1f m, %.1f m)"), Point.X / 100.0, Point.Y / 100.0);
	}

	/** Which fill laid a road, in words: the block's own (\u8857\u533A\u81EA\u8EAB\u7684\u586B\u5145), a patch's, an Infill's. */
	FString FillWords(const int32 Pass)
	{
		return Pass == 1 ? FString(TEXT("patch \u7684\u586B\u5145")) : Pass == 2 ? FString(TEXT("Infill")) : FString(TEXT("\u8857\u533A\u81EA\u8EAB\u7684\u586B\u5145"));
	}
}

void UDreamCityRoadsText::PostEditUndo()
{
	using namespace DreamCityRoadsEditingPrivate;
	Super::PostEditUndo();
	FString Now;
	bool bNowMarked = bMarked;
	if (!Load(File, Now, bNowMarked) || Now != Written)
	{
		// Changed outside the editor since this wrote it: what is there now is the hand's, and stays.
		UE_LOG(LogDreamCity, Warning, TEXT("%s was changed outside the editor since the Roads mode wrote it, and is not written over: the step undone or redone is not, there"), *File);
		return;
	}
	if (!Save(File, Text, bMarked))
	{
		UE_LOG(LogDreamCity, Warning, TEXT("%s could not be written"), *File);
		return;
	}
	Written = Text;
	if (ADreamCityActor* Actor = City.Get(); Actor && Actor->City)
	{
		DreamCity::Reevaluation::MarkDirty(*Actor);
	}
}

namespace DreamCityEditor::Roads
{
	bool Read(const FString& Text, const UDreamCityData& Data, FIndex& Out)
	{
		Out = FIndex();
		Out.Data = &Data;
		Out.Revision = Data.Revision;
		Out.Text = Text;
		Out.TextHash = CityHash64(reinterpret_cast<const char*>(*Text), Text.Len() * sizeof(TCHAR));
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		Out.Definition = Compiled.City;
		for (int32 Index = 0; Index < Data.FilledStreets.Num(); ++Index)
		{
			Out.Laid.Add(Data.FilledStreets[Index].Id, Index);
		}
		for (const FDreamCityRoad& Road : Out.Definition.Roads)
		{
			const FString* Name = Road.Kind == EDreamCityRoadKind::Road ? Out.Definition.DrawnNames.Find(Road.Source) : nullptr;
			TArray<FDreamCityDctLinePoint> Points;
			FString Why;
			if (Name && DreamCity::Dct::ReadLine(Text, *Name, Points, Why))
			{
				const FDreamCityId Parent = DreamCity::ParentEdgeId(DreamCity::SourceId(Road.Source));
				Out.Lines.Add(Parent, *Name);
				Out.LinePoints.Add(Parent, MoveTemp(Points));
			}
		}
		return true;
	}

	bool Read(const ADreamCityActor& City, FIndex& Out)
	{
		using namespace DreamCityRoadsEditingPrivate;
		Out = FIndex();
		if (!City.City)
		{
			Out.Error = TEXT("the city has no asset yet: compile it first");
			return false;
		}
		const FString File = DreamCity::Project::ResolveCity(City.Source);
		FString Text;
		bool bMarked = false;
		if (File.IsEmpty() || !Load(File, Text, bMarked))
		{
			Out.Error = FString::Printf(TEXT("its source %s cannot be read"), *City.Source);
			return false;
		}
		Read(Text, *City.City, Out);
		Out.File = File;
		return true;
	}

	bool IsLaid(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex];
		return !Parent.Source.IsValid() && Parent.Kind == EDreamCityRoadKind::Road;
	}

	bool HoldsNoFills(const FIndex& Index)
	{
		if (!Index.Data.IsValid() || !Index.Data->FilledStreets.IsEmpty())
		{
			return false;
		}
		const FDreamCityNetwork& Network = Index.Data->Network;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			if (IsLaid(Network, SubEdge))
			{
				return true;
			}
		}
		return false;
	}

	TArray<FVector> BendAddPoints(const FDreamCitySubEdge& Edge)
	{
		// A stretch this long has a + of its own; a sub-edge shorter than the shortest has none, a bend being refused within a
		// metre of either end (BentRoad).
		constexpr double Stretch = 400.0;
		constexpr double Shortest = 200.0;
		TArray<FVector> Out;
		double Length = 0;
		for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
		{
			const double Each = FVector2D::Distance(FVector2D(Edge.Points[Index - 1]), FVector2D(Edge.Points[Index]));
			Length += Each;
			if (Each >= Stretch)
			{
				Out.Add((Edge.Points[Index - 1] + Edge.Points[Index]) * 0.5);
			}
		}
		if (!Out.IsEmpty() || Length < Shortest)
		{
			return Out;
		}
		double Left = Length * 0.5;
		for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
		{
			const double Each = FVector2D::Distance(FVector2D(Edge.Points[Index - 1]), FVector2D(Edge.Points[Index]));
			if (Left <= Each && Each > 0)
			{
				Out.Add(FMath::Lerp(Edge.Points[Index - 1], Edge.Points[Index], Left / Each));
				break;
			}
			Left -= Each;
		}
		return Out;
	}

	bool IsMovable(const FDreamCityNetwork& Network, const int32 Node)
	{
		return Network.Nodes.IsValidIndex(Node)
			&& Network.Nodes[Node].Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return IsLaid(Network, Link.SubEdge); });
	}

	FDreamCityJunctionEdit MovedJunction(const FIndex& Index, const int32 Node, const FVector2D& To)
	{
		const FDreamCityNode& Moved = Index.Data->Network.Nodes[Node];
		const FVector2D Now(Moved.Position);
		FDreamCityJunctionEdit Edit;
		Edit.Node = Moved.Id;
		if (const FDreamCityJunctionEdit* Had = Index.Definition.RoadEdits.Junctions.FindByPredicate([&Moved](const FDreamCityJunctionEdit& Each) { return Each.Node == Moved.Id; }))
		{
			// Where it stood before any hand moved it stays where it stood; the move goes on from where it is now.
			Edit.Near = Had->Near;
			Edit.By = Had->By + (To - Now);
			return Edit;
		}
		Edit.Near = Now;
		Edit.By = To - Now;
		return Edit;
	}

	const FDreamCityRoadEdit* EditOf(const FIndex& Index, const FDreamCityId& Road)
	{
		return Index.Definition.RoadEdits.Roads.FindByPredicate([&Road](const FDreamCityRoadEdit& Each) { return Each.Road == Road; });
	}

	/** A new edit of a road as kept: where its middle stands, the way it runs, the fill that laid it. */
	bool StartEdit(const FIndex& Index, const FDreamCityId& Road, FDreamCityRoadEdit& Out)
	{
		using namespace DreamCityRoadsEditingPrivate;
		const int32* Kept = Index.Laid.Find(Road);
		if (!Kept || !Index.Data.IsValid() || !Index.Data->FilledStreets.IsValidIndex(*Kept))
		{
			return false;
		}
		const FDreamCityKeptStreet& Street = Index.Data->FilledStreets[*Kept];
		Out = FDreamCityRoadEdit();
		Out.Road = Road;
		Out.Pass = Street.Pass;
		Middle(Street, Out.Near, Out.Heading);
		return true;
	}

	bool BentRoad(const FIndex& Index, const FDreamCityId& Road, const int32 Bend, const FVector2D& To, FDreamCityRoadEdit& Out, FString& OutWhy)
	{
		using namespace DreamCityRoadsEditingPrivate;
		const int32* Kept = Index.Laid.Find(Road);
		if (!Kept || !Index.Data.IsValid() || !Index.Data->FilledStreets.IsValidIndex(*Kept))
		{
			OutWhy = FString::Printf(TEXT("road %s is not one a fill laid, as the city kept them"), *Road.ToString());
			return false;
		}
		const FDreamCityKeptStreet& Street = Index.Data->FilledStreets[*Kept];
		if (const FDreamCityRoadEdit* Had = EditOf(Index, Road); Had && !Had->bRemove)
		{
			Out = *Had;
		}
		else if (!StartEdit(Index, Road, Out))
		{
			OutWhy = FString::Printf(TEXT("road %s is not one a fill laid"), *Road.ToString());
			return false;
		}
		double Along = 0;
		double Left = 0;
		Project(Street, To, Along, Left);
		// Not on a point of the road's own, which a bend moves square to its turn rather than to where it is put.
		for (const FVector2D& Point : Street.Points)
		{
			double PointAlong = 0;
			double Unused = 0;
			Project(Street, Point, PointAlong, Unused);
			if (FMath::Abs(PointAlong - Along) < 2.0 * SamePlace)
			{
				Along = PointAlong + 2.0 * SamePlace;
			}
		}
		const double Length = LengthOf(Street);
		if (!Street.bClosed && (Along < DreamCity::RoadEdits::LeastFromEnd || Along > Length - DreamCity::RoadEdits::LeastFromEnd))
		{
			OutWhy = TEXT("a bend within a metre of an end of its road: move the junction there instead");
			return false;
		}
		if (Out.Bends.IsValidIndex(Bend))
		{
			Out.Bends[Bend] = { Along, Left };
		}
		else
		{
			Out.Bends.Add({ Along, Left });
		}
		Out.Bends.StableSort([](const FDreamCityRoadBend& A, const FDreamCityRoadBend& B) { return A.Along < B.Along; });
		for (int32 Each = 1; Each < Out.Bends.Num(); ++Each)
		{
			if (Out.Bends[Each].Along - Out.Bends[Each - 1].Along < SamePlace)
			{
				OutWhy = TEXT("the road is bent there already");
				return false;
			}
		}
		return true;
	}

	bool UnbentRoad(const FIndex& Index, const FDreamCityId& Road, const int32 Bend, FDreamCityRoadEdit& Out, bool& bOutEmpty)
	{
		const FDreamCityRoadEdit* Had = EditOf(Index, Road);
		if (!Had || Had->bRemove || !Had->Bends.IsValidIndex(Bend))
		{
			return false;
		}
		Out = *Had;
		Out.Bends.RemoveAt(Bend);
		bOutEmpty = Out.Bends.IsEmpty();
		return true;
	}

	bool RemovedRoad(const FIndex& Index, const FDreamCityId& Road, FDreamCityRoadEdit& Out)
	{
		if (!StartEdit(Index, Road, Out))
		{
			return false;
		}
		Out.bRemove = true;
		return true;
	}

	TArray<FVector2D> BendPoints(const FIndex& Index, const FDreamCityRoadEdit& Edit)
	{
		using namespace DreamCityRoadsEditingPrivate;
		TArray<FVector2D> Out;
		const int32* Kept = Index.Laid.Find(Edit.Road);
		if (!Kept || !Index.Data.IsValid() || !Index.Data->FilledStreets.IsValidIndex(*Kept))
		{
			return Out;
		}
		const FDreamCityKeptStreet& Street = Index.Data->FilledStreets[*Kept];
		for (const FDreamCityRoadBend& Bend : Edit.Bends)
		{
			FVector2D Point;
			FVector2D Way;
			PointAlong(Street, Bend.Along, Point, Way);
			Out.Add(Point + FVector2D(-Way.Y, Way.X) * Bend.Left);
		}
		return Out;
	}

	FDreamCityDctEdit MovedLineJunction(const FIndex& Index, const int32 Node, const FVector2D& To)
	{
		using namespace DreamCityRoadsEditingPrivate;
		FDreamCityDctEdit Edit;
		Edit.Text = Index.Text;
		const FDreamCityNetwork& Network = Index.Data->Network;
		const FDreamCityNode& Moved = Network.Nodes[Node];
		const FVector2D At(Moved.Position);
		TSet<FDreamCityId> Done;
		for (const FDreamCityId& Parent : Moved.Parents)
		{
			const FString* Name = Index.Lines.Find(Parent);
			if (!Name)
			{
				Edit.Error = TEXT("a road there is not drawn in the text with line(...): move it where it is drawn");
				Edit.Text = Index.Text;
				return Edit;
			}
			if (Done.Contains(Parent))
			{
				continue;
			}
			Done.Add(Parent);
			// The points as now written: an earlier road's point added does not move this one's.
			TArray<FDreamCityDctLinePoint> Points;
			FString Why;
			if (!DreamCity::Dct::ReadLine(Edit.Text, *Name, Points, Why))
			{
				Edit.Error = Why;
				Edit.Text = Index.Text;
				return Edit;
			}
			int32 Standing = Points.IndexOfByPredicate([&At](const FDreamCityDctLinePoint& Each) { return Each.bNumbers && FVector2D(Each.Point).Equals(At, SamePlace); });
			FDreamCityDctEdit Step;
			if (Standing != INDEX_NONE)
			{
				Step = DreamCity::Dct::SetLinePoint(Edit.Text, *Name, Standing, To);
			}
			else
			{
				// The stretch it lies on: a point added there, where it is to stand.
				int32 Before = INDEX_NONE;
				double Best = TNumericLimits<double>::Max();
				for (int32 Each = 0; Each + 1 < Points.Num(); ++Each)
				{
					const FVector2D A(Points[Each].Point);
					const FVector2D AB = FVector2D(Points[Each + 1].Point) - A;
					const double T = AB.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(At - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
					const double Distance = FVector2D::Distance(At, A + AB * T);
					if (Distance < Best)
					{
						Best = Distance;
						Before = Each + 1;
					}
				}
				if (Before == INDEX_NONE)
				{
					Edit.Error = FString::Printf(TEXT("road %s has too few points"), **Name);
					Edit.Text = Index.Text;
					return Edit;
				}
				Step = DreamCity::Dct::InsertLinePoint(Edit.Text, *Name, Before, To);
			}
			if (!Step.Succeeded())
			{
				Edit.Error = Step.Error;
				Edit.Text = Index.Text;
				return Edit;
			}
			Edit.Text = MoveTemp(Step.Text);
		}
		return Edit;
	}

	FString NoteOf(const FIndex& Index, const FDreamCityJunctionEdit& Edit)
	{
		using namespace DreamCityRoadsEditingPrivate;
		// \u8DEF\u53E3\uFF0C\u539F\u5728: "a junction, where it stood: ...".
		return FString::Printf(TEXT("\u8DEF\u53E3\uFF0C\u539F\u5728 %s"), *Metres(Edit.Near));
	}

	FString NoteOf(const FIndex& Index, const FDreamCityRoadEdit& Edit)
	{
		using namespace DreamCityRoadsEditingPrivate;
		const int32* Kept = Index.Laid.Find(Edit.Road);
		const FDreamCityKeptStreet* Street = Kept && Index.Data.IsValid() && Index.Data->FilledStreets.IsValidIndex(*Kept) ? &Index.Data->FilledStreets[*Kept] : nullptr;
		// "<class> \u7C7B\u7684\u8DEF\uFF08<fill>\uFF09\uFF0C\u4ECE <from> \u5230 <to>": a road of its class (its fill), from ... to ...;
		// taken out, "\u53BB\u6389" before it.
		FString Of = Street && Street->Points.Num() >= 2
			? FString::Printf(TEXT("%s \u7C7B\u7684\u8DEF\uFF08%s\uFF09\uFF0C\u4ECE %s \u5230 %s"), *Street->Class.ToString(), *FillWords(Edit.Pass),
				*Metres(Street->Points[0]), *Metres(Street->Points.Last()))
			: FString::Printf(TEXT("\u8DEF\uFF08%s\uFF09\uFF0C\u4E2D\u70B9\u539F\u5728 %s"), *FillWords(Edit.Pass), *Metres(Edit.Near));
		return Edit.bRemove ? FString(TEXT("\u53BB\u6389")) + Of : Of;
	}

	FString StreetNote()
	{
		// \u624B\u753B\u7684\u5C0F\u5DF7: a lane drawn by hand.
		return TEXT("\u624B\u753B\u7684\u5C0F\u5DF7");
	}

	FString NewStreetName(const FIndex& Index)
	{
		for (int32 Number = 1;; ++Number)
		{
			const FString Name = FString::Printf(TEXT("Lane%d"), Number);
			const FGuid Guid = DreamCity::Dct::InlineGuid(TEXT("edits/") + Name);
			const FDreamCityId Id = DreamCity::Kept::DrawnId(Guid);
			if (!Index.Definition.DrawnStreets.ContainsByPredicate([&Id](const FDreamCityKeptStreet& Each) { return Each.Id == Id; }))
			{
				return Name;
			}
		}
	}

	FName LaneClassOf(const FDreamCityDefinition& Definition, const FName Chosen)
	{
		static const FName Local(TEXT("Local"));
		const FDreamCityRoadClass* Narrowest = nullptr;
		bool bLocal = false;
		for (const FDreamCityRoadClass& Class : Definition.Classes)
		{
			if (!Chosen.IsNone() && Class.Name == Chosen)
			{
				return Class.Name;
			}
			bLocal |= Class.Name == Local;
			Narrowest = !Narrowest || Class.Width < Narrowest->Width ? &Class : Narrowest;
		}
		return bLocal ? Local : Narrowest ? Narrowest->Name : FName();
	}

	bool IsStale(const ADreamCityActor& City, FString* OutWhy)
	{
		using namespace DreamCityRoadsEditingPrivate;
		if (!City.City)
		{
			return false;
		}
		const FString File = FPaths::ConvertRelativePathToFull(DreamCity::Project::ResolveCity(City.Source));
		const bool bStale = DreamCity::Project::ChangedSources(City.City->Sources).ContainsByPredicate([&File](const FDreamCitySourceChange& Change)
		{
			return FPaths::IsSamePath(FPaths::ConvertRelativePathToFull(Change.File), File);
		});
		if (bStale && OutWhy)
		{
			*OutWhy = FString::Printf(TEXT("%s was changed since the city was made from it: the city is made again from it first, and nothing is written"),
				*FPaths::GetCleanFilename(File));
		}
		return bStale;
	}

	void DrawLine(FPrimitiveDrawInterface* PDI, const FVector& Start, const FVector& End, const FLinearColor& Colour, const float Pixels)
	{
		PDI->DrawLine(Start, End, Colour, SDPG_Foreground, PDI->IsHitTesting() ? FMath::Max(Pixels, PickWidth) : Pixels, 0.0f, /*bScreenSpace=*/true);
	}

	FVector TowardViewer(const FVector& At, const bool bPerspective, const FVector& Eye, const FVector& Looking, const double By)
	{
		const FVector Way = bPerspective ? Eye - At : -Looking;
		const double Far = Way.Size();
		if (Far <= UE_KINDA_SMALL_NUMBER)
		{
			return At;
		}
		return At + Way / Far * (bPerspective ? FMath::Min(By, Far * 0.5) : By);
	}

	bool IsDrag(const FIntPoint& From, const FIntPoint& To)
	{
		return FMath::Abs(To.X - From.X) > LeastDrag || FMath::Abs(To.Y - From.Y) > LeastDrag;
	}

	FString ClickNote(const FIntPoint& From, const FIntPoint& To)
	{
		const int32 Moved = FMath::Max(FMath::Abs(To.X - From.X), FMath::Abs(To.Y - From.Y));
		return FString::Printf(TEXT("moved %d pixel%s, not more than %d: a click, and nothing is written -- drag further to move it"), Moved, Moved == 1 ? TEXT("") : TEXT("s"),
			LeastDrag);
	}

	bool FHandlesFrom::operator==(const FHandlesFrom& Other) const
	{
		return Data == Other.Data && Revision == Other.Revision && Text == Other.Text && bRead == Other.bRead && Picked == Other.Picked && bHeld == Other.bHeld;
	}

	FHandlesFrom HandlesFrom(const FIndex& Index, const FDreamCityId& Picked, const bool bHeld)
	{
		FHandlesFrom Out;
		Out.Data = Index.Data;
		Out.Revision = Index.Revision;
		Out.Text = Index.TextHash;
		Out.bRead = Index.IsValid();
		Out.Picked = Picked;
		Out.bHeld = bHeld;
		return Out;
	}

	bool FHitProxies::See(FViewport& Viewport, const FHandlesFrom& Now)
	{
		if (const FHandlesFrom* Then = Seen.Find(&Viewport); Then && *Then == Now)
		{
			return false;
		}
		Seen.Add(&Viewport, Now);
		// An editor's viewport hands this to its client, which draws the map again after its next frame.
		Viewport.Invalidate();
		return true;
	}

	void FHitProxies::Forget()
	{
		Seen.Reset();
	}

	bool Write(ADreamCityActor& City, const FString& Read, const FString& NewText, const FText& What, FString& OutWhy, bool* bOutStale)
	{
		using namespace DreamCityRoadsEditingPrivate;
		if (bOutStale)
		{
			*bOutStale = false;
		}
		const FString File = DreamCity::Project::ResolveCity(City.Source);
		FString Now;
		bool bMarked = false;
		if (File.IsEmpty() || !Load(File, Now, bMarked))
		{
			OutWhy = FString::Printf(TEXT("%s cannot be read"), *City.Source);
			return false;
		}
		// Written outside since the city was made from it: what the mode worked the edit out on -- where the roads and the
		// junctions stand -- is the old text's city, not this one's. Asked first, whatever the mode read since, so that the
		// city is made again.
		if (IsStale(City, &OutWhy))
		{
			if (bOutStale)
			{
				*bOutStale = true;
			}
			return false;
		}
		if (Now != Read)
		{
			OutWhy = FString::Printf(TEXT("%s was changed since the Roads mode read it: it reads it again, and nothing is written"), *FPaths::GetCleanFilename(File));
			return false;
		}
		if (NewText == Now)
		{
			OutWhy = TEXT("nothing changes");
			return false;
		}
		TStrongObjectPtr<UDreamCityRoadsText>& Held = Texts().FindOrAdd(File);
		if (!Held.IsValid())
		{
			Held.Reset(NewObject<UDreamCityRoadsText>(GetTransientPackage(), NAME_None, RF_Transactional | RF_Transient));
			Held->File = File;
		}
		UDreamCityRoadsText& Text = *Held;
		// What the file holds is where this step starts from, whatever the steps before left.
		Text.Text = Now;
		Text.Written = Now;
		Text.bMarked = bMarked;
		Text.City = &City;
		{
			const FScopedTransaction Transaction(What);
			Text.Modify();
			Text.Text = NewText;
			if (!Save(File, NewText, bMarked))
			{
				Text.Text = Now;
				OutWhy = FString::Printf(TEXT("%s could not be written"), *File);
				return false;
			}
			Text.Written = NewText;
		}
		if (City.City)
		{
			DreamCity::Reevaluation::MarkDirty(City);
		}
		return true;
	}
}
