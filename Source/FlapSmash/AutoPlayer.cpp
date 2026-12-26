#include "AutoPlayer.h"
#include "Art.h"

#include "Components/SphereComponent.h"
#include "FlapGameMode.h"
#include "FlapHUD.h"
#include "FlapPlayerController.h"
#include "FlapRules.h"
#include "FlapTouch.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Pieces.h"
#include "Stage.h"
#include "EngineUtils.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogAutoPlay, Log, All);

namespace
{
	constexpr float TitleSeconds = 2.6f;
	constexpr float MapSeconds = 2.2f;
	constexpr float WonSeconds = 6.8f;
	constexpr float LostSeconds = 2.5f;
	constexpr float AimSeconds = 1.1f;
}

AAutoPlayer::AAutoPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AAutoPlayer::ReadPlan(const FString& Text)
{
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(";"));
	for (const FString& Part : Parts)
	{
		TArray<FString> N;
		Part.ParseIntoArray(N, TEXT(","));
		N.SetNum(5);
		Shots.Add({ FCString::Atof(*N[0]), FCString::Atof(*N[1]), FCString::Atoi(*N[2]), FCString::Atof(*N[3]), FCString::Atof(*N[4]) });
	}
}

void AAutoPlayer::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Command = FCommandLine::Get();
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	FParse::Value(Command, TEXT("Level="), LevelIndex);
	LevelIndex = FMath::Clamp(LevelIndex, 0, Mode->AllLevels().Num() - 1);
	FParse::Value(Command, TEXT("ShowScreen="), ShowScreen);
	FParse::Value(Command, TEXT("Page="), ShowPage);
	FParse::Value(Command, TEXT("Snap="), SnapEvery);
	FParse::Value(Command, TEXT("SkipAt="), SkipAt);
	bTour = FParse::Param(Command, TEXT("Tour"));
	bMouse = FParse::Param(Command, TEXT("Mouse")) || FlapTouch::IsOn();
	FString Text;
	if (FParse::Value(Command, TEXT("Equip="), Text, false))
	{
		TArray<FString> Outfit; // One reward or several, split by commas.
		Text.ParseIntoArray(Outfit, TEXT(","));
		for (const FString& Id : Outfit)
		{
			Mode->Equip(Id);
		}
	}
	TArray<FString> RunPowers, Picks;
	TMap<FString, int32> Stacks;
	if (FParse::Value(Command, TEXT("Powers="), Text, false))
	{
		Text.ParseIntoArray(RunPowers, TEXT(","));
	}
	if (FParse::Value(Command, TEXT("Upgrades="), Text, false))
	{
		Text.ParseIntoArray(Picks, TEXT(","));
		for (const FString& Pick : Picks)
		{
			FString Id, Count;
			const bool bHasCount = Pick.Split(TEXT(":"), &Id, &Count); // On its own line: arguments may run in any order.
			Stacks.Add(bHasCount ? Id : Pick, FMath::Max(1, FCString::Atoi(*Count)));
		}
	}
	if (!RunPowers.IsEmpty() || !Stacks.IsEmpty())
	{
		Mode->TestRun(RunPowers, Stacks);
	}
	bPlan = FParse::Value(Command, TEXT("Plan="), Text, false);
	if (bPlan)
	{
		ReadPlan(Text);
	}
	else if (FParse::Value(Command, TEXT("Random="), RandomLeft))
	{
		int32 Seed = 1;
		FParse::Value(Command, TEXT("Seed="), Seed);
		FParse::Value(Command, TEXT("MaxFlaps="), MaxFlaps);
		Dice.Initialize(Seed);
		bPowers = !Mode->PowersNow().IsEmpty();
		bWild = FParse::Param(Command, TEXT("WildRun"));
		if (bWild)
		{
			Mode->RunSeed = Seed;
			bPowers = true;
			MakeUpShots();
			Mode->StartRun();
			return;
		}
		MakeUpShots();
	}
	else
	{
		Mode->bSingleBird = true;
		for (const float Power : { 1.f, 0.85f })
		{
			for (const float Angle : { 10.f, 16.f, 22.f, 28.f, 34.f, 40.f })
			{
				Shots.Add({ Angle, Power });
				for (const float FlapBelowZ : { 420.f, 560.f, 700.f, 850.f })
				{
					Shots.Add({ Angle, Power, 1, FlapBelowZ });
					Shots.Add({ Angle, Power, 2, FlapBelowZ });
					Shots.Add({ Angle, Power, 3, FlapBelowZ });
				}
			}
		}
		int32 First = 0, Limit = Shots.Num();
		FParse::Value(Command, TEXT("First="), First);
		Shots.RemoveAt(0, FMath::Clamp(First, 0, Shots.Num() - 1));
		FParse::Value(Command, TEXT("Shots="), Limit);
		Shots.SetNum(FMath::Clamp(Limit, 1, Shots.Num()));
	}
	FString Asked;
	bShowStories = FParse::Value(Command, TEXT("Stories="), Asked, false);
	if (bShowStories)
	{
		FString First, Last;
		if (!Asked.Split(TEXT("-"), &First, &Last) || !Last.IsNumeric())
		{
			StoriesLeft.Add(Asked);
		}
		else
		{
			for (int32 i = FCString::Atoi(*First); i <= FCString::Atoi(*Last); ++i)
			{
				StoriesLeft.Add(FString::FromInt(i));
				StoriesLeft.Add(FString::Printf(TEXT("%d-end"), i));
			}
		}
		return;
	}
	if (FParse::Param(Command, TEXT("StoryCheck")))
	{
		CheckStories();
		return;
	}
	if (!bTour && ShowScreen.IsEmpty())
	{
		Mode->StartLevel(LevelIndex);
	}
}

void AAutoPlayer::MakeUpShots()
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	Shots.Reset();
	Current = 0;
	for (int32 i = 0; i < Mode->AllLevels()[LevelIndex].Birds; ++i)
	{
		AddRandomShot();
	}
}

void AAutoPlayer::AddRandomShot()
{
	Shots.Add({ float(Dice.RandRange(18, 42)), Dice.RandRange(15, 20) * 0.05f, MaxFlaps, -float(Dice.RandRange(1, 9)), bPowers ? Dice.RandRange(8, 22) * 100.f : 0.f });
}

bool AAutoPlayer::ShouldFlap(const FShot& Shot)
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	const FVector2D Spot = Mode->Bird->Spot(), V = Mode->Bird->Velocity();
	if (Shot.FlapBelowZ >= 0.f)
	{
		return V.Y < 0.f && Spot.Y < Shot.FlapBelowZ;
	}
	if (Mode->RealClock - LastFlapAt < 0.25f || V.X < 100.f)
	{
		return false;
	}
	FVector2D Goal(UE_BIG_NUMBER, 0.f);
	const TArray<FGateDef>& Gates = Mode->Level().Gates;
	for (TActorIterator<AGate> Gate(GetWorld()); Gate; ++Gate)
	{
		const float X = Gate->GetActorLocation().X;
		const FGateDef* Def = Gates.FindByPredicate([X](const FGateDef& G) { return FMath::IsNearlyEqual(G.X, X, 1.f); });
		if (Def && X + 90.f > Spot.X && X < Goal.X)
		{
			Goal = FVector2D(X, Def->GapZ + Gate->GetActorLocation().Z);
		}
	}
	// A portal ahead that comes before the next gate is the first thing to aim for.
	for (const FPortalDef& Portal : Mode->Level().Portals)
	{
		if (Portal.X > Spot.X && Portal.X < Goal.X)
		{
			Goal = FVector2D(Portal.X, Portal.Z);
		}
	}
	if (Goal.X == UE_BIG_NUMBER)
	{
		TArray<FVector2D> Villains;
		for (TActorIterator<ABlock> Block(GetWorld()); Block; ++Block)
		{
			if (Block->IsVillain() && Block->Spot().X > Spot.X)
			{
				Villains.Add(Block->Spot());
			}
		}
		if (Villains.IsEmpty())
		{
			return false;
		}
		Goal = Villains[int32(-Shot.FlapBelowZ) % Villains.Num()];
	}
	const float T = (Goal.X - Spot.X) / V.X;
	const float Arrive = Spot.Y + V.Y * T + 0.5f * GetWorld()->GetGravityZ() * T * T;
	if (T > 0.62f && Spot.Y > 260.f)
	{
		return false; // Too early: a flap peaks after about that long.
	}
	// The shot's own number is also how sloppy this player is.
	return Arrive < Goal.Y - 40.f + Shot.FlapBelowZ * 8.f;
}

void AAutoPlayer::StartShot()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	const FShot& Shot = Shots[Current];
	const float Radians = FMath::DegreesToRadians(Shot.Angle);
	// In a plan or with a pointer, pull back like a hand would, so the stretch can be seen.
	const bool bByHand = bPlan || bMouse;
	const float Eased = bByHand ? FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(PullTime / AimSeconds, 0.f, 1.f), 2.f) : 1.f;
	const FVector2D Pull = -FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * Shot.Power * Eased * FlapRules::MaxPull;
	if (bMouse)
	{
		DragShot(PullTime < 0.2f ? FVector2D::ZeroVector : Pull);
	}
	else
	{
		Mode->SetPull(Pull);
	}
	if (!bByHand || PullTime > AimSeconds + 0.25f)
	{
		bCounted = false;
		FlapsUsed = 0;
		PeakZ = 0.f;
		PullTime = 0.f;
		TargetsAtStart = Mode->TargetsLeft;
		Mode->HiddenEnemies(); // Logs any the player could not have seen.
		AFlapHUD* Hud = Cast<AFlapHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
		UE_LOG(LogAutoPlay, Display, TEXT("AIM CHECKED level=%d screen parts=%d"), Mode->Index(), Hud ? Hud->LayOut(*Mode, 9.f / 16.f, false) : 0);
		if (bMouse)
		{
			bHolding = false;
			SendKey(EKeys::LeftMouseButton, IE_Released);
		}
		else
		{
			Mode->Release();
		}
	}
}

void AAutoPlayer::Quit()
{
	UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE level=%d shots=%d wins=%d winsWithoutFlaps=%d"), LevelIndex, Shots.Num(), Wins, WinsWithoutFlaps);
	Current = Shots.Num();
	UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
}

void AAutoPlayer::TickShowScreen()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	AFlapHUD* Hud = Player ? Cast<AFlapHUD>(Player->GetHUD()) : nullptr;
	if (!Hud)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const bool bPause = ShowScreen == TEXT("pause");
	if (ShowOpenedAt == 0.0)
	{
		ShowOpenedAt = Now;
		if (bPause)
		{
			Mode->StartLevel(LevelIndex);
		}
		else if (ShowScreen == TEXT("locker"))
		{
			Mode->ShowLocker();
			Hud->OpenPage(ShowPage);
		}
		else
		{
			Mode->ShowMap();
			Hud->OpenPage(ShowPage);
		}
	}
	else if (ShowShotAt == 0.0)
	{
		if (!bPause || Now - ShowOpenedAt > 1.5)
		{
			if (bPause)
			{
				Mode->SetPaused(true);
			}
			ShowShotAt = Now + 2.5;
		}
	}
	else if (!bShowTaken && Now >= ShowShotAt)
	{
		bShowTaken = true;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("Screen_%s_%d"), *ShowScreen, ShowPage), true, false);
	}
	else if (bShowTaken && Now >= ShowShotAt + 1.0) // Gives the picture time to be written.
	{
		UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE screen=%s page=%d"), *ShowScreen, ShowPage);
		ShowScreen.Reset();
		Current = Shots.Num() + 1;
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
	}
}

void AAutoPlayer::TickStories()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (Mode->State == EFlapState::Story)
	{
		if (SnapEvery > 0.f && Mode->StateClock >= StorySnapAt)
		{
			StorySnapAt += SnapEvery;
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("Story_%s_%05d"), *ShowScreen, SnapCount++), true, false);
		}
		if (SkipAt > 0.f && Mode->StateClock >= SkipAt)
		{
			const bool bSpoke = UArt::Get(this).IsSpeaking();
			Mode->SkipStory();
			Mode->SkipStory();
			const bool bOver = Mode->State != EFlapState::Story;
			SkipAt = 0.f;
			FTimerHandle Later; // The line fades out in a tenth of a second.
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, bSpoke, bOver]()
			{
				UE_LOG(LogAutoPlay, Display, TEXT("SKIP %s scene over=%d, speaking before=%d, after=%d"), *ShowScreen, bOver, bSpoke, UArt::Get(this).IsSpeaking());
				UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
			}), 0.5f, false);
			Current = Shots.Num() + 1;
			StoriesLeft.Reset();
		}
		return;
	}
	if (StoriesLeft.IsEmpty())
	{
		UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE stories"));
		Current = Shots.Num() + 1;
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		return;
	}
	const FString Name = StoriesLeft[0];
	StoriesLeft.RemoveAt(0);
	ShowScreen = Name;
	SnapCount = 0;
	StorySnapAt = 0.f;
	if (Mode->PlayStory(Name, FCString::Atoi(*Name) - 1, [Mode]() { Mode->ShowTitle(); }))
	{
		UE_LOG(LogAutoPlay, Display, TEXT("STORY %s"), *Name);
	}
}

void AAutoPlayer::CheckStories()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	int32 Wrong = 0;
	const auto Expect = [&Wrong](bool bRight, const TCHAR* What)
	{
		Wrong += bRight ? 0 : 1;
		UE_LOG(LogAutoPlay, Display, TEXT("STORYCHECK %s: %s"), bRight ? TEXT("ok") : TEXT("FAILED"), What);
	};
	const auto Watching = [Mode]() { return Mode->State == EFlapState::Story; };
	Mode->bStories = true;
	UE_LOG(LogAutoPlay, Display, TEXT("STORYCHECK stars in the save %d"), Mode->TotalStars());
	Mode->OpenLevel(0);
	Expect(Watching(), TEXT("an unseen level opens with its scene"));
	Mode->SkipStory();
	Expect(Watching(), TEXT("one click does not skip it"));
	Mode->SkipStory();
	Expect(!Watching() && &Mode->Level() == &Mode->AllLevels()[0], TEXT("a second click starts the level"));
	Mode->OpenLevel(0);
	Expect(!Watching(), TEXT("a scene seen once does not come back by itself"));
	Mode->ReplayStory();
	Expect(Watching(), TEXT("STORY in the pause menu shows it again"));
	Mode->EndStory();
	Expect(!Watching() && &Mode->Level() == &Mode->AllLevels()[0], TEXT("the level starts after the replay"));
	Mode->StartLevel(4);
	Mode->LeaveLevel(false);
	Expect(Watching() && &Mode->Level() == &Mode->AllLevels()[4], TEXT("the first king has an ending scene"));
	Mode->EndStory();
	Expect(Mode->IsOpen(5) ? Watching() && &Mode->Level() == &Mode->AllLevels()[5] : Mode->State == EFlapState::Map, TEXT("level 6 follows with its own scene, or the map if level 5 was never won"));
	Mode->EndStory();
	Mode->StartLevel(Mode->AllLevels().Num() - 1);
	Mode->LeaveLevel(true);
	Expect(Watching(), TEXT("the last king has an ending scene"));
	Mode->EndStory();
	Expect(Mode->State == EFlapState::Map, TEXT("the map follows the last ending"));
	UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE storycheck wrong=%d"), Wrong);
	FPlatformMisc::RequestExit(false);
}

void AAutoPlayer::FinishShot()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	const bool bWon = Mode->State == EFlapState::Won;
	Wins += bWon ? 1 : 0;
	WinsWithoutFlaps += bWon && FlapsUsed == 0 ? 1 : 0;
	const FShot& Shot = Shots[FMath::Min(Current, Shots.Num() - 1)];
	UE_LOG(LogAutoPlay, Display, TEXT("Shot L%d %.0f,%.2f,%d,%.0f result=%s hit=%d left=%d stars=%d score=%d endX=%.0f peakZ=%.1f"),
		LevelIndex, Shot.Angle, Shot.Power, FlapsUsed, Shot.FlapBelowZ, bWon ? TEXT("WIN") : TEXT("miss"), TargetsAtStart - Mode->TargetsLeft, Mode->TargetsLeft,
		Mode->Stars, Mode->Score, LastX, PeakZ);
}

void AAutoPlayer::ClickButton(const FString& Label)
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (Mode->RealClock < NextClickAt)
	{
		return;
	}
	NextClickAt = Mode->RealClock + 0.5f;
	AFlapHUD* Hud = Cast<AFlapHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	if (bMouse && Hud)
	{
		const FVector2D Pixel = Hud->ButtonSpot(Label) * Hud->PixelScale();
		Finger = Pixel;
		if (!FlapTouch::IsOn())
		{
			GetWorld()->GetFirstPlayerController()->SetMouseLocation(int32(Pixel.X), int32(Pixel.Y));
		}
		ClickNext = EKeys::LeftMouseButton;
		ClickWait = 4; // Lets the menu notice the pointer first.
		UE_LOG(LogAutoPlay, Display, TEXT("Clicking '%s' at %.0f,%.0f on screen %d"), *Label, Pixel.X, Pixel.Y, int32(Mode->State));
		return;
	}
	const bool bHit = Hud && Hud->ClickAt(Hud->ButtonSpot(Label));
	UE_LOG(LogAutoPlay, Display, TEXT("Button '%s' %s, now on screen %d, level %d"), *Label, bHit ? TEXT("works") : TEXT("NOT FOUND"), int32(Mode->State), Mode->Index());
}

void AAutoPlayer::PressKey(const FKey& Key)
{
	SendKey(Key, IE_Pressed);
	SendKey(Key, IE_Released);
}

void AAutoPlayer::SendFinger(ETouchType::Type Type)
{
	const FTouchId Id(IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), ETouchIndex::Touch1);
	GetWorld()->GetFirstPlayerController()->InputTouch(Id, Type, Finger, 1.f, FPlatformTime::Cycles64());
}

void AAutoPlayer::SendKey(const FKey& Key, EInputEvent Event)
{
	if (FlapTouch::IsOn() && (Key == EKeys::LeftMouseButton || Key == EKeys::SpaceBar))
	{
		if (Key == EKeys::SpaceBar)
		{
			int32 SizeX = 0, SizeY = 0;
			GetWorld()->GetFirstPlayerController()->GetViewportSize(SizeX, SizeY);
			Finger = FVector2D(SizeX, SizeY) * FVector2D(0.5, 0.6); // Flaps are taps on open sky.
		}
		SendFinger(Event == IE_Pressed ? ETouchType::Began : ETouchType::Ended);
		return;
	}
	GetWorld()->GetFirstPlayerController()->InputKey(FInputKeyEventArgs(nullptr, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Key, Event, 0));
}

void AAutoPlayer::PointAt(const FVector2D& Spot)
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	FVector2D Pixel;
	if (Player->ProjectWorldLocationToScreen(FVector(Spot.X, 0.f, Spot.Y), Pixel))
	{
		Finger = Pixel;
		if (FlapTouch::IsOn())
		{
			return;
		}
		Player->SetMouseLocation(int32(Pixel.X), int32(Pixel.Y));
	}
}

void AAutoPlayer::DragShot(const FVector2D& Pull)
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (FlapTouch::IsOn())
	{
		DragFinger(Pull);
	}
	else
	{
		PointAt(Mode->SlingSpot() + Pull);
	}
	if (!bHolding && PullTime > 0.15f)
	{
		bHolding = true;
		PressKey(EKeys::One); // Also tries to change power by key.
		UE_LOG(LogAutoPlay, Display, TEXT("Owned power: %s"), Mode->Equipped() ? *Mode->Equipped()->Name : TEXT("none"));
		SendKey(EKeys::LeftMouseButton, IE_Pressed);
	}
}

void AAutoPlayer::DragFinger(const FVector2D& Pull)
{
	if (!bHolding)
	{
		PointAt(GetWorld()->GetAuthGameMode<AFlapGameMode>()->SlingSpot());
		FingerDownAt = Finger;
		return;
	}
	// The camera can still be moving, so the start is looked up again every time, as the game does.
	FVector Location, Direction;
	if (GetWorld()->GetFirstPlayerController()->DeprojectScreenPositionToWorld(FingerDownAt.X, FingerDownAt.Y, Location, Direction) && !FMath::IsNearlyZero(Direction.Y))
	{
		const FVector Down = Location - Direction * (Location.Y / Direction.Y);
		PointAt(FVector2D(Down.X, Down.Z) + Pull / FlapTouch::PullPerDrag);
		SendFinger(ETouchType::Moved);
	}
}

void AAutoPlayer::UsePowerAt(const FVector2D& Aim)
{
	if (!bMouse)
	{
		GetWorld()->GetAuthGameMode<AFlapGameMode>()->UsePower(Aim);
		return;
	}
	if (FlapTouch::IsOn())
	{
		TapPowerAt(Aim);
		return;
	}
	PointAt(Aim);
	if (!ClickNext.IsValid())
	{
		ClickNext = EKeys::RightMouseButton;
		ClickWait = 2;
	}
}

void AAutoPlayer::TapPowerAt(const FVector2D& Aim)
{
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	const AFlapPlayerController* Player = Cast<AFlapPlayerController>(GetWorld()->GetFirstPlayerController());
	const AFlapHUD* Hud = Player ? Cast<AFlapHUD>(Player->GetHUD()) : nullptr;
	if (!Hud || ClickNext.IsValid() || Mode->RealClock < NextPowerTapAt)
	{
		return;
	}
	if (Player->IsPowerArmed())
	{
		PointAt(Aim);
	}
	else
	{
		const TArray<FString> InHand = Mode->PowersNow();
		const FRewardDef* Power = Mode->Data().Rewards.FindByPredicate([&InHand](const FRewardDef& R) { return R.Kind == TEXT("power") && InHand.Contains(R.Power); });
		Finger = Power ? Hud->ButtonSpot(Power->Id) * Hud->PixelScale() : FVector2D(-1.f, -1.f);
	}
	ClickNext = EKeys::LeftMouseButton;
	ClickWait = 3;
}

void AAutoPlayer::LogMouseAccuracy() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (!Mode->Bird)
	{
		return;
	}
	const FVector Expected = Mode->Bird->GetActorLocation();
	FVector2D Screen;
	FVector World = FVector::ZeroVector, Direction = FVector::RightVector;
	const bool bOk = Player->ProjectWorldLocationToScreen(Expected, Screen) && Player->DeprojectScreenPositionToWorld(Screen.X, Screen.Y, World, Direction);
	const FVector OnPlane = World - Direction * (World.Y / Direction.Y);
	UE_LOG(LogAutoPlay, Display, TEXT("Mouse mapping ok=%d errorCm=%.2f"), bOk, FVector2D(OnPlane.X - Expected.X, OnPlane.Z - Expected.Z).Size());
}

void AAutoPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (!Mode || !Mode->Stage || Current >= Shots.Num() + 1)
	{
		return;
	}
	if (bShowStories)
	{
		TickStories();
		return;
	}
	if (!ShowScreen.IsEmpty())
	{
		TickShowScreen();
		return;
	}
	if (Mode->IsPaused())
	{
		return;
	}
	if (SnapEvery > 0.f && Mode->RealClock >= SnapDue)
	{
		if (SnapCount == 0)
		{
			UE_LOG(LogAutoPlay, Display, TEXT("First picture at %.3f"), GetWorld()->GetAudioTimeSeconds());
		}
		SnapDue += SnapEvery;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("L%d_%05d"), LevelIndex, SnapCount++), true, false);
	}
	if (ClickNext.IsValid() && --ClickWait <= 0)
	{
		PressKey(ClickNext);
		ClickNext = FKey();
		NextPowerTapAt = Mode->RealClock + 0.25f;
		UE_LOG(LogAutoPlay, Display, TEXT("Clicked, now on screen %d, level %d, power ready %d"), int32(Mode->State), Mode->Index(), Mode->bPowerReady);
	}
	if ((Mode->State == EFlapState::Aiming || Mode->State == EFlapState::Flying || Mode->State == EFlapState::Settling) && ++ViewTicks % 6 == 0)
	{
		Mode->HiddenEnemies();
	}
	switch (Mode->State)
	{
	case EFlapState::Title:
		if (Mode->StateClock > TitleSeconds)
		{
			ClickButton(TEXT("MAP"));
		}
		break;
	case EFlapState::Map:
		if (Mode->StateClock > MapSeconds)
		{
			const FLevelDef& Wanted = Mode->AllLevels()[LevelIndex];
			const APlayerController* Player = GetWorld()->GetFirstPlayerController();
			const AFlapHUD* Hud = Cast<AFlapHUD>(Player->GetHUD());
			// Turns to the level's chapter first when its card is on another page, and page by page to a chapter whose tab is not on show.
			const auto OnShow = [Hud](const FString& Label) { return !Hud || Hud->ButtonSpot(Label).X >= 0.f; };
			const int32 FirstOnShow = Mode->AllLevels().IndexOfByPredicate([&OnShow](const FLevelDef& L) { return OnShow(L.Chapter); });
			const FString Turn = LevelIndex < FirstOnShow ? TEXT("PREV") : TEXT("NEXT");
			ClickButton(OnShow(Wanted.Name) ? Wanted.Name : OnShow(Wanted.Chapter) ? Wanted.Chapter : Turn);
		}
		break;
	case EFlapState::Intro:
		if (!bPlan)
		{
			LogMouseAccuracy();
			Mode->SkipIntro();
		}
		break;
	case EFlapState::Aiming:
		if (Current >= Shots.Num() && RandomLeft > 0)
		{
			AddRandomShot(); // An upgrade gave another bird.
		}
		if (Current >= Shots.Num())
		{
			FinishShot();
			Quit();
			break;
		}
		PullTime += DeltaSeconds;
		StartShot();
		break;
	case EFlapState::Flying:
		if (Mode->Bird)
		{
			const FShot& Shot = Shots[Current];
			const FVector2D Spot = Mode->Bird->Spot();
			LastX = Spot.X;
			PeakZ = FMath::Max(PeakZ, float(Spot.Y));
			UE_LOG(LogAutoPlay, Verbose, TEXT("Path %d %.0f %.0f %d"), Attempts * 10 + Current, Spot.X, Spot.Y, FlapsUsed);
			const bool bFingerBusy = FlapTouch::IsOn() && ClickNext.IsValid(); // One finger does one thing at a time.
			if (FlapsUsed < Shot.Flaps && !bFingerBusy && ShouldFlap(Shot))
			{
				LastFlapAt = Mode->RealClock;
				++FlapsUsed;
				PressKey(EKeys::SpaceBar);
			}
			if (Shot.PowerAtX > 0.f && Spot.X > Shot.PowerAtX && Mode->bPowerReady)
			{
				// The bot has no mouse, so it points at the nearest villain by itself.
				FVector2D Aim(Spot.X + 500.f, 0.f);
				double Nearest = UE_BIG_NUMBER;
				for (TActorIterator<ABlock> Block(GetWorld()); Block; ++Block)
				{
					const double Far = FVector2D::Distance(Block->Spot(), Spot);
					if (Block->IsVillain() && Block->Spot().X > Spot.X && Far < Nearest)
					{
						Nearest = Far;
						Aim = Block->Spot();
					}
				}
				UsePowerAt(Aim);
			}
		}
		break;
	case EFlapState::Locker:
		break;
	case EFlapState::Draft:
		if (Mode->StateClock > (SnapEvery > 0.f ? 1.6f : 0.4f))
		{
			Mode->TakeCard(Dice.RandRange(0, Mode->Run.Offer.Num() - 1));
			LevelIndex = Mode->Index();
			MakeUpShots();
		}
		break;
	case EFlapState::Settling:
		if ((bPlan || RandomLeft > 0) && !bCounted)
		{
			bCounted = true;
			++Current;
		}
		break;
	default:
		if (bWild)
		{
			TickWild();
			break;
		}
		if (RandomLeft > 0)
		{
			FString Plan;
			for (const FShot& Shot : Shots)
			{
				Plan += FString::Printf(TEXT("%.0f,%.2f,%d,%.0f,%.0f;"), Shot.Angle, Shot.Power, Shot.Flaps, Shot.FlapBelowZ, Shot.PowerAtX);
			}
			const bool bWon = Mode->State == EFlapState::Won;
			Wins += bWon ? 1 : 0;
			++Attempts;
			UE_LOG(LogAutoPlay, Display, TEXT("Attempt L%d %s left=%d stars=%d score=%d plan=%s"), LevelIndex, bWon ? TEXT("WIN") : TEXT("lost"),
				Mode->TargetsLeft, Mode->Stars, Mode->Score, *Plan);
			if (--RandomLeft == 0)
			{
				UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE level=%d attempts=%d wins=%d"), LevelIndex, Attempts, Wins);
				Shots.Reset();
				Current = 1;
				UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
				break;
			}
			MakeUpShots();
			Mode->Retry();
			break;
		}
		if (bPlan && Mode->StateClock > (Mode->State == EFlapState::Won ? WonSeconds : LostSeconds))
		{
			FinishShot();
			ClickButton(Mode->State == EFlapState::Lost ? TEXT("TRY AGAIN") : LevelIndex + 1 < Mode->AllLevels().Num() ? TEXT("NEXT LEVEL") : TEXT("MAP"));
			if (!bMouse)
			{
				Quit();
			}
			else if (Mode->StateClock > WonSeconds + 0.3f)
			{
				Quit();
			}
		}
		else if (!bPlan)
		{
			FinishShot();
			if (++Current >= Shots.Num())
			{
				Quit();
				break;
			}
			Mode->Retry();
		}
	}
}

/** After a level of a Wild Run: on to the next pick, another try, or a new run. */
void AAutoPlayer::TickWild()
{
	AFlapGameMode* Mode = GetWorld()->GetAuthGameMode<AFlapGameMode>();
	if (Mode->State == EFlapState::Won)
	{
		UE_LOG(LogAutoPlay, Display, TEXT("Run level %d won, cleared %d"), Mode->Index(), Mode->Run.Cleared + 1);
		if (Mode->Run.Cleared + 1 < 20)
		{
			Mode->RunOn();
			return;
		}
	}
	else if (Mode->Run.Lives > 0)
	{
		MakeUpShots();
		Mode->Retry();
		return;
	}
	FString Kit = FString::Join(Mode->Run.Powers, TEXT("+"));
	for (const TPair<FString, int32>& Stack : Mode->Run.Stacks)
	{
		Kit += FString::Printf(TEXT(" %s:%d"), *Stack.Key, Stack.Value);
	}
	UE_LOG(LogAutoPlay, Display, TEXT("RUN END cleared=%d lap=%d kit=%s"), Mode->Run.Cleared, Mode->Run.Loop, *Kit);
	if (--RandomLeft == 0)
	{
		UE_LOG(LogAutoPlay, Display, TEXT("AUTOPLAY DONE wild run"));
		Shots.Reset();
		Current = 1;
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		return;
	}
	++Mode->RunSeed;
	Mode->StartRun();
}
