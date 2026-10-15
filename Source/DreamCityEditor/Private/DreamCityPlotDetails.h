// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

// A Dream City Plot's details show what the plot is. One drawn has its shape, its setback and the stand-in building it grows;
// one made by claiming a lot the city generated has the lot, how it stands with the city, and a button that gives it back. What
// is only the other kind's is not shown; with both kinds selected, everything is.
namespace DreamCityEditor
{
	class FDreamCityPlotDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance();

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
	};

	/** Registers the details of the plot actor, and takes them away again. */
	void RegisterPlotDetails();
	void UnregisterPlotDetails();
}
