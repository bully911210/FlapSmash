#include "Fx.h"

#include "Art.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	const TCHAR* const Pictures[] = { TEXT("fx_glow"), TEXT("fx_spark"), TEXT("fx_ring"), TEXT("fx_star"), TEXT("fx_ray"), TEXT("fx_wind"),
		TEXT("fx_smoke"), TEXT("fx_shard"), TEXT("fx_dot"), TEXT("fx_dot"), TEXT("feather"), TEXT("fx_glow"), TEXT("fx_glow"), TEXT("fx_boom"), TEXT("fx_burst"), TEXT("fx_flame") };
	/** Painted animations: how many frames lie across and down on the picture. */
	FIntPoint Frames(int32 Kind) { return Kind == int32(EFx::Boom) ? FIntPoint(4, 2) : Kind == int32(EFx::Smoke) ? FIntPoint(2, 2) : FIntPoint(1, 1); }
	bool IsLight(int32 Kind) { return Kind < int32(EFx::Smoke) || Kind == int32(EFx::Burst) || Kind == int32(EFx::Flame); }
	int32 SortOf(int32 Kind)
	{
		switch (EFx(Kind))
		{
			case EFx::Shade: return Layer::Behind + 5;
			case EFx::Contact: return Layer::Ground + 1;
			case EFx::Core: return Layer::Glow + 1;
			case EFx::Ring: return Layer::Glow + 2;
			case EFx::Dot: return Layer::Bird - 1; // Trails stay behind the bird.
			case EFx::Smoke: return Layer::Smoke;
			case EFx::Boom: return Layer::Smoke + 2;
			default: return IsLight(Kind) ? Layer::Glow : Layer::Smoke + 1;
		}
	}
	constexpr int32 MaxPerKind = 700;
	constexpr int32 GrowBy = 64;
	constexpr int32 Floats = 5; // Colour, opacity, and the frame of a painted animation.
	const FQuat FaceCamera = FRotationMatrix::MakeFromXZ(FVector::XAxisVector, FVector::YAxisVector).ToQuat();

	FVector2D Around(float Speed) { const float A = FMath::FRandRange(0.f, UE_TWO_PI); return FVector2D(FMath::Cos(A), FMath::Sin(A)) * Speed; }
	float Vary(float Value, float By = 0.4f) { return Value * FMath::FRandRange(1.f - By, 1.f + By); }
	FLinearColor Light(const FLinearColor& Color, float Strength) { return FLinearColor(Color.R * Strength, Color.G * Strength, Color.B * Strength, Color.A); }
}

AFx::AFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // After everything that asks for effects this frame.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AFx::BeginPlay()
{
	Super::BeginPlay();
	UArt& Art = UArt::Get(this);
	for (int32 Kind = 0; Kind < int32(EFx::Count); ++Kind)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetStaticMesh(Art.Plane);
		Mesh->SetNumCustomDataFloats(Floats);
		Mesh->SetTranslucentSortPriority(SortOf(Kind));
		const FIntPoint Book = Frames(Kind);
		const bool bBook = Book.X * Book.Y > 1;
		if (UMaterialInstanceDynamic* Paint = Mesh->CreateDynamicMaterialInstance(0, IsLight(Kind) ? Art.AddMaterial : bBook ? Art.BookMaterial : Art.BlendMaterial))
		{
			Paint->SetScalarParameterValue(TEXT("Across"), Book.X);
			Paint->SetScalarParameterValue(TEXT("Down"), Book.Y);
			Paint->SetScalarParameterValue(TEXT("Fire"), Kind == int32(EFx::Boom) ? 1.f : 0.f);
			Paint->SetTextureParameterValue(TEXT("Tex"), Art.Texture(Pictures[Kind]));
		}
		Mesh->SetupAttachment(RootComponent);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
}

void AFx::Emit(EFx Kind, const FParticle& Particle)
{
	TArray<FParticle>& Live = Batches[int32(Kind)].Live;
	if (Live.Num() < MaxPerKind)
	{
		Live.Add(Particle);
	}
}

void AFx::Draw(EFx Kind, const FVector2D& Position, float Size, const FLinearColor& Color, float Angle, float Aspect)
{
	FParticle P;
	P.Position = Position;
	P.StartSize = P.EndSize = Size;
	P.Color = Color;
	P.Angle = Angle;
	P.Aspect = Aspect;
	Batches[int32(Kind)].Once.Add(P);
}

void AFx::Shine(const FVector2D& At, float Radius, const FLinearColor& Color, float Life)
{
	FShine& New = Shines.AddDefaulted_GetRef();
	New.At = At;
	New.Radius = FMath::Max(Radius, 1.f);
	New.Color = Color;
	New.Life = Life;
}

/** The materials know two lights. The strongest two win. */
void AFx::RenderShine(float DeltaSeconds)
{
	constexpr int32 Slots = 2;
	static const FName Places[Slots] = { TEXT("PlaceA"), TEXT("PlaceB") }, Colors[Slots] = { TEXT("ColorA"), TEXT("ColorB") };
	UMaterialParameterCollection* Collection = UArt::Get(this).Lights;
	UMaterialParameterCollectionInstance* Live = Collection ? GetWorld()->GetParameterCollectionInstance(Collection) : nullptr;
	if (!Live)
	{
		Shines.Reset();
		return;
	}
	Shines.Sort([](const FShine& A, const FShine& B) { return A.Weight() > B.Weight(); });
	for (int32 i = 0; i < Slots; ++i)
	{
		const FShine Light = Shines.IsValidIndex(i) ? Shines[i] : FShine();
		Live->SetVectorParameterValue(Places[i], FLinearColor(Light.At.X, Light.At.Y, Light.Radius, 0.f));
		Live->SetVectorParameterValue(Colors[i], Light.Color * Light.Power());
	}
	for (FShine& Light : Shines)
	{
		Light.Age += DeltaSeconds;
	}
	Shines.RemoveAll([](const FShine& Light) { return Light.Age >= Light.Life; });
}

void AFx::Clear()
{
	Shines.Reset();
	for (FBatch& Batch : Batches)
	{
		Batch.Live.Reset();
		Batch.Once.Reset();
	}
}

void AFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RenderShine(DeltaSeconds);
	for (int32 Kind = 0; Kind < int32(EFx::Count); ++Kind)
	{
		for (FParticle& P : Batches[Kind].Live)
		{
			P.Age += DeltaSeconds;
			P.Velocity *= FMath::Exp(-P.Drag * DeltaSeconds);
			P.Velocity.Y -= P.Gravity * DeltaSeconds;
			P.Position += P.Velocity * DeltaSeconds;
			P.Angle += P.Spin * DeltaSeconds;
			if (P.bBounce && P.Position.Y < P.StartSize * 0.3f && P.Velocity.Y < 0.f)
			{
				P.Position.Y = P.StartSize * 0.3f;
				P.Velocity *= FVector2D(0.6f, -0.42f);
				P.Spin *= 0.5f;
			}
		}
		Batches[Kind].Live.RemoveAllSwap([](const FParticle& P) { return P.Age >= P.Life; }, EAllowShrinking::No);
		Render(Kind);
	}
}

void AFx::Render(int32 Kind)
{
	FBatch& Batch = Batches[Kind];
	const int32 Wanted = Batch.Live.Num() + Batch.Once.Num();
	if (Wanted == 0 && Batch.Capacity == 0)
	{
		return;
	}
	UInstancedStaticMeshComponent* Mesh = Meshes[Kind];
	if (Wanted > Batch.Capacity)
	{
		TArray<FTransform> More;
		More.Init(FTransform::Identity, FMath::DivideAndRoundUp(Wanted - Batch.Capacity, GrowBy) * GrowBy);
		Mesh->AddInstances(More, false);
		Batch.Capacity += More.Num();
	}
	TArray<FTransform> Places;
	TArray<float> Colors;
	// Spare instances wait, invisible, in the middle of the world.
	Places.Init(FTransform(FaceCamera, FVector::ZeroVector, FVector(0.0001f)), Batch.Capacity);
	Colors.SetNumZeroed(Batch.Capacity * Floats);
	int32 Index = 0;
	const float LastFrame = float(Frames(Kind).X * Frames(Kind).Y) - 1.f;
	for (const TArray<FParticle>* List : { &Batch.Live, &Batch.Once })
	{
		for (const FParticle& P : *List)
		{
			const float T = FMath::Clamp(P.Age / P.Life, 0.f, 1.f);
			const float Eased = 1.f - FMath::Square(1.f - T);
			const float Size = FMath::Lerp(P.StartSize, P.EndSize, Eased) / 100.f;
			const float Speed = float(P.Velocity.Size());
			const float Angle = P.Streak > 0.f ? FMath::RadiansToDegrees(FMath::Atan2(P.Velocity.Y, P.Velocity.X)) : P.Angle;
			const float Length = P.Streak > 0.f ? 1.f + Speed * P.Streak : P.Aspect;
			Places[Index] = FTransform(FRotator(Angle, 0.f, 0.f).Quaternion() * FaceCamera, FVector(P.Position.X, 5.f, P.Position.Y), FVector(Size * Length, Size, 1.f));
			const float Fade = (P.FadeIn > 0.f ? FMath::Min(T / P.FadeIn, 1.f) : 1.f) * FMath::Min((1.f - T) * 2.5f, 1.f);
			const float Values[Floats] = { P.Color.R, P.Color.G, P.Color.B, P.Color.A * (P.Age > 0.f || List == &Batch.Once ? Fade : 0.f), T * LastFrame };
			FMemory::Memcpy(&Colors[Index * Floats], Values, sizeof(Values));
			++Index;
		}
	}
	Batch.Once.Reset();
	Mesh->BatchUpdateInstancesTransforms(0, Places, true, false, true);
	Mesh->SetCustomData(0, Batch.Capacity - 1, Colors, true);
}

void AFx::Impact(const FVector2D& At, const FVector2D& Direction, const FLinearColor& Color, float Power)
{
	FParticle Flash;
	Flash.Position = At;
	Flash.Life = 0.16f;
	Flash.StartSize = 200.f * Power;
	Flash.EndSize = 340.f * Power;
	Flash.Color = FLinearColor(0.7f, 0.5f, 0.28f, 0.4f);
	Emit(EFx::Glow, Flash);
	Flash.Life = 0.22f;
	Flash.Angle = FMath::FRandRange(0.f, 90.f);
	Flash.StartSize = 110.f * Power;
	Flash.EndSize = 330.f * Power;
	Flash.Color = Light(FMath::Lerp(Color, FLinearColor(1.f, .7f, .3f), 0.55f), 0.8f);
	Emit(EFx::Burst, Flash);

	FParticle Ring;
	Ring.Position = At;
	Ring.Life = 0.34f;
	Ring.StartSize = 60.f;
	Ring.EndSize = 420.f * Power;
	Ring.Color = FLinearColor(1.4f, 1.3f, 1.1f, 0.65f);
	Emit(EFx::Ring, Ring);

	for (int32 i = 0; i < int32(16 * Power); ++i)
	{
		FParticle Spark;
		Spark.Position = At;
		Spark.Velocity = Around(Vary(780.f * Power, 0.7f)) - Direction * 260.f;
		Spark.Life = Vary(0.38f);
		Spark.StartSize = Vary(30.f);
		Spark.Streak = 0.005f;
		Spark.Drag = 3.5f;
		Spark.Gravity = 700.f;
		Spark.Color = Light(FMath::Lerp(Color, FLinearColor(1.f, .85f, .5f), 0.6f), 2.6f);
		Emit(EFx::Spark, Spark);
	}
	Puff(At, FLinearColor(1.f, 1.f, 1.f, 0.35f), int32(5 * Power), 220.f, 110.f);
}

void AFx::Shatter(const FVector2D& At, const FVector2D& Size, const FVector2D& Push, const FLinearColor& Color)
{
	const int32 Count = FMath::Clamp(int32(Size.X * Size.Y / 700.f), 12, 34);
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle Chip;
		Chip.Position = At + FVector2D(FMath::FRandRange(-0.5f, 0.5f), FMath::FRandRange(-0.5f, 0.5f)) * Size;
		Chip.Velocity = Around(Vary(330.f, 0.8f)) + Push * FMath::FRandRange(0.15f, 0.6f) + FVector2D(0.f, 260.f);
		Chip.Life = Vary(1.15f);
		Chip.StartSize = FMath::FRandRange(18.f, 58.f);
		Chip.EndSize = Chip.StartSize * 0.5f;
		Chip.Angle = FMath::FRandRange(0.f, 360.f);
		Chip.Spin = FMath::FRandRange(-620.f, 620.f);
		Chip.Gravity = 1250.f;
		Chip.bBounce = true;
		Chip.Aspect = FMath::FRandRange(0.6f, 1.5f);
		const float Shade = FMath::FRandRange(0.55f, 1.35f);
		Chip.Color = FLinearColor(Color.R * Shade, Color.G * Shade, Color.B * Shade, 1.f);
		Emit(EFx::Shard, Chip);
	}
	Puff(At, FLinearColor(Color.R * .5f + .4f, Color.G * .5f + .4f, Color.B * .5f + .4f, 0.45f), 7, 240.f, float(FMath::Max(Size.X, Size.Y)));
}

void AFx::Explosion(const FVector2D& At, float Radius, const FLinearColor& Color)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float Dim = Now - LastBoom < 0.3f ? 0.3f : 1.f;
	LastBoom = Now;
	Shine(At, Radius * 5.f, Color * (1.6f * Dim), 0.7f);
	const float Pale = 0.75f * FMath::Min3(Color.R, Color.G, Color.B), Full = FMath::Max3(Color.R, Color.G, Color.B);
	const FLinearColor Deep = (Color - FLinearColor(Pale, Pale, Pale, 0.f)) * (Full / FMath::Max(Full - Pale, 0.01f)); // Pale colours burn out to white.
	const float Turn = FMath::FRandRange(0.f, 360.f);
	for (int32 i = 0; i < 4; ++i) // One big painted blast, then small ones that roll out of it.
	{
		const float Way = FMath::DegreesToRadians(Turn + i * 120.f);
		FParticle Blast;
		Blast.Position = i ? At + FVector2D(FMath::Cos(Way), FMath::Sin(Way)) * Radius * 0.62f : At;
		Blast.Velocity = i ? FVector2D(FMath::Cos(Way), FMath::Sin(Way)) * Radius * 0.9f + FVector2D(0.f, Radius * 0.3f) : FVector2D(0.f, Radius * 0.25f);
		Blast.Drag = 2.5f;
		Blast.Age = -0.05f * i;
		Blast.Life = i ? Vary(0.55f, 0.15f) : 0.8f;
		Blast.StartSize = Radius * (i ? 0.7f : 1.7f);
		Blast.EndSize = Radius * (i ? Vary(1.5f, 0.2f) : 3.1f);
		Blast.Angle = Turn + i * 77.f;
		Blast.Spin = FMath::FRandRange(-22.f, 22.f);
		Blast.Color = Deep.CopyWithNewOpacity(1.f);
		Emit(EFx::Boom, Blast);
	}
	FParticle Rays;
	Rays.Position = At;
	Rays.Life = 0.2f;
	Rays.Angle = Turn;
	Rays.StartSize = Radius * 1.6f;
	Rays.EndSize = Radius * 3.9f;
	Rays.Color = Light(FMath::Lerp(Color, FLinearColor(1.f, .75f, .35f), .5f), 0.8f * Dim);
	Emit(EFx::Burst, Rays);
	FParticle Core;
	Core.Position = At;
	Core.Life = 0.3f;
	Core.StartSize = Radius * 1.2f;
	Core.EndSize = Radius * 2.4f;
	Core.Color = FMath::Lerp(FLinearColor(0.8f, 0.62f, 0.4f), Color, 0.45f).CopyWithNewOpacity(0.25f * Dim);
	Emit(EFx::Glow, Core);
	Core.Life = 0.55f;
	Core.Color = Light(Color, 0.25f * Dim);
	Emit(EFx::Glow, Core);
	FParticle Ring;
	Ring.Position = At;
	for (const float Life : { 0.35f, 0.55f })
	{
		Ring.Life = Life;
		Ring.StartSize = Radius * 0.3f;
		Ring.EndSize = Radius * 2.4f;
		Ring.Color = Light(Color, 1.1f);
		Ring.Color.A = 0.7f * Dim;
		Emit(EFx::Ring, Ring);
	}
	for (int32 i = 0; i < 26; ++i)
	{
		FParticle Spark;
		Spark.Position = At + Around(FMath::FRandRange(0.f, Radius * 0.3f));
		Spark.Drag = 4.f;
		Spark.Velocity = Around(Vary(Radius * 4.f, 0.6f));
		Spark.Life = Vary(0.6f);
		Spark.StartSize = Vary(34.f);
		Spark.EndSize = 0.f;
		Spark.Streak = 0.004f;
		Spark.Gravity = 900.f;
		Spark.Color = Light(FMath::Lerp(Color, FLinearColor(1.f, .9f, .6f), .5f), 3.f);
		Emit(EFx::Spark, Spark);
	}
	Puff(At, FLinearColor(.55f, .48f, .52f, 0.45f), 8, Radius * 1.5f, Radius * 0.85f);
}

void AFx::Puff(const FVector2D& At, const FLinearColor& Color, int32 Count, float Speed, float Size)
{
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle Smoke;
		Smoke.Velocity = Around(Vary(Speed, 0.7f)) + FVector2D(0.f, Speed * 0.3f);
		Smoke.Position = At + Smoke.Velocity * 0.04f;
		Smoke.Life = Vary(0.75f);
		Smoke.StartSize = Vary(Size * 0.6f);
		Smoke.EndSize = Vary(Size * 1.5f);
		Smoke.Angle = FMath::FRandRange(0.f, 360.f);
		Smoke.Spin = FMath::FRandRange(-70.f, 70.f);
		Smoke.Drag = 3.f;
		Smoke.Color = Color * Haze; // Smoke takes the colour of the world's air.
		Smoke.Color.A = Color.A * 0.75f;
		Emit(EFx::Smoke, Smoke);
	}
}

void AFx::Sparkle(const FVector2D& At, const FLinearColor& Color, int32 Count, float Speed)
{
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle Star;
		Star.Position = At;
		Star.Velocity = Around(Vary(Speed, 0.6f));
		Star.Life = Vary(0.8f);
		Star.StartSize = Vary(110.f);
		Star.Angle = FMath::FRandRange(-20.f, 20.f);
		Star.Drag = 2.5f;
		Star.Color = Light(Color, 2.4f);
		Emit(EFx::Star, Star);
	}
}

void AFx::Feathers(const FVector2D& At, int32 Count, float Speed)
{
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle Feather;
		Feather.Position = At;
		Feather.Velocity = Around(Vary(Speed, 0.6f)) + FVector2D(0.f, 120.f);
		Feather.Life = Vary(1.3f);
		Feather.StartSize = Vary(42.f);
		Feather.EndSize = Feather.StartSize * 0.7f;
		Feather.Angle = FMath::FRandRange(0.f, 360.f);
		Feather.Spin = FMath::FRandRange(-300.f, 300.f);
		Feather.Drag = 2.6f;
		Feather.Gravity = 260.f;
		Emit(EFx::Feather, Feather);
	}
}
