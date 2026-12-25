#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelData.h"
#include "Pieces.h"
#include "Gadgets.generated.h"

class USprite;

/** A springy pad that throws the bird up. It has no collision; the game mode checks the distance. */
UCLASS()
class APad : public AActor
{
	GENERATED_BODY()
public:
	APad();
	virtual void Tick(float DeltaSeconds) override;
	/** Also places the actor. */
	void Setup(const FPadDef& Def, const FLookDef& Look);
	void Bounce();

private:
	void PosePad();
	UPROPERTY() TObjectPtr<USprite> Picture;
	FSpring Squash;
	float Clock = 0.f;
	float Sole = 0.f;
};

/** Two ovals: fly into the first, come out of the second. */
UCLASS()
class APortal : public AActor
{
	GENERATED_BODY()
public:
	APortal();
	virtual void Tick(float DeltaSeconds) override;
	/** Also places the actor. */
	void Setup(const FPortalDef& Def);
	/** Pops one end: 0 is the entry, 1 the exit. */
	void Flash(int32 End);

private:
	void PoseEnd(int32 End);
	UPROPERTY() TArray<TObjectPtr<USprite>> Ovals;
	FSpring Pop[2];
	float Glare[2] = { 0.f, 0.f };
	FVector2D Exit = FVector2D::ZeroVector;
	float Clock = 0.f;
};
