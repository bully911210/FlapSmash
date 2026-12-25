#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "FlapPlayerController.generated.h"

/** Mouse and keyboard only. All the rules live in the game mode. */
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

private:
	void Press();
	void Unpress();
	void Flap();
	void Retry();
	void Power();
	void Back();
	void EquipSlot(FKey Key);
	class AFlapGameMode* Game() const;
	/** The mouse position relative to the sling. */
	bool GetMousePull(FVector2D& Out) const;

	bool bDragging = false;
};
