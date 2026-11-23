// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityShopsSubsystem.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogDreamCityLife);

namespace DreamCity::Life
{
	/** What a shop's shutter is drawn in, up and down, by path alone (DreamCityShopsSubsystem.cpp). */
	void NameShutterAssets(TFunctionRef<void(const FString& Path)> Name);
}

/** The city's life: what it draws a city's shops with by path alone named for the cook (DreamCity::RuntimeAssets). */
class FDreamCityLifeModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, [](const UDreamCityData&, const TFunctionRef<void(const FString& Path)> Name)
		{
			DreamCity::Life::NameShutterAssets(Name);
		});
	}

	virtual void ShutdownModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, nullptr);
	}

private:
	const FName Module = TEXT("DreamCityLife");
};

IMPLEMENT_MODULE(FDreamCityLifeModule, DreamCityLife);
