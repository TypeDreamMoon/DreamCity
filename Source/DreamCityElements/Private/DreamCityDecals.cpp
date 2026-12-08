// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDecals.h"

namespace DreamCity::Decals
{
	EDreamCityDecalTaking OfKind(const EDreamCitySurfaceKind Kind)
	{
		switch (Kind)
		{
		case EDreamCitySurfaceKind::Ground:
		case EDreamCitySurfaceKind::Carriageway:
		case EDreamCitySurfaceKind::Sidewalk:
		case EDreamCitySurfaceKind::Crossing:
		case EDreamCitySurfaceKind::Median:
		case EDreamCitySurfaceKind::Marking:
		case EDreamCitySurfaceKind::MarkingYellow:
		case EDreamCitySurfaceKind::BusLane:
		case EDreamCitySurfaceKind::BikeLane:
		case EDreamCitySurfaceKind::Plaza:
		case EDreamCitySurfaceKind::Park:
		case EDreamCitySurfaceKind::ColourPaving:
		case EDreamCitySurfaceKind::Tactile:
		case EDreamCitySurfaceKind::Hump:
		case EDreamCitySurfaceKind::HumpYellow:
			return EDreamCityDecalTaking::Takes;
		case EDreamCitySurfaceKind::Kerb:
		case EDreamCitySurfaceKind::Viaduct:
		case EDreamCitySurfaceKind::Retaining:
		case EDreamCitySurfaceKind::Tunnel:
			return EDreamCityDecalTaking::Refuses;
		default:
			return EDreamCityDecalTaking::Either;
		}
	}
}
