#include "World/CMShardCluster.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMSfx.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"

ACMShardCluster::ACMShardCluster()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0, 0, 45.f));
	Light->SetLightColor(FLinearColor(0.45f, 0.85f, 1.f));
	Light->SetIntensity(1100.f);
	Light->SetAttenuationRadius(320.f);
	Light->SetCastShadows(false);
}

FText ACMShardCluster::GetInteractVerb() const { return NSLOCTEXT("CM", "PromptGather", "Gather"); }

void ACMShardCluster::BeginPlay()
{
	Super::BeginPlay();
	Time = (Seed % 100) * 0.07f;
	BuildMesh();
}

void ACMShardCluster::BuildMesh()
{
	using namespace CMWorld;
	FCMVoxelGrid G(11, 11, 13);
	const int32 C = 5;
	// v0.7.1: fewer, bigger clusters. Every spike is two voxels thick (one-voxel bright spikes
	// shimmered at a distance) with only its tip in the pale glow colour; a stub once gathered.
	const int32 Spikes[4][3] = { { 0, 0, 10 }, { 2, 1, 7 }, { -3, 0, 6 }, { 0, -3, 5 } };
	for (const auto& Sp : Spikes)
	{
		const int32 H = bGathered ? 1 : Sp[2] + (int32)((Seed >> (Sp[0] + 4)) % 2);
		for (int32 Z = 1; Z <= H; ++Z)
		{
			const uint8 Col = bGathered ? CMPal::Stone0 : (Z == H ? CMPal::CrystalGlow : CMPal::Crystal);
			G.Box(C + Sp[0], C + Sp[1], Z, C + Sp[0] + 1, C + Sp[1] + 1, Z, Col);
		}
	}
	G.Box(C - 3, C - 3, 0, C + 3, C + 3, 0, CMPal::Stone1);
	CMVoxelMesher::BuildSection(Mesh, 0, G, VoxelSize, FVector(-(C + 0.5f) * VoxelSize, -(C + 0.5f) * VoxelSize, -VoxelSize), false,
		LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")));
	Light->SetVisibility(!bGathered);
}

bool ACMShardCluster::Gather(ACMHero* Hero)
{
	if (bGathered) { return false; }
	bGathered = true;
	const int32 N = 1; // v0.7.1: one shard each
	if (Hero) { Hero->AddShards(N); }
	CMSfx::PlayAt(this, TEXT("StatueChime"), GetActorLocation(), 0.55f, 1.4f, 0.1f);
	CMSfx::PlayAt(this, TEXT("CrystalShatter"), GetActorLocation(), 0.3f, 1.6f, 0.1f);
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		const FLinearColor A = CMPal::LinearColors()[CMPal::Crystal], B = CMPal::LinearColors()[CMPal::CrystalGlow];
		for (int32 I = 0; I < 22; ++I)
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(20.f, 80.f));
			P.Velocity = FVector(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(180.f, 420.f));
			P.Color = (I % 2) ? A : B;
			P.Size = FMath::FRandRange(4.f, 8.f);
			P.Life = FMath::FRandRange(0.6f, 1.1f);
			P.Glow = 4.f; P.GlowDecay = 3.f; P.MinGlow = 0.5f;
			P.SpinSpeed = FMath::FRandRange(-400.f, 400.f);
			P.bBounce = true;
			FX->Add(P);
		}
		// Sparkles that float up.
		for (int32 I = 0; I < 10; ++I)
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(30.f, 90.f));
			P.Velocity = FVector(0, 0, FMath::FRandRange(40.f, 90.f));
			P.Color = FLinearColor::White; P.Size = 3.f; P.Life = 1.2f; P.Gravity = -20.f; P.Glow = 6.f; P.GlowDecay = 3.f;
			FX->Add(P);
		}
	}
	BuildMesh();
	return true;
}

void ACMShardCluster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bGathered) { return; }
	Time += DeltaSeconds;
	// A soft, slow glow (no fast flicker, which read as shimmer).
	Light->SetIntensity(1100.f + 150.f * FMath::Sin(Time * 1.2f));
}
