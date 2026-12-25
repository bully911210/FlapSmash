// What a phone shows differently: big power buttons under the right thumb, and room for the notch.
#include "FlapHUD.h"

#include "Engine/Canvas.h"
#include "FlapGameMode.h"
#include "FlapPlayerController.h"
#include "FlapTouch.h"
#include "GenericPlatform/GenericApplication.h"

void AFlapHUD::ReadSafeArea()
{
	// A phone can report its notch late and moves it when turned around, and the engine's stored copy misses both. So ask again now and then.
	const double Now = FPlatformTime::Seconds();
	if (Now - EdgeReadAt > 1.0)
	{
		EdgeReadAt = Now;
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		// The same on both sides, so the screen stays centred whichever way the phone is turned.
		EdgePixels = float(FMath::Max(Metrics.TitleSafePaddingSize.X, Metrics.TitleSafePaddingSize.Z));
	}
	Edge = EdgePixels / Scale;
#if !PLATFORM_ANDROID && !PLATFORM_IOS
	FParse::Value(FCommandLine::Get(), TEXT("Notch="), Edge); // Layout units, to try a notch on a PC.
#endif
}

bool AFlapHUD::Tap(const FVector2D& Pixel)
{
	Mouse = Pixel / Scale;
	TArray<FBox2D> Areas;
	for (const FButton& B : Buttons)
	{
		Areas.Add(B.Area);
	}
	const int32 Hit = FlapTouch::Pick(Areas, Mouse);
	return Hit != INDEX_NONE && ClickAt(Areas[Hit].IsInside(Mouse) ? Mouse : Areas[Hit].GetCenter());
}

void AFlapHUD::DrawTouchPowers(AFlapGameMode& Mode)
{
	const TArray<FString> InHand = Mode.PowersNow();
	const AFlapPlayerController* Player = Cast<AFlapPlayerController>(PlayerOwner);
	const bool bFlying = Mode.State == EFlapState::Flying;
	const bool bArmed = Player && Player->IsPowerArmed();
	// They cannot fire before launch, so until then they are small and stay above the slingshot.
	const float Large = bFlying ? 190.f : 116.f, Small = 116.f, Gap = bFlying ? 18.f : 8.f;
	const float From = Edge + 40.f;
	float Y = bFlying ? 1040.f : 712.f;
	// A column behind the slingshot, where no enemy ever stands: one thumb flaps, the other fires. The others are only offered before launch, when they can still be swapped.
	for (const bool bWorn : { true, false })
	{
		for (const FRewardDef& Reward : Mode.Data().Rewards)
		{
			if (Reward.Kind != TEXT("power") || InHand.Contains(Reward.Power) != bWorn || (!bWorn && (bFlying || Mode.Run.bOn || !Mode.Owns(Reward.Id))))
			{
				continue;
			}
			const float Size = (bWorn ? Large : Small) * (bWorn && bArmed ? 1.1f + 0.05f * FMath::Sin(Clock * 12.f) : 1.f);
			const float Slot = bWorn ? Large : Small;
			DrawPowerIcon(Mode, Reward, FVector2D(From + Slot * 0.5f, Y - Slot * 0.5f), Size, bWorn);
			Y -= Slot + Gap;
		}
	}
	if (!bFlying || !Mode.bPowerReady)
	{
		return;
	}
	const int32 Left = Mode.PowerUsesLeft();
	const FString Say = !bArmed ? FString(TEXT("TAP FOR POWER")) : Left > 1 ? FString::Printf(TEXT("TAP A TARGET! %d LEFT"), Left) : FString(TEXT("TAP A TARGET!"));
	Words(Say, FVector2D(Wide * 0.5f, HintLine), bArmed ? 46.f : 38.f, UiGold, 0.5f, 4.f); // Under the top line, above every enemy.
}
