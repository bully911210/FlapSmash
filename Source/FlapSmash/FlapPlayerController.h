#pragma once

#include "CoreMinimal.h"
#include "FlapTouch.h"
#include "GameFramework/PlayerController.h"
#include "FlapPlayerController.generated.h"

/** Mouse and keyboard, or fingers on a phone. All the rules live in the game mode. */
UCLASS()
class AFlapPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AFlapPlayerController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void FlushPressedKeys() override;
	/** No joysticks on the glass: they would sit over the game and take its taps. */
	virtual void CreateTouchInterface() override {}
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** On a phone, a tap on the lit power icon makes the next tap fire it. */
	void ArmPower();
	bool IsPowerArmed() const { return PowerAim.bArmed; }

private:
	void Press();
	void Unpress();
	void Flap();
	void Retry();
	void Power();
	void Back();
	void EquipSlot(FKey Key);
	// Fingers live in FlapPlayerControllerTouch.cpp.
	void SetupTouch();
	void TouchDown(ETouchIndex::Type Finger, FVector At);
	void TouchMove(ETouchIndex::Type Finger, FVector At);
	void TouchUp(ETouchIndex::Type Finger, FVector At);
	void TapInFlight(const FVector2D& Pixel);
	void DropPull();
	void LeaveApp();
	bool PixelToPlane(const FVector2D& Pixel, FVector2D& Out) const;
	class AFlapGameMode* Game() const;
	/** The mouse position relative to the sling. */
	bool GetMousePull(FVector2D& Out) const;

	bool bDragging = false;
	FlapTouch::FPowerAim PowerAim;
	/** The finger that pulls the bird, and where on the screen it went down and is now. */
	ETouchIndex::Type PullFinger = ETouchIndex::Touch1;
	FVector2D PullFrom = FVector2D::ZeroVector;
	FVector2D PullTo = FVector2D::ZeroVector;
	FDelegateHandle LeaveHandle;
	FDelegateHandle CoverHandle;
};
