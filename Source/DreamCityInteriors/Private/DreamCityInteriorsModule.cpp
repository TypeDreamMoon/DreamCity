// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityRoomEvents.h"
#include "Modules/ModuleManager.h"

/** The rooms: what they draw a city's shop fronts with by path alone named for the cook (DreamCity::RuntimeAssets). */
class FDreamCityInteriorsModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, [](const UDreamCityData&, const TFunctionRef<void(const FString& Path)> Name)
		{
			Name(DreamCity::Interiors::ShopGlassMaterial);
		});
	}

	virtual void ShutdownModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, nullptr);
	}

private:
	const FName Module = TEXT("DreamCityInteriors");
};

IMPLEMENT_MODULE(FDreamCityInteriorsModule, DreamCityInteriors);
