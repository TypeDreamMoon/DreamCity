// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreetNames.h"

#include "DreamCityAddresses.h"
#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityId.h"
#include "DreamCityLayout.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityProject.h"
#include "DreamCityTransit.h"
#include "Misc/Paths.h"

namespace DreamCityStreetNamesPrivate
{
	/** A street a format names by the one it branches off meets it within this, cm. */
	constexpr double Branches = 100.0;

	void Say(TArray<FDreamCityDiagnostic>& Into, const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& File, const FString& Message,
		const FDreamCitySourcePosition& At, const FDreamCityId& Id = FDreamCityId())
	{
		FDreamCityDiagnostic& Diagnostic = Into.AddDefaulted_GetRef();
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.File = File;
		Diagnostic.Line = At.Line;
		Diagnostic.Column = At.Column;
		Diagnostic.Message = Message;
		if (Id.IsValid())
		{
			Diagnostic.Ids.Add(Id);
		}
	}

	/** The k-th stem a street tries, of Count. */
	bool Inside(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How far a point is from a polyline, in plan. */
	double DistanceTo(const TArray<FVector>& Points, const bool bClosed, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		const int32 Segments = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const FVector2D A(Points[Index]);
			const FVector2D B(Points[(Index + 1) % Points.Num()]);
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, FMath::ClosestPointOnSegment2D(Point, A, B)));
		}
		return Nearest;
	}

	/** The namespace a file's words are in for a localization, as its extraction list names it (DreamCity::Loc::ListOf). */
	FString SpaceOf(const FString& File)
	{
		return File.IsEmpty() ? FString() : FString::Printf(TEXT("DCity/%s"), *FPaths::GetBaseFilename(File));
	}

	int32 Draw(const FDreamCityId& Street, const int32 Try, const int32 Count)
	{
		const uint64 Value = FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(Street).Text(TEXT("name")).Int(Try).Build().Value;
		return static_cast<int32>(Value % static_cast<uint64>(Count));
	}
}

namespace DreamCity::StreetNames
{
	FString Fill(const FString& Format, const FString& Stem, const FString& Parent, const int32 Number, const int32 Seq)
	{
		FString Out = Format.Replace(TEXT("{stem}"), *Stem, ESearchCase::CaseSensitive)
			.Replace(TEXT("{parent}"), *Parent, ESearchCase::CaseSensitive)
			.Replace(TEXT("{n}"), *FString::FromInt(Number), ESearchCase::CaseSensitive);
		if (Format.Contains(TEXT("{seq}"), ESearchCase::CaseSensitive))
		{
			return Out.Replace(TEXT("{seq}"), Seq > 0 ? *FString::FromInt(Seq) : TEXT(""), ESearchCase::CaseSensitive);
		}
		if (Seq > 0)
		{
			// After a word of letters, a space; after characters of a script that writes none, none.
			const bool bSpace = !Out.IsEmpty() && FChar::IsAlnum(Out[Out.Len() - 1]) && Out[Out.Len() - 1] < 0x80;
			Out += bSpace ? FString::Printf(TEXT(" %d"), Seq) : FString::FromInt(Seq);
		}
		return Out;
	}

	FDreamCityDctEdit Freeze(const FStringView Source, const FDreamCityCompiledCity& City, const FDreamCityLayout& Layout, int32& OutWritten)
	{
		OutWritten = 0;
		TSet<FDreamCityId> Pinned;
		for (const FDreamCityStreetPin& Pin : City.Definition.StreetPins)
		{
			Pinned.Add(Pin.Street);
		}
		FDreamCityDctEdit Out;
		Out.Text = FString(Source);
		for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
		{
			if (Street.NameSource != EDreamCityStreetNameSource::Auto || Street.Stem == INDEX_NONE || Pinned.Contains(Street.Id))
			{
				continue;
			}
			const FDreamCityGrammarIR* Table = City.Grammars.Find(Street.Table);
			if (!Table || !Table->bNames || !Table->Names.Stems.IsValidIndex(Street.Stem))
			{
				continue;
			}
			const FDreamCityDctEdit Edit = DreamCity::Dct::SetStreetName(Out.Text, Street.Id, FStringView(), Table->Names.Stems[Street.Stem]);
			if (!Edit.Succeeded())
			{
				Out.Error = Edit.Error;
				Out.Text = FString(Source);
				OutWritten = 0;
				return Out;
			}
			Out.Text = Edit.Text;
			++OutWritten;
		}
		return Out;
	}

	void Name(const FDreamCityCompiledCity& City, FDreamCityLayout& Layout, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityStreetNamesPrivate;
		using namespace DreamCity::DctCodes;
		const FDreamCityDefinition& Definition = City.Definition;
		const FDreamCityNetwork& Network = Layout.Network;
		TArray<FDreamCityNamedStreet>& Streets = Layout.NamedStreets;

		// The streets block's names, by street; those of no street of the city said.
		TMap<FDreamCityId, const FDreamCityStreetPin*> Pins;
		TSet<FDreamCityId> Have;
		for (const FDreamCityNamedStreet& Street : Streets)
		{
			Have.Add(Street.Id);
		}
		for (const FDreamCityStreetPin& Pin : Definition.StreetPins)
		{
			if (Have.Contains(Pin.Street))
			{
				Pins.Add(Pin.Street, &Pin);
			}
			else
			{
				Say(OutDiagnostics, PinnedStreetGone, EDreamCityDiagnosticSeverity::Warning, City.File,
					FString::Printf(TEXT("the city has no street %s for the streets block to name: the name stays in the file, given to nothing"), *Pin.Street.ToString()),
					Pin.Position, Pin.Street);
			}
		}

		// The names table of each district, and how long each street fronts each district: a street is named from the table of
		// the district it fronts most along, else the city's.
		TMap<FDreamCityId, FName> TableOfDistrict;
		for (const FDreamCityDistrictRules& District : Definition.Districts)
		{
			TableOfDistrict.Add(DreamCity::DistrictId(Layout.City, District.Name), District.Names);
		}
		TMap<FDreamCityId, TMap<FDreamCityId, double>> Fronting;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
			{
				const FDreamCityLotEdge& Each = Lot.Edges[Edge];
				if (Each.Category == EDreamCityEdgeCategory::Front && Each.Neighbor.IsValid())
				{
					Fronting.FindOrAdd(Each.Neighbor).FindOrAdd(Lot.District) += FVector2D::Distance(Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()]);
				}
			}
		}
		const auto TableOf = [&](const FDreamCityNamedStreet& Street, FName& OutName) -> const FDreamCityNameTable*
		{
			TMap<FDreamCityId, double> Along;
			for (const int32 Parent : Street.Parents)
			{
				if (const TMap<FDreamCityId, double>* Found = Fronting.Find(Network.ParentEdges[Parent].Id))
				{
					for (const TPair<FDreamCityId, double>& Each : *Found)
					{
						Along.FindOrAdd(Each.Key) += Each.Value;
					}
				}
			}
			FDreamCityId Most;
			double MostAlong = 0.0;
			for (const TPair<FDreamCityId, double>& Each : Along)
			{
				if (Each.Value > MostAlong + 1.0 || (FMath::Abs(Each.Value - MostAlong) <= 1.0 && Most.IsValid() && Each.Key < Most) || !Most.IsValid())
				{
					Most = Each.Key;
					MostAlong = Each.Value;
				}
			}
			const FName* OfDistrict = Most.IsValid() ? TableOfDistrict.Find(Most) : nullptr;
			OutName = OfDistrict && !OfDistrict->IsNone() ? *OfDistrict : Definition.Names;
			const FDreamCityGrammarIR* Table = OutName.IsNone() ? nullptr : City.Grammars.Find(OutName);
			return Table && Table->bNames ? &Table->Names : nullptr;
		};

		// How each street's doors are numbered: as that table's Numbers say, else as the defaults do. A lane's number where it
		// branches off a street is that street's.
		for (FDreamCityNamedStreet& Street : Streets)
		{
			FName TableName;
			const FDreamCityNameTable* Table = TableOf(Street, TableName);
			Street.Numbering = FDreamCityNumbering();
			if (Table)
			{
				Street.Numbering.Table = TableName;
				Street.Numbering.Format = Table->NumberFormat;
				Street.Numbering.Sub = Table->SubFormat;
				Street.Numbering.Plate = Table->PlateFormat;
				const FDreamCityGrammarIR* Holding = City.Grammars.Find(TableName);
				Street.Numbering.TextSpace = Holding ? SpaceOf(Holding->SourceFile) : FString();
				Street.Numbering.bOddLeft = Table->bOddLeft;
				Street.Numbering.Step = Table->Step;
			}
		}

		// First the names the city writes: its streets block's, then a road drawn by hand's Title.
		TSet<FString> Used;
		for (FDreamCityNamedStreet& Street : Streets)
		{
			Street.Name.Reset();
			Street.NameSource = EDreamCityStreetNameSource::None;
			Street.Table = NAME_None;
			Street.Stem = INDEX_NONE;
			Street.Seq = 0;
			Street.TextSpace.Reset();
			Street.Format.Reset();
			Street.StemText.Reset();
			Street.Branch = INDEX_NONE;
			Street.BranchNumber = 0;
			const FDreamCityStreetPin* const* Pin = Pins.Find(Street.Id);
			if (Pin && !(*Pin)->Name.IsEmpty())
			{
				Street.Name = (*Pin)->Name;
				Street.NameSource = EDreamCityStreetNameSource::Pinned;
			}
			else if (Street.bDrawn && Street.Parents.Num() == 1 && !Network.ParentEdges[Street.Parents[0]].Title.IsEmpty()
				&& !Network.ParentEdges[Street.Parents[0]].bTitleNamed)
			{
				Street.Name = Network.ParentEdges[Street.Parents[0]].Title;
				Street.NameSource = EDreamCityStreetNameSource::Written;
			}
			// What the city writes is its own file's to translate.
			if (!Street.Name.IsEmpty())
			{
				Street.TextSpace = SpaceOf(City.File);
			}
			if (!Street.Name.IsEmpty())
			{
				Used.Add(Street.Name);
			}
		}

		// Each street's line, and the box round it, once.
		TArray<TArray<FVector2D>> Lines;
		TArray<FBox2D> Boxes;
		for (const FDreamCityNamedStreet& Street : Streets)
		{
			Lines.Add(DreamCity::Addresses::LineOf(Network, Street));
			Boxes.Add(FBox2D(Lines.Last()).ExpandBy(Branches));
		}

		// Where a street branches off a named one, and its number there, as the doors there are numbered: the first of its ends
		// that meets one within Branches, of the longest street met there.
		const auto Branch = [&](const FDreamCityNamedStreet& Street, FString& OutParent, int32& OutNumber, int32& OutIndex)
		{
			const int32 Self = static_cast<int32>(&Street - Streets.GetData());
			const TArray<FVector2D>& Line = Lines[Self];
			if (Line.Num() < 2)
			{
				return false;
			}
			for (const bool bStart : { true, false })
			{
				const FVector2D End = bStart ? Line[0] : Line.Last();
				const FVector2D Into = (bStart ? Line[1] - Line[0] : Line[Line.Num() - 2] - Line.Last()).GetSafeNormal();
				const FDreamCityNamedStreet* Best = nullptr;
				double BestAlong = 0.0;
				FVector2D BestWay = FVector2D::ZeroVector;
				for (int32 Index = 0; Index < Streets.Num(); ++Index)
				{
					const FDreamCityNamedStreet& Other = Streets[Index];
					if (Index == Self || Other.Name.IsEmpty() || (Best && Other.Length <= Best->Length) || !Boxes[Index].IsInside(End))
					{
						continue;
					}
					const DreamCity::Addresses::FStreetPlace At = DreamCity::Addresses::PlaceOn(Lines[Index], End);
					if (At.Off <= Branches)
					{
						Best = &Other;
						BestAlong = At.Along;
						BestWay = At.Way;
					}
				}
				if (Best)
				{
					// On the side of it the street runs off into: its end lies on it.
					const bool bLeft = FVector2D::CrossProduct(BestWay, Into) > 0.0;
					OutParent = Best->Name;
					OutNumber = DreamCity::Addresses::NumberAt(BestAlong, bLeft, Best->Numbering);
					OutIndex = static_cast<int32>(Best - Streets.GetData());
					return true;
				}
			}
			return false;
		};

		// Then the rest from their tables, in the order of their identities: the streets whose format names no street they
		// branch off first, then those that do, once the streets they branch off are named; of each, those the streets block
		// keeps a stem for before the others, so that a street laid later takes no stem a street was frozen with.
		TMap<FName, int32> RanOut;
		for (const int32 Round : { 0, 1, 2, 3 })
		{
			const bool bBranches = Round >= 2;
			const bool bKept = Round % 2 == 0;
			for (FDreamCityNamedStreet& Street : Streets)
			{
				const FDreamCityStreetPin* const* Kept = Pins.Find(Street.Id);
				if (!Street.Name.IsEmpty() || (bKept && !(Kept && !(*Kept)->Stem.IsEmpty())))
				{
					continue;
				}
				FName TableName;
				const FDreamCityNameTable* Table = TableOf(Street, TableName);
				const FString* Format = Table && !Table->Skip.Contains(Street.Class) ? Table->FormatOf(Street.Class) : nullptr;
				if (!Format)
				{
					continue;
				}
				const bool bBranch = Format->Contains(TEXT("{parent}"), ESearchCase::CaseSensitive) || Format->Contains(TEXT("{n}"), ESearchCase::CaseSensitive);
				if (bBranch != bBranches)
				{
					continue;
				}
				FString Parent;
				int32 Number = 0;
				int32 BranchIndex = INDEX_NONE;
				if (bBranch && !Branch(Street, Parent, Number, BranchIndex))
				{
					continue;
				}
				const bool bStem = Format->Contains(TEXT("{stem}"), ESearchCase::CaseSensitive) && !Table->Stems.IsEmpty();
				const FDreamCityStreetPin* const* Pin = Pins.Find(Street.Id);
				int32 Stem = INDEX_NONE;
				bool bPinned = false;
				if (Pin && !(*Pin)->Stem.IsEmpty())
				{
					Stem = bStem ? Table->Stems.IndexOfByKey((*Pin)->Stem) : INDEX_NONE;
					if (Stem == INDEX_NONE)
					{
						Say(OutDiagnostics, StreetPinWrong, EDreamCityDiagnosticSeverity::Error, City.File, bStem
							? FString::Printf(TEXT("%s keeps the stem \"%s\", which names table %s does not have: it is named from the table"), *Street.Id.ToString(), *(*Pin)->Stem, *TableName.ToString())
							: FString::Printf(TEXT("%s keeps the stem \"%s\", but names table %s names its class with no stem: it is named from the table"), *Street.Id.ToString(), *(*Pin)->Stem, *TableName.ToString()),
							(*Pin)->Position, Street.Id);
					}
					bPinned = Stem != INDEX_NONE;
				}
				FString Name;
				if (bStem && Stem == INDEX_NONE)
				{
					for (int32 Try = 0; Try < Table->Stems.Num(); ++Try)
					{
						const int32 Each = Draw(Street.Id, Try, Table->Stems.Num());
						const FString Candidate = Fill(*Format, Table->Stems[Each], Parent, Number, 0);
						if (!Used.Contains(Candidate))
						{
							Stem = Each;
							Name = Candidate;
							break;
						}
					}
					if (Stem == INDEX_NONE)
					{
						Stem = Draw(Street.Id, 0, Table->Stems.Num());
					}
				}
				int32 Seq = 0;
				if (Name.IsEmpty())
				{
					const FString StemText = Stem != INDEX_NONE ? Table->Stems[Stem] : FString();
					Name = Fill(*Format, StemText, Parent, Number, 0);
					for (Seq = Used.Contains(Name) ? 2 : 0; Seq > 0 && Used.Contains(Fill(*Format, StemText, Parent, Number, Seq)); ++Seq)
					{
					}
					if (Seq > 0)
					{
						Name = Fill(*Format, StemText, Parent, Number, Seq);
						++RanOut.FindOrAdd(TableName);
					}
				}
				Street.Name = Name;
				Street.NameSource = bPinned ? EDreamCityStreetNameSource::Pinned : EDreamCityStreetNameSource::Auto;
				Street.Table = TableName;
				Street.Stem = Stem;
				Street.Seq = Seq;
				// Its parts, translated each where it is shown in another language.
				const FDreamCityGrammarIR* Holding = City.Grammars.Find(TableName);
				Street.TextSpace = Holding ? SpaceOf(Holding->SourceFile) : FString();
				Street.Format = *Format;
				Street.StemText = Stem != INDEX_NONE ? Table->Stems[Stem] : FString();
				Street.Branch = BranchIndex;
				Street.BranchNumber = Number;
				Used.Add(Name);
			}
		}
		for (const TPair<FName, int32>& Each : RanOut)
		{
			Say(OutDiagnostics, StemsRanOut, EDreamCityDiagnosticSeverity::Info, City.File,
				FString::Printf(TEXT("names table %s ran out of stems: %d streets named from it are told apart by a number"), *Each.Key.ToString(), Each.Value),
				Definition.NamesPosition);
		}
	}

	void NameStops(const FDreamCityCompiledCity& City, FDreamCityLayout& Layout)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		const TArray<FDreamCityNamedStreet>& Streets = Layout.NamedStreets;
		// The street of each parent edge, the sub-edges of each street and those at each node, and each sub-edge by identity.
		TArray<int32> StreetOfParent;
		StreetOfParent.Init(INDEX_NONE, Network.ParentEdges.Num());
		for (int32 Street = 0; Street < Streets.Num(); ++Street)
		{
			for (const int32 Parent : Streets[Street].Parents)
			{
				if (StreetOfParent.IsValidIndex(Parent))
				{
					StreetOfParent[Parent] = Street;
				}
			}
		}
		const auto StreetOfSub = [&](const int32 Sub)
		{
			return Network.SubEdges.IsValidIndex(Sub) && StreetOfParent.IsValidIndex(Network.SubEdges[Sub].ParentIndex) ? StreetOfParent[Network.SubEdges[Sub].ParentIndex] : INDEX_NONE;
		};
		TMap<int32, TArray<int32>> AtNode;
		TMap<FDreamCityId, int32> SubById;
		for (int32 Sub = 0; Sub < Network.SubEdges.Num(); ++Sub)
		{
			AtNode.FindOrAdd(Network.SubEdges[Sub].StartNode).Add(Sub);
			AtNode.FindOrAdd(Network.SubEdges[Sub].EndNode).Add(Sub);
			SubById.Add(Network.SubEdges[Sub].Id, Sub);
		}
		const auto Named = [&Streets](const int32 Street) { return Streets.IsValidIndex(Street) && !Streets[Street].Name.IsEmpty(); };
		for (FDreamCityLine& Line : Layout.Traffic.Lines)
		{
			const FDreamCityLineDefinition* Definition = City.Definition.Routes.FindByPredicate([&Line](const FDreamCityLineDefinition& Each) { return Each.Name == Line.Name; });
			for (FDreamCityLineStop& Stop : Line.Stops)
			{
				const FDreamCityLineStopDefinition* Given = Definition ? Definition->Stops.FindByPredicate([&Stop](const FDreamCityLineStopDefinition& Each) { return Each.Name == Stop.Name; }) : nullptr;
				const int32* Sub = Given && Given->Title.IsEmpty() && Layout.Traffic.Lanes.IsValidIndex(Stop.Lane) ? SubById.Find(Layout.Traffic.Lanes[Stop.Lane].SubEdge) : nullptr;
				const int32 Street = Sub ? StreetOfSub(*Sub) : INDEX_NONE;
				const FDreamCityGrammarIR* Table = Named(Street) && !Streets[Street].Numbering.Table.IsNone() ? City.Grammars.Find(Streets[Street].Numbering.Table) : nullptr;
				if (!Table || !Table->bNames || (Table->Names.StopCross.IsEmpty() && Table->Names.StopAlong.IsEmpty()))
				{
					continue;
				}
				// The junction of its street nearest it that a named street of another meets, and of those meeting there the one of the
				// smallest identity.
				const FVector2D At(Stop.Kerb);
				int32 Cross = INDEX_NONE;
				double Nearest = StopCrossReach;
				for (const TPair<int32, TArray<int32>>& Node : AtNode)
				{
					if (!Network.Nodes.IsValidIndex(Node.Key) || !Node.Value.ContainsByPredicate([&](const int32 Each) { return StreetOfSub(Each) == Street; }))
					{
						continue;
					}
					const double Distance = FVector2D::Distance(At, FVector2D(Network.Nodes[Node.Key].Position));
					int32 There = INDEX_NONE;
					for (const int32 Each : Node.Value)
					{
						const int32 Other = StreetOfSub(Each);
						if (Other != Street && Named(Other) && (There == INDEX_NONE || Streets[Other].Id < Streets[There].Id))
						{
							There = Other;
						}
					}
					if (There != INDEX_NONE && (Distance < Nearest - 1.0 || (FMath::Abs(Distance - Nearest) <= 1.0 && Cross != INDEX_NONE && Streets[There].Id < Streets[Cross].Id)))
					{
						Cross = There;
						Nearest = Distance;
					}
				}
				const FString& Format = Cross != INDEX_NONE && !Table->Names.StopCross.IsEmpty() ? Table->Names.StopCross : Table->Names.StopAlong;
				if (Format.IsEmpty())
				{
					continue;
				}
				Stop.Title = Format.Replace(TEXT("{street}"), *Streets[Street].Name, ESearchCase::CaseSensitive)
					.Replace(TEXT("{cross}"), Cross != INDEX_NONE ? *Streets[Cross].Name : TEXT(""), ESearchCase::CaseSensitive);
			}
		}

		// Each rail station the city gives no title, as the table of the district it stands in says, else the city's: by the title of
		// that district, else by the named street nearest it.
		TMap<FDreamCityId, const FDreamCityDistrictRules*> Districts;
		for (const FDreamCityDistrictRules& District : City.Definition.Districts)
		{
			Districts.Add(DreamCity::DistrictId(Layout.City, District.Name), &District);
		}
		for (FDreamCityStation& Station : Layout.Transit.Stations)
		{
			const FDreamCityStationDefinition* Given = City.Definition.Stations.FindByPredicate([&Station](const FDreamCityStationDefinition& Each) { return Each.Name == Station.Name; });
			if (!Given || !Given->Title.IsEmpty() || !Layout.Transit.Lines.IsValidIndex(Station.Line))
			{
				continue;
			}
			const FVector2D At(DreamCity::Transit::PointAt(Layout.Transit.Lines[Station.Line], Station.Along));
			// The district of the lot it stands over, else of the lot whose middle is nearest.
			const FDreamCityLot* Under = nullptr;
			double Nearest = TNumericLimits<double>::Max();
			for (const FDreamCityLot& Lot : Layout.Lots)
			{
				if (Lot.Polygon.IsEmpty())
				{
					continue;
				}
				FVector2D Middle = FVector2D::ZeroVector;
				for (const FVector2D& Point : Lot.Polygon)
				{
					Middle += Point / Lot.Polygon.Num();
				}
				const double Distance = DreamCityStreetNamesPrivate::Inside(Lot.Polygon, At) ? 0.0 : FVector2D::Distance(At, Middle);
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Under = &Lot;
				}
			}
			const FDreamCityDistrictRules* const* District = Under ? Districts.Find(Under->District) : nullptr;
			const FName TableName = District && !(*District)->Names.IsNone() ? (*District)->Names : City.Definition.Names;
			const FDreamCityGrammarIR* Table = TableName.IsNone() ? nullptr : City.Grammars.Find(TableName);
			if (!Table || !Table->bNames || Table->Names.StopStation.IsEmpty())
			{
				continue;
			}
			// The named street nearest it.
			int32 Street = INDEX_NONE;
			double Closest = TNumericLimits<double>::Max();
			for (int32 Parent = 0; Parent < Network.ParentEdges.Num(); ++Parent)
			{
				const int32 Of = StreetOfParent[Parent];
				if (!Named(Of) || Network.ParentEdges[Parent].Points.Num() < 2)
				{
					continue;
				}
				const double Distance = DreamCityStreetNamesPrivate::DistanceTo(Network.ParentEdges[Parent].Points, Network.ParentEdges[Parent].bClosed, At);
				if (Distance < Closest - 1.0 || (FMath::Abs(Distance - Closest) <= 1.0 && Street != INDEX_NONE && Streets[Of].Id < Streets[Street].Id))
				{
					Closest = Distance;
					Street = Of;
				}
			}
			const FString StreetName = Street != INDEX_NONE ? Streets[Street].Name : FString();
			const FString DistrictName = District && !(*District)->Title.IsEmpty() ? (*District)->Title : StreetName;
			const bool bFills = (!Table->Names.StopStation.Contains(TEXT("{district}")) || !DistrictName.IsEmpty())
				&& (!Table->Names.StopStation.Contains(TEXT("{street}")) || !StreetName.IsEmpty());
			if (bFills)
			{
				Station.Title = Table->Names.StopStation.Replace(TEXT("{district}"), *DistrictName, ESearchCase::CaseSensitive)
					.Replace(TEXT("{street}"), *StreetName, ESearchCase::CaseSensitive);
			}
		}
	}

	void TitleParents(FDreamCityLayout& Layout)
	{
		// What an earlier naming wrote on goes first: the names are what they are now.
		for (FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
		{
			if (Edge.bTitleNamed)
			{
				Edge.Title.Reset();
				Edge.bTitleNamed = false;
			}
		}
		for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
		{
			if (Street.Name.IsEmpty())
			{
				continue;
			}
			for (const int32 Parent : Street.Parents)
			{
				FDreamCityParentEdge* const Edge = Layout.Network.ParentEdges.IsValidIndex(Parent) ? &Layout.Network.ParentEdges[Parent] : nullptr;
				if (Edge && (Edge->Title.IsEmpty() || Edge->bTitleNamed))
				{
					Edge->Title = Street.Name;
					Edge->bTitleNamed = true;
				}
			}
		}
	}
}
