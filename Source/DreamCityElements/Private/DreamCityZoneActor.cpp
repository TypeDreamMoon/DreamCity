// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZoneActor.h"

#include "Components/SplineComponent.h"
#include "Components/TextRenderComponent.h"
#include "DreamCityActor.h"
#include "DreamCityGeometry.h"
#include "DreamCityZoneShade.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Crc.h"

namespace DreamCityZoneActorPrivate
{
	/** A square 50 m on a side, the shape a zone starts with. */
	constexpr double StartingHalf = 2500.0;

	/** How high above its points the fill lies, so it does not fight the ground it covers, and the name above it, cm. */
	constexpr double FillLift = 20.0;
	constexpr double NameLift = 60.0;

	/** How much of the colour shows through the fill: a light veil, the ground still plain under it. */
	constexpr float FillOpacity = 0.16f;

	/** How tall the name is written, cm. */
	constexpr float NameSize = 500.0f;

	/** Splits the curve between two input keys until each piece's midpoint lies within Tolerance of its chord. */
	void Divide(const USplineComponent& Spline, const float KeyA, const FVector& A, const float KeyB, const FVector& B, const double Tolerance, const int32 Depth, TArray<FVector>& Out)
	{
		const float KeyMiddle = (KeyA + KeyB) * 0.5f;
		const FVector Middle = Spline.GetLocationAtSplineInputKey(KeyMiddle, ESplineCoordinateSpace::World);
		if (Depth >= 12 || FMath::PointDistToSegment(Middle, A, B) <= Tolerance)
		{
			return;
		}
		Divide(Spline, KeyA, A, KeyMiddle, Middle, Tolerance, Depth + 1, Out);
		Out.Add(Middle);
		Divide(Spline, KeyMiddle, Middle, KeyB, B, Tolerance, Depth + 1, Out);
	}

	/** A muted colour of a hue, light enough to read under a veil. */
	FLinearColor Muted(const float Degrees, const uint8 Saturation = 95, const uint8 Value = 200)
	{
		return FLinearColor::MakeFromHSV8(static_cast<uint8>(FMath::Fmod(Degrees, 360.0f) * 255.0f / 360.0f), Saturation, Value);
	}
}

ADreamCityZoneActor::ADreamCityZoneActor()
{
	using namespace DreamCityZoneActorPrivate;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;
	Spline->ClearSplinePoints(false);
	const FVector Corners[] = { FVector(-StartingHalf, -StartingHalf, 0), FVector(StartingHalf, -StartingHalf, 0), FVector(StartingHalf, StartingHalf, 0), FVector(-StartingHalf, StartingHalf, 0) };
	for (const FVector& Corner : Corners)
	{
		Spline->AddSplinePoint(Corner, ESplineCoordinateSpace::Local, false);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Corners); ++Index)
	{
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Spline->SetClosedLoop(true, false);
	Spline->UpdateSpline();
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// A city reads its zones whole: in a partitioned world they are always loaded. A game never reads them.
	bIsSpatiallyLoaded = false;
	bIsEditorOnlyActor = true;

	Shade = CreateEditorOnlyDefaultSubobject<UDreamCityZoneShadeComponent>(TEXT("Shade"));
	if (Shade)
	{
		Shade->SetupAttachment(Spline);
	}
	// The name lies on the ground, face up, read from the south with north at the top of the page.
	Label = CreateEditorOnlyDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	if (Label)
	{
		Label->SetupAttachment(Spline);
		// Written the same size however the zone is scaled.
		Label->SetUsingAbsoluteScale(true);
		Label->SetRelativeRotation(FRotator(90.0, 180.0, 0.0));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(NameSize);
		Label->SetCastShadow(false);
		Label->SetHiddenInGame(true);
	}
#endif
}

TArray<FVector2D> ADreamCityZoneActor::Outline(const double Tolerance) const
{
	using namespace DreamCityZoneActorPrivate;
	TArray<FVector> Points;
	const int32 Count = Spline ? Spline->GetNumberOfSplinePoints() : 0;
	// An outline is closed: the last point joins the first by the curve, or by a straight line if the spline has been left open.
	const int32 Segments = Spline && Spline->IsClosedLoop() ? Count : Count - 1;
	for (int32 Segment = 0; Segment < Segments; ++Segment)
	{
		const FVector A = Spline->GetLocationAtSplinePoint(Segment, ESplineCoordinateSpace::World);
		const FVector B = Spline->GetLocationAtSplinePoint((Segment + 1) % Count, ESplineCoordinateSpace::World);
		Points.Add(A);
		if (Spline->GetSplinePointType(Segment) != ESplinePointType::Linear)
		{
			Divide(*Spline, static_cast<float>(Segment), A, static_cast<float>(Segment + 1), B, Tolerance, 0, Points);
		}
	}
	if (Count > 0 && !Spline->IsClosedLoop())
	{
		Points.Add(Spline->GetLocationAtSplinePoint(Count - 1, ESplineCoordinateSpace::World));
	}
	TArray<FVector2D> Ring;
	Ring.Reserve(Points.Num());
	for (const FVector& Point : Points)
	{
		Ring.Add(FVector2D(Point));
	}
	return Ring;
}

bool ADreamCityZoneActor::Serves(const ADreamCityActor* Candidate) const
{
	if (!Candidate)
	{
		return true;
	}
	if (!City.IsNull())
	{
		return City.Get() == Candidate;
	}
	return Candidate->GetLevel() == GetLevel();
}

FLinearColor ADreamCityZoneActor::Tint() const
{
	using namespace DreamCityZoneActorPrivate;
	if (Rules.bReserve && Rules.Reserve != EDreamCityZoneReserve::None)
	{
		switch (Rules.Reserve)
		{
		case EDreamCityZoneReserve::Park:
			return Muted(105.0f, 110, 175);
		case EDreamCityZoneReserve::Plaza:
			return Muted(35.0f, 60, 205);
		default:
			return Muted(18.0f, 85, 195);
		}
	}
	if (Rules.bDistrict && !Rules.District.IsNone())
	{
		// From the name's letters, not from the engine's number for the name, which differs from one session to the next.
		return Muted(static_cast<float>(FCrc::StrCrc32(*Rules.District.ToString().ToLower()) % 360));
	}
	return Muted(215.0f, 40, 190);
}

FString ADreamCityZoneActor::Describe() const
{
	TArray<FString> Parts;
	if (Rules.bReserve)
	{
		Parts.Add(Rules.Reserve == EDreamCityZoneReserve::None ? FString(TEXT("not reserved")) : StaticEnum<EDreamCityZoneReserve>()->GetNameStringByValue(static_cast<int64>(Rules.Reserve)));
	}
	if (Rules.bDistrict)
	{
		Parts.Add(Rules.District.IsNone() ? FString(TEXT("(no district)")) : Rules.District.ToString());
	}
	if (Rules.bHeight)
	{
		Parts.Add(TEXT("height"));
	}
	if (Rules.bSetback)
	{
		Parts.Add(TEXT("setback"));
	}
	if (Rules.bCoverage)
	{
		Parts.Add(TEXT("coverage"));
	}
	if (Rules.bGrammar)
	{
		Parts.Add(TEXT("grammar"));
	}
	if (Rules.bUse)
	{
		Parts.Add(TEXT("use"));
	}
	if (Rules.bYard)
	{
		Parts.Add(Rules.Yard.IsNone() ? TEXT("no yards") : TEXT("yards"));
	}
	if (Rules.bParty)
	{
		Parts.Add(Rules.Party == EDreamCityZoneParty::Shared ? TEXT("shared walls") : TEXT("detached"));
	}
	return FString::Join(Parts, TEXT(", "));
}

void ADreamCityZoneActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
#if WITH_EDITOR
	// The editor says when the spline is edited -- in the viewport, in the details, or by an undo -- and when the zone is
	// renamed.
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
	FCoreUObjectDelegates::OnObjectPropertyChanged.AddUObject(this, &ADreamCityZoneActor::PropertyChanged);
	FCoreDelegates::OnActorLabelChanged.RemoveAll(this);
	FCoreDelegates::OnActorLabelChanged.AddUObject(this, &ADreamCityZoneActor::LabelChanged);
	if (Spline && !Spline->IsClosedLoop())
	{
		Spline->SetClosedLoop(true, true);
	}
	RefreshShade();
#endif
}

void ADreamCityZoneActor::UnregisterAllComponents(const bool bForReregister)
{
#if WITH_EDITOR
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
	FCoreDelegates::OnActorLabelChanged.RemoveAll(this);
#endif
	Super::UnregisterAllComponents(bForReregister);
}

#if WITH_EDITOR
void ADreamCityZoneActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	RefreshShade();
}

void ADreamCityZoneActor::PostEditUndo()
{
	Super::PostEditUndo();
	Undone();
}

void ADreamCityZoneActor::PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation)
{
	// An actor undone with an annotation is not told the other way.
	Super::PostEditUndo(TransactionAnnotation);
	Undone();
}

void ADreamCityZoneActor::Undone()
{
	RefreshShade();
	// A point, a rule or the city put back is a change to the zone: what follows it follows.
	FPropertyChangedEvent Event(FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Rules)), EPropertyChangeType::ValueSet);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(this, Event);
}

void ADreamCityZoneActor::PropertyChanged(UObject* Object, FPropertyChangedEvent& Event)
{
	if (Spline && Object == Spline)
	{
		if (!Spline->IsClosedLoop())
		{
			Spline->SetClosedLoop(true, true);
		}
		RefreshShade();
	}
}

void ADreamCityZoneActor::LabelChanged(AActor* Changed)
{
	if (Changed == this)
	{
		RefreshShade();
	}
}

void ADreamCityZoneActor::RefreshShade()
{
	using namespace DreamCityZoneActorPrivate;
	if (!Spline || !Spline->IsRegistered())
	{
		return;
	}
	const FLinearColor Colour = Tint();
	// The outline the engine draws for a spline, in the zone's colour.
	Spline->SetUnselectedSplineSegmentColor(Colour);
	const TArray<FVector2D> Ring = Outline(25.0);
	double Plane = 0.0;
	const int32 Count = Spline->GetNumberOfSplinePoints();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Plane += Spline->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::World).Z / Count;
	}
	if (Shade)
	{
		Shade->SetShape(Ring, Plane + FillLift, FLinearColor(Colour.R, Colour.G, Colour.B, FillOpacity));
	}
	if (Label)
	{
		const FString Says = LeftOutWhy.IsEmpty() ? Describe() : TEXT("left out: ") + LeftOutWhy;
		const FString Name = GetActorLabel();
		Label->SetText(FText::FromString(Says.IsEmpty() ? Name : Name + TEXT("\n") + Says));
		// A zone the city left out is named in a warm colour, whatever it says.
		Label->SetTextRenderColor((LeftOutWhy.IsEmpty() ? Colour : Muted(20.0f, 150, 230)).ToFColor(true));
		if (Ring.Num() >= 3)
		{
			const FVector2D Middle = DreamCityGeometry::Centroid(Ring);
			Label->SetWorldLocation(FVector(Middle, Plane + NameLift));
		}
	}
}

void ADreamCityZoneActor::SetLeftOut(const FString& Why, const FString& Message)
{
	if (Why == LeftOutWhy && Message == LeftOutMessage)
	{
		return;
	}
	LeftOutWhy = Why;
	LeftOutMessage = Message;
	RefreshShade();
}
#endif
