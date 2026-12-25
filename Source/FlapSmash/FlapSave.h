#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "FlapSave.generated.h"

UCLASS()
class UFlapSave : public USaveGame
{
	GENERATED_BODY()
public:
	static inline const FString Slot = TEXT("FlapSmash");

	UPROPERTY() TArray<FString> UnlockedRewards;
	UPROPERTY() FString Equipped;
	UPROPERTY() TMap<FString, int32> BestStars;
};
