#include "FlapPlayerController.h"

#include "Components/InputComponent.h"
#include "FlapGameMode.h"
#include "FlapHUD.h"
#include "FlapRules.h"
#include "Kismet/KismetSystemLibrary.h"

AFlapPlayerController::AFlapPlayerController()
{
	bShowMouseCursor = !(PLATFORM_ANDROID || PLATFORM_IOS);
	bAutoManageActiveCameraTarget = false;
}

void AFlapPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
}

void AFlapPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Every binding also runs while paused; each handler decides what is allowed then.
	const auto Bind = [this](const FKey& Key, EInputEvent Event, void (AFlapPlayerController::*Handler)())
	{
		InputComponent->BindKey(Key, Event, this, Handler).bExecuteWhenPaused = true;
	};
	Bind(EKeys::LeftMouseButton, IE_Pressed, &AFlapPlayerController::Press);
	Bind(EKeys::LeftMouseButton, IE_Released, &AFlapPlayerController::Unpress);
	Bind(EKeys::SpaceBar, IE_Pressed, &AFlapPlayerController::Flap);
	Bind(EKeys::R, IE_Pressed, &AFlapPlayerController::Retry);
	Bind(EKeys::Escape, IE_Pressed, &AFlapPlayerController::Back);
	Bind(EKeys::RightMouseButton, IE_Pressed, &AFlapPlayerController::Power);
	Bind(EKeys::E, IE_Pressed, &AFlapPlayerController::Power);
	for (const FKey& Key : { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &AFlapPlayerController::EquipSlot);
	}
	if (FlapTouch::IsOn())
	{
		SetupTouch();
	}
}

AFlapGameMode* AFlapPlayerController::Game() const
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	return Mode && Mode->Stage ? Mode : nullptr; // No stage means the data failed to load.
}

void AFlapPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	AFlapGameMode* Mode = Game();
	PowerAim.bArmed &= Mode && Mode->State == EFlapState::Flying;
	FVector2D Pull;
	if (bDragging && Mode && !Mode->IsPaused() && GetMousePull(Pull))
	{
		Mode->SetPull(Pull);
	}
}

bool AFlapPlayerController::GetMousePull(FVector2D& Out) const
{
	if (FlapTouch::IsOn())
	{
		// Measured on the plane at both ends, so the camera may drift during the pull.
		FVector2D Down, Now;
		if (!PixelToPlane(PullFrom, Down) || !PixelToPlane(PullTo, Now))
		{
			return false;
		}
		Out = FlapTouch::PullFor(Down, Now);
		return true;
	}
	FVector Location, Direction;
	const AFlapGameMode* Mode = Game();
	if (!Mode || !DeprojectMousePositionToWorld(Location, Direction) || FMath::IsNearlyZero(Direction.Y))
	{
		return false;
	}
	const FVector OnPlane = Location - Direction * (Location.Y / Direction.Y); // Where the mouse ray meets the play plane.
	Out = FVector2D(OnPlane.X, OnPlane.Z) - Mode->SlingSpot();
	return true;
}

void AFlapPlayerController::FlushPressedKeys()
{
	// Losing window focus fakes a mouse release. Cancel the pull so it cannot launch the bird.
	AFlapGameMode* Mode = bDragging ? Game() : nullptr;
	bDragging = false;
	if (Mode)
	{
		Mode->SetPull(FVector2D::ZeroVector);
	}
	Super::FlushPressedKeys();
}

void AFlapPlayerController::Press()
{
	AFlapGameMode* Mode = Game();
	AFlapHUD* Hud = Cast<AFlapHUD>(GetHUD());
	if (!Mode || !Hud || Hud->Click() || Mode->IsPaused())
	{
		return;
	}
	FVector2D Pull;
	switch (Mode->State)
	{
	case EFlapState::Story: Mode->SkipStory(); break;
	case EFlapState::Intro: Mode->SkipIntro(); break;
	case EFlapState::Aiming: bDragging = GetMousePull(Pull) && Pull.Size() < FlapRules::GrabRadius; break;
	case EFlapState::Flying: Mode->Flap(); break;
	case EFlapState::Won: Hud->SkipResult(); break;
	default: break; // Menus only react to their buttons.
	}
}

void AFlapPlayerController::Unpress()
{
	AFlapGameMode* Mode = Game();
	if (bDragging && Mode && !Mode->IsPaused())
	{
		Mode->Release();
	}
	bDragging = false;
}

void AFlapPlayerController::Flap()
{
	AFlapGameMode* Mode = Game();
	if (Mode && Mode->State == EFlapState::Story)
	{
		Mode->SkipStory();
	}
	else if (Mode && !Mode->IsPaused())
	{
		Mode->Flap();
	}
}

void AFlapPlayerController::Power()
{
	AFlapGameMode* Mode = Game();
	if (Mode && !Mode->IsPaused())
	{
		FVector2D Pointer = FVector2D::ZeroVector;
		GetMousePull(Pointer); // Measured from the sling.
		Mode->UsePower(Mode->SlingSpot() + Pointer);
	}
}

void AFlapPlayerController::EquipSlot(FKey Key)
{
	AFlapGameMode* Mode = Game();
	if (!Mode || Mode->IsPaused())
	{
		return;
	}
	// Keys 1 to 4 pick among the powers only.
	int32 Slot = Key == EKeys::One ? 0 : Key == EKeys::Two ? 1 : Key == EKeys::Three ? 2 : 3;
	if (Mode->State == EFlapState::Draft)
	{
		Mode->TakeCard(Slot);
		return;
	}
	for (const FRewardDef& Reward : Mode->Data().Rewards)
	{
		if (Reward.Kind == TEXT("power") && Slot-- == 0)
		{
			Mode->Equip(Reward.Id);
			return;
		}
	}
}

void AFlapPlayerController::Retry()
{
	bDragging = false;
	AFlapGameMode* Mode = Game();
	if (Mode && Mode->IsPlaying())
	{
		Mode->SetPaused(false);
		Mode->Retry();
	}
}

void AFlapPlayerController::Back()
{
	AFlapGameMode* Mode = Game();
	if (Mode && bDragging)
	{
		Mode->SetPull(FVector2D::ZeroVector); // Pausing drops the pull.
	}
	bDragging = false;
	if (Mode && Mode->State == EFlapState::Story)
	{
		Mode->EndStory();
		return;
	}
	if (Mode && Mode->Run.bOn && (Mode->State == EFlapState::Won || Mode->State == EFlapState::Draft))
	{
		return; // One key must not throw a whole run away.
	}
	if (Mode && Mode->IsPlaying() && Mode->State != EFlapState::Won)
	{
		Mode->SetPaused(!Mode->IsPaused());
	}
	else if (Mode && (Mode->State == EFlapState::Won || Mode->State == EFlapState::Locker))
	{
		if (Mode->State == EFlapState::Won)
		{
			Mode->LeaveLevel(true);
		}
		else
		{
			Mode->ShowMap();
		}
	}
	else if (Mode && Mode->State == EFlapState::Map)
	{
		Mode->ShowTitle();
	}
	else
	{
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
	}
}
