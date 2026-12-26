// Everything drawn over a story scene: night and dawn, the cinema bars, speech and titles.
#include "FlapHUD.h"

#include "Cutscene.h"
#include "Engine/Canvas.h"
#include "FlapGameMode.h"
#include "FlapTouch.h"

void AFlapHUD::DrawStory(AFlapGameMode& Mode)
{
	constexpr float BarHigh = 88.f, Letters = 46.f, LineHigh = 60.f, Room = 640.f, Corners = 84.f;
	const ACutscene* Story = Mode.Story;
	if (!Story)
	{
		return;
	}
	const float In = Story->Seconds(), Left = Story->SecondsLeft();
	const auto Cover = [this](const FLinearColor& Color, float Alpha) { if (Alpha > 0.f) { DrawRect(Color.CopyWithNewOpacity(FMath::Min(Alpha, 1.f)), 0.f, 0.f, Canvas->SizeX, Canvas->SizeY); } };
	Cover(Story->Veil, Story->Veil.A);
	Cover(FLinearColor(1.f, 0.97f, 0.9f), Story->Flash);

	for (const ACutscene::FSpeech& S : Story->Speeches())
	{
		const TArray<FString> Lines = Wrap(S.Text, Letters, Room);
		float Widest = 0.f;
		for (const FString& Line : Lines)
		{
			Widest = FMath::Max(Widest, WordsWidth(Line, Letters));
		}
		const float Pop = UiBounce(S.Age / 0.28f) * FMath::Clamp(S.Left / 0.12f, 0.f, 1.f);
		if (Pop < 0.05f)
		{
			continue;
		}
		const FVector2D Size(Widest + Corners * 1.25f, Lines.Num() * LineHigh + Corners * 0.75f);
		const FVector Screen = Project(FVector(S.Head.X, 0.f, S.Head.Y));
		const FVector2D Head(Screen.X / Scale, Screen.Y / Scale);
		// Above the head, but always whole and between the bars.
		const double SideRoom = Size.X * 0.5 + Edge + 24.0, TopRoom = BarHigh + Size.Y * 0.5 + 12.0;
		const FVector2D At(FMath::Clamp(Head.X, SideRoom, FMath::Max(SideRoom, Wide - SideRoom)), FMath::Clamp(Head.Y - Size.Y * 0.5 - 46.0, TopRoom, 1080.0 - TopRoom));
		const FVector2D Foot(FMath::Clamp(Head.X, At.X - Size.X * 0.35, At.X + Size.X * 0.35), At.Y + Size.Y * 0.5);
		for (int32 i = 0; i < 2 && Head.Y > Foot.Y + 20.0; ++i)
		{
			const float Dot = (i ? 17.f : 27.f) * Pop;
			const FVector2D Spot = FMath::Lerp(Foot + FVector2D(0.0, 10.0), Head, i * 0.6f);
			Picture(TEXT("fx_dot"), Spot, FVector2D(Dot + 9.f, Dot + 9.f), UiGold);
			Picture(TEXT("fx_dot"), Spot, FVector2D(Dot, Dot), UiPlum);
		}
		Panel(At, Size * Pop);
		for (int32 i = 0; i < Lines.Num(); ++i)
		{
			Words(Lines[i], At + FVector2D(0.f, (i - (Lines.Num() - 1) * 0.5f) * LineHigh * Pop), Letters * Pop);
		}
	}

	if (Story->TitleAge < Story->TitleSecs && !Story->Title.IsEmpty())
	{
		const float Pop = UiBounce(Story->TitleAge / 0.5f) * UiEase((Story->TitleSecs - Story->TitleAge) / 0.3f);
		Picture(TEXT("fx_glow"), FVector2D(Wide * 0.5f, 330.f), FVector2D(1700.f, 620.f), FLinearColor(UiPlum.R, UiPlum.G, UiPlum.B, 0.75f * FMath::Clamp(Pop, 0.f, 1.f)));
		Words(Story->Title, FVector2D(Wide * 0.5f, 300.f), FitHeight(Story->Title, 130.f, Wide - 160.f) * Pop, UiGold, 0.5f, 5.f);
		Words(Story->Subtitle, FVector2D(Wide * 0.5f, 415.f), FitHeight(Story->Subtitle, 52.f, Wide - 160.f) * Pop);
	}

	const float Bar = BarHigh * UiEase(In / 0.5f) * Scale;
	DrawRect(FLinearColor::Black, 0.f, 0.f, Canvas->SizeX, Bar);
	DrawRect(FLinearColor::Black, 0.f, Canvas->SizeY - Bar, Canvas->SizeX, Bar);
	Cover(UiPlum, FMath::Max(1.f - In / 0.35f, 1.f - Left / 0.35f)); // Fades in from the menu and out to the level.
	if (Mode.RealClock - Mode.SkipAskedAt < 2.5f)
	{
		Words(FlapTouch::IsOn() ? TEXT("TAP AGAIN TO SKIP") : TEXT("CLICK AGAIN TO SKIP"), FVector2D(Wide - Edge - 48.f, 1080.f - BarHigh * 0.5f), 32.f, UiQuiet, 1.f);
	}
}
