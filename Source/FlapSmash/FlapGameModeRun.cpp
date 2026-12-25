// Wild Run: a random route, three lives, and one pick out of three after every win.
#include "FlapGameMode.h"

#include "Art.h"
#include "FlapSave.h"
#include "Pieces.h"
#include "Stage.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlapRun, Log, All);

void AFlapGameMode::StartRun()
{
	Run = FFlapRun();
	Run.bOn = true;
	RunDice.Initialize(RunSeed != 0 ? RunSeed : FMath::Rand());
	Run.MakeRoute(Levels, RunDice);
	Deal(true);
}

void AFlapGameMode::Deal(bool bPowers)
{
	Run.MakeOffer(Catalog, RunDice, bPowers);
	StartLevel(Run.LevelIndex()); // The next level waits behind the cards.
	Enter(EFlapState::Draft);
	Stage->Frame(SlingSpot() + FVector2D(1250.f, 420.f), 2600.f, 2.f);
}

void AFlapGameMode::RunOn()
{
	if (!Run.bOn || Run.bTest || State != EFlapState::Won)
	{
		return;
	}
	const bool bKing = !Level().KingSpots.IsEmpty();
	Run.Advance(Levels, RunDice);
	Deal(bKing);
}

void AFlapGameMode::TakeCard(int32 Card)
{
	if (State != EFlapState::Draft || StateClock < 0.25f || !Run.Offer.IsValidIndex(Card))
	{
		return;
	}
	const FRunCard Picked = Run.Offer[Card];
	Run.Take(Card);
	UE_LOG(LogFlapRun, Log, TEXT("Run step %d: took %s"), Run.Cleared, *Picked.Id);
	StartLevel(Run.LevelIndex());
	UArt::Get(this).Play(TEXT("card"));
	UArt::Get(this).Play(TEXT("reward"), 0.6f, 1.15f);
	Stage->Fx->Sparkle(SlingSpot(), Picked.Color, 26, 700.f);
	Stage->Shock(SlingSpot(), 0.8f);
}

void AFlapGameMode::LoseLevel()
{
	Enter(EFlapState::Lost);
	UArt::Get(this).Music(Level().World, 0.2f);
	UArt::Get(this).Play(TEXT("lose"), 0.9f);
	if (Run.bOn && !Run.bTest)
	{
		--Run.Lives;
		UE_LOG(LogFlapRun, Log, TEXT("Run step %d: lost '%s', %d lives left"), Run.Cleared, *Level().Name, Run.Lives);
	}
}

void AFlapGameMode::ScoreRun()
{
	Progress->BestRun = FMath::Max(Progress->BestRun, Run.Cleared + 1);
}

int32 AFlapGameMode::BestRun() const { return Progress ? Progress->BestRun : 0; }

void AFlapGameMode::TestRun(const TArray<FString>& Powers, const TMap<FString, int32>& Stacks)
{
	Run = FFlapRun();
	Run.bOn = Run.bTest = true;
	Run.Powers = Powers;
	Run.Stacks = Stacks;
}
