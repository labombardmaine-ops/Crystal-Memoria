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
#include "World/CMRest.h"
#include "CrystalMemoria.h"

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

	// v0.8.0: a waystation found on an earlier visit (or in a loaded file) is awake from the start.
	if (bWaystation)
	{
		const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		bAwake = GI && !Flag.IsNone() && GI->WorldFlags.Contains(Flag);
		Wake = bAwake ? 1.f : 0.f;
		// About 60% of the town crystal: a squat pedestal, a crystal a bit taller than the hero.
		CrystalPivot->SetRelativeLocation(FVector(0, 0, 4 * VoxelSize));
		Blocker->SetBoxExtent(FVector(55.f, 55.f, 90.f));
		Blocker->SetRelativeLocation(FVector(0, 0, 90.f));
		Light->SetRelativeLocation(FVector(0, 0, 130.f));
		Light->SetAttenuationRadius(520.f);
	}

	// Pedestal: two stacked octagonal stone tiers (the waystation's is smaller, with a gold rim too).
	const int32 PR = bWaystation ? 6 : 10;
	const int32 Tier2 = bWaystation ? 2 : 3, Tier3 = bWaystation ? 3 : 5;
	FCMVoxelGrid P(PR * 2, PR * 2, 4);
	for (int32 Y = 0; Y < PR * 2; ++Y)
		for (int32 X = 0; X < PR * 2; ++X)
		{
			const float DX = FMath::Abs(X + 0.5f - PR), DY = FMath::Abs(Y + 0.5f - PR);
			const float Oct = FMath::Max(FMath::Max(DX, DY), (DX + DY) * 0.72f);
			const bool bStripe = ((X + Y) & 3) == 0;
			if (Oct <= PR) { P.Box(X, Y, 0, X, Y, 1, bStripe ? CMPal::Stone1 : CMPal::Stone0); }
			if (Oct <= PR - Tier2) { P.Box(X, Y, 2, X, Y, 2, CMPal::Stone2); }
			if (Oct <= PR - Tier3) { P.Set(X, Y, 3, Oct > PR - Tier3 - 1 ? CMPal::Gold : CMPal::Stone2); }
		}
	CMVoxelMesher::BuildSection(Pedestal, 0, P, VoxelSize, FVector(-PR, -PR, 0) * VoxelSize, false, Base);

	if (Base)
	{
		// The shiny crystal material (reflections, fresnel rim, sparkle); plain voxels if it's missing.
		UMaterialInterface* Shiny = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Crystal.M_Crystal"));
		GlowMaterial = UMaterialInstanceDynamic::Create(Shiny ? Shiny : Base, this);
		GlowMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.35f, 0.85f, 1.f));
		GlowMaterial->SetScalarParameterValue(TEXT("BodyBrightness"), 0.35f);
	}
	BuildCrystal(bAwake);
	if (!bAwake) { Light->SetIntensity(0.f); }
}

void ACMMemoryCrystal::BuildCrystal(bool bLit)
{
	// Town: a tall faceted spindle, about 2.5 m. Waystation: the same shape at about 1.4 m.
	const int32 CW = bWaystation ? 5 : 9, CH = bWaystation ? 11 : 20;
	const int32 Foot = bWaystation ? 3 : 5, Waist = bWaystation ? 8 : 14;
	const float RMax = CW * 0.5f;
	// Dormant: a dull, cloudy grey-blue in plain voxels. These colors are added to the palette
	// rather than taken from Crystal / CrystalGlow, so the voxel look never makes them glow.
	const uint8 Body = bLit ? static_cast<uint8>(CMPal::Crystal) : CMPal::AddColor(FColor(78, 92, 112));
	const uint8 Facet = bLit ? static_cast<uint8>(CMPal::CrystalGlow) : CMPal::AddColor(FColor(104, 120, 140));
	FCMVoxelGrid G(CW, CW, CH);
	for (int32 Z = 0; Z < CH; ++Z)
	{
		const float R = Z < Foot ? 1.f + Z * (RMax - 1.f) / Foot : Z < Waist ? RMax : RMax * (CH - 0.5f - Z) / (CH - Waist);
		for (int32 Y = 0; Y < CW; ++Y)
			for (int32 X = 0; X < CW; ++X)
			{
				const float DX = FMath::Abs(X + 0.5f - CW * 0.5f), DY = FMath::Abs(Y + 0.5f - CW * 0.5f);
				if (DX + DY <= R)
				{
					const bool bFacet = ((Z + FMath::RoundToInt(DX - DY + 8.f)) % 4) == 0;
					G.Set(X, Y, Z, bFacet ? Facet : Body);
				}
			}
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	UMaterialInterface* Mat = bLit && GlowMaterial ? static_cast<UMaterialInterface*>(GlowMaterial) : Base;
	CMVoxelMesher::BuildSection(Crystal, 0, G, VoxelSize, FVector(-CW * 0.5f, -CW * 0.5f, 0) * VoxelSize, false, Mat);
}

void ACMMemoryCrystal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Burst = FMath::Max(0.f, Burst - DeltaSeconds * 1.5f);
	const float Base = bWaystation ? 4 * VoxelSize : 5 * VoxelSize;
	if (!bAwake)
	{
		// Powered down: sits still on its pedestal, no light.
		CrystalPivot->SetRelativeLocation(FVector(0, 0, Base));
		return;
	}
	// Just woken: the spin, the bob and the light ease in over a couple of seconds.
	Wake = FMath::Min(1.f, Wake + DeltaSeconds * 0.5f);
	const float W = FMath::SmoothStep(0.f, 1.f, Wake);
	Spin += DeltaSeconds * (bWaystation ? 40.f : 25.f) * W;
	CrystalPivot->SetRelativeLocation(FVector(0, 0, Base + (FMath::Sin(Time * 1.6f) * 6.f + (bWaystation ? 4.f : 0.f)) * W));
	CrystalPivot->SetRelativeRotation(FRotator(0, Spin, 0));
	const float Pulse = (0.22f + 0.12f * FMath::Sin(Time * 2.2f)) * W + Burst;
	if (GlowMaterial) { GlowMaterial->SetScalarParameterValue(TEXT("Flash"), Pulse); }
	const float Scale = bWaystation ? 0.6f : 1.f;
	Light->SetIntensity(Scale * ((30.f + 8.f * FMath::Sin(Time * 2.2f)) * W + 60.f * Burst));
}

void ACMMemoryCrystal::Activate(ACMHero* Hero)
{
	if (!Hero || Hero->IsDead()) return;
	const bool bWoke = !bAwake;
	if (bWoke)
	{
		// v0.8.0: a waystation found for the first time lights up, and stays lit on this journey.
		bAwake = true;
		Wake = 0.f;
		BuildCrystal(true);
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>(); GI && !Flag.IsNone()) { GI->WorldFlags.Add(Flag); }
		UE_LOG(LogCrystal, Log, TEXT("Waystation %s woken"), *Flag.ToString());
	}
	Burst = bWoke ? 1.6f : 1.f;
	CMSfx::Play(this, TEXT("CrystalSave"), 0.65f, bWaystation ? 1.15f : 1.f, 0.f);
	// Full health and magic, the respawn point, and the region's enemies back (v0.8.0: shared with the bed and inns).
	CMRest::Rest(Hero, GetRespawnLocation());

	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	// Offer to save the journey to one of the three files.
	if (GM)
	{
		TArray<FText> Pages;
		if (bWoke) { Pages.Add(NSLOCTEXT("CM", "WayWake", "The dim crystal stirs at your touch... and blazes to life!")); }
		Pages.Add(bWaystation ? NSLOCTEXT("CM", "WayRestore", "Warm light fills you. Your strength returns. If you fall, you'll wake here.")
			: NSLOCTEXT("CM", "CrystalRestore", "Warm light fills you. Your strength returns."));
		Pages.Add(NSLOCTEXT("CM", "CrystalAsk", "The crystal can remember your journey. Save your journey?"));
		TWeakObjectPtr<ACMHero> WeakHero(Hero);
		GM->StartDialogue(bWaystation ? NSLOCTEXT("CM", "WaystationName", "Waystation Crystal") : NSLOCTEXT("CM", "CrystalName", "Memory Crystal"),
			Pages,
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
