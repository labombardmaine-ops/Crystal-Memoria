#include "Game/CMPreviewStage.h"
#include "Characters/CMHero.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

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
	Capture->SetRelativeLocation(FVector(-520.f, 0.f, 138.f));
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
	}

	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8_SRGB;
	Target->ClearColor = FLinearColor(0.02f, 0.05f, 0.08f, 1.f);
	Target->InitAutoFormat(512, 640);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	Capture->ShowOnlyActors.Add(this);
	if (Model) { Capture->ShowOnlyActors.Add(Model); }
}

void ACMPreviewStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Model) { Model->Destroy(); }
	Super::EndPlay(Reason);
}

void ACMPreviewStage::CaptureFrame(float DeltaRealSeconds)
{
	Yaw = FMath::UnwindDegrees(Yaw + DeltaRealSeconds * 22.f);
	if (Model)
	{
		Model->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Model->RefreshEquipmentLook();
	}
	Capture->CaptureScene();
}
