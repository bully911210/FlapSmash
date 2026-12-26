// The map, the locker and the pause menu.
#include "FlapHUD.h"

#include "Art.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "FlapGameMode.h"
#include "FlapTouch.h"
#include "GameFramework/GameUserSettings.h"

namespace
{
	constexpr int32 VolumeSteps = 5;
	constexpr int32 ChaptersPerAct = 5;
	/** Rewards in one row of the locker. A kind with more goes on to the next page. */
	constexpr int32 LockerRow = 8;
	/** How wide the painted sky is in the world, to turn a shift in cm into part of the picture. */
	constexpr float PaintedSkyWidth = 11200.f;
	const TCHAR* LockerKinds[] = { TEXT("power"), TEXT("hat"), TEXT("trail"), TEXT("smash"), TEXT("skin"), TEXT("perk") };
	const TCHAR* LockerTitles[] = { TEXT("POWERS"), TEXT("HATS"), TEXT("TRAILS"), TEXT("SMASHES"), TEXT("BIRD COLOURS"), TEXT("PERKS") };

	TArray<FString> MenuChapters(const TArray<FLevelDef>& Levels)
	{
		TArray<FString> Chapters;
		for (const FLevelDef& L : Levels)
		{
			Chapters.AddUnique(L.Chapter);
		}
		return Chapters;
	}

	bool IsWorn(const AFlapGameMode& Mode, const FRewardDef& Reward)
	{
		if (!Mode.Owns(Reward.Id))
		{
			return false;
		}
		if (Reward.Kind == TEXT("perk"))
		{
			return true; // Perks always work once won.
		}
		const FRewardDef* Current = Reward.Kind == TEXT("power") ? Mode.Equipped() : Mode.Worn(Reward.Kind);
		return Current && Current->Id == Reward.Id;
	}
}

// ---------------------------------------------------------------- helpers

void AFlapHUD::FitPicture(const FString& Name, const FVector2D& Centre, float Box, const FLinearColor& Color, float Degrees)
{
	float Aspect = UArt::Get(this).Info(Name).Aspect;
	Aspect = Aspect > 0.f ? Aspect : 1.f;
	Picture(Name, Centre, Aspect >= 1.f ? FVector2D(Box, Box / Aspect) : FVector2D(Box * Aspect, Box), Color, Degrees);
}

float AFlapHUD::FitHeight(const FString& Text, float Height, float Room) const
{
	return FMath::Min(Height, Height * Room / FMath::Max(1.f, WordsWidth(Text.ToUpper(), Height)));
}

FLinearColor AFlapHUD::IconTint(const FRewardDef& Reward)
{
	return Reward.Kind == TEXT("trail") || Reward.Kind == TEXT("smash") ? FLinearColor(FColor::FromHex(Reward.Color)) : FLinearColor::White;
}

void AFlapHUD::Fill(const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color)
{
	const FVector2D Corner = (Centre - Size * 0.5f) * Scale;
	DrawRect(Color, Corner.X, Corner.Y, Size.X * Scale, Size.Y * Scale);
}

// ---------------------------------------------------------------- map

void AFlapHUD::TurnPage(int32 Page)
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	const int32 Count = Mode ? MenuChapters(Mode->AllLevels()).Num() : 0;
	const int32 Next = FMath::Clamp(Page, 0, FMath::Max(0, Count - 1));
	if (Next != MapPage)
	{
		MapPage = Next;
		PageTurnedAt = Clock;
	}
}

void AFlapHUD::DrawMap(AFlapGameMode& Mode)
{
	const TArray<FLevelDef>& Levels = Mode.AllLevels();
	const TArray<FString> Chapters = MenuChapters(Levels);
	if (Chapters.IsEmpty())
	{
		return;
	}
	MapPage = FMath::Clamp(MapPage, 0, Chapters.Num() - 1);
	Shade(0.72f * UiEase(Mode.StateClock * 2.f));

	const float Turned = Clock - PageTurnedAt;
	const FString& Chapter = Chapters[MapPage];
	const bool bActs = Chapters.Num() > ChaptersPerAct;
	Words(Chapter, FVector2D(Wide * 0.5f, bActs ? 56.f : 80.f), FitHeight(Chapter, bActs ? 72.f : 88.f, Wide - 720.f) * UiBounce(Turned / 0.4f), FLinearColor::White, 0.5f, 5.f);
	DrawTotals(Mode);
	if (bActs)
	{
		DrawActTabs(Mode, Chapters);
	}

	TArray<int32> Shown;
	for (int32 i = 0; i < Levels.Num(); ++i)
	{
		if (Levels[i].Chapter == Chapter)
		{
			Shown.Add(i);
		}
	}
	// A long phone screen has room for wider cards, which makes their words bigger.
	const float Gap = FMath::Min(FlapTouch::IsOn() ? 430.f : 360.f, (Wide - 2.f * Edge - 50.f) / FMath::Max(1, Shown.Num()));
	const FVector2D Card(Gap - 20.f, 610.f);
	for (int32 n = 0; n < Shown.Num(); ++n)
	{
		const float Pop = UiBounce((Turned - 0.05f * n) / 0.4f);
		const FVector2D At(Wide * 0.5f + (n - (Shown.Num() - 1) * 0.5f) * Gap, 560.f + (1.f - Pop) * 700.f);
		DrawCard(Mode, Shown[n], At, Card, Pop);
	}
	DrawChapterTabs(Mode, Chapters);

	const float Middle = Wide * 0.5f, Y = 975.f;
	if (MapPage > 0)
	{
		Button(TEXT("PREV"), FVector2D(Middle - 345.f, Y), 82.f, [this]() { TurnPage(MapPage - 1); });
	}
	Button(TEXT("BACK"), FVector2D(Middle - 125.f, Y), 82.f, [&Mode]() { Mode.ShowTitle(); });
	Button(TEXT("LOCKER"), FVector2D(Middle + 115.f, Y), 82.f, [&Mode]() { Mode.ShowLocker(); });
	if (MapPage + 1 < Chapters.Num())
	{
		Button(TEXT("NEXT"), FVector2D(Middle + 345.f, Y), 82.f, [this]() { TurnPage(MapPage + 1); });
	}
}

void AFlapHUD::Tab(const FString& Text, const FVector2D& At, const FVector2D& Size, float WordHeight, bool bOn, float Pop, TFunction<void()> Action)
{
	const FBox2D Area(At - Size * 0.5f, At + Size * 0.5f);
	const float Grow = Pop * (bOn ? 1.06f : Hovered(Area) ? 1.04f : 0.96f);
	if (bOn)
	{
		Picture(TEXT("fx_glow"), At, FVector2D(Size.X * 1.5f, Size.Y * 2.5f), FLinearColor(UiGold.R, UiGold.G, UiGold.B, 0.7f));
	}
	Plate(At, Size * Grow, bOn ? FLinearColor(1.2f, 1.1f, 0.9f) : FLinearColor(0.45f, 0.4f, 0.55f));
	Words(Text, At, FitHeight(Text, WordHeight, Size.X - 36.f) * Grow, bOn ? FLinearColor::White : UiQuiet);
	Buttons.Add({ Area, MoveTemp(Action), Text });
}

void AFlapHUD::DrawChapterTabs(AFlapGameMode& Mode, const TArray<FString>& Chapters)
{
	const bool bTouch = FlapTouch::IsOn();
	const bool bActs = Chapters.Num() > ChaptersPerAct;
	const int32 First = MapPage / ChaptersPerAct * ChaptersPerAct;
	const int32 Count = FMath::Min(ChaptersPerAct, Chapters.Num() - First);
	const float Width = FMath::Min(bTouch ? 420.f : 350.f, (Wide - 2.f * Edge - 40.f) / Count);
	const FVector2D Size(Width - 10.f, bActs ? 66.f : bTouch ? 84.f : 68.f);
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Page = First + i;
		const FVector2D At(Wide * 0.5f + (i - (Count - 1) * 0.5f) * Width, bActs ? 211.f : 185.f);
		Tab(Chapters[Page], At, Size, bTouch ? 38.f : 30.f, Page == MapPage, UiBounce((Mode.StateClock - 0.05f * i) / 0.4f), [this, Page]() { TurnPage(Page); });
	}
}

void AFlapHUD::DrawActTabs(AFlapGameMode& Mode, const TArray<FString>& Chapters)
{
	const TArray<FLevelDef>& Levels = Mode.AllLevels();
	const int32 Acts = FMath::DivideAndRoundUp(Chapters.Num(), ChaptersPerAct);
	const float Width = FMath::Min(300.f, (Wide - 2.f * Edge - 40.f) / Acts);
	for (int32 Act = 0; Act < Acts; ++Act)
	{
		const int32 Page = Act * ChaptersPerAct;
		// Named by the levels in it, such as 26 TO 50.
		const auto InAct = [&](const FLevelDef& L) { return Chapters.Find(L.Chapter) / ChaptersPerAct == Act; };
		const FString Range = FString::Printf(TEXT("%d TO %d"), Levels.IndexOfByPredicate(InAct) + 1, Levels.FindLastByPredicate(InAct) + 1);
		const FVector2D At(Wide * 0.5f + (Act - (Acts - 1) * 0.5f) * Width, 137.f);
		Tab(Range, At, FVector2D(Width - 10.f, 62.f), 30.f, Act == MapPage / ChaptersPerAct, UiBounce((Mode.StateClock - 0.05f * Act) / 0.4f), [this, Page]() { TurnPage(Page); });
	}
}

void AFlapHUD::DrawTotals(AFlapGameMode& Mode)
{
	const int32 Count = Mode.AllLevels().Num();
	const float In = UiBounce(Mode.StateClock / 0.5f);
	Picture(TEXT("star"), FVector2D(Edge + 62.f, 72.f), FVector2D(70.f, 68.f) * In, FLinearColor::White, FMath::Sin(Clock * 2.f) * 8.f);
	Words(FString::Printf(TEXT("%d OF %d"), Mode.TotalStars(), Count * 3), FVector2D(Edge + 108.f, 74.f), 36.f * In, UiGold, 0.f);
	const FString Eggs = FString::Printf(TEXT("%d OF %d"), Mode.EggCount(), Count);
	Words(Eggs, FVector2D(Wide - Edge - 36.f, 74.f), 36.f * In, UiGold, 1.f);
	FitPicture(TEXT("egg"), FVector2D(Wide - Edge - 70.f - WordsWidth(Eggs, 36.f), 72.f), 68.f * In);
}

void AFlapHUD::DrawCardView(const FLevelDef& L, const FVector2D& At, const FVector2D& Card, int32 Index, bool bOpen)
{
	// A window into the world, cropped from its painting and drifting slowly.
	const FVector2D View(Card.X - 62.f, 270.f); // Starts below the frame's notched corners.
	const UTexture2D* Texture = UArt::Get(this).Texture(TEXT("bg_") + L.World);
	if (!Texture || !Texture->GetResource())
	{
		return;
	}
	const float Span = 0.36f * FMath::Min(1.f, View.X / 290.f);
	const float Shift = FMath::Abs(L.Look.SkyShift) > 2.f ? L.Look.SkyShift / PaintedSkyWidth : L.Look.SkyShift;
	const float Slide = FMath::Clamp(0.30f + Shift + 0.06f * FMath::Sin(Clock * 0.4f + Index), 0.f, 1.f - Span);
	const float Left = L.Look.bFlip ? Slide + Span : Slide;
	const float Right = L.Look.bFlip ? Slide : Slide + Span;
	FLinearColor Tint = L.Look.SkyTint.IsEmpty() ? FLinearColor::White : FLinearColor(FColor::FromHex(L.Look.SkyTint));
	if (!bOpen)
	{
		Tint *= 0.18f;
	}
	Tint.A = 1.f;
	FCanvasTileItem Tile((At + FVector2D(-View.X * 0.5f, -Card.Y * 0.5f + 74.f)) * Scale, Texture->GetResource(), View * Scale,
		FVector2D(Left, 0.05f), FVector2D(Right, 0.95f), Tint);
	Canvas->DrawItem(Tile);
}

void AFlapHUD::DrawCard(AFlapGameMode& Mode, int32 Index, const FVector2D& Home, const FVector2D& Card, float Pop)
{
	const FLevelDef& L = Mode.AllLevels()[Index];
	const bool bOpen = Mode.IsOpen(Index);
	const FBox2D Area(Home - Card * 0.5f, Home + Card * 0.5f);
	const bool bHover = bOpen && Hovered(Area);
	const FVector2D At = Home - FVector2D(0.f, bHover ? 14.f : 0.f);
	const float Room = Card.X - 72.f; // Inside the gold frame.
	Panel(At, Card * (bHover ? 1.03f : 1.f), bOpen ? 1.f : 0.75f);
	DrawCardView(L, At, Card, Index, bOpen);

	const FString Villain = L.KingSpots.IsEmpty() ? TEXT("grumblin") : TEXT("king");
	const float Bob = bOpen ? FMath::Abs(FMath::Sin(Clock * 2.4f + Index)) * 10.f : 0.f;
	const float Face = FMath::Min(180.f, Card.X - 70.f);
	FitPicture(Villain, At + FVector2D(0.f, -62.f - Bob), Face * 1.25f, bOpen ? FLinearColor::White : FLinearColor(0.32f, 0.27f, 0.38f, 0.85f));
	const float Top = -Card.Y * 0.5f;
	Words(FString::FromInt(Index + 1), At + FVector2D(-Card.X * 0.5f + 40.f, Top + 108.f), 58.f, bOpen ? UiGold : UiQuiet, 0.f); // From the frame inwards, so 100 fits too.
	FitPicture(TEXT("egg"), At + FVector2D(Card.X * 0.5f - 58.f, Top + 108.f), 50.f, Mode.HasEgg(L) ? FLinearColor::White : FLinearColor(0.06f, 0.04f, 0.08f, 0.85f));
	Words(L.Name, At + FVector2D(0.f, 76.f), FitHeight(L.Name, 40.f, Room), bOpen ? FLinearColor::White : UiQuiet);

	if (!bOpen)
	{
		Words(TEXT("LOCKED"), At + FVector2D(0.f, 160.f), FitHeight(TEXT("LOCKED"), 52.f, Room), UiCoral);
		Buttons.Add({ Area, []() {}, L.Name, true });
		return;
	}
	Stars(At + FVector2D(0.f, 142.f), FMath::Min(70.f, Card.X * 0.24f), Mode.BestStars(L), 10.f);
	if (const FRewardDef* Reward = Mode.Data().FindReward(L.RewardId))
	{
		const bool bOwned = Mode.Owns(Reward->Id);
		FitPicture(Reward->Icon, At + FVector2D(-Card.X * 0.5f + 66.f, 222.f), 52.f, IconTint(*Reward));
		Words(Reward->Name, At + FVector2D(-Card.X * 0.5f + 100.f, 224.f), FitHeight(Reward->Name, 28.f, Card.X - 140.f), bOwned ? FLinearColor::White : UiQuiet, 0.f);
	}
	if (Pop > 0.5f)
	{
		Buttons.Add({ Area, [&Mode, Index]() { Mode.OpenLevel(Index); }, L.Name });
	}
}

// ---------------------------------------------------------------- locker

void AFlapHUD::DrawLocker(AFlapGameMode& Mode)
{
	Shade(0.8f * UiEase(Mode.StateClock * 2.f));
	const float Total = FMath::Min(Wide - 40.f, 1640.f);
	const float Left = (Wide - Total) * 0.5f;
	const float Side = 380.f, Names = 230.f;
	const float Grid = Total - Side - Names;
	Words(TEXT("LOCKER"), FVector2D(Wide * 0.5f, 78.f), 90.f * UiBounce(Mode.StateClock / 0.45f), UiGold, 0.5f, 5.f);

	int32 Pages = 1;
	for (const TCHAR* Kind : LockerKinds)
	{
		const int32 Count = Mode.Data().Rewards.FilterByPredicate([Kind](const FRewardDef& R) { return R.Kind == Kind; }).Num();
		Pages = FMath::Max(Pages, FMath::DivideAndRoundUp(Count, LockerRow));
	}
	if (WantedPage >= 0)
	{
		LockerPage = WantedPage;
		WantedPage = -1;
	}
	LockerPage = FMath::Clamp(LockerPage, 0, Pages - 1);
	FString Hover;
	for (int32 Row = 0; Row < UE_ARRAY_COUNT(LockerKinds); ++Row)
	{
		TArray<const FRewardDef*> Items;
		for (const FRewardDef& Reward : Mode.Data().Rewards)
		{
			if (Reward.Kind == LockerKinds[Row])
			{
				Items.Add(&Reward);
			}
		}
		// A kind that fits in one row stays on every page. The others turn with the page.
		if (Items.Num() > LockerRow)
		{
			const int32 From = FMath::Min(LockerPage * LockerRow, Items.Num());
			Items = TArray<const FRewardDef*>(Items.GetData() + From, FMath::Min(LockerRow, Items.Num() - From));
		}
		const float Y = 196.f + Row * 114.f;
		Words(LockerTitles[Row], FVector2D(Left, Y), FitHeight(LockerTitles[Row], 34.f, Names - 16.f), UiQuiet, 0.f);
		const float Step = FMath::Min(130.f, Grid / LockerRow);
		const float Size = FMath::Min(110.f, Step - 8.f);
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			const float Pop = UiBounce((Mode.StateClock - 0.05f * Row - 0.025f * i) / 0.4f);
			DrawLockerCell(Mode, *Items[i], FVector2D(Left + Names + Step * (i + 0.5f), Y), Size * Pop, Hover);
		}
	}
	DrawPreview(Mode, FVector2D(Left + Total - Side * 0.5f, 494.f), Side - 30.f);
	DrawLockerInfo(Mode, Hover.IsEmpty() ? Picked : Hover, FVector2D(Wide * 0.5f, 900.f), FMath::Min(Total, 1200.f));
	Button(TEXT("BACK"), FVector2D(Wide * 0.5f, 1022.f), 80.f, [&Mode]() { Mode.ShowMap(); });
	if (LockerPage > 0)
	{
		Button(TEXT("PREV"), FVector2D(Wide * 0.5f - 260.f, 1022.f), 80.f, [this]() { --LockerPage; });
	}
	if (LockerPage + 1 < Pages)
	{
		Button(TEXT("NEXT"), FVector2D(Wide * 0.5f + 260.f, 1022.f), 80.f, [this]() { ++LockerPage; });
	}
}

void AFlapHUD::DrawLockerCell(AFlapGameMode& Mode, const FRewardDef& Reward, const FVector2D& At, float Size, FString& Hover)
{
	const bool bOwned = Mode.Owns(Reward.Id);
	const FVector2D Half = FVector2D(Size, Size) * 0.5f;
	const FBox2D Area(At - Half, At + Half);
	const bool bHover = Hovered(Area);
	if (bHover)
	{
		Hover = Reward.Id;
	}
	const float Grow = bHover ? 1.09f : 1.f;
	if (IsWorn(Mode, Reward))
	{
		const float Beat = 1.f + 0.06f * FMath::Sin(Clock * 4.f);
		Picture(TEXT("fx_glow"), At, FVector2D(Size, Size) * 1.9f * Beat, UiGold);
	}
	Panel(At, FVector2D(Size, Size) * Grow, bOwned ? 1.f : 0.7f);
	FitPicture(Reward.Icon, At, Size * 0.72f * Grow, bOwned ? IconTint(Reward) : FLinearColor(0.32f, 0.27f, 0.38f, 0.85f));

	const FString Id = Reward.Id;
	const bool bWearable = bOwned && Reward.Kind != TEXT("perk");
	Buttons.Add({ Area, [this, &Mode, Id, bWearable]()
		{
			Picked = Id;
			if (bWearable)
			{
				Mode.Equip(Id);
			}
		}, Id, !bOwned });
}

void AFlapHUD::DrawLockerInfo(AFlapGameMode& Mode, const FString& Id, const FVector2D& Centre, float Width)
{
	Panel(Centre, FVector2D(Width, 138.f));
	const FRewardDef* Reward = Mode.Data().FindReward(Id);
	if (!Reward)
	{
		Words(TEXT("PICK SOMETHING TO WEAR"), Centre, FitHeight(TEXT("PICK SOMETHING TO WEAR"), 38.f, Width - 80.f), UiQuiet);
		return;
	}
	FString Line = FlapTouch::Wording(Reward->Description);
	if (!Mode.Owns(Reward->Id))
	{
		const int32 Found = Mode.AllLevels().IndexOfByPredicate([Reward](const FLevelDef& L) { return L.RewardId == Reward->Id; });
		Line = Found == INDEX_NONE ? FString(TEXT("KEEP PLAYING")) : FString::Printf(TEXT("WIN LEVEL %d"), Found + 1);
	}
	Words(Reward->Name, Centre - FVector2D(0.f, 24.f), FitHeight(Reward->Name, 52.f, Width - 80.f), UiGold);
	Words(Line, Centre + FVector2D(0.f, 32.f), FitHeight(Line, 32.f, Width - 80.f), Mode.Owns(Reward->Id) ? FLinearColor::White : UiCoral);
}

void AFlapHUD::DrawPreview(AFlapGameMode& Mode, const FVector2D& Centre, float Size)
{
	const float In = UiBounce((Mode.StateClock - 0.15f) / 0.5f);
	Panel(Centre, FVector2D(Size + 20.f, 660.f));
	Picture(TEXT("fx_glow"), Centre, FVector2D(Size, Size) * 1.6f, FLinearColor(1.f, 0.95f, 0.8f, 0.55f));
	const float Body = Size * 0.72f * In;
	const FVector2D At = Centre + FVector2D(0.f, 40.f + FMath::Sin(Clock * 2.4f) * 14.f);
	const FRewardDef* Skin = Mode.Worn(TEXT("skin"));
	FitPicture(Skin ? Skin->Icon : FString(TEXT("bird_body")), At, Body);
	if (const FRewardDef* Hat = Mode.Worn(TEXT("hat")))
	{
		FitPicture(Hat->Icon, At + FVector2D(0.02f, -0.43f) * Body, Body * 0.62f);
	}
}

// ---------------------------------------------------------------- pause

void AFlapHUD::DrawPause(AFlapGameMode& Mode)
{
	const float In = float(FPlatformTime::Seconds() - PausedAt);
	Clock = float(FMath::Fmod(FPlatformTime::Seconds(), 3600.0)); // The game clock may stand still.
	Buttons.Reset(); // Only the menu reacts.
	Shade(0.62f * UiEase(In * 4.f));
	const float X = Wide * 0.5f;
	const float Tall = FlapTouch::IsOn() ? 720.f : 900.f; // Without the FULLSCREEN button.
	const float Drop = (1.f - UiBounce(In / 0.4f)) * -900.f + (900.f - Tall) * 0.5f;
	Panel(FVector2D(X, 90.f + Tall * 0.5f + Drop), FVector2D(860.f, Tall));
	Words(TEXT("PAUSED"), FVector2D(X, 185.f + Drop), 96.f, UiGold, 0.5f, 6.f);
	// Buttons only take clicks once the panel has nearly landed.
	const float Pop = UiBounce((In - 0.05f) / 0.3f);
	Button(TEXT("RESUME"), FVector2D(X, 315.f + Drop), 116.f, [&Mode]() { Mode.SetPaused(false); }, Pop);
	if (Mode.Run.bOn)
	{
		Button(TEXT("QUIT RUN"), FVector2D(X, 455.f + Drop), 92.f, [&Mode]() { Mode.SetPaused(false); Mode.ShowTitle(); }, Pop);
	}
	else
	{
		const bool bStory = Mode.HasStory();
		const float Apart = bStory ? 265.f : 165.f;
		Button(TEXT("RETRY"), FVector2D(X - Apart, 455.f + Drop), 92.f, [&Mode]() { Mode.SetPaused(false); Mode.Retry(); }, Pop);
		if (bStory)
		{
			Button(TEXT("STORY"), FVector2D(X, 455.f + Drop), 92.f, [&Mode]() { Mode.SetPaused(false); Mode.ReplayStory(); }, Pop);
		}
		Button(TEXT("MAP"), FVector2D(X + Apart, 455.f + Drop), 92.f, [&Mode]() { Mode.SetPaused(false); Mode.ShowMap(); }, Pop);
	}
	DrawVolume(Mode, true, 590.f + Drop);
	DrawVolume(Mode, false, 700.f + Drop);
	if (FlapTouch::IsOn())
	{
		return; // A phone game always fills the screen.
	}
	Button(TEXT("FULLSCREEN"), FVector2D(X, 840.f + Drop), 92.f, []()
		{
			UGameUserSettings* Settings = GEngine->GetGameUserSettings();
			if (!Settings)
			{
				return;
			}
			const bool bToWindow = Settings->GetFullscreenMode() != EWindowMode::Windowed;
			Settings->SetFullscreenMode(bToWindow ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
			Settings->SetScreenResolution(bToWindow ? FIntPoint(1600, 900) : Settings->GetDesktopResolution());
			Settings->ApplySettings(false);
		}, Pop);
}

void AFlapHUD::DrawVolume(AFlapGameMode& Mode, bool bMusic, float Y)
{
	const float X = Wide * 0.5f;
	const FString Name = bMusic ? TEXT("MUSIC") : TEXT("SOUND");
	const int32 Level = FMath::RoundToInt((bMusic ? Mode.MusicVolume() : Mode.SoundVolume()) * VolumeSteps);
	Words(Name, FVector2D(X - 362.f, Y), 40.f, FLinearColor::White, 0.f);
	for (int32 i = 0; i < VolumeSteps; ++i)
	{
		const FVector2D At(X - 20.f + i * 60.f, Y);
		const float Tall = 34.f + i * 8.f;
		Fill(At, FVector2D(42.f, Tall + 8.f), FLinearColor(0.02f, 0.005f, 0.03f));
		Fill(At, FVector2D(34.f, Tall), i < Level ? UiGold : FLinearColor(0.12f, 0.08f, 0.16f));
	}
	for (const int32 Way : { -1, 1 })
	{
		const float Next = float(FMath::Clamp(Level + Way, 0, VolumeSteps)) / VolumeSteps;
		StepButton(Name + (Way > 0 ? TEXT(" UP") : TEXT(" DOWN")), FVector2D(Way > 0 ? X + 320.f : X - 100.f, Y), Way > 0, [&Mode, bMusic, Next]()
			{
				Mode.SetVolumes(bMusic ? Next : Mode.MusicVolume(), bMusic ? Mode.SoundVolume() : Next);
			});
	}
}

void AFlapHUD::StepButton(const FString& Label, const FVector2D& Centre, bool bPlus, TFunction<void()> Action)
{
	const FVector2D Size(84.f, 76.f);
	const FBox2D Area(Centre - Size * 0.5f, Centre + Size * 0.5f);
	const float Grow = Hovered(Area) ? 1.1f : 1.f;
	Plate(Centre, Size * Grow, Hovered(Area) ? FLinearColor(1.15f, 1.12f, 1.05f) : FLinearColor::White);
	// The font has no minus, so both signs are drawn as bars.
	Fill(Centre, FVector2D(32.f, 9.f) * Grow, FLinearColor::White);
	if (bPlus)
	{
		Fill(Centre, FVector2D(9.f, 32.f) * Grow, FLinearColor::White);
	}
	Buttons.Add({ Area, MoveTemp(Action), Label });
}
