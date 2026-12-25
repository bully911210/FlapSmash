#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LevelData.h"
#include "FlapGameMode.generated.h"

class ABird;
class ABlock;
class APad;
class APortal;
class AStage;
class UFlapSave;
class USprite;

enum class EFlapState : uint8 { Title, Map, Locker, Intro, Aiming, Flying, Settling, Won, Lost };

/** Words that jump out of the action. */
struct FPopup
{
	FVector2D At;
	FString Text;
	FLinearColor Color;
	float Size = 60.f;
	bool bCheer = false;
	float Age = 0.f;
};

/** Runs the game: menus, aim, fly, settle, then win or lose. */
UCLASS()
class AFlapGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AFlapGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Pull is the bird's offset from the sling. */
	void SetPull(const FVector2D& NewPull);
	void Release();
	void Flap();
	/** The comet flies at this spot. The other powers ignore it. */
	void UsePower(const FVector2D& AimAt);
	void Retry() { StartLevel(LevelIndex); }
	void NextLevel();
	void StartLevel(int32 Index);
	void ShowTitle();
	void ShowMap();
	void ShowLocker();
	/** Wears a reward of any kind. Wearing the same hat, trail or skin again takes it off. */
	void Equip(const FString& RewardId);
	void SetPaused(bool bPause);
	bool IsPaused() const { return bPaused; }
	/** From 0 to 1. Saved. */
	void SetVolumes(float Music, float Sound);
	float MusicVolume() const;
	float SoundVolume() const;
	/** Skips the opening camera move. */
	void SkipIntro();

	bool IsPlaying() const { return State >= EFlapState::Intro; }
	const FLevelDef& Level() const { return Levels[LevelIndex]; }
	const TArray<FLevelDef>& AllLevels() const { return Levels; }
	const FCatalog& Data() const { return Catalog; }
	int32 Index() const { return LevelIndex; }
	int32 BestStars(const FLevelDef& L) const;
	bool Owns(const FString& RewardId) const;
	const FRewardDef* Equipped() const { return Catalog.FindReward(EquippedId); }
	/** The hat, trail or skin being worn, or null. */
	const FRewardDef* Worn(const FString& Kind) const;
	bool HasPerk(const FString& Perk) const;
	/** The first level is open, and each win opens the next. The test bot can play them all. */
	bool IsOpen(int32 Index) const;
	bool HasEgg(const FLevelDef& L) const;
	int32 EggCount() const;
	int32 TotalStars() const;
	const FRewardDef* NewReward() const { return JustUnlocked; }
	FVector2D SlingSpot() const { return FVector2D(Level().SlingX, Level().SlingZ); }
	/** 0 to 1, or below 0 when there is no king. */
	float KingHealth() const;

	EFlapState State = EFlapState::Title;
	FVector2D Pull = FVector2D::ZeroVector;
	int32 Stars = 0;
	int32 Score = 0;
	int32 BirdsLeft = 0;
	int32 TargetsLeft = 0;
	bool bPowerReady = false;
	/** Counts real seconds since the state changed, unaffected by slow motion. */
	float StateClock = 0.f;
	float RealClock = 0.f;
	/** 1 fades from white to clear after a big moment. */
	float WhiteFlash = 0.f;
	FString LoadError;
	TArray<FPopup> Popups;
	UPROPERTY() TObjectPtr<ABird> Bird;
	UPROPERTY() TObjectPtr<AStage> Stage;
	/** False for the test bot, so it never touches the player's save. */
	bool bPersist = true;
	/** The test bot judges one bird at a time. */
	bool bSingleBird = false;

private:
	struct FBlast { float Due; FVector2D At; float Radius; float Damage; FLinearColor Color; };
	struct FRing { TWeakObjectPtr<USprite> Sprite; FVector2D At; bool bEgg = false; };

	void Enter(EFlapState NewState);
	void ClearLevel();
	void SpawnBird();
	void RetireBird();
	void HandleBlockHit(ABlock* Block, float Damage, bool bByBird);
	void HitKing(ABlock* King, bool bCounts);
	void BreakBlock(ABlock* Block);
	void Blast(const FBlast& B);
	void Win(const FVector2D& LastSpot);
	void OnKnock(const FHitResult& Hit, float Knock);
	void UpdateFlight(float DeltaSeconds);
	void UpdatePower(float DeltaSeconds);
	void AddRing(const FRingDef& Def, bool bEgg);
	void UpdateRings();
	void TakeRing(const FRing& Ring);
	void TakeEgg(const FRing& Ring);
	void UpdateGadgets();
	void WearOutfit();
	void UpdateFear();
	void UpdateView();
	void DrawTrail(float DeltaSeconds);
	void DrawAim();
	void Popup(const FVector2D& At, const FString& Text, const FLinearColor& Color, float Size, bool bCheer = false);
	void SlowMo(float Scale, float RealSeconds);
	void Save();
	TArray<ABlock*> Blocks() const;

	UPROPERTY() TArray<TObjectPtr<AActor>> LevelActors;
	UPROPERTY() TObjectPtr<UFlapSave> Progress;

	FCatalog Catalog;
	TArray<FLevelDef> Levels;
	TArray<FBlast> Blasts;
	TArray<FRing> Rings;
	UPROPERTY() TArray<TObjectPtr<APad>> Pads;
	UPROPERTY() TArray<TObjectPtr<APortal>> Portals;
	float GadgetRest = 0.f;
	const FRewardDef* JustUnlocked = nullptr;
	FString EquippedId;
	bool bPaused = false;
	FString ActivePower;
	FVector2D FocusSpot = FVector2D::ZeroVector;
	FVector2D TrailSpot = FVector2D::ZeroVector;
	int32 LevelIndex = 0;
	int32 Combo = 0;
	int32 KingSpot = 0;
	float RightEdge = 2500.f;
	float FlightTime = 0.f;
	float RestTime = 0.f;
	float SettleTime = 0.f;
	float SlowLeft = 0.f;
	float PowerTime = 0.f;
	float LastHitAt = -10.f;
	float StretchTick = 0.f;
};
