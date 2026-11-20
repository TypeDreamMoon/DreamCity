// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityVehicleCommandlet.generated.h"

/**
 * What the traffic needs of a vehicle made as DreamCity's are made, from its skeletal mesh (DreamCity::Vehicles; Traffic.md,
 * From a vehicle's mesh):
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityVehicle (-Fbx=<file> -Folder=/Game/<folder> | -Mesh=/Game/<folder>/SK_Veh_<Name>)
 *       [-Check] [-Mass=<kg>] [-FarTriangles=4000] [-Drive=Rear|Front|All] [-Nanite] [-Role=Car|Bus|Tram]
 *       [-Class=Compact|Car|Van|Truck|Bus]
 *
 * Fbx: imported into Folder as the project imports an FBX, but for a physics asset of its own; Mesh: a skeletal mesh already
 * imported. Its Paint and Lamps slots are given the traffic's masters, unless they have them already; beside it are made
 * PA_Veh_<Name>, a CVW_Veh_<Name>_<axle> wheel class an axle, BP_Veh_<Name> and SM_Veh_<Name>, and the line a traffic's
 * Vehicles takes for it is printed. Mass unless given is its kind's, said by Class -- 12000 kg a truck's and a bus's, 1500 kg
 * any other's -- or else its size's, 1500 kg a car's and 12000 kg a bus's (longer than 9 m), and so is its role: only a Bus,
 * or a vehicle of a bus's length and no kind said, runs a city's bus lines. Class: its size checked against its kind's as
 * well, only told where it is out of it. Check: says what is not made as the standard says, and writes nothing. Run again,
 * it makes the same assets over. It fails where the vehicle is not made so (a DCV error), or a package does not save.
 */
UCLASS()
class UDreamCityVehicleCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityVehicleCommandlet();
	virtual int32 Main(const FString& Params) override;
};
