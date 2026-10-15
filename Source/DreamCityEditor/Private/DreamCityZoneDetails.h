// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class ADreamCityZoneActor;

// A Dream City Zone's details: the district it names is typed, in the rule itself, or picked from the districts of the cities
// it is for as their last compile in this session found them, in a row of its own under the rules. Before any compile there is
// nothing to pick from, and it is free text. A zone the last compile left out shows what it said, in a row under that.
namespace DreamCityEditor
{
	class FDreamCityZoneDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance();

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
	};

	/** Sets the zone's District to District and ticks it in: one undoable edit, followed as any edit of the details is. */
	void PickDistrict(ADreamCityZoneActor& Zone, FName District);

	/** Registers the details of the zone actor, and takes them away again. */
	void RegisterZoneDetails();
	void UnregisterZoneDetails();
}
