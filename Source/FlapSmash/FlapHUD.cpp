#include "FlapHUD.h"

#include "Art.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "FlapGameMode.h"
#include "FlapPlayerController.h"
#include "FlapRules.h"
#include "FlapTouch.h"
#include "GameFramework/PlayerController.h"
#include "Pieces.h"
#include "Stage.h"

namespace
{
	constexpr float ResultDelay = 1.2f;
	constexpr float StarEvery = 0.38f;
	constexpr float RewardDelay = ResultDelay + 1.9f;
	constexpr float SpaceWidth = 0.34f;
	constexpr float LetterOverlap = 0.045f;

	const TCHAR* HeadlineFor(const FString& Kind)
	{
		if (Kind == TEXT("hat")) { return TEXT("NEW HAT!"); }
		if (Kind == TEXT("trail")) { return TEXT("NEW TRAIL!"); }
		if (Kind == TEXT("smash")) { return TEXT("NEW SMASH!"); }
		if (Kind == TEXT("skin")) { return TEXT("NEW LOOK!"); }
		if (Kind == TEXT("perk")) { return TEXT("NEW PERK!"); }
		return TEXT("NEW POWER!");
	}
}

void AFlapHUD::DrawHUD()
{
	Super::DrawHUD();
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (!Mode || !Canvas)
	{
		return;
	}
	Scale = Canvas->SizeY / 1080.f;
	Wide = Canvas->SizeX / Scale;
	Clock = Mode->RealClock;
	Buttons.Reset();
	Covering.Reset();
	float MouseX = -1.f, MouseY = -1.f;
	if (FlapTouch::IsOn())
	{
		ReadSafeArea();
	}
	else if (PlayerOwner && PlayerOwner->GetMousePosition(MouseX, MouseY))
	{
		Mouse = FVector2D(MouseX, MouseY) / Scale;
	}
	if (!Mode->LoadError.IsEmpty())
	{
		DrawText(TEXT("The game data could not be loaded: ") + Mode->LoadError, FLinearColor::White, 60.f, 60.f, GEngine->GetLargeFont());
		return;
	}
	if (!Mode->Stage)
	{
		return;
	}
	const bool bMap = Mode->State == EFlapState::Map;
	if (bMap && !bWasMap)
	{
		// Open on the chapter of the furthest level the player can reach.
		const TArray<FLevelDef>& Levels = Mode->AllLevels();
		TArray<FString> Chapters;
		int32 Furthest = 0;
		for (int32 i = 0; i < Levels.Num(); ++i)
		{
			Chapters.AddUnique(Levels[i].Chapter);
			if (Mode->IsOpen(i))
			{
				Furthest = i;
			}
		}
		MapPage = Levels.IsValidIndex(Furthest) ? Chapters.Find(Levels[Furthest].Chapter) : 0;
		PageTurnedAt = Clock;
	}
	bWasMap = bMap;
	if (bMap && WantedPage >= 0)
	{
		TurnPage(WantedPage);
		WantedPage = -1;
	}
	const bool bOver = Mode->State == EFlapState::Won || Mode->State == EFlapState::Lost;
	if (bOver && !bWasOver)
	{
		StarsHeard = 0;
		bRewardHeard = false;
	}
	bWasOver = bOver;
	DrawPopups(*Mode);
	switch (Mode->State)
	{
	case EFlapState::Title: DrawTitle(*Mode); break;
	case EFlapState::Map: DrawMap(*Mode); break;
	case EFlapState::Locker: DrawLocker(*Mode); break;
	case EFlapState::Draft: DrawDraft(*Mode); break;
	case EFlapState::Story: DrawStory(*Mode); break;
	case EFlapState::Won: DrawWon(*Mode); break;
	case EFlapState::Lost: DrawStatus(*Mode); DrawLost(*Mode); break;
	default: DrawStatus(*Mode); break;
	}
	if (Mode->WhiteFlash > 0.f)
	{
		DrawRect(FLinearColor(1.f, 0.97f, 0.9f, Mode->WhiteFlash * 0.8f), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
	}
	const bool bPaused = Mode->IsPaused() && Mode->IsPlaying();
	if (bPaused && !bWasPaused)
	{
		PausedAt = FPlatformTime::Seconds();
	}
	bWasPaused = bPaused;
	if (bPaused)
	{
		DrawPause(*Mode);
	}
}

FVector2D AFlapHUD::ButtonSpot(const FString& Label) const
{
	const FButton* Found = Buttons.FindByPredicate([&Label](const FButton& B) { return B.Label == Label; });
	return Found ? Found->Area.GetCenter() : FVector2D(-1.f, -1.f);
}

bool AFlapHUD::ClickAt(const FVector2D& Spot)
{
	// Later buttons are drawn on top, so they get the click first.
	for (int32 i = Buttons.Num() - 1; i >= 0; --i)
	{
		if (Buttons[i].Area.IsInside(Spot))
		{
			UArt::Get(this).Play(TEXT("click"), Buttons[i].bDull ? 0.45f : 0.8f, Buttons[i].bDull ? 0.55f : 1.f);
			const TFunction<void()> Action = Buttons[i].Action;
			Action();
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- building blocks

void AFlapHUD::Note(const FString& Name, const FVector2D& Centre, const FVector2D& Size)
{
	if (bNoteParts && !Name.StartsWith(TEXT("fx_"))) // Glows are see-through.
	{
		Covering.Add({ FBox2D(Centre - Size * 0.5, Centre + Size * 0.5), Name });
	}
}

int32 AFlapHUD::LayOut(AFlapGameMode& Mode, float Shape, bool bTouch)
{
	constexpr float NotchRoom = 90.f;
	const TGuardValue<bool> Only(bOnlyNote, true), Pretend(FlapTouch::bPretend, bTouch);
	const TGuardValue<float> KeepScale(Scale, 1.f), KeepWide(Wide, 1080.f / Shape), KeepEdge(Edge, bTouch ? NotchRoom : 0.f);
	Covering.Reset();
	LaidOutWide = Wide;
	DrawStatus(Mode);
	return Covering.Num();
}

bool AFlapHUD::Covers(const FBox2D& OnScreen, FString& By) const
{
	constexpr double Sliver = 0.1;
	const FBox2D Box(OnScreen.Min * FVector2D(LaidOutWide, 1080.0), OnScreen.Max * FVector2D(LaidOutWide, 1080.0));
	const FPart* Found = Covering.FindByPredicate([&Box](const FPart& P) { return P.Area.Intersect(Box) && P.Area.Overlap(Box).GetArea() > Box.GetArea() * Sliver; });
	By = Found ? Found->Name : FString();
	return Found != nullptr;
}

void AFlapHUD::Picture(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color, float Degrees)
{
	Note(Name, Centre, Size);
	if (bOnlyNote)
	{
		return;
	}
	const UTexture2D* Texture = UArt::Get(this).Texture(Name);
	if (!Texture || !Texture->GetResource())
	{
		return;
	}
	FCanvasTileItem Tile((Centre - Size * 0.5f) * Scale, Texture->GetResource(), Size * Scale, Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Tile.Rotation = FRotator(0.f, Degrees, 0.f);
	Tile.PivotPoint = FVector2D(0.5f, 0.5f);
	Canvas->DrawItem(Tile);
}

float AFlapHUD::WordsWidth(const FString& Text, float Height) const
{
	float Width = 0.f;
	for (const TCHAR Letter : Text)
	{
		const FGlyph* Glyph = UArt::Get(this).Glyph(Letter);
		Width += (Glyph ? Glyph->Aspect - LetterOverlap : SpaceWidth) * Height;
	}
	return Width;
}

void AFlapHUD::Hint(AFlapGameMode& Mode, const FString& Text, float Height, const FLinearColor& Color, float Wave)
{
	const FVector2D At(Wide * 0.5f, HintLine), Half(WordsWidth(Text.ToUpper(), Height) * 0.5f, Height * 0.5f), Screen(Wide, 1080.0);
	if (!Mode.IsEnemyIn(FBox2D((At - Half) / Screen, (At + Half) / Screen), 1080.f / Wide))
	{
		Words(Text, At, Height, Color, 0.5f, Wave);
	}
}

void AFlapHUD::Words(const FString& Text, const FVector2D& At, float Height, const FLinearColor& Color, float Align, float Wave)
{
	const FString Upper = Text.ToUpper();
	const float Long = WordsWidth(Upper, Height);
	Note(Upper, At + FVector2D(Long * (0.5f - Align), 0.f), FVector2D(Long, Height));
	if (bOnlyNote)
	{
		return;
	}
	const UTexture2D* Font = UArt::Get(this).Texture(TEXT("font"));
	if (!Font || !Font->GetResource() || Height < 1.f)
	{
		return;
	}
	float X = At.X - Long * Align;
	int32 Index = 0;
	for (const TCHAR Letter : Upper)
	{
		const FGlyph* Glyph = UArt::Get(this).Glyph(Letter);
		if (!Glyph)
		{
			X += SpaceWidth * Height;
			continue;
		}
		const float Lift = Wave * FMath::Sin(Clock * 5.f - Index * 0.5f);
		const FVector2D Size(Glyph->Aspect * Height, Height);
		FCanvasTileItem Tile(FVector2D(X, At.Y - Height * 0.5f + Lift) * Scale, Font->GetResource(), Size * Scale, FVector2D(Glyph->Uv.Min), FVector2D(Glyph->Uv.Max), Color);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
		X += Size.X - LetterOverlap * Height;
		++Index;
	}
}

void AFlapHUD::Shade(float Alpha)
{
	DrawRect(FLinearColor(UiPlum.R, UiPlum.G, UiPlum.B, Alpha), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
}

void AFlapHUD::Framed(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FVector2D& Cut, const FVector2D& Corner, const FLinearColor& Tint)
{
	Note(Name, Centre, Size);
	if (bOnlyNote)
	{
		return;
	}
	// Nine slices keep the gold corners crisp at any size.
	const UTexture2D* Texture = UArt::Get(this).Texture(Name);
	if (!Texture || !Texture->GetResource())
	{
		return;
	}
	const double Xs[] = { 0.f, Corner.X, Size.X - Corner.X, Size.X }, Ys[] = { 0.f, Corner.Y, Size.Y - Corner.Y, Size.Y };
	const double Us[] = { 0.f, Cut.X, 1.f - Cut.X, 1.f }, Vs[] = { 0.f, Cut.Y, 1.f - Cut.Y, 1.f };
	const FVector2D Origin = Centre - Size * 0.5f;
	for (int32 Y = 0; Y < 3; ++Y)
	{
		for (int32 X = 0; X < 3; ++X)
		{
			const FVector2D Part(Xs[X + 1] - Xs[X], Ys[Y + 1] - Ys[Y]);
			if (Part.GetMin() <= 0.f)
			{
				continue;
			}
			FCanvasTileItem Tile((Origin + FVector2D(Xs[X], Ys[Y])) * Scale, Texture->GetResource(), Part * Scale, FVector2D(Us[X], Vs[Y]), FVector2D(Us[X + 1], Vs[Y + 1]), Tint);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}
}

void AFlapHUD::Panel(const FVector2D& Centre, const FVector2D& Size, float Alpha)
{
	const float Corner = FMath::Min(76.f, float(Size.GetMin()) * 0.4f);
	Framed(TEXT("panel"), Centre, Size, FVector2D(0.22f, 0.22f), FVector2D(Corner, Corner), FLinearColor(1.f, 1.f, 1.f, Alpha));
}

void AFlapHUD::Plate(const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Tint)
{
	constexpr float Cut = 0.22f, Middle = 0.3f; // The round gold ends keep their shape, only the enamel between them stretches.
	const float End = FMath::Min(float(Size.Y) * Cut * UArt::Get(this).Info(TEXT("button")).Aspect, float(Size.X) * 0.5f);
	Framed(TEXT("button"), Centre, Size, FVector2D(Cut, Middle), FVector2D(End, Size.Y * Middle), Tint);
}

void AFlapHUD::Button(const FString& Text, const FVector2D& Centre, float Height, TFunction<void()> Action, float Pop)
{
	const float Width = FMath::Max(WordsWidth(Text.ToUpper(), Height * 0.42f) + Height * 0.95f, Height * 2.f);
	const FVector2D Half = FVector2D(Width, Height) * 0.5f;
	const FBox2D Area(Centre - Half, Centre + Half);
	const float Grow = Pop * (Hovered(Area) ? 1.07f : 1.f);
	Plate(Centre + FVector2D(0.f, 7.f), Half * 2.f * Grow, FLinearColor(0.f, 0.f, 0.f, 0.35f * FMath::Clamp(Pop, 0.f, 1.f)));
	Plate(Centre, Half * 2.f * Grow, Hovered(Area) ? FLinearColor(1.15f, 1.12f, 1.05f) : FLinearColor::White);
	Words(Text, Centre - FVector2D(0.f, Height * 0.02f), Height * 0.42f * Grow);
	if (Pop > 0.8f && !bOnlyNote)
	{
		Buttons.Add({ Area, MoveTemp(Action), Text });
	}
}

void AFlapHUD::Stars(const FVector2D& Centre, float Size, int32 Count, float Time)
{
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2D At = Centre + FVector2D((i - 1) * Size * 1.08f, i == 1 ? -Size * 0.16f : 0.f);
		const float Tilt = (i - 1) * 9.f;
		Picture(TEXT("star_empty"), At, FVector2D(Size, Size * 0.96f), FLinearColor::White, Tilt);
		const float T = (Time - i * StarEvery) / 0.32f;
		if (i < Count && T > 0.f)
		{
			// Falls in huge and slams down.
			const float Slam = FMath::Lerp(3.2f, 1.f, FMath::Min(1.f, FMath::Square(FMath::Clamp(T, 0.f, 1.f))));
			const float Settle = T > 1.f ? 1.f + 0.16f * FMath::Exp(-(T - 1.f) * 3.f) * FMath::Cos((T - 1.f) * 9.f) : 1.f;
			Picture(TEXT("star"), At, FVector2D(Size, Size * 0.96f) * Slam * Settle, FLinearColor(1.f, 1.f, 1.f, FMath::Min(T * 2.f, 1.f)), Tilt + (1.f - FMath::Min(T, 1.f)) * 50.f);
			const float Burst = (T - 1.f) / 1.4f;
			if (Burst > 0.f && Burst < 1.f)
			{
				Picture(TEXT("fx_ring"), At, FVector2D(Size, Size) * (1.f + Burst * 2.f), FLinearColor(1.f, 0.85f, 0.4f, 1.f - Burst));
				Picture(TEXT("fx_star"), At, FVector2D(Size, Size) * (3.f - Burst * 2.f), FLinearColor(1.f, 0.95f, 0.8f, 1.f - Burst), Burst * 60.f);
			}
		}
	}
}

// ---------------------------------------------------------------- screens

void AFlapHUD::DrawTitle(AFlapGameMode& Mode)
{
	const float In = Mode.StateClock;
	const FVector2D Middle(Wide * 0.5f, 330.f);
	const float Pop = UiBounce(In / 0.7f);
	const float Breath = 1.f + 0.012f * FMath::Sin(Clock * 2.1f);
	const float Logo = 1010.f * Pop * Breath;
	Picture(TEXT("fx_glow"), Middle, FVector2D(1900.f, 1200.f), FLinearColor(1.f, 0.95f, 0.75f, 0.55f * UiEase(In)));
	Picture(TEXT("logo"), Middle, FVector2D(Logo, Logo / UArt::Get(this).Info(TEXT("logo")).Aspect), FLinearColor::White, FMath::Sin(Clock * 1.3f) * 1.2f);
	// One click goes straight to the next level to beat.
	const int32 Next = Mode.NextUnbeaten();
	Button(Mode.TotalStars() > 0 ? TEXT("CONTINUE") : TEXT("PLAY"), FVector2D(Wide * 0.5f - 340.f, 850.f), 138.f, [&Mode, Next]() { if (Next < 0) { Mode.ShowMap(); } else { Mode.OpenLevel(Next); } }, UiBounce((In - 0.3f) / 0.5f) * (1.f + 0.02f * FMath::Sin(Clock * 4.f)));
	Button(TEXT("MAP"), FVector2D(Wide * 0.5f + 480.f, 850.f), 100.f, [&Mode]() { Mode.ShowMap(); }, UiBounce((In - 0.5f) / 0.5f));
	const float RunPop = UiBounce((In - 0.4f) / 0.5f);
	Button(TEXT("WILD RUN"), FVector2D(Wide * 0.5f + 130.f, 850.f), 118.f, [&Mode]() { Mode.StartRun(); }, RunPop * (1.f + 0.02f * FMath::Sin(Clock * 4.f + 1.5f)));
	if (Mode.BestRun() > 0)
	{
		Words(FString::Printf(TEXT("BEST RUN %d"), Mode.BestRun()), FVector2D(Wide * 0.5f + 130.f, 940.f), 32.f, FLinearColor(1.f, 0.72f, 0.16f, UiEase(In - 0.8f)));
	}
	Words(TEXT("PULL   LAUNCH   FLAP   SMASH"), FVector2D(Wide * 0.5f, 1015.f), 38.f, FLinearColor(1.f, 1.f, 1.f, UiEase(In - 0.8f)));
}

void AFlapHUD::DrawStatus(AFlapGameMode& Mode)
{
	const FLevelDef& L = Mode.Level();
	const float In = Mode.State == EFlapState::Intro ? Mode.StateClock : 10.f;
	if (In < 2.1f)
	{
		const float Pop = UiBounce(In / 0.4f) * (In > 1.7f ? 1.f - UiEase((In - 1.7f) / 0.4f) : 1.f);
		Words(L.Name, FVector2D(Wide * 0.5f, 235.f), FitHeight(L.Name, 112.f, Wide - 120.f) * Pop, FLinearColor::White, 0.5f, 6.f);
		Words(L.Hint, FVector2D(Wide * 0.5f, 340.f), FitHeight(L.Hint, 44.f, Wide - 120.f) * Pop, UiGold);
		return;
	}
	const TGuardValue<bool> Noting(bNoteParts, true);
	if (Mode.Bird)
	{
		for (int32 i = 0; i < Mode.Bird->FlapsLeft; ++i)
		{
			Picture(TEXT("feather"), FVector2D(Edge + 66.f + i * 48.f, 158.f + FMath::Sin(Clock * 3.f + i) * 3.f), FVector2D(52.f, 62.f));
		}
	}
	// Everything on the right shares one line at the very top. The camera always leaves that much room above the enemies.
	const FString Points = FString::FromInt(Mode.Score);
	Words(Points, FVector2D(Wide - Edge - 48.f, StatusLine), 60.f, FLinearColor::White, 1.f);
	const bool bRun = Mode.Run.bOn, bTouch = FlapTouch::IsOn();
	const float Key = bTouch ? 92.f : 62.f, Step = Key * 2.9f;
	float X = Wide - Edge - 48.f - FMath::Max(200.f, WordsWidth(Points, 60.f)) - Step * 0.5f;
	if (!bRun && !bTouch) // A phone keeps it in the pause menu, away from quick thumbs.
	{
		Button(TEXT("RETRY"), FVector2D(X, StatusLine), Key, [&Mode]() { Mode.Retry(); });
		X -= Step;
	}
	Button(TEXT("PAUSE"), FVector2D(X, StatusLine), Key, [&Mode]() { Mode.SetPaused(true); });
	const float Free = bRun ? DrawRunStatus(Mode, X - Step * 0.5f) : X - Step * 0.5f;
	const float Apart = FMath::Min(74.f, (Free - Edge - 140.f) / FMath::Max(1, Mode.BirdsLeft - 1)); // A big flock huddles on a narrow screen.
	for (int32 i = 0; i < Mode.BirdsLeft; ++i)
	{
		Picture(TEXT("bird_body"), FVector2D(Edge + 78.f + i * Apart, 72.f), FVector2D(94.f, 94.f));
	}

	const float King = Mode.KingHealth();
	if (const ABlock* Boss = Mode.King())
	{
		// Rides above his head, so it never covers the level and always shows where he is.
		const auto Place = [&](double Up) { const FVector2D P = Boss->Spot() + FVector2D(0.0, Up);
			return bOnlyNote ? Mode.Stage->OnScreen(P, 1080.f / Wide) * FVector2D(Wide, 1080.0) : FVector2D(Project(FVector(P.X, 0.0, P.Y))) / Scale; };
		const FVector2D Bar(200.f, 18.f);
		constexpr double Highest = 122.0; // Clear of the line of buttons. When he flies up there, the bar hangs under his feet.
		const FVector2D Head = Place(Boss->Size.Y * 0.5 + 60.0);
		const double Height = Head.Y - 20.0 >= Highest ? Head.Y - 20.0 : FMath::Max(Highest, Place(Boss->Size.Y * -0.5).Y + 40.0);
		const FVector2D At(FMath::Clamp(Head.X, 170.0 + Edge, Wide - Edge - 170.0), FMath::Min(Height, 1000.0));
		Panel(At, Bar + FVector2D(44.f, 40.f));
		if (!bOnlyNote)
		{
			DrawRect(FLinearColor(0.02f, 0.005f, 0.03f), (At.X - Bar.X * 0.5f) * Scale, (At.Y - Bar.Y * 0.5f) * Scale, Bar.X * Scale, Bar.Y * Scale);
			DrawRect(FLinearColor(0.80f, 0.045f, 0.08f), (At.X - Bar.X * 0.5f) * Scale, (At.Y - Bar.Y * 0.5f) * Scale, Bar.X * King * Scale, Bar.Y * Scale);
		}
	}
	if (Mode.State == EFlapState::Aiming && Mode.Pull.IsNearlyZero())
	{
		const FString Say = TEXT("PULL THE BIRD BACK AND LET GO");
		Hint(Mode, Say, 38.f, FLinearColor(1.f, 1.f, 1.f, 0.75f + 0.25f * FMath::Sin(Clock * 4.f)));
	}
	else if (Mode.State == EFlapState::Flying && Mode.Index() == 0 && Mode.Bird && Mode.Bird->FlapsLeft > 0)
	{
		Hint(Mode, FlapTouch::IsOn() ? TEXT("TAP TO FLAP!") : TEXT("CLICK TO FLAP!"), 46.f, UiGold, 5.f);
	}
	DrawPowers(Mode);
}

void AFlapHUD::DrawPowers(AFlapGameMode& Mode)
{
	if (FlapTouch::IsOn())
	{
		DrawTouchPowers(Mode);
		return;
	}
	// A Wild Run shows its own powers, all lit; otherwise the owned ones wait beside the chosen one.
	const TArray<FString> InHand = Mode.PowersNow();
	float X = 92.f;
	for (const FRewardDef& Reward : Mode.Data().Rewards)
	{
		const bool bOn = Reward.Kind == TEXT("power") && InHand.Contains(Reward.Power);
		if (Reward.Kind != TEXT("power") || (!bOn && (Mode.Run.bOn || !Mode.Owns(Reward.Id))))
		{
			continue;
		}
		const float Size = bOn ? 128.f : 84.f;
		DrawPowerIcon(Mode, Reward, FVector2D(X, 985.f), Size, bOn);
		X += Size * 0.5f + 62.f;
	}
	if (Mode.bPowerReady && Mode.State == EFlapState::Flying)
	{
		const int32 Left = Mode.PowerUsesLeft();
		Words(Left > 1 ? FString::Printf(TEXT("RIGHT CLICK! %d LEFT"), Left) : FString(TEXT("RIGHT CLICK!")), FVector2D(34.f, 887.f), 34.f, UiGold, 0.f, 4.f);
	}
}

void AFlapHUD::DrawPowerIcon(AFlapGameMode& Mode, const FRewardDef& Reward, const FVector2D& At, float Size, bool bOn)
{
	const bool bReady = bOn && Mode.bPowerReady;
	if (bReady)
	{
		Picture(TEXT("fx_glow"), At, FVector2D(250.f, 250.f) * (1.f + 0.08f * FMath::Sin(Clock * 5.f)), FLinearColor(FColor::FromHex(Reward.Color)));
	}
	Panel(At, FVector2D(Size, Size));
	Picture(Reward.Icon, At, FVector2D(Size, Size) * 0.76f, bReady || !bOn ? FLinearColor::White : FLinearColor(0.25f, 0.2f, 0.3f));
	const FString Id = Reward.Id;
	AFlapPlayerController* Player = FlapTouch::IsOn() ? Cast<AFlapPlayerController>(PlayerOwner) : nullptr;
	Buttons.Add({ FBox2D(At - FVector2D(Size, Size) * 0.5f, At + FVector2D(Size, Size) * 0.5f), [&Mode, Id, Player]()
		{
			if (Player && Mode.State == EFlapState::Flying)
			{
				Player->ArmPower();
				return;
			}
			Mode.Equip(Id);
		}, Id });
}

void AFlapHUD::DrawPopups(const AFlapGameMode& Mode)
{
	TArray<FBox2D> Taken; // Words that the edge of the screen pushes together move apart again.
	for (const FPopup& P : Mode.Popups)
	{
		const FVector Screen = Project(FVector(P.At.X, 0.f, P.At.Y + UiEase(P.Age) * 90.f));
		const float Pop = UiBounce(P.Age / 0.22f);
		const float Fade = 1.f - FMath::Clamp((P.Age - 0.85f) / 0.4f, 0.f, 1.f);
		const float Height = P.Size * Pop;
		const float Half = WordsWidth(P.Text, Height) * 0.5f + 20.f;
		const float X = FMath::Clamp(float(Screen.X) / Scale, Half, FMath::Max(Half, Wide - Half));
		FLinearColor Color = P.Color;
		Color.A = Fade;
		FVector2D At(X, FMath::Clamp(Screen.Y / Scale, 120.0, 960.0));
		const FVector2D Reach(Half, P.Size * 0.5f);
		for (int32 Try = 0; Try < Mode.Popups.Num(); ++Try)
		{
			const FBox2D Here(At - Reach, At + Reach);
			const FBox2D* Hit = Taken.FindByPredicate([&Here](const FBox2D& Box) { return Box.Intersect(Here); });
			if (!Hit)
			{
				break;
			}
			At.Y = Hit->Max.Y + Reach.Y + 4.f;
		}
		Taken.Emplace(At - Reach, At + Reach);
		Words(P.Text, At, Height, Color);
	}
}

void AFlapHUD::DrawReward(const FRewardDef& Reward, float Time)
{
	UArt& Art = UArt::Get(this);
	if (!bRewardHeard)
	{
		bRewardHeard = true;
		Art.Play(TEXT("reward"));
	}
	const FLinearColor Color(FColor::FromHex(Reward.Color));
	const FVector2D At(Wide * 0.5f, 430.f);
	Shade(0.42f + 0.2f * UiEase(Time * 2.f)); // Carries on from the shade behind the stars.
	for (int32 i = 0; i < 14; ++i)
	{
		Picture(TEXT("fx_ray"), At, FVector2D(190.f, 1500.f * UiEase(Time * 1.4f)), FLinearColor(Color.R, Color.G, Color.B, i % 2 ? 0.5f : 0.28f), Clock * 14.f + i * (360.f / 14.f));
	}
	Picture(TEXT("fx_glow"), At, FVector2D(900.f, 900.f) * UiBounce(Time / 0.6f), FLinearColor(1.f, 0.95f, 0.85f, 0.75f));
	const float Pop = UiBounce(Time / 0.55f);
	FitPicture(Reward.Icon, At + FVector2D(0.f, FMath::Sin(Clock * 2.4f) * 14.f), 430.f * Pop, IconTint(Reward), (1.f - UiEase(Time)) * 200.f + FMath::Sin(Clock * 1.7f) * 5.f);
	Words(HeadlineFor(Reward.Kind), FVector2D(Wide * 0.5f, 120.f), 78.f * Pop, UiGold, 0.5f, 6.f);
	Words(Reward.Name, FVector2D(Wide * 0.5f, 735.f), FitHeight(Reward.Name, 104.f, Wide - 80.f) * UiBounce((Time - 0.25f) / 0.4f));
	const FString Says = FlapTouch::Wording(Reward.Description);
	Words(Says, FVector2D(Wide * 0.5f, 832.f), FitHeight(Says, 36.f, Wide - 80.f) * UiBounce((Time - 0.45f) / 0.4f), FLinearColor(1.f, 0.9f, 0.8f));
}

void AFlapHUD::DrawWon(AFlapGameMode& Mode)
{
	const float Time = Mode.StateClock - ResultDelay;
	if (Time < 0.f)
	{
		return;
	}
	const FRewardDef* Reward = Mode.NewReward();
	const float RewardTime = Mode.StateClock - RewardDelay;
	const bool bRun = Mode.Run.bOn;
	if (Reward && RewardTime > 0.f)
	{
		DrawReward(*Reward, RewardTime);
		ResultButtons(Mode, 965.f, 1.f);
		return;
	}
	Shade(0.42f * UiEase(Time * 2.f));
	const float Drop = (1.f - UiBounce(Time / 0.5f)) * -800.f;
	const FVector2D At(Wide * 0.5f, 520.f + Drop);
	Panel(At, FVector2D(980.f, 640.f));
	Picture(TEXT("bird_win"), At + FVector2D(-430.f, 130.f - FMath::Abs(FMath::Sin(Clock * 6.f)) * 46.f), FVector2D(330.f, 330.f), FLinearColor::White, FMath::Sin(Clock * 6.f) * 6.f);
	const FString Head = bRun && Mode.Run.IsLastStep() ? TEXT("WILD RUN COMPLETE!") : !Mode.Level().KingSpots.IsEmpty() ? TEXT("KING DEFEATED!") : TEXT("LEVEL CLEAR!");
	Words(Head, At - FVector2D(0.f, 225.f), FitHeight(Head, 74.f, 820.f), FLinearColor::White, 0.5f, 6.f);
	Stars(At - FVector2D(0.f, 40.f), 205.f, Mode.Stars, Time - 0.5f);
	const int32 Landed = FMath::Clamp(FMath::FloorToInt((Time - 0.5f - 0.32f) / StarEvery) + 1, 0, Mode.Stars);
	if (Landed > StarsHeard)
	{
		StarsHeard = Landed;
		UArt::Get(this).Play(TEXT("ring"), 0.9f, 0.85f + 0.17f * Landed);
		Mode.Stage->Shake(0.35f);
	}
	const int32 Counted = FMath::RoundToInt(Mode.Score * UiEase((Time - 0.4f) / 1.2f));
	Words(FString::FromInt(Counted), At + FVector2D(0.f, 158.f), 86.f, UiGold);
	ResultButtons(Mode, 850.f, UiBounce((Time - 0.1f) / 0.3f));
}

void AFlapHUD::ResultButtons(AFlapGameMode& Mode, float Y, float Pop)
{
	const float X = Wide * 0.5f;
	// A reward nobody has seen yet comes before anything else.
	if (Mode.NewReward() && Mode.StateClock < RewardDelay)
	{
		Button(TEXT("SEE REWARD"), FVector2D(X, Y), 112.f, [this]() { SkipResult(); }, Pop);
		return;
	}
	if (Mode.Run.bOn)
	{
		Button(Mode.Run.IsLastStep() ? TEXT("KEEP GOING") : TEXT("PICK UPGRADE"), FVector2D(X, Y), 112.f, [&Mode]() { Mode.RunOn(); }, Pop);
		return;
	}
	const bool bLast = Mode.Index() + 1 >= Mode.AllLevels().Num();
	if (!bLast)
	{
		Button(TEXT("NEXT LEVEL"), FVector2D(X, Y), 112.f, [&Mode]() { Mode.LeaveLevel(false); }, Pop);
	}
	Button(TEXT("AGAIN"), FVector2D(X - (bLast ? 150.f : 400.f), Y), 90.f, [&Mode]() { Mode.Retry(); }, Pop);
	Button(TEXT("MAP"), FVector2D(X + (bLast ? 150.f : 380.f), Y), 90.f, [&Mode]() { Mode.LeaveLevel(true); }, Pop);
}

void AFlapHUD::SkipResult()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (!Mode || Mode->State != EFlapState::Won || Mode->StateClock < 0.5f) // A last frantic flap must not skip the win.
	{
		return;
	}
	const float End = ResultDelay + 1.8f; // All stars landed and the score counted.
	Mode->StateClock = FMath::Max(Mode->StateClock, !Mode->NewReward() ? End : Mode->StateClock < RewardDelay ? RewardDelay + 0.01f : RewardDelay + 1.f);
}

void AFlapHUD::DrawLost(AFlapGameMode& Mode)
{
	if (Mode.Run.bOn && !Mode.Run.bTest && Mode.Run.Lives <= 0)
	{
		DrawRunOver(Mode);
		return;
	}
	const float Time = Mode.StateClock;
	Shade(0.5f * UiEase(Time * 1.6f));
	const FVector2D At(Wide * 0.5f, 520.f + (1.f - UiBounce(Time / 0.5f)) * -800.f);
	Panel(At, FVector2D(860.f, 540.f));
	Picture(TEXT("bird_hurt"), At + FVector2D(-240.f, 20.f), FVector2D(270.f, 270.f), FLinearColor::White, FMath::Sin(Clock * 2.f) * 7.f);
	const FString Villain = Mode.Level().KingSpots.IsEmpty() ? TEXT("grumblin_laugh") : TEXT("king_laugh");
	FitPicture(Villain, At + FVector2D(230.f, 20.f - FMath::Abs(FMath::Sin(Clock * 5.f)) * 26.f), 360.f, FLinearColor::White);
	Words(TEXT("SO CLOSE!"), At - FVector2D(0.f, 190.f), 96.f, UiCoral);
	const float Pop = UiBounce((Time - 0.1f) / 0.3f);
	const bool bRun = Mode.Run.bOn;
	Button(TEXT("TRY AGAIN"), FVector2D(At.X - (bRun ? 0.f : 110.f), 785.f), 118.f, [&Mode]() { Mode.Retry(); }, Pop);
	if (!bRun)
	{
		Button(TEXT("MAP"), FVector2D(At.X + 270.f, 785.f), 92.f, [&Mode]() { Mode.ShowMap(); }, Pop);
	}
}
