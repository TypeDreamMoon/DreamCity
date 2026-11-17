// Copyright DreamMoon. All Rights Reserved.

// A kit's pack: several pieces placed together as one -- read as it is written, its box its pieces' taken together; laid
// whole by mesh(Kit.Pack), each piece where it stands in it, the pack placed as a slot of its box would be, to the bit;
// each piece tagged as the pack is, the pack one piece of the dressing; laid whole or not at all. And written into a kit's
// text as a tool writes it, read back as it was written, to the bit, a pack written again written over.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifePackTests
{
	/** A table and a chair, and a set of them with a menu board by its mesh. */
	const TCHAR* const Kit = TEXT(R"DCK(kit "@test/kits/Life"
{
    Table { Size = (80cm, 80cm, 75cm); Pivot = (40cm, 40cm, 0); Tags = "table"; }
    Chair { Size = (45cm, 45cm, 90cm); Pivot = (22.5cm, 22.5cm, 0); }
    pack CafeSet
    {
        Tags = "cafe";
        place Table { At = (0, 0, 0); }
        place Chair { At = (60cm, 0, 0); Rotation = (0, 180deg, 0); }
        place Chair { At = (-60cm, 0, 0); Scale = 0.9; }
        place "/Game/Props/SM_Menu" { At = (0, 80cm, 0); Rotation = (0, 90.125deg, 0); Scale = (1, 1, 1.25); }
    }
    category Seats = { CafeSet: 2, Chair };
}
)DCK");

	/** The set laid on a lot, and beside it a slot of the set's own box laid the same way. */
	const TCHAR* const Cafe = TEXT(R"DCG(
grammar Cafe
{
    Lot -> Set Ref
    Set -> mesh(Kit.CafeSet, Fit = None, Place = 0.5, Offset = (0, 2m, 0))
    Ref -> mesh(Kit.Twin, Fit = None, Place = 0.5, Offset = (0, 2m, 0))
}
)DCG");
}

using namespace DreamCityLifePackTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPackTest, "DreamCity.Kits.Pack.APackReadsAsWrittenAndPlacesToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPackTest::RunTest(const FString& Parameters)
{
	const FDreamCityDckResult Read = DreamCity::Dck::Compile(Kit);
	const FDreamCityKit* Life = Read.Find(TEXT("@test/kits/Life"));
	if (!TestTrue(FString::Printf(TEXT("the kit compiles: %s"), *DreamCityTests::Grammar::DescribeDiagnostics(Read.Diagnostics)), Life && !Read.HasErrors()))
	{
		return false;
	}
	const int32 SetIndex = Life->FindSlot(TEXT("CafeSet"));
	if (!TestTrue(TEXT("the set is a slot of the kit, a pack of four"), SetIndex != INDEX_NONE && Life->Slots[SetIndex].IsPack() && Life->Slots[SetIndex].Members.Num() == 4))
	{
		return false;
	}
	const FDreamCityKitSlot& Set = Life->Slots[SetIndex];
	const TArray<FDreamCityKitPackMember>& Members = Set.Members;
	TestTrue(TEXT("tagged as written, with no mesh of its own"), Set.Tags == TArray<FString>{ TEXT("cafe") } && Set.Mesh.IsEmpty());
	TestTrue(TEXT("the table where it stands"), Members[0].Slot == TEXT("Table") && Members[0].At == FVector::ZeroVector && Members[0].Rotation == FRotator::ZeroRotator);
	TestTrue(TEXT("a chair turned about"), Members[1].Slot == TEXT("Chair") && Members[1].At == FVector(60.0, 0.0, 0.0) && Members[1].Rotation == FRotator(0.0, 180.0, 0.0));
	TestTrue(TEXT("a chair smaller"), Members[2].Scale == FVector(0.9));
	TestTrue(TEXT("the menu by its mesh, turned and scaled as written, to the bit"), Members[3].Slot.IsNone() && Members[3].Mesh == TEXT("/Game/Props/SM_Menu")
		&& Members[3].Rotation == FRotator(0.0, 90.125, 0.0) && Members[3].Scale == FVector(1.0, 1.0, 1.25) && Members[3].At == FVector(0.0, 80.0, 0.0));
	// Its box: the table's, the chairs' as they stand, and the menu, which nothing measures here, a point.
	FBox Expected(ForceInit);
	for (const FDreamCityKitPackMember& Member : Members)
	{
		const int32 Slot = Member.Slot.IsNone() ? INDEX_NONE : Life->FindSlot(Member.Slot);
		const FBox Own = Slot == INDEX_NONE ? FBox(FVector::ZeroVector, FVector::ZeroVector) : FBox(-Life->Slots[Slot].Pivot, Life->Slots[Slot].Size - Life->Slots[Slot].Pivot);
		Expected += Own.TransformBy(Member.Transform());
	}
	TestTrue(FString::Printf(TEXT("its box its pieces' (%s)"), *Set.Size.ToString()), Set.Size.Equals(Expected.GetSize(), 1e-9) && Set.Pivot.Equals(-Expected.Min, 1e-9)
		&& FMath::IsNearlyEqual(Set.Size.X, 162.75, 1e-6) && FMath::IsNearlyEqual(Set.Size.Y, 120.0, 1e-6) && FMath::IsNearlyEqual(Set.Size.Z, 90.0, 1e-6));

	// Laid on a lot beside a slot of its own box laid the same way: each piece where it stands in the pack, after that.
	FDreamCityKit WithTwin = *Life;
	FDreamCityKitSlot& Twin = WithTwin.Slots.Add_GetRef(FDreamCityKitSlot());
	Twin.Name = TEXT("Twin");
	Twin.Size = Set.Size;
	Twin.Pivot = Set.Pivot;
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, Cafe, TEXT("Cafe"), Grammar, &WithTwin))
	{
		return false;
	}
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Cafe"), FVector2D(300.0, -150.0), 25.0, 800.0, 600.0, 0.0);
	const FDreamCityGrammarOutput Output = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, WithTwin);
	const TArray<const FDreamCityGrammarInstance*> Pieces = [&Output]()
	{
		TArray<const FDreamCityGrammarInstance*> Out;
		for (const FDreamCityGrammarInstance& Each : Output.Instances)
		{
			if (Each.Rule == TEXT("Set"))
			{
				Out.Add(&Each);
			}
		}
		return Out;
	}();
	const FDreamCityGrammarInstance* Ref = Output.Instances.FindByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Rule == TEXT("Ref"); });
	if (!TestTrue(TEXT("four pieces of the set, and the twin"), Pieces.Num() == 4 && Ref))
	{
		return false;
	}
	bool bWhere = true;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		bWhere &= Pieces[Index]->Transform.Equals(Members[Index].Transform() * Ref->Transform, 0.0);
	}
	TestTrue(TEXT("each piece where it stands in the pack, the pack where its twin is, to the bit"), bWhere);
	TestTrue(TEXT("each its own slot or mesh"), Pieces[0]->Slot == TEXT("Table") && Pieces[1]->Slot == TEXT("Chair") && Pieces[2]->Slot == TEXT("Chair")
		&& Pieces[3]->Slot.IsNone() && Pieces[3]->Asset == TEXT("/Game/Props/SM_Menu"));
	TSet<FDreamCityId> Ids;
	for (const FDreamCityGrammarInstance* Piece : Pieces)
	{
		Ids.Add(Piece->Instance);
	}
	TestEqual(TEXT("each of its own identity"), Ids.Num(), 4);
	TestTrue(TEXT("one place in the dressing: each piece's path the pack's, numbered"), Pieces[0]->Path.EndsWith(TEXT("/mesh[0].0")) && Pieces[3]->Path.EndsWith(TEXT("/mesh[0].3")));
	int32 Tagged = 0;
	for (const FDreamCityGrammarSettle& Settle : Output.Settles)
	{
		Tagged += Ids.Contains(Settle.Of) && Settle.Tags.Contains(TEXT("cafe")) ? 1 : 0;
	}
	TestEqual(TEXT("each piece tagged as the pack is"), Tagged, 4);
	FString Difference;
	TestTrue(TEXT("laid again, the same to the bit"), DreamCityTests::Grammar::AreBitIdentical(Output, DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, WithTwin), Difference));

	// Stretched, a pack is not laid: it is laid whole or not at all.
	FDreamCityGrammarIR Stretched;
	if (DreamCityTests::Grammar::CompileGrammar(*this, TEXT("grammar S\n{\n    Lot -> mesh(Kit.CafeSet, Fit = Stretch)\n}"), TEXT("S"), Stretched, &WithTwin))
	{
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Stretched, WithTwin);
		TestTrue(TEXT("a stretched pack is said, and nothing laid"), Out.Instances.IsEmpty() && DreamCityTests::Grammar::HasDiagnostic(Out.Diagnostics, DreamCity::GrammarCodes::PackNotWhole));
	}

	// Written into the kit's text as a tool writes it, numbers no decimal says exactly among them, and read back to the bit.
	TArray<FDreamCityKitPackMember> Written;
	FDreamCityKitPackMember& Odd = Written.AddDefaulted_GetRef();
	Odd.Slot = TEXT("Chair");
	Odd.At = FVector(0.1, -60.000000001, 1.0 / 3.0);
	Odd.Rotation = FRotator(-0.0, 90.125, 1e-7);
	Odd.Scale = FVector(1.0 / 3.0);
	FDreamCityKitPackMember& Menu = Written.AddDefaulted_GetRef();
	Menu.Mesh = TEXT("/Game/Props/SM_Menu");
	Menu.At = FVector(12345.678901234567, 0.0, -2.5e-5);
	Menu.Scale = FVector(1.0, 2.0, 0.75);
	const FDreamCityDckEdit Saved = DreamCity::Dck::SetPack(Kit, TEXT("@test/kits/Life"), TEXT("Odd"), { TEXT("odd"), TEXT("cafe") }, Written);
	const FDreamCityDckResult Reread = DreamCity::Dck::Compile(Saved.Text);
	const FDreamCityKit* Again = Reread.Find(TEXT("@test/kits/Life"));
	const int32 OddIndex = Again ? Again->FindSlot(TEXT("Odd")) : INDEX_NONE;
	if (TestTrue(FString::Printf(TEXT("the pack is written and compiles (%s)"), *Saved.Error), Saved.Succeeded() && !Reread.HasErrors() && OddIndex != INDEX_NONE))
	{
		const FDreamCityKitSlot& Back = Again->Slots[OddIndex];
		bool bSame = Back.Members.Num() == Written.Num() && Back.Tags == TArray<FString>{ TEXT("odd"), TEXT("cafe") };
		for (int32 Index = 0; bSame && Index < Written.Num(); ++Index)
		{
			const FDreamCityKitPackMember& A = Written[Index];
			const FDreamCityKitPackMember& B = Back.Members[Index];
			bSame = A.Slot == B.Slot && A.Mesh == B.Mesh && FMemory::Memcmp(&A.At, &B.At, sizeof(FVector)) == 0 && FMemory::Memcmp(&A.Scale, &B.Scale, sizeof(FVector)) == 0
				&& FMemory::Memcmp(&A.Rotation, &B.Rotation, sizeof(FRotator)) == 0;
		}
		TestTrue(TEXT("read back as written, to the bit"), bSame);
		TestTrue(TEXT("the rest of the kit as it was"), Again->FindSlot(TEXT("CafeSet")) != INDEX_NONE && Again->FindCategory(TEXT("Seats")) != INDEX_NONE);
		// Written again, over the one there.
		Written.SetNum(1);
		const FDreamCityDckEdit Over = DreamCity::Dck::SetPack(Saved.Text, TEXT("@test/kits/Life"), TEXT("Odd"), {}, Written);
		const FDreamCityDckOutline Outline = DreamCity::Dck::Outline(Over.Text);
		const FDreamCityDckOutlineKit* Listed = Outline.Find(TEXT("@test/kits/Life"));
		const FDreamCityDckResult Third = DreamCity::Dck::Compile(Over.Text);
		const FDreamCityKit* Thrice = Third.Find(TEXT("@test/kits/Life"));
		TestTrue(TEXT("written again, written over: one pack Odd, of the one piece"), Over.Succeeded() && Listed && Listed->Packs == TArray<FString>{ TEXT("CafeSet"), TEXT("Odd") }
			&& Thrice && Thrice->FindSlot(TEXT("Odd")) != INDEX_NONE && Thrice->Slots[Thrice->FindSlot(TEXT("Odd"))].Members.Num() == 1);
	}
	TestTrue(TEXT("a pack is not written over a slot"), !DreamCity::Dck::SetPack(Kit, TEXT("@test/kits/Life"), TEXT("Chair"), {}, Written).Succeeded());
	TestTrue(TEXT("numbers written as they read: no exponent, a minus kept on 0"), DreamCity::Dck::NumberText(0.1, TEXT("cm")) == TEXT("0.1cm")
		&& DreamCity::Dck::NumberText(-0.0) == TEXT("-0") && !DreamCity::Dck::NumberText(2.5e-5).Contains(TEXT("e")) && DreamCity::Dck::NumberText(180.0, TEXT("deg")) == TEXT("180deg"));

	// What a kit cannot say of a pack.
	using namespace DreamCity::DckCodes;
	struct FWrong
	{
		const TCHAR* Source;
		const TCHAR* Code;
	};
	const FWrong Wrongs[] =
	{
		{ TEXT("kit \"@a/k\" { pack P { place Missing { At = (0, 0, 0); } } }"), UnknownName },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack P { place A { At = (0, 0, 0); } } pack Q { place P { At = (0, 0, 0); } } }"), WrongArgument },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack P { Tags = \"p\"; } }"), MissingArgument },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack A { place A { At = (0, 0, 0); } } }"), DuplicateName },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack P { place A { At = (0, 0, 0); Spin = 3; } } }"), UnknownArgument },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack P { place A { At = (0, 0); } } }"), WrongArgument },
		{ TEXT("kit \"@a/k\" { A { Size = 1m; } pack P { place A { Rotation = (0, 90cm, 0); } } }"), Dimension },
	};
	for (const FWrong& Wrong : Wrongs)
	{
		const TArray<FDreamCityDiagnostic> Diagnostics = DreamCity::Dck::Compile(Wrong.Source).Diagnostics;
		if (!TestTrue(FString::Printf(TEXT("%s is said, in: %s"), Wrong.Code, Wrong.Source), DreamCityTests::Grammar::HasDiagnostic(Diagnostics, Wrong.Code)))
		{
			AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Diagnostics));
		}
	}
	return true;
}

#endif
