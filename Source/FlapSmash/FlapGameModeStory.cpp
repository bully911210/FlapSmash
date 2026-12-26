// Story scenes: when they play, and what comes after them.
#include "FlapGameMode.h"

#include "Art.h"
#include "Cutscene.h"
#include "FlapSave.h"
#include "Misc/Paths.h"
#include "Stage.h"

bool AFlapGameMode::PlayStory(const FString& Name, int32 Index, TFunction<void()> Then)
{
	FSceneDef Scene;
	if (!Levels.IsValidIndex(Index) || !ACutscene::Load(Name, Scene))
	{
		return false;
	}
	ClearLevel();
	LevelIndex = Index;
	FLevelDef Bare = Levels[Index]; // The level's own light and weather, without its pieces.
	Bare.Decos.Reset();
	Bare.Winds.Reset();
	Bare.SlingZ = 0.f;
	FWorldDef World = *Catalog.FindWorld(Bare.World);
	World.Shade = Bare.Look.Shade.IsEmpty() ? World.Shade : Bare.Look.Shade; // Shadows match the light.
	Stage->Dress(Bare, World);
	UArt::Get(this).Music(World.Id, 0.4f); // Leaves room for the voices.
	StoryName = Name;
	AfterStory = MoveTemp(Then);
	SkipAskedAt = -100.f;
	WhiteFlash = 0.f;
	Story = GetWorld()->SpawnActor<ACutscene>();
	Story->Begin(Scene, Stage, World, Worn(TEXT("hat")), Worn(TEXT("skin")));
	Enter(EFlapState::Story);
	return true;
}

void AFlapGameMode::EndStory()
{
	if (State != EFlapState::Story)
	{
		return;
	}
	Progress->Stories.Add(StoryName);
	Save();
	const TFunction<void()> Then = MoveTemp(AfterStory);
	AfterStory = nullptr;
	Then(); // Building the level clears the scene away.
}

void AFlapGameMode::SkipStory()
{
	constexpr float AskSeconds = 2.5f;
	if (RealClock - SkipAskedAt < AskSeconds)
	{
		UArt::Get(this).Hush();
		EndStory();
		return;
	}
	SkipAskedAt = RealClock; // One stray click must not cost the scene.
}

void AFlapGameMode::OpenLevel(int32 Index)
{
	const FString Name = FString::FromInt(Index + 1);
	if (!bStories || Progress->Stories.Contains(Name) || !PlayStory(Name, Index, [this, Index]() { StartLevel(Index); }))
	{
		StartLevel(Index);
	}
}

void AFlapGameMode::LeaveLevel(bool bToMap)
{
	const auto Leave = [this, bToMap]()
	{
		if (bToMap)
		{
			ShowMap();
		}
		else
		{
			NextLevel();
		}
	};
	const FString Name = FString::Printf(TEXT("%d-end"), LevelIndex + 1);
	if (!bStories || Progress->Stories.Contains(Name) || !PlayStory(Name, LevelIndex, Leave))
	{
		Leave();
	}
}

bool AFlapGameMode::HasStory() const
{
	return !Run.bOn && FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("Data/Scenes") / FString::FromInt(LevelIndex + 1) + TEXT(".json"));
}

void AFlapGameMode::ReplayStory()
{
	const int32 Index = LevelIndex;
	PlayStory(FString::FromInt(Index + 1), Index, [this, Index]() { StartLevel(Index); });
}
