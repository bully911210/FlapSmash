#include "FlapRules.h"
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

#endif
