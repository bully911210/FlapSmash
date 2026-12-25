#include "FlapGameMode.h"

#include "Art.h"
#include "AutoPlayer.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "FlapHUD.h"
#include "FlapPlayerController.h"
#include "FlapRules.h"
#include "FlapSave.h"
#include "Gadgets.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Pieces.h"
#include "Stage.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlap, Log, All);

namespace
{
	constexpr float IntroSeconds = 2.1f;
	constexpr float LeftEdge = -430.f;
	const FLinearColor Cream(1.f, 0.93f, 0.76f);
	const FLinearColor Gold(1.f, 0.72f, 0.16f);
	const FLinearColor Fire(1.f, 0.36f, 0.07f);
	const FLinearColor Ice(0.35f, 0.85f, 1.f);
	const FLinearColor Volt(0.62f, 0.42f, 1.f);
	const FLinearColor Coral(1.f, 0.16f, 0.22f);

	FLinearColor Hex(const FString& Color) { return FLinearColor(FColor::FromHex(Color)); }
	FVector ToWorld(const FVector2D& Spot, float Y = 0.f) { return FVector(Spot.X, Y, Spot.Y); }
	EFx TrailFx(const FString& Name)
	{
		return Name == TEXT("star") ? EFx::Star : Name == TEXT("glow") ? EFx::Glow : Name == TEXT("shard") ? EFx::Shard
			: Name == TEXT("feather") ? EFx::Feather : Name == TEXT("ring") ? EFx::Ring : EFx::Dot;
	}
	FLinearColor PowerColor(const FString& Power)
	{
		return Power == TEXT("comet") ? Fire : Power == TEXT("frost") ? Ice : Power == TEXT("thunder") ? Volt : Gold;
	}
}

AFlapGameMode::AFlapGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AFlapPlayerController::StaticClass();
	HUDClass = AFlapHUD::StaticClass();
}

void AFlapGameMode::StartPlay()
{
	Super::StartPlay();
	const bool bAutoPlay = !UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(), TEXT("AutoPlay"));
	bPersist = !bAutoPlay || FParse::Param(FCommandLine::Get(), TEXT("KeepSave"));
	if (!LevelData::LoadAll(Catalog, Levels, LoadError))
	{
		UE_LOG(LogFlap, Error, TEXT("Could not load the game data: %s"), *LoadError);
		if (bAutoPlay)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	FString Draft, Json, Problem;
	if (bAutoPlay && FParse::Value(FCommandLine::Get(), TEXT("Try="), Draft))
	{
		// The test player can try a level file that is not part of the game yet, in place of the one -Level picks.
		int32 Slot = 0;
		FParse::Value(FCommandLine::Get(), TEXT("Level="), Slot);
		FLevelDef Trial;
		if (!Levels.IsValidIndex(Slot) || !FFileHelper::LoadFileToString(Json, *Draft) || !LevelData::ParseLevel(Json, Catalog, Trial, Problem))
		{
			UE_LOG(LogFlap, Error, TEXT("Could not try %s: %s"), *Draft, *Problem);
			FPlatformMisc::RequestExit(false);
			return;
		}
		Levels[Slot] = MoveTemp(Trial);
	}
	Progress = bPersist ? Cast<UFlapSave>(UGameplayStatics::LoadGameFromSlot(UFlapSave::Slot, 0)) : nullptr;
	if (!Progress)
	{
		if (bPersist && UGameplayStatics::DoesSaveGameExist(UFlapSave::Slot, 0))
		{
			UE_LOG(LogFlap, Error, TEXT("The save file cannot be read. Progress will not be saved, to protect it."));
			bPersist = false;
		}
		Progress = NewObject<UFlapSave>(this);
	}
	EquippedId = Progress->Equipped;
	UArt::Get(this).SetVolumes(Progress->MusicVolume, Progress->SoundVolume);
	Stage = GetWorld()->SpawnActor<AStage>();
	ShowTitle();
	if (bAutoPlay)
	{
		GetWorld()->SpawnActor<AAutoPlayer>();
	}
}

void AFlapGameMode::Enter(EFlapState NewState)
{
	State = NewState;
	StateClock = 0.f;
}

TArray<ABlock*> AFlapGameMode::Blocks() const
{
	TArray<ABlock*> Found;
	for (AActor* Actor : LevelActors)
	{
		if (ABlock* Block = Cast<ABlock>(Actor); IsValid(Block) && Block->Health > 0.f)
		{
			Found.Add(Block);
		}
	}
	return Found;
}

void AFlapGameMode::ClearLevel()
{
	SetPaused(false);
	SlowLeft = 0.f;
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	for (AActor* Actor : LevelActors)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	LevelActors.Reset();
	Rings.Reset();
	Pads.Reset();
	Portals.Reset();
	Blasts.Reset();
	Popups.Reset();
	Bird = nullptr;
}

void AFlapGameMode::ShowTitle()
{
	StartLevel(0);
	Enter(EFlapState::Title);
	Stage->Frame(SlingSpot() + FVector2D(520.f, 70.f), 1850.f, 2.f, true);
}

void AFlapGameMode::ShowMap()
{
	if (State != EFlapState::Title && State != EFlapState::Locker)
	{
		StartLevel(LevelIndex); // Stays in the world the player was in.
	}
	Enter(EFlapState::Map);
	Stage->Frame(SlingSpot() + FVector2D(1250.f, 420.f), 2600.f, 2.f);
}

void AFlapGameMode::ShowLocker()
{
	Enter(EFlapState::Locker);
}

void AFlapGameMode::SetPaused(bool bPause)
{
	bPause &= IsPlaying() && State != EFlapState::Won && State != EFlapState::Lost;
	if (bPaused != bPause)
	{
		bPaused = bPause;
		UGameplayStatics::SetGamePaused(this, bPause);
	}
}

void AFlapGameMode::StartLevel(int32 Index)
{
	ClearLevel();
	LevelIndex = FMath::Clamp(Index, 0, Levels.Num() - 1);
	const FLevelDef& Def = Level();
	const FWorldDef& World = *Catalog.FindWorld(Def.World);
	Stage->Dress(Def, World);
	GetWorldSettings()->bWorldGravitySet = true;
	GetWorldSettings()->WorldGravityZ = -980.f * World.Gravity;
	UArt::Get(this).Music(World.Id);

	JustUnlocked = nullptr;
	Stars = Score = TargetsLeft = Combo = KingSpot = 0;
	BirdsLeft = bSingleBird ? 1 : Def.Birds;
	WhiteFlash = 0.f;
	RightEdge = 1500.f;
	for (const FGateDef& GateDef : Def.Gates)
	{
		AGate* Gate = GetWorld()->SpawnActor<AGate>();
		Gate->Setup(GateDef, Def.World, Def.Look);
		LevelActors.Add(Gate);
	}
	for (const FBlockDef& BlockDef : Def.Blocks)
	{
		ABlock* Block = GetWorld()->SpawnActor<ABlock>(FVector(BlockDef.X, 0.f, BlockDef.Z), FRotator::ZeroRotator);
		Block->Setup(BlockDef, *Catalog.FindMaterial(BlockDef.Material));
		Block->OnHit.BindUObject(this, &AFlapGameMode::HandleBlockHit);
		LevelActors.Add(Block);
		TargetsLeft += Block->IsVillain() ? 1 : 0;
		RightEdge = FMath::Max(RightEdge, BlockDef.X + BlockDef.Width * 0.5f + 230.f);
	}
	for (const FRingDef& RingDef : Def.Rings)
	{
		AddRing(RingDef, false);
	}
	for (const FRingDef& EggDef : Def.Eggs)
	{
		AddRing(EggDef, true);
	}
	for (const FPadDef& PadDef : Def.Pads)
	{
		APad* Pad = GetWorld()->SpawnActor<APad>();
		Pad->Setup(PadDef, Def.Look);
		Pads.Add(Pad);
		LevelActors.Add(Pad);
	}
	for (const FPortalDef& PortalDef : Def.Portals)
	{
		APortal* Portal = GetWorld()->SpawnActor<APortal>();
		Portal->Setup(PortalDef);
		Portals.Add(Portal);
		LevelActors.Add(Portal);
	}
	SpawnBird();
	Enter(EFlapState::Intro);
	// Open on the villains, then glide back to the bird.
	Stage->Frame(FVector2D(RightEdge - 500.f, 420.f), 1700.f, 2.f, true);
}

void AFlapGameMode::SkipIntro()
{
	if (State == EFlapState::Intro)
	{
		Enter(EFlapState::Aiming);
	}
}

void AFlapGameMode::NextLevel()
{
	if (LevelIndex + 1 >= Levels.Num() || !IsOpen(LevelIndex + 1))
	{
		ShowMap();
		return;
	}
	StartLevel(LevelIndex + 1);
}

void AFlapGameMode::SpawnBird()
{
	Bird = GetWorld()->SpawnActor<ABird>(ToWorld(SlingSpot()), FRotator::ZeroRotator);
	Bird->FlapsLeft = Level().Flaps + (HasPerk(TEXT("flap")) ? 1 : 0);
	WearOutfit();
	LevelActors.Add(Bird);
	Pull = FVector2D::ZeroVector;
	bPowerReady = Equipped() != nullptr;
	ActivePower.Reset();
	FlightTime = RestTime = PowerTime = GadgetRest = 0.f;
	Combo = 0;
	TrailSpot = SlingSpot();
	Bird->OnKnock = [this](const FHitResult& Hit, float Knock) { OnKnock(Hit, Knock); };
}

void AFlapGameMode::RetireBird()
{
	Stage->Fx->Puff(Bird->Spot(), FLinearColor(1.f, 1.f, 1.f, 0.6f), 9, 260.f, 130.f);
	Stage->Fx->Feathers(Bird->Spot(), 9, 420.f);
	LevelActors.Remove(Bird);
	Bird->Destroy();
	Bird = nullptr;
}

float AFlapGameMode::KingHealth() const
{
	for (const ABlock* Block : Blocks())
	{
		if (Block->Kind == EBlockKind::King)
		{
			return Block->Health / Block->FullHealth;
		}
	}
	return Level().KingSpots.IsEmpty() ? -1.f : 0.f;
}

// ---------------------------------------------------------------- aiming

void AFlapGameMode::SetPull(const FVector2D& NewPull)
{
	if (State != EFlapState::Aiming || !Bird)
	{
		return;
	}
	const float Before = float(Pull.Size());
	Pull = FlapRules::ClampPull(NewPull);
	const float Now = float(Pull.Size());
	if (FMath::Abs(Now - StretchTick) > 55.f)
	{
		StretchTick = Now;
		if (Now > Before)
		{
			UArt::Get(this).Play(TEXT("stretch"), 0.35f, 0.75f + Now / FlapRules::MaxPull * 0.7f); // Rises with the tension.
		}
	}
	Bird->Pull = Pull;
	Bird->Mood = Now > 5.f ? EBirdMood::Pulled : EBirdMood::Ready;
	// Teleport, or a launch in the same frame would start from the bird's previous spot.
	Bird->SetActorLocation(ToWorld(SlingSpot() + Pull), false, nullptr, ETeleportType::TeleportPhysics);
}

void AFlapGameMode::Release()
{
	const FVector2D Velocity = FlapRules::LaunchVelocity(Pull);
	if (State != EFlapState::Aiming || Velocity.IsZero())
	{
		SetPull(FVector2D::ZeroVector);
		return;
	}
	const float Power = float(Pull.Size()) / FlapRules::MaxPull;
	--BirdsLeft;
	Enter(EFlapState::Flying);
	Bird->Launch(Velocity);
	StretchTick = 0.f;
	UArt& Art = UArt::Get(this);
	Art.Play(TEXT("launch"), 0.9f);
	Art.Play(TEXT("cry"), 0.6f * Power, 1.1f);
	Stage->Shake(0.25f + 0.25f * Power);
	const FVector2D At = SlingSpot();
	Stage->Fx->Puff(At, FLinearColor(1.f, 1.f, 1.f, 0.45f), 8, 320.f, 120.f);
	Stage->Fx->Feathers(At, 5, 420.f);
	for (int32 i = 0; i < 12; ++i)
	{
		FParticle Line;
		Line.Position = At + FVector2D(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-80.f, 80.f));
		Line.Velocity = Velocity * FMath::FRandRange(0.35f, 0.95f);
		Line.Life = FMath::FRandRange(0.15f, 0.35f);
		Line.StartSize = 22.f;
		Line.Streak = 0.005f;
		Line.Color = FLinearColor(1.8f, 1.6f, 1.2f, 0.8f);
		Stage->Fx->Emit(EFx::Spark, Line);
	}
}

void AFlapGameMode::DrawAim()
{
	const FVector2D Velocity = FlapRules::LaunchVelocity(Pull);
	const float Gravity = -GetWorld()->GetGravityZ();
	constexpr int32 Dots = 15;
	const float March = FMath::Fmod(RealClock * 1.6f, 1.f);
	for (int32 i = 1; i <= Dots && !Velocity.IsZero(); ++i)
	{
		const float T = (i + March) * 0.055f;
		const FVector2D Spot = SlingSpot() + Pull + Velocity * T - FVector2D(0.f, 0.5f * Gravity * T * T);
		const float Fade = 1.f - float(i + March) / (Dots + 1);
		Stage->Fx->Draw(EFx::Dot, Spot, 14.f + 26.f * Fade, FLinearColor(0.10f, 0.02f, 0.10f, 0.55f * Fade));
		Stage->Fx->Draw(EFx::Dot, Spot, 8.f + 20.f * Fade, FLinearColor(1.f, 0.95f, 0.8f, 0.95f * Fade));
	}
}

// ---------------------------------------------------------------- flying

void AFlapGameMode::Flap()
{
	if (State != EFlapState::Flying || !Bird)
	{
		return;
	}
	UArt& Art = UArt::Get(this);
	if (!Bird->Flap())
	{
		Art.Play(TEXT("click"), 0.3f, 0.6f);
		return;
	}
	Art.Play(TEXT("flap"), 0.9f);
	const FVector2D At = Bird->Spot();
	Stage->Fx->Feathers(At, 4, 260.f);
	FParticle Ring;
	Ring.Position = At + FVector2D(-10.f, -55.f);
	Ring.Life = 0.35f;
	Ring.StartSize = 60.f;
	Ring.EndSize = 280.f;
	Ring.Aspect = 2.6f;
	Ring.Velocity = FVector2D(0.f, -240.f);
	Ring.Color = FLinearColor(1.f, 1.f, 1.f, 0.6f);
	Stage->Fx->Emit(EFx::Ring, Ring);
	Stage->Fx->Puff(At + FVector2D(0.f, -50.f), FLinearColor(1.f, 1.f, 1.f, 0.4f), 5, 190.f, 80.f);
}

void AFlapGameMode::UsePower(const FVector2D& AimAt)
{
	const FRewardDef* Reward = Equipped();
	if (State != EFlapState::Flying || !Bird || !bPowerReady || !Reward)
	{
		return;
	}
	bPowerReady = false;
	ActivePower = Reward->Power;
	PowerTime = 0.f;
	const FVector2D At = Bird->Spot();
	const FLinearColor Color = PowerColor(ActivePower);
	UArt::Get(this).Play(TEXT("power"));
	Stage->Shake(0.4f);
	Stage->Shock(At, 1.1f);
	Stage->Fx->Sparkle(At, Color, 16, 700.f);
	Stage->Fx->Impact(At, FVector2D::ZeroVector, Color, 1.2f);
	SlowMo(0.3f, 0.22f);
	Bird->Aura = Color;
	if (ActivePower == TEXT("comet"))
	{
		const FVector2D Way = (AimAt - At).GetSafeNormal();
		Bird->SetVelocity(FVector2D(FMath::Max(Way.X, 0.15), Way.Y).GetSafeNormal() * FlapRules::CometSpeed); // Never backwards.
		Bird->Body->SetEnableGravity(false);
	}
	else if (ActivePower == TEXT("thunder"))
	{
		Bird->SetVelocity(FVector2D(0.28f, -0.96f) * FlapRules::ThunderSpeed);
	}
	else if (ActivePower == TEXT("frost"))
	{
		UArt::Get(this).Play(TEXT("ice"));
		Stage->Fx->Explosion(At, FlapRules::FrostRadius * 0.6f, Ice);
		for (ABlock* Block : Blocks())
		{
			if (Block->Kind != EBlockKind::King && FVector2D::Distance(Block->Spot(), At) < FlapRules::FrostRadius)
			{
				Block->Freeze();
				Stage->Fx->Sparkle(Block->Spot(), Ice, 4, 200.f);
			}
		}
	}
	else
	{
		Bird->FlapsLeft = Level().Flaps + 1 + (HasPerk(TEXT("flap")) ? 1 : 0);
		Bird->SetVelocity(FVector2D(FMath::Max(Bird->Velocity().X, 900.0), 520.f));
		Stage->Fx->Feathers(At, 18, 700.f);
	}
	Popup(At + FVector2D(0.f, 130.f), Reward->Name, Color, 74.f);
}

void AFlapGameMode::UpdatePower(float DeltaSeconds)
{
	if (ActivePower.IsEmpty())
	{
		return;
	}
	PowerTime += DeltaSeconds;
	const FLinearColor Color = PowerColor(ActivePower);
	const float Fade = ActivePower == TEXT("phoenix") ? 1.f : FMath::Clamp(1.8f - PowerTime, 0.f, 1.f);
	Bird->Aura.A = Fade;
	if (ActivePower == TEXT("comet") && PowerTime > 0.9f)
	{
		Bird->Body->SetEnableGravity(true);
	}
	if (Fade <= 0.f)
	{
		return;
	}
	const FVector2D At = Bird->Spot();
	Stage->Fx->Draw(EFx::Glow, At, 330.f, FLinearColor(Color.R * 1.6f, Color.G * 1.6f, Color.B * 1.6f, 0.4f * Fade));
	for (int32 i = 0; i < 2; ++i)
	{
		FParticle Flame;
		Flame.Position = At + FVector2D(FMath::FRandRange(-34.f, 34.f), FMath::FRandRange(-34.f, 34.f));
		Flame.Velocity = Bird->Velocity() * 0.12f + FVector2D(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-60.f, 130.f));
		Flame.Life = FMath::FRandRange(0.25f, 0.6f);
		Flame.StartSize = FMath::FRandRange(80.f, 190.f);
		Flame.EndSize = 8.f;
		Flame.Color = FLinearColor(Color.R * 1.7f, Color.G * 1.7f, Color.B * 1.7f, 0.45f * Fade);
		Stage->Fx->Emit(EFx::Glow, Flame);
		Flame.StartSize *= 0.5f;
		Stage->Fx->Emit(EFx::Star, Flame);
	}
}

void AFlapGameMode::DrawTrail(float DeltaSeconds)
{
	const FVector2D Now = Bird->Spot();
	constexpr float Step = 26.f;
	const FRewardDef* Trail = Worn(TEXT("trail"));
	const EFx Kind = Trail ? TrailFx(Trail->Particle) : EFx::Dot;
	if (FVector2D::Distance(Now, TrailSpot) > 900.f)
	{
		TrailSpot = Now;
	}
	for (; FVector2D::Distance(Now, TrailSpot) > Step; TrailSpot += (Now - TrailSpot).GetSafeNormal() * Step)
	{
		FParticle Dot;
		Dot.Position = TrailSpot;
		Dot.Life = 0.62f;
		Dot.StartSize = 74.f;
		Dot.EndSize = 6.f;
		Dot.Color = FLinearColor(1.f, 0.96f, 0.86f, 0.30f);
		if (!Trail)
		{
			Stage->Fx->Emit(EFx::Dot, Dot);
			continue;
		}
		const FLinearColor Color = Hex(Trail->Color);
		Dot.Color = Color.CopyWithNewOpacity(0.28f);
		Stage->Fx->Emit(EFx::Dot, Dot);
		if (FMath::RandHelper(Kind == EFx::Ring || Kind == EFx::Feather ? 4 : 2) == 0)
		{
			const float Bright = Kind == EFx::Star || Kind == EFx::Glow || Kind == EFx::Ring ? 1.7f : 1.f;
			Dot.Position += FVector2D(FMath::FRandRange(-26.f, 26.f), FMath::FRandRange(-26.f, 26.f));
			Dot.Velocity = Bird->Velocity() * 0.06f + FVector2D(FMath::FRandRange(-50.f, 50.f), FMath::FRandRange(-60.f, 40.f));
			Dot.Life = FMath::FRandRange(0.6f, 1.1f);
			Dot.StartSize = Kind == EFx::Ring ? 46.f : FMath::FRandRange(34.f, 74.f);
			Dot.EndSize = Kind == EFx::Ring ? 150.f : 8.f;
			Dot.Spin = FMath::FRandRange(-220.f, 220.f);
			Dot.Gravity = Kind == EFx::Shard || Kind == EFx::Feather ? 160.f : 0.f;
			Dot.Color = FLinearColor(Color.R * Bright, Color.G * Bright, Color.B * Bright, 0.85f);
			Stage->Fx->Emit(Kind, Dot);
		}
	}
}

void AFlapGameMode::OnKnock(const FHitResult& Hit, float Knock)
{
	const FVector2D At(Hit.ImpactPoint.X, Hit.ImpactPoint.Z);
	const float Power = FMath::Clamp(Knock / 1300.f, 0.25f, 1.25f);
	UArt& Art = UArt::Get(this);
	if (ActivePower == TEXT("comet") || ActivePower == TEXT("thunder"))
	{
		const bool bComet = ActivePower == TEXT("comet");
		Blasts.Add({ RealClock, At, FlapRules::BlastRadius * (bComet ? 0.8f : 1.05f), FlapRules::BlastDamage, PowerColor(ActivePower) });
		ActivePower.Reset();
		Bird->Aura.A = 0.f;
		Bird->Body->SetEnableGravity(true);
	}
	Stage->Fx->Impact(At, FVector2D(Hit.ImpactNormal.X, Hit.ImpactNormal.Z), Cream, Power);
	Stage->Shake(0.35f * Power);
	if (Knock > 420.f)
	{
		Stage->Fx->Feathers(Bird->Spot(), int32(6 * Power) + 2, 480.f);
		Art.Play(TEXT("cry"), 0.5f, 1.25f);
	}
	const AActor* Other = Hit.GetActor();
	if (!Cast<ABlock>(Other))
	{
		Art.Play(TEXT("stone"), 0.55f * Power, 1.2f);
	}
}

void AFlapGameMode::UpdateFear()
{
	for (ABlock* Block : Blocks())
	{
		if (Block->IsVillain())
		{
			const bool bNear = State == EFlapState::Flying && Bird && FVector2D::Distance(Bird->Spot(), Block->Spot()) < 950.f;
			const bool bWasScared = Block->bScared;
			Block->bScared = bNear || RealClock - LastHitAt < 1.6f;
			if (Block->bScared && !bWasScared && Block->Kind == EBlockKind::Target)
			{
				UArt::Get(this).Play(TEXT("yelp"), 0.45f, 1.15f);
				Block->Jolt(4.f, false);
			}
		}
	}
}

void AFlapGameMode::UpdateFlight(float DeltaSeconds)
{
	const FVector2D Spot = Bird->Spot();
	FlightTime += DeltaSeconds;
	for (const FWindDef& Wind : Level().Winds)
	{
		if (FMath::Abs(Spot.X - Wind.X) < Wind.Width * 0.5f && Spot.Y < Wind.Height)
		{
			Bird->Body->AddForce(FVector(0.f, 0.f, 980.f * Wind.Lift), NAME_None, true);
		}
	}
	RestTime = Bird->Velocity().Size() < FlapRules::RestSpeed ? RestTime + DeltaSeconds : 0.f;
	const bool bGone = Spot.X < LeftEdge - 300.f || Spot.X > RightEdge + 900.f;
	if (bGone || RestTime > FlapRules::RestSeconds || FlightTime > FlapRules::MaxFlightSeconds)
	{
		RetireBird();
		SettleTime = 0.f;
		Enter(EFlapState::Settling);
	}
}

// ---------------------------------------------------------------- damage

void AFlapGameMode::HandleBlockHit(ABlock* Block, float Damage, bool bByBird)
{
	// Blocks settle at the start, and only play should break things.
	if ((State != EFlapState::Flying && State != EFlapState::Settling && State != EFlapState::Won) || Block->Health <= 0.f)
	{
		return;
	}
	if (ActivePower == TEXT("phoenix") && bByBird)
	{
		Damage *= 2.f;
	}
	if (bByBird && Bird && HasPerk(TEXT("feather")))
	{
		Damage *= FlapRules::FlapBonus(Bird->FlapsLeft, FlapRules::HeavyFeather) / FlapRules::FlapBonus(Bird->FlapsLeft);
	}
	if (Block->bFloating)
	{
		Stage->Fx->Puff(Block->Spot() + FVector2D(0.f, 170.f), FLinearColor(1.f, 0.75f, 0.7f, 0.8f), 8, 300.f, 110.f);
		UArt::Get(this).Play(TEXT("click"), 1.f, 0.7f);
		Block->Drop();
	}
	LastHitAt = RealClock;
	if (Block->Kind == EBlockKind::King)
	{
		HitKing(Block, bByBird && Damage >= FlapRules::KingMinDamage);
		return;
	}
	Block->Jolt(Damage * 0.35f);
	Stage->Shake(FMath::Min(Damage * 0.012f, 0.3f));
	Block->Health -= Damage;
	if (Block->Health <= 0.f)
	{
		if (Damage >= FlapRules::BigHitDamage && bByBird)
		{
			SlowMo(FlapRules::SlowMoScale, 0.16f);
			Stage->Shock(Block->Spot(), 0.7f);
		}
		BreakBlock(Block);
	}
	else if (Damage > 4.f)
	{
		UArt::Get(this).Play(Block->Material.Sound, 0.3f, 1.3f);
	}
}

void AFlapGameMode::HitKing(ABlock* King, bool bCounts)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bCounts || Now < King->GraceUntil)
	{
		return;
	}
	King->GraceUntil = Now + FlapRules::KingGrace;
	King->Jolt(8.f);
	King->Health -= 1.f;
	const FVector2D At = King->Spot();
	UArt& Art = UArt::Get(this);
	Art.Play(TEXT("roar"));
	Stage->Shake(0.8f);
	Stage->Shock(At, 1.3f);
	SlowMo(0.2f, 0.45f);
	Score += 1000;
	if (King->Health <= 0.f)
	{
		BreakBlock(King);
		return;
	}
	Stage->Fx->Explosion(At, 200.f, Coral);
	WhiteFlash = 0.18f;
	Popup(At + FVector2D(0.f, 190.f), TEXT("ROYAL HIT!"), Gold, 96.f);
	const TArray<FRingDef>& Spots = Level().KingSpots;
	if (!Spots.IsEmpty())
	{
		const FRingDef Next = Spots[KingSpot++ % Spots.Num()];
		// Moving a body inside its own collision callback is not allowed, so wait for the next tick.
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(King, [this, King, Next]()
		{
			Stage->Fx->Puff(King->Spot(), FLinearColor(0.3f, 0.14f, 0.5f, 0.8f), 14, 380.f, 220.f);
			King->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
			King->Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
			King->SetActorLocationAndRotation(FVector(Next.X, 0.f, Next.Z), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
			Stage->Fx->Explosion(FVector2D(Next.X, Next.Z), 200.f, Volt);
			Stage->Fx->Sparkle(FVector2D(Next.X, Next.Z), Volt, 14, 500.f);
		}));
	}
}

void AFlapGameMode::BreakBlock(ABlock* Block)
{
	static const TCHAR* const Cheers[] = { TEXT("SMASH!"), TEXT("DOUBLE SMASH!"), TEXT("TRIPLE SMASH!"), TEXT("MEGA SMASH!"), TEXT("TOTAL CHAOS!") };
	const FVector2D At = Block->Spot();
	const FVector V = Block->Body->GetPhysicsLinearVelocity();
	const EBlockKind Kind = Block->Kind;
	const bool bVillain = Block->IsVillain();
	const FMaterialDef Material = Block->Material;
	const FVector2D Size = Block->Size;
	UArt& Art = UArt::Get(this);
	Block->Health = 0.f;
	Block->Destroy();
	const FVector2D Push(V.X, V.Z);
	if (bVillain)
	{
		Art.Play(TEXT("yelp"), 1.f, Kind == EBlockKind::King ? 0.6f : 0.9f);
		Stage->Fx->Explosion(At, 210.f, Gold);
		Stage->Fx->Sparkle(At, Gold, 24, 760.f);
		Stage->Fx->Puff(At, FLinearColor(1.f, 0.45f, 0.5f, 0.75f), 12, 330.f, 170.f);
		Stage->Shake(0.55f);
		Stage->Shock(At, 1.f);
		Score += 2000;
		Popup(At + FVector2D(0.f, 120.f), TEXT("GOTCHA!"), Coral, 92.f);
		if (--TargetsLeft == 0)
		{
			Win(At);
		}
		return;
	}
	Stage->Fx->Shatter(At, Size, Push, Hex(Material.Color));
	Art.Play(Material.Sound, 0.85f);
	if (Kind == EBlockKind::Barrel)
	{
		// A short fuse makes chains ripple instead of going off at once.
		Blasts.Add({ RealClock + 0.10f, At, FlapRules::BlastRadius, FlapRules::BlastDamage, Fire });
		return;
	}
	++Combo;
	Score += 100 * Combo;
	Stage->Shake(0.16f);
	if (Combo >= 1 && (Combo - 1) % 2 == 0)
	{
		const int32 Rank = FMath::Min((Combo - 1) / 2, int32(UE_ARRAY_COUNT(Cheers)) - 1);
		Popup(At + FVector2D(0.f, 90.f), Cheers[Rank], FMath::Lerp(Cream, Gold, Rank / 4.f), 52.f + Rank * 11.f, true);
	}
}

void AFlapGameMode::Blast(const FBlast& Planned)
{
	FBlast B = Planned;
	B.Radius *= HasPerk(TEXT("blast")) ? FlapRules::BigBlast : 1.f;
	UArt::Get(this).Play(TEXT("boom"));
	Stage->Fx->Explosion(B.At, B.Radius, B.Color);
	Stage->Shake(0.75f);
	Stage->Shock(B.At, 1.5f);
	SlowMo(0.35f, 0.12f);
	WhiteFlash = FMath::Max(WhiteFlash, 0.12f);
	LastHitAt = RealClock;
	for (ABlock* Block : Blocks())
	{
		// Measure to the nearest edge, so long beams feel the blast too.
		const FVector2D Gap = (Block->Spot() - B.At).GetAbs() - Block->Size * 0.5f;
		const float Strength = FlapRules::Falloff(float(FVector2D(FMath::Max(Gap.X, 0.0), FMath::Max(Gap.Y, 0.0)).Size()), B.Radius);
		if (Strength > 0.f)
		{
			Block->Push(ToWorld(B.At), Strength * FlapRules::BlastSpeed);
			HandleBlockHit(Block, Strength * B.Damage, true);
		}
	}
}

void AFlapGameMode::Win(const FVector2D& LastSpot)
{
	Enter(EFlapState::Won);
	FocusSpot = LastSpot;
	Stars = FlapRules::Stars(BirdsLeft);
	Score += BirdsLeft * 3000;
	WhiteFlash = 0.3f;
	SlowMo(0.16f, 0.95f);
	UArt& Art = UArt::Get(this);
	Art.Music(Level().World, 0.18f);
	Art.Play(TEXT("win"), 0.95f);
	int32& Best = Progress->BestStars.FindOrAdd(Level().Name);
	Best = FMath::Max(Best, Stars);
	const FRewardDef* Reward = Catalog.FindReward(Level().RewardId);
	if (Reward && !Progress->UnlockedRewards.Contains(Reward->Id))
	{
		JustUnlocked = Reward;
		if (bPersist) // The bot always plays as a new player.
		{
			Progress->UnlockedRewards.Add(Reward->Id);
			if (Reward->Kind == TEXT("power"))
			{
				EquippedId = Progress->Equipped = Reward->Id;
			}
			else if (Reward->Kind != TEXT("perk"))
			{
				Progress->Worn.Add(Reward->Kind, Reward->Id); // Put on at once, so the player sees the prize.
				WearOutfit();
			}
		}
	}
	Save();
	UE_LOG(LogFlap, Log, TEXT("Won '%s' with %d stars, reward: %s"), *Level().Name, Stars, JustUnlocked ? *JustUnlocked->Name : TEXT("none"));
}

// ---------------------------------------------------------------- every frame

void AFlapGameMode::Popup(const FVector2D& At, const FString& Text, const FLinearColor& Color, float Size, bool bCheer)
{
	// A better cheer replaces the last one, and the same words never show twice.
	Popups.RemoveAll([&](const FPopup& P) { return P.Text == Text.ToUpper() || (bCheer && P.bCheer); });
	// Stack on top of words that are still fresh, so every one can be read.
	FVector2D Free = At;
	for (int32 Try = 0; Try < Popups.Num(); ++Try)
	{
		const FPopup* Blocking = Popups.FindByPredicate([&Free](const FPopup& P)
		{
			return P.Age < 0.95f && FMath::Abs(P.At.X - Free.X) < 700.f && FMath::Abs(P.At.Y - Free.Y) < 125.f;
		});
		if (!Blocking)
		{
			break;
		}
		Free.Y = Blocking->At.Y + 130.f;
	}
	Popups.Add({ Free, Text.ToUpper(), Color, Size, bCheer });
}

void AFlapGameMode::SlowMo(float Scale, float RealSeconds)
{
	SlowLeft = FMath::Max(SlowLeft, RealSeconds);
	UGameplayStatics::SetGlobalTimeDilation(this, FMath::Min(Scale, UGameplayStatics::GetGlobalTimeDilation(this)));
}

void AFlapGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Stage)
	{
		return;
	}
	const float Real = DeltaSeconds / FMath::Max(UGameplayStatics::GetGlobalTimeDilation(this), 0.01f);
	RealClock += Real;
	StateClock += Real;
	WhiteFlash = FMath::Max(0.f, WhiteFlash - Real * 3.f);
	if (SlowLeft > 0.f && (SlowLeft -= Real) <= 0.f)
	{
		UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	}
	for (FPopup& P : Popups)
	{
		P.Age += Real;
	}
	Popups.RemoveAll([](const FPopup& P) { return P.Age > 1.25f; });

	for (int32 i = Blasts.Num() - 1; i >= 0; --i)
	{
		if (RealClock >= Blasts[i].Due)
		{
			const FBlast Now = Blasts[i];
			Blasts.RemoveAt(i);
			Blast(Now);
		}
	}
	UpdateRings();
	UpdateGadgets();
	UpdateFear();
	Stage->DrawSling(SlingSpot(), Bird && State != EFlapState::Flying ? Bird->Spot() : SlingSpot(), Bird && State == EFlapState::Aiming && Pull.Size() > 5.f);

	switch (State)
	{
	case EFlapState::Intro:
		if (StateClock > IntroSeconds)
		{
			Enter(EFlapState::Aiming);
		}
		break;
	case EFlapState::Aiming:
		DrawAim();
		break;
	case EFlapState::Won:
		if (Bird && StateClock > 1.1f)
		{
			Bird->Celebrate();
		}
		break;
	case EFlapState::Flying:
		DrawTrail(DeltaSeconds);
		UpdatePower(DeltaSeconds);
		UpdateFlight(DeltaSeconds);
		break;
	case EFlapState::Settling:
		SettleTime += DeltaSeconds;
		if (SettleTime > FlapRules::SettleSeconds && Blasts.IsEmpty())
		{
			if (BirdsLeft > 0)
			{
				SpawnBird();
				Stage->Fx->Puff(SlingSpot(), FLinearColor(1.f, 1.f, 1.f, 0.6f), 8, 240.f, 120.f);
				UArt::Get(this).Play(TEXT("flap"), 0.5f);
				Enter(EFlapState::Aiming);
			}
			else
			{
				Enter(EFlapState::Lost);
				UArt::Get(this).Music(Level().World, 0.2f);
				UArt::Get(this).Play(TEXT("lose"), 0.9f);
			}
		}
		break;
	default: break;
	}
	UpdateView();
}

void AFlapGameMode::UpdateView()
{
	const FVector2D Wide((LeftEdge + RightEdge) * 0.5f, 640.f);
	const float WideWidth = RightEdge - LeftEdge;
	switch (State)
	{
	case EFlapState::Intro:
		if (StateClock > IntroSeconds * 0.45f)
		{
			Stage->Frame(Wide, WideWidth, 3.2f);
		}
		break;
	case EFlapState::Aiming:
		Stage->Frame(Wide - FVector2D(Pull.Size() * 0.25f, 0.f), WideWidth - float(Pull.Size()) * 0.35f, 3.2f);
		break;
	case EFlapState::Flying:
	{
		const FVector2D Spot = Bird->Spot();
		const FVector2D Lead = Bird->Velocity() * 0.22f;
		Stage->Frame(FVector2D(FMath::Clamp(Spot.X + 260.f + Lead.X, LeftEdge + 1050.f, RightEdge - 850.f), Spot.Y * 0.75f + 160.f), WideWidth * 0.74f, 3.4f);
		break;
	}
	case EFlapState::Settling:
		Stage->Frame(FVector2D(RightEdge - 900.f, 500.f), WideWidth * 0.72f, 2.f);
		break;
	case EFlapState::Won:
		Stage->Frame(FocusSpot + FVector2D(0.f, 60.f), StateClock < 1.f ? 1150.f : 1900.f, StateClock < 1.f ? 7.f : 1.6f);
		if (StateClock > 1.f && FMath::RandHelper(7) == 0)
		{
			Stage->Fx->Sparkle(FocusSpot + FVector2D(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(0.f, 700.f)), Gold, 5, 380.f);
		}
		break;
	default: break;
	}
}
