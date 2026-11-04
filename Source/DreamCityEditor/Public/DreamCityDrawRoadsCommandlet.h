// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityDrawRoadsCommandlet.generated.h"

class UWorld;
struct FDreamCityCompiledCity;

/**
 * Draws the roads a city's .dct writes out point by point, line(...), as Dream City splines in its map, so a hand can shape
 * them in the level, and has the .dct read them from there:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityDrawRoads -City=<file> [-Map=/Game/...] [-Folder=<City>/Roads] [-Write]
 *
 * Each road of the network is a spline of its own, labelled with the road's name in Folder, its points as written -- each
 * point a straight one, heights kept -- and the road's identity, so every block and lot that hangs off it stays as it was.
 * Its statement becomes spline("Folder/Name", Class = ..., Level = ..., Title = ...). Without -Write it says what it would
 * draw and changes nothing. With it, it builds the city from the text as it was and from the splines, and writes the map and
 * the .dct -- the .dct as it was kept beside it, <file>.before-splines -- only where the two cities' lots are the same, every
 * one in identity and outline. The map defaults to the asset's, /Game/DreamCity/<file name>_Map.
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityDrawRoads -City=<file> -Streets [-Box=x0,y0,x1,y1] [-Map=/Game/...] [-Write [-Anyway]]
 *
 * Draws the small roads the city's fills laid instead, as the city actor's Draw Small Roads As Splines does
 * (DreamCityEditor::DrawSmallRoadsIn), as the city is built now rather than as it was last baked: those in the blocks the
 * box touches, in metres, or every one; and writes only where the city read from them is the same, lot for lot -- or, with
 * -Anyway, saying how many lots are not.
 */
UCLASS()
class UDreamCityDrawRoadsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityDrawRoadsCommandlet();

	virtual int32 Main(const FString& Params) override;

private:
	int32 DrawStreets(UWorld& World, const FString& File, const FString& Text, const FDreamCityCompiledCity& City, const FString& Params, bool bWrite);
};
