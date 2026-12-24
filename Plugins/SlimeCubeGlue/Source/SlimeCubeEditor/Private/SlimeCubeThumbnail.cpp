// Map thumbnails rendered by the engine (the UEFN edition draws them in Python with flat-shaded boxes).
//  - In the running game (BeginGameThumbnail / FinishGameThumbnail): the map prefab is spawned far from everything in
//    the play world, its Verse components give the blocks their colors, and a scene capture takes it with the game's
//    own lights. This is what the thumbnails should look like.
//  - In a preview world (RenderMapThumbnail): no game needed, but the blocks keep their uncolored materials (the colors
//    are set by Verse at run time).
// Either way the picture is the UEFN edition's view (orthographic from the upper back left: forward +X up-left,
// +Y up-right), the map framed, composited over a dark background tinted with the card's accent color (by depth:
// whatever is not the map is background), and written into the map's texture asset.

#include "SlimeCubeEditorLibrary.h"

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Editor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Entity.h"
#include "FileHelpers.h"
#include "LevelEntity.h"
#include "PreviewScene.h"
#include "RenderCooker/TextureBuildData.h"
#include "RenderingThread.h"
#include "SceneGraphUtil.h"
#include "ShaderCompiler.h"
#include "ShowFlags/EditorShowFlags.h"
#include "ShowFlags/LightingShowFlags.h"
#include "ShowFlags/PostProcessShowFlags.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UObject/Package.h"

namespace SlimeCubeThumbnailPrivate
{
	constexpr int32 Super = 2;   // render larger and scale down, for clean edges

	// The background: the UEFN edition's dark base, tinted with the accent and a little lighter at the top
	//   (mixed in sRGB like the UEFN edition: 18% accent; mixing in linear space comes out far too bright)
	FLinearColor Background(const FLinearColor& Accent, float V)
	{
		const FColor A = Accent.ToFColorSRGB();
		const FVector3f Base(16.f, 19.f, 28.f);
		const FVector3f Mix = Base * 0.82f + FVector3f(A.R, A.G, A.B) * 0.18f;
		const FVector3f Shaded = Mix * FMath::Lerp(1.25f, 0.8f, V);
		return FLinearColor::FromSRGBColor(FColor(uint8(FMath::Clamp(Shaded.X, 0.f, 255.f)), uint8(FMath::Clamp(Shaded.Y, 0.f, 255.f)),
			uint8(FMath::Clamp(Shaded.Z, 0.f, 255.f))));
	}

	UTextureRenderTarget2D* MakeTarget(int32 W, int32 H, ETextureRenderTargetFormat Format)
	{
		UTextureRenderTarget2D* T = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		T->RenderTargetFormat = Format;
		T->ClearColor = FLinearColor(0, 0, 0, 0);
		T->InitAutoFormat(W, H);
		T->UpdateResourceImmediate(true);
		return T;
	}

	bool Read(UTextureRenderTarget2D* T, TArray<FLinearColor>& Out)
	{
		FTextureRenderTargetResource* Res = T->GameThread_GetRenderTargetResource();
		return Res && Res->ReadLinearColorPixels(Out);
	}

	FString WriteTexture(const FString& TexturePath, int32 W, int32 H, const TArray<FColor>& Pixels)
	{
		const FString PackageName = FPackageName::ObjectPathToPackageName(TexturePath);
		const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UTexture2D* Texture = FindObject<UTexture2D>(Package, *AssetName);
		const bool bNew = Texture == nullptr;
		if (bNew) { Texture = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional); }
		Texture->PreEditChange(nullptr);
		FTextureBuildData& Build = Texture->GetPartial<FTextureBuildData>();
		Build.Source.Init(W, H, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		Texture->SRGB = true;
		Texture->CompressionSettings = TC_Default;
		Build.MipGenSettings = TMGS_NoMipmaps;
		Texture->LODGroup = TEXTUREGROUP_UI;
		Texture->PostEditChange();
		Texture->MarkPackageDirty();
		if (bNew) { FAssetRegistryModule::AssetCreated(Texture); }
		return UEditorLoadingAndSavingUtils::SavePackages({Package}, false) ? FString() : TEXT("rendered, but the texture could not be saved");
	}

	/** Captures Bounds (world space) in World from the thumbnail view, composites and writes the texture. */
	FString CaptureAndWrite(UWorld* World, const FBox& Bounds, const FString& TexturePath, const FLinearColor& Accent, int32 Width, int32 Height)
	{
		const FRotator Look(-35.f, 45.f, 0.f);
		const FVector Fwd = Look.Vector();
		const FVector Right = FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
		const FVector Up = FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
		const FVector Center = Bounds.GetCenter();
		float MinR = FLT_MAX, MaxR = -FLT_MAX, MinU = FLT_MAX, MaxU = -FLT_MAX, MaxF = -FLT_MAX;
		for (int32 i = 0; i < 8; ++i)
		{
			const FVector C((i & 1) ? Bounds.Max.X : Bounds.Min.X, (i & 2) ? Bounds.Max.Y : Bounds.Min.Y, (i & 4) ? Bounds.Max.Z : Bounds.Min.Z);
			const FVector D = C - Center;
			MinR = FMath::Min(MinR, float(D | Right)); MaxR = FMath::Max(MaxR, float(D | Right));
			MinU = FMath::Min(MinU, float(D | Up)); MaxU = FMath::Max(MaxU, float(D | Up));
			MaxF = FMath::Max(MaxF, float(D | Fwd));
		}
		const float Aspect = float(Width) / float(Height);
		const float OrthoWidth = FMath::Max(MaxR - MinR, (MaxU - MinU) * Aspect) * 1.12f;
		const FVector Middle = Center + Right * ((MinR + MaxR) * 0.5f) + Up * ((MinU + MaxU) * 0.5f);
		const float Back = Bounds.GetExtent().Size() * 2.f + 2000.f;
		const float FarDepth = Back + MaxF + 200.f;          // anything farther than the map's far side is background

		UTextureRenderTarget2D* ColorTarget = MakeTarget(Width * Super, Height * Super, RTF_RGBA16f);
		UTextureRenderTarget2D* DepthTarget = MakeTarget(Width * Super, Height * Super, RTF_R32f);

		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags = RF_Transient;
		ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(Middle - Fwd * Back, Look, Spawn);
		if (!CaptureActor) { return TEXT("could not spawn the capture"); }
		USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
		Capture->ProjectionType = ECameraProjectionMode::Orthographic;
		Capture->OrthoWidth = OrthoWidth;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->ShowFlags.AsMutable<FLightingShowFlags>().SetFog(false);
		Capture->ShowFlags.AsMutable<FEditorShowFlags>().SetGrid(false);
		Capture->ShowFlags.AsMutable<FPostProcessShowFlags>().SetBloom(false);
		Capture->ShowFlags.AsMutable<FPostProcessShowFlags>().SetMotionBlur(false);
		Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
		Capture->PostProcessSettings.AutoExposureBias = 0.f;

		FAssetCompilingManager::Get().FinishAllCompilation();
		if (GShaderCompilingManager) { GShaderCompilingManager->FinishAllCompilation(); }
		TArray<FLinearColor> Color, Depth;
		for (int32 Pass = 0; Pass < 2; ++Pass)   // the first pass warms up shaders and lighting
		{
			Capture->TextureTarget = ColorTarget;
			Capture->CaptureSource = SCS_SceneColorHDR;
			Capture->CaptureScene();
			Capture->TextureTarget = DepthTarget;
			Capture->CaptureSource = SCS_SceneDepth;
			Capture->CaptureScene();
			FlushRenderingCommands();
			if (GShaderCompilingManager) { GShaderCompilingManager->FinishAllCompilation(); }
		}
		const bool bRead = Read(ColorTarget, Color) && Read(DepthTarget, Depth);
		CaptureActor->Destroy();
		if (!bRead || Color.Num() != Width * Super * Height * Super || Depth.Num() != Color.Num())
		{
			return TEXT("could not read the capture");
		}

		// composite over the background (by depth), scale down, soft highlight roll-off, to sRGB BGRA8
		TArray<FColor> Out;
		Out.SetNumUninitialized(Width * Height);
		for (int32 Y = 0; Y < Height; ++Y)
		{
			const FLinearColor Bg = Background(Accent, float(Y) / float(Height - 1));
			for (int32 X = 0; X < Width; ++X)
			{
				FLinearColor Sum(0, 0, 0, 0);
				for (int32 SY = 0; SY < Super; ++SY)
				{
					for (int32 SX = 0; SX < Super; ++SX)
					{
						const int32 I = (Y * Super + SY) * Width * Super + (X * Super + SX);
						const bool bMap = Depth[I].R > 0.f && Depth[I].R < FarDepth;
						FLinearColor C(Color[I].R, Color[I].G, Color[I].B, 1.f);
						C.R = C.R / (1.f + C.R * 0.3f); C.G = C.G / (1.f + C.G * 0.3f); C.B = C.B / (1.f + C.B * 0.3f);
						Sum += bMap ? C * 1.15f : Bg;
					}
				}
				Sum /= float(Super * Super);
				Sum.A = 1.f;
				Out[Y * Width + X] = Sum.ToFColorSRGB();
			}
		}
		return WriteTexture(TexturePath, Width, Height, Out);
	}

	UWorld* PlayWorld()
	{
		return GEditor ? GEditor->PlayWorld.Get() : nullptr;
	}

	TWeakObjectPtr<verse::entity> GameMap;
	FVector GameMapLocation = FVector::ZeroVector;
}
using namespace SlimeCubeThumbnailPrivate;

FString USlimeCubeEditorLibrary::RenderMapThumbnail(UClass* MapClass, const FString& TexturePath, FLinearColor Accent, FVector BoundsMin, FVector BoundsMax, int32 Width, int32 Height)
{
	if (!MapClass) { return TEXT("no map class"); }
	if (!(BoundsMax.X > BoundsMin.X && BoundsMax.Y > BoundsMin.Y)) { return TEXT("no bounds"); }
	Width = FMath::Clamp(Width, 64, 2048);
	Height = FMath::Clamp(Height, 64, 2048);

	FPreviewScene::ConstructionValues Values;
	Values.SetEditor(true);
	Values.bDefaultLighting = true;
	FPreviewScene Scene(Values);
	UWorld* World = Scene.GetWorld();
	if (!World) { return TEXT("no preview world"); }
	Scene.SetLightDirection(FRotator(-45.f, -35.f, 0.f));
	Scene.SetLightBrightness(4.f);
	Scene.SetSkyBrightness(1.2f);

	ALevelEntity::GetOrCreateLevelEntityActor(World->PersistentLevel);
	UE::SceneGraphUtil::FCreateEntityParams Params(World->PersistentLevel, MapClass);
	Params.SetInitialTransform(FTransform::Identity);
	verse::entity* Map = UE::SceneGraphUtil::CreateEntity(Params);
	if (!Map) { return TEXT("could not create the map entity"); }
	const FString Result = CaptureAndWrite(World, FBox(BoundsMin, BoundsMax), TexturePath, Accent, Width, Height);
	if (ALevelEntity* L = ALevelEntity::GetLevelEntityActor(World->PersistentLevel)) { L->DestroyEntity(Map); }
	return Result;
}

FString USlimeCubeEditorLibrary::BeginGameThumbnail(UClass* MapClass, FVector Location)
{
	UWorld* World = PlayWorld();
	if (!World) { return TEXT("no play session is running"); }
	if (!MapClass) { return TEXT("no map class"); }
	EndGameThumbnail();
	ALevelEntity* Level = ALevelEntity::GetOrCreateLevelEntityActor(World->PersistentLevel);
	if (!Level) { return TEXT("the play world has no level entity"); }
	UE::SceneGraphUtil::FCreateEntityParams Params(World->PersistentLevel, MapClass);
	Params.SetInitialTransform(FTransform(Location));
	verse::entity* Map = UE::SceneGraphUtil::CreateEntity(Params);
	if (!Map) { return TEXT("could not create the map entity in the play world"); }
	GameMap = Map;
	GameMapLocation = Location;
	return FString();
}

FString USlimeCubeEditorLibrary::FinishGameThumbnail(const FString& TexturePath, FLinearColor Accent, FVector BoundsMin, FVector BoundsMax, int32 Width, int32 Height)
{
	UWorld* World = PlayWorld();
	if (!World || !GameMap.IsValid()) { return TEXT("BeginGameThumbnail first (with a play session running)"); }
	if (!(BoundsMax.X > BoundsMin.X && BoundsMax.Y > BoundsMin.Y)) { EndGameThumbnail(); return TEXT("no bounds"); }
	const FString Result = CaptureAndWrite(World, FBox(BoundsMin + GameMapLocation, BoundsMax + GameMapLocation), TexturePath, Accent,
		FMath::Clamp(Width, 64, 2048), FMath::Clamp(Height, 64, 2048));
	EndGameThumbnail();
	return Result;
}

void USlimeCubeEditorLibrary::EndGameThumbnail()
{
	UWorld* World = PlayWorld();
	if (verse::entity* Map = GameMap.Get())
	{
		if (World)
		{
			if (ALevelEntity* L = ALevelEntity::GetLevelEntityActor(World->PersistentLevel)) { L->DestroyEntity(Map); }
		}
	}
	GameMap.Reset();
}

// ---- promo renders: one prefab, framed automatically, transparent background, square PNG ----

namespace SlimeCubeThumbnailPrivate
{
	/** Captures color and depth around Center from Look with an orthographic width, at Res x Res. */
	bool CaptureSquare(UWorld* World, const FVector& Center, const FRotator& Look, float OrthoWidth, float Back, int32 Res,
		TArray<FLinearColor>& Color, TArray<FLinearColor>& Depth)
	{
		UTextureRenderTarget2D* ColorTarget = MakeTarget(Res, Res, RTF_RGBA16f);
		UTextureRenderTarget2D* DepthTarget = MakeTarget(Res, Res, RTF_R32f);
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags = RF_Transient;
		ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(Center - Look.Vector() * Back, Look, Spawn);
		if (!CaptureActor) { return false; }
		USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
		Capture->ProjectionType = ECameraProjectionMode::Orthographic;
		Capture->OrthoWidth = OrthoWidth;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->ShowFlags.AsMutable<FLightingShowFlags>().SetFog(false);
		Capture->ShowFlags.AsMutable<FPostProcessShowFlags>().SetBloom(false);
		Capture->ShowFlags.AsMutable<FPostProcessShowFlags>().SetMotionBlur(false);
		Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
		Capture->PostProcessSettings.AutoExposureBias = 0.f;
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (GShaderCompilingManager) { GShaderCompilingManager->FinishAllCompilation(); }
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Capture->TextureTarget = ColorTarget;
			Capture->CaptureSource = SCS_SceneColorHDR;
			Capture->CaptureScene();
			Capture->TextureTarget = DepthTarget;
			Capture->CaptureSource = SCS_SceneDepth;
			Capture->CaptureScene();
			FlushRenderingCommands();
		}
		const bool bRead = Read(ColorTarget, Color) && Read(DepthTarget, Depth);
		CaptureActor->Destroy();
		return bRead && Color.Num() == Res * Res && Depth.Num() == Color.Num();
	}
}

FString USlimeCubeEditorLibrary::FinishGamePromoPng(const FString& PngPath, int32 Size, float YawDegrees, float PitchDegrees, float MinWidthCm,
	float Contrast, float Saturation)
{
	UWorld* World = PlayWorld();
	if (!World || !GameMap.IsValid()) { return TEXT("BeginGameThumbnail first (with a play session running)"); }
	Size = FMath::Clamp(Size, 64, 4096);
	const FRotator Look(PitchDegrees, YawDegrees, 0.f);
	const FVector Right = FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(Look).GetUnitAxis(EAxis::Z);
	const float Back = 20000.f;

	// 1. a wide look to find where the thing is (anything nearer than the far side of a 60 m box counts)
	FVector Center = GameMapLocation + FVector(0, 0, 100);
	float Width = 6000.f;
	const int32 Probe = 512;
	TArray<FLinearColor> Color, Depth;
	// things drawn only with translucent / additive materials (glows, ghosts, wind zones) write no depth: those are
	// framed by a default box and cut out by the difference from a capture without them (bByDifference)
	bool bByDifference = false;
	for (int32 Step = 0; Step < 2 && !bByDifference; ++Step)
	{
		if (!CaptureSquare(World, Center, Look, Width, Back, Probe, Color, Depth)) { EndGameThumbnail(); return TEXT("could not capture"); }
		int32 MinX = Probe, MinY = Probe, MaxX = -1, MaxY = -1;
		for (int32 Y = 0; Y < Probe; ++Y)
		{
			for (int32 X = 0; X < Probe; ++X)
			{
				const float D = Depth[Y * Probe + X].R;
				if (D > 0.f && D < Back + 6000.f)
				{
					MinX = FMath::Min(MinX, X); MaxX = FMath::Max(MaxX, X); MinY = FMath::Min(MinY, Y); MaxY = FMath::Max(MaxY, Y);
				}
			}
		}
		if (MaxX < 0)
		{
			bByDifference = true;
			Center = GameMapLocation + FVector(0, 0, 50);
			Width = 320.f;
			break;
		}
		const float Px = Width / Probe;
		const float Cx = ((MinX + MaxX + 1) * 0.5f - Probe * 0.5f) * Px;
		const float Cy = ((MinY + MaxY + 1) * 0.5f - Probe * 0.5f) * Px;
		Center += Right * Cx - Up * Cy;
		Width = FMath::Max(FMath::Max(MaxX - MinX + 1, MaxY - MinY + 1) * Px * 1.3f + 20.f, FMath::Max(MinWidthCm, 50.f));
	}

	// 2. the picture, supersampled, background transparent (alpha = covered by the thing)
	constexpr int32 SS = SlimeCubeThumbnailPrivate::Super;   // (Super is the base class inside a member)
	const int32 Res = Size * SS;
	if (!CaptureSquare(World, Center, Look, Width, Back, Res, Color, Depth)) { EndGameThumbnail(); return TEXT("could not capture"); }
	// a capture without the thing, for the parts drawn without depth (glass, glows): every render uses both
	TArray<FLinearColor> Plate, PlateDepth;
	EndGameThumbnail();
	if (!CaptureSquare(World, Center, Look, Width, Back, Res, Plate, PlateDepth)) { return TEXT("could not capture the background"); }
	float MaxDiff = 0.f;
	TArray<FColor> Out;
	Out.SetNumUninitialized(Size * Size);
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			FLinearColor Sum(0, 0, 0, 0);
			float Cover = 0.f;
			for (int32 SY = 0; SY < SS; ++SY)
			{
				for (int32 SX = 0; SX < SS; ++SX)
				{
					const int32 I = (Y * SS + SY) * Res + (X * SS + SX);
					const float Dd = Depth[I].R;
					const bool bSolid = !bByDifference && Dd > 0.f && Dd < Back + 6000.f;
					if (!bSolid)
					{
						// alpha from how much the thing changed the pixel; its own color un-mixed from the background
						const FLinearColor Dlt = Color[I] - Plate[I];
						// (a small floor drops the faint noise between the two captures: it showed as a haze around glows)
						const float A = FMath::Clamp((FMath::Max3(FMath::Abs(Dlt.R), FMath::Abs(Dlt.G), FMath::Abs(Dlt.B)) * 3.f - 0.1f) / 0.9f, 0.f, 1.f);
						MaxDiff = FMath::Max(MaxDiff, A);
						if (A > 0.02f)
						{
							FLinearColor C = (Color[I] - Plate[I] * (1.f - A)) / A;
							C.R = FMath::Max(C.R, 0.f); C.G = FMath::Max(C.G, 0.f); C.B = FMath::Max(C.B, 0.f);
							C.R = C.R / (1.f + C.R * 0.3f); C.G = C.G / (1.f + C.G * 0.3f); C.B = C.B / (1.f + C.B * 0.3f);
							Sum += C * 1.15f * A;
							Cover += A;
						}
						continue;
					}
					const float D = Depth[I].R;
					// (the framing moves the view only across the screen: a thing that fell after spawning sits deeper
					// than the view's center, so the depth test is as wide as the probe's)
					if (D > 0.f && D < Back + 6000.f)
					{
						FLinearColor C(Color[I].R, Color[I].G, Color[I].B, 1.f);
						C.R = C.R / (1.f + C.R * 0.3f); C.G = C.G / (1.f + C.G * 0.3f); C.B = C.B / (1.f + C.B * 0.3f);
						Sum += C * 1.15f;
						Cover += 1.f;
					}
				}
			}
			FColor Px = FColor(0, 0, 0, 0);
			if (Cover > 0.f)
			{
				FLinearColor C = Sum / Cover;   // (color weighted by coverage)
				C.A = 1.f;
				Px = C.ToFColorSRGB();
				// icon grading in sRGB: saturation around the pixel's luma, then contrast around mid grey
				{
					float R = Px.R / 255.f, G = Px.G / 255.f, B = Px.B / 255.f;
					const float L = 0.2126f * R + 0.7152f * G + 0.0722f * B;
					R = L + (R - L) * Saturation; G = L + (G - L) * Saturation; B = L + (B - L) * Saturation;
					R = (R - 0.5f) * Contrast + 0.5f; G = (G - 0.5f) * Contrast + 0.5f; B = (B - 0.5f) * Contrast + 0.5f;
					Px.R = uint8(FMath::Clamp(R, 0.f, 1.f) * 255.f + 0.5f);
					Px.G = uint8(FMath::Clamp(G, 0.f, 1.f) * 255.f + 0.5f);
					Px.B = uint8(FMath::Clamp(B, 0.f, 1.f) * 255.f + 0.5f);
				}
				Px.A = uint8(FMath::Clamp(Cover / float(SS * SS), 0.f, 1.f) * 255.f + 0.5f);
			}
			Out[Y * Size + X] = Px;
		}
	}
	EndGameThumbnail();
	if (bByDifference && MaxDiff < 0.03f) { return TEXT("nothing visible (the prefab starts hidden)"); }
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Size, Size, TArrayView64<const FColor>(Out.GetData(), Out.Num()), Png);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PngPath), true);
	return FFileHelper::SaveArrayToFile(Png, *PngPath) ? FString() : TEXT("could not write the PNG");
}