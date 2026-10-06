// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityIdentitySidecar.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace DreamCity
{
	FString WriteIdentitySidecar(const FDreamCityId& City, const TConstArrayView<FDreamCityIdentityRecord> Identities)
	{
		TArray<int32> Order;
		for (int32 Index = 0; Index < Identities.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.Sort([&Identities](const int32 A, const int32 B)
		{
			const FDreamCityIdentityRecord& RA = Identities[A];
			const FDreamCityIdentityRecord& RB = Identities[B];
			if (RA.Id != RB.Id)
			{
				return RA.Id < RB.Id;
			}
			return RA.Recipe != RB.Recipe ? RA.Recipe < RB.Recipe : A < B;
		});

		TArray<TSharedPtr<FJsonValue>> Entries;
		for (const int32 Index : Order)
		{
			const FDreamCityIdentityRecord& Record = Identities[Index];
			const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
			Entry->SetStringField(TEXT("id"), Record.Id.ToString());
			Entry->SetStringField(TEXT("kind"), FDreamCityId::KindName(Record.Id.Kind));
			Entry->SetStringField(TEXT("recipe"), Record.Recipe);
			Entry->SetBoolField(TEXT("positionAnchored"), Record.bPositionAnchored);
			if (Record.Parent.IsValid())
			{
				Entry->SetStringField(TEXT("parent"), Record.Parent.ToString());
			}
			Entries.Add(MakeShared<FJsonValueObject>(Entry));
		}

		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("format"), TEXT("dreamcity-identities"));
		Root->SetNumberField(TEXT("version"), 1);
		Root->SetStringField(TEXT("city"), City.ToString());
		Root->SetArrayField(TEXT("identities"), Entries);

		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		return Text;
	}

	bool SaveIdentitySidecar(const FString& Path, const FDreamCityId& City, const TConstArrayView<FDreamCityIdentityRecord> Identities)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), /*Tree=*/true);
		return FFileHelper::SaveStringToFile(WriteIdentitySidecar(City, Identities), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}
