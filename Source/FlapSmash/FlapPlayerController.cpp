#include "FlapPlayerController.h"

#include "Components/InputComponent.h"
#include "FlapGameMode.h"
#include "FlapHUD.h"
#include "FlapRules.h"
#include "Kismet/KismetSystemLibrary.h"

AFlapPlayerController::AFlapPlayerController()
{
	bShowMouseCursor = true;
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
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AFlapPlayerController::Press);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AFlapPlayerController::Unpress);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AFlapPlayerController::Flap);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AFlapPlayerController::Retry);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AFlapPlayerController::Back);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AFlapPlayerController::Power);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AFlapPlayerController::Power);
	for (const FKey& Key : { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &AFlapPlayerController::EquipSlot);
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
	FVector2D Pull;
	if (bDragging && Mode && GetMousePull(Pull))
	{
		Mode->SetPull(Pull);
	}
}

bool AFlapPlayerController::GetMousePull(FVector2D& Out) const
{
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
	if (!Mode || (Hud && Hud->Click()))
	{
		return;
	}
	FVector2D Pull;
	switch (Mode->State)
	{
	case EFlapState::Intro: Mode->SkipIntro(); break;
	case EFlapState::Aiming: bDragging = GetMousePull(Pull) && Pull.Size() < FlapRules::GrabRadius; break;
	case EFlapState::Flying: Mode->Flap(); break;
	default: break; // Menus and results only react to their buttons.
	}
}

void AFlapPlayerController::Unpress()
{
	AFlapGameMode* Mode = Game();
	if (bDragging && Mode)
	{
		Mode->Release();
	}
	bDragging = false;
}

void AFlapPlayerController::Flap()
{
	if (AFlapGameMode* Mode = Game())
	{
		Mode->Flap();
	}
}

void AFlapPlayerController::Power()
{
	if (AFlapGameMode* Mode = Game())
	{
		FVector2D Pointer = FVector2D::ZeroVector;
		GetMousePull(Pointer); // Measured from the sling.
		Mode->UsePower(Mode->SlingSpot() + Pointer);
	}
}

void AFlapPlayerController::EquipSlot(FKey Key)
{
	AFlapGameMode* Mode = Game();
	const int32 Slot = Key == EKeys::One ? 0 : Key == EKeys::Two ? 1 : Key == EKeys::Three ? 2 : 3;
	if (Mode && Mode->Data().Rewards.IsValidIndex(Slot))
	{
		Mode->Equip(Mode->Data().Rewards[Slot].Id);
	}
}

void AFlapPlayerController::Retry()
{
	bDragging = false;
	AFlapGameMode* Mode = Game();
	if (Mode && Mode->IsPlaying())
	{
		Mode->Retry();
	}
}

void AFlapPlayerController::Back()
{
	bDragging = false;
	AFlapGameMode* Mode = Game();
	if (Mode && Mode->IsPlaying())
	{
		Mode->ShowMap();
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
