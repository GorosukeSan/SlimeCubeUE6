#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SlimeCubeLighting.generated.h"

class ADirectionalLight;
class ASkyLight;
class APostProcessVolume;
class UMaterialInstanceDynamic;

/**
 * Time-of-day presets of the play level (UE6 stand-in for the UEFN edition's Day Sequence devices, which Verse switched
 * through channel devices). The level's own lights (sun, sky light, the art grade, the star sphere) are the "day" look;
 * "dusk" and "dark" are derived from them and blended in over a couple of seconds.
 * Verse calls it through the SetLightingPreset native (LightingSystem's lighting_component).
 */
UCLASS()
class SLIMECUBEGLUE_API USlimeCubeLightingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	/** day / dusk / dark (anything else is day). Blends from the current look over BlendSeconds. */
	void SetPreset(const FString& Name, float BlendSeconds = 2.0f);
	FString GetPreset() const { return Target; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USlimeCubeLightingSubsystem, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

	/** The look of one preset, as factors on the level's own (day) values. */
	struct FLook
	{
		float SunPitch = -40.f;      // degrees (absolute)
		float SunYawOffset = 0.f;    // degrees added to the level's yaw
		float Sun = 1.f;             // sun intensity factor
		float SunTemperature = 6000.f;
		float Sky = 1.f;             // sky light intensity factor
		float ExposureBias = 0.f;    // added to the grade's bias
		float Stars = 1.f;           // star brightness factor
		float Saturation = 1.f;      // factor on the grade's saturation
	};

private:
	bool Capture();
	void Apply(const FLook& L);
	static FLook LookOf(const FString& Name);
	static FLook Lerp(const FLook& A, const FLook& B, float T);

	bool bCaptured = false;
	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<APostProcessVolume> Grade;
	TWeakObjectPtr<UMaterialInstanceDynamic> StarMaterial;
	FRotator BaseSunRotation = FRotator::ZeroRotator;
	float BaseSun = 10.f, BaseSky = 1.f, BaseBias = 0.f, BaseStars = 6.f;
	FVector4 BaseSaturation = FVector4(1, 1, 1, 1);

	FString Target = TEXT("day");
	FLook From, To, Now;
	float Elapsed = 0.f, Duration = 0.f;
	bool bBlending = false;
};
