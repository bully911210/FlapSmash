#pragma once

#include "CoreMinimal.h"
#include "LevelData.h"

/** What one pick shows: an upgrade, or a power to add. */
struct FRunCard
{
	FString Id;
	FString Name;
	FString Description;
	FString Icon;
	FLinearColor Color = FLinearColor::White;
	bool bPower = false;
};

/** One Wild Run: a random route through the levels, three lives, and upgrades that stack until it ends. Holds no actors, so it is easy to test. */
struct FFlapRun
{
	static constexpr int32 StartLives = 3;
	static constexpr int32 Cards = 3;
	static constexpr int32 ChaptersPerRun = 5;

	bool bOn = false;
	/** The test bot's fixed set of upgrades, on a level of its choice. */
	bool bTest = false;
	int32 Step = 0;
	/** Goes up each time the whole route is beaten. Blocks get tougher. */
	int32 Loop = 0;
	int32 Lives = StartLives;
	int32 Cleared = 0;
	TArray<int32> Route;
	TArray<FString> Powers;
	TMap<FString, int32> Stacks;
	TArray<FRunCard> Offer;

	int32 Has(const FString& Id) const { return Stacks.FindRef(Id); }
	int32 LevelIndex() const { return Route.IsValidIndex(Step) ? Route[Step] : 0; }
	bool IsLastStep() const { return Step + 1 >= Route.Num(); }

	/** Two levels from each of five chapters, spread over the whole game: any one of them, then its king. */
	void MakeRoute(const TArray<FLevelDef>& Levels, FRandomStream& Dice);
	void MakeOffer(const FCatalog& Catalog, FRandomStream& Dice, bool bPowersOnly);
	/** False when there is no such card. */
	bool Take(int32 Card);
	/** Moves to the next level, or starts a tougher lap. */
	void Advance(const TArray<FLevelDef>& Levels, FRandomStream& Dice);
};
