// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/BaseToolkit.h"

class FDreamCityPaintMode;

/** The Dream City Paint mode's panel: which paint the brush lays, its layers, and the brush. */
class FDreamCityPaintToolkit final : public FModeToolkit
{
public:
	explicit FDreamCityPaintToolkit(FDreamCityPaintMode& InMode);

	virtual FText GetBaseToolkitName() const override;
	virtual FName GetToolkitFName() const override;
	virtual FEdMode* GetEditorMode() const override;
	virtual TSharedPtr<SWidget> GetInlineContent() const override
	{
		return Panel;
	}
	virtual void Init(const TSharedPtr<IToolkitHost>& InitToolkitHost) override;

private:
	FDreamCityPaintMode& Mode;
	TSharedPtr<SWidget> Panel;
};
