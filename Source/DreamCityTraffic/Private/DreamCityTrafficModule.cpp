// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityVehicleLook.h"
#include "Modules/ModuleManager.h"

namespace DreamCity::Traffic
{
	/** What its signals' lamps and its trains' crossings are drawn with by path alone (DreamCityTrafficComponent.cpp,
	 *  DreamCityTrainsComponent.cpp). */
	void NameSignalAssets(TFunctionRef<void(const FString& Path)> Name);
	void NameTrainAssets(TFunctionRef<void(const FString& Path)> Name);
}

/** The traffic: what it draws a city's vehicles, signals and crossings with by path alone named for the cook (DreamCityData.h,
 *  DreamCity::RuntimeAssets). */
class FDreamCityTrafficModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, [](const UDreamCityData&, const TFunctionRef<void(const FString& Path)> Name)
		{
			namespace Traffic = DreamCity::Traffic;
			Traffic::NameSignalAssets(Name);
			Traffic::NameTrainAssets(Name);
			for (const TCHAR* Path : { Traffic::VehiclePaintMasterPath, Traffic::VehicleLampsMasterPath, Traffic::VehicleGlassMasterPath, Traffic::VehicleGlassFarMasterPath })
			{
				Name(Path);
			}
			Name(DreamCity::BoxMesh);
		});
	}

	virtual void ShutdownModule() override
	{
		DreamCity::RuntimeAssets::SetNames(Module, nullptr);
	}

private:
	const FName Module = TEXT("DreamCityTraffic");
};

IMPLEMENT_MODULE(FDreamCityTrafficModule, DreamCityTraffic);
