#include "Cutscene.h"

#include "Art.h"
#include "Fx.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Stage.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlapStory, Log, All);

namespace
{
	constexpr float SetMiddle = 1000.f; // The paintings are centred here, so scenes are too.
	const FVector2D WingShoulder(0.3556, 0.0);
	constexpr float BlinkEvery = 3.4f;

	FLinearColor Paint(const FString& Hex, const FLinearColor& Else) { return Hex.IsEmpty() ? Else : FLinearColor(FColor::FromHex(Hex)); }
	FVector2D OnSet(const FVector2D& Spot) { return FVector2D(Spot.X + SetMiddle, Spot.Y); }
	FVector2D Soft(float Amount) { const float X = FMath::Clamp(1.f + Amount, 0.55f, 1.6f); return FVector2D(X, 1.f / X); }
	float Wave(float T) { return FMath::Abs(FMath::Sin(T)); }

	float UsualHeight(const FString& Look)
	{
		return Look == TEXT("bird") ? 190.f : Look == TEXT("grumblin") ? 230.f : Look == TEXT("king") ? 400.f : Look == TEXT("egg") ? 100.f
			: Look == TEXT("slingshot") ? 420.f : Look.StartsWith(TEXT("block_")) ? 150.f : Look.StartsWith(TEXT("beam_")) ? 45.f
			: Look == TEXT("barrel") ? 150.f : Look == TEXT("portal") ? 420.f : Look.StartsWith(TEXT("hat_")) ? 130.f : Look.StartsWith(TEXT("feather")) ? 120.f : 260.f;
	}
	/** Empty rows under the feet, as a share of the picture. */
	float FeetRoom(const FString& Look) { return Look == TEXT("bird") ? 0.067f : Look == TEXT("grumblin") ? 0.048f : Look == TEXT("king") ? 0.038f : 0.f; }
	/** Whoever acts stands in front of the grass, so small ones are not lost in the flowers. Things stand behind it. */
	int32 OrderFor(const FCastDef& Def)
	{
		return Def.Depth > 0.f ? Layer::Behind + Def.Layer : Def.Depth < 0.f ? Layer::Near + Def.Layer
			: Def.Look == TEXT("bird") ? Layer::Ground + 7 + Def.Layer : Def.Look == TEXT("king") ? Layer::Ground + 4 + Def.Layer : Def.Look == TEXT("grumblin") ? Layer::Ground + 3 + Def.Layer : Layer::Block + Def.Layer;
	}
	EFx ParticleFor(const FString& Name)
	{
		return Name == TEXT("star") ? EFx::Star : Name == TEXT("glow") ? EFx::Glow : Name == TEXT("feather") ? EFx::Feather
			: Name == TEXT("smoke") ? EFx::Smoke : Name == TEXT("shard") ? EFx::Shard : Name == TEXT("flame") ? EFx::Flame : EFx::Dot;
	}
}

ACutscene::ACutscene()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool ACutscene::Load(const FString& Name, FSceneDef& Out)
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Scenes") / Name + TEXT(".json");
	FString Json;
	if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Json, *Path))
	{
		return false;
	}
	FText Reason;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Out, 0, 0, false, &Reason) || Out.Secs <= 0.f)
	{
		UE_LOG(LogFlapStory, Error, TEXT("Scene %s cannot be used: %s"), *Name, *Reason.ToString());
		return false;
	}
	Out.Cues.StableSort([](const FCueDef& A, const FCueDef& B) { return A.At < B.At; });
	return true;
}

void ACutscene::Begin(const FSceneDef& InScene, AStage* InStage, const FWorldDef& World, const FRewardDef* Hat, const FRewardDef* Skin)
{
	Scene = InScene;
	Stage = InStage;
	Shade = Paint(World.Shade, FLinearColor::Black);
	SkinHue = Skin ? Skin->Hue : 0.f;
	CameraX.Set(0.f);
	CameraZ.Set(350.f);
	CameraWide.Set(1600.f);
	VeilStrength.Set(0.f);
	for (FCastDef Def : Scene.Actors)
	{
		if (Def.Look == TEXT("bird") && Def.Hat.IsEmpty() && Hat)
		{
			Def.Hat = Hat->Icon;
		}
		AddPuppet(Def);
	}
	Tick(0.f); // The first picture is already the scene.
}

void ACutscene::AddPuppet(const FCastDef& Def)
{
	FPuppet& P = Puppets.AddDefaulted_GetRef();
	P.Def = Def;
	P.Def.High = Def.High > 0.f ? Def.High : UsualHeight(Def.Look);
	P.Spot = P.From = P.To = FVector2D(Def.X, Def.Z);
	P.Pose = Def.Pose;
	P.Middle = P.Spot + FVector2D(0.f, P.Def.High * 0.5f);
	P.Rhythm = Puppets.Num() * 1.7f;
	const bool bPaintedLeft = Def.Look == TEXT("grumblin") || Def.Look == TEXT("king");
	P.Way = Def.Face == TEXT("left") ? -1.f : Def.Face == TEXT("right") ? 1.f : bPaintedLeft ? -1.f : 1.f;
	P.Turn.Set(Def.Turn);
	P.Size.Set(1.f);
	P.Fade.Set(Def.bHidden ? 0.f : 1.f);
	const int32 Order = OrderFor(Def);
	const float Hue = Def.Look == TEXT("bird") && Def.Hue == 0.f ? SkinHue : Def.Hue;
	P.Body = USprite::Add(this, PictureFor(P), FVector2D(0.f, P.Def.High), Order);
	P.Body->SetDepth(-Def.Depth);
	P.Body->Set(TEXT("Hue"), Hue);
	if (Def.Look == TEXT("bird"))
	{
		P.Wing = USprite::Add(this, TEXT("wing_fold"), FVector2D(1.f, 1.f) * P.Def.High * 1.02f, Order + 1);
		P.Wing->Set(TEXT("Hue"), Hue);
	}
	PutOnHat(P, Def.Hat);
}

void ACutscene::PutOnHat(FPuppet& P, const FString& Name)
{
	if (P.Hat)
	{
		P.Hat->DestroyComponent();
		P.Hat = nullptr;
	}
	if (!Name.IsEmpty())
	{
		const float Share = P.Def.Look == TEXT("bird") ? 0.62f : P.Def.Look == TEXT("king") ? 0.36f : 0.5f;
		P.Hat = USprite::Add(this, Name, FVector2D(P.Def.High * Share, 0.f), OrderFor(P.Def) + (P.Def.Look == TEXT("bird") ? 2 : 1));
	}
}

// ---------------------------------------------------------------- cues

void ACutscene::Play(const FCueDef& Cue)
{
	UArt& Art = UArt::Get(this);
	const int32 Who = Find(Cue.Who);
	if (Cue.Act == TEXT("cam"))
	{
		// With someone's name the camera travels with them, and X and Z are measured from them.
		const FVector2D Old = Puppets.IsValidIndex(Followed) ? Puppets[Followed].Middle : FVector2D::ZeroVector;
		Followed = Who;
		const FVector2D New = Puppets.IsValidIndex(Followed) ? Puppets[Followed].Middle : FVector2D::ZeroVector;
		const float X = Cue.X != FCueDef::Same ? Cue.X : Who != INDEX_NONE ? 0.f : CameraX.Now() + float(Old.X);
		const float Z = Cue.Z != FCueDef::Same ? Cue.Z : Who != INDEX_NONE ? 0.f : CameraZ.Now() + float(Old.Y);
		CameraX.Set(CameraX.Now() + float(Old.X - New.X)); // Starts from the same picture.
		CameraZ.Set(CameraZ.Now() + float(Old.Y - New.Y));
		CameraX.Go(X, Cue.Secs);
		CameraZ.Go(Z, Cue.Secs);
		CameraWide.Go(Cue.Wide != FCueDef::Same ? Cue.Wide : CameraWide.Now(), Cue.Secs);
	}
	else if (Cue.Act == TEXT("shake"))
	{
		Stage->Shake(Cue.Power);
	}
	else if (Cue.Act == TEXT("flash"))
	{
		Flash = Cue.Power;
	}
	else if (Cue.Act == TEXT("veil"))
	{
		VeilColor = Paint(Cue.Color, VeilColor);
		VeilStrength.Go(Cue.Power, Cue.Secs);
	}
	else if (Cue.Act == TEXT("title"))
	{
		Title = Cue.Text;
		Subtitle = Cue.To;
		TitleAge = 0.f;
		TitleSecs = Cue.Secs > 0.f ? Cue.Secs : 2.5f;
		if (!Cue.Voice.IsEmpty())
		{
			Art.Speak(Cue.Voice);
		}
	}
	else if (Cue.Act == TEXT("sound"))
	{
		Art.Play(Cue.How, Cue.Power, Cue.Pitch);
	}
	else if (Cue.Act == TEXT("fx"))
	{
		const FVector2D From = Who != INDEX_NONE ? Puppets[Who].Middle : FVector2D::ZeroVector;
		PlayFx(Cue, OnSet(From + FVector2D(Cue.X != FCueDef::Same ? Cue.X : 0.f, Cue.Z != FCueDef::Same ? Cue.Z : 0.f)));
	}
	else if (Who != INDEX_NONE)
	{
		Direct(Puppets[Who], Cue);
	}
	else
	{
		UE_LOG(LogFlapStory, Error, TEXT("At %.2f: nobody is called '%s', or '%s' is no act"), Cue.At, *Cue.Who, *Cue.Act);
	}
}

void ACutscene::Direct(FPuppet& P, const FCueDef& Cue)
{
	UArt& Art = UArt::Get(this);
	if (Cue.Act == TEXT("go"))
	{
		P.Holder = INDEX_NONE;
		P.From = P.Spot;
		P.To = FVector2D(Cue.X != FCueDef::Same ? Cue.X : P.Spot.X, Cue.Z != FCueDef::Same ? Cue.Z : P.Spot.Y);
		P.How = Cue.How;
		P.Up = Cue.Up;
		P.MoveAge = 0.f;
		P.MoveSecs = FMath::Max(Cue.Secs, 0.01f);
		const float Across = float(P.To.X - P.From.X);
		if (P.CanAct() && FMath::Abs(Across) > 20.f && Cue.How != TEXT("back") && Cue.How != TEXT("throw") && Cue.How != TEXT("fall") && Cue.How != TEXT("slide"))
		{
			P.Way = FMath::Sign(Across);
		}
		if (P.CanAct() && (Cue.How == TEXT("hop") || Cue.How == TEXT("fly")))
		{
			P.Squash.Speed = -7.f;
			Art.Play(TEXT("flap"), P.Def.Look == TEXT("bird") ? 0.5f : 0.3f, P.Def.Look == TEXT("bird") ? 1.f : 0.6f);
		}
	}
	else if (Cue.Act == TEXT("pose"))
	{
		P.Pose = Cue.How;
		P.Squash.Speed += 2.5f; // A small pop sells every change of face.
	}
	else if (Cue.Act == TEXT("say"))
	{
		P.Says = Cue.Text;
		P.SayAge = 0.f;
		P.SaySecs = Cue.Secs > 0.f ? Cue.Secs : 1.2f + Cue.Text.Len() * 0.05f;
		if (!Cue.Voice.IsEmpty())
		{
			Art.Speak(Cue.Voice);
			return;
		}
		const bool bBird = P.Def.Look == TEXT("bird"), bKing = P.Def.Look == TEXT("king");
		Art.Play(bBird ? TEXT("cry") : bKing ? TEXT("roar") : TEXT("yelp"), (bKing ? 0.35f : 0.45f) * Cue.Power, Cue.Pitch * (bBird ? 1.15f : bKing ? 1.f : 0.9f));
	}
	else if (Cue.Act == TEXT("do"))
	{
		P.Gesture = Cue.How;
		P.GestureAge = 0.f;
		P.GestureSecs = Cue.Secs > 0.f ? Cue.Secs : 1.f;
		P.GesturePower = Cue.Power;
	}
	else if (Cue.Act == TEXT("face"))
	{
		const int32 Other = Find(Cue.To);
		P.Way = Cue.How == TEXT("left") ? -1.f : Cue.How == TEXT("right") ? 1.f : Puppets.IsValidIndex(Other) && Puppets[Other].Spot.X < P.Spot.X ? -1.f : 1.f;
		P.Squash.Speed += 2.f;
	}
	else if (Cue.Act == TEXT("turn"))
	{
		P.Turn.Go(Cue.Power, Cue.Secs);
	}
	else if (Cue.Act == TEXT("size"))
	{
		P.Size.Go(Cue.Power, Cue.Secs);
	}
	else if (Cue.Act == TEXT("fade"))
	{
		P.Fade.Go(Cue.Power, Cue.Secs);
	}
	else if (Cue.Act == TEXT("hat"))
	{
		PutOnHat(P, Cue.How);
		P.Squash.Speed -= 4.f;
	}
	else if (Cue.Act == TEXT("glow"))
	{
		P.Glow = Cue.Power;
		P.GlowColor = Paint(Cue.Color, FLinearColor(1.f, 0.75f, 0.3f));
	}
	else if (Cue.Act == TEXT("trail"))
	{
		P.Trail = Cue.How;
		P.TrailColor = Paint(Cue.Color, FLinearColor(1.f, 0.9f, 0.6f));
	}
	else if (Cue.Act == TEXT("squash"))
	{
		P.Squash.Speed -= 8.f * Cue.Power;
	}
	else if (Cue.Act == TEXT("give"))
	{
		// Rides with someone until it goes somewhere by itself. X and Z are measured from their middle.
		P.Holder = Find(Cue.To);
		P.Grip = FVector2D(Cue.X != FCueDef::Same ? Cue.X : 0.f, Cue.Z != FCueDef::Same ? Cue.Z : 0.f);
		P.MoveSecs = 0.f;
	}
	else
	{
		UE_LOG(LogFlapStory, Error, TEXT("At %.2f: '%s' is no act"), Cue.At, *Cue.Act);
	}
}

void ACutscene::PlayFx(const FCueDef& Cue, const FVector2D& At)
{
	AFx& Fx = *Stage->Fx;
	UArt& Art = UArt::Get(this);
	const float Power = Cue.Power;
	const FLinearColor Color = Paint(Cue.Color, FLinearColor(1.f, 0.72f, 0.16f));
	if (Cue.How == TEXT("boom"))
	{
		Fx.Explosion(At, 200.f * Power, Paint(Cue.Color, FLinearColor(1.f, 0.36f, 0.07f)));
		Stage->Shake(0.5f * Power);
		Stage->Shock(At, Power);
		Art.Play(TEXT("boom"), FMath::Min(0.8f * Power, 1.f));
	}
	else if (Cue.How == TEXT("puff"))
	{
		Fx.Puff(At, Paint(Cue.Color, FLinearColor::White).CopyWithNewOpacity(0.65f), int32(9 * Power), 260.f * Power, 130.f * Power);
	}
	else if (Cue.How == TEXT("sparkle"))
	{
		Fx.Sparkle(At, Color, int32(14 * Power), 420.f * Power);
	}
	else if (Cue.How == TEXT("feathers"))
	{
		Fx.Feathers(At, int32(10 * Power), 420.f);
	}
	else if (Cue.How == TEXT("impact"))
	{
		Fx.Impact(At, FVector2D::ZeroVector, Color, Power);
	}
	else if (Cue.How == TEXT("shatter"))
	{
		Fx.Shatter(At, FVector2D(150.f, 150.f) * Power, FVector2D::ZeroVector, Color);
	}
	else if (Cue.How == TEXT("ring"))
	{
		Stage->Shock(At, Power);
		FParticle Ring;
		Ring.Position = At;
		Ring.Life = 0.6f;
		Ring.StartSize = 80.f;
		Ring.EndSize = 700.f * Power;
		Ring.Color = Color;
		Fx.Emit(EFx::Ring, Ring);
	}
	else if (Cue.How == TEXT("confetti"))
	{
		for (int32 i = 0; i < int32(40 * Power); ++i)
		{
			FParticle Bit;
			Bit.Position = At;
			Bit.Velocity = FVector2D(FMath::FRandRange(-520.f, 520.f), FMath::FRandRange(250.f, 1050.f));
			Bit.Life = FMath::FRandRange(1.4f, 2.6f);
			Bit.StartSize = FMath::FRandRange(22.f, 40.f);
			Bit.EndSize = Bit.StartSize * 0.8f;
			Bit.Angle = FMath::FRandRange(0.f, 360.f);
			Bit.Spin = FMath::FRandRange(-500.f, 500.f);
			Bit.Drag = 1.2f;
			Bit.Gravity = 620.f;
			Bit.Color = FLinearColor::MakeFromHSV8(uint8(FMath::RandHelper(256)), 190, 255);
			Fx.Emit(EFx::Shard, Bit);
		}
	}
	else
	{
		UE_LOG(LogFlapStory, Error, TEXT("At %.2f: '%s' is no effect"), Cue.At, *Cue.How);
	}
}

// ---------------------------------------------------------------- acting

FString ACutscene::PictureFor(const FPuppet& P) const
{
	if (!P.CanAct())
	{
		return P.Pose.IsEmpty() ? P.Def.Look : P.Pose;
	}
	const bool bBird = P.Def.Look == TEXT("bird");
	FString Pose = P.Pose;
	if (Pose.IsEmpty() && P.IsMoving())
	{
		const bool bAir = P.How == TEXT("fly") || P.How == TEXT("hop") || P.How == TEXT("fall") || P.How == TEXT("throw");
		Pose = !bAir ? TEXT("") : bBird ? (P.How == TEXT("fly") ? TEXT("fly") : P.How == TEXT("hop") ? TEXT("") : TEXT("hurt")) : P.Def.Look == TEXT("king") ? TEXT("leap") : TEXT("fall");
	}
	const bool bAsleep = P.Gesture == TEXT("sleep") && P.GestureAge < P.GestureSecs;
	if (Pose.IsEmpty() && P.Def.Look != TEXT("king") && (bAsleep || FMath::Fmod(Clock + P.Rhythm, BlinkEvery) < 0.13f))
	{
		Pose = TEXT("blink");
	}
	return bBird ? TEXT("bird_") + (Pose.IsEmpty() ? FString(TEXT("body")) : Pose) : Pose.IsEmpty() ? P.Def.Look : P.Def.Look + TEXT("_") + Pose;
}

void ACutscene::Land(FPuppet& P, bool bFell)
{
	const bool bHeavy = P.Def.Look == TEXT("king");
	P.Squash.Speed += bFell ? 9.f : 5.f;
	const float Weight = bHeavy ? 1.f : P.CanAct() ? 0.4f : 0.5f;
	Stage->Fx->Puff(OnSet(P.Spot), FLinearColor(1.f, 1.f, 1.f, 0.5f), bHeavy ? 12 : 5, 200.f + 160.f * Weight, 70.f + 90.f * Weight);
	Stage->Shake(Weight * (bFell ? 0.55f : 0.35f));
	UArt::Get(this).Play(bHeavy ? TEXT("stone") : TEXT("wood"), 0.25f + 0.35f * Weight, bHeavy ? 0.7f : 1.2f);
}

void ACutscene::StepPuppet(FPuppet& P, float DeltaSeconds)
{
	const bool bBird = P.Def.Look == TEXT("bird"), bActs = P.CanAct();
	const float High = P.Def.High;
	FVector2D Offset = FVector2D::ZeroVector;
	float Lean = P.Turn.Now(), Squeeze = 0.f, Flip = 1.f;
	bool bBeating = false;
	if (P.IsMoving())
	{
		const float Before = FMath::Clamp(P.MoveAge / P.MoveSecs, 0.f, 1.f);
		P.MoveAge += DeltaSeconds;
		const float T = FMath::Clamp(P.MoveAge / P.MoveSecs, 0.f, 1.f), Eased = FMath::SmoothStep(0.f, 1.f, T);
		const bool bWalk = P.How == TEXT("walk") || P.How == TEXT("run") || P.How == TEXT("back");
		const bool bArc = P.How == TEXT("hop") || P.How == TEXT("throw") || P.How == TEXT("fly");
		const float Along = P.How == TEXT("hop") || P.How == TEXT("throw") || P.How == TEXT("fall") || bWalk ? T : Eased;
		const float Arc = P.Up != 0.f || P.How == TEXT("fly") ? P.Up : High * 0.8f;
		const auto Path = [&](float Now, float Share) { return FVector2D(FMath::Lerp(P.From.X, P.To.X, Share),
			P.How == TEXT("fall") ? FMath::Lerp(P.From.Y, P.To.Y, FMath::Square(Now)) : FMath::Lerp(P.From.Y, P.To.Y, Share) + (bArc ? Arc * 4.f * Share * (1.f - Share) : 0.f)); };
		const FVector2D Was = P.Spot;
		P.Spot = Path(T, Along);
		if (bWalk)
		{
			const float Pace = P.How == TEXT("run") ? 15.f : 9.5f, Lift = P.How == TEXT("run") ? 0.12f : 0.07f;
			Offset.Y += Wave(P.MoveAge * Pace) * High * Lift;
			Lean += FMath::Sin(P.MoveAge * Pace) * (P.How == TEXT("run") ? 7.f : 5.f) - (P.How == TEXT("run") ? 6.f : 0.f);
			Squeeze -= Wave(P.MoveAge * Pace) * 0.05f;
		}
		else if (P.How == TEXT("fly") && bActs)
		{
			const FVector2D Step = P.Spot - Was;
			bBeating = true;
			Lean += Step.SizeSquared() > 0.01 ? float(FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Step.Y, FMath::Abs(Step.X) + 0.01)), -50.0, 50.0)) : 0.f;
			Squeeze += 0.06f;
		}
		else if (P.How == TEXT("hop"))
		{
			bBeating = bBird;
			Squeeze -= FMath::Sin(T * UE_PI) * 0.1f;
		}
		else if (P.How == TEXT("throw"))
		{
			Lean -= 360.f * T * (P.To.X < P.From.X ? -P.Way : P.Way); // Tumbles the way it flies.
		}
		const bool bFell = P.How == TEXT("fall") || P.How == TEXT("throw");
		if (Before < 1.f && T >= 1.f)
		{
			P.Spot = P.To;
			if (bFell || P.How == TEXT("hop"))
			{
				Land(P, bFell);
			}
		}
	}
	if (P.GestureAge < P.GestureSecs)
	{
		P.GestureAge += DeltaSeconds;
		const float A = P.GestureAge, Much = P.GesturePower * FMath::Clamp(FMath::Min(A, P.GestureSecs - A) * 6.f, 0.f, 1.f);
		const FString& G = P.Gesture;
		if (G == TEXT("jump")) { Offset.Y += Wave(A * 7.f) * High * 0.28f * Much; Squeeze -= (Wave(A * 7.f) - 0.5f) * 0.16f * Much; bBeating = bBird; }
		else if (G == TEXT("nod")) { Lean -= Wave(A * 8.f) * 12.f * Much; }
		else if (G == TEXT("shake")) { Offset.X += FMath::Sin(A * 22.f) * 7.f * Much; Lean += FMath::Sin(A * 22.f) * 5.f * Much; }
		else if (G == TEXT("shiver")) { Offset.X += FMath::Sin(A * 61.f) * 4.f * Much; Squeeze += FMath::Sin(A * 47.f) * 0.03f * Much; }
		else if (G == TEXT("laugh")) { Offset.Y += Wave(A * 10.f) * High * 0.06f * Much; Squeeze += FMath::Sin(A * 20.f) * 0.05f * Much; Lean += 5.f * Much; }
		else if (G == TEXT("sleep")) { Squeeze += (0.10f + FMath::Sin(A * 1.8f) * 0.06f) * Much; Lean -= 7.f * Much; }
		else if (G == TEXT("sad")) { Squeeze += 0.13f * Much; Lean -= 9.f * Much; }
		else if (G == TEXT("puff")) { Squeeze -= 0.1f * Much; Lean += 9.f * Much; } // Proud: tall, chin up.
		else if (G == TEXT("spin")) { Flip = FMath::Cos(A * 13.f); }
		else if (G == TEXT("look")) { Flip = FMath::Sin(A * 5.f) > 0.f ? 1.f : -1.f; }
		else if (G == TEXT("flap")) { bBeating = true; Offset.Y += FMath::Sin(A * 5.f) * 9.f * Much; }
		else if (G == TEXT("float")) { Offset.Y += FMath::Sin(A * 2.2f) * 16.f * Much; Lean += FMath::Sin(A * 1.6f) * 5.f * Much; }
		else if (G == TEXT("roll")) { Lean -= A * 400.f * P.GesturePower; }
		else if (G == TEXT("stomp"))
		{
			const float Beat = A * 1.9f, Now = FMath::Frac(Beat);
			Offset.Y += FMath::Sin(Now * UE_PI) * High * 0.16f * Much;
			if (FMath::FloorToInt(Beat) != FMath::FloorToInt(Beat - DeltaSeconds * 1.9f))
			{
				Land(P, false);
			}
		}
	}
	if (P.SayAge < P.SaySecs)
	{
		P.SayAge += DeltaSeconds;
		Squeeze += FMath::Sin(P.SayAge * 19.f) * 0.035f * FMath::Clamp((P.SaySecs * 0.7f - P.SayAge) * 5.f, 0.f, 1.f); // Talking.
	}
	P.Turn.Step(DeltaSeconds);
	P.Size.Step(DeltaSeconds);
	P.Fade.Step(DeltaSeconds);
	P.Squash.Step(DeltaSeconds, 0.f);
	if (bActs)
	{
		Squeeze += FMath::Sin((Clock + P.Rhythm) * 2.6f) * 0.02f; // Everybody breathes.
	}
	const FVector2D Scale = Soft(Squeeze + P.Squash.Value * (bActs ? 0.3f : 0.18f)) * FMath::Max(P.Size.Now(), 0.01f);
	if (Puppets.IsValidIndex(P.Holder))
	{
		const FPuppet& Holder = Puppets[P.Holder];
		P.Spot = Holder.Middle + FVector2D(P.Grip.X * Holder.Way, P.Grip.Y - High * 0.5f);
	}
	// The feet stay planted while the body stretches. In the air it leans around its middle.
	const float FromFeet = High * (0.5f - FeetRoom(P.Def.Look));
	P.Middle = P.Spot + Offset + FVector2D(0.f, FromFeet * Scale.Y);
	const float Seen = P.Fade.Now(), Degrees = Lean * P.Way;
	const bool bPaintedLeft = P.Def.Look == TEXT("grumblin") || P.Def.Look == TEXT("king");
	const float Mirror = P.Way * (bPaintedLeft ? -1.f : 1.f) * (FMath::Abs(Flip) < 0.05f ? 0.05f : Flip);
	const FVector2D At = OnSet(P.Middle);
	P.Body->Show(PictureFor(P));
	P.Body->Pose(At, Degrees, FVector2D(Scale.X * Mirror, Scale.Y));
	const FLinearColor Near = P.Def.Depth < 0.f ? FLinearColor(Shade.R, Shade.G, Shade.B) : P.Def.Depth > 0.f ? FLinearColor(0.78f, 0.81f, 0.88f) : FLinearColor::White;
	P.Body->Tint(Near.CopyWithNewOpacity(Seen));
	P.Body->Set(TEXT("Glow"), P.Glow * 0.6f);
	if (P.Wing)
	{
		PoseWing(P, At, Degrees, FVector2D(Scale.X * Mirror, Scale.Y), bBeating, DeltaSeconds);
		P.Wing->Tint(Near.CopyWithNewOpacity(Seen));
	}
	if (P.Hat)
	{
		P.HatLag.Step(DeltaSeconds, P.Squash.Value, 190.f, 9.f);
		const float Lag = FMath::Clamp(P.HatLag.Value - P.Squash.Value, -0.4f, 0.4f);
		const FVector2D Head = bBird ? FVector2D(0.02, 0.43) : P.Def.Look == TEXT("king") ? FVector2D(0.0, 0.41) : FVector2D(-0.02, 0.4);
		P.Hat->Pose(At + (Head * High * FVector2D(Scale.X * Mirror, Scale.Y) + FVector2D(0.f, Lag * High * 0.35f)).GetRotated(Degrees), Degrees + Lag * 22.f, FVector2D(Scale.X * Mirror, Scale.Y));
		P.Hat->Tint(Near.CopyWithNewOpacity(Seen));
	}
	if (P.Def.Depth != 0.f || Seen < 0.05f)
	{
		return;
	}
	const float Low = float(P.Spot.Y + Offset.Y), Close = 1.f - FMath::Clamp(Low / 280.f, 0.f, 1.f);
	const float Across = float(P.Body->Size.X) * (bActs ? 0.62f : 0.9f) * P.Size.Now();
	Stage->Fx->Draw(EFx::Shade, At, High * 1.5f * P.Size.Now(), Shade.CopyWithNewOpacity(0.3f * Seen), 0.f, FMath::Clamp(Across / High, 0.6f, 3.f));
	if (Close > 0.f)
	{
		Stage->Fx->Draw(EFx::Contact, FVector2D(At.X, -5.f), 30.f, FLinearColor(Shade.R * 0.4f, Shade.G * 0.4f, Shade.B * 0.4f, 0.75f * Close * Seen), 0.f, Across * (1.9f - 0.5f * Close) / 30.f);
	}
	if (P.Glow > 0.f)
	{
		const float Pulse = P.Glow * Seen * (0.9f + 0.1f * FMath::Sin(Clock * 3.f));
		Stage->Fx->Draw(EFx::Glow, At, High * 3.2f * P.Size.Now(), P.GlowColor.CopyWithNewOpacity(0.35f * Pulse));
		Stage->Fx->Shine(At, High * 6.f, P.GlowColor * (0.8f * Pulse));
	}
	DrawTrail(P, DeltaSeconds);
}

/** The same wing as the bird in the game: it swings around its shoulder and shows the picture nearest to its angle. */
void ACutscene::PoseWing(FPuppet& P, const FVector2D& Offset, float Degrees, const FVector2D& Scale, bool bBeating, float DeltaSeconds)
{
	const bool bRaised = P.Pose == TEXT("win") || P.Pose == TEXT("hurt");
	P.WingAngle.Step(DeltaSeconds, bBeating ? 10.f + 58.f * FMath::Sin(Clock * 21.f) : bRaised ? 34.f + 22.f * FMath::Sin(Clock * 13.f) : 0.f, 420.f, 22.f);
	const float Up = P.WingAngle.Value;
	const bool bFolded = !bBeating && !bRaised && Up < 12.f;
	const bool bHigh = Up > 25.f, bLow = Up < -15.f;
	P.Wing->Show(bFolded ? TEXT("wing_fold") : bHigh ? TEXT("wing_up") : bLow ? TEXT("wing_down") : TEXT("wing_out"));
	const float Painted = bFolded ? 0.f : bHigh ? 42.f : bLow ? -38.f : 8.f;
	const float Swing = -FMath::Clamp(Up - Painted, -30.f, 30.f), Side = Scale.X < 0.f ? -1.f : 1.f;
	const FVector2D Shoulder = FVector2D(-0.086, -0.032) * P.Def.High * Scale;
	const FVector2D Reach = (-WingShoulder * P.Wing->Size).GetRotated(Swing) * Scale;
	P.Wing->Pose(Offset + (Shoulder + Reach).GetRotated(Degrees), Degrees + Swing * Side, Scale);
}

void ACutscene::DrawTrail(FPuppet& P, float DeltaSeconds)
{
	if (P.Trail.IsEmpty())
	{
		return;
	}
	// A soft ribbon with bright pieces in it, like the bird's trail in the game. Dropped along the whole path of this frame, so speed leaves no gaps.
	const EFx Kind = ParticleFor(P.Trail);
	const float Bright = Kind == EFx::Star || Kind == EFx::Glow ? 1.7f : 1.f;
	const FVector2D Now = OnSet(P.Middle), Was = P.TrailDue > 0.f ? P.TrailSpot : Now;
	P.TrailDue += DeltaSeconds;
	P.TrailSpot = Now;
	const int32 Pieces = FMath::Clamp(FMath::CeilToInt(float(FVector2D::Distance(Now, Was)) / 14.f), 1, 12);
	for (int32 i = 0; i < Pieces; ++i)
	{
		FParticle Bit;
		Bit.Position = FMath::Lerp(Was, Now, (i + 1.f) / Pieces);
		Bit.Life = 0.6f;
		Bit.StartSize = 0.45f * P.Def.High;
		Bit.EndSize = 6.f;
		Bit.Color = P.TrailColor.CopyWithNewOpacity(0.28f);
		Stage->Fx->Emit(EFx::Dot, Bit);
		if (FMath::RandHelper(2) == 0)
		{
			Bit.Position += FVector2D(FMath::FRandRange(-0.25f, 0.25f), FMath::FRandRange(-0.25f, 0.25f)) * P.Def.High;
			Bit.Velocity = FVector2D(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-60.f, 30.f));
			Bit.Life = FMath::FRandRange(0.6f, 1.1f);
			Bit.StartSize = FMath::FRandRange(0.2f, 0.45f) * P.Def.High;
			Bit.Spin = FMath::FRandRange(-220.f, 220.f);
			Bit.Color = FLinearColor(P.TrailColor.R * Bright, P.TrailColor.G * Bright, P.TrailColor.B * Bright, Kind == EFx::Smoke ? 0.45f : 0.85f);
			Stage->Fx->Emit(Kind, Bit);
		}
	}
}

TArray<ACutscene::FSpeech> ACutscene::Speeches() const
{
	TArray<FSpeech> Out;
	for (const FPuppet& P : Puppets)
	{
		if (P.SayAge < P.SaySecs)
		{
			Out.Add({ P.Says, OnSet(P.Middle + FVector2D(0.f, P.Def.High * 0.5f * P.Size.Now())), P.SayAge, P.SaySecs - P.SayAge });
		}
	}
	return Out;
}

void ACutscene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Stage)
	{
		return;
	}
	Clock += DeltaSeconds;
	TitleAge += DeltaSeconds;
	Flash = FMath::Max(0.f, Flash - DeltaSeconds * 2.5f);
	for (; Scene.Cues.IsValidIndex(NextCue) && Scene.Cues[NextCue].At <= Clock; ++NextCue)
	{
		Play(Scene.Cues[NextCue]);
	}
	for (FPuppet& P : Puppets)
	{
		StepPuppet(P, DeltaSeconds);
	}
	for (FGlide* Glide : { &CameraX, &CameraZ, &CameraWide, &VeilStrength })
	{
		Glide->Step(DeltaSeconds);
	}
	Veil = VeilColor.CopyWithNewOpacity(VeilStrength.Now());
	const FVector2D With = Puppets.IsValidIndex(Followed) ? Puppets[Followed].Middle : FVector2D::ZeroVector;
	const FVector2D Drift(FMath::Sin(Clock * 0.7f) * 5.f, FMath::Sin(Clock * 0.9f) * 4.f); // A held camera is never quite still.
	Stage->Frame(OnSet(With + Drift + FVector2D(CameraX.Now(), CameraZ.Now())), CameraWide.Now(), 60.f, true);
}
