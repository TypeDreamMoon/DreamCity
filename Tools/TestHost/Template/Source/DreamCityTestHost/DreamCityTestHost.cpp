// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTestHost.h"
#include "Modules/ModuleManager.h"

// The default implementation on purpose: the host has no behaviour of its own -- the smoke run is made only when
// its switch is on the command line -- so anything a test observes comes from the plugins under test and not from here.
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, DreamCityTestHost, "DreamCityTestHost");
