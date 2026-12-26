#include "FlapRun.h"

void FFlapRun::MakeRoute(const TArray<FLevelDef>& Levels, FRandomStream& Dice)
{
	Route.Reset();
	struct FSpan { int32 From, To; };
	TArray<FSpan> Chapters;
	for (int32 From = 0; From < Levels.Num();)
	{
		int32 To = From;
		while (To < Levels.Num() && Levels[To].Chapter == Levels[From].Chapter)
		{
			++To;
		}
		Chapters.Add({ From, To });
		From = To;
	}
	// One chapter out of every fifth of the game, so a run always climbs from its first worlds to its last.
	const int32 Legs = FMath::Min(ChaptersPerRun, Chapters.Num());
	for (int32 Leg = 0; Leg < Legs; ++Leg)
	{
		const FSpan Pick = Chapters[Dice.RandRange(Leg * Chapters.Num() / Legs, (Leg + 1) * Chapters.Num() / Legs - 1)];
		if (Pick.To - Pick.From > 1)
		{
			Route.Add(Dice.RandRange(Pick.From, Pick.To - 2));
		}
		Route.Add(Pick.To - 1); // The king closes every chapter.
	}
}

void FFlapRun::MakeOffer(const FCatalog& Catalog, FRandomStream& Dice, bool bPowersOnly)
{
	TArray<FRunCard> Pool;
	TArray<float> Weights;
	for (const FRewardDef& R : Catalog.Rewards)
	{
		if (bPowersOnly && R.Kind == TEXT("power") && !Powers.Contains(R.Power))
		{
			Pool.Add({ R.Power, R.Name, R.Description, R.Icon, FLinearColor(FColor::FromHex(R.Color)), true });
			Weights.Add(1.f);
		}
	}
	for (int32 Pass = Pool.Num() < Cards ? 0 : 1; Pass < 1; ++Pass)
	{
		// Too few powers left to fill the table, so upgrades take the free places.
		const float Weight = Pool.IsEmpty() ? 1.f : 0.0001f;
		for (const FUpgradeDef& U : Catalog.Upgrades)
		{
			if (Has(U.Id) < U.Max && (U.Needs.IsEmpty() || Powers.Contains(U.Needs)))
			{
				Pool.Add({ U.Id, U.Name, U.Description, U.Icon, FLinearColor(FColor::FromHex(U.Color)), false });
				Weights.Add(U.Weight * Weight);
			}
		}
	}
	Offer.Reset();
	while (Offer.Num() < Cards && !Pool.IsEmpty())
	{
		float Total = 0.f;
		for (const float W : Weights)
		{
			Total += W;
		}
		float Roll = Dice.FRand() * Total;
		int32 Pick = 0;
		while (Pick < Pool.Num() - 1 && (Roll -= Weights[Pick]) > 0.f)
		{
			++Pick;
		}
		Offer.Add(Pool[Pick]);
		Pool.RemoveAt(Pick);
		Weights.RemoveAt(Pick);
	}
}

bool FFlapRun::Take(int32 Card)
{
	if (!Offer.IsValidIndex(Card))
	{
		return false;
	}
	const FRunCard Picked = Offer[Card];
	Offer.Reset();
	if (Picked.bPower)
	{
		Powers.AddUnique(Picked.Id);
	}
	else
	{
		++Stacks.FindOrAdd(Picked.Id);
		Lives += Picked.Id == TEXT("life") ? 1 : 0;
	}
	return true;
}

void FFlapRun::Advance(const TArray<FLevelDef>& Levels, FRandomStream& Dice)
{
	++Cleared;
	if (IsLastStep())
	{
		++Loop;
		Step = 0;
		MakeRoute(Levels, Dice);
		return;
	}
	++Step;
}
