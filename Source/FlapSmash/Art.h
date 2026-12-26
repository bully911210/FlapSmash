#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Art.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class USoundBase;
class UTexture2D;

/** Draw order on the play plane. Higher is in front. */
namespace Layer
{
	enum : int32 { Sky = 0, Far = 3, Rays = 5, Middle = 10, Behind = 20, Gate = 30, Block = 40, Target = 44, SlingBack = 47, SlingFront = 49, Bird = 50, Ground = 60, Front = 70, Smoke = 80, Glow = 90, Near = 100 };
}

struct FSpriteInfo
{
	float Aspect = 1.f; // width / height
	FBox2f Core = FBox2f(FVector2f(0.f), FVector2f(1.f)); // the solid part of the picture
};

struct FGlyph
{
	FBox2f Uv = FBox2f(FVector2f(0.f), FVector2f(0.f));
	float Aspect = 0.f;
};

/** Finds pictures, letters and sounds by name. The files are listed by Tools/build_art.py. */
UCLASS()
class UArt : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static UArt& Get(const UObject* Context);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UTexture2D* Texture(const FString& Name);
	bool Has(const FString& Name) const { return Sprites.Contains(Name); }
	FSpriteInfo Info(const FString& Name) const { return Sprites.FindRef(Name); }
	const FGlyph* Glyph(TCHAR Letter) const { return Glyphs.Find(Letter); }

	/** Plays a random take of the sound, slightly detuned so repeats never sound the same. */
	void Play(const FString& Name, float Volume = 1.f, float Pitch = 1.f);
	/** Says a recorded line exactly as it was acted. Hush ends the last one early. */
	void Speak(const FString& Name);
	void Hush();
	bool IsSpeaking() const;
	/** Crossfades to a world's track. Volume can be called again to duck the music. */
	void Music(const FString& World, float Volume = 0.55f);
	/** The player's own volume settings, from 0 to 1. */
	void SetVolumes(float MusicLevel, float SoundLevel);

	UPROPERTY() TObjectPtr<UStaticMesh> Plane;
	UPROPERTY() TObjectPtr<UMaterialInterface> SpriteMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> AddMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BlendMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> LensMaterial;
	/** Painted animations: several frames on one picture. */
	UPROPERTY() TObjectPtr<UMaterialInterface> BookMaterial;
	/** Where the light of fires and blasts is, for every painted picture. */
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> Lights;

private:
	UPROPERTY() TMap<FString, TObjectPtr<UObject>> Loaded;
	UPROPERTY() TObjectPtr<UAudioComponent> Track;
	UPROPERTY() TObjectPtr<UAudioComponent> Voice;
	TMap<FString, FSpriteInfo> Sprites;
	TMap<TCHAR, FGlyph> Glyphs;
	FString TrackName;
	/** Sounds that may still ring when somebody starts to speak. */
	TArray<TWeakObjectPtr<UAudioComponent>> Ringing;
	/** Sets the music to its place: lower while somebody speaks. */
	void LevelMusic(float Seconds);
	void VoiceEnded(UAudioComponent* Ended);
	/** How loud other sounds and the music are while somebody speaks. */
	static constexpr float UnderVoice = 0.25f;
	static constexpr float MusicUnderVoice = 0.3f;
	float MusicLevel = 1.f;
	float SoundLevel = 1.f;
	float TrackVolume = 0.55f;
};

/** One painted picture facing the camera. */
UCLASS()
class USprite : public UStaticMeshComponent
{
	GENERATED_BODY()
public:
	/** Attaches a new sprite to the actor's root. Width 0 keeps the height; height 0 keeps the aspect. */
	static USprite* Add(AActor* Owner, const FString& Name, const FVector2D& Size, int32 DrawOrder);
	/** Sizes the picture so its solid part exactly covers a box, turning long pictures upright for tall boxes. */
	static USprite* AddFitted(AActor* Owner, const FString& Name, const FVector2D& Box, int32 DrawOrder);

	/** Swaps the picture and keeps the size. */
	void Show(const FString& Name);
	/** Offset from the owner in cm, angle in degrees anticlockwise, and a stretch on top of the base size. */
	void Pose(const FVector2D& Offset, float Degrees = 0.f, const FVector2D& Stretch = FVector2D(1.f, 1.f));
	void SetDepth(float Y) { Depth = Y; }
	void Set(FName Parameter, float Value);
	void Tint(const FLinearColor& Color);

	FVector2D Size = FVector2D(100.f, 100.f);

private:
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Paint;
	FString Current;
	FVector2D Base = FVector2D::ZeroVector;
	float Depth = 0.f;
	float Turn = 0.f;
};
