#include "Art.h"

#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogFlapArt, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogFlapSound, Log, All);

namespace
{
	/** Turns the engine's flat plane to face the camera, with the picture the right way up. */
	const FQuat FaceCamera = FRotationMatrix::MakeFromXZ(FVector::XAxisVector, FVector::YAxisVector).ToQuat();
	constexpr float MusicFade = 0.8f;
	constexpr float DuckFade = 0.12f; // Other sounds make room for a voice quickly and come back gently.
	constexpr float DuckRelease = 0.4f;
	constexpr float SilentVolume = 0.001f; // A track at exactly 0 may be stopped and would not come back.
	constexpr int32 MaxTakes = 4;

	TSharedPtr<FJsonObject> ReadJson(const TCHAR* File)
	{
		FString Text;
		TSharedPtr<FJsonObject> Json;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / File;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
		{
			UE_LOG(LogFlapArt, Error, TEXT("Cannot read %s"), *Path);
			return MakeShared<FJsonObject>();
		}
		return Json;
	}

	float At(const TArray<TSharedPtr<FJsonValue>>& List, int32 Index) { return List.IsValidIndex(Index) ? float(List[Index]->AsNumber()) : 0.f; }

	template <typename T>
	T* LoadNamed(const FString& Folder, const FString& Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

UArt& UArt::Get(const UObject* Context)
{
	return *UGameplayStatics::GetGameInstance(Context)->GetSubsystem<UArt>();
}

void UArt::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	SpriteMaterial = LoadNamed<UMaterialInterface>(TEXT("Materials"), TEXT("M_Sprite"));
	AddMaterial = LoadNamed<UMaterialInterface>(TEXT("Materials"), TEXT("M_Add"));
	BlendMaterial = LoadNamed<UMaterialInterface>(TEXT("Materials"), TEXT("M_Blend"));
	LensMaterial = LoadNamed<UMaterialInterface>(TEXT("Materials"), TEXT("M_Lens"));
	BookMaterial = LoadNamed<UMaterialInterface>(TEXT("Materials"), TEXT("M_Book"));
	Lights = LoadNamed<UMaterialParameterCollection>(TEXT("Materials"), TEXT("MPC_Lights"));

	// Named, because a loop over a temporary would outlive it.
	const TSharedPtr<FJsonObject> SpriteData = ReadJson(TEXT("Sprites.json"));
	const TSharedPtr<FJsonObject> FontData = ReadJson(TEXT("Font.json"));
	for (const auto& Pair : SpriteData->Values)
	{
		const TSharedPtr<FJsonObject> Item = Pair.Value->AsObject();
		const TArray<TSharedPtr<FJsonValue>> Core = Item->GetArrayField(TEXT("core"));
		Sprites.Add(FString(*Pair.Key), { float(Item->GetNumberField(TEXT("w")) / Item->GetNumberField(TEXT("h"))),
			FBox2f(FVector2f(At(Core, 0), At(Core, 1)), FVector2f(At(Core, 2), At(Core, 3))) });
	}
	for (const auto& Pair : FontData->Values)
	{
		const TArray<TSharedPtr<FJsonValue>> G = Pair.Value->AsArray();
		const FVector2f Start(At(G, 0), At(G, 1));
		Glyphs.Add((*Pair.Key)[0], { FBox2f(Start, Start + FVector2f(At(G, 2), At(G, 3))), At(G, 4) });
	}
}

UTexture2D* UArt::Texture(const FString& Name)
{
	if (const TObjectPtr<UObject>* Found = Loaded.Find(Name))
	{
		return Cast<UTexture2D>(*Found);
	}
	UTexture2D* Texture = LoadNamed<UTexture2D>(TEXT("Art"), Name);
	if (!Texture)
	{
		UE_LOG(LogFlapArt, Error, TEXT("Missing picture '%s'"), *Name);
	}
	Loaded.Add(Name, Texture);
	return Texture;
}

void UArt::Play(const FString& Name, float Volume, float Pitch)
{
	TArray<USoundBase*, TInlineAllocator<MaxTakes>> Takes;
	for (int32 i = 0; i < MaxTakes; ++i)
	{
		const FString Take = FString::Printf(TEXT("%s_%d"), *Name, i);
		if (!Loaded.Contains(Take))
		{
			Loaded.Add(Take, LoadNamed<USoundBase>(TEXT("Sound"), Take));
		}
		if (USoundBase* Sound = Cast<USoundBase>(Loaded[Take]))
		{
			Takes.Add(Sound);
		}
	}
	if (Takes.IsEmpty())
	{
		UE_LOG(LogFlapArt, Error, TEXT("Missing sound '%s'"), *Name);
		return;
	}
	USoundBase* Pick = Takes[FMath::RandHelper(Takes.Num())];
	if (IsSpeaking())
	{
		Volume *= UnderVoice;
	}
	const float Detuned = Pitch * FMath::FRandRange(0.94f, 1.06f);
	UE_LOG(LogFlapSound, Verbose, TEXT("SFX %.3f %s %.2f %.3f"), GetWorld()->GetAudioTimeSeconds(), *Pick->GetName(), Volume, Detuned);
	Ringing.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& Sound) { return !Sound.IsValid() || !Sound->IsPlaying(); });
	if (UAudioComponent* Sound = UGameplayStatics::SpawnSound2D(GetWorld(), Pick, Volume * SoundLevel, Detuned))
	{
		Ringing.Add(Sound);
	}
}

void UArt::Speak(const FString& Name)
{
	const FString Take = Name + TEXT("_0");
	USoundBase* Line = LoadNamed<USoundBase>(TEXT("Sound"), Take);
	if (!Line)
	{
		UE_LOG(LogFlapArt, Error, TEXT("Missing voice '%s'"), *Name);
		return;
	}
	UE_LOG(LogFlapSound, Verbose, TEXT("SFX %.3f %s %.2f %.3f"), GetWorld()->GetAudioTimeSeconds(), *Take, 1.f, 1.f);
	Voice = UGameplayStatics::SpawnSound2D(GetWorld(), Line, SoundLevel);
	if (!Voice)
	{
		return; // No sound device.
	}
	Voice->OnAudioFinishedNative.AddUObject(this, &UArt::VoiceEnded);
	for (const TWeakObjectPtr<UAudioComponent>& Sound : Ringing)
	{
		if (Sound.IsValid() && Sound->IsPlaying())
		{
			Sound->AdjustVolume(DuckFade, UnderVoice);
		}
	}
	Ringing.Reset(); // One drop each: they are short and end low.
	LevelMusic(DuckFade);
}

void UArt::VoiceEnded(UAudioComponent* Ended)
{
	if (Ended == Voice)
	{
		Voice = nullptr;
		LevelMusic(DuckRelease);
	}
}

void UArt::LevelMusic(float Seconds)
{
	if (IsValid(Track))
	{
		const float Duck = IsSpeaking() ? MusicUnderVoice : 1.f;
		UE_LOG(LogFlapSound, Verbose, TEXT("LEVEL %.3f %.3f"), GetWorld()->GetAudioTimeSeconds(), TrackVolume * MusicLevel * Duck);
		Track->AdjustVolume(Seconds, FMath::Max(TrackVolume * MusicLevel * Duck, SilentVolume));
	}
}

bool UArt::IsSpeaking() const
{
	return IsValid(Voice) && Voice->IsPlaying();
}

void UArt::Hush()
{
	if (IsValid(Voice))
	{
		Voice->FadeOut(0.1f, 0.f);
	}
}

void UArt::SetVolumes(float InMusic, float InSound)
{
	MusicLevel = FMath::Clamp(InMusic, 0.f, 1.f);
	SoundLevel = FMath::Clamp(InSound, 0.f, 1.f);
	LevelMusic(0.1f);
}

void UArt::Music(const FString& World, float Volume)
{
	TrackVolume = Volume;
	const float Level = FMath::Max(Volume * MusicLevel, SilentVolume);
	if (TrackName == World && IsValid(Track))
	{
		LevelMusic(MusicFade);
		UE_LOG(LogFlapSound, Verbose, TEXT("MUSIC %.3f %s %.2f"), GetWorld()->GetAudioTimeSeconds(), *World, Volume);
		return;
	}
	if (IsValid(Track))
	{
		Track->FadeOut(MusicFade, 0.f);
	}
	TrackName = World;
	UE_LOG(LogFlapSound, Verbose, TEXT("MUSIC %.3f %s %.2f"), GetWorld()->GetAudioTimeSeconds(), *World, Volume);
	USoundBase* Sound = LoadNamed<USoundBase>(TEXT("Sound"), TEXT("music_") + World);
	Track = Sound ? UGameplayStatics::CreateSound2D(GetWorld(), Sound, 1.f, 1.f, 0.f, nullptr, true) : nullptr;
	if (Track)
	{
		Track->FadeIn(MusicFade, Level);
	}
}

USprite* USprite::Add(AActor* Owner, const FString& Name, const FVector2D& Size, int32 DrawOrder)
{
	UArt& Art = UArt::Get(Owner);
	const float Aspect = Art.Info(Name).Aspect;
	USprite* Sprite = NewObject<USprite>(Owner);
	Sprite->SetMobility(EComponentMobility::Movable);
	Sprite->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sprite->SetCastShadow(false);
	Sprite->SetStaticMesh(Art.Plane);
	Sprite->SetTranslucentSortPriority(DrawOrder);
	Sprite->Paint = Sprite->CreateDynamicMaterialInstance(0, Art.SpriteMaterial);
	Sprite->Size = FVector2D(Size.X > 0.f ? Size.X : Size.Y * Aspect, Size.Y > 0.f ? Size.Y : Size.X / Aspect);
	Sprite->Set(TEXT("Phase"), FMath::FRandRange(0.f, 6.28f));
	Sprite->Show(Name);
	Sprite->SetupAttachment(Owner->GetRootComponent());
	Sprite->RegisterComponent();
	Sprite->Pose(FVector2D::ZeroVector);
	return Sprite;
}

USprite* USprite::AddFitted(AActor* Owner, const FString& Name, const FVector2D& Box, int32 DrawOrder)
{
	const FSpriteInfo Info = UArt::Get(Owner).Info(Name);
	const bool bUpright = Info.Aspect > 1.8f && Box.Y > Box.X;
	const FVector2D Target = bUpright ? FVector2D(Box.Y, Box.X) : Box;
	const FVector2D Core(Info.Core.GetSize());
	USprite* Sprite = Add(Owner, Name, Target / Core, DrawOrder);
	const FVector2D Middle = FVector2D(Info.Core.GetCenter()) - FVector2D(0.5, 0.5);
	Sprite->Base = FVector2D(-Middle.X, Middle.Y) * Sprite->Size;
	Sprite->Turn = bUpright ? 90.f : 0.f;
	Sprite->Pose(FVector2D::ZeroVector);
	return Sprite;
}

void USprite::Show(const FString& Name)
{
	if (Paint && Current != Name)
	{
		Current = Name;
		Paint->SetTextureParameterValue(TEXT("Tex"), UArt::Get(this).Texture(Name));
	}
}

void USprite::Pose(const FVector2D& Offset, float Degrees, const FVector2D& Stretch)
{
	const FQuat Spin = FRotator(Degrees + Turn, 0.f, 0.f).Quaternion();
	const FVector Shift = Spin.RotateVector(FVector(Base.X * Stretch.X, 0.f, Base.Y * Stretch.Y));
	SetRelativeTransform(FTransform(Spin * FaceCamera, FVector(Offset.X, Depth, Offset.Y) + Shift,
		FVector(Size.X * Stretch.X, Size.Y * Stretch.Y, 100.f) / 100.f));
}

void USprite::Set(FName Parameter, float Value)
{
	if (Paint)
	{
		Paint->SetScalarParameterValue(Parameter, Value);
	}
}

void USprite::Tint(const FLinearColor& Color)
{
	if (Paint)
	{
		Paint->SetVectorParameterValue(TEXT("Tint"), Color);
	}
}
