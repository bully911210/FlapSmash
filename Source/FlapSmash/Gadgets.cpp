#include "Gadgets.h"

#include "Art.h"

namespace
{
	constexpr float PadWide = 240.f;
	constexpr float PortalTall = 300.f;
	constexpr float ExitShrink = 0.9f;
}

APad::APad()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void APad::Setup(const FPadDef& Def, const FLookDef& Look)
{
	SetActorLocation(FVector(Def.X, 0.f, Def.Z));
	const FSpriteInfo Info = UArt::Get(this).Info(TEXT("pad"));
	Picture = USprite::Add(this, TEXT("pad"), FVector2D(PadWide / Info.Core.GetSize().X, 0.f), Layer::Block + 2);
	Sole = (Info.Core.Max.Y - 0.5f) * float(Picture->Size.Y);
	// Only half of the ground's tint, so the pad still stands out from it.
	const FLinearColor Ground = Look.GroundTint.IsEmpty() ? FLinearColor::White : FLinearColor(FColor::FromHex(Look.GroundTint));
	Picture->Tint(FMath::Lerp(FLinearColor::White, Ground, 0.5f).CopyWithNewOpacity(1.f));
	Clock = FMath::FRandRange(0.f, 6.f);
	PosePad();
}

void APad::Bounce()
{
	Squash.Value = -0.42f; // Flattened at once, then it springs tall and wobbles.
	Squash.Speed = -2.f;
}

void APad::PosePad()
{
	const float Stretch = FMath::Clamp(Squash.Value + FMath::Sin(Clock * 3.f) * 0.025f, -0.5f, 0.6f);
	const FVector2D Scale(1.f - Stretch * 0.5f, 1.f + Stretch);
	Picture->Pose(FVector2D(0.f, Sole * Scale.Y), 0.f, Scale); // The base stays put.
	Picture->Set(TEXT("Glow"), FMath::Clamp(FMath::Abs(Squash.Value) * 1.6f, 0.f, 0.8f));
}

void APad::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Picture)
	{
		Clock += DeltaSeconds;
		Squash.Step(DeltaSeconds, 0.f, 380.f, 9.f);
		PosePad();
	}
}

APortal::APortal()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void APortal::Setup(const FPortalDef& Def)
{
	SetActorLocation(FVector(Def.X, 0.f, Def.Z));
	Exit = FVector2D(Def.ToX - Def.X, Def.ToZ - Def.Z);
	const float Solid = UArt::Get(this).Info(TEXT("portal")).Core.GetSize().Y;
	for (int32 End = 0; End < 2; ++End)
	{
		const float Tall = PortalTall / Solid * (End == 0 ? 1.f : ExitShrink);
		USprite* Oval = USprite::Add(this, TEXT("portal"), FVector2D(0.f, Tall), Layer::Gate + 1);
		// Cool and bright goes in, warm comes out.
		Oval->Tint(End == 0 ? FLinearColor(1.15f, 1.15f, 1.2f) : FLinearColor(1.35f, 0.8f, 0.45f));
		Ovals.Add(Oval);
		PoseEnd(End);
	}
}

void APortal::Flash(int32 End)
{
	if (End >= 0 && End < 2)
	{
		Pop[End].Speed += 7.f;
		Glare[End] = 1.f;
	}
}

void APortal::PoseEnd(int32 End)
{
	const float Phase = Clock * 2.3f + End * 2.1f;
	const float Grow = 1.f + Pop[End].Value;
	const FVector2D Wobble(Grow * (1.f + FMath::Sin(Phase) * 0.04f), Grow * (1.f - FMath::Sin(Phase) * 0.03f));
	Ovals[End]->Pose(End == 0 ? FVector2D::ZeroVector : Exit, FMath::Sin(Phase * 0.6f) * 5.f, Wobble);
	Ovals[End]->Set(TEXT("Glow"), (End == 0 ? 0.55f : 0.3f) + FMath::Sin(Phase * 1.7f) * 0.18f + Glare[End]);
	Ovals[End]->Set(TEXT("Flash"), Glare[End] * 0.22f);
}

void APortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	for (int32 End = 0; End < Ovals.Num(); ++End)
	{
		Pop[End].Step(DeltaSeconds, 0.f, 300.f, 11.f);
		Glare[End] = FMath::Max(0.f, Glare[End] - DeltaSeconds * 4.f);
		PoseEnd(End);
	}
}
