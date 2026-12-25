#pragma once

#include "CoreMinimal.h"
#include "FlapRules.h"

/** Everything that makes the game work under a thumb. Pure rules, so they can be tested without a phone. */
namespace FlapTouch
{
	/** Sizes are layout units: a screen is 1080 high, about 65 mm on a phone, so 120 is near Google's 48 dp minimum. */
	inline constexpr float MinTarget = 120.f;
	/** The bird follows the thumb a little slower, which makes aiming finer and keeps the thumb off it. */
	inline constexpr float PullPerDrag = 0.7f;

	/** Set for a moment by the test that lays out the phone's screen too. */
	inline bool bPretend = false;

	/** True on phones and tablets. -Touch gives a PC the same controls and layout, for testing. */
	inline bool IsOn()
	{
		static const bool bOn = PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(FCommandLine::Get(), TEXT("Touch"));
		return bOn || bPretend;
	}

	/** The reward texts are written for a mouse. A phone has no pointer. */
	inline FString Wording(const FString& Text) { return IsOn() ? Text.Replace(TEXT("at your pointer"), TEXT("where you tap")) : Text; }

	/** The pull for a thumb that went down at one spot of the play plane and is now at another. */
	inline FVector2D PullFor(const FVector2D& Down, const FVector2D& Now) { return FlapRules::ClampPull((Now - Down) * PullPerDrag); }

	/**
	 * Phones keep the rim of the screen for their own swipes: back, home and notifications. When the phone takes such a swipe over,
	 * the game sees the finger lift, which would launch the bird. So a pull may not start there. 60 units are about 24 dp.
	 */
	inline bool CanPullFrom(const FVector2D& Spot, float Wide)
	{
		constexpr double Rim = 60.0;
		return Spot.X > Rim && Spot.X < Wide - Rim && Spot.Y > Rim && Spot.Y < 1080.0 - Rim;
	}

	/** A thumb that only rests on the screen gives way to the finger that comes to aim. In layout units. */
	inline bool IsResting(const FVector2D& From, const FVector2D& To) { return FVector2D::Distance(From, To) < 30.0; }

	/** Grows a small button's touch area around its middle. The picture keeps its size. */
	inline FBox2D Reach(const FBox2D& Area)
	{
		const FVector2D Half = FVector2D::Max(Area.GetExtent(), FVector2D(MinTarget, MinTarget) * 0.5f);
		return FBox2D(Area.GetCenter() - Half, Area.GetCenter() + Half);
	}

	/** The button under a thumb: the topmost one hit exactly, or else the nearest one within reach. INDEX_NONE if neither. */
	inline int32 Pick(const TArray<FBox2D>& Areas, const FVector2D& Spot)
	{
		int32 Best = INDEX_NONE;
		double Nearest = UE_BIG_NUMBER;
		for (int32 i = Areas.Num() - 1; i >= 0; --i)
		{
			if (Areas[i].IsInside(Spot))
			{
				return i;
			}
			const double Far = Areas[i].ComputeSquaredDistanceToPoint(Spot);
			if (Reach(Areas[i]).IsInside(Spot) && Far < Nearest)
			{
				Nearest = Far;
				Best = i;
			}
		}
		return Best;
	}

	/** A phone has no right button, so the power is armed with its icon and fired by the next tap. */
	struct FPowerAim
	{
		bool bArmed = false;

		void Toggle(bool bReady) { bArmed = bReady && !bArmed; }
		/** True when this tap fires the power, false when it is a flap. */
		bool TapFires(bool bReady)
		{
			bArmed &= bReady;
			return bArmed;
		}
	};
}
