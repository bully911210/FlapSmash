#pragma once

#include "CoreMinimal.h"
#include "Fx.h"
#include "GameFramework/Actor.h"
#include "LevelData.h"
#include "Stage.generated.h"

class ACameraActor;
class UBoxComponent;
class UMaterialInstanceDynamic;
class USprite;

/** Two pillars with a gap. Some slide up and down. */
UCLASS()
class AGate : public AActor
{
	GENERATED_BODY()
public:
	AGate();
	virtual void Tick(float DeltaSeconds) override;
	void Setup(const FGateDef& InDef, const FString& World, const FLookDef& Look = FLookDef());

private:
	UBoxComponent* AddPillar(const FString& World, const FLookDef& Look, float FromZ, float ToZ, bool bHanging);
	FGateDef Def;
	float Clock = 0.f;
};

/** Everything around the action: painted layers, drifting air, light, the slingshot and the camera. */
UCLASS()
class AStage : public AActor
{
	GENERATED_BODY()
public:
	AStage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Repaints the set for a level. */
	void Dress(const FLevelDef& Level, const FWorldDef& World);
	/** The camera glides to frame this many cm across, centred here. */
	/** True when a box fits inside the view the camera is moving to, on the widest usual screen (16:9). */
	bool Shows(const FVector2D& At, const FVector2D& Half) const;
	/** Where a place in the level will be on a screen of this shape (height over width), from 0 to 1, once the camera has arrived. */
	FVector2D OnScreen(const FVector2D& At, float Shape) const;
	FString ViewText() const { return FString::Printf(TEXT("view %.0f, %.0f wide %.0f"), WantedCentre.X, WantedCentre.Y, WantedWidth); }
	void Frame(const FVector2D& Centre, float Width, float Speed = 3.f, bool bJump = false);
	/** Shakes the camera, from 0 to 1. */
	void Shake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }
	/** Sends a ripple through the picture. */
	void Shock(const FVector2D& At, float Strength);
	void DrawSling(const FVector2D& Rest, const FVector2D& Bird, bool bLoaded);

	UPROPERTY() TObjectPtr<AFx> Fx;
	float RealDelta = 0.f;

private:
	USprite* Paint(const FString& Name, const FVector2D& At, float Depth, const FVector2D& Size, int32 DrawOrder, float Mirror = 1.f, float Turn = 0.f);
	/** Paints a backdrop with a mirrored copy on both sides, because wide phone screens see past its edges. */
	void PaintWide(const FString& Name, const FVector2D& At, float Depth, const FVector2D& Size, int32 DrawOrder, float Mirror, float Turn, TFunctionRef<void(USprite&)> Finish);
	void DrawAir(float DeltaSeconds);
	/** Soft shadow behind and under everything that moves, so it stands on the ground and apart from the painting. */
	void DrawShade();
	void DrawMist();
	void DrawWind(float DeltaSeconds);
	void UpdateCamera(float DeltaSeconds);

	struct FTurning { TWeakObjectPtr<USprite> Sprite; FVector2D At; float Speed; float Mirror; };
	UPROPERTY() TArray<TObjectPtr<USprite>> Set;
	UPROPERTY() TArray<TObjectPtr<USprite>> Sling;
	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Lens;
	struct FMist { TWeakObjectPtr<USprite> Sprite; FVector2D At; float Drift; };
	TArray<FMist> Mist;
	TArray<FTurning> Turning;
	TArray<FWindDef> Winds;
	FWorldDef World;
	FVector2D Centre = FVector2D(1000.f, 700.f);
	FVector2D WantedCentre = Centre;
	FVector2D ShockAt = FVector2D::ZeroVector;
	float Width = 3000.f;
	float WantedWidth = 3000.f;
	float Glide = 3.f;
	float Trauma = 0.f;
	float ShockAge = 10.f;
	float ShockStrength = 0.f;
	float Clock = 0.f;
	float AirDue = 0.f;
	float WindDue = 0.f;
};
