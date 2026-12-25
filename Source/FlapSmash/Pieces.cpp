#include "Pieces.h"

#include "Art.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "FlapRules.h"

namespace
{
	constexpr float BirdSize = 186.f;
	constexpr float HalfDepth = 50.f;

	// Hat, as shares of BirdSize; the bounce is how far it lags on a hard squash, in cm.
	constexpr float HatWidth = 0.62f;
	constexpr float HatUp = 0.43f;
	constexpr float HatRight = 0.02f;
	constexpr float HatBounce = 70.f;

	// Helmet, as shares of the villain's picture.
	constexpr float HelmetWidth = 0.72f;
	constexpr float HelmetUp = 0.16f;
	constexpr float BalloonTall = 200.f;
	const TCHAR* const ArmoredMaterial = TEXT("armored");

	void MakePhysical(UPrimitiveComponent* Body, float MassKg)
	{
		Body->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
		Body->BodyInstance.bUseCCD = true;
		Body->SetConstraintMode(EDOFMode::XZPlane);
		Body->SetSimulatePhysics(true);
		Body->SetMassOverrideInKg(NAME_None, MassKg);
		Body->SetNotifyRigidBodyCollision(true);
	}

	/** Keeps the area the same, so a squashed body looks soft and not scaled. */
	FVector2D Stretched(float Amount) { const float X = FMath::Clamp(1.f + Amount, 0.55f, 1.6f); return FVector2D(X, 1.f / X); }
}

ABlock::ABlock()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	Body->SetMobility(EComponentMobility::Movable);
	RootComponent = Body;
}

void ABlock::Setup(const FBlockDef& Def, const FMaterialDef& InMaterial)
{
	Material = InMaterial;
	Kind = Def.Material == LevelData::KingMaterial ? EBlockKind::King
		: Def.Material == LevelData::BarrelMaterial ? EBlockKind::Barrel : LevelData::IsVillain(Material) ? EBlockKind::Target : EBlockKind::Block;
	Health = FullHealth = Material.Health;
	Size = FVector2D(Def.Width, Def.Height);
	Clock = FMath::FRandRange(0.f, 10.f);
	Body->SetBoxExtent(FVector(Size.X * 0.5f, HalfDepth, Size.Y * 0.5f));
	if (IsVillain())
	{
		// Ears and horns stick out past the collision box, so near misses feel fair.
		Picture = USprite::Add(this, Material.Sprite, FVector2D(0.f, Size.Y * 1.28f), Layer::Target);
	}
	else if (Kind == EBlockKind::Barrel)
	{
		Picture = USprite::Add(this, Material.Sprite, Size * 1.06f, Layer::Block + 1);
		Picture->Set(TEXT("Glow"), 0.5f);
	}
	else
	{
		const float Ratio = FMath::Max(Size.X, Size.Y) / FMath::Min(Size.X, Size.Y);
		Picture = USprite::AddFitted(this, (Ratio > 1.8f ? TEXT("beam_") : TEXT("block_")) + Material.Sprite, Size, Layer::Block);
	}
	bArmored = Def.Material == ArmoredMaterial;
	if (bArmored)
	{
		Helmet = USprite::Add(this, TEXT("helmet"), FVector2D(Picture->Size.X * HelmetWidth, 0.f), Layer::Target + 1);
	}
	MakePhysical(Body, Size.X * Size.Y * Material.MassPerArea);
	bFloating = Def.Float > 0.f;
	if (bFloating)
	{
		Home = FVector(Def.X, 0.f, Def.Z);
		Bob = Def.Float;
		Body->SetEnableGravity(false);
		Balloon = USprite::Add(this, TEXT("balloon"), FVector2D(0.f, BalloonTall), Layer::Block - 1);
		SwayBalloon();
	}
	Body->OnComponentHit.AddDynamic(this, &ABlock::HandleHit);
}

void ABlock::HandleHit(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, FVector NormalImpulse, const FHitResult&)
{
	const ABird* Bird = Cast<ABird>(Other);
	const float Damage = FlapRules::Damage(NormalImpulse.Size(), Bird ? Bird->FlapsLeft : 0);
	if (Damage > 0.f)
	{
		Drop();
		OnHit.ExecuteIfBound(this, Damage, Bird != nullptr);
	}
}

void ABlock::Jolt(float Strength, bool bFlash)
{
	Flash = bFlash ? 1.f : Flash;
	Squash.Speed += FMath::Clamp(Strength, 1.f, 8.f);
}

void ABlock::Freeze()
{
	Drop();
	bFrozen = true;
	Health = FMath::Min(Health, 0.5f);
	Picture->Tint(FLinearColor(0.42f, 0.95f, 1.5f)); // The icy colour is the message, so no white flash on top.
}

void ABlock::Push(const FVector& From, float Strength)
{
	Drop();
	FVector Away = GetActorLocation() - From;
	Away.Y = 0.f;
	Body->AddImpulse((Away.GetSafeNormal() + FVector(0.f, 0.f, 0.35f)) * Strength, NAME_None, true);
}

void ABlock::MoveTo(const FVector2D& At)
{
	const FVector Spot(At.X, 0.f, FMath::Max(At.Y, Size.Y * 0.5 + 6.0));
	Body->DestroyPhysicsState();
	SetActorLocationAndRotation(Spot, FRotator::ZeroRotator);
	Body->CreatePhysicsState();
	Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
}

void ABlock::Drop()
{
	if (!bFloating)
	{
		return;
	}
	bFloating = false;
	Balloon->SetVisibility(false);
	Body->SetEnableGravity(true);
	Body->WakeAllRigidBodies();
}

/** Steers toward the bobbing spot with velocity, so knocks still register. */
void ABlock::Hover()
{
	const FVector Target = Home + FVector(0.f, 0.f, FMath::Sin(Clock * 1.6f) * Bob);
	Body->SetPhysicsLinearVelocity((Target - GetActorLocation()) * 4.f);
	Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	SwayBalloon();
}

/** The balloon swings from the end of its rope, which rests on the head. */
void ABlock::SwayBalloon()
{
	const float Head = float(Size.Y) * (IsVillain() ? 0.6f : 0.5f);
	const float Rope = (UArt::Get(this).Info(TEXT("balloon")).Core.Max.Y - 0.5f) * float(Balloon->Size.Y);
	const float Lean = FMath::Sin(Clock * 1.3f) * 6.f;
	Balloon->Pose(FVector2D(0.f, Head) + FVector2D(0.f, Rope).GetRotated(Lean), Lean);
}

void ABlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	Flash = FMath::Max(0.f, Flash - DeltaSeconds * 6.f);
	Squash.Step(DeltaSeconds, 0.f, 320.f, 13.f);
	if (bFloating)
	{
		Hover();
	}
	if (bArmored && Health < FullHealth * 0.5f)
	{
		bArmored = false; // The game mode's effects cover it flying off.
		Helmet->SetVisibility(false);
	}
	Picture->Set(TEXT("Flash"), Flash * (IsVillain() ? 0.8f : 0.5f));
	if (IsVillain())
	{
		const bool bBoss = Kind == EBlockKind::King;
		if (!bBoss)
		{
			if (Material.Sprite == TEXT("grumblin"))
			{
				Picture->Show(bScared ? TEXT("grumblin_hurt") : TEXT("grumblin"));
			}
		}
		// Smug and slow when safe: breathing plus a mocking bounce. Fast shivers when scared.
		const float Breath = FMath::Sin(Clock * (bScared ? 26.f : 2.6f)) * (bScared ? 0.035f : 0.03f);
		const float Mock = bScared ? 0.f : FMath::Max(0.f, FMath::Sin(Clock * 2.f)) * FMath::Square(FMath::Max(0.f, FMath::Sin(Clock * 0.7f)));
		const FVector2D Scale = Stretched(Breath - Mock * 0.06f - Squash.Value * 0.3f);
		const float Tremble = bScared ? FMath::Sin(Clock * 61.f) * 3.f : 0.f;
		// The feet stay planted while the body stretches.
		const float Lift = (Picture->Size.Y * Scale.Y - Size.Y) * 0.5f - Picture->Size.Y * 0.045f;
		Picture->Pose(FVector2D(Tremble, Lift + Mock * 14.f), Mock * 3.f, Scale);
		if (bArmored)
		{
			const FVector2D Brow = (FVector2D(0.f, HelmetUp * Picture->Size.Y) * Scale).GetRotated(Mock * 3.f);
			Helmet->Pose(FVector2D(Tremble, Lift + Mock * 14.f) + Brow, Mock * 3.f, Scale);
			Helmet->Set(TEXT("Flash"), Flash * 0.8f);
		}
		if (bBoss)
		{
			Picture->Set(TEXT("Flash"), FMath::Max(Flash * 0.7f, GetWorld()->GetTimeSeconds() < GraceUntil ? 0.2f + 0.2f * FMath::Sin(Clock * 40.f) : 0.f));
		}
	}
	else
	{
		Picture->Pose(FVector2D::ZeroVector, 0.f, FVector2D(1.f + Squash.Value * 0.18f, 1.f - Squash.Value * 0.18f));
		if (!bFrozen)
		{
			const float Worn = 0.62f + 0.38f * FMath::Clamp(Health / FullHealth, 0.f, 1.f); // Damage darkens it.
			Picture->Tint(FLinearColor(Worn, Worn, Worn));
		}
	}
}

ABird::ABird()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	Body->SetMobility(EComponentMobility::Movable);
	Body->InitSphereRadius(FlapRules::BirdRadius);
	// No collision until launch, so pulling the bird cannot push anything.
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Body;
}

void ABird::BeginPlay()
{
	Super::BeginPlay();
	Picture = USprite::Add(this, TEXT("bird_body"), FVector2D(BirdSize, BirdSize), Layer::Bird);
	Wing = USprite::Add(this, TEXT("bird_wing"), FVector2D(BirdSize, BirdSize) * 0.62f, Layer::Bird + 1);
	WingAngle.Value = 40.f;
	Body->OnComponentHit.AddDynamic(this, &ABird::HandleHit);
}

void ABird::Dress(const FRewardDef* Hat, const FRewardDef* Skin)
{
	SkinHue = Skin ? Skin->Hue : 0.f;
	if (HatPicture)
	{
		HatPicture->DestroyComponent();
		HatPicture = nullptr;
	}
	if (Hat && !Hat->Icon.IsEmpty())
	{
		HatPicture = USprite::Add(this, Hat->Icon, FVector2D(BirdSize * HatWidth, 0.f), Layer::Bird + 2);
		PoseHat(0.f, FVector2D::ZeroVector, 0.f, FVector2D(1.f, 1.f));
	}
}

/** The hat rides the head, a beat behind every squash. */
void ABird::PoseHat(float DeltaSeconds, const FVector2D& Offset, float Degrees, const FVector2D& Scale)
{
	HatLag.Step(DeltaSeconds, Squash.Value, 190.f, 9.f);
	if (!HatPicture)
	{
		return;
	}
	const float Lag = FMath::Clamp(HatLag.Value - Squash.Value, -0.4f, 0.4f);
	const FVector2D Head = FVector2D(HatRight * BirdSize, HatUp * BirdSize) * Scale + FVector2D(0.f, Lag * HatBounce);
	HatPicture->Pose(Offset + Head.GetRotated(Degrees), Degrees + Lag * 22.f, Scale);
}

void ABird::Launch(const FVector2D& Velocity)
{
	Mood = EBirdMood::Flying;
	Pull = FVector2D::ZeroVector;
	MakePhysical(Body, FlapRules::BirdMassKg);
	// Birds pass through each other, so a flock never trips itself up.
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	Body->SetAngularDamping(3.f); // Stops it rolling for ages.
	SetVelocity(Velocity);
	Squash.Value = 0.45f;
	WingAngle.Speed = -900.f;
}

FVector2D ABird::Velocity() const
{
	const FVector V = Body->GetPhysicsLinearVelocity();
	return FVector2D(V.X, V.Z);
}

void ABird::SetVelocity(const FVector2D& Velocity)
{
	LastVelocity = Velocity;
	Body->SetPhysicsLinearVelocity(FVector(Velocity.X, 0.f, Velocity.Y));
}

bool ABird::Flap()
{
	if (FlapsLeft <= 0)
	{
		return false;
	}
	--FlapsLeft;
	SetVelocity(FVector2D(Velocity().X * FlapRules::FlapKeepsSpeed, FlapRules::FlapUpSpeed));
	Mood = EBirdMood::Flying;
	bTouched = false;
	HurtUntil = 0.f;
	Squash.Speed = -7.f;
	WingAngle.Value = 75.f;
	WingAngle.Speed = -2600.f;
	return true;
}

void ABird::HandleHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult& Hit)
{
	const float Knock = float((LastVelocity - Velocity()).Size());
	LastVelocity = Velocity();
	if (Knock < 180.f)
	{
		return;
	}
	bTouched = true;
	HurtUntil = GetWorld()->GetTimeSeconds() + 0.55f;
	Squash.Speed = -FMath::Clamp(Knock * 0.011f, 3.f, 15.f);
	if (OnKnock)
	{
		OnKnock(Hit, Knock);
	}
}

void ABird::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	Squash.Step(DeltaSeconds, 0.f);
	const FVector2D V = Velocity();
	const float Speed = float(V.Size());
	const float RootAngle = GetActorRotation().Pitch;
	FVector2D Offset = FVector2D::ZeroVector;
	FVector2D Scale = Stretched(Squash.Value);
	float WingRest = 12.f;
	switch (Mood)
	{
	case EBirdMood::Ready:
	{
		// Eager: breathes, leans, and hops every few seconds.
		const float Beat = FMath::Fmod(Clock, 2.6f);
		const float Hop = Beat < 0.42f ? FMath::Sin(Beat / 0.42f * UE_PI) : 0.f;
		Scale = Stretched(Squash.Value - Hop * 0.10f + FMath::Sin(Clock * 4.2f) * 0.022f);
		Offset.Y = Hop * 34.f;
		Facing = FMath::FInterpTo(Facing, FMath::Sin(Clock * 1.7f) * 3.5f, DeltaSeconds, 10.f);
		WingRest = 8.f + Hop * 55.f;
		Picture->Show(TEXT("bird_body"));
		break;
	}
	case EBirdMood::Pulled:
	{
		const float Tension = FMath::Clamp(float(Pull.Size()) / FlapRules::MaxPull, 0.f, 1.f);
		const float Aim = FMath::RadiansToDegrees(FMath::Atan2(-Pull.Y, -Pull.X));
		Facing = FMath::FInterpTo(Facing, FMath::Clamp(Aim, -75.f, 75.f), DeltaSeconds, 22.f);
		Scale = Stretched(Squash.Value + Tension * 0.24f);
		Offset = FVector2D(FMath::Sin(Clock * 71.f), FMath::Cos(Clock * 83.f)) * FMath::Square(Tension) * 3.5f;
		WingRest = -30.f * Tension;
		Picture->Show(Tension > 0.75f ? TEXT("bird_fly") : TEXT("bird_body"));
		break;
	}
	case EBirdMood::Flying:
	{
		const bool bHurt = GetWorld()->GetTimeSeconds() < HurtUntil;
		if (bTouched)
		{
			Facing = RootAngle; // Tumbles with the physics after a knock.
		}
		else if (Speed > 1.f)
		{
			const float Along = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			Facing = FMath::FInterpTo(Facing, FMath::Clamp(Along, -70.f, 60.f), DeltaSeconds, 14.f);
		}
		Scale = Stretched(Squash.Value + (bTouched ? 0.f : FMath::Clamp(Speed / 1700.f, 0.f, 1.3f) * 0.15f));
		WingRest = bTouched ? 30.f : -14.f + FMath::Sin(Clock * 22.f) * 9.f;
		Picture->Show(bHurt || (bTouched && Speed < 120.f) ? TEXT("bird_hurt") : TEXT("bird_fly"));
		break;
	}
	case EBirdMood::Happy:
	{
		const float Jump = FMath::Abs(FMath::Sin(Clock * 6.5f));
		Scale = Stretched(Squash.Value + 0.12f - Jump * 0.22f);
		Offset.Y = Jump * 95.f + 10.f;
		Facing = FMath::FInterpTo(Facing, FMath::Sin(Clock * 6.5f) * 9.f, DeltaSeconds, 16.f);
		Picture->Show(TEXT("bird_win"));
		break;
	}
	default: break;
	}
	WingAngle.Step(DeltaSeconds, WingRest, 210.f, 15.f);
	const float Local = Facing - RootAngle; // The sprite rides a rolling ball, so cancel its spin.
	Picture->Pose(Offset.GetRotated(-RootAngle), Local, Scale);
	// Under a power the whole bird takes its colour. The painted bird is orange, 20 degrees around the wheel, and the material turns it backwards.
	const float Hue = Aura.A > 0.05f ? 20.f - float(Aura.LinearRGBToHSV().R) : SkinHue;
	Picture->Set(TEXT("Hue"), Hue);
	Wing->Set(TEXT("Hue"), Hue);
	Picture->Set(TEXT("Glow"), Aura.A * 1.4f);
	Picture->Tint(FMath::Lerp(FLinearColor::White, FLinearColor(Aura.R, Aura.G, Aura.B) * 1.25f, Aura.A * 0.35f).CopyWithNewOpacity(1.f));

	PoseHat(DeltaSeconds, Offset.GetRotated(-RootAngle), Local, Scale);

	const bool bShowWing = Mood != EBirdMood::Happy;
	Wing->SetVisibility(bShowWing);
	if (bShowWing)
	{
		// The picture's shoulder is at its lower right, so swing around that corner.
		const float Swing = Local + WingAngle.Value;
		const FVector2D Shoulder = (FVector2D(-20.f, 0.f) * Scale).GetRotated(Local);
		const FVector2D Reach = (FVector2D(-0.36f, 0.30f) * Wing->Size).GetRotated(Swing);
		Wing->Pose(Offset.GetRotated(-RootAngle) + Shoulder + Reach, Swing);
	}
	if (!bTouched || Speed > 1.f)
	{
		LastVelocity = V;
	}
}
