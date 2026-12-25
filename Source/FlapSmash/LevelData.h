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
	/** What the right mouse button does in flight: comet, frost, thunder or phoenix. */
	UPROPERTY() FString Power;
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

/** A column of rising air. Lift is the push, where 1 cancels normal gravity. */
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
};

USTRUCT()
struct FLevelDef
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() FString World;
	UPROPERTY() FString Hint;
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
	bool ParseCatalog(const FString& Json, FCatalog& Out, FString& OutError);
	bool ParseLevel(const FString& Json, const FCatalog& Catalog, FLevelDef& Out, FString& OutError);
	bool LoadAll(FCatalog& OutCatalog, TArray<FLevelDef>& OutLevels, FString& OutError);
}
