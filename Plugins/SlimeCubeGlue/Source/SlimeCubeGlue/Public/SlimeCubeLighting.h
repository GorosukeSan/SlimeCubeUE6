#pragma once

#include "CoreMinimal.h"
#include "DaySequenceActor.h"
#include "Subsystems/WorldSubsystem.h"
#include "SlimeCubeLighting.generated.h"

class ADirectionalLight;
class ASkyLight;
class APostProcessVolume;
class UDaySequence;
class UDaySequenceModifierComponent;
class UMaterialInstanceDynamic;

/** The look of one time of day, relative to the level's own lights (the "day" look). Brightnesses are in stops, so that they blend evenly. */
struct FSlimeCubeLook
{
	float SunPitch = -40.f;      // degrees (absolute)
	float SunYawOffset = 0.f;    // degrees added to the level's yaw
	float SunStops = 0.f;        // sun intensity, stops from the level's
	float SunTemperature = 6000.f;
	float SkyStops = 0.f;        // sky light intensity, stops from the level's
	float ExposureBias = 0.f;    // added to the grade's bias
	float StarStops = 0.f;       // star brightness, stops from the level's
	float Saturation = 1.f;      // factor on the grade's saturation
};

/**
 * The level's time of day, played by the engine's Day Sequence. Each look other than day is a Day Sequence modifier whose
 * sequence is built at run time (UProceduralDaySequenceBuilder) and animates the properties below; the modifiers' weights
 * blend from one look to another. The blended values are then given to the lights that are already in the level.
 */
UCLASS(NotPlaceable, Transient)
class SLIMECUBEGLUE_API ASlimeCubeDaySequenceActor : public ADaySequenceActor
{
	GENERATED_BODY()
public:
	ASlimeCubeDaySequenceActor(const FObjectInitializer& Init);

	/** day / dusk / dark (anything else is day), blended over BlendSeconds. */
	void ShowLook(const FString& Name, float BlendSeconds);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	// What the Day Sequence animates
	UPROPERTY(Interp, Category = "Look") float SunPitch = -40.f;
	UPROPERTY(Interp, Category = "Look") float SunYawOffset = 0.f;
	UPROPERTY(Interp, Category = "Look") float SunStops = 0.f;
	UPROPERTY(Interp, Category = "Look") float SunTemperature = 6000.f;
	UPROPERTY(Interp, Category = "Look") float SkyStops = 0.f;
	UPROPERTY(Interp, Category = "Look") float ExposureBias = 0.f;
	UPROPERTY(Interp, Category = "Look") float StarStops = 0.f;
	UPROPERTY(Interp, Category = "Look") float Saturation = 1.f;

private:
	void CaptureLevel();
	void SetLook(const FSlimeCubeLook& Look);
	UDaySequence* BuildSequence(const FSlimeCubeLook& Look);
	void ApplyToLevel();

	UPROPERTY() TObjectPtr<UDaySequenceModifierComponent> Dusk;
	UPROPERTY() TObjectPtr<UDaySequenceModifierComponent> Dark;

	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<APostProcessVolume> Grade;
	TWeakObjectPtr<UMaterialInstanceDynamic> StarMaterial;
	FRotator BaseSunRotation = FRotator::ZeroRotator;
	float BaseSun = 10.f, BaseSky = 1.f, BaseBias = 0.f, BaseStars = 6.f;
	FVector4 BaseSaturation = FVector4(1, 1, 1, 1);

	FString Target = TEXT("day");
	float WeightPerSecond = 0.f;
	bool bBlending = false;
};

/** Finds or makes the Day Sequence actor of a play world. Verse calls it through the SetLightingPreset native (LightingSystem's lighting_component). */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeLightingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	/** day / dusk / dark (anything else is day). Blends from the current look over BlendSeconds. */
	void SetPreset(const FString& Name, float BlendSeconds = 2.0f);
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
private:
	UPROPERTY() TObjectPtr<ASlimeCubeDaySequenceActor> DayActor;
};
