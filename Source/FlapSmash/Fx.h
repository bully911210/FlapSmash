#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Fx.generated.h"

class UInstancedStaticMeshComponent;

/** The pictures particles are made of. Glowing ones add light; the rest paint over. Core is a dot in front of the glow, for the dark inside of a black hole. Shade is soft shadow behind things, Contact is shadow on the ground. Boom is painted fire, frame by frame. */
enum class EFx : uint8 { Glow, Spark, Ring, Star, Ray, Wind, Smoke, Shard, Dot, Core, Feather, Shade, Contact, Boom, Burst, Flame, Count };

struct FParticle
{
	FVector2D Position = FVector2D::ZeroVector;
	FVector2D Velocity = FVector2D::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	float Life = 0.5f;
	float StartSize = 40.f;
	float EndSize = 0.f;
	float Angle = 0.f;
	float Spin = 0.f;
	float Gravity = 0.f;
	float Drag = 0.f;
	/** Above 0 the particle points along its path and stretches with speed. */
	float Streak = 0.f;
	/** Fades in over this part of its life. */
	float FadeIn = 0.f;
	float Aspect = 1.f;
	bool bBounce = false;
	float Age = 0.f;
};

/** Every particle in the game, drawn in one batch per picture. */
UCLASS()
class AFx : public AActor
{
	GENERATED_BODY()
public:
	AFx();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Emit(EFx Kind, const FParticle& Particle);
	/** Drawn for this frame only. */
	void Draw(EFx Kind, const FVector2D& Position, float Size, const FLinearColor& Color, float Angle = 0.f, float Aspect = 1.f);
	void Clear();
	/** Throws light on every painting near a spot. With no life it lasts one frame, for things that burn. */
	void Shine(const FVector2D& At, float Radius, const FLinearColor& Color, float Life = 0.f);
	/** When the last explosion went off. A second one right after it is dimmer, so stacked light never burns out to white. */
	float LastBoom = -1.f;
	/** Colour of the air, so smoke belongs to its world. */
	FLinearColor Haze = FLinearColor::White;


	/** Recipes. Power is about 1 for a normal hit. */
	void Impact(const FVector2D& At, const FVector2D& Direction, const FLinearColor& Color, float Power);
	void Shatter(const FVector2D& At, const FVector2D& Size, const FVector2D& Push, const FLinearColor& Color);
	void Explosion(const FVector2D& At, float Radius, const FLinearColor& Color);
	void Puff(const FVector2D& At, const FLinearColor& Color, int32 Count, float Speed, float Size);
	void Sparkle(const FVector2D& At, const FLinearColor& Color, int32 Count, float Speed);
	void Feathers(const FVector2D& At, int32 Count, float Speed);

private:
	struct FBatch
	{
		TArray<FParticle> Live;
		TArray<FParticle> Once;
		int32 Capacity = 0;
	};
	struct FShine
	{
		FVector2D At = FVector2D::ZeroVector;
		float Radius = 1.f;
		FLinearColor Color = FLinearColor::Black;
		float Life = 0.f;
		float Age = 0.f;
		float Power() const { return Life > 0.f ? FMath::Square(1.f - FMath::Min(Age / Life, 1.f)) : 1.f; }
		float Weight() const { return Power() * Radius * Color.GetMax(); }
	};
	void Render(int32 Kind);
	void RenderShine(float DeltaSeconds);

	TArray<FShine> Shines;

	FBatch Batches[int32(EFx::Count)];
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
};
