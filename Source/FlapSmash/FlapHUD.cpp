#include "FlapHUD.h"

#include "Art.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "FlapGameMode.h"
#include "FlapRules.h"
#include "GameFramework/PlayerController.h"
#include "Pieces.h"
#include "Stage.h"

namespace
{
	const FLinearColor Plum(0.045f, 0.012f, 0.06f);
	const FLinearColor Gold(1.f, 0.72f, 0.16f);
	const FLinearColor Coral(1.f, 0.22f, 0.27f);
	const FLinearColor Quiet(0.80f, 0.70f, 0.66f);
	constexpr float ResultDelay = 1.7f;
	constexpr float StarEvery = 0.38f;
	constexpr float RewardDelay = ResultDelay + 1.9f;
	constexpr float SpaceWidth = 0.34f;
	constexpr float LetterOverlap = 0.045f;

	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - FMath::Pow(1.f - T, 3.f); }
	/** Overshoots, then settles, which makes things land with weight. */
	float Bounce(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		constexpr float Over = 2.2f;
		return 1.f + (Over + 1.f) * FMath::Pow(T - 1.f, 3.f) + Over * FMath::Square(T - 1.f);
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
	float MouseX = -1.f, MouseY = -1.f;
	if (PlayerOwner && PlayerOwner->GetMousePosition(MouseX, MouseY))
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
	case EFlapState::Won: DrawWon(*Mode); break;
	case EFlapState::Lost: DrawStatus(*Mode); DrawLost(*Mode); break;
	default: DrawStatus(*Mode); break;
	}
	if (Mode->WhiteFlash > 0.f)
	{
		DrawRect(FLinearColor(1.f, 0.97f, 0.9f, Mode->WhiteFlash * 0.8f), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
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
			UArt::Get(this).Play(TEXT("click"), 0.8f);
			const TFunction<void()> Action = Buttons[i].Action;
			Action();
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- building blocks

void AFlapHUD::Picture(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color, float Degrees)
{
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

void AFlapHUD::Words(const FString& Text, const FVector2D& At, float Height, const FLinearColor& Color, float Align, float Wave)
{
	const FString Upper = Text.ToUpper();
	const UTexture2D* Font = UArt::Get(this).Texture(TEXT("font"));
	if (!Font || !Font->GetResource() || Height < 1.f)
	{
		return;
	}
	float X = At.X - WordsWidth(Upper, Height) * Align;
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
	DrawRect(FLinearColor(Plum.R, Plum.G, Plum.B, Alpha), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY);
}

void AFlapHUD::Panel(const FVector2D& Centre, const FVector2D& Size, float Alpha)
{
	// Nine slices keep the gold corners crisp at any size.
	const UTexture2D* Texture = UArt::Get(this).Texture(TEXT("panel"));
	if (!Texture || !Texture->GetResource())
	{
		return;
	}
	constexpr float Cut = 0.22f;
	const float Corner = FMath::Min(76.f, float(Size.GetMin()) * 0.4f);
	const double Xs[] = { 0.f, Corner, Size.X - Corner, Size.X }, Ys[] = { 0.f, Corner, Size.Y - Corner, Size.Y };
	const double Us[] = { 0.f, Cut, 1.f - Cut, 1.f };
	const FVector2D Origin = Centre - Size * 0.5f;
	for (int32 Y = 0; Y < 3; ++Y)
	{
		for (int32 X = 0; X < 3; ++X)
		{
			FCanvasTileItem Tile((Origin + FVector2D(Xs[X], Ys[Y])) * Scale, Texture->GetResource(), FVector2D(Xs[X + 1] - Xs[X], Ys[Y + 1] - Ys[Y]) * Scale,
				FVector2D(Us[X], Us[Y]), FVector2D(Us[X + 1], Us[Y + 1]), FLinearColor(1.f, 1.f, 1.f, Alpha));
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}
}

void AFlapHUD::Button(const FString& Text, const FVector2D& Centre, float Height, TFunction<void()> Action, float Pop)
{
	const float Width = FMath::Max(WordsWidth(Text.ToUpper(), Height * 0.42f) + Height * 0.95f, Height * 2.f);
	const FVector2D Half = FVector2D(Width, Height) * 0.5f;
	const FBox2D Area(Centre - Half, Centre + Half);
	const float Grow = Pop * (Hovered(Area) ? 1.07f : 1.f);
	Picture(TEXT("button"), Centre + FVector2D(0.f, 7.f), Half * 2.f * Grow, FLinearColor(0.f, 0.f, 0.f, 0.35f * FMath::Clamp(Pop, 0.f, 1.f)));
	Picture(TEXT("button"), Centre, Half * 2.f * Grow, Hovered(Area) ? FLinearColor(1.15f, 1.12f, 1.05f) : FLinearColor::White);
	Words(Text, Centre - FVector2D(0.f, Height * 0.02f), Height * 0.42f * Grow);
	if (Pop > 0.8f)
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
	const float Pop = Bounce(In / 0.7f);
	const float Breath = 1.f + 0.012f * FMath::Sin(Clock * 2.1f);
	const float Logo = 1010.f * Pop * Breath;
	Picture(TEXT("fx_glow"), Middle, FVector2D(1900.f, 1200.f), FLinearColor(1.f, 0.95f, 0.75f, 0.55f * Ease(In)));
	Picture(TEXT("logo"), Middle, FVector2D(Logo, Logo / UArt::Get(this).Info(TEXT("logo")).Aspect), FLinearColor::White, FMath::Sin(Clock * 1.3f) * 1.2f);
	Button(TEXT("PLAY"), FVector2D(Wide * 0.5f, 850.f), 150.f, [&Mode]() { Mode.ShowMap(); }, Bounce((In - 0.45f) / 0.5f) * (1.f + 0.02f * FMath::Sin(Clock * 4.f)));
	Words(TEXT("PULL   LAUNCH   FLAP   SMASH"), FVector2D(Wide * 0.5f, 1015.f), 38.f, FLinearColor(1.f, 1.f, 1.f, Ease(In - 0.8f)));
}

void AFlapHUD::DrawMap(AFlapGameMode& Mode)
{
	const TArray<FLevelDef>& Levels = Mode.AllLevels();
	Shade(0.72f * Ease(Mode.StateClock * 2.f));
	Words(TEXT("CHOOSE A WORLD"), FVector2D(Wide * 0.5f, 120.f), 84.f, FLinearColor::White, 0.5f, 5.f);
	const float Gap = FMath::Min(440.f, (Wide - 100.f) / Levels.Num());
	const FVector2D Card(Gap - 34.f, 610.f);
	for (int32 i = 0; i < Levels.Num(); ++i)
	{
		const FLevelDef& L = Levels[i];
		const float Pop = Bounce((Mode.StateClock - 0.08f * i) / 0.45f);
		FVector2D At(Wide * 0.5f + (i - (Levels.Num() - 1) * 0.5f) * Gap, 550.f + (1.f - Pop) * 700.f);
		const FBox2D Area(At - Card * 0.5f, At + Card * 0.5f);
		const bool bHover = Hovered(Area);
		At.Y -= bHover ? 14.f : 0.f;
		Panel(At, Card * (bHover ? 1.03f : 1.f));

		// A window into the world, cropped from its painting and drifting slowly.
		const FVector2D View(Card.X - 62.f, 270.f); // Starts below the frame's notched corners.
		const UTexture2D* Texture = UArt::Get(this).Texture(TEXT("bg_") + L.World);
		if (Texture && Texture->GetResource())
		{
			const float Slide = 0.30f + 0.06f * FMath::Sin(Clock * 0.4f + i);
			FCanvasTileItem Tile((At + FVector2D(-View.X * 0.5f, -Card.Y * 0.5f + 74.f)) * Scale, Texture->GetResource(), View * Scale,
				FVector2D(Slide, 0.05f), FVector2D(Slide + 0.36f, 0.95f), FLinearColor::White);
			Canvas->DrawItem(Tile);
		}
		const FString Villain = L.KingSpots.IsEmpty() ? TEXT("grumblin") : TEXT("king");
		const float Bob = FMath::Abs(FMath::Sin(Clock * 2.4f + i)) * 10.f;
		Picture(Villain, At + FVector2D(0.f, -62.f - Bob), FVector2D(190.f, 190.f));
		const float NameSize = FMath::Min(42.f, 42.f * (Card.X - 60.f) / FMath::Max(1.f, WordsWidth(L.Name.ToUpper(), 42.f)));
		Words(L.Name, At + FVector2D(0.f, 76.f), NameSize);
		Stars(At + FVector2D(0.f, 142.f), 74.f, Mode.BestStars(L), 10.f);
		if (const FRewardDef* Reward = Mode.Data().FindReward(L.RewardId))
		{
			const bool bOwned = Mode.Owns(Reward->Id);
			Picture(Reward->Icon, At + FVector2D(-Card.X * 0.5f + 70.f, 209.f), FVector2D(64.f, 64.f), FLinearColor::White);
			const float Room = Card.X - 150.f;
			const float RewardSize = FMath::Min(28.f, 28.f * Room / FMath::Max(1.f, WordsWidth(Reward->Name.ToUpper(), 28.f)));
			Words(Reward->Name, At + FVector2D(-Card.X * 0.5f + 106.f, 212.f), RewardSize, bOwned ? FLinearColor::White : Quiet, 0.f);
		}
		Buttons.Add({ Area, [&Mode, i]() { Mode.StartLevel(i); }, L.Name });
	}
	Button(TEXT("BACK"), FVector2D(Wide * 0.5f, 965.f), 88.f, [&Mode]() { Mode.ShowTitle(); });
}

void AFlapHUD::DrawStatus(AFlapGameMode& Mode)
{
	const FLevelDef& L = Mode.Level();
	const float In = Mode.State == EFlapState::Intro ? Mode.StateClock : 10.f;
	if (In < 2.1f)
	{
		const float Pop = Bounce(In / 0.4f) * (In > 1.7f ? 1.f - Ease((In - 1.7f) / 0.4f) : 1.f);
		Words(L.Name, FVector2D(Wide * 0.5f, 235.f), 112.f * Pop, FLinearColor::White, 0.5f, 6.f);
		Words(L.Hint, FVector2D(Wide * 0.5f, 340.f), 44.f * Pop, Gold);
		return;
	}
	for (int32 i = 0; i < Mode.BirdsLeft; ++i)
	{
		Picture(TEXT("bird_body"), FVector2D(78.f + i * 74.f, 72.f), FVector2D(94.f, 94.f));
	}
	if (Mode.Bird)
	{
		for (int32 i = 0; i < Mode.Bird->FlapsLeft; ++i)
		{
			Picture(TEXT("feather"), FVector2D(66.f + i * 48.f, 158.f + FMath::Sin(Clock * 3.f + i) * 3.f), FVector2D(52.f, 62.f));
		}
	}
	Words(FString::FromInt(Mode.Score), FVector2D(Wide - 48.f, 66.f), 60.f, FLinearColor::White, 1.f);
	Button(TEXT("RETRY"), FVector2D(Wide - 118.f, 152.f), 62.f, [&Mode]() { Mode.Retry(); });
	Button(TEXT("MAP"), FVector2D(Wide - 280.f, 152.f), 62.f, [&Mode]() { Mode.ShowMap(); });

	const float King = Mode.KingHealth();
	if (King >= 0.f)
	{
		const FVector2D Bar(560.f, 34.f), At(Wide * 0.5f, 84.f);
		Panel(At, Bar + FVector2D(76.f, 62.f));
		DrawRect(FLinearColor(0.02f, 0.005f, 0.03f), (At.X - Bar.X * 0.5f) * Scale, (At.Y - Bar.Y * 0.5f) * Scale, Bar.X * Scale, Bar.Y * Scale);
		DrawRect(FLinearColor(0.80f, 0.045f, 0.08f), (At.X - Bar.X * 0.5f) * Scale, (At.Y - Bar.Y * 0.5f) * Scale, Bar.X * King * Scale, Bar.Y * Scale);
		Picture(TEXT("king"), At - FVector2D(Bar.X * 0.5f + 34.f, 0.f), FVector2D(118.f, 118.f));
	}
	if (Mode.State == EFlapState::Aiming && Mode.Pull.IsNearlyZero())
	{
		Words(TEXT("PULL THE BIRD BACK AND LET GO"), FVector2D(Wide * 0.5f, 1015.f), 38.f, FLinearColor(1.f, 1.f, 1.f, 0.75f + 0.25f * FMath::Sin(Clock * 4.f)));
	}
	else if (Mode.State == EFlapState::Flying && Mode.Index() == 0 && Mode.Bird && Mode.Bird->FlapsLeft > 0)
	{
		Words(TEXT("CLICK TO FLAP!"), FVector2D(Wide * 0.5f, 1015.f), 46.f, Gold, 0.5f, 5.f);
	}
	DrawPowers(Mode);
}

void AFlapHUD::DrawPowers(AFlapGameMode& Mode)
{
	float X = 92.f;
	for (const FRewardDef& Reward : Mode.Data().Rewards)
	{
		if (!Mode.Owns(Reward.Id) && !(Mode.Equipped() == &Reward))
		{
			continue;
		}
		const bool bOn = Mode.Equipped() == &Reward;
		const float Size = bOn ? 128.f : 84.f;
		const FVector2D At(X, 985.f);
		const bool bReady = bOn && Mode.bPowerReady;
		if (bReady)
		{
			Picture(TEXT("fx_glow"), At, FVector2D(250.f, 250.f) * (1.f + 0.08f * FMath::Sin(Clock * 5.f)), FLinearColor(FColor::FromHex(Reward.Color)));
		}
		Panel(At, FVector2D(Size, Size));
		Picture(Reward.Icon, At, FVector2D(Size, Size) * 0.76f, bReady || !bOn ? FLinearColor::White : FLinearColor(0.25f, 0.2f, 0.3f));
		const FString Id = Reward.Id;
		Buttons.Add({ FBox2D(At - FVector2D(Size, Size) * 0.5f, At + FVector2D(Size, Size) * 0.5f), [&Mode, Id]() { Mode.Equip(Id); }, Id });
		if (bReady && Mode.State == EFlapState::Flying)
		{
			Words(TEXT("RIGHT CLICK!"), At + FVector2D(-Size * 0.45f, -98.f), 34.f, Gold, 0.f, 4.f);
		}
		X += Size * 0.5f + 62.f;
	}
}

void AFlapHUD::DrawPopups(const AFlapGameMode& Mode)
{
	for (const FPopup& P : Mode.Popups)
	{
		const FVector Screen = Project(FVector(P.At.X, 0.f, P.At.Y + Ease(P.Age) * 90.f));
		const float Pop = Bounce(P.Age / 0.22f);
		const float Fade = 1.f - FMath::Clamp((P.Age - 0.85f) / 0.4f, 0.f, 1.f);
		const float Height = P.Size * Pop;
		const float Half = WordsWidth(P.Text, Height) * 0.5f + 20.f;
		const float X = FMath::Clamp(float(Screen.X) / Scale, Half, FMath::Max(Half, Wide - Half));
		FLinearColor Color = P.Color;
		Color.A = Fade;
		Words(P.Text, FVector2D(X, FMath::Clamp(Screen.Y / Scale, 120.0, 960.0)), Height, Color);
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
	Shade(0.42f + 0.2f * Ease(Time * 2.f)); // Carries on from the shade behind the stars.
	for (int32 i = 0; i < 14; ++i)
	{
		Picture(TEXT("fx_ray"), At, FVector2D(190.f, 1500.f * Ease(Time * 1.4f)), FLinearColor(Color.R, Color.G, Color.B, i % 2 ? 0.5f : 0.28f), Clock * 14.f + i * (360.f / 14.f));
	}
	Picture(TEXT("fx_glow"), At, FVector2D(900.f, 900.f) * Bounce(Time / 0.6f), FLinearColor(1.f, 0.95f, 0.85f, 0.75f));
	const float Pop = Bounce(Time / 0.55f);
	Picture(Reward.Icon, At + FVector2D(0.f, FMath::Sin(Clock * 2.4f) * 14.f), FVector2D(430.f, 430.f) * Pop, FLinearColor::White, (1.f - Ease(Time)) * 200.f + FMath::Sin(Clock * 1.7f) * 5.f);
	Words(TEXT("NEW POWER!"), FVector2D(Wide * 0.5f, 120.f), 78.f * Pop, Gold, 0.5f, 6.f);
	Words(Reward.Name, FVector2D(Wide * 0.5f, 735.f), 104.f * Bounce((Time - 0.25f) / 0.4f));
	Words(Reward.Description, FVector2D(Wide * 0.5f, 832.f), 36.f * Bounce((Time - 0.45f) / 0.4f), FLinearColor(1.f, 0.9f, 0.8f));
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
	const bool bLast = Mode.Index() + 1 >= Mode.AllLevels().Num();
	const FString Next = bLast ? TEXT("WORLDS") : TEXT("NEXT WORLD");
	if (Reward && RewardTime > 0.f)
	{
		DrawReward(*Reward, RewardTime);
		Button(Next, FVector2D(Wide * 0.5f, 965.f), 118.f, [&Mode]() { Mode.NextLevel(); }, Bounce((RewardTime - 0.8f) / 0.4f));
		return;
	}
	Shade(0.42f * Ease(Time * 2.f));
	const float Drop = (1.f - Bounce(Time / 0.5f)) * -800.f;
	const FVector2D At(Wide * 0.5f, 520.f + Drop);
	Panel(At, FVector2D(980.f, 640.f));
	Picture(TEXT("bird_win"), At + FVector2D(-430.f, 130.f - FMath::Abs(FMath::Sin(Clock * 6.f)) * 46.f), FVector2D(330.f, 330.f), FLinearColor::White, FMath::Sin(Clock * 6.f) * 6.f);
	Words(bLast ? TEXT("KING DEFEATED!") : TEXT("LEVEL CLEAR!"), At - FVector2D(0.f, 225.f), 74.f, FLinearColor::White, 0.5f, 6.f);
	Stars(At - FVector2D(0.f, 40.f), 205.f, Mode.Stars, Time - 0.5f);
	const int32 Landed = FMath::Clamp(FMath::FloorToInt((Time - 0.5f - 0.32f) / StarEvery) + 1, 0, Mode.Stars);
	if (Landed > StarsHeard)
	{
		StarsHeard = Landed;
		UArt::Get(this).Play(TEXT("ring"), 0.9f, 0.85f + 0.17f * Landed);
		Mode.Stage->Shake(0.35f);
	}
	const int32 Counted = FMath::RoundToInt(Mode.Score * Ease((Time - 0.4f) / 1.2f));
	Words(FString::FromInt(Counted), At + FVector2D(0.f, 158.f), 86.f, Gold);
	if (!Reward)
	{
		Button(Next, At + FVector2D(150.f, 330.f), 112.f, [&Mode]() { Mode.NextLevel(); }, Bounce((Time - 1.f) / 0.4f));
		Button(TEXT("AGAIN"), At + FVector2D(-240.f, 330.f), 90.f, [&Mode]() { Mode.Retry(); }, Bounce((Time - 1.f) / 0.4f));
	}
}

void AFlapHUD::DrawLost(AFlapGameMode& Mode)
{
	const float Time = Mode.StateClock;
	Shade(0.5f * Ease(Time * 1.6f));
	const FVector2D At(Wide * 0.5f, 520.f + (1.f - Bounce(Time / 0.5f)) * -800.f);
	Panel(At, FVector2D(860.f, 540.f));
	Picture(TEXT("bird_hurt"), At + FVector2D(-240.f, 20.f), FVector2D(270.f, 270.f), FLinearColor::White, FMath::Sin(Clock * 2.f) * 7.f);
	const FString Villain = Mode.Level().KingSpots.IsEmpty() ? TEXT("grumblin") : TEXT("king");
	Picture(Villain, At + FVector2D(230.f, 20.f - FMath::Abs(FMath::Sin(Clock * 5.f)) * 26.f), FVector2D(290.f, 290.f));
	Words(TEXT("SO CLOSE!"), At - FVector2D(0.f, 190.f), 96.f, Coral);
	Button(TEXT("TRY AGAIN"), At + FVector2D(0.f, 265.f), 118.f, [&Mode]() { Mode.Retry(); }, Bounce((Time - 0.4f) / 0.4f));
}
