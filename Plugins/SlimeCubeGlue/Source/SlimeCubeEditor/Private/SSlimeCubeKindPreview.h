#pragma once

// A small 3D view of the block about to be placed: the kind's prefab at the brush size and facing, with its outline
// and an arrow along its forward, so kind, size and turn are seen together.

#include "AdvancedPreviewScene.h"
#include "EditorViewportClient.h"
#include "Entity.h"
#include "LevelEntity.h"
#include "SceneGraphUtil.h"
#include "SceneManagement.h"
#include "SEditorViewport.h"
#include "ShowFlags/EditorShowFlags.h"

class FSlimeCubeKindPreviewClient : public FEditorViewportClient
{
public:
	FBox Bounds = FBox(FVector(-50, -50, 0), FVector(50, 50, 100));
	FVector Forward = FVector::ForwardVector;
	FLinearColor Color = FLinearColor::White;

	FSlimeCubeKindPreviewClient(FPreviewScene* Scene, const TWeakPtr<SEditorViewport>& Widget)
		: FEditorViewportClient(nullptr, Scene, Widget)
	{
		SetRealtime(false);
		EngineShowFlags.AsMutable<FEditorShowFlags>().SetGrid(false);
	}

	virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
	{
		FEditorViewportClient::Draw(View, PDI);
		DrawWireBox(PDI, Bounds.ExpandBy(1.0), Color, SDPG_Foreground, 2.f);
		const FVector From(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z + 10.0);
		const FVector To = From + Forward * (Bounds.GetExtent().GetMax() + 60.0);
		const FLinearColor Arrow(1.f, 0.3f, 0.25f);
		PDI->DrawLine(From, To, Arrow, SDPG_Foreground, 4.f);
		const FVector Side = FVector::CrossProduct(Forward, FVector::UpVector).GetSafeNormal();
		PDI->DrawLine(To, To - Forward * 30.0 + Side * 18.0, Arrow, SDPG_Foreground, 4.f);
		PDI->DrawLine(To, To - Forward * 30.0 - Side * 18.0, Arrow, SDPG_Foreground, 4.f);
	}

	void Frame()
	{
		// a fixed three-quarter view from the back left, far enough for the whole block
		const double R = FMath::Max(150.0, Bounds.GetExtent().Size() * 2.6);
		const FRotator Look(-30.0, 35.0, 0.0);
		SetViewRotation(Look);
		SetViewLocation(Bounds.GetCenter() - Look.Vector() * R);
		Invalidate();
	}
};

class SSlimeCubeKindPreview : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SSlimeCubeKindPreview) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		FPreviewScene::ConstructionValues Values;
		Scene = MakeShared<FAdvancedPreviewScene>(Values);
		Scene->SetFloorVisibility(false);
		SEditorViewport::Construct(SEditorViewport::FArguments());
	}

	virtual ~SSlimeCubeKindPreview() override { Clear(); }

	/** Shows KindClass at Size cells (forward, right, up) turned Turns quarter turns. */
	void Show(UClass* KindClass, const FIntVector& Size, int32 Turns, const FLinearColor& Color)
	{
		Clear();
		UWorld* World = Scene ? Scene->GetWorld() : nullptr;
		if (!World) { return; }
		const FRotator Rot(0.0, (Turns % 4) * 90.0, 0.0);
		if (KindClass)
		{
			ALevelEntity::GetOrCreateLevelEntityActor(World->PersistentLevel);
			UE::SceneGraphUtil::FCreateEntityParams Params(World->PersistentLevel, KindClass);
			Params.SetInitialTransform(FTransform(Rot, FVector::ZeroVector, FVector(Size.X, Size.Y, Size.Z)));
			verse::entity* Made = UE::SceneGraphUtil::CreateEntity(Params);
			Instance = Made;
			ForEachObjectWithOuter(World, [](UObject* O)
			{
				O->SetFlags(RF_Transient);
				if (!O->IsA<AActor>()) { O->ClearFlags(RF_Transactional); }
			});
		}
		if (Client)
		{
			const int32 FX = Turns % 2 ? Size.Y : Size.X, FY = Turns % 2 ? Size.X : Size.Y;
			Client->Bounds = FBox(FVector(-FX * 50.0, -FY * 50.0, 0.0), FVector(FX * 50.0, FY * 50.0, Size.Z * 100.0));
			Client->Forward = Rot.Vector();
			Client->Color = Color;
			Client->Frame();
		}
	}

protected:
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override
	{
		Client = MakeShared<FSlimeCubeKindPreviewClient>(Scene.Get(), SharedThis(this));
		return Client.ToSharedRef();
	}

private:
	TSharedPtr<FAdvancedPreviewScene> Scene;
	TSharedPtr<FSlimeCubeKindPreviewClient> Client;
	TWeakObjectPtr<verse::entity> Instance;

	void Clear()
	{
		verse::entity* E = Instance.Get();
		UWorld* World = Scene ? Scene->GetWorld() : nullptr;
		if (E && World)
		{
			if (ALevelEntity* L = ALevelEntity::GetLevelEntityActor(World->PersistentLevel)) { L->DestroyEntity(E); }
		}
		Instance.Reset();
	}
};
