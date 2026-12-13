#include "World/CMArena.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMSfx.h"
#include "Game/CMGameInstance.h"
#include "Characters/CMHero.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	UMaterialInterface* ArenaVoxelMat(const UObject* Ctx)
	{
		for (TActorIterator<ACMArea> It(Ctx->GetWorld()); It; ++It) { return It->VoxelMaterial; }
		return nullptr;
	}

	void StoneBurst(const UObject* Ctx, const FVector& At, const FVector& Away, int32 N, float Speed)
	{
		UCMVoxelFX* FX = UCMVoxelFX::Get(Ctx);
		if (!FX) return;
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		for (int32 I = 0; I < N; ++I)
		{
			FCMVoxelParticle P;
			P.Location = At + FMath::VRand() * FMath::FRandRange(10.f, 70.f) + FVector(0, 0, FMath::FRandRange(20.f, 120.f));
			P.Velocity = (Away * 0.8f + FMath::VRand()).GetSafeNormal() * FMath::FRandRange(Speed * 0.4f, Speed) + FVector(0, 0, FMath::FRandRange(200.f, 600.f));
			const float R = FMath::FRand();
			P.Color = R < 0.4f ? Pal[CMPal::Cliff0] : R < 0.75f ? Pal[CMPal::Cliff1] : R < 0.9f ? Pal[CMPal::Cliff2] : Pal[CMPal::Moss0];
			P.Size = FMath::FRandRange(9.f, 22.f);
			P.Life = FMath::FRandRange(0.9f, 1.6f); P.FadeStart = 0.6f; P.Gravity = 1500.f;
			P.SpinSpeed = FMath::FRandRange(-300.f, 300.f); P.bBounce = true;
			FX->Add(P);
		}
		FX->Dust(At, 14, 180.f, 14.f, 1.2f, FVector(0, 0, 1));
	}

	void ShakeHero(const UObject* Ctx, const FVector& At, float Strength, float Dur)
	{
		if (ACMHero* H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(Ctx, 0)))
		{
			const float D = FVector::Dist2D(H->GetActorLocation(), At);
			H->AddCameraShake(Strength * FMath::Clamp(1.4f - D / 1500.f, 0.3f, 1.f), Dur);
		}
	}
}

// =============================================================================================
// Rock
// =============================================================================================

ACMArenaRock::ACMArenaRock()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(80.f, 80.f, 90.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 90.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
}

void ACMArenaRock::BeginPlay()
{
	Super::BeginPlay();
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	bBroken = GI && !Flag.IsNone() && GI->WorldFlags.Contains(Flag);
	BuildRock();
}

void ACMArenaRock::BuildRock()
{
	using namespace CMPal;
	const float VS = CMWorld::VoxelSize;
	FCMVoxelGrid G(16, 16, 15);
	const float C = 7.5f;
	// Three shapes: a tall rounded boulder, a long low slab with a leaning top, and a split pair.
	const FVector Sc = Variant == 0 ? FVector(6.6f, 6.0f, 12.5f) : Variant == 1 ? FVector(7.4f, 5.2f, 10.5f) : FVector(6.2f, 6.8f, 11.5f);
	for (int32 Z = 0; Z < 15; ++Z)
		for (int32 Y = 0; Y < 16; ++Y)
			for (int32 X = 0; X < 16; ++X)
			{
				if (bBroken)
				{
					// Rubble: a low, lumpy scatter, two or three voxels high at most.
					const float D = FVector2D(X - C, Y - C).Size();
					const float H = (D < 6.5f ? 2.6f - D * 0.3f : 0.f) + 1.5f * CMHash01(X >> 1, Y >> 1, 3, 311 + Variant);
					if (Z < H && CMHash01(X, Y, Z, 313) > 0.25f) { G.Set(X, Y, Z, CMHash01(X, Y, Z, 317) < 0.5f ? Cliff1 : Cliff2); }
					continue;
				}
				FVector P((X - C) / Sc.X, (Y - C) / Sc.Y, (Z + 0.5f) / Sc.Z);
				if (Variant == 1) { P.X += (Z / 15.f) * 0.25f; }                   // the slab leans
				float D = FVector(P.X, P.Y, P.Z * 0.9f).Size();
				if (P.Z > 0.55f) { D += (P.Z - 0.55f) * 0.5f; }                     // rounded top
				if (Variant == 2 && FMath::Abs(X - C + 0.5f) < 0.8f && Z > 3) continue; // the split
				D += 0.12f * (CMHash01(X >> 1, Y >> 1, Z >> 1, 301 + Variant) - 0.5f);
				if (D > 1.f) continue;
				const float N = CMHash01(X, Y, Z, 307);
				uint8 V = N < 0.45f ? Cliff0 : N < 0.8f ? Cliff1 : Cliff2;
				if (D > 0.82f && N < 0.12f) V = CliffCrack;
				if (P.Z > 0.75f && D > 0.7f && CMHash01(X, Y, 0, 309) < 0.6f) V = N < 0.5f ? Moss0 : Moss1; // moss on top
				G.Set(X, Y, Z, V);
			}
	if (bCracked && !bBroken)
	{
		// A jagged crack running down the side facing the hit.
		for (int32 Z = 2; Z < 13; ++Z) { const int32 X = 7 + ((Z * 3) % 5) - 2; for (int32 Y = 0; Y < 16; ++Y) { if (G.Get(X, Y, Z) != 0) { G.Set(X, Y, Z, CMPal::Black); break; } } }
	}
	CMVoxelMesher::BuildSection(Mesh, 0, G, VS, FVector(-8.f, -8.f, 0.f) * VS, false, ArenaVoxelMat(this));
	Blocker->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

void ACMArenaRock::Crack(const FVector& From)
{
	if (bBroken) return;
	if (bCracked) { Smash(From); return; }
	bCracked = true;
	BuildRock();
	StoneBurst(this, GetActorLocation(), (GetActorLocation() - From).GetSafeNormal2D(), 10, 350.f);
	CMSfx::PlayAt(this, TEXT("Thud"), GetActorLocation(), 0.9f, 0.8f);
	ShakeHero(this, GetActorLocation(), 4.f, 0.2f);
}

void ACMArenaRock::Smash(const FVector& From)
{
	if (bBroken) return;
	bBroken = true;
	BuildRock();
	StoneBurst(this, GetActorLocation(), (GetActorLocation() - From).GetSafeNormal2D(), 46, 750.f);
	CMSfx::PlayAt(this, TEXT("BoarCrash"), GetActorLocation(), 1.f, 0.7f);
	CMSfx::PlayAt(this, TEXT("SnapperSlam"), GetActorLocation(), 0.6f, 1.25f);
	ShakeHero(this, GetActorLocation(), 9.f, 0.35f);
	UE_LOG(LogTemp, Log, TEXT("Arena rock %d smashed"), Variant);
}

void ACMArenaRock::Restore()
{
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	if (GI && !Flag.IsNone() && GI->WorldFlags.Contains(Flag)) return;
	if (!bBroken && !bCracked) return;
	bBroken = bCracked = false;
	BuildRock();
}

void ACMArenaRock::Commit()
{
	if (!bBroken || Flag.IsNone()) return;
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->WorldFlags.Add(Flag); }
}

// =============================================================================================
// Falling tree
// =============================================================================================

ACMArenaTree::ACMArenaTree()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Root);
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Pivot);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ACMArenaTree::BeginPlay()
{
	Super::BeginPlay();
	using namespace CMPal;
	// A tall, half-dead pine: a thick grey-brown trunk, a few bare branches and sparse needles
	// near the top. Built lying along +X so "falling" is a pitch about the pivot.
	const int32 Len = 50;
	FCMVoxelGrid G(4, 14, Len + 1);
	for (int32 Z = 0; Z <= Len; ++Z)
	{
		const bool bThin = Z > Len * 0.7f;
		const int32 R0 = bThin ? 1 : 0, R1 = bThin ? 2 : 3;
		for (int32 X = R0; X <= R1; ++X) for (int32 Y = 5 + R0; Y <= 5 + R1; ++Y)
		{
			const float N = CMHash01(X, Y, Z, 401);
			G.Set(X, Y, Z, N < 0.15f ? BarkLight : (N < 0.6f ? Trunk : WoodDark));
		}
		// Bare branches every few voxels, alternating sides.
		if (Z > 18 && Z % 6 == 0)
		{
			const int32 Side = (Z / 6) & 1 ? 1 : -1;
			for (int32 K = 1; K <= 4; ++K) { G.Set(1, 6 + Side * (2 + K), Z + K / 2, Trunk); }
			if (Z > Len * 0.55f) { for (int32 K = 2; K <= 5; ++K) { G.Set(1, FMath::Clamp(6 + Side * (2 + K), 0, 13), Z + K / 2 + 1, CMHash01(K, Z, 0, 409) < 0.5f ? Pine0 : Pine2); } }
		}
	}
	for (int32 Y = 3; Y <= 10; ++Y) for (int32 Z = Len - 6; Z <= Len; ++Z) { if (CMHash01(Y, Z, 1, 411) < 0.45f) { G.Set(1, Y, Z, Pine1); G.Set(2, Y, Z, Pine0); } }
	const float VS = CMWorld::VoxelSize;
	CMVoxelMesher::BuildSection(Mesh, 0, G, VS, FVector(-2.f, -7.f, 0.f) * VS, false, ArenaVoxelMat(this));
	Length = Len * VS;
	Pivot->SetRelativeRotation(FRotator(0, FallYaw, 0));
	Blocker->SetRelativeRotation(FRotator(0, FallYaw, 0));
	Blocker->SetBoxExtent(FVector(Length * 0.5f, 60.f, 90.f));
	Blocker->SetRelativeLocation(FRotator(0, FallYaw, 0).Vector() * Length * 0.5f + FVector(0, 0, 90.f));
}

void ACMArenaTree::Fall()
{
	if (FallTime >= 0.f || bSplintered) return;
	FallTime = 0.f;
	bLanded = false;
	CMSfx::PlayAt(this, TEXT("DoorOpen"), GetActorLocation(), 1.f, 0.45f, 0.f); // a long creak
}

void ACMArenaTree::Raise()
{
	FallTime = -1.f; bLanded = false; bSplintered = false;
	Pivot->SetRelativeRotation(FRotator(0, FallYaw, 0));
	Mesh->SetVisibility(true);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ACMArenaTree::Splinter()
{
	if (bSplintered) return;
	bSplintered = true;
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetVisibility(false);
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const FVector Dir = FRotator(0, FallYaw, 0).Vector();
		for (int32 I = 0; I < 70; ++I)
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + Dir * FMath::FRandRange(0.f, Length) + FVector(0, 0, 30.f);
			P.Velocity = FMath::VRand() * FMath::FRandRange(100.f, 400.f) + FVector(0, 0, 350.f);
			P.Color = FMath::RandBool() ? Pal[CMPal::Trunk] : (FMath::RandBool() ? Pal[CMPal::BarkLight] : Pal[CMPal::WoodChip]);
			P.Size = FMath::FRandRange(6.f, 14.f); P.Life = FMath::FRandRange(0.8f, 1.4f); P.Gravity = 1300.f; P.bBounce = true; P.SpinSpeed = 300.f;
			FX->Add(P);
		}
		FX->Dust(GetActorLocation() + Dir * Length * 0.5f, 16, Length * 0.5f, 14.f, 1.2f, FVector(0, 0, 1));
	}
	CMSfx::PlayAt(this, TEXT("BoarCrash"), GetActorLocation(), 1.f, 0.9f);
}

void ACMArenaTree::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FallTime < 0.f || bLanded || bSplintered) return;
	FallTime += DeltaSeconds;
	// A slow creaking lean, then gravity takes it: angle from upright grows with time squared.
	const float Lean = FallTime < 0.5f ? FallTime * 8.f : 4.f + FMath::Square(FallTime - 0.5f) * 260.f;
	const float A = FMath::Min(Lean, 90.f);
	Pivot->SetRelativeRotation(FRotator(-A, FallYaw, 0));
	if (A >= 90.f)
	{
		bLanded = true;
		// A little bounce would be nice; settle a hair above the ground instead.
		Pivot->SetRelativeRotation(FRotator(-88.f, FallYaw, 0));
		Blocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		const FVector Dir = FRotator(0, FallYaw, 0).Vector();
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (int32 I = 0; I < 6; ++I) { FX->Dust(GetActorLocation() + Dir * Length * (0.2f + 0.16f * I), 8, 90.f, 14.f, 1.3f, FVector(0, 0, 1)); }
		}
		CMSfx::PlayAt(this, TEXT("SnapperSlam"), GetActorLocation() + Dir * Length * 0.5f, 1.f, 0.8f, 0.f);
		CMSfx::PlayAt(this, TEXT("BoarCrash"), GetActorLocation() + Dir * Length * 0.5f, 1.f, 0.6f, 0.f);
		ShakeHero(this, GetActorLocation(), 12.f, 0.5f);
		// Anyone standing under it is shoved clear rather than trapped inside the trunk.
		if (ACMHero* H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			const FVector HL = H->GetActorLocation();
			const FVector C = FMath::ClosestPointOnSegment(HL, GetActorLocation(), GetActorLocation() + Dir * Length);
			if (FVector::Dist2D(C, HL) < 90.f)
			{
				const FVector Side = FVector(-Dir.Y, Dir.X, 0.f);
				const float S = FVector::DotProduct(HL - C, Side) >= 0.f ? 1.f : -1.f;
				H->SetActorLocation(FVector(C.X, C.Y, HL.Z) + Side * S * 130.f, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
}
