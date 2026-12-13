#include "World/CMThicket.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/CollisionProfile.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float TVS = CMWorld::VoxelSize;
}

ACMThicket::ACMThicket()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ACMThicket::BeginPlay()
{
	Super::BeginPlay();
	using namespace CMPal;
	VoxelMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	FadeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_VoxelFade.M_VoxelFade"));
	auto LeafCol = [&](int32 X, int32 Y, int32 Z, float Shade)
	{
		// Two-voxel clumps (calmer at a distance than voxel-by-voxel noise), darker underneath.
		const float N = CMHash01((X + 64) >> 1, (Y + 64) >> 1, Z >> 1, Seed % 997 + 701);
		if (Shade < 0.3f) return (uint8)(N < 0.6f ? LeafDark : Leaf2);
		return (uint8)(N < 0.35f ? Leaf0 : N < 0.75f ? Leaf1 : N < 0.92f ? Leaf2 : LeafDark);
	};
	if (Kind == 0)
	{
		// A big broadleaf: a thick trunk with a couple of limbs and a wide, lumpy crown.
		const int32 R = 13, H = 40, C = R + 1;
		FCMVoxelGrid G(2 * C + 1, 2 * C + 1, H + 2);
		G.Box(C - 1, C - 1, 0, C + 1, C + 1, 20, Trunk);
		G.Box(C - 2, C - 2, 0, C + 2, C + 2, 1, BarkLight);              // root flare
		for (int32 K = 0; K < 6; ++K) { G.Set(C + 2 + K / 2, C, 14 + K, Trunk); G.Set(C - 2 - K / 2, C + 1, 16 + K, Trunk); }
		const FVector Lumps[5] = { FVector(0, 0, 28), FVector(6, 3, 25), FVector(-6, -2, 26), FVector(2, -7, 24), FVector(-3, 6, 31) };
		const float LR[5] = { 10.f, 7.5f, 7.5f, 7.f, 7.f };
		for (int32 Z = 14; Z < H; ++Z)
			for (int32 Y = -R; Y <= R; ++Y)
				for (int32 X = -R; X <= R; ++X)
				{
					bool bIn = false; float Shade = 1.f;
					for (int32 L = 0; L < 5; ++L)
					{
						const FVector D = FVector(X, Y, Z) - Lumps[L];
						const float Wob = 0.85f + 0.3f * CMHash01((X + 64) >> 2, (Y + 64) >> 2, Z >> 2, 709 + L);
						if (FVector(D.X, D.Y, D.Z * 1.25f).Size() <= LR[L] * Wob) { bIn = true; Shade = FMath::Min(Shade, (Z - (Lumps[L].Z - LR[L])) / (2.f * LR[L])); }
					}
					if (bIn) { G.Set(X + C, Y + C, Z, LeafCol(X, Y, Z, Shade)); }
				}
		CMVoxelMesher::BuildSection(Mesh, 0, G, TVS, FVector(-(C + 0.5f) * TVS, -(C + 0.5f) * TVS, 0.f), false, VoxelMat);
		UBoxComponent* Bx = NewObject<UBoxComponent>(this);
		Bx->SetupAttachment(Root);
		Bx->SetRelativeLocation(FVector(0, 0, 150.f));
		Bx->SetBoxExtent(FVector(22.f, 22.f, 150.f));
		Bx->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Bx->RegisterComponent();
		Reach = 240.f;
	}
	else
	{
		// A bush: a low dome of leaves, a little wider than a tile, with a few berries.
		const int32 R = 6, H = 9, C = R + 1;
		FCMVoxelGrid G(2 * C + 1, 2 * C + 1, H + 1);
		for (int32 Z = 0; Z < H; ++Z)
			for (int32 Y = -R; Y <= R; ++Y)
				for (int32 X = -R; X <= R; ++X)
				{
					const float Wob = 0.85f + 0.3f * CMHash01((X + 64) >> 1, (Y + 64) >> 1, Z >> 1, Seed % 991 + 719);
					if (FVector(X, Y, Z * 1.35f).Size() > (R + 0.5f) * Wob) continue;
					uint8 Col = LeafCol(X, Y, Z, Z / (float)H);
					if (Z > 3 && CMHash01(X + 64, Y + 64, Z, Seed % 983 + 727) < 0.03f) { Col = Berry; }
					G.Set(X + C, Y + C, Z, Col);
				}
		CMVoxelMesher::BuildSection(Mesh, 0, G, TVS, FVector(-(C + 0.5f) * TVS, -(C + 0.5f) * TVS, 0.f), false, VoxelMat);
		Reach = 160.f;
	}
	SetActorRotation(FRotator(0, (Seed % 4) * 90.f, 0));
}

void ACMThicket::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	bool bNear = false;
	if (Hero)
	{
		const FVector D = Hero->GetActorLocation() - GetActorLocation();
		bNear = FVector2D(D.X, D.Y).Size() < Reach && D.Z > -150.f && D.Z < 400.f;
	}
	const float Target = bNear ? 0.7f : 0.f;
	const float New = FMath::FInterpConstantTo(Fade, Target, DeltaSeconds, 2.5f);
	if (New == Fade) return;
	Fade = New;
	if (Fade <= 0.001f || !FadeMat) { Mesh->SetMaterial(0, VoxelMat); return; }
	if (!FadeMID) { FadeMID = UMaterialInstanceDynamic::Create(FadeMat, this); }
	FadeMID->SetScalarParameterValue(TEXT("Fade"), Fade);
	Mesh->SetMaterial(0, FadeMID);
}
