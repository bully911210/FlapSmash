// Playing with fingers: drag anywhere to pull the bird, tap to flap, tap the power and then its target.
#include "FlapPlayerController.h"

#include "Async/Async.h"
#include "Components/InputComponent.h"
#include "FlapGameMode.h"
#include "FlapHUD.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CoreDelegates.h"

void AFlapPlayerController::SetupTouch()
{
	InputComponent->BindTouch(IE_Pressed, this, &AFlapPlayerController::TouchDown).bExecuteWhenPaused = true;
	InputComponent->BindTouch(IE_Repeat, this, &AFlapPlayerController::TouchMove).bExecuteWhenPaused = true;
	InputComponent->BindTouch(IE_Released, this, &AFlapPlayerController::TouchUp).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Android_Back, IE_Pressed, this, &AFlapPlayerController::Back).bExecuteWhenPaused = true;
#if !PLATFORM_ANDROID && !PLATFORM_IOS
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetGameIsFakingTouchEvents(true); // With -Touch, the mouse is the finger.
	}
#endif
	// A call or a switch to another app can arrive on another thread.
	TWeakObjectPtr<AFlapPlayerController> Weak(this);
	const auto OnLeave = [Weak]()
		{
			const auto Leave = [Weak]() { if (AFlapPlayerController* Me = Weak.Get()) { Me->LeaveApp(); } };
			if (IsInGameThread())
			{
				Leave();
			}
			else
			{
				AsyncTask(ENamedThreads::GameThread, Leave);
			}
		};
	LeaveHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddLambda(OnLeave);
#if PLATFORM_ANDROID || PLATFORM_IOS
	CoverHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddLambda(OnLeave); // Notifications or a system window on top.
#endif
}

void AFlapPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(LeaveHandle);
	FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(CoverHandle);
	Super::EndPlay(Reason);
}

void AFlapPlayerController::DropPull()
{
	AFlapGameMode* Mode = bDragging ? Game() : nullptr;
	bDragging = false;
	if (Mode)
	{
		Mode->SetPull(FVector2D::ZeroVector);
	}
}

void AFlapPlayerController::LeaveApp()
{
	DropPull();
	PowerAim.bArmed = false;
	if (AFlapGameMode* Mode = Game())
	{
		Mode->SetPaused(true); // Does nothing in the menus.
	}
}

bool AFlapPlayerController::PixelToPlane(const FVector2D& Pixel, FVector2D& Out) const
{
	FVector Location, Direction;
	if (!DeprojectScreenPositionToWorld(Pixel.X, Pixel.Y, Location, Direction) || FMath::IsNearlyZero(Direction.Y))
	{
		return false;
	}
	const FVector OnPlane = Location - Direction * (Location.Y / Direction.Y);
	Out = FVector2D(OnPlane.X, OnPlane.Z);
	return true;
}

void AFlapPlayerController::ArmPower()
{
	const AFlapGameMode* Mode = Game();
	PowerAim.Toggle(Mode && Mode->State == EFlapState::Flying && Mode->bPowerReady);
}

void AFlapPlayerController::TouchDown(ETouchIndex::Type Finger, FVector At)
{
	AFlapGameMode* Mode = Game();
	AFlapHUD* Hud = Cast<AFlapHUD>(GetHUD());
	const FVector2D Pixel(At.X, At.Y);
	if (!Mode || !Hud)
	{
		return;
	}
	// Buttons work for any finger, also while another one pulls.
	const bool bButton = Hud->Tap(Pixel);
	if (bButton || Mode->IsPaused())
	{
		if (Mode->IsPaused() || Mode->State != EFlapState::Aiming)
		{
			DropPull();
		}
		return;
	}
	const float Scale = Hud->PixelScale();
	if (bDragging && !FlapTouch::IsResting(PullFrom / Scale, PullTo / Scale))
	{
		return; // One finger is already aiming.
	}
	switch (Mode->State)
	{
	case EFlapState::Story: Mode->SkipStory(); break;
	case EFlapState::Intro: Mode->SkipIntro(); break;
	case EFlapState::Won: Hud->SkipResult(); break;
	case EFlapState::Aiming:
		// Anywhere will do, so the thumb never has to cover the bird.
		if (!FlapTouch::CanPullFrom(Pixel / Scale, Hud->ScreenWidth()))
		{
			break;
		}
		bDragging = true;
		PullFinger = Finger;
		PullFrom = PullTo = Pixel;
		break;
	case EFlapState::Flying: TapInFlight(Pixel); break;
	default: break; // Menus only react to their buttons.
	}
}

void AFlapPlayerController::TapInFlight(const FVector2D& Pixel)
{
	AFlapGameMode* Mode = Game();
	FVector2D Target;
	if (PowerAim.TapFires(Mode->bPowerReady) && PixelToPlane(Pixel, Target))
	{
		Mode->UsePower(Target);
		PowerAim.bArmed = Mode->bPowerReady; // Thunder Dash strikes again with every tap.
		return;
	}
	Mode->Flap();
}

void AFlapPlayerController::TouchMove(ETouchIndex::Type Finger, FVector At)
{
	if (bDragging && Finger == PullFinger)
	{
		PullTo = FVector2D(At.X, At.Y);
	}
}

void AFlapPlayerController::TouchUp(ETouchIndex::Type Finger, FVector At)
{
	if (AFlapHUD* Hud = Cast<AFlapHUD>(GetHUD()))
	{
		Hud->LiftFinger();
	}
	if (bDragging && Finger == PullFinger)
	{
		Unpress(); // The last move already set the pull. A lifting thumb rolls, so its final spot is not used.
	}
}
