#pragma once

#include "CoreMinimal.h"

/** The feel of the game in one place. Distances are centimetres. */
namespace FlapRules
{
	inline constexpr float BirdRadius = 45.f;
	inline constexpr float BirdMassKg = 20.f;

	inline constexpr float MaxPull = 300.f;
	inline constexpr float MaxVillainSpeed = 1500.f; // No blast throws a villain further than the camera can follow.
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
	/** Thunder Dash. */
	inline constexpr int32 Dashes = 3;
	inline constexpr float DashShortest = 260.f;
	inline constexpr float DashLongest = 680.f;
	inline constexpr float DashExitSpeed = 760.f;
	inline constexpr float DashDamage = 16.f;
	inline constexpr float DashPush = 620.f;
	inline constexpr int32 ChainJumps = 3;
	inline constexpr float ChainReach = 460.f;
	inline constexpr float ChainDamage = 9.f;
	/** Frost Flock: birds added to the one in the air, the degrees between them, and the ice each leaves. */
	inline constexpr int32 FlockExtra = 4;
	inline constexpr float FlockSpread = 9.f;
	inline constexpr float FlockSpeed = 1350.f;
	inline constexpr float IceRadius = 210.f;
	inline constexpr float IceDamage = 9.f;
	inline constexpr float IceWait = 0.3f;
	/** Black Hole. */
	inline constexpr float HoleReach = 640.f;
	inline constexpr float HolePull = 4200.f;
	inline constexpr float HoleSeconds = 1.25f;
	inline constexpr float HoleBite = 4.f;
	/** Broken blocks with one bird that give a bird back, for the upgrade that does so. */
	inline constexpr int32 RecycleBlocks = 8;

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

	/** How much further away the camera stands on a screen of this shape (height over width) to keep the width of a 16:9 one. */
	inline float StepBack(float Shape) { return FMath::Max(1.f, Shape * 16.f / 9.f); }

	/** Blast strength from 1 at the centre to 0 at the edge. */
	inline float Falloff(float Distance, float Radius) { return FMath::Clamp(1.2f * (1.f - Distance / Radius), 0.f, 1.f); }
}
