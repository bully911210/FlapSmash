// Things the bird flies through or lands on: hoops, golden eggs, pads and portals.
#include "FlapGameMode.h"

#include "Art.h"
#include "FlapRules.h"
#include "FlapSave.h"
#include "Gadgets.h"
#include "Pieces.h"
#include "Stage.h"

namespace
{
	constexpr float RingReach = 125.f;
	const FLinearColor HoopGold(1.f, 0.72f, 0.16f);
	const FLinearColor PortalViolet(0.62f, 0.42f, 1.f);
}

void AFlapGameMode::AddRing(const FRingDef& Def, bool bEgg)
{
	AActor* Holder = GetWorld()->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Holder);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Holder->SetActorLocation(FVector(Def.X, 0.f, Def.Z));
	USprite* Sprite = USprite::Add(Holder, bEgg ? TEXT("egg") : TEXT("ring"), FVector2D(0.f, bEgg ? 150.f : 235.f), Layer::Target);
	Sprite->Set(TEXT("Glow"), bEgg ? 0.6f : 1.2f);
	if (bEgg && HasEgg(Level()))
	{
		Sprite->Tint(FLinearColor(0.6f, 0.75f, 1.f, 0.35f)); // Already found: a ghost of the egg.
	}
	LevelActors.Add(Holder);
	Rings.Add({ Sprite, FVector2D(Def.X, Def.Z), bEgg });
}

void AFlapGameMode::UpdateRings()
{
	for (FRing& Ring : Rings)
	{
		if (!Ring.Sprite.IsValid())
		{
			continue;
		}
		const float Bob = FMath::Sin(RealClock * 2.f + Ring.At.X) * 14.f;
		Ring.Sprite->Pose(FVector2D(0.f, Bob), FMath::Sin(RealClock * 1.3f) * 4.f, FVector2D(1.f + FMath::Sin(RealClock * 3.f) * 0.05f, 1.f));
		if (FMath::RandHelper(5) == 0)
		{
			Stage->Fx->Sparkle(Ring.At + FVector2D(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-110.f, 110.f)), HoopGold, 1, 40.f);
		}
		if (State == EFlapState::Flying && Bird && FVector2D::Distance(Bird->Spot(), Ring.At) < (Ring.bEgg ? FlapRules::EggReach : RingReach))
		{
			Ring.Sprite->SetVisibility(false);
			Ring.Sprite.Reset();
			if (Ring.bEgg)
			{
				TakeEgg(Ring);
			}
			else
			{
				TakeRing(Ring);
			}
		}
	}
}

void AFlapGameMode::TakeRing(const FRing& Ring)
{
	const int32 Gain = HasPerk(TEXT("luck")) ? 2 : 1;
	Bird->FlapsLeft += Gain;
	Score += 250;
	Bird->SetVelocity(Bird->Velocity() * 1.08f);
	UArt::Get(this).Play(TEXT("ring"));
	Stage->Fx->Sparkle(Ring.At, HoopGold, 22, 620.f);
	Stage->Fx->Explosion(Ring.At, 120.f, HoopGold);
	Popup(Ring.At + FVector2D(0.f, 150.f), FString::Printf(TEXT("+%d FLAP%s"), Gain, Gain > 1 ? TEXT("S") : TEXT("")), HoopGold, 64.f);
}

void AFlapGameMode::TakeEgg(const FRing& Ring)
{
	Score += FlapRules::EggScore;
	UArt::Get(this).Play(TEXT("reward"), 0.9f, 1.25f);
	Stage->Fx->Sparkle(Ring.At, HoopGold, 40, 900.f);
	Stage->Fx->Explosion(Ring.At, 200.f, HoopGold);
	Stage->Shock(Ring.At, 0.9f);
	SlowMo(0.3f, 0.3f);
	Popup(Ring.At + FVector2D(0.f, 150.f), TEXT("GOLDEN EGG!"), HoopGold, 96.f);
	Progress->Eggs.Add(Level().Name); // Kept even if this attempt is lost.
	Save();
}

void AFlapGameMode::UpdateGadgets()
{
	if (State != EFlapState::Flying || !Bird || RealClock < GadgetRest)
	{
		return;
	}
	constexpr float Rest = 0.35f;
	const FVector2D Spot = Bird->Spot();
	const FVector2D V = Bird->Velocity();
	for (int32 i = 0; i < Pads.Num(); ++i)
	{
		const FPadDef& Pad = Level().Pads[i];
		const float Above = float(Spot.Y) - Pad.Z;
		if (V.Y < 200.f && FMath::Abs(Spot.X - Pad.X) < FlapRules::PadReach && Above > -20.f && Above < FlapRules::PadReach + FlapRules::BirdRadius)
		{
			GadgetRest = RealClock + Rest;
			Bird->SetVelocity(FVector2D(FMath::Max(V.X, 420.0), Pad.Speed));
			Pads[i]->Bounce();
			UArt::Get(this).Play(TEXT("launch"), 0.8f, 1.35f);
			Stage->Fx->Puff(FVector2D(Pad.X, Pad.Z + 60.f), FLinearColor(1.f, 1.f, 1.f, 0.6f), 9, 380.f, 120.f);
			Stage->Fx->Sparkle(Spot, HoopGold, 10, 420.f);
			Stage->Shake(0.3f);
			Popup(Spot + FVector2D(0.f, 140.f), TEXT("BOING!"), HoopGold, 70.f);
			return;
		}
	}
	for (int32 i = 0; i < Portals.Num(); ++i)
	{
		const FPortalDef& Portal = Level().Portals[i];
		const FVector2D In(Portal.X, Portal.Z), Out(Portal.ToX, Portal.ToZ);
		if (FVector2D::Distance(Spot, In) < FlapRules::PortalReach)
		{
			GadgetRest = RealClock + Rest;
			Portals[i]->Flash(0);
			Portals[i]->Flash(1);
			Stage->Fx->Sparkle(In, PortalViolet, 20, 520.f);
			// Keeps its speed, so a good run in is a good run out.
			Bird->SetActorLocation(FVector(Out.X, 0.f, Out.Y), false, nullptr, ETeleportType::TeleportPhysics);
			Bird->SetVelocity(V);
			TrailSpot = Out;
			UArt::Get(this).Play(TEXT("power"), 0.8f, 1.3f);
			Stage->Fx->Sparkle(Out, PortalViolet, 26, 700.f);
			Stage->Fx->Explosion(Out, 150.f, PortalViolet);
			Stage->Shock(Out, 0.9f);
			return;
		}
	}
}

