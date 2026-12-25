#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelData.h"
#include "Pieces.generated.h"

class UBoxComponent;
class USphereComponent;
class USprite;

/** A springy number. Used for every squash, stretch and wobble. */
struct FSpring
{
	float Value = 0.f;
	float Speed = 0.f;
	void Step(float DeltaSeconds, float Target, float Stiffness = 260.f, float Damping = 14.f)
	{
		constexpr float MaxStep = 1.f / 120.f; // Small steps keep the spring stable at any frame rate.
		for (float Left = DeltaSeconds; Left > 0.f; Left -= MaxStep)
		{
			const float Dt = FMath::Min(Left, MaxStep);
			Speed += ((Target - Value) * Stiffness - Speed * Damping) * Dt;
			Value += Speed * Dt;
		}
	}
};

enum class EBlockKind : uint8 { Block, Target, King, Barrel };

DECLARE_DELEGATE_ThreeParams(FOnBlockHit, class ABlock*, float /*Damage*/, bool /*bByBird*/);

/** A box of some material. It takes damage from hard knocks. Villains and barrels are blocks too. */
UCLASS()
class ABlock : public AActor
{
	GENERATED_BODY()
public:
	ABlock();
	virtual void Tick(float DeltaSeconds) override;
	/** Rhythm is where its swaying starts. A balloon rider bobs with it, so it comes from the game's own dice. */
	void Setup(const FBlockDef& Def, const FMaterialDef& Material, float Rhythm);

	/** Shows the hit: a white flash and a jolt. */
	void Jolt(float Strength, bool bFlash = true);
	/** Drops the white flash of a hit. */
	void Calm() { Flash = 0.f; }
	void Freeze();
	void Push(const FVector& From, float Strength);
	/** Moves it upright to a new spot with a fresh physics body. A plain teleport can lose the ground contact, and it would sink. */
	void MoveTo(const FVector2D& At);
	/** Pops the balloon and lets the block fall. Safe to call twice. */
	void Drop();
	FVector2D Spot() const { return FVector2D(GetActorLocation().X, GetActorLocation().Z); }
	bool IsVillain() const { return Kind == EBlockKind::Target || Kind == EBlockKind::King; }

	EBlockKind Kind = EBlockKind::Block;
	float Health = 0.f;
	float FullHealth = 0.f;
	float GraceUntil = 0.f;
	bool bScared = false;
	bool bFrozen = false;
	/** True while the helmet is still on. */
	bool bArmored = false;
	/** True while the balloon still holds it. */
	bool bFloating = false;
	FVector2D Size = FVector2D::ZeroVector;
	FMaterialDef Material;
	FOnBlockHit OnHit;
	UPROPERTY() TObjectPtr<UBoxComponent> Body;
	UPROPERTY() TObjectPtr<USprite> Picture;

private:
	UFUNCTION() void HandleHit(UPrimitiveComponent* HitComponent, AActor* Other, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);
	void Hover();
	/** The picture that fits what the villain is feeling now. */
	const TCHAR* Feeling(float Mock);
	float HurtFor = 0.f;
	float LeapFor = 0.f;
	void SwayBalloon();
	UPROPERTY() TObjectPtr<USprite> Helmet;
	UPROPERTY() TObjectPtr<USprite> Balloon;
	FVector Home = FVector::ZeroVector;
	float Bob = 0.f;
	float Flash = 0.f;
	float Clock = 0.f;
	FSpring Squash;
};

enum class EBirdMood : uint8 { Ready, Pulled, Flying, Hurt, Happy };

/** The hero. Physics moves the ball; everything the player sees is posed on top of it. */
UCLASS()
class ABird : public AActor
{
	GENERATED_BODY()
public:
	ABird();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Launch(const FVector2D& Velocity);
	bool Flap();
	void SetVelocity(const FVector2D& Velocity);
	FVector2D Velocity() const;
	FVector2D Spot() const { return FVector2D(GetActorLocation().X, GetActorLocation().Z); }
	void Celebrate() { Mood = EBirdMood::Happy; }
	/** Puts on the worn hat and colours. Null takes them off. */
	void Dress(const FRewardDef* Hat, const FRewardDef* Skin);

	int32 FlapsLeft = 0;
	FVector2D Pull = FVector2D::ZeroVector;
	EBirdMood Mood = EBirdMood::Ready;
	/** Tinted while a power is burning. */
	FLinearColor Aura = FLinearColor::Transparent;
	float PowerTime = 0.f;
	bool bComet = false;
	bool bIce = false;
	/** The worn skin's colour, in degrees around the wheel. A power paints over it. */
	float SkinHue = 0.f;
	/** True after its first knock. */
	bool bKnocked = false;
	/** Called with the contact point, its normal and the speed of the knock. */
	TFunction<void(const FHitResult&, float)> OnKnock;
	UPROPERTY() TObjectPtr<USphereComponent> Body;
	/** Real seconds it has lain still. */
	float Rest = 0.f;

private:
	UFUNCTION() void HandleHit(UPrimitiveComponent* HitComponent, AActor* Other, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);
	UPROPERTY() TObjectPtr<USprite> Picture;
	UPROPERTY() TObjectPtr<USprite> Wing;
	void PoseHat(float DeltaSeconds, const FVector2D& Offset, float Degrees, const FVector2D& Scale);
	UPROPERTY() TObjectPtr<USprite> HatPicture;
	FSpring HatLag;
	FSpring Squash;
	FSpring WingAngle;
	/** Shows the wing picture nearest to the angle and turns it the rest of the way. */
	void PoseWing(const FVector2D& Offset, float Local, const FVector2D& Scale);
	FVector2D LastVelocity = FVector2D::ZeroVector;
	float Facing = 0.f;
	float Clock = 0.f;
	float HurtUntil = 0.f;
	bool bTouched = false;
};
