#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "FlapHUD.generated.h"

class AFlapGameMode;

/** Draws menus, status and results. Positions are in a 1080-high space that scales to any window. */
UCLASS()
class AFlapHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
	/** True when the click landed on a button. */
	bool Click() { return ClickAt(Mouse); }
	bool ClickAt(const FVector2D& Spot);
	/** Middle of a button, by its words. Outside the screen if it is not showing. */
	FVector2D ButtonSpot(const FString& Label) const;
	/** Screen pixels for each layout unit. */
	float PixelScale() const { return Scale; }

private:
	struct FButton { FBox2D Area; TFunction<void()> Action; FString Label; };

	void DrawTitle(AFlapGameMode& Mode);
	void DrawMap(AFlapGameMode& Mode);
	void DrawStatus(AFlapGameMode& Mode);
	void DrawPowers(AFlapGameMode& Mode);
	void DrawPopups(const AFlapGameMode& Mode);
	void DrawWon(AFlapGameMode& Mode);
	void DrawLost(AFlapGameMode& Mode);
	void DrawReward(const struct FRewardDef& Reward, float Clock);

	void Picture(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color = FLinearColor::White, float Degrees = 0.f);
	/** Align 0 starts at the point, 0.5 centres on it, 1 ends at it. Wave makes the letters bob. */
	void Words(const FString& Text, const FVector2D& At, float Height, const FLinearColor& Color = FLinearColor::White, float Align = 0.5f, float Wave = 0.f);
	float WordsWidth(const FString& Text, float Height) const;
	void Button(const FString& Text, const FVector2D& Centre, float Height, TFunction<void()> Action, float Pop = 1.f);
	void Panel(const FVector2D& Centre, const FVector2D& Size, float Alpha = 1.f);
	void Shade(float Alpha);
	void Stars(const FVector2D& Centre, float Size, int32 Count, float Clock);
	bool Hovered(const FBox2D& Area) const { return Area.IsInside(Mouse); }

	TArray<FButton> Buttons;
	FVector2D Mouse = FVector2D(-1.f, -1.f);
	float Scale = 1.f;
	float Wide = 1920.f;
	float Clock = 0.f;
	int32 StarsHeard = 0;
	bool bRewardHeard = false;
	bool bWasOver = false;
};
