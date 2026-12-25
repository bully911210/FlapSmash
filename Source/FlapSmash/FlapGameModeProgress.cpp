// What the player owns: volumes, stars, eggs, rewards and outfits.
#include "FlapGameMode.h"

#include "Art.h"
#include "FlapSave.h"
#include "Kismet/GameplayStatics.h"
#include "Pieces.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlapSave, Log, All);

void AFlapGameMode::SetVolumes(float Music, float Sound)
{
	Progress->MusicVolume = FMath::Clamp(Music, 0.f, 1.f);
	Progress->SoundVolume = FMath::Clamp(Sound, 0.f, 1.f);
	UArt::Get(this).SetVolumes(Progress->MusicVolume, Progress->SoundVolume);
	Save();
}

float AFlapGameMode::MusicVolume() const { return Progress ? Progress->MusicVolume : 1.f; }
float AFlapGameMode::SoundVolume() const { return Progress ? Progress->SoundVolume : 1.f; }

int32 AFlapGameMode::BestStars(const FLevelDef& L) const { return Progress ? Progress->BestStars.FindRef(L.Name) : 0; }

bool AFlapGameMode::Owns(const FString& RewardId) const { return Progress && Progress->UnlockedRewards.Contains(RewardId); }

const FRewardDef* AFlapGameMode::Worn(const FString& Kind) const { return Progress ? Catalog.FindReward(Progress->Worn.FindRef(Kind)) : nullptr; }

bool AFlapGameMode::HasPerk(const FString& Perk) const
{
	return Catalog.Rewards.ContainsByPredicate([&](const FRewardDef& R) { return R.Kind == TEXT("perk") && R.Power == Perk && Owns(R.Id); });
}

bool AFlapGameMode::IsOpen(int32 Index) const
{
	return !bPersist || Index <= 0 || (Levels.IsValidIndex(Index) && (BestStars(Levels[Index - 1]) > 0 || BestStars(Levels[Index]) > 0));
}

int32 AFlapGameMode::NextUnbeaten() const
{
	for (int32 i = 0; i < Levels.Num(); ++i)
	{
		if (IsOpen(i) && BestStars(Levels[i]) == 0)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool AFlapGameMode::HasEgg(const FLevelDef& L) const { return Progress && Progress->Eggs.Contains(L.Name); }
int32 AFlapGameMode::EggCount() const { return Progress ? Progress->Eggs.Num() : 0; }

int32 AFlapGameMode::TotalStars() const
{
	int32 Total = 0;
	for (const FLevelDef& L : Levels)
	{
		Total += BestStars(L);
	}
	return Total;
}

void AFlapGameMode::WearOutfit()
{
	if (Bird)
	{
		Bird->Dress(Worn(TEXT("hat")), Worn(TEXT("skin")));
	}
}

void AFlapGameMode::Equip(const FString& RewardId)
{
	const FRewardDef* Reward = Catalog.FindReward(RewardId);
	if (!Reward || Reward->Kind == TEXT("perk") || Run.bOn)
	{
		return; // Perks always work, so there is nothing to put on.
	}
	if (Reward->Kind != TEXT("power") && (Owns(RewardId) || !bPersist))
	{
		FString& Now = Progress->Worn.FindOrAdd(Reward->Kind);
		Now = Now == RewardId ? FString() : RewardId;
		WearOutfit();
		Save();
	}
	else if (Owns(RewardId) || !bPersist)
	{
		EquippedId = Progress->Equipped = RewardId;
		bPowerReady = Bird && PowerUsed == 0 && State <= EFlapState::Aiming;
		Save();
	}
}

void AFlapGameMode::Save()
{
	if (bPersist && !UGameplayStatics::SaveGameToSlot(Progress, UFlapSave::Slot, 0))
	{
		UE_LOG(LogFlapSave, Error, TEXT("Could not save progress"));
	}
}

