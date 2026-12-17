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
#include "Characters/CMAnimClip.h"
#include "Game/CMPup.h"
#include "HAL/IConsoleManager.h"
#include "CrystalMemoria.h"

namespace
{
	/** Pets in the back stand in the shade: the voxel material's BodyBrightness there (0.1 is normal). */
	TAutoConsoleVariable<float> CVarStagePetShade(TEXT("cm.Menu.PetShade"), 0.f, TEXT("Character window: BodyBrightness of the pets waiting in the back (0.1 is lit). Their shade comes from lighting channel 1: no sun, the sky and a dim fill only."));
	TAutoConsoleVariable<float> CVarStageShadeLight(TEXT("cm.Menu.PetShadeLight"), 14.f, TEXT("Character window: candelas of the dim fill on the pets waiting in the back."));
	/** Where Hiro stands: the left of the frame (screen right is +Y, the camera looks along +X). */
	const FVector StageHeroSpot(0.f, -62.f, 0.f);
	/** Facings (180 faces the camera): the front pet turned in toward him, the back row toward the camera. */
	constexpr float StageFrontYaw = 210.f, StageBackYaw = 196.f;
	constexpr float StagePetLit = 0.1f;
	/** cm/s on the stage when a swap walks them about. */
	constexpr float StageWalk = 135.f;
	const FName StageClipIdle(TEXT("Idle")), StageClipSit(TEXT("Sit")), StageClipWalk(TEXT("Walk"));
}

FVector ACMPreviewStage::FrontSpot() { return FVector(-18.f, 52.f, 0.f); }
FVector ACMPreviewStage::BackSpot(int32 Slot) { return FVector(175.f + 45.f * Slot, 138.f - 85.f * Slot, 0.f); }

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

	// v0.8.0 (Matt): the back row stands out of the sun (lighting channel 1 only); this cool, dim
	// fill keeps them readable in the shade.
	ShadeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ShadeLight"));
	ShadeLight->SetupAttachment(Root);
	ShadeLight->SetRelativeLocation(FVector(40.f, 40.f, 220.f));
	ShadeLight->SetIntensityUnits(ELightUnits::Candelas);
	ShadeLight->SetIntensity(14.f); // 6 left them a black silhouette, 30 barely dimmer
	ShadeLight->SetLightColor(FLinearColor(0.6f, 0.75f, 1.f));
	ShadeLight->SetAttenuationRadius(700.f);
	ShadeLight->SetCastShadows(false);
	ShadeLight->LightingChannels.bChannel0 = false;
	ShadeLight->LightingChannels.bChannel1 = true;
}

void ACMPreviewStage::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));

	// v0.8.0 (Matt): a full floor of worn flagstones from under the camera to the back wall (the
	// round crystal pedestal is gone): uneven grey slabs in staggered rows; the back right, where the
	// waiting pets sit, is darker, as if in the shade.
	using namespace CMPal;
	const float VS = 10.f;
	{
		const int32 FX = 76, FY = 100; // X -430..330, Y -500..500
		FCMVoxelGrid Floor(FX, FY, 2);
		for (int32 Y = 0; Y < FY; ++Y)
			for (int32 X = 0; X < FX; ++X)
			{
				const int32 WX = X - 43, WY = Y - 50; // stage voxels (10 cm)
				// Flagstones: rows of 9 voxels (90 cm), each row cut into slabs of 7 to 12 by a hash, so
				// the joints never line up into a grid.
				const int32 Row = FMath::FloorToInt(WX / 9.f);
				const bool bRowJoint = (WX - Row * 9) == 0;
				const uint32 RowSeed = (uint32)Row * 2654435761u;
				int32 Cut = -60 - (int32)(RowSeed % 7u), Slab = 0;
				while (true)
				{
					const int32 Len = 7 + (int32)(((RowSeed ^ ((uint32)(Slab + 101) * 40503u)) >> 7) % 6u);
					if (Cut + Len > WY) break;
					Cut += Len; ++Slab;
				}
				const bool bJoint = bRowJoint || WY == Cut;
				const uint32 H = (RowSeed ^ ((uint32)(Slab + 7) * 19349663u)) >> 5;
				const uint32 V = ((uint32)WX * 83492791u) ^ ((uint32)WY * 2971215073u);
				uint8 C = (H % 4 == 0) ? Rock0 : (H % 4 == 1 ? Rock1 : (H % 4 == 2 ? Stone1 : Rock2));
				if (V % 17 == 0) { C = Stone2; }
				// The shade at the back right (around the back row).
				const float Shade = FMath::Clamp((WX * VS - 90.f) / 120.f, 0.f, 1.f) * FMath::Clamp((WY * VS + 60.f) / 120.f, 0.f, 1.f);
				if (Shade > 0.55f || (Shade > 0.25f && V % 3 == 0)) { C = (H % 2) ? RockDark : Rock3; }
				if (bJoint) { C = Shade > 0.4f ? RockDark : Rock3; }
				if (V % 211 == 0 && !bJoint) { C = CrystalGlow; }
				Floor.Set(X, Y, 1, C);
				Floor.Set(X, Y, 0, RockDark);
			}
		CMVoxelMesher::BuildSection(Stage, 0, Floor, VS, FVector(-43.f * VS, -50.f * VS, -2.f * VS), false, Mat);
	}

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
	const FTransform T(FRotator::ZeroRotator, GetActorLocation() + StageHeroSpot + FVector(0, 0, 113.f));
	Model = GetWorld()->SpawnActorDeferred<ACMHero>(ACMHero::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Model)
	{
		Model->bPreviewModel = true;
		Model->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		Model->AutoPossessAI = EAutoPossessAI::Disabled;
		UGameplayStatics::FinishSpawningActor(Model, T);
		// v0.8.0 (Matt): feet on the floor (he stood about 19 cm up: the old fixed 113 cm was not his capsule's half height).
		Model->SetActorLocation(GetActorLocation() + StageHeroSpot + FVector(0, 0, Model->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 1.f));
	}

	// v0.8.0 (Matt): a copy of every pet, staged for good (they only animate; ACMPuppy::Get never returns them).
	for (int32 I = 0; I < CMPet::Count(); ++I)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.bDeferConstruction = true;
		P.Owner = this;
		const FVector At = GetActorLocation() + BackSpot(I);
		const FTransform PT(FRotator(0.f, StageBackYaw, 0.f), At);
		ACMPuppy* Pet = GetWorld()->SpawnActor<ACMPuppy>(ACMPuppy::StaticClass(), PT, P);
		Pets.AddDefaulted();
		PetModels.Add(Pet);
		if (!Pet) continue;
		Pet->bPreviewModel = true;
		Pet->PetKind = I;
		Pet->FinishSpawning(PT);
		Pet->SetStaged(true);
		Pet->SetTickableWhenPaused(true); // the menu pauses the game; they still breathe and wag
		Pets[I].Pos = BackSpot(I);
		Pets[I].Yaw = StageBackYaw;
	}

	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8_SRGB;
	Target->ClearColor = FLinearColor(0.02f, 0.05f, 0.08f, 1.f);
	Target->InitAutoFormat(512, 640);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	Capture->ShowOnlyActors.Add(this);
	if (Model) { Capture->ShowOnlyActors.Add(Model); }
	for (ACMPuppy* Pet : PetModels) { if (Pet) { Capture->ShowOnlyActors.Add(Pet); } }
}

void ACMPreviewStage::SetPuppyShown(bool bShown)
{
	bPetsShown = bShown;
	for (ACMPuppy* Pet : PetModels) { if (Pet && Pet->IsHidden() == bShown) { Pet->SetActorHiddenInGame(!bShown); } }
}

int32 ACMPreviewStage::BackSlotOf(int32 Pet) const
{
	const int32 N = FMath::Max(1, Pets.Num());
	return (Pet - FMath::Max(0, ActivePet) - 1 + N * 2) % N;
}

void ACMPreviewStage::SetActivePet(int32 Pet)
{
	if (!Pets.IsValidIndex(Pet) || Pet == ActivePet) return;
	const int32 Old = ActivePet;
	ActivePet = Pet;
	if (Old < 0 || bFirstFrame)
	{
		// The first look: everyone is already in place.
		for (int32 I = 0; I < Pets.Num(); ++I)
		{
			FStagePet& P = Pets[I];
			P.Path.Reset();
			P.Pos = I == Pet ? FrontSpot() : BackSpot(BackSlotOf(I));
			P.Yaw = I == Pet ? StageFrontYaw : StageBackYaw;
		}
		return;
	}
	for (int32 I = 0; I < Pets.Num(); ++I)
	{
		FStagePet& P = Pets[I];
		P.Path.Reset();
		if (I == Pet)
		{
			// The new pet walks forward to his side, passing left of the one going back.
			P.Path.Add(FVector(80.f, 22.f, 0.f));
			P.Path.Add(FrontSpot());
		}
		else if (I == Old)
		{
			// The old one walks off to its left (screen right, as it faces the camera), then back behind.
			const FVector Back = BackSpot(BackSlotOf(I));
			P.Path.Add(P.Pos + FVector(10.f, 88.f, 0.f));
			P.Path.Add(FVector(Back.X - 40.f, Back.Y + 55.f, 0.f));
			P.Path.Add(Back);
		}
		else
		{
			P.Path.Add(BackSpot(BackSlotOf(I)));
		}
	}
	UE_LOG(LogCrystal, Log, TEXT("Character window: pet %d -> %d"), Old, Pet);
}

bool ACMPreviewStage::IsPetSwapping() const
{
	for (const FStagePet& P : Pets) { if (P.Path.Num() > 0) return true; }
	return false;
}

FVector ACMPreviewStage::PetSpotForTest(int32 Pet) const
{
	return Pets.IsValidIndex(Pet) ? Pets[Pet].Pos : FVector::ZeroVector;
}

void ACMPreviewStage::TickPets(float Dt)
{
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
	const float Shade = CVarStagePetShade.GetValueOnGameThread();
	if (ShadeLight) { const float SL = CVarStageShadeLight.GetValueOnGameThread(); if (!FMath::IsNearlyEqual(ShadeLight->Intensity, SL)) { ShadeLight->SetIntensity(SL); } }
	for (int32 I = 0; I < Pets.Num(); ++I)
	{
		ACMPuppy* Pet = PetModels.IsValidIndex(I) ? PetModels[I].Get() : nullptr;
		if (!Pet) continue;
		FStagePet& P = Pets[I];
		const bool bFront = I == ActivePet;
		FName Want = bFront ? StageClipIdle : StageClipSit;
		if (P.Path.Num() > 0)
		{
			// Walk to the next waypoint, turning into the walk.
			const FVector To = P.Path[0] - P.Pos;
			const float D = To.Size2D();
			const float Step = StageWalk * Dt;
			if (D <= Step) { P.Pos = P.Path[0]; P.Path.RemoveAt(0); }
			else { P.Pos += To / D * Step; }
			if (D > 1.f) { P.Yaw = FMath::FixedTurn(P.Yaw, To.Rotation().Yaw, 360.f * Dt); }
			Want = StageClipWalk;
		}
		else
		{
			P.Yaw = FMath::FixedTurn(P.Yaw, bFront ? StageFrontYaw : StageBackYaw, 240.f * Dt);
		}
		if (!Lib.Find(TEXT("Puppy"), Want)) { Want = StageClipIdle; }
		if (P.Clip != Want)
		{
			if (P.Clip.IsNone()) { Pet->StagePlay(Want); } else { Pet->StageLayer.Play(Want); }
			P.Clip = Want;
		}
		// The walk's steps match the stage speed (a big dog takes longer strides).
		Pet->StageRate = 1.f;
		if (Want == StageClipWalk)
		{
			if (const CMAnim::FClip* C = Lib.Find(TEXT("Puppy"), StageClipWalk); C && C->MoveSpeed > 0.f)
			{
				Pet->StageRate = FMath::Clamp(StageWalk / (C->MoveSpeed * Pet->BodyScale), 0.5f, 3.f);
			}
		}
		Pet->StagePlace(GetActorLocation() + P.Pos, P.Yaw);
		// Into the shade toward the back row, out of it coming forward.
		const float Back01 = FMath::Clamp((P.Pos.X - FrontSpot().X) / (BackSpot(0).X - FrontSpot().X), 0.f, 1.f);
		const float B = FMath::Lerp(StagePetLit, Shade, FMath::SmoothStep(0.f, 1.f, Back01));
		if (!FMath::IsNearlyEqual(B, P.Bright, 0.002f) || bFirstFrame) { P.Bright = B; Pet->SetBodyBrightness(B); }
		// Past halfway back it steps out of the sun (the PC showed BodyBrightness alone can't darken).
		const int32 WantShade = Back01 > 0.5f ? 1 : 0;
		if (WantShade != P.Shaded) { P.Shaded = WantShade; Pet->SetShaded(WantShade == 1); }
	}
}

void ACMPreviewStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Model) { Model->Destroy(); }
	for (ACMPuppy* Pet : PetModels) { if (Pet) { Pet->Destroy(); } }
	Super::EndPlay(Reason);
}

void ACMPreviewStage::CaptureFrame(float DeltaRealSeconds)
{
	// v0.8.0 (Matt): no turntable; Hiro stands turned toward the camera and his pet and plays his
	// idle, the pet beside him its Idle, the pets in the back their Sit (menu clips can replace these
	// later: TickMenuPose's clip, the names at the top of this file).
	const float Dt = FMath::Min(DeltaRealSeconds, 0.1f);
	if (ActivePet < 0) { SetActivePet(0); }
	const float Target01 = Subject == 1 ? 1.f : 0.f;
	Blend = bFirstFrame ? Target01 : FMath::FInterpTo(Blend, Target01, Dt, 6.f);
	if (Model)
	{
		Model->SetActorRotation(FRotator::ZeroRotator);
		Model->SetFacingYaw(Yaw);
		Model->RefreshEquipmentLook();
		Model->TickMenuPose(Dt);
	}
	TickPets(Dt);
	bFirstFrame = false;
	// On the pets' page the close camera would cut Hiro off down the left edge: he steps out of
	// the shot once the camera is most of the way there.
	if (Model)
	{
		const bool bHide = Blend > 0.6f;
		if (Model->IsHidden() != bHide) { Model->SetActorHiddenInGame(bHide); }
	}
	// The camera: wide on Hiro head to boots with his pet beside him and the back row, or low and
	// closer on the pets (the front one and the back row both in frame, for the swap walk).
	Capture->SetRelativeLocation(FMath::Lerp(FVector(-435.f, 4.f, 138.f), FVector(-305.f, 48.f, 70.f), Blend));
	Capture->SetRelativeRotation(FMath::Lerp(FRotator(-5.f, 0.f, 0.f), FRotator(-7.f, 0.f, 0.f), Blend));
	Capture->CaptureScene();
}
