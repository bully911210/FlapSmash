#include "FlapRules.h"
#include "FlapRun.h"
#include "LevelData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const FString CatalogJson = TEXT(R"({"materials":[{"id":"target","color":"FF0000","health":5,"massPerArea":0.001}],
		"rewards":[{"id":"r","name":"R","description":"","color":"FFFFFF","power":"comet"}],"worlds":[{"id":"w"}]})");

	bool LevelIsValid(const FString& Json, FLevelDef& Out)
	{
		FCatalog Catalog;
		FString Error;
		return LevelData::ParseCatalog(CatalogJson, Catalog, Error) && LevelData::ParseLevel(Json, Catalog, Out, Error);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlapRulesTest, "FlapSmash.Rules", Flags)
bool FFlapRulesTest::RunTest(const FString&)
{
	const FVector2D Launch = FlapRules::LaunchVelocity(FVector2D(-9999.f, 0.f));
	TestEqual(TEXT("A long pull is capped at full speed"), float(Launch.X), FlapRules::MaxLaunchSpeed, 0.1f);
	TestTrue(TEXT("Pulling down launches up"), FlapRules::LaunchVelocity(FVector2D(0.f, -200.f)).Y > 0.f);
	TestTrue(TEXT("A tiny pull does not launch"), FlapRules::LaunchVelocity(FVector2D(5.f, 5.f)).IsZero());
	TestEqual(TEXT("A light knock does nothing"), FlapRules::Damage(500.f, 3), 0.f);
	TestTrue(TEXT("Saved flaps hit harder"), FlapRules::Damage(9000.f, 2) > FlapRules::Damage(9000.f, 0));
	TestTrue(TEXT("A heavier feather hits harder"), FlapRules::FlapBonus(2, FlapRules::HeavyFeather) > FlapRules::FlapBonus(2));
	TestEqual(TEXT("Winning with the last bird is one star"), FlapRules::Stars(0), 1);
	TestEqual(TEXT("Stars stop at three"), FlapRules::Stars(9), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlapLevelDataTest, "FlapSmash.LevelData", Flags)
bool FFlapLevelDataTest::RunTest(const FString&)
{
	FLevelDef Level;
	const FString Block = TEXT(R"({"material":"target","x":7,"z":1,"width":10,"height":10})");
	TestTrue(TEXT("A valid level loads"), LevelIsValid(TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"rewardId":"r","blocks":[)") + Block + TEXT("]}"), Level));
	TestEqual(TEXT("Flaps are read"), Level.Flaps, 2);
	TestEqual(TEXT("Block position is read"), Level.Blocks.Num() ? Level.Blocks[0].X : 0.f, 7.f);

	FLevelDef Bad;
	TestFalse(TEXT("Broken JSON is refused"), LevelIsValid(TEXT("{"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("No target is refused"), LevelIsValid(TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"blocks":[]})"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("An unknown reward is refused"), LevelIsValid(TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"rewardId":"x","blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("An unknown material is refused"), LevelIsValid(TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"blocks":[{"material":"x","width":1,"height":1}]})"), Bad));

	Bad = FLevelDef();
	TestFalse(TEXT("An unknown world is refused"), LevelIsValid(TEXT(R"({"name":"L","world":"x","slingZ":350,"flaps":2,"blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("A gate that slides into the ground is refused"), LevelIsValid(
		TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"gates":[{"x":1,"gapZ":300,"gapSize":300,"travel":200}],"blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("Missing flaps are refused"), LevelIsValid(TEXT(R"({"name":"L","world":"w","slingZ":350,"blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("A gap below the ground is refused"), LevelIsValid(
		TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"gates":[{"x":1,"gapZ":100,"gapSize":300}],"blocks":[)") + Block + TEXT("]}"), Bad));

	Bad = FLevelDef();
	TestFalse(TEXT("A portal that leads nowhere is refused"), LevelIsValid(
		TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"portals":[{"x":900,"z":500,"toX":950,"toZ":500}],"blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("A pad with no spring is refused"), LevelIsValid(
		TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"pads":[{"x":900,"speed":0}],"blocks":[)") + Block + TEXT("]}"), Bad));
	Bad = FLevelDef();
	TestFalse(TEXT("Two golden eggs are refused"), LevelIsValid(
		TEXT(R"({"name":"L","world":"w","slingZ":350,"flaps":2,"eggs":[{"x":1,"z":9},{"x":2,"z":9}],"blocks":[)") + Block + TEXT("]}"), Bad));

	FCatalog Catalog;
	TArray<FLevelDef> Levels;
	FString Error;
	const bool bLoaded = LevelData::LoadAll(Catalog, Levels, Error);
	TestTrue(TEXT("The shipped data loads: ") + Error, bLoaded);
	TestEqual(TEXT("There are 25 levels"), Levels.Num(), 25);
	TSet<FString> Prizes;
	for (const FLevelDef& L : Levels)
	{
		TestTrue(L.Name + TEXT(" has a reward of its own"), Catalog.FindReward(L.RewardId) && !Prizes.Contains(L.RewardId));
		TestFalse(L.Name + TEXT(" belongs to a chapter"), L.Chapter.IsEmpty());
		TestEqual(L.Name + TEXT(" hides one golden egg"), L.Eggs.Num(), 1);
		Prizes.Add(L.RewardId);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlapRunTest, "FlapSmash.WildRun", Flags)
bool FFlapRunTest::RunTest(const FString&)
{
	FCatalog Catalog;
	TArray<FLevelDef> Levels;
	FString Error;
	if (!TestTrue(TEXT("The shipped data loads"), LevelData::LoadAll(Catalog, Levels, Error)))
	{
		return false;
	}
	FRandomStream Dice(7);
	FFlapRun Run;
	Run.MakeRoute(Levels, Dice);
	TestEqual(TEXT("A run has two levels from each of five chapters"), Run.Route.Num(), 10);
	for (int32 i = 0; i < Run.Route.Num(); ++i)
	{
		TestEqual(TEXT("Every second level is a king"), Levels[Run.Route[i]].KingSpots.Num() > 0, i % 2 == 1);
		TestTrue(TEXT("The route goes forward"), i == 0 || Run.Route[i] > Run.Route[i - 1]);
	}
	Run.MakeOffer(Catalog, Dice, true);
	TestTrue(TEXT("The first pick is a power"), Run.Offer.Num() == 3 && Run.Offer[0].bPower && Run.Offer[1].bPower && Run.Offer[2].bPower);
	TestFalse(TEXT("There is no fourth card"), Run.Take(3));
	const FString First = Run.Offer[1].Id;
	TestTrue(TEXT("A card can be taken"), Run.Take(1));
	TestTrue(TEXT("The power is in hand"), Run.Powers == TArray<FString>{ First });

	// Pick at random for a long time: no doubles on the table, no stack above its limit, nothing for a power not in hand.
	for (int32 i = 0; i < 200; ++i)
	{
		Run.MakeOffer(Catalog, Dice, i % 10 == 9);
		TSet<FString> Seen;
		for (const FRunCard& Card : Run.Offer)
		{
			TestFalse(TEXT("No card is offered twice"), Seen.Contains(Card.Id));
			Seen.Add(Card.Id);
			const FUpgradeDef* U = Catalog.Upgrades.FindByPredicate([&Card](const FUpgradeDef& D) { return D.Id == Card.Id; });
			TestTrue(TEXT("The card fits the run"), Card.bPower ? !Run.Powers.Contains(Card.Id) : U && Run.Has(Card.Id) < U->Max && (U->Needs.IsEmpty() || Run.Powers.Contains(U->Needs)));
		}
		if (!Run.Offer.IsEmpty())
		{
			Run.Take(Dice.RandRange(0, Run.Offer.Num() - 1));
		}
	}
	TestEqual(TEXT("All four powers can be fused"), Run.Powers.Num(), 4);
	TestEqual(TEXT("Every extra life counts"), Run.Lives, FFlapRun::StartLives + Run.Has(TEXT("life")));

	for (int32 i = 0; i < 10; ++i)
	{
		Run.Advance(Levels, Dice);
	}
	TestTrue(TEXT("After ten levels a tougher lap starts"), Run.Loop == 1 && Run.Step == 0 && Run.Cleared == 10);
	return true;
}

#endif
