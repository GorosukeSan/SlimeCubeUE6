#include "SlimeCubeLighting.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"

static const FName ArtTag(TEXT("SC_Art"));

USlimeCubeLightingSubsystem::FLook USlimeCubeLightingSubsystem::LookOf(const FString& Name)
{
	FLook L;   // day: the level as it is
	if (Name == TEXT("dusk"))
	{
		L.SunPitch = -7.f; L.SunYawOffset = 35.f; L.Sun = 0.75f; L.SunTemperature = 3000.f;
		L.Sky = 0.55f; L.ExposureBias = -0.2f; L.Stars = 1.6f; L.Saturation = 1.08f;
	}
	else if (Name == TEXT("dark"))
	{
		// night high above the clouds: a faint cold moon, almost no sky fill, the stars out
		L.SunPitch = -55.f; L.SunYawOffset = 150.f; L.Sun = 0.035f; L.SunTemperature = 11000.f;
		L.Sky = 0.06f; L.ExposureBias = -0.6f; L.Stars = 3.0f; L.Saturation = 0.9f;
	}
	return L;
}

USlimeCubeLightingSubsystem::FLook USlimeCubeLightingSubsystem::Lerp(const FLook& A, const FLook& B, float T)
{
	FLook L;
	L.SunPitch = FMath::Lerp(A.SunPitch, B.SunPitch, T);
	L.SunYawOffset = FMath::Lerp(A.SunYawOffset, B.SunYawOffset, T);
	// intensities blend in log space so a fade to night does not collapse in the first frames
	L.Sun = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(A.Sun, 1e-3f)), FMath::Loge(FMath::Max(B.Sun, 1e-3f)), T));
	L.Sky = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(A.Sky, 1e-3f)), FMath::Loge(FMath::Max(B.Sky, 1e-3f)), T));
	L.SunTemperature = FMath::Lerp(A.SunTemperature, B.SunTemperature, T);
	L.ExposureBias = FMath::Lerp(A.ExposureBias, B.ExposureBias, T);
	L.Stars = FMath::Lerp(A.Stars, B.Stars, T);
	L.Saturation = FMath::Lerp(A.Saturation, B.Saturation, T);
	return L;
}

bool USlimeCubeLightingSubsystem::Capture()
{
	if (bCaptured) { return true; }
	UWorld* W = GetWorld();
	if (!W) { return false; }
	for (TActorIterator<ADirectionalLight> It(W); It && !Sun.IsValid(); ++It) { Sun = *It; }
	for (TActorIterator<ASkyLight> It(W); It && !Sky.IsValid(); ++It) { Sky = *It; }
	for (TActorIterator<APostProcessVolume> It(W); It; ++It)
	{
		if (It->ActorHasTag(ArtTag) || It->bUnbound) { Grade = *It; if (It->ActorHasTag(ArtTag)) { break; } }
	}
	for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		UMaterialInterface* M = C ? C->GetMaterial(0) : nullptr;
		if (It->ActorHasTag(ArtTag) && M && M->GetName().Contains(TEXT("Stars")))
		{
			float B = 6.f;
			M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Brightness")), B);
			BaseStars = B;
			StarMaterial = C->CreateAndSetMaterialInstanceDynamic(0);
			break;
		}
	}
	if (!Sun.IsValid()) { return false; }
	UDirectionalLightComponent* SC = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
	BaseSunRotation = Sun->GetActorRotation();
	BaseSun = SC ? SC->Intensity : 10.f;
	if (Sky.IsValid() && Sky->GetLightComponent()) { BaseSky = Sky->GetLightComponent()->Intensity; }
	if (Grade.IsValid())
	{
		BaseBias = Grade->Settings.AutoExposureBias;
		BaseSaturation = Grade->Settings.ColorSaturation;
	}
	Now = LookOf(TEXT("day"));
	Now.SunPitch = BaseSunRotation.Pitch;
	bCaptured = true;
	return true;
}

void USlimeCubeLightingSubsystem::SetPreset(const FString& Name, float BlendSeconds)
{
	if (!Capture()) { return; }
	const FString Known = (Name == TEXT("dusk") || Name == TEXT("dark")) ? Name : TEXT("day");
	FLook Goal = LookOf(Known);
	if (Known == TEXT("day")) { Goal.SunPitch = BaseSunRotation.Pitch; }
	if (Known == Target && !bBlending) { return; }
	Target = Known;
	From = Now;
	To = Goal;
	Elapsed = 0.f;
	Duration = FMath::Max(BlendSeconds, 0.f);
	bBlending = true;
	if (Duration <= 0.f) { Tick(0.f); }
	UE_LOGF(LogTemp, Display, "SC|lighting|%ls (%.1f s)", *Known, Duration);
}

void USlimeCubeLightingSubsystem::Tick(float DeltaTime)
{
	if (!bBlending) { return; }
	Elapsed += DeltaTime;
	const float T = Duration > 0.f ? FMath::Clamp(Elapsed / Duration, 0.f, 1.f) : 1.f;
	Now = Lerp(From, To, FMath::SmoothStep(0.f, 1.f, T));
	Apply(Now);
	if (T >= 1.f) { bBlending = false; }
}

void USlimeCubeLightingSubsystem::Apply(const FLook& L)
{
	if (Sun.IsValid())
	{
		Sun->SetActorRotation(FRotator(L.SunPitch, BaseSunRotation.Yaw + L.SunYawOffset, BaseSunRotation.Roll));
		if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			C->SetIntensity(BaseSun * L.Sun);
			C->SetTemperature(L.SunTemperature);
		}
	}
	if (Sky.IsValid() && Sky->GetLightComponent())
	{
		Sky->GetLightComponent()->SetIntensity(BaseSky * L.Sky);
		Sky->GetLightComponent()->RecaptureSky();
	}
	if (Grade.IsValid())
	{
		Grade->Settings.bOverride_AutoExposureBias = true;
		Grade->Settings.AutoExposureBias = BaseBias + L.ExposureBias;
		Grade->Settings.bOverride_ColorSaturation = true;
		Grade->Settings.ColorSaturation = FVector4(BaseSaturation.X * L.Saturation, BaseSaturation.Y * L.Saturation, BaseSaturation.Z * L.Saturation, BaseSaturation.W);
	}
	if (StarMaterial.IsValid())
	{
		StarMaterial->SetScalarParameterValue(TEXT("Brightness"), BaseStars * L.Stars);
	}
}
