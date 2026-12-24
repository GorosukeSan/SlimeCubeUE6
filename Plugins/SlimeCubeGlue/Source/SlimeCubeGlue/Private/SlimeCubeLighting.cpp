#include "SlimeCubeLighting.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DaySequence.h"
#include "DaySequenceModifierComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralDaySequenceBuilder.h"

namespace SlimeCubeLightingPrivate
{
	const FName ArtTag(TEXT("SC_Art"));

	FSlimeCubeLook DuskLook()
	{
		FSlimeCubeLook L;
		L.SunPitch = -7.f; L.SunYawOffset = 35.f; L.SunStops = FMath::Log2(0.75f); L.SunTemperature = 3000.f;
		L.SkyStops = FMath::Log2(0.55f); L.ExposureBias = -0.2f; L.StarStops = FMath::Log2(1.6f); L.Saturation = 1.08f;
		return L;
	}

	// night high above the clouds: a faint cold moon, almost no sky fill, the stars out
	FSlimeCubeLook DarkLook()
	{
		FSlimeCubeLook L;
		L.SunPitch = -55.f; L.SunYawOffset = 150.f; L.SunStops = FMath::Log2(0.035f); L.SunTemperature = 11000.f;
		L.SkyStops = FMath::Log2(0.06f); L.ExposureBias = -0.6f; L.StarStops = FMath::Log2(3.f); L.Saturation = 0.9f;
		return L;
	}

	UDaySequenceModifierComponent* MakeModifier(AActor* Owner, FName Name)
	{
		UDaySequenceModifierComponent* M = Owner->CreateDefaultSubobject<UDaySequenceModifierComponent>(Name);
		M->SetupAttachment(Owner->GetRootComponent());
		M->SetMode(EDaySequenceModifierMode::Global);
		M->SetBlendPolicy(EDaySequenceModifierUserBlendPolicy::Override);
		M->SetUserBlendWeight(0.f);
		return M;
	}
}

ASlimeCubeDaySequenceActor::ASlimeCubeDaySequenceActor(const FObjectInitializer& Init)
	: Super(Init)
{
	Dusk = SlimeCubeLightingPrivate::MakeModifier(this, TEXT("Dusk"));
	Dark = SlimeCubeLightingPrivate::MakeModifier(this, TEXT("Dark"));
}

void ASlimeCubeDaySequenceActor::BeginPlay()
{
	CaptureLevel();
	FSlimeCubeLook Day;
	Day.SunPitch = BaseSunRotation.Pitch;
	SetLook(Day);
	Super::BeginPlay();
	Dusk->SetTransientSequence(BuildSequence(SlimeCubeLightingPrivate::DuskLook()));
	Dark->SetTransientSequence(BuildSequence(SlimeCubeLightingPrivate::DarkLook()));
	for (UDaySequenceModifierComponent* M : {Dusk.Get(), Dark.Get()})
	{
		M->BindToDaySequenceActor(this);
		M->EnableComponent();
	}
}

void ASlimeCubeDaySequenceActor::SetLook(const FSlimeCubeLook& Look)
{
	SunPitch = Look.SunPitch;
	SunYawOffset = Look.SunYawOffset;
	SunStops = Look.SunStops;
	SunTemperature = Look.SunTemperature;
	SkyStops = Look.SkyStops;
	ExposureBias = Look.ExposureBias;
	StarStops = Look.StarStops;
	Saturation = Look.Saturation;
}

UDaySequence* ASlimeCubeDaySequenceActor::BuildSequence(const FSlimeCubeLook& Look)
{
	UProceduralDaySequenceBuilder* Builder = NewObject<UProceduralDaySequenceBuilder>(this);
	UDaySequence* Sequence = Builder->Initialize(this);
	Builder->SetActiveBoundObject(this);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, SunPitch), Look.SunPitch);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, SunYawOffset), Look.SunYawOffset);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, SunStops), Look.SunStops);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, SunTemperature), Look.SunTemperature);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, SkyStops), Look.SkyStops);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, ExposureBias), Look.ExposureBias);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, StarStops), Look.StarStops);
	Builder->AddScalarOverride(GET_MEMBER_NAME_CHECKED(ASlimeCubeDaySequenceActor, Saturation), Look.Saturation);
	return Sequence;
}

void ASlimeCubeDaySequenceActor::ShowLook(const FString& Name, float BlendSeconds)
{
	const FString Known = (Name == TEXT("dusk") || Name == TEXT("dark")) ? Name : TEXT("day");
	if (Known == Target) { return; }
	Target = Known;
	WeightPerSecond = BlendSeconds > 0.f ? 1.f / BlendSeconds : TNumericLimits<float>::Max();
	bBlending = true;
	UE_LOGF(LogTemp, Display, "SC|lighting|%ls (%.1f s)", *Known, BlendSeconds);
}

void ASlimeCubeDaySequenceActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bBlending)
	{
		const float Step = WeightPerSecond >= TNumericLimits<float>::Max() ? 1.f : WeightPerSecond * DeltaTime;
		const float DuskGoal = Target == TEXT("dusk") ? 1.f : 0.f, DarkGoal = Target == TEXT("dark") ? 1.f : 0.f;
		Dusk->SetUserBlendWeight(FMath::FInterpConstantTo(Dusk->GetUserBlendWeight(), DuskGoal, 1.f, Step));
		Dark->SetUserBlendWeight(FMath::FInterpConstantTo(Dark->GetUserBlendWeight(), DarkGoal, 1.f, Step));
		bBlending = Dusk->GetUserBlendWeight() != DuskGoal || Dark->GetUserBlendWeight() != DarkGoal;
	}
	ApplyToLevel();
}

void ASlimeCubeDaySequenceActor::CaptureLevel()
{
	UWorld* W = GetWorld();
	for (TActorIterator<ADirectionalLight> It(W); It && !Sun.IsValid(); ++It) { Sun = *It; }
	for (TActorIterator<ASkyLight> It(W); It && !Sky.IsValid(); ++It) { Sky = *It; }
	for (TActorIterator<APostProcessVolume> It(W); It; ++It)
	{
		const bool bArt = It->ActorHasTag(SlimeCubeLightingPrivate::ArtTag);
		if (bArt || It->bUnbound) { Grade = *It; }
		if (bArt) { break; }
	}
	for (TActorIterator<AStaticMeshActor> It(W); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		UMaterialInterface* M = C ? C->GetMaterial(0) : nullptr;
		if (It->ActorHasTag(SlimeCubeLightingPrivate::ArtTag) && M && M->GetName().Contains(TEXT("Stars")))
		{
			M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Brightness")), BaseStars);
			StarMaterial = C->CreateAndSetMaterialInstanceDynamic(0);
			break;
		}
	}
	if (Sun.IsValid())
	{
		BaseSunRotation = Sun->GetActorRotation();
		BaseSun = Sun->GetLightComponent()->Intensity;
	}
	if (Sky.IsValid()) { BaseSky = Sky->GetLightComponent()->Intensity; }
	if (Grade.IsValid())
	{
		BaseBias = Grade->Settings.AutoExposureBias;
		BaseSaturation = Grade->Settings.ColorSaturation;
	}
}

void ASlimeCubeDaySequenceActor::ApplyToLevel()
{
	if (Sun.IsValid())
	{
		Sun->SetActorRotation(FRotator(SunPitch, BaseSunRotation.Yaw + SunYawOffset, BaseSunRotation.Roll));
		Sun->GetLightComponent()->SetIntensity(BaseSun * FMath::Exp2(SunStops));
		Sun->GetLightComponent()->SetTemperature(SunTemperature);
	}
	if (Sky.IsValid())
	{
		const float Intensity = BaseSky * FMath::Exp2(SkyStops);
		if (!FMath::IsNearlyEqual(Intensity, Sky->GetLightComponent()->Intensity))
		{
			Sky->GetLightComponent()->SetIntensity(Intensity);
			Sky->GetLightComponent()->RecaptureSky();
		}
	}
	if (Grade.IsValid())
	{
		Grade->Settings.bOverride_AutoExposureBias = true;
		Grade->Settings.AutoExposureBias = BaseBias + ExposureBias;
		Grade->Settings.bOverride_ColorSaturation = true;
		Grade->Settings.ColorSaturation = FVector4(BaseSaturation.X * Saturation, BaseSaturation.Y * Saturation, BaseSaturation.Z * Saturation, BaseSaturation.W);
	}
	if (StarMaterial.IsValid()) { StarMaterial->SetScalarParameterValue(TEXT("Brightness"), BaseStars * FMath::Exp2(StarStops)); }
}

void USlimeCubeLightingSubsystem::SetPreset(const FString& Name, float BlendSeconds)
{
	if (!DayActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		DayActor = GetWorld()->SpawnActor<ASlimeCubeDaySequenceActor>(Params);
	}
	if (DayActor) { DayActor->ShowLook(Name, BlendSeconds); }
}
