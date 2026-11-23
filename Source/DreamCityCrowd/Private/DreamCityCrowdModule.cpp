// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "Modules/ModuleManager.h"

namespace DreamCity::Crowd
{
	/** What a person is drawn with where the crowd names none, by path alone (DreamCityCrowdComponent.cpp). */
	void NameFigureAssets(TFunctionRef<void(const FString& Path)> Name);
}

/** The crowd: what it draws a city's people with by path alone named for the cook (DreamCity::RuntimeAssets). */
class FDreamCityCrowdModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, [](const UDreamCityData&, const TFunctionRef<void(const FString& Path)> Name)
		{
			DreamCity::Crowd::NameFigureAssets(Name);
		});
	}

	virtual void ShutdownModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, nullptr);
	}

private:
	const FName Module = TEXT("DreamCityCrowd");
};

IMPLEMENT_MODULE(FDreamCityCrowdModule, DreamCityCrowd);
