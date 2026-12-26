#pragma once

#include "CoreMinimal.h"
#include "LevelData.generated.h"

/** Everything here is filled from JSON in Content/Data. New content needs no new code. */

USTRUCT()
struct FMaterialDef
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	UPROPERTY() FString Color;
	/** World whose beam and block pictures it uses, or the name of its own picture. */
	UPROPERTY() FString Sprite;
	UPROPERTY() FString Sound;
	UPROPERTY() float Health = 0.f;
	UPROPERTY() float MassPerArea = 0.f;
	/** "target" makes it a villain that must be beaten. The ids target, king and barrel are special already. */
	UPROPERTY() FString Kind;
};

USTRUCT()
struct FRewardDef
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	UPROPERTY() FString Name;
	UPROPERTY() FString Description;
	UPROPERTY() FString Color;
	UPROPERTY() FString Icon;
	/** power, hat, trail, skin, smash or perk. One of each kind is worn at a time; perks always work once won. */
	UPROPERTY() FString Kind = TEXT("power");
	/** For a power: comet, frost, thunder or hole. For a perk: flap, blast, feather or luck. */
	UPROPERTY() FString Power;
	/** For a skin: how far the bird's colours turn, in degrees. */
	UPROPERTY() float Hue = 0.f;
	/** For a trail: a second colour that takes turns with the first. Empty means one colour. */
	UPROPERTY() FString Color2;
	/** For a trail or a smash: the particle it is made of: dot, star, glow, shard, feather or ring. */
	UPROPERTY() FString Particle;
};

/** A Wild Run upgrade. What it does is in the game mode, by id. */
USTRUCT()
struct FUpgradeDef
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	UPROPERTY() FString Name;
	UPROPERTY() FString Description;
	UPROPERTY() FString Icon;
	UPROPERTY() FString Color;
	/** How many times it can be taken. */
	UPROPERTY() int32 Max = 1;
	/** Only offered with this power in hand. */
	UPROPERTY() FString Needs;
	/** Higher turns up more often. */
	UPROPERTY() float Weight = 1.f;
};

/** Repaints a world for one level. Empty or 0 keeps the world's own look. */
USTRUCT()
struct FLookDef
{
	GENERATED_BODY()
	/** Turns the scenery's colours by this many degrees and keeps their lightness, so contrast survives. */
	UPROPERTY() float Hue = 0.f;
	UPROPERTY() float Saturation = 1.f;
	/** Multiplied over the painted sky, the middle hills, and the ground with its scenery. */
	UPROPERTY() FString SkyTint;
	UPROPERTY() FString MidTint;
	UPROPERTY() FString GroundTint;
	UPROPERTY() FString Air;
	UPROPERTY() FString Glow;
	UPROPERTY() FString Dust;
	UPROPERTY() FString Shade;
	/** Below 0 keeps the world's own light rays. */
	UPROPERTY() float RayStrength = -1.f;
	/** Mirrors the sky and hills, and slides or lifts them, so the same painting gives a new view. */
	UPROPERTY() bool bFlip = false;
	UPROPERTY() float SkyShift = 0.f;
	UPROPERTY() float MidShift = 0.f;
	UPROPERTY() float MidLift = 0.f;
	/** 1 is the painted size of the middle hills. */
	UPROPERTY() float MidScale = 1.f;
};

/** The look and air of one world. Colours come from Palettes.json. */
USTRUCT()
struct FWorldDef
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	UPROPERTY() float Gravity = 1.f;
	/** What drifts through the air: petals, snow, embers or stars. */
	UPROPERTY() FString Air;
	UPROPERTY() FString Glow;
	UPROPERTY() FString Dust;
	UPROPERTY() FString Shade;
	UPROPERTY() float RayStrength = 0.f;
};

USTRUCT()
struct FCatalog
{
	GENERATED_BODY()
	UPROPERTY() TArray<FMaterialDef> Materials;
	UPROPERTY() TArray<FRewardDef> Rewards;
	UPROPERTY() TArray<FUpgradeDef> Upgrades;
	UPROPERTY() TArray<FWorldDef> Worlds;

	const FMaterialDef* FindMaterial(const FString& Id) const;
	const FRewardDef* FindReward(const FString& Id) const;
	const FWorldDef* FindWorld(const FString& Id) const;
};

/** A pillar pair with a gap to fly through. Travel makes the gap slide up and down. */
USTRUCT()
struct FGateDef
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float GapZ = 0.f;
	UPROPERTY() float GapSize = 0.f;
	UPROPERTY() float Travel = 0.f;
	UPROPERTY() float Seconds = 0.f;
};

/** A golden hoop. Flying through it gives a flap back. */
USTRUCT()
struct FRingDef
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
};

/** A springy pad on the ground or in the air. It throws the bird up at Speed and keeps its forward motion. */
USTRUCT()
struct FPadDef
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float Speed = 1100.f;
};

/** Fly in at the first spot, come out of the second at the same speed. One way. */
USTRUCT()
struct FPortalDef
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float ToX = 0.f;
	UPROPERTY() float ToZ = 0.f;
};

/** A column of moving air. Lift is the push, where 1 cancels normal gravity. Below 0 it blows down. */
USTRUCT()
struct FWindDef
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Width = 0.f;
	UPROPERTY() float Height = 0.f;
	UPROPERTY() float Lift = 0.f;
};

/** Scenery with no collision. Layer: 0 behind play, 1 in front, 2 close to the camera. */
USTRUCT()
struct FDecoDef
{
	GENERATED_BODY()
	UPROPERTY() FString Sprite;
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float Height = 0.f;
	UPROPERTY() int32 Layer = 0;
	UPROPERTY() float Spin = 0.f;
};

/** X and Z are the centre of the block, in centimetres. The ground is Z = 0. */
USTRUCT()
struct FBlockDef
{
	GENERATED_BODY()
	UPROPERTY() FString Material;
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float Width = 0.f;
	UPROPERTY() float Height = 0.f;
	/** Hangs from a balloon and bobs by this many cm until something hits it. 0 means it rests on the ground. */
	UPROPERTY() float Float = 0.f;
};

USTRUCT()
struct FLevelDef
{
	GENERATED_BODY()
	/** Unique, because the player's stars are saved under it. */
	UPROPERTY() FString Name;
	UPROPERTY() FString World;
	UPROPERTY() FString Hint;
	/** The map groups levels by chapter, in file order. */
	UPROPERTY() FString Chapter;
	UPROPERTY() FLookDef Look;
	UPROPERTY() int32 Birds = 3;
	/** Per bird. Negative means the level file forgot to set it. */
	UPROPERTY() int32 Flaps = -1;
	UPROPERTY() FString RewardId;
	UPROPERTY() float SlingX = 0.f;
	UPROPERTY() float SlingZ = 0.f;
	UPROPERTY() TArray<FGateDef> Gates;
	UPROPERTY() TArray<FBlockDef> Blocks;
	UPROPERTY() TArray<FRingDef> Rings;
	UPROPERTY() TArray<FWindDef> Winds;
	UPROPERTY() TArray<FPadDef> Pads;
	UPROPERTY() TArray<FPortalDef> Portals;
	/** A hidden golden egg. One at most; collecting it is saved. */
	UPROPERTY() TArray<FRingDef> Eggs;
	UPROPERTY() TArray<FDecoDef> Decos;
	/** Where the king jumps to after each hit. */
	UPROPERTY() TArray<FRingDef> KingSpots;
};

namespace LevelData
{
	inline const FString TargetMaterial = TEXT("target");
	inline const FString KingMaterial = TEXT("king");
	inline const FString BarrelMaterial = TEXT("barrel");

	/** Each returns false and explains why in OutError when the data is unusable. */
	/** True for anything that must be beaten to win. */
	bool IsVillain(const FMaterialDef& Material);
	bool ParseCatalog(const FString& Json, FCatalog& Out, FString& OutError);
	bool ParseLevel(const FString& Json, const FCatalog& Catalog, FLevelDef& Out, FString& OutError);
	bool LoadAll(FCatalog& OutCatalog, TArray<FLevelDef>& OutLevels, FString& OutError);
}
