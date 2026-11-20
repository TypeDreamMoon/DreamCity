// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreetNames.h"

#include "DreamCityCity.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityId.h"
#include "DreamCityLayout.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityProject.h"

namespace DreamCityStreetNamesPrivate
{
	/** A street a format names by the one it branches off meets it within this, cm. */
	constexpr double Branches = 100.0;

	FVector2D Flat(const FVector& Point)
	{
		return FVector2D(Point.X, Point.Y);
	}

	/** A street's line, from where it starts. */
	TArray<FVector2D> LineOf(const FDreamCityNetwork& Network, const FDreamCityNamedStreet& Street)
	{
		TArray<FVector2D> Line;
		for (int32 Index = 0; Index < Street.Parents.Num(); ++Index)
		{
			const TArray<FVector>& Points = Network.ParentEdges[Street.Parents[Index]].Points;
			const int32 Count = Points.Num();
			for (int32 Step = 0; Step < Count; ++Step)
			{
				const FVector2D Point = Flat(Points[Street.Forward[Index] ? Step : Count - 1 - Step]);
				if (Line.IsEmpty() || !Line.Last().Equals(Point, 1.0))
				{
					Line.Add(Point);
				}
			}
		}
		return Line;
	}

	/** Where along Line the point nearest Point lies, from its start; how far off it; and the line's way there. */
	void Along(const TArray<FVector2D>& Line, const FVector2D& Point, double& OutAlong, double& OutOff, FVector2D& OutWay)
	{
		OutAlong = 0.0;
		OutOff = TNumericLimits<double>::Max();
		OutWay = FVector2D(1.0, 0.0);
		double Walked = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A = Line[Index];
			const FVector2D Segment = Line[Index + 1] - A;
			const double Length = Segment.Size();
			const double T = Length > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Segment) / (Length * Length), 0.0, 1.0) : 0.0;
			const double Off = FVector2D::Distance(Point, A + Segment * T);
			if (Off < OutOff)
			{
				OutOff = Off;
				OutAlong = Walked + Length * T;
				OutWay = Length > 0.0 ? Segment / Length : OutWay;
			}
			Walked += Length;
		}
	}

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

		// First the names the city writes: its streets block's, then a road drawn by hand's Title.
		TSet<FString> Used;
		for (FDreamCityNamedStreet& Street : Streets)
		{
			Street.Name.Reset();
			Street.NameSource = EDreamCityStreetNameSource::None;
			Street.Table = NAME_None;
			Street.Stem = INDEX_NONE;
			Street.Seq = 0;
			const FDreamCityStreetPin* const* Pin = Pins.Find(Street.Id);
			if (Pin && !(*Pin)->Name.IsEmpty())
			{
				Street.Name = (*Pin)->Name;
				Street.NameSource = EDreamCityStreetNameSource::Pinned;
			}
			else if (Street.bDrawn && Street.Parents.Num() == 1 && !Network.ParentEdges[Street.Parents[0]].Title.IsEmpty())
			{
				Street.Name = Network.ParentEdges[Street.Parents[0]].Title;
				Street.NameSource = EDreamCityStreetNameSource::Written;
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
			Lines.Add(LineOf(Network, Street));
			Boxes.Add(FBox2D(Lines.Last()).ExpandBy(Branches));
		}

		// Where a street branches off a named one, and its number there: the first of its ends that meets one within Branches, of
		// the longest street met there.
		const auto Branch = [&](const FDreamCityNamedStreet& Street, const FDreamCityNameTable& Table, FString& OutParent, int32& OutNumber)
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
					double At = 0.0;
					double Off = 0.0;
					FVector2D Way;
					Along(Lines[Index], End, At, Off, Way);
					if (Off <= Branches)
					{
						Best = &Other;
						BestAlong = At;
						BestWay = Way;
					}
				}
				if (Best)
				{
					const bool bLeft = FVector2D::CrossProduct(BestWay, Into) > 0.0;
					OutParent = Best->Name;
					OutNumber = 2 * FMath::FloorToInt32(BestAlong / FMath::Max(Table.Step, 1.0)) + (bLeft == Table.bOddLeft ? 1 : 2);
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
				if (bBranch && !Branch(Street, *Table, Parent, Number))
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
}
