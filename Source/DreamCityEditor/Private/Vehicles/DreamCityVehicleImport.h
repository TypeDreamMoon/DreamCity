// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityTrafficComponent.h"

class UBlueprint;
class UMaterialInstanceConstant;
class UObject;
class UPhysicsAsset;
class USkeletalMesh;
class UStaticMesh;
class UTexture;

/**
 * What a vehicle made as DreamCity's are made (Traffic.md, Making a vehicle; the vehicle standard) needs to be driven by the
 * traffic (Traffic.md, From a vehicle's mesh): from its skeletal mesh, by its bones' and material slots' names, its physics
 * asset, a wheel class for each axle, a Chaos vehicle Blueprint and the static mesh it is drawn with far off -- after checking
 * it is made as the standard says, each thing it is not reported with a DCV code.
 */
namespace DreamCity::Vehicles
{
	/** Which axles the engine drives. */
	enum class EDrive : uint8
	{
		Front,
		Rear,
		All,
	};

	/** What kind of road vehicle it is, for its size to be checked against its kind's as well as a road vehicle's. */
	enum class EVehicleClass : uint8
	{
		Compact,
		Car,
		Van,
		Truck,
		Bus,
	};

	/** Longer than this, a vehicle is of a bus's size: its mass and its role a bus's unless said. */
	inline constexpr double BusLength = 900.0;

	struct FOptions
	{
		/** Its mass, kg; 0 for its kind's or, unsaid, its size's: a car's 1500, a truck's or a bus's 12000. */
		float Mass = 0.0f;

		/** How many triangles the static mesh it is drawn with far off has at most, its lamps never fewer. */
		int32 FarTriangles = 4000;

		EDrive Drive = EDrive::Rear;

		/** The far mesh drawn by Nanite, every triangle kept, its fallback FarTriangles; else FarTriangles itself. */
		bool bNanite = false;

		/** Its role among the traffic's kinds; unset, its kind's -- a bus's for a Bus, else a car's -- or, its kind unsaid, its
		 *  size's: a bus's longer than BusLength, else a car's. */
		TOptional<EDreamCityVehicleRole> Role;

		/** Its kind, if said: its size checked against its kind's too, out of it only told (CheckSize); its mass and its role
		 *  its kind's unless said (KindOfSize). */
		TOptional<EVehicleClass> Class;

		/** Its kind in its own livery, not painted from a palette: Paint=Livery in the line said for a traffic's Vehicles. */
		bool bLivery = false;

		/** The picture its livery lays over its paint, by its first texture coordinates and as much as its alpha says: its
		 *  Paint slot's instance has Livery switched on, and this its LiveryTexture. None for no picture. */
		UTexture* LiveryTexture = nullptr;

		/** The colour its extra lamps shine, linear -- a beacon's blue: its Lamps slot's instance's ExtraColour. */
		FLinearColor ExtraColour = FLinearColor::White;

		/** Whether what is made, and the mesh given its physics asset and its materials, are saved. */
		bool bSave = true;
	};

	/** A wheel, as its bone and its vertices say: its middle, cm, its radius and width. */
	struct FWheel
	{
		FName Bone;
		FVector Center = FVector::ZeroVector;
		double Radius = 0.0;
		double Width = 0.0;
		bool bLeft = false;
		/** Its axle, 0 the frontmost. */
		int32 Axle = 0;
	};

	/** A part that comes loose when the vehicle is wrecked: its bone, at its hinge, and the box over its vertices. */
	struct FPart
	{
		FName Bone;
		FVector Hinge = FVector::ZeroVector;
		FBox Box = FBox(ForceInit);
	};

	/** What the tool reads of a vehicle's skeletal mesh. */
	struct FShape
	{
		/** Sedan01 of SK_Veh_Sedan01. */
		FString Name;
		FBox Bounds = FBox(ForceInit);
		FVector BodyBone = FVector::ZeroVector;
		/** The body's boxes: below its windows' foot and above it, or one where it has no glass; each from its wheels' middles up. */
		TArray<FBox> Body;
		/** Its wheels, the front axle's first. */
		TArray<FWheel> Wheels;
		/** Each axle's X, front to back. */
		TArray<double> Axles;
		TArray<FPart> Parts;
		int32 Triangles = 0;
		int32 LampTriangles = 0;

		bool IsBusSized() const
		{
			return Bounds.IsValid && Bounds.GetSize().X > BusLength;
		}

		/** Between its front axle and the middle of the others, cm. */
		double WheelBase() const;

		/** Halfway along its wheelbase, as WheelBase measures it -- a lorry's two axles at the back as one, between them: where
		 *  its origin is to be, and its mass; X, cm. */
		double Middle() const;

		/** Its wheels' middles' height, cm. */
		double AxleHeight() const;
	};

	/** What the tool made, and what it says of it. */
	struct FMade
	{
		/** MI_Veh_<Name>_Paint, its Paint slot's: the traffic's paint master, its own colour as its FBX brought it. */
		UMaterialInstanceConstant* Paint = nullptr;
		/** MI_Veh_<Name>_Lamps, its Lamps slot's: the traffic's lamps master, its extra lamps in their colour. */
		UMaterialInstanceConstant* Lamps = nullptr;
		UPhysicsAsset* Physics = nullptr;
		/** A wheel class for each axle, the front's first. */
		TArray<UBlueprint*> Wheels;
		UBlueprint* Vehicle = nullptr;
		UStaticMesh* Far = nullptr;
		/** The kind of vehicle it is, as text to paste into a traffic's Vehicles. */
		FString Kind;
		/** Every asset made or changed, to save. */
		TArray<UObject*> Assets;
		/** What it read and made, a line each. */
		TArray<FString> Lines;
	};

	/** The DCV codes (Traffic.md, From a vehicle's mesh, Codes): errors from 1001, warnings from 1050, what is only told from 1090. */
	namespace Codes
	{
		inline const TCHAR* const MissingBone = TEXT("DCV1001");
		inline const TCHAR* const TurnedBone = TEXT("DCV1002");
		inline const TCHAR* const WrongWay = TEXT("DCV1003");
		inline const TCHAR* const SharedVertex = TEXT("DCV1004");
		inline const TCHAR* const NoMesh = TEXT("DCV1005");
		inline const TCHAR* const BareWheel = TEXT("DCV1006");
		inline const TCHAR* const OffGround = TEXT("DCV1050");
		inline const TCHAR* const UnknownSlot = TEXT("DCV1051");
		inline const TCHAR* const LampOffBand = TEXT("DCV1052");
		inline const TCHAR* const OddSize = TEXT("DCV1053");
		inline const TCHAR* const PartTouchesBody = TEXT("DCV1054");
		inline const TCHAR* const UnknownBone = TEXT("DCV1055");
		inline const TCHAR* const FarOverBudget = TEXT("DCV1056");
		inline const TCHAR* const OddWheel = TEXT("DCV1057");
		inline const TCHAR* const OddWheelBase = TEXT("DCV1058");
		inline const TCHAR* const NoOwnColour = TEXT("DCV1059");
		inline const TCHAR* const NotItsClass = TEXT("DCV1090");
	}

	/**
	 * Reads Mesh and checks it is made as the standard says, its size against Class's too if said; false where a check it
	 * cannot do without failed.
	 */
	bool Read(const USkeletalMesh& Mesh, FShape& Out, TArray<FDreamCityDiagnostic>& Diagnostics, const TOptional<EVehicleClass>& Class = {});

	/**
	 * Whether a vehicle so shaped is a road vehicle's size, centimetres -- out of it, most likely made in other units, which
	 * it says (DCV1053); whether its wheels and its axles' span are a road vehicle's, whatever its kind (DCV1057, DCV1058); and,
	 * its Class said, whether it is its kind's size, only told (DCV1090).
	 */
	void CheckSize(const FShape& Shape, const TOptional<EVehicleClass>& Class, TArray<FDreamCityDiagnostic>& Diagnostics, const UObject* About);

	/** Whether Shape stands as a vehicle is to: the lowest of its wheels, Lowest, at Z = 0, its origin halfway along its
	 *  wheelbase (FShape::Middle) and between its wheels; DCV1050 where it does not. */
	void CheckStanding(const FShape& Shape, double Lowest, TArray<FDreamCityDiagnostic>& Diagnostics, const UObject* About);

	/** The kind a name says, Compact, Car, Van, Truck or Bus, its case as it may be; false for none of them. */
	bool ClassOf(const FString& Name, EVehicleClass& Out);

	/** What a vehicle's kind, if said, or else its size makes it, as Options have it: its mass, its role in the traffic, and
	 *  the tool's words for them -- its size's and whose its mass is, none where its mass was given. A truck is no bus, however
	 *  long: only a vehicle said to be a Bus, or of a bus's length and of no kind said, runs a city's lines. */
	struct FKindOfSize
	{
		float Mass = 1500.0f;
		EDreamCityVehicleRole Role = EDreamCityVehicleRole::Car;
		FString Size;
		FString MassOf;
	};
	FKindOfSize KindOfSize(const FShape& Shape, const FOptions& Options);

	/** An FBX imported into Folder as the project imports one, but for a physics asset of its own: its skeletal mesh, or none. */
	USkeletalMesh* Import(const FString& Fbx, const FString& Folder, TArray<UObject*>& Imported, TArray<FDreamCityDiagnostic>& Diagnostics);

	/** Reads Mesh and makes, next to it, everything the traffic needs of it; false, making nothing, where it is not made so. */
	bool Make(USkeletalMesh& Mesh, const FOptions& Options, FMade& Out, TArray<FDreamCityDiagnostic>& Diagnostics);

	/** PA_Veh_<Name>: the body's boxes on body and a box a part, each part held to the body at its hinge. */
	UPhysicsAsset* MakePhysics(USkeletalMesh& Mesh, const FShape& Shape, float Mass);

	/** CVW_Veh_<Name>_<Axle>: a wheel class an axle, its radius and width, the front's steering; its spring and its brakes as
	 *  a car's are for the load it carries of Mass, kg. */
	TArray<UBlueprint*> MakeWheels(const USkeletalMesh& Mesh, const FShape& Shape, EDrive Drive, float Mass);

	/** BP_Veh_<Name>: an ADreamCityChaosVehicle on Mesh and Physics, its wheels and engine. */
	UBlueprint* MakeVehicle(USkeletalMesh& Mesh, const FShape& Shape, UPhysicsAsset& Physics, const TArray<UBlueprint*>& Wheels, float Mass, EDrive Drive);

	/** SM_Veh_<Name>: Mesh as it was made, its slots, coordinates and colours as they are, cut to FarTriangles but its lamps. */
	UStaticMesh* MakeFar(const USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FDreamCityDiagnostic>& Diagnostics);

	/**
	 * Each slot of Mesh, built, whose texel density came out zero in a channel its first LOD has -- its texture coordinates
	 * meeting at a point, as a trim's, a pane's or a lamp's of one colour may -- given the mean of its other slots' there, or
	 * the mesh's size where none has any, and kept so (bOverrideDensities): streamed as the rest of it, not at no size. How
	 * many slots were given one.
	 */
	int32 FillZeroDensities(UStaticMesh& Mesh);

	/**
	 * MI_Veh_<Name>_Paint on Mesh's Paint slot: an instance of the traffic's paint master, its BodyColour the colour the
	 * vehicle's own material has as its FBX brought it -- the slot's, unless the tool gave it, else the one beside the mesh named
	 * Paint, its DiffuseColor or else its BaseColor -- the master's grey where it has none (DCV1059); Options' LiveryTexture
	 * laid over it where given. Made over each time, as Options say; none where Mesh has no Paint slot.
	 */
	UMaterialInstanceConstant* MakePaint(USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FString>& Lines, TArray<FDreamCityDiagnostic>& Diagnostics);

	/** MI_Veh_<Name>_Lamps on Mesh's Lamps slot: an instance of the traffic's lamps master, its ExtraColour Options'. Made over
	 *  each time; none where Mesh has no Lamps slot. */
	UMaterialInstanceConstant* MakeLamps(USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FString>& Lines);

	/** The colour Text says as R,G,B, each 0 to 255 and sRGB, made linear; false for anything else. */
	bool ColourOf(const FString& Text, FLinearColor& Out);

	/** The kind of vehicle as text a traffic's Vehicles takes, pasted: Paint=Livery where bLivery. */
	FString KindOf(UStaticMesh* Far, UClass* Actor, EDreamCityVehicleRole Role, bool bLivery);

	/** The asset named Name in the folder Mesh is in: its package, made where there is none. */
	UPackage* PackageBeside(const USkeletalMesh& Mesh, const FString& Name);

	/** Saves each of Assets' packages; false where one did not save. */
	bool Save(const TArray<UObject*>& Assets);

	void AddDiagnostic(TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, EDreamCityDiagnosticSeverity Severity, const FString& Message, const UObject* About);
}

namespace DreamCityEditor
{
	/** Make DreamCity Vehicle on a skeletal mesh's menu in the content browser. */
	void RegisterVehicleMenu();
	void UnregisterVehicleMenu();
}
