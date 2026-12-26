#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "FlapHUD.generated.h"

class AFlapGameMode;
struct FRewardDef;
struct FLevelDef;

/** Shared look of the screens. Prefixed, because unity builds merge the files. */
inline const FLinearColor UiPlum(0.045f, 0.012f, 0.06f);
inline const FLinearColor UiGold(1.f, 0.72f, 0.16f);
inline const FLinearColor UiCoral(1.f, 0.22f, 0.27f);
inline const FLinearColor UiQuiet(0.80f, 0.70f, 0.66f);

inline float UiEase(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - FMath::Pow(1.f - T, 3.f); }
/** Overshoots, then settles, which makes things land with weight. */
inline float UiBounce(float T)
{
	T = FMath::Clamp(T, 0.f, 1.f);
	constexpr float Over = 2.2f;
	return 1.f + (Over + 1.f) * FMath::Pow(T - 1.f, 3.f) + Over * FMath::Square(T - 1.f);
}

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
	/** The same for a finger, in screen pixels. It lights up what it touches until it lifts. */
	bool Tap(const FVector2D& Pixel);
	void LiftFinger() { Mouse = FVector2D(-1.f, -1.f); }
	/** Jumps to the end of the result animation, or on to the new reward. */
	void SkipResult();
	/** Middle of a button, by its words. Outside the screen if it is not showing. */
	FVector2D ButtonSpot(const FString& Label) const;
	/** Screen pixels for each layout unit. */
	float PixelScale() const { return Scale; }
	/** Width of the screen in layout units. It is always 1080 high. */
	float ScreenWidth() const { return Wide; }
	/** True when a part of the playing screen hides more than a sliver of this box, given from 0 to 1. Says which part. */
	bool Covers(const FBox2D& OnScreen, FString& By) const;
	/** Works out where everything on the playing screen goes, without drawing. Returns how many parts there are. */
	int32 LayOut(AFlapGameMode& Mode, float Shape, bool bTouch);
	/** Shows this page the next time the map or the locker is drawn. */
	void OpenPage(int32 Page) { WantedPage = Page; }

private:
	/** Middle of the line of score and buttons along the top. */
	static constexpr float StatusLine = 58.f;
	/** Short tips sit just under it, above every enemy. */
	static constexpr float HintLine = 142.f;
	struct FButton { FBox2D Area; TFunction<void()> Action; FString Label; bool bDull = false; };

	void DrawTitle(AFlapGameMode& Mode);
	void DrawMap(AFlapGameMode& Mode);
	void DrawStatus(AFlapGameMode& Mode);
	void DrawPowers(AFlapGameMode& Mode);
	// Phone screens live in FlapHUDTouch.cpp.
	void ReadSafeArea();
	void DrawTouchPowers(AFlapGameMode& Mode);
	// The words of story scenes live in FlapHUDStory.cpp.
	void DrawStory(AFlapGameMode& Mode);
	void DrawPopups(const AFlapGameMode& Mode);
	void DrawWon(AFlapGameMode& Mode);
	void DrawLost(AFlapGameMode& Mode);
	void DrawReward(const FRewardDef& Reward, float Clock);

	// Wild Run screens live in FlapHUDRun.cpp.
	void DrawDraft(AFlapGameMode& Mode);
	void DrawRunCard(AFlapGameMode& Mode, int32 Index, const FVector2D& At, const FVector2D& Size);
	void DrawKit(AFlapGameMode& Mode, const FVector2D& At, float Cell, int32 PerLine, bool bDown);
	/** Returns where its words begin. */
	float DrawRunStatus(AFlapGameMode& Mode, float Right);
	void DrawRunOver(AFlapGameMode& Mode);
	TArray<FString> Wrap(const FString& Text, float Height, float Room) const;
	void DrawPowerIcon(AFlapGameMode& Mode, const FRewardDef& Reward, const FVector2D& At, float Size, bool bOn);

	// Map, locker and pause live in FlapHUDMenus.cpp.
	/** The tabs of the act on show: five chapters. Above them, one tab for every act. */
	void DrawChapterTabs(AFlapGameMode& Mode, const TArray<FString>& Chapters);
	void DrawActTabs(AFlapGameMode& Mode, const TArray<FString>& Chapters);
	void Tab(const FString& Text, const FVector2D& At, const FVector2D& Size, float WordHeight, bool bOn, float Pop, TFunction<void()> Action);
	void DrawCard(AFlapGameMode& Mode, int32 Index, const FVector2D& At, const FVector2D& Card, float Pop);
	void DrawCardView(const FLevelDef& L, const FVector2D& At, const FVector2D& Card, int32 Index, bool bOpen);
	void DrawTotals(AFlapGameMode& Mode);
	void TurnPage(int32 Page);
	void DrawLocker(AFlapGameMode& Mode);
	void DrawLockerCell(AFlapGameMode& Mode, const FRewardDef& Reward, const FVector2D& At, float Size, FString& Hover);
	void DrawLockerInfo(AFlapGameMode& Mode, const FString& Id, const FVector2D& Centre, float Width);
	void DrawPreview(AFlapGameMode& Mode, const FVector2D& Centre, float Size);
	void DrawPause(AFlapGameMode& Mode);
	void DrawVolume(AFlapGameMode& Mode, bool bMusic, float Y);
	void StepButton(const FString& Label, const FVector2D& Centre, bool bPlus, TFunction<void()> Action);

	/** Fits the picture inside a square box without stretching it. */
	void FitPicture(const FString& Name, const FVector2D& Centre, float Box, const FLinearColor& Color = FLinearColor::White, float Degrees = 0.f);
	/** The height, no taller than Height, at which the words are no wider than Room. */
	float FitHeight(const FString& Text, float Height, float Room) const;
	/** Trails share plain particle pictures, so they take the reward's colour. */
	static FLinearColor IconTint(const FRewardDef& Reward);
	void Fill(const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color);

	void Picture(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Color = FLinearColor::White, float Degrees = 0.f);
	/** Align 0 starts at the point, 0.5 centres on it, 1 ends at it. Wave makes the letters bob. */
	void Words(const FString& Text, const FVector2D& At, float Height, const FLinearColor& Color = FLinearColor::White, float Align = 0.5f, float Wave = 0.f);
	float WordsWidth(const FString& Text, float Height) const;
	/** One line under the top bar. It is left out while an enemy, such as a leaping king, passes behind it. */
	void Hint(AFlapGameMode& Mode, const FString& Text, float Height, const FLinearColor& Color, float Wave = 0.f);
	void ResultButtons(AFlapGameMode& Mode, float Y, float Pop);
	void Button(const FString& Text, const FVector2D& Centre, float Height, TFunction<void()> Action, float Pop = 1.f);
	void Panel(const FVector2D& Centre, const FVector2D& Size, float Alpha = 1.f);
	void Framed(const FString& Name, const FVector2D& Centre, const FVector2D& Size, const FVector2D& Cut, const FVector2D& Corner, const FLinearColor& Tint);
	void Plate(const FVector2D& Centre, const FVector2D& Size, const FLinearColor& Tint = FLinearColor::White);
	void Shade(float Alpha);
	void Stars(const FVector2D& Centre, float Size, int32 Count, float Clock);
	bool Hovered(const FBox2D& Area) const { return Area.IsInside(Mouse); }

	TArray<FButton> Buttons;
	/** Everything drawn over the level while playing, for the test that no enemy is ever covered. */
	struct FPart { FBox2D Area; FString Name; };
	TArray<FPart> Covering;
	/** How wide the screen of the last LayOut was, which is not always the real one. */
	float LaidOutWide = 1920.f;
	bool bNoteParts = false;
	bool bOnlyNote = false;
	void Note(const FString& Name, const FVector2D& Centre, const FVector2D& Size);
	FVector2D Mouse = FVector2D(-1.f, -1.f);
	float Scale = 1.f;
	float Wide = 1920.f;
	/** Room to leave at both sides for a notch or a rounded corner. */
	float Edge = 0.f;
	float EdgePixels = 0.f;
	double EdgeReadAt = -10.0;
	float Clock = 0.f;
	int32 StarsHeard = 0;
	bool bRewardHeard = false;
	bool bWasOver = false;
	int32 MapPage = 0;
	int32 WantedPage = -1;
	int32 LockerPage = 0;
	/** Restarts the card drop when the page turns. */
	float PageTurnedAt = 0.f;
	bool bWasMap = false;
	bool bWasPaused = false;
	double PausedAt = 0.0;
	/** The reward last clicked in the locker. */
	FString Picked;
};
