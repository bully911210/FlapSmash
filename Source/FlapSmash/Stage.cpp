#include "Stage.h"

#include "Art.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "FlapRules.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Pieces.h"

namespace
{
	constexpr float FieldOfView = 30.f;
	constexpr float DistancePerWidth = 1.8660254f; // 0.5 / tan(15 degrees)
	constexpr float ScreenShape = 9.f / 16.f;
	constexpr float PillarWidth = 150.f;
	constexpr float GroundTile = 2800.f;
	constexpr float ShockSeconds = 0.55f;
	/** Hanging pillars are painted this much higher than they can be hit, because a nearly square screen sees above them. */
	constexpr float SquareScreenExtra = 1500.f;
	const FVector2D SkySize(11200.f, 4800.f);
	const FVector2D MiddleSize(7800.f, 2600.f);
	const FVector2D FarSize(9900.f, 3300.f);
	constexpr float SkyDepth = 6000.f, FarDepth = 4000.f, MiddleDepth = 2200.f;
	/** How much of a blast's light reaches each layer. */
	constexpr float SkyLit = 0.1f, FarLit = 0.3f, MiddleLit = 0.7f;

	FLinearColor Hex(const FString& Color) { return FLinearColor(FColor::FromHex(Color)); }
	/** A level's tint. Empty means leave the painting as it is. */
	FLinearColor StageLookTint(const FString& Color) { return Color.IsEmpty() ? FLinearColor::White : Hex(Color); }

	/** Turns a picture's colours for this level and lays a tint over it. */
	void StageRecolour(USprite* Sprite, const FLookDef& Look, const FLinearColor& Tint)
	{
		Sprite->Set(TEXT("Hue"), Look.Hue);
		Sprite->Set(TEXT("Sat"), Look.Saturation);
		Sprite->Tint(Tint);
	}

	/** Slides a painting, but never so far that a 16:9 screen can see past its edge. Wider screens see the copies from PaintWide. */
	float StageSlide(float Shift, float PaintWidth, float Depth, float RightEdge)
	{
		constexpr float PaintX = 1000.f, LeftView = -430.f, Spread = 0.268f; // tan(15 degrees)
		const float SlackRight = FMath::Max(0.f, (LeftView - Depth * Spread) - (PaintX - PaintWidth * 0.5f));
		const float SlackLeft = FMath::Max(0.f, (PaintX + PaintWidth * 0.5f) - (RightEdge + Depth * Spread));
		return FMath::Clamp(Shift, -SlackLeft, SlackRight);
	}
}

namespace
{
	/** Height over width of the real screen, or 16:9 when there is none. */
	float StageRealShape()
	{
		FVector2D Pixels = FVector2D::ZeroVector;
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(Pixels);
		}
		return Pixels.X > 1.0 && Pixels.Y > 1.0 ? float(Pixels.Y / Pixels.X) : ScreenShape;
	}
}

AGate::AGate()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UBoxComponent* AGate::AddPillar(const FString& World, const FLookDef& Look, float FromZ, float ToZ, bool bHanging)
{
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(FVector(PillarWidth * 0.5f, 50.f, (ToZ - FromZ) * 0.5f));
	Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Box->SetupAttachment(RootComponent);
	Box->SetRelativeLocation(FVector(0.f, 0.f, (FromZ + ToZ) * 0.5f));
	Box->RegisterComponent();

	// Whole pillars are stacked from the gap outwards, so the capital always frames the gap.
	const FString Name = TEXT("pillar_") + World;
	const FSpriteInfo Info = UArt::Get(this).Info(Name);
	const float SpriteWidth = PillarWidth / Info.Core.GetSize().X;
	const float Tall = SpriteWidth / Info.Aspect;
	const float Trim = Info.Core.Min.Y * Tall;
	const float Side = (Info.Core.GetCenter().X - 0.5f) * SpriteWidth;
	const float Painted = ToZ - FromZ + (bHanging ? SquareScreenExtra : 0.f);
	for (float Covered = 0.f; Covered < Painted; Covered += Tall * 0.97f)
	{
		USprite* Sprite = USprite::Add(this, Name, FVector2D(SpriteWidth, Tall), Layer::Gate);
		const float Z = bHanging ? FromZ - Trim + Tall * 0.5f + Covered : ToZ + Trim - Tall * 0.5f - Covered;
		Sprite->Pose(FVector2D(-Side, Z), 0.f, FVector2D(1.f, bHanging ? -1.f : 1.f));
		StageRecolour(Sprite, Look, StageLookTint(Look.GroundTint));
	}
	return Box;
}

void AGate::Setup(const FGateDef& InDef, const FString& World, const FLookDef& Look)
{
	Def = InDef;
	const float Half = Def.GapSize * 0.5f;
	AddPillar(World, Look, -FMath::Abs(Def.Travel) - 60.f, Def.GapZ - Half, false);
	AddPillar(World, Look, Def.GapZ + Half, FlapRules::PipeTop, true);
	SetActorLocation(FVector(Def.X, 0.f, 0.f));
	SetActorTickEnabled(Def.Travel != 0.f && Def.Seconds > 0.f);
}

void AGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	SetActorLocation(FVector(Def.X, 0.f, FMath::Sin(Clock / Def.Seconds * UE_TWO_PI) * Def.Travel));
}

AStage::AStage()
{
	PrimaryActorTick.bCanEverTick = true;
	UBoxComponent* Floor = CreateDefaultSubobject<UBoxComponent>(TEXT("Floor"));
	Floor->SetBoxExtent(FVector(12000.f, 200.f, 500.f));
	Floor->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	RootComponent = Floor;
}

void AStage::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(FVector(1000.f, 0.f, -500.f));
	Fx = GetWorld()->SpawnActor<AFx>();
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(1000.f, 5600.f, 700.f), FRotator(0.f, -90.f, 0.f));
	UCameraComponent* View = Camera->GetCameraComponent();
	View->SetFieldOfView(FieldOfView);
	View->SetConstraintAspectRatio(false);

	// The paintings already hold the final colours, so the film look is switched off and only light effects bloom.
	FPostProcessSettings& Look = View->PostProcessSettings;
	Look.bOverride_ToneCurveAmount = Look.bOverride_ExpandGamut = Look.bOverride_BlueCorrection = true;
	Look.ToneCurveAmount = Look.ExpandGamut = Look.BlueCorrection = 0.f;
	Look.bOverride_BloomIntensity = Look.bOverride_BloomThreshold = true;
	Look.BloomIntensity = 0.85f;
	Look.BloomThreshold = 1.05f;
	// Fixed exposure with no gain, so a colour on the canvas is the same colour on the screen.
	Look.bOverride_AutoExposureMethod = Look.bOverride_AutoExposureBias = Look.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Look.AutoExposureMethod = AEM_Manual;
	Look.AutoExposureBias = 0.f;
	Look.AutoExposureApplyPhysicalCameraExposure = false;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.f;
	Lens = UMaterialInstanceDynamic::Create(UArt::Get(this).LensMaterial, this);
	Look.AddBlendable(Lens, 1.f);
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		Player->SetViewTarget(Camera);
	}
}

USprite* AStage::Paint(const FString& Name, const FVector2D& At, float Depth, const FVector2D& Size, int32 DrawOrder, float Mirror, float Turn)
{
	USprite* Sprite = USprite::Add(this, Name, Size, DrawOrder);
	Sprite->SetDepth(-Depth);
	const FVector2D Local = At - FVector2D(GetActorLocation().X, GetActorLocation().Z);
	Sprite->Pose(Local, Turn, FVector2D(Mirror, 1.f));
	Set.Add(Sprite);
	return Sprite;
}

void AStage::PaintWide(const FString& Name, const FVector2D& At, float Depth, const FVector2D& Size, int32 DrawOrder, float Mirror, float Turn, TFunctionRef<void(USprite&)> Finish)
{
	for (int32 Side = -1; Side <= 1; ++Side)
	{
		Finish(*Paint(Name, At + FVector2D(Size.X * Side, 0.f), Depth, Size, DrawOrder, Side ? -Mirror : Mirror, Turn));
	}
}

void AStage::Dress(const FLevelDef& Level, const FWorldDef& InWorld)
{
	World = InWorld;
	const FLookDef& Paintwork = Level.Look;
	World.Air = Paintwork.Air.IsEmpty() ? World.Air : Paintwork.Air;
	World.Glow = Paintwork.Glow.IsEmpty() ? World.Glow : Paintwork.Glow;
	World.Dust = Paintwork.Dust.IsEmpty() ? World.Dust : Paintwork.Dust;
	World.Shade = Paintwork.Shade.IsEmpty() ? World.Shade : Paintwork.Shade;
	World.RayStrength = Paintwork.RayStrength < 0.f ? World.RayStrength : Paintwork.RayStrength;
	Winds = Level.Winds;
	for (USprite* Sprite : Set)
	{
		Sprite->DestroyComponent();
	}
	Set.Reset();
	Sling.Reset();
	Turning.Reset();
	Mist.Reset();
	Fx->Clear();
	Fx->Haze = Hex(World.Dust);

	float RightEdge = 1500.f;
	for (const FBlockDef& Block : Level.Blocks)
	{
		RightEdge = FMath::Max(RightEdge, Block.X + Block.Width * 0.5f + 230.f);
	}
	const float Mirrored = Paintwork.bFlip ? -1.f : 1.f;
	const float SkyX = 1000.f + StageSlide(Paintwork.SkyShift, float(SkySize.X), SkyDepth, RightEdge);
	const auto FinishSky = [&Paintwork](USprite& Sky)
	{
		StageRecolour(&Sky, Paintwork, StageLookTint(Paintwork.SkyTint));
		Sky.Set(TEXT("Lit"), SkyLit);
	};
	PaintWide(TEXT("bg_") + World.Id, FVector2D(SkyX, 640.f), SkyDepth, SkySize, Layer::Sky, Mirrored, 0.f, FinishSky);
	// The same sky upside down above it, for nearly square screens. It overlaps a little, so no line of nothing shows between them.
	PaintWide(TEXT("bg_") + World.Id, FVector2D(SkyX, 640.f + SkySize.Y - 8.f), SkyDepth, SkySize, Layer::Sky - 1, -Mirrored, 180.f, FinishSky);
	if (UArt::Get(this).Has(TEXT("far_") + World.Id))
	{
		const float FarX = 1000.f + StageSlide(Paintwork.SkyShift * 0.8f, float(FarSize.X), FarDepth, RightEdge);
		PaintWide(TEXT("far_") + World.Id, FVector2D(FarX, 760.f), FarDepth, FarSize, Layer::Far, Mirrored, 0.f, [&Paintwork](USprite& Far)
		{
			StageRecolour(&Far, Paintwork, StageLookTint(Paintwork.SkyTint));
			Far.Set(TEXT("Lit"), FarLit);
		});
	}
	// Mist lies between the layers and pushes each one back.
	const FLinearColor Dust = Hex(World.Dust) * StageLookTint(Paintwork.SkyTint);
	struct FBand { float Depth, Z, Alpha, Drift; FVector2D Size; int32 Order; };
	for (const FBand& Band : { FBand{ 3000.f, 330.f, 0.42f, 420.f, FVector2D(11000.f, 1500.f), Layer::Rays + 2 }, FBand{ 1100.f, 170.f, 0.20f, -300.f, FVector2D(8200.f, 760.f), Layer::Middle + 2 } })
	{
		const FVector2D At(1000.f, Band.Z);
		USprite* Sheet = Paint(TEXT("fx_mist"), At, Band.Depth, Band.Size, Band.Order);
		Sheet->Tint(FLinearColor(Dust.R, Dust.G, Dust.B, Band.Alpha));
		Mist.Add({ Sheet, At, Band.Drift });
	}
	// The hills grow from their bottom edge, so a small scale never leaves a gap above the ground.
	// Lifting them would leave one too, so a lift makes them taller instead.
	const float Taller = 1.f + FMath::Max(Paintwork.MidLift, 0.f) / float(MiddleSize.Y);
	const FVector2D Hills = MiddleSize * FMath::Max(Paintwork.MidScale, 0.5f) * Taller;
	const float HillX = 1000.f + StageSlide(Paintwork.MidShift, float(Hills.X), MiddleDepth, RightEdge);
	const float HillZ = 860.f + float(Hills.Y - MiddleSize.Y) * 0.5f + FMath::Min(Paintwork.MidLift, 0.f);
	PaintWide(TEXT("mid_") + World.Id, FVector2D(HillX, HillZ), MiddleDepth, Hills, Layer::Middle, Mirrored, 0.f, [&Paintwork](USprite& Middle)
	{
		StageRecolour(&Middle, Paintwork, StageLookTint(Paintwork.MidTint));
		Middle.Set(TEXT("Lit"), MiddleLit);
	});

	const FString Ground = TEXT("ground_") + World.Id;
	const FSpriteInfo Info = UArt::Get(this).Info(Ground);
	const float Deep = GroundTile / Info.Aspect;
	for (int32 i = -2; i <= 3; ++i)
	{
		// Every second tile is mirrored, so the joins always match.
		USprite* Tile = Paint(Ground, FVector2D(GroundTile * i, -(0.5f - Info.Core.Min.Y) * Deep), 0.f, FVector2D(GroundTile, Deep), Layer::Ground, i % 2 ? -1.f : 1.f);
		StageRecolour(Tile, Paintwork, StageLookTint(Paintwork.GroundTint));
		// The same earth upside down below it, for nearly square screens. Half a turn plus a mirror only swaps top and bottom.
		USprite* Below = Paint(Ground, FVector2D(GroundTile * i, -(1.5f - Info.Core.Min.Y) * Deep + 4.f), 0.f, FVector2D(GroundTile, Deep), Layer::Ground - 1, i % 2 ? 1.f : -1.f, 180.f);
		StageRecolour(Below, Paintwork, StageLookTint(Paintwork.GroundTint));
	}
	for (const FDecoDef& Deco : Level.Decos)
	{
		const bool bNear = Deco.Layer >= 2;
		const float Depth = Deco.Layer == 0 ? 60.f : bNear ? -1300.f : -20.f;
		const FVector2D At(Deco.X, Deco.Z + Deco.Height * 0.46f);
		const float Mirror = FMath::Fmod(FMath::Abs(Deco.X), 2.f) < 1.f ? 1.f : -1.f; // Odd positions face the other way.
		USprite* Sprite = Paint(Deco.Sprite, At, Depth, FVector2D(0.f, Deco.Height), Deco.Layer == 0 ? Layer::Behind : bNear ? Layer::Near : Layer::Front, Mirror);
		FLinearColor Depthwise = Deco.Layer == 0 ? FLinearColor(0.72f, 0.76f, 0.84f) : FLinearColor::White;
		if (bNear)
		{
			const FLinearColor Shade = Hex(World.Shade);
			Depthwise = FLinearColor(Shade.R, Shade.G, Shade.B, 0.92f); // Close shapes are dark frames.
		}
		StageRecolour(Sprite, Paintwork, Depthwise * StageLookTint(Paintwork.GroundTint).CopyWithNewOpacity(1.f));
		if (Deco.Spin != 0.f)
		{
			Turning.Add({ Sprite, At, Deco.Spin, Mirror });
		}
		else if (Deco.Sprite.Contains(TEXT("meadow")) || Deco.Sprite.Contains(TEXT("deco2_frost")))
		{
			Sprite->Set(TEXT("Sway"), Deco.Height * 0.035f);
		}
	}

	if (Level.SlingZ <= 0.f)
	{
		return; // The bare set of a story scene.
	}
	const FVector2D Rest(Level.SlingX, Level.SlingZ);
	Paint(TEXT("slingshot"), FVector2D(Rest.X, Rest.Y * 0.53f), 0.f, FVector2D(0.f, Rest.Y * 1.2f), Layer::SlingBack + 1);
	for (const int32 Order : { int32(Layer::SlingBack), int32(Layer::SlingFront) })
	{
		USprite* Band = Paint(TEXT("fx_band"), Rest, 0.f, FVector2D(100.f, 100.f), Order);
		Band->Tint(Order == Layer::SlingBack ? FLinearColor(0.10f, 0.03f, 0.05f) : FLinearColor(0.22f, 0.06f, 0.07f));
		Sling.Add(Band);
	}
}

void AStage::DrawSling(const FVector2D& Rest, const FVector2D& Bird, bool bLoaded)
{
	const FVector2D Origin(GetActorLocation().X, GetActorLocation().Z);
	const float Arm = Rest.Y * 0.36f;
	const FVector2D Away = (Bird - Rest).GetSafeNormal();
	const FVector2D Pocket = bLoaded ? Bird + Away * FlapRules::BirdRadius * 0.9f : Rest - FVector2D(0.f, FlapRules::BirdRadius * 1.25f); // At rest the rubber hangs under the bird like a cradle.
	for (int32 i = 0; i < Sling.Num(); ++i)
	{
		const FVector2D Tip = Rest + FVector2D(i == 0 ? Arm : -Arm, Rest.Y * 0.06f);
		const FVector2D Along = Pocket - Tip;
		const float Length = float(Along.Size()) + 14.f;
		const float Thick = FMath::Clamp(30.f - Length * 0.035f, 13.f, 24.f); // Rubber thins as it stretches.
		Sling[i]->Pose((Tip + Pocket) * 0.5f - Origin, FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)), FVector2D(Length / 100.f, Thick / 100.f));
	}
}

void AStage::Frame(const FVector2D& InCentre, float InWidth, float Speed, bool bJump)
{
	const float HalfHeight = InWidth * ScreenShape * 0.5f;
	WantedWidth = InWidth;
	WantedCentre = FVector2D(InCentre.X, FMath::Max(InCentre.Y, HalfHeight - 250.f)); // Never look far below the ground.
	Glide = Speed;
	if (bJump)
	{
		Centre = WantedCentre;
		Width = WantedWidth;
	}
}

bool AStage::Shows(const FVector2D& At, const FVector2D& Half) const
{
	const FVector2D Reach = (At - WantedCentre).GetAbs() + Half;
	return Reach.X <= WantedWidth * 0.5f && Reach.Y <= WantedWidth * ScreenShape * 0.5f;
}

FVector2D AStage::OnScreen(const FVector2D& At, float Shape) const
{
	const float Tall = WantedWidth * FlapRules::StepBack(Shape) * ScreenShape;
	return FVector2D(0.5 + (At.X - WantedCentre.X) * Shape / Tall, 0.5 - (At.Y - WantedCentre.Y) / Tall);
}

void AStage::Shock(const FVector2D& At, float Strength)
{
	if (ShockAge > ShockSeconds * 0.5f || Strength > ShockStrength)
	{
		ShockAt = At;
		ShockStrength = Strength;
		ShockAge = 0.f;
	}
}

void AStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The camera and the lens keep real speed during slow motion.
	RealDelta = DeltaSeconds / FMath::Max(UGameplayStatics::GetGlobalTimeDilation(this), 0.01f);
	Clock += DeltaSeconds;
	const FVector2D Origin(GetActorLocation().X, GetActorLocation().Z);
	for (const FTurning& T : Turning)
	{
		if (T.Sprite.IsValid())
		{
			T.Sprite->Pose(T.At - Origin, Clock * T.Speed, FVector2D(T.Mirror, 1.f));
		}
	}
	if (!World.Id.IsEmpty())
	{
		DrawMist();
		DrawShade();
		DrawAir(DeltaSeconds);
		DrawWind(DeltaSeconds);
	}
	UpdateCamera(RealDelta);
}

void AStage::DrawMist()
{
	const FVector2D Origin(GetActorLocation().X, GetActorLocation().Z);
	for (const FMist& Sheet : Mist)
	{
		if (Sheet.Sprite.IsValid())
		{
			Sheet.Sprite->Pose(Sheet.At - Origin + FVector2D(FMath::Sin(Clock * 0.05f) * Sheet.Drift, FMath::Sin(Clock * 0.13f) * 30.f));
		}
	}
}

void AStage::DrawShade()
{
	constexpr float Reach = 2.3f, Behind = 0.42f, Under = 0.75f, Fades = 280.f, Thick = 30.f;
	const FLinearColor Dark = Hex(World.Shade);
	const auto Ground = [&](const FVector2D& At, float Wide, float Low)
	{
		const float Near = 1.f - FMath::Clamp(Low / Fades, 0.f, 1.f);
		if (Near > 0.f)
		{
			const float Across = Wide * (1.9f - 0.5f * Near);
			Fx->Draw(EFx::Contact, FVector2D(At.X, -5.f), Thick, FLinearColor(Dark.R * 0.4f, Dark.G * 0.4f, Dark.B * 0.4f, Under * Near), 0.f, Across / Thick);
		}
	};
	for (TActorIterator<ABlock> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden())
		{
			continue;
		}
		const float Turn = It->GetActorRotation().Pitch;
		const FVector2D At = It->Spot(), Size = It->Size;
		const float C = FMath::Abs(FMath::Cos(FMath::DegreesToRadians(Turn))), S = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Turn)));
		const FVector2D Box(Size.X * C + Size.Y * S, Size.X * S + Size.Y * C);
		const float Halo = float(Size.Y) + 90.f, Long = float(Size.X) + 90.f;
		Fx->Draw(EFx::Shade, At + FVector2D(-14.f, -12.f), Halo * Reach * 0.72f, FLinearColor(Dark.R, Dark.G, Dark.B, Behind), Turn, Long / Halo);
		Ground(At, float(Box.X), float(At.Y - Box.Y * 0.5f));
	}
	for (TActorIterator<ABird> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden())
		{
			Ground(It->Spot(), FlapRules::BirdRadius * 2.f, float(It->Spot().Y) - FlapRules::BirdRadius);
		}
	}
}

void AStage::DrawAir(float DeltaSeconds)
{
	const FLinearColor Glow = Hex(World.Glow);
	for (int32 i = 0; i < 4 && World.RayStrength > 0.f; ++i)
	{
		const float Pulse = 0.65f + 0.35f * FMath::Sin(Clock * 0.45f + i * 1.9f);
		Fx->Draw(EFx::Ray, FVector2D(Centre.X * 0.35f + 100.f + i * 760.f, 1150.f), 2500.f,
			FLinearColor(Glow.R, Glow.G, Glow.B, World.RayStrength * Pulse), -26.f + i * 2.f, 0.20f + 0.05f * (i % 3));
	}

	const bool bSnow = World.Air == TEXT("snow"), bPetals = World.Air == TEXT("petals"), bEmbers = World.Air == TEXT("embers");
	const float Every = bSnow ? 0.022f : bPetals ? 0.11f : 0.05f;
	for (AirDue += DeltaSeconds; AirDue > Every; AirDue -= Every)
	{
		const float Half = Width * 0.6f;
		FParticle P;
		P.Position = Centre + FVector2D(FMath::FRandRange(-Half, Half), FMath::FRandRange(-Half, Half) * 0.55f);
		P.FadeIn = 0.25f;
		P.Life = FMath::FRandRange(3.f, 6.f);
		P.Color = Glow;
		if (bSnow)
		{
			P.Position.Y += Half * 0.35f;
			P.Velocity = FVector2D(FMath::FRandRange(-120.f, -30.f), FMath::FRandRange(-190.f, -80.f));
			P.StartSize = P.EndSize = FMath::Pow(FMath::FRand(), 3.f) * 26.f + 6.f;
			P.Color = FLinearColor(1.f, 1.f, 1.f, 0.85f);
			Fx->Emit(EFx::Dot, P);
		}
		else if (bPetals)
		{
			P.Velocity = FVector2D(FMath::FRandRange(60.f, 170.f), FMath::FRandRange(-60.f, 10.f));
			P.StartSize = P.EndSize = FMath::FRandRange(12.f, 26.f);
			P.Spin = FMath::FRandRange(-160.f, 160.f);
			P.Angle = FMath::FRandRange(0.f, 360.f);
			P.Color.A = 0.9f;
			Fx->Emit(EFx::Shard, P);
			P.StartSize = P.EndSize = FMath::FRandRange(10.f, 24.f);
			P.Color = FLinearColor(1.6f, 1.5f, 1.f, 0.55f);
			Fx->Emit(EFx::Glow, P); // Pollen in the light.
		}
		else
		{
			P.Velocity = bEmbers ? FVector2D(FMath::FRandRange(-40.f, 90.f), FMath::FRandRange(70.f, 230.f)) : FVector2D(FMath::FRandRange(-14.f, 14.f), FMath::FRandRange(4.f, 26.f));
			P.StartSize = FMath::FRandRange(12.f, bEmbers ? 34.f : 80.f);
			P.EndSize = bEmbers ? 2.f : P.StartSize;
			P.Color = FLinearColor(Glow.R * 2.f, Glow.G * 2.f, Glow.B * 2.f, 0.8f);
			Fx->Emit(bEmbers ? EFx::Glow : EFx::Star, P);
		}
	}
}

void AStage::DrawWind(float DeltaSeconds)
{
	constexpr float Every = 0.012f;
	for (WindDue += DeltaSeconds; WindDue > Every; WindDue -= Every)
	{
		for (const FWindDef& Wind : Winds)
		{
			// Falling air starts high, streams down and is violet, so it never looks like a lift.
			const bool bDown = Wind.Lift < 0.f;
			FParticle P;
			P.Position = FVector2D(Wind.X + FMath::FRandRange(-0.45f, 0.45f) * Wind.Width, (bDown ? FMath::FRandRange(0.4f, 1.f) : FMath::FRandRange(0.f, 0.75f)) * Wind.Height);
			P.Velocity = FVector2D(0.f, FMath::FRandRange(520.f, 900.f) * (bDown ? -1.f : 1.f));
			P.Life = 0.7f;
			P.FadeIn = 0.35f;
			P.StartSize = FMath::FRandRange(60.f, 150.f);
			P.EndSize = P.StartSize;
			P.Angle = bDown ? -90.f : 90.f;
			P.Aspect = 2.4f;
			P.Color = bDown ? FLinearColor(1.25f, 0.75f, 1.6f, 0.55f) : FLinearColor(0.75f, 1.3f, 1.6f, 0.55f);
			Fx->Emit(EFx::Wind, P);
			// White streaks that also show against a bright sky.
			P.Position.X = Wind.X + FMath::FRandRange(-0.48f, 0.48f) * Wind.Width;
			P.Velocity.Y *= 1.3f;
			P.StartSize = P.EndSize = FMath::FRandRange(7.f, 15.f);
			P.Streak = 0.011f;
			P.Color = FLinearColor(1.f, 1.f, 1.f, 0.75f);
			Fx->Emit(EFx::Dot, P);
		}
	}
	for (const FWindDef& Wind : Winds)
	{
		const bool bDown = Wind.Lift < 0.f;
		const float Glow = 0.30f + 0.06f * FMath::Sin(Clock * 3.f);
		Fx->Draw(EFx::Ray, FVector2D(Wind.X, Wind.Height * 0.45f), Wind.Height * 1.1f, bDown ? FLinearColor(0.6f, 0.3f, 0.95f, Glow) : FLinearColor(0.25f, 0.65f, 0.95f, Glow), bDown ? 0.f : 180.f, Wind.Width / Wind.Height * 1.5f);
	}
}

void AStage::UpdateCamera(float DeltaSeconds)
{
	const float Blend = 1.f - FMath::Exp(-Glide * DeltaSeconds);
	Centre = FMath::Lerp(Centre, WantedCentre, Blend);
	Width = FMath::Lerp(Width, WantedWidth, Blend);
	Trauma = FMath::Max(0.f, Trauma - DeltaSeconds * 1.7f);
	const float Force = Trauma * Trauma;
	const float T = Clock * 23.f;
	// The engine keeps the height of the view. A long phone screen then shows more at the sides by itself, but a squarer
	// one would lose its sides and the slingshot with them, so the camera steps back until the full width fits.
	const float Shape = StageRealShape();
	const float StepBack = FlapRules::StepBack(Shape);
	const float Seen = Width * StepBack * ScreenShape / Shape;
	const FVector2D Jitter = FVector2D(FMath::PerlinNoise1D(T), FMath::PerlinNoise1D(T + 71.3f)) * Force * Width * 0.045f;
	const float Roll = FMath::PerlinNoise1D(T + 139.7f) * Force * 3.2f;
	Camera->SetActorLocationAndRotation(FVector(Centre.X + Jitter.X, Width * StepBack * DistancePerWidth, Centre.Y + Jitter.Y), FRotator(0.f, -90.f, Roll));

	ShockAge += DeltaSeconds;
	const float Phase = FMath::Clamp(ShockAge / ShockSeconds, 0.f, 1.f);
	const FVector2D Screen = (ShockAt - Centre) / FVector2D(Seen, Seen * Shape);
	const float Fade = FMath::Square(1.f - Phase) * ShockStrength;
	Lens->SetVectorParameterValue(TEXT("Wave"), FLinearColor(0.5f + Screen.X, 0.5f - Screen.Y, 0.05f + Phase * 0.75f, Fade * 0.05f));
	Lens->SetScalarParameterValue(TEXT("Split"), Fade * 0.011f);
	const FLinearColor Shade = Hex(World.Shade);
	Lens->SetVectorParameterValue(TEXT("Shade"), FLinearColor(Shade.R, Shade.G, Shade.B, 0.26f));
}
