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
	/** Reward ids being worn, by kind: hat, trail, skin or smash. */
	UPROPERTY() TMap<FString, FString> Worn;
	/** Names of the levels whose golden egg was found. */
	UPROPERTY() TSet<FString> Eggs;
	/** Names of the story scenes the player has seen. */
	UPROPERTY() TSet<FString> Stories;
	/** Most levels cleared in one Wild Run. */
	UPROPERTY() int32 BestRun = 0;
	/** True once the game has set itself to the screen's own resolution. After that the player's choice stands. */
	UPROPERTY() bool bScreenSet = false;
	UPROPERTY() float MusicVolume = 1.f;
	UPROPERTY() float SoundVolume = 1.f;
};
