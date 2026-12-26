#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AutoPlayer.generated.h"

/**
 * Test bot, started with -AutoPlay. It logs every shot and quits when done.
 * -Level=N picks the level (from 0). -Equip=id gives it a power.
 * Without a plan it tries a spread of single shots, one bird each, to prove the level can be won. -First=N and -Shots=N pick some of them.
 * -Plan=angle,power,flaps,flapBelowZ,powerAtX;... plays those shots as one full attempt.
 * -Random=N plays N full attempts with made-up shots, to measure how hard the level is. -Seed=N changes them. -MaxFlaps=0 proves flapping matters. They steer with small mistakes, like a fair player.
 * -Mouse plays with the real pointer and mouse buttons instead of calling the game directly. -KeepSave uses the save file, so give it a -userdir of its own.
 * -Touch does the same with made-up fingers and leaves the real pointer alone. It also gives a PC the phone layout.
 * -Snap=seconds saves a picture that often. -Tour shows the title and map before the plan.
 * -Stories=26-30 plays those story scenes one after the other and quits, -Stories=30-end just that one. Nothing else shows them to the bot. With -Snap=0.5 it takes pictures: Story_026_00001 and so on.
 * -StoryCheck proves the rules around the scenes: one click asks, two skip, a scene seen once stays away, STORY replays it, and a king has an ending. Quits with STORYCHECK ok or FAILED.
 * -SkipAt=1.5 with -Stories skips the first scene at that second with two clicks, logs if somebody was speaking before and half a second after, and quits. Needs sound, so leave out -nosound.
 * -ShowScreen=map|locker|pause opens that screen, saves one picture and quits. -Page=N picks the map page (from 0).
 */
UCLASS()
class AAutoPlayer : public AActor
{
	GENERATED_BODY()
public:
	AAutoPlayer();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FShot
	{
		float Angle = 0.f;
		float Power = 1.f;
		int32 Flaps = 0;
		/** The bot flaps when the bird falls below this height. Below 0 it steers instead, like a player: gaps first, then a villain. */
		float FlapBelowZ = 0.f;
		/** The bot uses its power past this point. 0 means never. */
		float PowerAtX = 0.f;
	};

	void ReadPlan(const FString& Text);
	void StartShot();
	void MakeUpShots();
	void AddRandomShot();
	void TickWild();
	bool bWild = false;
	/** True when a flap now helps to reach the next gap or villain. */
	bool ShouldFlap(const FShot& Shot);
	void FinishShot();
	void Quit();
	void TickShowScreen();
	void TickStories();
	void CheckStories();
	TArray<FString> StoriesLeft;
	bool bShowStories = false;
	float StorySnapAt = 0.f;
	/** 0 means scenes play to the end. */
	float SkipAt = 0.f;
	FString ShowScreen;
	int32 ShowPage = 0;
	/** Real seconds, so it runs while the game is paused. 0 means not reached yet. */
	double ShowOpenedAt = 0.0;
	double ShowShotAt = 0.0;
	bool bShowTaken = false;
	/** Acts through the real key binding, so the bot also tests the controls. */
	float NextClickAt = 0.f;
	void ClickButton(const FString& Label);
	void PressKey(const FKey& Key);
	void SendKey(const FKey& Key, EInputEvent Event);
	void SendFinger(ETouchType::Type Type);
	/** Taps the power icon first, then the target. */
	void TapPowerAt(const FVector2D& Aim);
	/** A tap takes a frame to arrive. A second one on the icon before that would switch the power off again. */
	float NextPowerTapAt = 0.f;
	/** Pulls with a made-up finger: down at the sling, then along the pull as seen from that spot. */
	void DragFinger(const FVector2D& Pull);
	FVector2D FingerDownAt = FVector2D::ZeroVector;
	FVector2D Finger = FVector2D::ZeroVector;
	/** Puts the real mouse pointer on a point of the play plane. */
	void PointAt(const FVector2D& Spot);
	/** With -Mouse, shoots by dragging with the real pointer. */
	void DragShot(const FVector2D& Pull);
	void UsePowerAt(const FVector2D& Aim);
	bool bMouse = false;
	bool bHolding = false;
	FKey ClickNext;
	int32 ClickWait = 0;
	void LogMouseAccuracy() const;

	TArray<FShot> Shots;
	int32 Current = 0;
	int32 FlapsUsed = 0;
	int32 Wins = 0;
	int32 WinsWithoutFlaps = 0;
	int32 LevelIndex = 0;
	int32 TargetsAtStart = 0;
	int32 RandomLeft = 0;
	int32 Attempts = 0;
	float LastFlapAt = -1.f;
	/** True once the current shot has been counted as finished. */
	bool bCounted = false;
	int32 MaxFlaps = 3;
	bool bPowers = false;
	bool bPlan = false;
	FRandomStream Dice;
	bool bTour = false;
	float SnapEvery = 0.f;
	float SnapDue = 0.f;
	float PeakZ = 0.f;
	float LastX = 0.f;
	float PullTime = 0.f;
	int32 SnapCount = 0;
	int32 ViewTicks = 0;
};
