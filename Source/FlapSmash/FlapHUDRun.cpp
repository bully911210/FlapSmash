// Wild Run screens: the three cards, the run's status and its ending.
#include "FlapHUD.h"

#include "Art.h"
#include "Engine/Canvas.h"
#include "FlapGameMode.h"
#include "FlapTouch.h"

namespace
{
	const FLinearColor RunQuiet(1.f, 0.9f, 0.8f);
}

TArray<FString> AFlapHUD::Wrap(const FString& Text, float Height, float Room) const
{
	TArray<FString> Parts, Lines;
	Text.ToUpper().ParseIntoArray(Parts, TEXT(" "));
	for (const FString& Word : Parts)
	{
		if (Lines.IsEmpty() || WordsWidth(Lines.Last() + TEXT(" ") + Word, Height) > Room)
		{
			Lines.Add(Word);
		}
		else
		{
			Lines.Last() += TEXT(" ") + Word;
		}
	}
	return Lines;
}

void AFlapHUD::DrawDraft(AFlapGameMode& Mode)
{
	const float In = Mode.StateClock;
	const FFlapRun& Run = Mode.Run;
	Shade(0.68f * UiEase(In * 3.f));
	const bool bPower = Run.Offer.Num() > 0 && Run.Offer[0].bPower;
	const FString Head = !bPower ? TEXT("PICK AN UPGRADE") : Run.Powers.IsEmpty() ? TEXT("PICK YOUR POWER") : TEXT("FUSE A POWER");
	Words(Head, FVector2D(Wide * 0.5f, 105.f), 92.f * UiBounce(In / 0.4f), UiGold, 0.5f, 6.f);
	Words(FString::Printf(TEXT("LEVEL %d   LIVES %d"), Run.Cleared + 1, Run.Lives), FVector2D(Wide * 0.5f, 190.f), 38.f, RunQuiet);
	const float Step = FMath::Min(FlapTouch::IsOn() ? 640.f : 540.f, Wide / 3.2f);
	for (int32 i = 0; i < Run.Offer.Num(); ++i)
	{
		const float Pop = UiBounce((In - 0.08f - i * 0.09f) / 0.4f);
		DrawRunCard(Mode, i, FVector2D(Wide * 0.5f + (i - (Run.Offer.Num() - 1) * 0.5f) * Step, 545.f + (1.f - Pop) * 700.f), FVector2D(Step * 0.88f, 620.f));
	}
	DrawKit(Mode, FVector2D(Wide * 0.5f, 945.f), 78.f, 20, false);
	Button(TEXT("QUIT RUN"), FVector2D(Wide - Edge - 170.f, 1010.f), 62.f, [&Mode]() { Mode.ShowTitle(); });
}

void AFlapHUD::DrawRunCard(AFlapGameMode& Mode, int32 Index, const FVector2D& At, const FVector2D& Size)
{
	const FRunCard& Card = Mode.Run.Offer[Index];
	const FBox2D Area(At - Size * 0.5f, At + Size * 0.5f);
	const bool bOver = Hovered(Area);
	const float Grow = bOver ? 1.05f : 1.f;
	const FVector2D Big = Size * Grow;
	const FLinearColor C = Card.Color;
	Picture(TEXT("fx_glow"), At, Big * (bOver ? 2.1f : 1.6f), FLinearColor(C.R, C.G, C.B, bOver ? 0.9f : 0.4f));
	Panel(At, Big);
	const FVector2D IconAt = At + FVector2D(0.f, -Big.Y * 0.24f);
	for (int32 i = 0; i < 8; ++i)
	{
		Picture(TEXT("fx_ray"), IconAt, FVector2D(70.f, 330.f) * Grow, FLinearColor(C.R, C.G, C.B, 0.35f), Clock * (bOver ? 40.f : 12.f) + i * 45.f);
	}
	Picture(TEXT("fx_glow"), IconAt, FVector2D(330.f, 330.f) * Grow, FLinearColor(1.f, 0.95f, 0.85f, 0.5f));
	const bool bPlain = Card.Icon.StartsWith(TEXT("fx_"));
	FitPicture(Card.Icon, IconAt + FVector2D(0.f, FMath::Sin(Clock * 2.6f + Index) * 8.f), 200.f * Grow, bPlain ? FLinearColor(C.R, C.G, C.B, 1.f) : FLinearColor::White, FMath::Sin(Clock * 1.9f + Index) * (bOver ? 9.f : 4.f));
	const float Room = Big.X * 0.8f;
	Words(Card.Name, At + FVector2D(0.f, Big.Y * 0.03f), FitHeight(Card.Name, 58.f * Grow, Room), UiGold);
	const int32 Have = Mode.Run.Has(Card.Id);
	// A long text on a narrow card gets smaller letters, so it never runs into the line at the bottom.
	const FString Text = FlapTouch::Wording(Card.Description);
	const float TextRoom = Size.Y * (Card.bPower ? 0.33f : 0.25f);
	float Letters = FlapTouch::IsOn() ? 36.f : 31.f;
	while (Letters > 22.f && Wrap(Text, Letters, Size.X * 0.8f).Num() * Letters * 1.35f > TextRoom)
	{
		Letters -= 1.f;
	}
	float Y = Big.Y * 0.125f;
	for (const FString& Line : Wrap(Text, Letters * Grow, Room))
	{
		Words(Line, At + FVector2D(0.f, Y), Letters * Grow, RunQuiet);
		Y += Letters * 1.35f * Grow;
	}
	const FString Foot = Card.bPower ? TEXT("") : Have > 0 ? FString::Printf(TEXT("STACK %d"), Have + 1) : TEXT("NEW");
	Words(Foot, At + FVector2D(0.f, Big.Y * 0.405f), 34.f * Grow, FLinearColor(C.R * 0.6f + 0.4f, C.G * 0.6f + 0.4f, C.B * 0.6f + 0.4f));
	Buttons.Add({ Area, [&Mode, Index]() { Mode.TakeCard(Index); }, FString::Printf(TEXT("CARD %d"), Index + 1) });
}

/** Everything picked so far. It fills lines of PerLine icons, downwards from the corner or centred across. */
void AFlapHUD::DrawKit(AFlapGameMode& Mode, const FVector2D& At, float Cell, int32 PerLine, bool bDown)
{
	TArray<TPair<const FUpgradeDef*, int32>> Kit;
	for (const FUpgradeDef& U : Mode.Data().Upgrades)
	{
		if (const int32 Have = Mode.Run.Has(U.Id))
		{
			Kit.Add({ &U, Have });
		}
	}
	for (int32 i = 0; i < Kit.Num(); ++i)
	{
		const int32 Line = i / PerLine, Place = i % PerLine, InLine = FMath::Min(PerLine, Kit.Num() - Line * PerLine);
		const FVector2D Spot = At + (bDown ? FVector2D(Line, Place) : FVector2D(Place - (InLine - 1) * 0.5, Line)) * Cell;
		const FLinearColor C(FColor::FromHex(Kit[i].Key->Color));
		Panel(Spot, FVector2D(Cell, Cell) * 0.9f, 0.85f);
		FitPicture(Kit[i].Key->Icon, Spot, Cell * 0.59f, Kit[i].Key->Icon.StartsWith(TEXT("fx_")) ? C : FLinearColor::White);
		if (Kit[i].Value > 1)
		{
			Words(FString::FromInt(Kit[i].Value), Spot + FVector2D(0.31f, 0.28f) * Cell, Cell * 0.41f, UiGold);
		}
	}
}

/** The run's progress on the top line, ending at Right. The upgrades wait above the slingshot, where no enemy ever stands. */
float AFlapHUD::DrawRunStatus(AFlapGameMode& Mode, float Right)
{
	const FFlapRun& Run = Mode.Run;
	const FString Lives = FString::Printf(TEXT("LIVES %d"), Run.Lives);
	Words(Lives, FVector2D(Right, StatusLine), 32.f, UiCoral, 1.f);
	const FString Progress = FString::Printf(TEXT("WILD RUN %d OF %d"), Run.Step + 1, FMath::Max(1, Run.Route.Num()));
	const float End = Right - WordsWidth(Lives, 32.f) - 34.f;
	Words(Progress, FVector2D(End, StatusLine), 32.f, UiGold, 1.f);
	const bool bTouch = FlapTouch::IsOn();
	if (!bTouch || Mode.State == EFlapState::Aiming) // On a phone they stand further in, so they step aside once things fly.
	{
		DrawKit(Mode, FVector2D(Edge + (bTouch ? 290.f : 62.f), 236.f), 60.f, 9, true);
	}
	return End - WordsWidth(Progress, 32.f);
}

void AFlapHUD::DrawRunOver(AFlapGameMode& Mode)
{
	const float Time = Mode.StateClock;
	Shade(0.6f * UiEase(Time * 1.6f));
	const FVector2D At(Wide * 0.5f, 480.f + (1.f - UiBounce(Time / 0.5f)) * -800.f);
	Panel(At, FVector2D(980.f, 640.f));
	Words(TEXT("RUN OVER"), At - FVector2D(0.f, 225.f), 96.f, UiCoral);
	Picture(TEXT("bird_hurt"), At + FVector2D(-330.f, 0.f), FVector2D(250.f, 250.f), FLinearColor::White, FMath::Sin(Clock * 2.f) * 7.f);
	Words(FString::FromInt(Mode.Run.Cleared), At + FVector2D(80.f, -50.f), 190.f * UiBounce((Time - 0.3f) / 0.5f), UiGold);
	Words(Mode.Run.Cleared == 1 ? TEXT("LEVEL CLEARED") : TEXT("LEVELS CLEARED"), At + FVector2D(80.f, 75.f), 44.f);
	Words(FString::Printf(TEXT("BEST %d"), Mode.BestRun()), At + FVector2D(80.f, 140.f), 40.f, RunQuiet);
	DrawKit(Mode, At + FVector2D(0.f, 215.f), 78.f, 12, false);
	const float Pop = UiBounce((Time - 0.5f) / 0.4f);
	Button(TEXT("NEW RUN"), At + FVector2D(170.f, 400.f), 118.f, [&Mode]() { Mode.StartRun(); }, Pop);
	Button(TEXT("MENU"), At + FVector2D(-240.f, 400.f), 92.f, [&Mode]() { Mode.ShowTitle(); }, Pop);
}
