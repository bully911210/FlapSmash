#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Pieces.h"
#include "Cutscene.generated.h"

class AStage;
class USprite;
struct FRewardDef;
struct FWorldDef;

/** Story scenes are data: Content/Data/Scenes/7.json plays before level 7, and 7-end.json after it is won. docs/CUTSCENES.md explains every word. */

/** Someone or something in a scene. Places are in cm: X 0 is the middle of the set, Z 0 is the ground, and Z is where the feet stand. */
USTRUCT()
struct FCastDef
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	/** bird, grumblin or king, who can act, or the name of any picture. */
	UPROPERTY() FString Look;
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	/** How tall the picture is. 0 means the usual size. */
	UPROPERTY() float High = 0.f;
	/** left or right. Empty faces the way it was painted. */
	UPROPERTY() FString Face;
	UPROPERTY() FString Pose;
	UPROPERTY() FString Hat;
	/** Turns the colours by this many degrees. */
	UPROPERTY() float Hue = 0.f;
	/** Leans back (above 0) or forward, in degrees. */
	UPROPERTY() float Turn = 0.f;
	/** Above 0 stands behind the action, below 0 is a dark shape close to the camera. */
	UPROPERTY() float Depth = 0.f;
	/** Higher is drawn in front of the others of its kind. */
	UPROPERTY() int32 Layer = 0;
	UPROPERTY() bool bHidden = false;
};

/** One thing that happens. Unused fields can be left out. */
USTRUCT()
struct FCueDef
{
	GENERATED_BODY()
	static constexpr float Same = -99999.f;
	/** Seconds from the start. */
	UPROPERTY() float At = 0.f;
	UPROPERTY() FString Who;
	UPROPERTY() FString Act;
	UPROPERTY() FString How;
	UPROPERTY() float X = Same;
	UPROPERTY() float Z = Same;
	UPROPERTY() float Secs = 0.f;
	UPROPERTY() float Up = 0.f;
	UPROPERTY() float Wide = Same;
	UPROPERTY() float Power = 1.f;
	UPROPERTY() float Pitch = 1.f;
	UPROPERTY() FString To;
	UPROPERTY() FString Text;
	UPROPERTY() FString Color;
	/** The recorded line of a say or a title. */
	UPROPERTY() FString Voice;
};

USTRUCT()
struct FSceneDef
{
	GENERATED_BODY()
	UPROPERTY() float Secs = 0.f;
	UPROPERTY() TArray<FCastDef> Actors;
	UPROPERTY() TArray<FCueDef> Cues;
};

/** A number on its way to another one, slow at both ends. */
struct FGlide
{
	float From = 0.f, To = 0.f, Age = 0.f, Secs = 0.f;
	void Set(float Value) { From = To = Value; Secs = 0.f; }
	void Go(float Value, float InSecs) { From = Now(); To = Value; Age = 0.f; Secs = InSecs; }
	void Step(float DeltaSeconds) { Age += DeltaSeconds; }
	float Now() const { return Secs <= 0.f || Age >= Secs ? To : FMath::Lerp(From, To, FMath::SmoothStep(0.f, 1.f, Age / Secs)); }
};

/** Plays one scene on the bare set of a level: puppets, camera, effects and sound. The HUD draws the words. */
UCLASS()
class ACutscene : public AActor
{
	GENERATED_BODY()
public:
	ACutscene();
	virtual void Tick(float DeltaSeconds) override;

	/** False when the level has no such scene. */
	static bool Load(const FString& Name, FSceneDef& Out);
	/** The bird wears what the player picked, unless the scene dresses it. */
	void Begin(const FSceneDef& InScene, AStage* InStage, const FWorldDef& World, const FRewardDef* Hat, const FRewardDef* Skin);
	bool IsOver() const { return Clock >= Scene.Secs; }

	struct FSpeech { FString Text; FVector2D Head; float Age; float Left; };
	TArray<FSpeech> Speeches() const;
	float Seconds() const { return Clock; }
	float SecondsLeft() const { return Scene.Secs - Clock; }

	/** A colour over the whole picture, for night and for sunrise. */
	FLinearColor Veil = FLinearColor::Transparent;
	/** Big words, and small ones under them. */
	FString Title, Subtitle;
	float TitleAge = 0.f, TitleSecs = 0.f;
	float Flash = 0.f;

private:
	struct FPuppet
	{
		FCastDef Def;
		USprite* Body = nullptr; // The actor owns its sprites.
		USprite* Wing = nullptr;
		USprite* Hat = nullptr;
		FVector2D Spot = FVector2D::ZeroVector, From = FVector2D::ZeroVector, To = FVector2D::ZeroVector;
		/** The middle of the picture this frame, after hops and wobbles. */
		FVector2D Middle = FVector2D::ZeroVector;
		FString How;
		float MoveAge = 0.f, MoveSecs = 0.f, Up = 0.f;
		float Way = 1.f; // 1 looks right, -1 looks left.
		FString Pose, Gesture;
		float GestureAge = 0.f, GestureSecs = 0.f, GesturePower = 1.f;
		FString Says;
		float SayAge = 0.f, SaySecs = 0.f;
		FGlide Turn, Size, Fade;
		FSpring Squash, WingAngle, HatLag;
		float Glow = 0.f;
		FLinearColor GlowColor = FLinearColor::White;
		FString Trail;
		FLinearColor TrailColor = FLinearColor::White;
		float TrailDue = 0.f;
		FVector2D TrailSpot = FVector2D::ZeroVector;
		int32 Holder = INDEX_NONE;
		FVector2D Grip = FVector2D::ZeroVector;
		float Rhythm = 0.f;
		bool IsMoving() const { return MoveAge < MoveSecs; }
		bool CanAct() const { return Def.Look == TEXT("bird") || Def.Look == TEXT("grumblin") || Def.Look == TEXT("king"); }
	};

	void AddPuppet(const FCastDef& Def);
	void PutOnHat(FPuppet& P, const FString& Name);
	void Play(const FCueDef& Cue);
	void Direct(FPuppet& P, const FCueDef& Cue);
	void PlayFx(const FCueDef& Cue, const FVector2D& At);
	void StepPuppet(FPuppet& P, float DeltaSeconds);
	void Land(FPuppet& P, bool bFell);
	void PoseWing(FPuppet& P, const FVector2D& Offset, float Degrees, const FVector2D& Scale, bool bBeating, float DeltaSeconds);
	FString PictureFor(const FPuppet& P) const;
	void DrawTrail(FPuppet& P, float DeltaSeconds);
	int32 Find(const FString& Id) const { return Puppets.IndexOfByPredicate([&Id](const FPuppet& P) { return P.Def.Id == Id; }); }

	FSceneDef Scene;
	UPROPERTY() TObjectPtr<AStage> Stage;
	TArray<FPuppet> Puppets;
	int32 NextCue = 0;
	float Clock = 0.f;
	FGlide CameraX, CameraZ, CameraWide, VeilStrength;
	FLinearColor VeilColor = FLinearColor::Black, Shade = FLinearColor::Black;
	int32 Followed = INDEX_NONE;
	float SkinHue = 0.f;
};
