#include "World/CMChest.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"

using namespace CMWorld;

namespace
{
	// The chest is built from voxels a little smaller than the world's, like the characters.
	constexpr float ChestVoxel = 7.f;
	constexpr int32 CW = 12, CD = 8, CH = 6, LH = 4;
}

ACMChest::ACMChest()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Base = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Base"));
	Base->SetupAttachment(Root);
	Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LidPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LidPivot"));
	LidPivot->SetupAttachment(Root);
	// Hinge along the back top edge.
	LidPivot->SetRelativeLocation(FVector(-CD * 0.5f * ChestVoxel, 0, CH * ChestVoxel));
	Lid = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Lid"));
	Lid->SetupAttachment(LidPivot);
	Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(CD * 0.5f * ChestVoxel, CW * 0.5f * ChestVoxel, 40.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 40.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0, 0, 70.f));
	Light->SetLightColor(FLinearColor(1.f, 0.8f, 0.35f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(450.f);
	Light->SetCastShadows(false);
}

void ACMChest::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));

	// Body: planks (alternating shades), dark corners, a gold band and lock on the front (+X).
	FCMVoxelGrid B(CD, CW, CH);
	for (int32 Z = 0; Z < CH; ++Z)
		for (int32 Y = 0; Y < CW; ++Y)
			for (int32 X = 0; X < CD; ++X)
			{
				const bool bEdgeX = X == 0 || X == CD - 1, bEdgeY = Y == 0 || Y == CW - 1;
				uint8 C = (Z & 1) ? CMPal::ChestWood : CMPal::ChestWoodDark;
				if (bEdgeX && bEdgeY) { C = CMPal::ChestWoodDark; }
				if (Y == 2 || Y == CW - 3) { C = CMPal::ChestBand; }
				if (Z == CH - 1 && !bEdgeX && !bEdgeY) { C = CMPal::RockDark; } // dark inside, seen when open
				B.Set(X, Y, Z, C);
			}
	B.Box(CD - 1, CW / 2 - 1, CH - 3, CD - 1, CW / 2, CH - 1, CMPal::ChestBand); // lock plate
	B.Set(CD - 1, CW / 2 - 1, CH - 2, CMPal::RockDark);
	CMVoxelMesher::BuildSection(Base, 0, B, ChestVoxel, FVector(-CD * 0.5f, -CW * 0.5f, 0) * ChestVoxel, false, Mat);

	// Lid: a rounded top, built relative to the hinge at the back edge.
	FCMVoxelGrid L(CD, CW, LH);
	for (int32 Z = 0; Z < LH; ++Z)
		for (int32 Y = 0; Y < CW; ++Y)
			for (int32 X = 0; X < CD; ++X)
			{
				const float DX = FMath::Abs(X + 0.5f - CD * 0.5f);
				if (Z >= 2 && DX > CD * 0.5f - (Z - 1) * 1.5f) continue;
				uint8 C = (X & 1) ? CMPal::ChestWood : CMPal::ChestWoodDark;
				if (Y == 0 || Y == CW - 1 || Y == 2 || Y == CW - 3) { C = CMPal::ChestBand; }
				L.Set(X, Y, Z, C);
			}
	L.Box(CD - 1, CW / 2 - 1, 0, CD - 1, CW / 2, 1, CMPal::ChestBand);
	CMVoxelMesher::BuildSection(Lid, 0, L, ChestVoxel, FVector(0, -CW * 0.5f, 0) * ChestVoxel, false, Mat);

	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		if (GI->OpenedChests.Contains(ChestId))
		{
			bOpened = true;
			LidPivot->SetRelativeRotation(FRotator(-105.f, 0, 0));
		}
	}
}

void ACMChest::Open(ACMHero* Hero)
{
	if (bOpened || !Hero) return;
	bOpened = true;
	OpenTime = 0.f;
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->OpenedChests.Add(ChestId); }
	Hero->AddGold(GoldReward);
	Hero->Potions = FMath::Min(ACMHero::MaxPotions, Hero->Potions + PotionReward);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(PotionReward > 0
			? FText::Format(NSLOCTEXT("CM", "ChestGoldPotion", "Found {0} gold and a potion!"), GoldReward)
			: FText::Format(NSLOCTEXT("CM", "ChestGold", "Found {0} gold!"), GoldReward), 3.f);
	}
}

void ACMChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (OpenTime < 0.f) return;
	OpenTime += DeltaSeconds;
	// Lid swings up with a small overshoot.
	const float T = FMath::Clamp(OpenTime / 0.45f, 0.f, 1.f);
	const float Ease = 1.f - FMath::Pow(1.f - T, 3.f);
	const float Over = FMath::Sin(T * PI) * 12.f;
	LidPivot->SetRelativeRotation(FRotator(-105.f * Ease - Over * (1.f - T), 0, 0));
	// Golden glow and sparkles rising out of the chest, fading over two seconds.
	const float Glow = FMath::Clamp(1.f - (OpenTime - 0.3f) / 1.8f, 0.f, 1.f);
	Light->SetIntensity(60.f * Glow * FMath::Min(1.f, OpenTime * 4.f));
	SparkleTimer -= DeltaSeconds;
	if (Glow > 0.f && SparkleTimer <= 0.f)
	{
		SparkleTimer = 0.04f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-35.f, 35.f), CH * ChestVoxel);
			P.Velocity = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(180.f, 320.f));
			P.Color = FMath::RandBool() ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(1.f, 1.f, 0.7f);
			P.Size = FMath::FRandRange(4.f, 7.f);
			P.Life = 0.9f;
			P.Gravity = -60.f;
			P.Drag = 1.5f;
			P.Glow = 3.f;
			P.GlowDecay = 2.f;
			P.MinGlow = 0.6f;
			P.SpinSpeed = 300.f;
			FX->Add(P);
		}
	}
	if (Glow <= 0.f && OpenTime > 2.5f) { SetActorTickEnabled(false); }
}
