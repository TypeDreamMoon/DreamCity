// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/BaseToolkit.h"

class FDreamCityRoadsMode;

/** The Dream City Roads mode's panel: the city it moves the roads of, what its last step did, a lane to draw, and the city's
 *  edits -- each with what its last compile said of it, to go to or take out. */
class FDreamCityRoadsToolkit final : public FModeToolkit
{
public:
	explicit FDreamCityRoadsToolkit(FDreamCityRoadsMode& InMode);

	virtual FText GetBaseToolkitName() const override;
	virtual FName GetToolkitFName() const override;
	virtual FEdMode* GetEditorMode() const override;
	virtual TSharedPtr<SWidget> GetInlineContent() const override
	{
		return Panel;
	}
	virtual void Init(const TSharedPtr<IToolkitHost>& InitToolkitHost) override;

private:
	FDreamCityRoadsMode& Mode;
	TSharedPtr<SWidget> Panel;
};
