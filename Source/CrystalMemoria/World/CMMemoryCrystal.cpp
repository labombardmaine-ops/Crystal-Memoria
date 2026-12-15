#include "World/CMMemoryCrystal.h"
#include "Game/CMSfx.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Game/CMPlayerController.h"
#include "Game/CMMenu.h"

using namespace CMWorld;

ACMMemoryCrystal::ACMMemoryCrystal()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Pedestal = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Pedestal"));
	Pedestal->SetupAttachment(Root);
	Pedestal->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	CrystalPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CrystalPivot"));
	CrystalPivot->SetupAttachment(Root);
	CrystalPivot->SetRelativeLocation(FVector(0, 0, 5 * VoxelSize));

	Crystal = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Crystal"));
	Crystal->SetupAttachment(CrystalPivot);
	Crystal->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(95.f, 95.f, 150.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 150.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0, 0, 200.f));
	Light->SetLightColor(FLinearColor(0.45f, 0.85f, 1.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(30.f);
	Light->SetAttenuationRadius(800.f);
	Light->SetCastShadows(false);
}

void ACMMemoryCrystal::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));

	// Pedestal: two stacked octagonal stone tiers.
	const int32 PR = 10;
	FCMVoxelGrid P(PR * 2, PR * 2, 4);
	for (int32 Y = 0; Y < PR * 2; ++Y)
		for (int32 X = 0; X < PR * 2; ++X)
		{
			const float DX = FMath::Abs(X + 0.5f - PR), DY = FMath::Abs(Y + 0.5f - PR);
			const float Oct = FMath::Max(FMath::Max(DX, DY), (DX + DY) * 0.72f);
			const bool bStripe = ((X + Y) & 3) == 0;
			if (Oct <= PR) { P.Box(X, Y, 0, X, Y, 1, bStripe ? CMPal::Stone1 : CMPal::Stone0); }
			if (Oct <= PR - 3) { P.Box(X, Y, 2, X, Y, 2, CMPal::Stone2); }
			if (Oct <= PR - 5) { P.Set(X, Y, 3, Oct > PR - 6 ? CMPal::Gold : CMPal::Stone2); }
		}
	CMVoxelMesher::BuildSection(Pedestal, 0, P, VoxelSize, FVector(-PR, -PR, 0) * VoxelSize, false, Base);

	// Crystal: a tall faceted spindle, about 2.5 m.
	const int32 CW = 9, CH = 20;
	FCMVoxelGrid G(CW, CW, CH);
	for (int32 Z = 0; Z < CH; ++Z)
	{
		const float R = Z < 5 ? 1.f + Z * 0.75f : Z < 14 ? 4.5f : 4.5f * (CH - 0.5f - Z) / 6.f;
		for (int32 Y = 0; Y < CW; ++Y)
			for (int32 X = 0; X < CW; ++X)
			{
				const float DX = FMath::Abs(X + 0.5f - CW * 0.5f), DY = FMath::Abs(Y + 0.5f - CW * 0.5f);
				if (DX + DY <= R)
				{
					const bool bFacet = ((Z + FMath::RoundToInt(DX - DY + 8.f)) % 4) == 0;
					G.Set(X, Y, Z, bFacet ? CMPal::CrystalGlow : CMPal::Crystal);
				}
			}
	}
	if (Base)
	{
		// The shiny crystal material (reflections, fresnel rim, sparkle); plain voxels if it's missing.
		UMaterialInterface* Shiny = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Crystal.M_Crystal"));
		GlowMaterial = UMaterialInstanceDynamic::Create(Shiny ? Shiny : Base, this);
		GlowMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.35f, 0.85f, 1.f));
		GlowMaterial->SetScalarParameterValue(TEXT("BodyBrightness"), 0.35f);
	}
	CMVoxelMesher::BuildSection(Crystal, 0, G, VoxelSize, FVector(-CW * 0.5f, -CW * 0.5f, 0) * VoxelSize, false,
		GlowMaterial ? static_cast<UMaterialInterface*>(GlowMaterial) : Base);
}

void ACMMemoryCrystal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Burst = FMath::Max(0.f, Burst - DeltaSeconds * 1.5f);

	CrystalPivot->SetRelativeLocation(FVector(0, 0, 5 * VoxelSize + FMath::Sin(Time * 1.6f) * 6.f));
	CrystalPivot->SetRelativeRotation(FRotator(0, Time * 25.f, 0));
	const float Pulse = 0.22f + 0.12f * FMath::Sin(Time * 2.2f) + Burst;
	if (GlowMaterial) { GlowMaterial->SetScalarParameterValue(TEXT("Flash"), Pulse); }
	Light->SetIntensity(30.f + 60.f * Burst + 8.f * FMath::Sin(Time * 2.2f));
}

void ACMMemoryCrystal::Activate(ACMHero* Hero)
{
	if (!Hero || Hero->IsDead()) return;
	Hero->Heal(Hero->MaxHealth);
	Hero->RestoreMP(Hero->MaxMP);
	Burst = 1.f;
	CMSfx::Play(this, TEXT("CrystalSave"), 0.65f, 1.f, 0.f);

	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		GI->CrystalArea = GM && GM->GetArea() ? GM->GetArea()->MapName : FString();
		GI->CrystalRespawn = GetRespawnLocation();
	}
	// v0.7.9: resting brings the region's defeated enemies back (there is no area load to do it now).
	if (GM && GM->GetArea()) { GM->GetArea()->ResetEnemies(); }
	// Offer to save the journey to one of the three files.
	if (GM)
	{
		TWeakObjectPtr<ACMHero> WeakHero(Hero);
		GM->StartDialogue(NSLOCTEXT("CM", "CrystalName", "Memory Crystal"),
			{ NSLOCTEXT("CM", "CrystalRestore", "Warm light fills you. Your strength returns."),
			  NSLOCTEXT("CM", "CrystalAsk", "The crystal can remember your journey. Save your journey?") },
			{ NSLOCTEXT("CM", "Yes", "Yes"), NSLOCTEXT("CM", "No", "No") },
			[WeakHero](int32 Choice)
			{
				if (Choice != 0 || !WeakHero.IsValid()) return;
				if (const ACMPlayerController* PC = Cast<ACMPlayerController>(WeakHero->GetController()))
				{
					if (UCMMenu* Menu = PC->GetMenu()) { Menu->OpenSavePicker(); }
				}
			}, this);
	}
}
