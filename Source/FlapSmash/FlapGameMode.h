#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LevelData.h"
#include "FlapRun.h"
#include "FlapGameMode.generated.h"

class ABird;
class ABlock;
class ACutscene;
class APad;
class APortal;
class AStage;
class UFlapSave;
class USprite;

enum class EFlapState : uint8 { Title, Map, Locker, Draft, Story, Intro, Aiming, Flying, Settling, Won, Lost };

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
	/** Every power aims at this spot. */
	void UsePower(const FVector2D& AimAt);
	/** In a Wild Run this works only after losing a life. */
	void Retry();
	/** Wild Run. */
	void StartRun();
	void TakeCard(int32 Card);
	/** Leaves a won level for the next pick. */
	void RunOn();
	void TestRun(const TArray<FString>& Powers, const TMap<FString, int32>& Stacks);
	int32 BestRun() const;
	/** The powers that fire together: the worn one, or all of the run's. */
	TArray<FString> PowersNow() const;
	int32 PowerUsesLeft() const;
	void NextLevel();
	void StartLevel(int32 Index);
	/** Starts a level the way a player does: with its story scene first, if that has not been seen yet. */
	void OpenLevel(int32 Index);
	/** Leaves a won level for the next one or the map. A scene about the ending comes first. */
	void LeaveLevel(bool bToMap);
	/** Plays the scene of this level again, from the pause menu. */
	void ReplayStory();
	bool HasStory() const;
	/** Asks once, then skips. */
	void SkipStory();
	void EndStory();
	/** Plays a scene by name, seen before or not. False when there is none. */
	bool PlayStory(const FString& Name, int32 Index, TFunction<void()> Then);
	/** How long ago the player asked to skip, in seconds. */
	float SkipAskedAt = -100.f;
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
	/** Living enemies the player cannot see whole. Must always be 0 while aiming; the test bot checks it. */
	int32 HiddenEnemies();
	/** Whether an enemy still in play reaches into this part of the screen. Both corners go from 0 to 1. */
	bool IsEnemyIn(const FBox2D& Part, float Shape) const;
	/** How many of these a button, icon or word covers, on every usual shape of screen. Logs them too. */
	int32 CoveredEnemies(const TArray<const ABlock*>& Seen);
	/** The living king, or null. */
	const ABlock* King() const;
	/** The first open level without a star, or -1 when every level is won. */
	int32 NextUnbeaten() const;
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
	/** The scene on show, only in the Story state. */
	UPROPERTY() TObjectPtr<ACutscene> Story;
	FFlapRun Run;
	/** 0 deals differently every time. */
	int32 RunSeed = 0;
	/** False for the test bot, so it never touches the player's save. */
	bool bPersist = true;
	/** The test bot judges one bird at a time. */
	bool bSingleBird = false;
	/** The test bot goes straight to the levels. */
	bool bStories = true;

private:
	struct FBlast { float Due; FVector2D At; float Radius; float Damage; FLinearColor Color; bool bIce = false; };
	struct FBolt { FVector2D From; FVector2D To; float Age; float Width; };
	struct FHole { FVector2D At; float Age; float NextBite; float Size; };
	struct FRing { TWeakObjectPtr<USprite> Sprite; FVector2D At; bool bEgg = false; };

	void Enter(EFlapState NewState);
	void ClearLevel();
	void SpawnBird();
	void RetireBird(ABird* Gone);
	/** Every bird in the air, the one the camera follows first. */
	TArray<ABird*> Flyers() const;
	ABird* AddFlyer(const FVector2D& At, const FVector2D& Velocity, float Size);
	/** How often a Wild Run upgrade was taken. */
	int32 Up(const TCHAR* Id) const { return Run.bOn ? Run.Has(Id) : 0; }
	int32 PowerUses(const FString& Power) const;
	void PowerBurst(const FVector2D& At, const FLinearColor& Color, const FString& Name);
	void UseComet(const FVector2D& AimAt);
	void UseFlock(const FVector2D& AimAt);
	void UseDash(const FVector2D& AimAt);
	void UseHole(const FVector2D& AimAt);
	void Chain(const FVector2D& From, int32 Jumps, float Damage, TSet<ABlock*> Struck);
	void OpenHole(const FVector2D& At, float Size);
	void UpdateHoles(float DeltaSeconds);
	void DrawHole(const FVector2D& At, float Size, float Age);
	void DrawBolts(float DeltaSeconds);
	void IceBurst(const FVector2D& At, float Radius);
	void KnockPowers(ABird& B, const FVector2D& At);
	void Deal(bool bPowers);
	void LoseLevel();
	void SetUpScreen();
	void ScoreRun();
	void HandleBlockHit(ABlock* Block, float Damage, bool bByBird);
	void HitKing(ABlock* King, bool bCounts);
	void BreakBlock(ABlock* Block);
	/** The worn smash: particles that fly out of a beaten villain. */
	void SmashBurst(const FRewardDef& Smash, const FVector2D& At);
	void Blast(const FBlast& B);
	void Win(const FVector2D& LastSpot);
	void OnKnock(ABird& B, const FHitResult& Hit, float Knock);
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
	/** Nobody may hide: villains thrown out of the level are beaten, and a king climbs back in. */
	void CatchEscapes();
	void MoveKing(ABlock* King);
	/** Shows every living villain, and the level from this X on. */
	void FrameLevel(float From, float Speed, bool bJump = false);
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
	FString StoryName;
	TFunction<void()> AfterStory;
	TArray<FBlast> Blasts;
	TArray<FRing> Rings;
	UPROPERTY() TArray<TObjectPtr<APad>> Pads;
	UPROPERTY() TArray<TObjectPtr<APortal>> Portals;
	float GadgetRest = 0.f;
	const FRewardDef* JustUnlocked = nullptr;
	FString EquippedId;
	bool bPaused = false;
	UPROPERTY() TArray<TObjectPtr<ABird>> Flock;
	TArray<FBolt> Bolts;
	TArray<FHole> Holes;
	FRandomStream RunDice;
	/** Chance that changes how a level plays. Pictures and particles use FMath instead, so the look can never affect play. */
	FRandomStream PlayDice;
	int32 PowerUsed = 0;
	float PowerRest = 0.f;
	bool bReborn = false;
	FVector2D FocusSpot = FVector2D::ZeroVector;
	FVector2D TrailSpot = FVector2D::ZeroVector;
	/** Which of a royal trail's two colours came last. */
	bool bSecondColor = false;
	int32 LevelIndex = 0;
	int32 Combo = 0;
	int32 KingSpot = 0;
	float RightEdge = 2500.f;
	float FlightTime = 0.f;
	float SettleTime = 0.f;
	float SlowLeft = 0.f;
	float LastHitAt = -10.f;
	float StretchTick = 0.f;
};
