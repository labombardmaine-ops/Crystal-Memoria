#include "Game/CMPreviewStage.h"
#include "Characters/CMHero.h"
#include "Characters/CMPuppy.h"
#include "Components/CapsuleComponent.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** Where the puppy copy sits on the pedestal: beside him, a little forward, on screen right. */
	const FVector PreviewPupSpot(-38.f, 58.f, 0.f);
}

ACMPreviewStage::ACMPreviewStage()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Stage = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stage"));
	Stage->SetupAttachment(Root);
	Stage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stage->SetCastShadow(true);

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->SetRelativeLocation(FVector(-435.f, 0.f, 138.f));
	Capture->SetRelativeRotation(FRotator(-5.f, 0.f, 0.f));
	Capture->FOVAngle = 34.f;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetDepthOfField(false);
	Capture->ShowFlags.SetPostProcessMaterial(false); // keeps the menu blur out of the portrait
	Capture->ShowFlags.SetMotionBlur(false);

	KeyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("KeyLight"));
	KeyLight->SetupAttachment(Root);
	KeyLight->SetRelativeLocation(FVector(-260.f, -220.f, 260.f));
	KeyLight->SetIntensityUnits(ELightUnits::Candelas);
	KeyLight->SetIntensity(35.f);
	KeyLight->SetLightColor(FLinearColor(1.f, 0.93f, 0.82f));
	KeyLight->SetAttenuationRadius(900.f);
	KeyLight->SetCastShadows(false);

	RimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(Root);
	RimLight->SetRelativeLocation(FVector(140.f, 160.f, 230.f));
	RimLight->SetIntensityUnits(ELightUnits::Candelas);
	RimLight->SetIntensity(45.f);
	RimLight->SetLightColor(FLinearColor(0.45f, 0.88f, 1.f));
	RimLight->SetAttenuationRadius(700.f);
	RimLight->SetCastShadows(false);
}

void ACMPreviewStage::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));

	// Crystal pedestal: a round stone dais with a glowing crystal ring.
	using namespace CMPal;
	const float VS = 10.f;
	FCMVoxelGrid Ped(20, 20, 3);
	for (int32 Y = 0; Y < 20; ++Y)
		for (int32 X = 0; X < 20; ++X)
		{
			const float D = FVector2D(X - 9.5f, Y - 9.5f).Size();
			if (D > 9.6f) continue;
			for (int32 Z = 0; Z < 3; ++Z)
			{
				uint8 C = ((X + Y) & 1) ? Stone0 : Stone1;
				if (Z == 2 && D > 7.6f && D <= 8.6f) { C = CrystalGlow; }
				else if (Z == 2 && D > 8.6f) { C = Stone2; }
				else if (Z < 2) { C = RockDark; }
				Ped.Set(X, Y, Z, C);
			}
		}
	CMVoxelMesher::BuildSection(Stage, 0, Ped, VS, FVector(-10.f * VS, -10.f * VS, -3.f * VS), false, Mat);

	// Backdrop: a deep teal voxel wall with a few crystal sparkles, so the portrait is not black.
	FCMVoxelGrid Wall(1, 80, 64);
	for (int32 Z = 0; Z < 64; ++Z)
		for (int32 Y = 0; Y < 80; ++Y)
		{
			const uint32 H = (uint32)(Y * 73856093) ^ (uint32)(Z * 19349663);
			uint8 C = Z < 22 ? WaterDeep : (Z < 44 ? ((H % 7 == 0) ? Water0 : WaterDeep) : ((H % 5 == 0) ? Water0 : Water1));
			if (H % 97 == 0) { C = CrystalGlow; }
			Wall.Set(0, Y, Z, C);
		}
	CMVoxelMesher::BuildSection(Stage, 1, Wall, VS, FVector(330.f, -40.f * VS, -12.f * VS), false, Mat);

	// The hero copy: no input, no movement, never possessed.
	const FTransform T(FRotator(0.f, Yaw, 0.f), GetActorLocation() + FVector(0, 0, 113.f));
	Model = GetWorld()->SpawnActorDeferred<ACMHero>(ACMHero::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Model)
	{
		Model->bPreviewModel = true;
		Model->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		Model->AutoPossessAI = EAutoPossessAI::Disabled;
		UGameplayStatics::FinishSpawningActor(Model, T);
		// v0.8.0 (Matt): feet on the pad (he stood about 19 cm up: the old fixed 113 cm was not his capsule's half height).
		Model->SetActorLocation(GetActorLocation() + FVector(0, 0, Model->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 1.f));
	}

	// v0.8.0 (Matt): the puppy copy, staged for good (it only animates; Get never returns it).
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.bDeferConstruction = true;
		P.Owner = this;
		const FTransform PT(FRotator(0.f, PupYaw, 0.f), GetActorLocation() + PreviewPupSpot);
		PupModel = GetWorld()->SpawnActor<ACMPuppy>(ACMPuppy::StaticClass(), PT, P);
		if (PupModel)
		{
			PupModel->bPreviewModel = true;
			PupModel->FinishSpawning(PT);
			PupModel->SetStaged(true);
			PupModel->SetTickableWhenPaused(true); // the menu pauses the game; it still breathes and wags
			PupModel->StagePlace(GetActorLocation() + PreviewPupSpot, PupYaw);
			PupModel->StagePlay(TEXT("Idle"));
		}
	}

	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8_SRGB;
	Target->ClearColor = FLinearColor(0.02f, 0.05f, 0.08f, 1.f);
	Target->InitAutoFormat(512, 640);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	Capture->ShowOnlyActors.Add(this);
	if (Model) { Capture->ShowOnlyActors.Add(Model); }
	if (PupModel) { Capture->ShowOnlyActors.Add(PupModel); }
}

void ACMPreviewStage::SetPuppyShown(bool bShown)
{
	if (PupModel && PupModel->IsHidden() == bShown) { PupModel->SetActorHiddenInGame(!bShown); }
}

void ACMPreviewStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Model) { Model->Destroy(); }
	if (PupModel) { PupModel->Destroy(); }
	Super::EndPlay(Reason);
}

void ACMPreviewStage::CaptureFrame(float DeltaRealSeconds)
{
	// v0.8.0 (Matt): no turntable; both stand turned a little toward the camera and play their
	// idle (menu clips can replace Idle later: TickMenuPose's clip, the puppy's StagePlay).
	const float Dt = FMath::Min(DeltaRealSeconds, 0.1f);
	const float Target01 = Subject == 1 ? 1.f : 0.f;
	Blend = bFirstFrame ? Target01 : FMath::FInterpTo(Blend, Target01, Dt, 6.f);
	bFirstFrame = false;
	if (Model)
	{
		Model->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Model->RefreshEquipmentLook();
		Model->TickMenuPose(Dt);
	}
	if (PupModel) { PupModel->StagePlace(GetActorLocation() + PreviewPupSpot, PupYaw); }
	// On the puppy's page the close camera would cut Hiro off at the chest across the left third
	// (over the title): he steps out of the shot once the camera is most of the way there.
	if (Model)
	{
		const bool bHide = Blend > 0.6f;
		if (Model->IsHidden() != bHide) { Model->SetActorHiddenInGame(bHide); }
	}
	// The camera: the hero head to boots (closer than before, so he fills the portrait), or low and
	// close on the puppy. Moving along the same sight line keeps him centred.
	// (Tuned from the PC's pictures: his hair clear of the top edge; the puppy about half the height, centred.)
	Capture->SetRelativeLocation(FMath::Lerp(FVector(-435.f, 0.f, 138.f), FVector(-260.f, PreviewPupSpot.Y, 50.f), Blend));
	Capture->SetRelativeRotation(FMath::Lerp(FRotator(-5.f, 0.f, 0.f), FRotator(-6.f, 0.f, 0.f), Blend));
	Capture->CaptureScene();
}
