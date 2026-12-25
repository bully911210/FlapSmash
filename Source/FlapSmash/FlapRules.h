#pragma once

#include "CoreMinimal.h"

/** The feel of the game in one place. Distances are centimetres. */
namespace FlapRules
{
	inline constexpr float BirdRadius = 45.f;
	inline constexpr float BirdMassKg = 20.f;

	inline constexpr float MaxPull = 300.f;
	inline constexpr float MinPull = 40.f;
	inline constexpr float MaxLaunchSpeed = 1500.f;

	/** You must press this close to the sling to grab the bird. */
	inline constexpr float GrabRadius = 150.f;
	/** Clicks right after a win are ignored, so a late flap cannot skip the reward. */
	inline constexpr float WinClickDelay = 0.8f;
	inline constexpr float PipeTop = 2400.f;

	inline constexpr float FlapUpSpeed = 620.f;
	/** A flap trades forward speed for height, so flapping also steers where the bird comes down. */
	inline constexpr float FlapKeepsSpeed = 0.84f;

	/** Each flap you did not use makes the hit this much harder. */
	inline constexpr float SavedFlapDamage = 0.12f;
	inline constexpr float PadReach = 130.f;
	inline constexpr float PortalReach = 130.f;
	inline constexpr float EggReach = 120.f;
	inline constexpr int32 EggScore = 5000;
	/** What the perks add. */
	inline constexpr float BigBlast = 1.3f;
	inline constexpr float HeavyFeather = 2.f;
	/** Impulses are divided by this to give damage, so block health stays readable. */
	inline constexpr float ImpulsePerDamage = 1000.f;
	/** Ignores resting contact and light knocks. */
	inline constexpr float MinDamage = 2.5f;

	inline constexpr float BigHitDamage = 12.f;
	inline constexpr float SlowMoScale = 0.25f;
	inline constexpr float SlowMoSeconds = 0.35f;

	inline constexpr float MaxFlightSeconds = 7.f;
	inline constexpr float RestSpeed = 150.f;
	inline constexpr float RestSeconds = 0.45f;
	/** Time for things to finish falling after the bird stops, before the next bird. */
	inline constexpr float SettleSeconds = 1.4f;

	inline constexpr float BlastRadius = 380.f;
	inline constexpr float BlastDamage = 26.f;
	inline constexpr float BlastSpeed = 900.f;
	/** The king ignores hits for this long after each one. */
	inline constexpr float KingGrace = 0.9f;
	inline constexpr float KingMinDamage = 6.f;

	inline constexpr float CometSpeed = 2300.f;
	inline constexpr float ThunderSpeed = 2700.f;
	inline constexpr float FrostRadius = 620.f;

	/** Pull is the bird's offset from the sling, so the launch goes the opposite way. */
	inline FVector2D ClampPull(const FVector2D& Pull) { return Pull.GetClampedToMaxSize(MaxPull); }

	inline FVector2D LaunchVelocity(const FVector2D& Pull)
	{
		return Pull.Size() < MinPull ? FVector2D::ZeroVector : -ClampPull(Pull) / MaxPull * MaxLaunchSpeed;
	}

	/** How much harder a hit lands with flaps to spare. */
	inline float FlapBonus(int32 SavedFlaps, float Weight = 1.f) { return 1.f + SavedFlapDamage * Weight * FMath::Max(0, SavedFlaps); }

	inline float Damage(float Impulse, int32 SavedFlaps)
	{
		const float Base = Impulse / ImpulsePerDamage;
		return Base < MinDamage ? 0.f : Base * FlapBonus(SavedFlaps);
	}

	/** One star for winning, plus one for each bird not needed, up to three. */
	inline int32 Stars(int32 BirdsLeft) { return FMath::Clamp(1 + BirdsLeft, 1, 3); }

	/** Blast strength from 1 at the centre to 0 at the edge. */
	inline float Falloff(float Distance, float Radius) { return FMath::Clamp(1.2f * (1.f - Distance / Radius), 0.f, 1.f); }
}
