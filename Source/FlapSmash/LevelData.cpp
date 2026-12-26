#include "LevelData.h"

#include "FlapRules.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

const FMaterialDef* FCatalog::FindMaterial(const FString& Id) const
{
	return Materials.FindByPredicate([&Id](const FMaterialDef& M) { return M.Id == Id; });
}

const FRewardDef* FCatalog::FindReward(const FString& Id) const
{
	return Rewards.FindByPredicate([&Id](const FRewardDef& R) { return R.Id == Id; });
}

const FWorldDef* FCatalog::FindWorld(const FString& Id) const
{
	return Worlds.FindByPredicate([&Id](const FWorldDef& W) { return W.Id == Id; });
}

namespace
{
	template <typename T>
	bool FromJson(const FString& Json, T& Out, FString& OutError)
	{
		FText Reason;
		if (FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Out, 0, 0, false, &Reason))
		{
			return true;
		}
		OutError = FString::Printf(TEXT("invalid JSON: %s"), *Reason.ToString());
		return false;
	}

	bool ReadFile(const FString& Path, FString& Out, FString& OutError)
	{
		if (FFileHelper::LoadFileToString(Out, *Path))
		{
			return true;
		}
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
}

bool LevelData::IsVillain(const FMaterialDef& Material)
{
	return Material.Id == TargetMaterial || Material.Id == KingMaterial || Material.Kind == TEXT("target");
}

bool LevelData::ParseCatalog(const FString& Json, FCatalog& Out, FString& OutError)
{
	if (!FromJson(Json, Out, OutError))
	{
		return false;
	}
	for (const FMaterialDef& M : Out.Materials)
	{
		if (M.Id.IsEmpty() || M.Health <= 0.f || M.MassPerArea <= 0.f)
		{
			OutError = FString::Printf(TEXT("material '%s' needs an id, health and massPerArea above 0"), *M.Id);
			return false;
		}
	}
	for (const FRewardDef& R : Out.Rewards)
	{
		static const TSet<FString> Kinds = { TEXT("power"), TEXT("hat"), TEXT("trail"), TEXT("skin"), TEXT("smash"), TEXT("perk") };
		if (R.Id.IsEmpty() || R.Name.IsEmpty() || !Kinds.Contains(R.Kind) || ((R.Kind == TEXT("power") || R.Kind == TEXT("perk")) && R.Power.IsEmpty()))
		{
			OutError = FString::Printf(TEXT("reward '%s' needs an id, a name and a known kind, and powers and perks need a power"), *R.Id);
			return false;
		}
	}
	for (const FUpgradeDef& U : Out.Upgrades)
	{
		if (U.Id.IsEmpty() || U.Name.IsEmpty() || U.Max < 1 || U.Weight <= 0.f)
		{
			OutError = FString::Printf(TEXT("upgrade '%s' needs an id, a name, and max and weight above 0"), *U.Id);
			return false;
		}
	}
	if (!Out.FindMaterial(TargetMaterial))
	{
		OutError = TEXT("the catalog has no 'target' material");
		return false;
	}
	return true;
}

bool LevelData::ParseLevel(const FString& Json, const FCatalog& Catalog, FLevelDef& Out, FString& OutError)
{
	if (!FromJson(Json, Out, OutError))
	{
		return false;
	}
	if (Out.Name.IsEmpty() || Out.Flaps < 0 || Out.Birds < 1 || Out.SlingZ <= 0.f)
	{
		OutError = TEXT("a level needs a name, flaps of 0 or more, at least one bird and a slingZ above 0");
		return false;
	}
	if (!Out.RewardId.IsEmpty() && !Catalog.FindReward(Out.RewardId))
	{
		OutError = FString::Printf(TEXT("unknown reward '%s'"), *Out.RewardId);
		return false;
	}
	if (!Catalog.FindWorld(Out.World))
	{
		OutError = FString::Printf(TEXT("unknown world '%s'"), *Out.World);
		return false;
	}
	for (const FGateDef& Gate : Out.Gates)
	{
		const float Half = Gate.GapSize * 0.5f;
		const float Reach = Half + FMath::Abs(Gate.Travel);
		if (Half <= 0.f || Gate.GapZ - Reach <= 0.f || Gate.GapZ + Reach >= FlapRules::PipeTop)
		{
			OutError = TEXT("every gate gap must be above 0 and fit between the ground and the pipe top");
			return false;
		}
	}

	for (const FPortalDef& Portal : Out.Portals)
	{
		if (Portal.Z <= 0.f || Portal.ToZ <= 0.f || FVector2D::Distance(FVector2D(Portal.X, Portal.Z), FVector2D(Portal.ToX, Portal.ToZ)) < 300.f)
		{
			OutError = TEXT("a portal's two ends must be above the ground and at least 300 apart");
			return false;
		}
	}
	for (const FPadDef& Pad : Out.Pads)
	{
		if (Pad.Speed <= 0.f || Pad.Z < 0.f)
		{
			OutError = TEXT("a pad needs a speed above 0 and must not be under the ground");
			return false;
		}
	}
	if (Out.Eggs.Num() > 1)
	{
		OutError = TEXT("a level can hide only one golden egg");
		return false;
	}

	bool bHasTarget = false;
	for (const FBlockDef& Block : Out.Blocks)
	{
		const FMaterialDef* Material = Catalog.FindMaterial(Block.Material);
		if (!Material)
		{
			OutError = FString::Printf(TEXT("unknown material '%s'"), *Block.Material);
			return false;
		}
		if (Block.Width <= 0.f || Block.Height <= 0.f)
		{
			OutError = TEXT("every block needs a width and height above 0");
			return false;
		}
		bHasTarget |= IsVillain(*Material);
	}
	if (!bHasTarget)
	{
		OutError = TEXT("the level has no target");
	}
	return bHasTarget;
}

bool LevelData::LoadAll(FCatalog& OutCatalog, TArray<FLevelDef>& OutLevels, FString& OutError)
{
	const FString DataDir = FPaths::ProjectContentDir() / TEXT("Data");
	FString Json;
	if (!ReadFile(DataDir / TEXT("Catalog.json"), Json, OutError) || !ParseCatalog(Json, OutCatalog, OutError))
	{
		OutError = TEXT("Catalog.json: ") + OutError;
		return false;
	}

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(DataDir / TEXT("Levels/*.json")), true, false);
	// By number, not by letter, or level 100 would follow level 10.
	Files.Sort([](const FString& A, const FString& B)
	{
		const int32 NumberA = FCString::Atoi(*A), NumberB = FCString::Atoi(*B);
		return NumberA == NumberB ? A < B : NumberA < NumberB;
	});
	for (const FString& File : Files)
	{
		FLevelDef Level;
		if (!ReadFile(DataDir / TEXT("Levels") / File, Json, OutError) || !ParseLevel(Json, OutCatalog, Level, OutError))
		{
			OutError = File + TEXT(": ") + OutError;
			return false;
		}
		if (OutLevels.ContainsByPredicate([&Level](const FLevelDef& L) { return L.Name == Level.Name; }))
		{
			OutError = File + TEXT(": another level already has the name '") + Level.Name + TEXT("'");
			return false;
		}
		OutLevels.Add(MoveTemp(Level));
	}
	if (OutLevels.IsEmpty())
	{
		OutError = TEXT("no level files found in Content/Data/Levels");
	}
	return !OutLevels.IsEmpty();
}
