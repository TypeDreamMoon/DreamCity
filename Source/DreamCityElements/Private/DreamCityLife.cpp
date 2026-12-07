// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLife.h"

#include "Algo/BinarySearch.h"

#include "DreamCityAmbience.h"
#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLot.h"
#include "DreamCityNight.h"
#include "DreamCityRandom.h"

namespace DreamCityLifePrivate
{
	/** The worlds' shop states, by world: the game thread's alone. */
	TMap<const UWorld*, IDreamCityShopStates*>& ShopStates()
	{
		static TMap<const UWorld*, IDreamCityShopStates*> Map;
		return Map;
	}

	FDreamCityOpenHours Hours(const TCHAR* Category, std::initializer_list<FVector2f> Spans)
	{
		FDreamCityOpenHours Out;
		Out.Category = Category;
		Out.Spans = Spans;
		return Out;
	}

	FDreamCityRoutineStep Step(const EDreamCityActivity Activity, const float From, const float To, std::initializer_list<const TCHAR*> Goals = {},
		std::initializer_list<const TCHAR*> Seats = {}, const float Share = 1.0f)
	{
		FDreamCityRoutineStep Out;
		Out.Activity = Activity;
		Out.From = From;
		Out.To = To;
		Out.Share = Share;
		for (const TCHAR* Goal : Goals)
		{
			Out.Goals.Add(Goal);
		}
		for (const TCHAR* Seat : Seats)
		{
			Out.Seats.Add(Seat);
		}
		return Out;
	}

	FDreamCityRoutine Routine(const TCHAR* Name, const float Share, const float Jitter, TArray<FDreamCityRoutineStep> Day)
	{
		FDreamCityRoutine Out;
		Out.Name = Name;
		Out.Share = Share;
		Out.Jitter = Jitter;
		Out.Day = MoveTemp(Day);
		return Out;
	}

	FDreamCityParkingShare Parking(const TCHAR* Use, const float Day, const float Night)
	{
		FDreamCityParkingShare Out;
		Out.Use = Use;
		Out.Day = Day;
		Out.Night = Night;
		return Out;
	}

	FDreamCityLife MakeLibrary()
	{
		using A = EDreamCityActivity;
		FDreamCityLife Life;
		Life.Hours = {
			Hours(TEXT("Convenience"), { { 0.0f, 24.0f } }),
			Hours(TEXT("Cafe"), { { 7.0f, 21.0f } }),
			Hours(TEXT("Bakery"), { { 7.0f, 21.0f } }),
			Hours(TEXT("Noodles"), { { 11.0f, 14.0f }, { 17.0f, 22.0f } }),
			Hours(TEXT("Restaurant"), { { 11.0f, 14.0f }, { 17.0f, 22.0f } }),
			Hours(TEXT("Bar"), { { 18.0f, 26.0f } }),
			Hours(TEXT("Books"), { { 10.0f, 21.0f } }),
			Hours(TEXT("Florist"), { { 10.0f, 21.0f } }),
			Hours(TEXT("Grocer"), { { 10.0f, 21.0f } }),
			Hours(TEXT("Pharmacy"), { { 10.0f, 21.0f } }),
			Hours(TEXT("Retail"), { { 10.0f, 21.0f } }),
			Hours(TEXT("Bank"), { { 9.0f, 17.0f } }),
			Hours(TEXT("Office"), { { 9.0f, 17.0f } }),
		};
		Life.Routines = {
			Routine(TEXT("Worker"), 0.45f, 40.0f, {
				Step(A::Commute, 7.0f, 9.0f, { TEXT("Office"), TEXT("Industry"), TEXT("Station") }),
				Step(A::Work, 9.0f, 12.0f),
				Step(A::Lunch, 12.0f, 13.0f, { TEXT("Cafe"), TEXT("Restaurant") }, { TEXT("cafe") }),
				Step(A::Work, 13.0f, 17.5f),
				Step(A::Commute, 17.5f, 19.5f, { TEXT("Home") }),
				Step(A::Night, 19.5f, 22.0f, { TEXT("Bar"), TEXT("Restaurant") }, {}, 0.15f),
				Step(A::Home, 19.5f, 31.0f),
			}),
			Routine(TEXT("Student"), 0.10f, 30.0f, {
				Step(A::Commute, 7.0f, 8.0f, { TEXT("School"), TEXT("Station") }),
				Step(A::Work, 8.0f, 15.5f, { TEXT("School") }),
				Step(A::Leisure, 15.5f, 17.0f, { TEXT("Park"), TEXT("Shop") }, { TEXT("view") }, 0.5f),
				Step(A::Commute, 15.5f, 17.0f, { TEXT("Home") }),
				Step(A::Home, 17.0f, 31.0f),
			}),
			Routine(TEXT("Idler"), 0.20f, 60.0f, {
				Step(A::Leisure, 8.0f, 11.0f, { TEXT("Park"), TEXT("Square"), TEXT("Shop") }, { TEXT("view"), TEXT("shade") }),
				Step(A::Home, 11.0f, 14.0f),
				Step(A::Leisure, 14.0f, 17.0f, { TEXT("Park"), TEXT("Square"), TEXT("Shop") }, { TEXT("view"), TEXT("shade") }),
				Step(A::Home, 17.0f, 32.0f),
			}),
			[]
			{
				FDreamCityRoutine Staff = Routine(TEXT("Staff"), 0.10f, 0.0f, {});
				Staff.bStaff = true;
				return Staff;
			}(),
			Routine(TEXT("Nightowl"), 0.10f, 60.0f, {
				Step(A::Home, 3.0f, 19.0f),
				Step(A::Night, 19.0f, 27.0f, { TEXT("Bar"), TEXT("Shop"), TEXT("Square") }),
			}),
			Routine(TEXT("NightShift"), 0.05f, 20.0f, {
				Step(A::Commute, 21.0f, 22.0f, { TEXT("Industry"), TEXT("Office") }),
				Step(A::Work, 22.0f, 30.0f),
				Step(A::Commute, 30.0f, 31.0f, { TEXT("Home") }),
				Step(A::Home, 7.0f, 21.0f),
			}),
			// Living elsewhere: none of those who live in the city, most of those who pass through it.
			Routine(TEXT("Visitor"), 0.0f, 60.0f, {
				Step(A::Errand, 10.0f, 21.0f, { TEXT("Shop"), TEXT("Park"), TEXT("Landmark") }),
				Step(A::Home, 21.0f, 34.0f),
			}),
		};
		Life.Parking = {
			Parking(TEXT("Home"), 0.40f, 0.85f),
			Parking(TEXT("Shop"), 0.80f, 0.25f),
			Parking(TEXT("Office"), 0.80f, 0.25f),
			Parking(TEXT("Industry"), 0.70f, 0.20f),
		};
		return Life;
	}

	/** Puts Given's into Into: the one of the same name replaced, else added. */
	template <typename T, typename KeyFn>
	void OverByName(TArray<T>& Into, const TArray<T>& Given, KeyFn&& Key)
	{
		for (const T& Each : Given)
		{
			T* Same = Into.FindByPredicate([&](const T& Other) { return Key(Other) == Key(Each); });
			if (Same)
			{
				*Same = Each;
			}
			else
			{
				Into.Add(Each);
			}
		}
	}

	/** How many bits each part of a span takes in a code, and the half hours that stand for the whole day. */
	constexpr int32 StartBits = 7;
	constexpr int32 LengthBits = 5;
	constexpr uint32 WholeDay = 31;
	constexpr uint32 LongestSpan = 30;

	double Wrapped(const double Hour)
	{
		const double Wrapped = FMath::Fmod(Hour, 24.0);
		return Wrapped < 0.0 ? Wrapped + 24.0 : Wrapped;
	}
}

namespace DreamCity::Life
{
	const FDreamCityLife& LibraryDefault()
	{
		static const FDreamCityLife Library = DreamCityLifePrivate::MakeLibrary();
		return Library;
	}

	void Over(FDreamCityLife& Into, const FDreamCityLife& Given)
	{
		using namespace DreamCityLifePrivate;
		OverByName(Into.Hours, Given.Hours, [](const FDreamCityOpenHours& Each) { return Each.Category; });
		OverByName(Into.Routines, Given.Routines, [](const FDreamCityRoutine& Each) { return Each.Name; });
		OverByName(Into.Parking, Given.Parking, [](const FDreamCityParkingShare& Each) { return Each.Use; });
		for (const FDreamCityLifeDistrict& District : Given.Districts)
		{
			FDreamCityLifeDistrict* Same = Into.Districts.FindByPredicate([&](const FDreamCityLifeDistrict& Other) { return Other.District == District.District; });
			if (!Same)
			{
				Into.Districts.Add(District);
				continue;
			}
			OverByName(Same->Hours, District.Hours, [](const FDreamCityOpenHours& Each) { return Each.Category; });
			OverByName(Same->Shares, District.Shares, [](const FDreamCityRoutineShare& Each) { return Each.Routine; });
		}
	}

	const FDreamCityOpenHours* HoursOf(const FDreamCityLife& Life, const FName Category, const FName District)
	{
		const auto In = [](const TArray<FDreamCityOpenHours>& Hours, const FName Of) { return Hours.FindByPredicate([Of](const FDreamCityOpenHours& Each) { return Each.Category == Of; }); };
		if (!District.IsNone())
		{
			const FDreamCityLifeDistrict* Own = Life.Districts.FindByPredicate([District](const FDreamCityLifeDistrict& Each) { return Each.District == District; });
			if (const FDreamCityOpenHours* Found = Own ? In(Own->Hours, Category) : nullptr)
			{
				return Found;
			}
		}
		if (const FDreamCityOpenHours* Found = Category.IsNone() ? nullptr : In(Life.Hours, Category))
		{
			return Found;
		}
		return In(Life.Hours, Retail);
	}

	uint64 ShopSeed(const FDreamCityShopId& Shop)
	{
		return DreamCity::SeedFor(Shop.Lot.Value, *FString::Printf(TEXT("life/shop/%d"), Shop.Index));
	}

	int32 LateQuarters(const uint64 Seed)
	{
		return static_cast<int32>((Seed >> 17) % 3);
	}

	uint32 HoursCode(const TConstArrayView<FVector2f> Spans, const int32 Late)
	{
		using namespace DreamCityLifePrivate;
		// Each span as its start in quarters and its length in half hours; one longer than the longest a span holds takes two.
		TArray<TPair<uint32, uint32>, TInlineAllocator<2>> Parts;
		for (const FVector2f& Span : Spans)
		{
			double Length = Span.Y - Span.X;
			Length = Length <= 0.0 ? Length + 24.0 : Length;
			if (Length <= 0.0)
			{
				continue;
			}
			const uint32 Start = static_cast<uint32>(FMath::RoundToInt32(Wrapped(Span.X + Late * 0.25) * 4.0)) % 96u;
			const uint32 Halves = static_cast<uint32>(FMath::RoundToInt32(Length * 2.0));
			if (Halves >= 48)
			{
				Parts.Emplace(Start, WholeDay);
			}
			else if (Halves > LongestSpan && Spans.Num() == 1)
			{
				Parts.Emplace(Start, LongestSpan);
				Parts.Emplace((Start + LongestSpan * 2u) % 96u, Halves - LongestSpan);
			}
			else
			{
				Parts.Emplace(Start, FMath::Min(Halves, LongestSpan));
			}
		}
		uint32 Code = 0;
		for (int32 Index = 0; Index < Parts.Num() && Index < 2; ++Index)
		{
			Code |= (Parts[Index].Key | (Parts[Index].Value << StartBits)) << (Index * (StartBits + LengthBits));
		}
		return Code;
	}

	TArray<FVector2f, TInlineAllocator<2>> SpansOf(const uint32 Code)
	{
		using namespace DreamCityLifePrivate;
		TArray<FVector2f, TInlineAllocator<2>> Spans;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const uint32 Part = Code >> (Index * (StartBits + LengthBits));
			const uint32 Start = Part & ((1u << StartBits) - 1u);
			const uint32 Halves = (Part >> StartBits) & ((1u << LengthBits) - 1u);
			if (Halves > 0)
			{
				const float From = Start * 0.25f;
				Spans.Emplace(From, From + (Halves == WholeDay ? 24.0f : Halves * 0.5f));
			}
		}
		return Spans;
	}

	bool IsOpenAt(const uint32 Code, const double Hour)
	{
		for (const FVector2f& Span : SpansOf(Code))
		{
			if (DreamCityLifePrivate::Wrapped(Hour - Span.X) < Span.Y - Span.X)
			{
				return true;
			}
		}
		return false;
	}

	FString IsOpenCode()
	{
		// As IsOpenAt: the code a whole number, each span's start in quarters (7 bits) and length in half hours (5 bits).
		return TEXT(
			"uint C = uint(max(Code, 0.0) + 0.5);\n"
			"float Open = 0.0;\n"
			"for (uint S = 0u; S < 2u; ++S)\n"
			"{\n"
			"\tuint Part = C >> (S * 12u);\n"
			"\tuint Halves = (Part >> 7u) & 31u;\n"
			"\tif (Halves > 0u)\n"
			"\t{\n"
			"\t\tfloat From = float(Part & 127u) * 0.25;\n"
			"\t\tfloat Length = Halves == 31u ? 24.0 : float(Halves) * 0.5;\n"
			"\t\tfloat Since = Hour - From;\n"
			"\t\tSince -= floor(Since / 24.0) * 24.0;\n"
			"\t\tOpen = Since < Length ? 1.0 : Open;\n"
			"\t}\n"
			"}\n"
			"return Open;\n");
	}

	void StampHours(const TArrayView<FDreamCityGrammarInstance> Instances, const uint32 Hours, const FDreamCityId& Lot)
	{
		if (Hours == 0)
		{
			return;
		}
		for (FDreamCityGrammarInstance& Instance : Instances)
		{
			if (Instance.Shown == EDreamCityShown::Closed || Instance.Shown == EDreamCityShown::Open)
			{
				Instance.Light = FVector3f(Instance.Shown == EDreamCityShown::Closed ? DreamCity::Windows::WhileShut : DreamCity::Windows::WhileOpen, SignRandom(Lot),
					static_cast<float>(Hours));
			}
			else if (Instance.Light.X == DreamCity::Windows::Shop)
			{
				Instance.Light.Z = static_cast<float>(Hours);
			}
		}
	}

	float ShownAt(const FVector3f& Light, const double Hour, const bool bShopsAlwaysOpen)
	{
		using namespace DreamCityLifePrivate;
		const bool bShut = Light.X >= DreamCity::Windows::WhileShut - 0.5f && Light.X < DreamCity::Windows::WhileShut + 0.5f;
		const bool bOpen = Light.X >= DreamCity::Windows::WhileOpen - 0.5f && Light.X < DreamCity::Windows::WhileOpen + 0.5f;
		if (!bShut && !bOpen)
		{
			return 1.0f;
		}
		// Of no shop's hours, or every shop open at every hour: a shutter rolled up, what is out while it is open out.
		if (Light.Z < 1.0f || bShopsAlwaysOpen)
		{
			return bShut ? 0.0f : 1.0f;
		}
		// How far open it is: in each span, up over the first RollHours, down over the last.
		float Opened = 0.0f;
		const float At = static_cast<float>(Wrapped(Hour));
		for (const FVector2f& Span : SpansOf(static_cast<uint32>(Light.Z + 0.5f)))
		{
			const float Length = Span.Y - Span.X;
			if (Length >= 24.0f)
			{
				Opened = 1.0f;
				continue;
			}
			float Since = At - Span.X;
			Since -= FMath::FloorToFloat(Since / 24.0f) * 24.0f;
			if (Since < Length)
			{
				const float Roll = static_cast<float>(RollHours);
				Opened = FMath::Max(Opened, FMath::Clamp(Since / Roll, 0.0f, 1.0f) * FMath::Clamp((Length - Since) / Roll, 0.0f, 1.0f));
			}
		}
		return bShut ? 1.0f - Opened : Opened;
	}

	FString ShownCode(const bool bAlwaysOpenInput)
	{
		// As ShownAt: the code a whole number, each span's start in quarters (7 bits) and length in half hours (5 bits).
		FString Code = TEXT(
			"bool shut = Light.x >= 4.5 && Light.x < 5.5;\n"
			"bool open = Light.x >= 5.5 && Light.x < 6.5;\n"
			"if (!shut && !open) { return 1.0; }\n"
			"if (Light.z < 1.0) { return shut ? 0.0 : 1.0; }\n");
		if (bAlwaysOpenInput)
		{
			Code += TEXT("if (ShopsAlwaysOpen > 0.5) { return shut ? 0.0 : 1.0; }\n");
		}
		Code += TEXT(
			"uint C = (uint)(Light.z + 0.5);\n"
			"float at = fmod(Hour, 24.0);\n"
			"at = at < 0.0 ? at + 24.0 : at;\n"
			"float opened = 0.0;\n"
			"for (uint S = 0u; S < 2u; ++S)\n"
			"{\n"
			"    uint Part = C >> (S * 12u);\n"
			"    uint Halves = (Part >> 7u) & 31u;\n"
			"    if (Halves > 0u)\n"
			"    {\n"
			"        float From = (float)(Part & 127u) * 0.25;\n"
			"        float Length = Halves == 31u ? 24.0 : (float)Halves * 0.5;\n"
			"        float Since = at - From;\n"
			"        Since -= floor(Since / 24.0) * 24.0;\n"
			"        if (Length >= 24.0) { opened = 1.0; }\n"
			"        else if (Since < Length)\n"
			"        {\n");
		Code += FString::Printf(TEXT("            opened = max(opened, saturate(Since / %.9g) * saturate((Length - Since) / %.9g));\n"), RollHours, RollHours);
		Code += TEXT(
			"        }\n"
			"    }\n"
			"}\n"
			"return shut ? 1.0 - opened : opened;\n");
		return Code;
	}

	float SignRandom(const FDreamCityId& Lot)
	{
		return static_cast<float>(static_cast<double>(DreamCity::SeedFor(Lot.Value, TEXT("life/sign")) >> 40) / 16777216.0);
	}

	bool IsOut(const EDreamCityActivity Activity)
	{
		return Activity != EDreamCityActivity::Home && Activity != EDreamCityActivity::Work;
	}

	TArray<float> SharesOf(const FDreamCityLife& Life, const FName District)
	{
		const FDreamCityLifeDistrict* Own = District.IsNone() ? nullptr : Life.Districts.FindByPredicate([District](const FDreamCityLifeDistrict& Each) { return Each.District == District; });
		TArray<float> Shares;
		float All = 0.0f;
		for (const FDreamCityRoutine& Routine : Life.Routines)
		{
			const FDreamCityRoutineShare* Given = Own ? Own->Shares.FindByPredicate([&Routine](const FDreamCityRoutineShare& Each) { return Each.Routine == Routine.Name; }) : nullptr;
			const float Share = FMath::Max(Given ? Given->Share : Routine.Share, 0.0f);
			Shares.Add(Share);
			All += Share;
		}
		for (float& Share : Shares)
		{
			Share = All > 0.0f ? Share / All : 0.0f;
		}
		return Shares;
	}

	int32 RoutineOf(const FDreamCityLife& Life, const FName District, const float Random)
	{
		const TArray<float> Shares = SharesOf(Life, District);
		float Passed = 0.0f;
		int32 Last = INDEX_NONE;
		for (int32 Index = 0; Index < Shares.Num(); ++Index)
		{
			if (Shares[Index] <= 0.0f)
			{
				continue;
			}
			Last = Index;
			Passed += Shares[Index];
			if (Random < Passed)
			{
				return Index;
			}
		}
		return Last;
	}

	int32 PasserByOf(const FDreamCityLife& Life, const FName District, const double Hour, const float Random)
	{
		const TArray<float> Shares = SharesOf(Life, District);
		TArray<float> Weights;
		float All = 0.0f;
		for (int32 Index = 0; Index < Life.Routines.Num(); ++Index)
		{
			const FDreamCityRoutine& Routine = Life.Routines[Index];
			const float Of = Routine.Name == Visitor ? VisitorShare : Shares[Index];
			const float Weight = Routine.bStaff ? 0.0f : Of * OutAt(Routine, Hour);
			Weights.Add(Weight);
			All += Weight;
		}
		if (All <= 0.0f)
		{
			return RoutineOf(Life, District, Random);
		}
		float Passed = 0.0f;
		for (int32 Index = 0; Index < Weights.Num(); ++Index)
		{
			Passed += Weights[Index] / All;
			if (Weights[Index] > 0.0f && Random < Passed)
			{
				return Index;
			}
		}
		return Weights.FindLastByPredicate([](const float Weight) { return Weight > 0.0f; });
	}

	namespace DreamCityLifeRoutines
	{
		/** Whether a stretch holds Hour: From up to To, To past 24 for one past midnight. */
		bool Holds(const FDreamCityRoutineStep& Step, const double Hour)
		{
			const double At = DreamCityLifePrivate::Wrapped(Hour);
			return (At >= Step.From && At < Step.To) || (At + 24.0 >= Step.From && At + 24.0 < Step.To);
		}
	}

	const FDreamCityRoutineStep* ActivityAt(const FDreamCityRoutine& Routine, const double Hour, const float Random)
	{
		float Draw = FMath::Clamp(Random, 0.0f, 1.0f);
		for (const FDreamCityRoutineStep& Step : Routine.Day)
		{
			if (!DreamCityLifeRoutines::Holds(Step, Hour))
			{
				continue;
			}
			if (Step.Share >= 1.0f || Draw < Step.Share)
			{
				return &Step;
			}
			// Not of the share that does it: drawn again, of the rest, for the stretches after it.
			Draw = Step.Share < 1.0f ? (Draw - Step.Share) / (1.0f - Step.Share) : Draw;
		}
		return nullptr;
	}

	float OutAt(const FDreamCityRoutine& Routine, const double Hour)
	{
		float Left = 1.0f;
		float Out = 0.0f;
		for (const FDreamCityRoutineStep& Step : Routine.Day)
		{
			if (!DreamCityLifeRoutines::Holds(Step, Hour))
			{
				continue;
			}
			const float Share = Left * FMath::Clamp(Step.Share, 0.0f, 1.0f);
			Out += IsOut(Step.Activity) ? Share : 0.0f;
			Left -= Share;
			if (Left <= 0.0f)
			{
				break;
			}
		}
		return Out;
	}

	float StreetShare(const FDreamCityLife& Life, const FName District, const double Hour)
	{
		const TArray<float> Shares = SharesOf(Life, District);
		float Out = 0.0f;
		for (int32 Index = 0; Index < Life.Routines.Num(); ++Index)
		{
			// A shop's staff on their way to it and back, an hour either side of their shift: out as many as commute.
			Out += Shares[Index] * (Life.Routines[Index].bStaff ? 0.1f : OutAt(Life.Routines[Index], Hour));
		}
		return Out;
	}

	float IdleStreetShare(const FDreamCityLife& Life, const FName District, const double Hour)
	{
		const TArray<float> Shares = SharesOf(Life, District);
		float Out = 0.0f;
		for (int32 Index = 0; Index < Life.Routines.Num(); ++Index)
		{
			const FDreamCityRoutine& Routine = Life.Routines[Index];
			if (Routine.bStaff)
			{
				continue;
			}
			// As OutAt takes the stretches holding the hour, of those only the idle ones.
			float Left = 1.0f;
			for (const FDreamCityRoutineStep& Step : Routine.Day)
			{
				if (!DreamCityLifeRoutines::Holds(Step, Hour))
				{
					continue;
				}
				const float Share = Left * FMath::Clamp(Step.Share, 0.0f, 1.0f);
				const bool bIdle = Step.Activity == EDreamCityActivity::Leisure || Step.Activity == EDreamCityActivity::Wander;
				Out += bIdle ? Shares[Index] * Share : 0.0f;
				Left -= Share;
				if (Left <= 0.0f)
				{
					break;
				}
			}
		}
		return Out;
	}

	float StreetShareMean(const FDreamCityLife& Life, const FName District)
	{
		float All = 0.0f;
		for (int32 Quarter = 0; Quarter < 96; ++Quarter)
		{
			All += StreetShare(Life, District, Quarter * 0.25 + 0.125);
		}
		return All / 96.0f;
	}

	float TideAt(const FDreamCityLife& Life, const FName District, const double Hour)
	{
		const float Mean = StreetShareMean(Life, District);
		return Mean > 0.0f ? FMath::Clamp(StreetShare(Life, District, Hour) / Mean, 0.1f, 2.0f) : 1.0f;
	}

	bool IsOnShiftAt(const FDreamCityRoutine& Routine, const uint32 Hours, const double Hour)
	{
		if (!Routine.bStaff || Hours == 0)
		{
			return false;
		}
		// Open at the hour as their shop's hours would be stretched by BeforeOpen and AfterClose.
		for (const FVector2f& Span : SpansOf(Hours))
		{
			const double From = Span.X - Routine.BeforeOpen / 60.0;
			const double Length = (Span.Y - Span.X) + (Routine.BeforeOpen + Routine.AfterClose) / 60.0;
			if (Length >= 24.0 || DreamCityLifePrivate::Wrapped(Hour - From) < Length)
			{
				return true;
			}
		}
		return false;
	}

	float ParkedShare(const FDreamCityLife& Life, const FName Use, const double Hour)
	{
		const FDreamCityParkingShare* Share = Life.Parking.FindByPredicate([Use](const FDreamCityParkingShare& Each) { return Each.Use == Use; });
		if (!Share)
		{
			return 0.5f;
		}
		const float Dark = static_cast<float>(DreamCity::Night::FromHour(Hour));
		return FMath::Lerp(Share->Day, Share->Night, Dark);
	}

	const FDreamCityLife& LifeOf(const UDreamCityData& City)
	{
		return City.Life.Hours.IsEmpty() && City.Life.Routines.IsEmpty() ? LibraryDefault() : City.Life;
	}

	TConstArrayView<FDreamCityShop> ShopsOf(const UDreamCityData& City)
	{
		const FDreamCityShopsIndex& Index = City.ShopsIndex();
		return City.Shops.IsEmpty() ? TConstArrayView<FDreamCityShop>(Index.MadeUp) : TConstArrayView<FDreamCityShop>(City.Shops);
	}

	const FDreamCityShop* ShopOf(const UDreamCityData& City, const FDreamCityId& Lot)
	{
		const int32* Found = City.ShopsIndex().ByLot.Find(Lot);
		const TConstArrayView<FDreamCityShop> Shops = ShopsOf(City);
		return Found && Shops.IsValidIndex(*Found) ? &Shops[*Found] : nullptr;
	}

	const FDreamCityShop* ShopOfDoor(const UDreamCityData& City, const int32 Connection)
	{
		const int32* Found = City.ShopsIndex().ByDoor.Find(Connection);
		const TConstArrayView<FDreamCityShop> Shops = ShopsOf(City);
		return Found && Shops.IsValidIndex(*Found) ? &Shops[*Found] : nullptr;
	}

	const FDreamCityShop* FindShop(const UDreamCityData& City, const FDreamCityShopId& Shop)
	{
		const FDreamCityShop* Found = ShopOf(City, Shop.Lot);
		return Found && Found->Shop == Shop ? Found : nullptr;
	}

	bool IsOpen(const UWorld* World, const UDreamCityData& City, const FDreamCityShopId& Shop, const double Hour)
	{
		if (const IDreamCityShopStates* States = ShopStatesOf(World))
		{
			if (const TOptional<bool> Set = States->StateOf(City, Shop))
			{
				return *Set;
			}
		}
		// Then open at every hour where the ambience says so (Life.md, Ambience), else by its hours.
		const FDreamCityShop* Found = FindShop(City, Shop);
		return Found && (DreamCity::Ambience::ShopsAlwaysOpen(World) || IsOpenAt(Found->Hours, Hour));
	}

	IDreamCityShopStates* ShopStatesOf(const UWorld* World)
	{
		IDreamCityShopStates* const* Found = World ? DreamCityLifePrivate::ShopStates().Find(World) : nullptr;
		return Found ? *Found : nullptr;
	}

	void SetShopStates(const UWorld* World, IDreamCityShopStates* States)
	{
		if (!World)
		{
			return;
		}
		if (States)
		{
			DreamCityLifePrivate::ShopStates().Add(World, States);
		}
		else
		{
			DreamCityLifePrivate::ShopStates().Remove(World);
		}
	}
}

const FDreamCityShopsIndex& UDreamCityData::ShopsIndex() const
{
	// Again after a bake or a read: each bumps the revision, or brings another count of shops.
	if (Shopping.Revision == Revision && Shopping.Count == Shops.Num())
	{
		return Shopping;
	}
	Shopping = FDreamCityShopsIndex();
	Shopping.Revision = Revision;
	Shopping.Count = Shops.Num();
	if (Shops.IsEmpty())
	{
		// A city baked before shops were: a shop on each lot with shops and a door into them, of Retail's hours.
		const FDreamCityLife& Library = DreamCity::Life::LibraryDefault();
		const FDreamCityOpenHours* Retail = DreamCity::Life::HoursOf(Library, DreamCity::Life::Retail);
		for (const FDreamCityLot& Lot : Lots)
		{
			if (Lot.Values.FindRef(DreamCity::LotValues::Shops) <= 0.0)
			{
				continue;
			}
			FDreamCityShop Shop;
			Shop.Shop.Lot = Lot.Id;
			Shop.Seed = DreamCity::Life::ShopSeed(Shop.Shop);
			Shop.Category = DreamCity::Life::Retail;
			Shop.Hours = Retail ? DreamCity::Life::HoursCode(Retail->Spans, DreamCity::Life::LateQuarters(Shop.Seed)) : 0;
			for (const int32 Door : DreamCity::DoorsOf(*this, Lot.Id))
			{
				if (Connections.IsValidIndex(Door) && Connections[Door].Door == EDreamCityDoorKind::Shop)
				{
					Shop.Doors.Add(Door);
				}
			}
			if (!Shop.Doors.IsEmpty())
			{
				Shopping.MadeUp.Add(MoveTemp(Shop));
			}
		}
	}
	const TConstArrayView<FDreamCityShop> All = Shops.IsEmpty() ? TConstArrayView<FDreamCityShop>(Shopping.MadeUp) : TConstArrayView<FDreamCityShop>(Shops);
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		Shopping.ByLot.Add(All[Index].Shop.Lot, Index);
		for (const int32 Door : All[Index].Doors)
		{
			Shopping.ByDoor.Add(Door, Index);
		}
	}
	return Shopping;
}

uint32 FDreamCityExpansion::HoursOf(const FDreamCityId& Lot) const
{
	const int32 Found = Algo::BinarySearch(HoursLots, Lot.Value);
	return Found != INDEX_NONE && HoursCodes.IsValidIndex(Found) ? static_cast<uint32>(HoursCodes[Found]) : 0u;
}

void FDreamCityExpansion::KeepHours(const TConstArrayView<FDreamCityShop> Shops)
{
	TArray<TPair<uint64, int32>> Kept;
	for (const FDreamCityShop& Shop : Shops)
	{
		if (Shop.Hours != 0)
		{
			Kept.Emplace(Shop.Shop.Lot.Value, static_cast<int32>(Shop.Hours));
		}
	}
	Kept.Sort([](const TPair<uint64, int32>& A, const TPair<uint64, int32>& B) { return A.Key < B.Key; });
	HoursLots.Reset(Kept.Num());
	HoursCodes.Reset(Kept.Num());
	for (const TPair<uint64, int32>& Each : Kept)
	{
		// A lot has one shop: its first.
		if (HoursLots.IsEmpty() || HoursLots.Last() != Each.Key)
		{
			HoursLots.Add(Each.Key);
			HoursCodes.Add(Each.Value);
		}
	}
}
