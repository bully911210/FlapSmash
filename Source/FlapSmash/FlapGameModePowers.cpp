// The four powers, the extra birds they make, and the upgrades that lean on them.
#include "FlapGameMode.h"

#include "Art.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "FlapRules.h"
#include "Pieces.h"
#include "Stage.h"

namespace
{
	const FLinearColor PowerFire(1.f, 0.36f, 0.07f);
	const FLinearColor PowerIce(0.35f, 0.85f, 1.f);
	const FLinearColor PowerVolt(0.62f, 0.42f, 1.f);
	const FLinearColor PowerVoid(1.f, 0.22f, 0.78f);
	constexpr int32 MostBirds = 14;
	constexpr float PowerGap = 0.22f;

	FLinearColor Brighter(const FLinearColor& C, float By, float Alpha) { return FLinearColor(C.R * By, C.G * By, C.B * By, Alpha); }
	FVector InWorld(const FVector2D& Spot) { return FVector(Spot.X, 0.f, Spot.Y); }

	/** Toward the pointer, or straight on when it sits right on the bird. */
	FVector2D Heading(const FVector2D& From, const FVector2D& To, const FVector2D& Otherwise)
	{
		return FVector2D::Distance(From, To) > 1.0 ? (To - From).GetSafeNormal() : Otherwise.GetSafeNormal();
	}

	/** From a spot to the nearest edge of a block, so long beams count too. */
	float EdgeGap(const ABlock& Block, const FVector2D& From)
	{
		const FVector2D Gap = (Block.Spot() - From).GetAbs() - Block.Size * 0.5f;
		return float(FVector2D(FMath::Max(Gap.X, 0.0), FMath::Max(Gap.Y, 0.0)).Size());
	}
}

TArray<FString> AFlapGameMode::PowersNow() const
{
	if (Run.bOn)
	{
		return Run.Powers;
	}
	return Equipped() ? TArray<FString>{ Equipped()->Power } : TArray<FString>();
}

int32 AFlapGameMode::PowerUses(const FString& Power) const
{
	return (Power == TEXT("thunder") ? FlapRules::Dashes : 1) + Up(TEXT("charge"));
}

int32 AFlapGameMode::PowerUsesLeft() const
{
	int32 Most = 0;
	for (const FString& Power : PowersNow())
	{
		Most = FMath::Max(Most, PowerUses(Power) - PowerUsed);
	}
	return Most;
}

TArray<ABird*> AFlapGameMode::Flyers() const
{
	TArray<ABird*> All;
	if (Bird)
	{
		All.Add(Bird);
	}
	for (ABird* Extra : Flock)
	{
		All.Add(Extra);
	}
	return All;
}

ABird* AFlapGameMode::AddFlyer(const FVector2D& At, const FVector2D& Velocity, float Size)
{
	if (Flock.Num() + 1 >= MostBirds)
	{
		return nullptr;
	}
	ABird* Extra = GetWorld()->SpawnActor<ABird>(InWorld(At), FRotator::ZeroRotator);
	Extra->SetActorScale3D(FVector(Size));
	Extra->FlapsLeft = Bird ? Bird->FlapsLeft : 0;
	Extra->Dress(Worn(TEXT("hat")), Worn(TEXT("skin")));
	Extra->OnKnock = [this, Extra](const FHitResult& Hit, float Knock) { OnKnock(*Extra, Hit, Knock); };
	Extra->Launch(Velocity);
	Flock.Add(Extra);
	LevelActors.Add(Extra);
	return Extra;
}

void AFlapGameMode::UsePower(const FVector2D& AimAt)
{
	if (State != EFlapState::Flying || !Bird || !bPowerReady || RealClock < PowerRest)
	{
		return;
	}
	PowerRest = RealClock + PowerGap;
	const TArray<FString> Now = PowersNow().FilterByPredicate([this](const FString& P) { return PowerUses(P) > PowerUsed; });
	++PowerUsed;
	bPowerReady = PowerUsesLeft() > 0;
	// The flock comes first, so that a fused power reaches every bird in it.
	if (Now.Contains(TEXT("frost"))) { UseFlock(AimAt); }
	if (Now.Contains(TEXT("thunder"))) { UseDash(AimAt); }
	if (Now.Contains(TEXT("comet"))) { UseComet(AimAt); }
	if (Now.Contains(TEXT("hole"))) { UseHole(AimAt); }
	if (Now.Num() > 1)
	{
		Popup(Bird->Spot() + FVector2D(0.f, 130.f), TEXT("FUSION!"), FLinearColor(1.f, 0.72f, 0.16f), 96.f);
	}
}

void AFlapGameMode::PowerBurst(const FVector2D& At, const FLinearColor& Color, const FString& Name)
{
	Stage->Shake(0.4f);
	Stage->Shock(At, 1.1f);
	Stage->Fx->Sparkle(At, Color, 16, 700.f);
	FParticle Burst;
	Burst.Position = At;
	Burst.Life = 0.35f;
	Burst.StartSize = 620.f;
	Burst.EndSize = 160.f;
	Burst.Color = Brighter(Color, 1.1f, 0.7f);
	Stage->Fx->Emit(EFx::Star, Burst);
	Burst.StartSize = 90.f;
	Burst.EndSize = 640.f;
	Stage->Fx->Emit(EFx::Ring, Burst);
	Popup(At + FVector2D(0.f, 130.f), Name, Color, 74.f);
}

void AFlapGameMode::UseComet(const FVector2D& AimAt)
{
	UArt::Get(this).Play(TEXT("power"));
	SlowMo(0.3f, 0.22f);
	PowerBurst(Bird->Spot(), PowerFire, TEXT("EMBER COMET"));
	for (ABird* B : Flyers())
	{
		const FVector2D Way = (AimAt - B->Spot()).GetSafeNormal();
		B->Aura = PowerFire;
		B->PowerTime = 0.f;
		B->bComet = true;
		B->SetVelocity(FVector2D(FMath::Max(Way.X, 0.15), Way.Y).GetSafeNormal() * FlapRules::CometSpeed); // Never backwards.
		B->Body->SetEnableGravity(false);
	}
}

/** One bird becomes a fan of ice birds. Each freezes what it hits, then the ice cracks. */
void AFlapGameMode::UseFlock(const FVector2D& AimAt)
{
	const FVector2D At = Bird->Spot();
	UArt::Get(this).Play(TEXT("split"));
	UArt::Get(this).Play(TEXT("ice"), 0.6f, 1.3f);
	SlowMo(0.18f, 0.32f);
	PowerBurst(At, PowerIce, TEXT("FROST FLOCK"));
	Stage->Fx->Explosion(At, 190.f, PowerIce);
	Stage->Fx->Feathers(At, 16, 700.f);
	const FVector2D Way = Heading(At, AimAt, Bird->Velocity());
	const float Speed = FMath::Max(float(Bird->Velocity().Size()), FlapRules::FlockSpeed);
	const int32 Extra = FlapRules::FlockExtra + 2 * Up(TEXT("blizzard"));
	Bird->SetVelocity(Way * Speed);
	for (int32 i = 0; i < Extra; ++i)
	{
		const float Side = i % 2 ? -1.f : 1.f;
		AddFlyer(At, Way.GetRotated(Side * (i / 2 + 1) * FlapRules::FlockSpread) * Speed * (1.f - 0.03f * i), 0.8f);
	}
	for (ABird* B : Flyers())
	{
		B->bIce = true;
		B->bKnocked = false;
		B->Aura = PowerIce;
		B->PowerTime = 0.f;
	}
}

/** Blinks toward the pointer, cutting through everything but stone, and lightning jumps on from there. */
void AFlapGameMode::UseDash(const FVector2D& AimAt)
{
	UArt& Art = UArt::Get(this);
	Art.Play(TEXT("zap"), 1.f, 1.f + 0.12f * PowerUsed);
	SlowMo(0.12f, 0.16f);
	for (ABird* B : Flyers())
	{
		const FVector2D From = B->Spot();
		const FVector2D Way = Heading(From, AimAt, B->Velocity());
		FVector2D To = From + Way * FMath::Clamp(float(FVector2D::Distance(AimAt, From)), FlapRules::DashShortest, FlapRules::DashLongest);
		To.Y = FMath::Max(To.Y, double(FlapRules::BirdRadius + 5.f));
		FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
		FHitResult Wall;
		if (GetWorld()->SweepSingleByObjectType(Wall, InWorld(From), InWorld(To), FQuat::Identity, Solid, FCollisionShape::MakeSphere(40.f)) && !Wall.bStartPenetrating)
		{
			To = FVector2D(Wall.Location.X, Wall.Location.Z) - Way * 12.f;
		}
		Bolts.Add({ From, To, 0.f, 1.5f });
		TSet<ABlock*> Struck;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(float(FVector2D::Distance(From, To)) / 40.f));
		for (int32 i = 0; i <= Steps; ++i)
		{
			const FVector2D Spot = FMath::Lerp(From, To, double(i) / Steps);
			for (ABlock* Block : Blocks())
			{
				if (!Struck.Contains(Block) && EdgeGap(*Block, Spot) < FlapRules::BirdRadius + 14.f)
				{
					Struck.Add(Block);
					Block->Push(InWorld(Block->Spot() - Way * 100.f), FlapRules::DashPush);
					Stage->Fx->Impact(Block->Spot(), -Way, PowerVolt, 0.8f);
					HandleBlockHit(Block, FlapRules::DashDamage, true);
				}
			}
		}
		for (int32 i = 0; i < 5; ++i)
		{
			FParticle Ghost; // Leaves light hanging along the path.
			Ghost.Position = FMath::Lerp(From, To, i / 5.0);
			Ghost.Life = 0.25f + 0.05f * i;
			Ghost.StartSize = 210.f;
			Ghost.EndSize = 30.f;
			Ghost.Color = Brighter(PowerVolt, 1.6f, 0.5f);
			Stage->Fx->Emit(EFx::Glow, Ghost);
		}
		B->SetActorLocation(InWorld(To), false, nullptr, ETeleportType::TeleportPhysics);
		B->SetVelocity(Way * FlapRules::DashExitSpeed + FVector2D(0.f, 260.f)); // Hangs a moment, ready for the next dash.
		B->Aura = PowerVolt;
		B->PowerTime = 0.9f;
		Chain(To, FlapRules::ChainJumps + 3 * Up(TEXT("storm")), FlapRules::ChainDamage, Struck);
		if (B == Bird)
		{
			TrailSpot = To;
			PowerBurst(To, PowerVolt, TEXT("THUNDER DASH"));
		}
	}
}

/** Lightning that hops from block to block, villains first. */
void AFlapGameMode::Chain(const FVector2D& From, int32 Jumps, float Damage, TSet<ABlock*> Struck)
{
	FVector2D At = From;
	for (int32 Jump = 0; Jump < Jumps; ++Jump)
	{
		ABlock* Next = nullptr;
		float Best = FlapRules::ChainReach;
		for (ABlock* Block : Blocks())
		{
			const float Gap = EdgeGap(*Block, At) * (Block->IsVillain() ? 0.4f : 1.f);
			if (!Struck.Contains(Block) && Gap < Best)
			{
				Best = Gap;
				Next = Block;
			}
		}
		if (!Next)
		{
			return;
		}
		Struck.Add(Next);
		Bolts.Add({ At, Next->Spot(), -0.05f * Jump, 0.9f });
		At = Next->Spot();
		Stage->Fx->Sparkle(At, PowerVolt, 5, 420.f);
		Next->Push(InWorld(At - FVector2D(60.f, 40.f)), 260.f);
		HandleBlockHit(Next, Damage, true);
	}
}

void AFlapGameMode::UseHole(const FVector2D& AimAt)
{
	const FVector2D From = Bird->Spot();
	const FVector2D At(AimAt.X, FMath::Clamp(AimAt.Y, 120.0, 1500.0));
	UArt::Get(this).Play(TEXT("hole"));
	SlowMo(0.22f, 0.35f);
	PowerBurst(From, PowerVoid, TEXT("BLACK HOLE"));
	for (int32 i = 0; i < 14; ++i)
	{
		FParticle Thrown;
		Thrown.Position = FMath::Lerp(From, At, i / 14.0);
		Thrown.Life = 0.2f + 0.02f * i;
		Thrown.StartSize = 90.f;
		Thrown.Color = Brighter(PowerVoid, 2.f, 0.8f);
		Stage->Fx->Emit(EFx::Star, Thrown);
	}
	Bird->Aura = PowerVoid;
	Bird->PowerTime = 0.f;
	OpenHole(At, 1.f + 0.25f * Up(TEXT("nova")));
}

void AFlapGameMode::OpenHole(const FVector2D& At, float Size)
{
	Holes.Add({ At, 0.f, 0.f, Size });
	Stage->Shock(At, 1.6f * Size);
	Stage->Shake(0.4f);
}

void AFlapGameMode::UpdateHoles(float DeltaSeconds)
{
	for (int32 i = Holes.Num() - 1; i >= 0; --i)
	{
		FHole& Hole = Holes[i];
		Hole.Age += DeltaSeconds;
		const FVector2D At = Hole.At;
		const float Reach = FlapRules::HoleReach * Hole.Size;
		const bool bBite = Hole.Age >= Hole.NextBite;
		if (bBite)
		{
			Hole.NextBite = Hole.Age + 0.14f;
			Stage->Shock(At, 0.35f);
			Stage->Shake(0.1f);
		}
		const float Size = Hole.Size, Age = Hole.Age;
		for (ABlock* Block : Blocks())
		{
			const float Gap = EdgeGap(*Block, At);
			if (Gap > Reach)
			{
				continue;
			}
			Block->Drop();
			const FVector2D In = (At - Block->Spot()).GetSafeNormal();
			const float Tug = FlapRules::HolePull * (1.f - 0.6f * Gap / Reach) * FMath::Min(Age * 3.f, 1.f);
			const FVector2D Force = In * Tug + FVector2D(-In.Y, In.X) * Tug * 0.28f; // A little sideways, so things swirl.
			Block->Body->AddForce(FVector(Force.X, 0.f, Force.Y - GetWorld()->GetGravityZ()), NAME_None, true);
			if (bBite && Gap < 110.f * Size)
			{
				HandleBlockHit(Block, FlapRules::HoleBite, false);
				Block->Calm(); // Many small bites would bleach it white.
			}
		}
		DrawHole(At, Size, Age);
		if (Age > FlapRules::HoleSeconds)
		{
			UArt::Get(this).Play(TEXT("nova"));
			Blasts.Add({ RealClock, At, FlapRules::BlastRadius * 1.25f * Size, FlapRules::BlastDamage * 1.2f, PowerVoid });
			Stage->Shock(At, 2.2f);
			SlowMo(0.15f, 0.4f);
			Holes.RemoveAt(i);
		}
	}
}

void AFlapGameMode::DrawHole(const FVector2D& At, float Size, float Age)
{
	AFx& Fx = *Stage->Fx;
	// Swells open, shivers, and shrinks to a point just before it blows.
	const float Open = FMath::Min(Age / 0.25f, 1.f) * (1.f - FMath::Clamp((Age - FlapRules::HoleSeconds + 0.14f) / 0.14f, 0.f, 0.85f));
	const float Wide = 250.f * Size * Open * (1.f + 0.04f * FMath::Sin(Age * 47.f));
	Fx.Draw(EFx::Glow, At, Wide * 4.2f, Brighter(PowerVoid, 0.8f, 0.45f));
	Fx.Draw(EFx::Glow, At, Wide * 2.3f, Brighter(PowerVolt, 1.5f, 0.6f));
	for (int32 i = 0; i < 3; ++i)
	{
		Fx.Draw(EFx::Core, At, Wide * (1.25f - 0.1f * i), FLinearColor(0.004f, 0.f, 0.01f, 1.f));
	}
	Fx.Draw(EFx::Ring, At, Wide * 1.35f, FLinearColor(2.6f, 1.5f, 2.2f, 1.f), Age * 200.f);
	Fx.Draw(EFx::Ring, At, Wide * 0.85f, Brighter(PowerVoid, 2.4f, 0.9f), 14.f, 2.9f);
	for (int32 i = 0; i < 4; ++i)
	{
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const FVector2D Out(FMath::Cos(Angle), FMath::Sin(Angle));
		FParticle In;
		In.Position = At + Out * FMath::FRandRange(260.f, 560.f) * Size;
		In.Life = 0.32f;
		In.Velocity = (At - In.Position) / In.Life + FVector2D(-Out.Y, Out.X) * 420.f;
		In.StartSize = FMath::FRandRange(18.f, 40.f);
		In.Streak = 0.004f;
		In.Color = Brighter(i % 2 ? PowerVoid : PowerVolt, 2.4f, 0.9f);
		Fx.Emit(EFx::Spark, In);
	}
}

/** Jagged light, redrawn every frame so it crackles. */
void AFlapGameMode::DrawBolts(float DeltaSeconds)
{
	constexpr float Life = 0.3f;
	for (FBolt& Bolt : Bolts)
	{
		Bolt.Age += DeltaSeconds;
		if (Bolt.Age < 0.f)
		{
			continue;
		}
		const float Fade = 1.f - FMath::Clamp(Bolt.Age / Life, 0.f, 1.f);
		const FVector2D Path = Bolt.To - Bolt.From;
		const FVector2D Side = FVector2D(-Path.Y, Path.X).GetSafeNormal();
		const int32 Parts = FMath::Clamp(int32(Path.Size() / 55.0), 2, 16);
		FVector2D Last = Bolt.From;
		for (int32 i = 1; i <= Parts; ++i)
		{
			const FVector2D Next = Bolt.From + Path * (double(i) / Parts) + (i < Parts ? Side * FMath::FRandRange(-34.f, 34.f) : FVector2D::ZeroVector);
			const FVector2D Bit = Next - Last;
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Bit.Y, Bit.X));
			const FVector2D Middle = (Last + Next) * 0.5;
			for (const float Thick : { 74.f, 30.f })
			{
				const float Tall = Thick * Bolt.Width * (0.4f + 0.6f * Fade);
				Stage->Fx->Draw(EFx::Glow, Middle, Tall, Thick > 40.f ? Brighter(PowerVolt, 1.8f, 0.7f * Fade) : FLinearColor(3.f, 2.8f, 3.4f, Fade), Angle, float(Bit.Size()) * 1.8f / Tall);
			}
			Last = Next;
		}
	}
	Bolts.RemoveAll([](const FBolt& B) { return B.Age > Life; });
}

void AFlapGameMode::IceBurst(const FVector2D& At, float Radius)
{
	UArt::Get(this).Play(TEXT("ice"), 0.9f);
	Stage->Fx->Explosion(At, Radius * 0.7f, PowerIce);
	Stage->Shake(0.25f);
	bool bAny = false;
	for (ABlock* Block : Blocks())
	{
		if (Block->Kind != EBlockKind::King && EdgeGap(*Block, At) < Radius)
		{
			Block->Freeze();
			Stage->Fx->Sparkle(Block->Spot(), PowerIce, 3, 180.f);
			bAny = true;
		}
	}
	if (bAny)
	{
		Blasts.Add({ RealClock + FlapRules::IceWait, At, Radius * 1.15f, FlapRules::IceDamage, PowerIce, true }); // A beat to see the ice, then it cracks.
	}
}

/** What a bird sets off when it hits something. The first hit counts most. */
void AFlapGameMode::KnockPowers(ABird& B, const FVector2D& At)
{
	if (B.bComet)
	{
		B.bComet = false;
		B.Aura.A = 0.f;
		B.Body->SetEnableGravity(true);
		Blasts.Add({ RealClock, At, FlapRules::BlastRadius * 0.8f, FlapRules::BlastDamage, PowerFire });
		for (int32 i = 0; i < 3 * Up(TEXT("meteor")); ++i)
		{
			const FVector2D Spot = At + FVector2D(PlayDice.FRandRange(-420.f, 520.f), PlayDice.FRandRange(0.f, 260.f)); // Where it lands changes the level, so not the look's dice.
			Blasts.Add({ RealClock + 0.16f * (i + 1), Spot, FlapRules::BlastRadius * 0.55f, FlapRules::BlastDamage * 0.6f, PowerFire });
			FParticle Rock;
			Rock.Life = 0.16f * (i + 1);
			Rock.Velocity = FVector2D(900.f, -2600.f);
			Rock.Position = Spot - Rock.Velocity * Rock.Life;
			Rock.StartSize = Rock.EndSize = 90.f;
			Rock.Streak = 0.0015f;
			Rock.Color = Brighter(PowerFire, 3.f, 1.f);
			Stage->Fx->Emit(EFx::Glow, Rock);
		}
	}
	if (B.bIce)
	{
		B.bIce = false;
		B.Aura.A = 0.f;
		IceBurst(At, FlapRules::IceRadius);
	}
	if (B.bKnocked)
	{
		return;
	}
	B.bKnocked = true;
	if (const int32 Hot = Up(TEXT("hot")))
	{
		Blasts.Add({ RealClock, At, FlapRules::BlastRadius * (0.45f + 0.15f * Hot), FlapRules::BlastDamage * 0.5f, PowerFire });
	}
	if (Up(TEXT("cold")))
	{
		IceBurst(At, FlapRules::IceRadius * 0.8f);
	}
	if (Up(TEXT("horizon")) && Holes.Num() < 3)
	{
		OpenHole(At + FVector2D(0.f, 90.f), 0.6f);
	}
}

void AFlapGameMode::UpdatePower(float DeltaSeconds)
{
	for (ABird* B : Flyers())
	{
		if (B->Aura.A <= 0.f)
		{
			continue;
		}
		B->PowerTime += DeltaSeconds;
		const float Fade = B->bIce ? 1.f : FMath::Clamp(1.8f - B->PowerTime, 0.f, 1.f);
		B->Aura.A = Fade;
		if (B->bComet && B->PowerTime > 0.9f)
		{
			B->Body->SetEnableGravity(true);
		}
		const FLinearColor Color = B->Aura;
		const FVector2D At = B->Spot();
		Stage->Fx->Draw(EFx::Glow, At, 330.f, Brighter(Color, 1.6f, 0.4f * Fade));
		for (int32 i = 0; i < (Flock.Num() > 3 ? 1 : 2); ++i)
		{
			FParticle Flame;
			Flame.Position = At + FVector2D(FMath::FRandRange(-34.f, 34.f), FMath::FRandRange(-34.f, 34.f));
			Flame.Velocity = B->Velocity() * 0.12f + FVector2D(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-60.f, 130.f));
			Flame.Life = FMath::FRandRange(0.25f, 0.6f);
			Flame.StartSize = FMath::FRandRange(80.f, 190.f);
			Flame.EndSize = 8.f;
			Flame.Color = Brighter(Color, 1.7f, 0.45f * Fade);
			Stage->Fx->Emit(EFx::Glow, Flame);
			Flame.StartSize *= 0.5f;
			Stage->Fx->Emit(EFx::Star, Flame);
		}
	}
}
