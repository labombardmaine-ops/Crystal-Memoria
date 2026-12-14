#include "Characters/CMSlime.h"
#include "World/CMSlippery.h"
#include "Game/CMSfx.h"
#include "Characters/CMHero.h"
#include "Voxel/CMVoxelMesher.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"

using namespace CMPal;

namespace
{
	constexpr float SlimeChargeTime = 0.6f;
	constexpr float SlimeSplashTime = 0.25f;
	constexpr float SlimeRecoverTime = 0.9f;

	void SlimeDroplets(UCMVoxelFX* FX, const FVector& At, int32 Count, float Speed)
	{
		if (!FX) return;
		for (int32 I = 0; I < Count; ++I)
		{
			FCMVoxelParticle P;
			const FVector2D D = FMath::RandPointInCircle(1.f);
			P.Location = At + FVector(D.X * 20.f, D.Y * 20.f, 8.f);
			P.Velocity = FVector(D.X, D.Y, 0.f) * Speed + FVector(0, 0, FMath::FRandRange(220.f, 420.f));
			P.Color = I % 3 == 0 ? FLinearColor(0.85f, 0.95f, 1.f) : FLinearColor(0.2f, 0.55f, 0.95f);
			P.Size = FMath::FRandRange(3.f, 6.f);
			P.Life = FMath::FRandRange(0.35f, 0.6f);
			P.Gravity = 1200.f;
			P.bBounce = false;
			FX->Add(P);
		}
	}
}

// =============================================================================================
// Slime
// =============================================================================================

ACMSlime::ACMSlime()
{
	GetCapsuleComponent()->InitCapsuleSize(38.f, 30.f);
	MaxHealth = 22.f; ContactDamage = 6.f; MoveSpeed = 200.f; XPReward = 8; GoldMin = 3; GoldMax = 6;
	AggroRadius = 620.f; WanderRadius = 260.f;
	BodyVoxelSize = 5.5f;
}

void ACMSlime::BeginPlay()
{
	Super::BeginPlay();
	NextHop = Now() + FMath::FRandRange(0.5f, 1.5f);
}

void ACMSlime::BuildBody()
{
	// A stepped jelly dome (front = +X) after the concept sheet: 14 wide, 12 tall, flat bottom.
	FCMVoxelGrid G(14, 14, 12);
	for (int32 Z = 0; Z < 12; ++Z)
		for (int32 Y = 0; Y < 14; ++Y)
			for (int32 X = 0; X < 14; ++X)
			{
				const float DX = (X + 0.5f - 7.f) / 7.f, DY = (Y + 0.5f - 7.f) / 7.f, DZ = Z / 11.5f;
				const float R = DX * DX + DY * DY + DZ * DZ * DZ * 1.15f; // squat, fat at the bottom
				if (R > 1.f) continue;
				const bool bShine = Z >= 8 && X >= 8 && Y <= 5 && R > 0.7f;
				G.Set(X, Y, Z, bShine ? SlimeShine : (R > 0.82f ? Slime1 : Slime0));
			}
	Jelly = AddPart(TEXT("Jelly"), G, FVector(7, 7, 0), nullptr, FVector::ZeroVector);

	// Opaque inside: a round core low in the body, and the face just under the front surface.
	FCMVoxelGrid C(14, 14, 12);
	C.Ellipsoid(7.f, 7.f, 3.5f, 3.2f, 3.2f, 3.f, SlimeCore);
	C.Box(5, 5, 1, 9, 9, 2, SlimeCoreDark);
	// Eyes (dark with a pale glint) and a little smile on the front.
	C.Box(12, 3, 6, 12, 4, 8, SlimeEye); C.Set(12, 4, 8, SlimeShine);
	C.Box(12, 9, 6, 12, 10, 8, SlimeEye); C.Set(12, 10, 8, SlimeShine);
	C.Set(12, 6, 4, SlimeEye); C.Set(12, 7, 4, SlimeEye); C.Set(12, 5, 5, SlimeEye); C.Set(12, 8, 5, SlimeEye);
	// A couple of bubbles floating in the jelly.
	C.Set(4, 3, 7, SlimeShine); C.Set(9, 11, 5, SlimeShine); C.Set(3, 10, 9, Slime1);
	Core = AddPart(TEXT("Core"), C, FVector(7, 7, 0), nullptr, FVector::ZeroVector);

	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_VoxelSlime.M_VoxelSlime")))
	{
		JellyMaterial = UMaterialInstanceDynamic::Create(M, this);
		Jelly->SetMaterial(0, JellyMaterial);
		Jelly->SetCastShadow(false);
	}
}

void ACMSlime::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	const bool bGround = M->IsMovingOnGround();
	const bool bAggro = DistToHero() < AggroRadius && !Hero->IsDead();
	switch (State)
	{
	case EState::Idle:
		if (bGround) { M->Velocity = FVector(0, 0, M->Velocity.Z); }
		if (bAggro && DistToHero() < 420.f && Now() >= NextHop)
		{
			SetState(EState::Charge);
			LeapDir = DirToHero();
			break;
		}
		if (bGround && Now() >= NextHop)
		{
			// Little hops: toward the hero when it has seen them, else around home.
			FVector Dir = bAggro ? DirToHero() : (HomeLocation + FVector(FMath::RandPointInCircle(WanderRadius), 0.f) - GetActorLocation()).GetSafeNormal2D();
			LaunchCharacter(Dir * MoveSpeed + FVector(0, 0, 380.f), true, true);
			CMSfx::PlayAt(this, TEXT("SlimeHop"), GetActorLocation(), 0.5f);
			FaceYaw(Dir.Rotation().Yaw, 1.f, 9999.f, false);
			NextHop = Now() + FMath::FRandRange(0.8f, 1.3f);
		}
		break;
	case EState::Charge:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (Hero) { LeapDir = DirToHero(); FaceYaw(LeapDir.Rotation().Yaw, DeltaSeconds, 720.f, false); }
		if (StateTime > SlimeChargeTime)
		{
			const float Dist = FMath::Clamp(DistToHero(), 150.f, 420.f);
			LaunchCharacter(LeapDir * Dist * 1.5f + FVector(0, 0, 560.f), true, true);
			CMSfx::PlayAt(this, TEXT("SlimeHop"), GetActorLocation(), 0.7f, 0.8f);
			SetState(EState::Leap);
		}
		break;
	case EState::Leap:
		if (StateTime > 1.5f) { SetState(EState::Recover); } // safety, if it never lands
		break;
	case EState::Splash:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (StateTime > SlimeSplashTime) { SetState(EState::Recover); }
		break;
	case EState::Recover:
		if (bGround) { M->Velocity = FVector(0, 0, M->Velocity.Z); }
		if (StateTime > SlimeRecoverTime) { SetState(EState::Idle); NextHop = Now() + 0.4f; }
		break;
	}
}

void ACMSlime::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (bDead) return;
	const bool bBig = State == EState::Leap;
	SpawnResidue(bBig ? 1.25f : 0.7f);
	CMSfx::PlayAt(this, TEXT("SlimeSplat"), FeetLocation(), bBig ? 0.7f : 0.35f, bBig ? 0.9f : 1.15f);
	SlimeDroplets(UCMVoxelFX::Get(this), FeetLocation(), bBig ? 22 : 6, bBig ? 320.f : 140.f);
	if (bBig) { SetState(EState::Splash); }
}

void ACMSlime::SpawnResidue(float Size)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform T(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), FeetLocation() + FVector(0, 0, 1.5f));
	if (ACMSlimeResidue* R = GetWorld()->SpawnActorDeferred<ACMSlimeResidue>(ACMSlimeResidue::StaticClass(), T, this))
	{
		R->Size = Size;
		R->FinishSpawning(T);
	}
}

void ACMSlime::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (JellyMaterial)
	{
		JellyMaterial->SetScalarParameterValue(TEXT("Flash"), FlashAmount * 0.6f);
	}
	if (bDead) return;
	// Squash and stretch: wobble at rest, flatten and tremble while charging, stretch in the air,
	// pancake on the splash.
	const bool bAir = !GetCharacterMovement()->IsMovingOnGround();
	const float T = AnimTime;
	FVector Scale(1.f + 0.04f * FMath::Sin(T * 5.f), 1.f + 0.04f * FMath::Sin(T * 5.f + 1.3f), 1.f - 0.05f * FMath::Sin(T * 5.f));
	switch (State)
	{
	case EState::Charge:
	{
		const float K = FMath::Clamp(StateTime / SlimeChargeTime, 0.f, 1.f);
		const float Shake = 0.03f * FMath::Sin(T * 70.f);
		Scale = FVector(1.f + 0.3f * K + Shake, 1.f + 0.3f * K - Shake, 1.f - 0.38f * K);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this); FX && FMath::FRand() < 0.4f)
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FVector(FMath::RandPointInCircle(40.f), -10.f);
			P.Velocity = FVector(0, 0, 120.f);
			P.Color = FLinearColor(0.6f, 0.9f, 1.f);
			P.Size = 2.5f; P.Life = 0.3f; P.Gravity = -100.f; P.Glow = 3.f;
			FX->Add(P);
		}
		break;
	}
	case EState::Leap: Scale = FVector(0.8f, 0.8f, 1.35f); break;
	case EState::Splash: Scale = FVector(1.45f, 1.45f, 0.55f); break;
	default:
		if (bAir) { Scale = FVector(0.88f, 0.88f, 1.18f); }
		break;
	}
	BodyRoot->SetRelativeScale3D(FMath::VInterpTo(BodyRoot->GetRelativeScale3D(), Scale, DeltaSeconds, 16.f));
	if (State == EState::Leap)
	{
		// Lean into the leap.
		BodyRoot->SetRelativeRotation(FRotator(-20.f, BodyYaw, 0.f));
	}
	else
	{
		BodyRoot->SetRelativeRotation(FRotator(0.f, BodyYaw, 0.f));
	}
}

// =============================================================================================
// Residue
// =============================================================================================

ACMSlimeResidue::ACMSlimeResidue()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Slippery = CreateDefaultSubobject<UCMSlipperyComponent>(TEXT("Slippery"));
	Slippery->SetupAttachment(Mesh);
	Slippery->SlipChance = 0.25f;
	Slippery->Cooldown = 6.f;
}

void ACMSlimeResidue::BeginPlay()
{
	Super::BeginPlay();
	// An irregular blob of flat voxels with a few droplets around it.
	const int32 N = 14;
	FCMVoxelGrid G(N, N, 1);
	const float Seed = FMath::FRandRange(0.f, 100.f);
	for (int32 Y = 0; Y < N; ++Y)
		for (int32 X = 0; X < N; ++X)
		{
			const FVector2D D(X + 0.5f - N * 0.5f, Y + 0.5f - N * 0.5f);
			const float Ang = FMath::Atan2(D.Y, D.X);
			const float R = 4.6f + 1.2f * FMath::Sin(Ang * 3.f + Seed) + 0.7f * FMath::Sin(Ang * 5.f + Seed * 1.7f);
			const float L = D.Size();
			if (L < R) { G.Set(X, Y, 0, L < R - 1.5f ? Slime0 : Slime1); }
			else if (L < R + 2.5f && FMath::FRand() < 0.08f) { G.Set(X, Y, 0, Slime1); }
		}
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_SlimeResidue.M_SlimeResidue"));
	if (M) { Material = UMaterialInstanceDynamic::Create(M, this); }
	const float VS = 8.f * Size;
	CMVoxelMesher::BuildSection(Mesh, 0, G, VS, FVector(-N * 0.5f, -N * 0.5f, 0.f) * VS, false, Material ? static_cast<UMaterialInterface*>(Material) : M);
	Mesh->SetRelativeScale3D(FVector(1.f, 1.f, 1.5f / VS)); // a puddle 1.5 cm thick
}

void ACMSlimeResidue::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Fade = FMath::Clamp((Age - Life * 0.45f) / (Life * 0.55f), 0.f, 1.f);
	if (Material) { Material->SetScalarParameterValue(TEXT("Fade"), Fade); }
	// Shrinks a little as it dries.
	const float S = 1.f - 0.25f * Fade;
	Mesh->SetRelativeScale3D(FVector(S, S, Mesh->GetRelativeScale3D().Z));
	if (Slippery)
	{
		// The wet blob's size (about 4.6 of its 8 cm voxels across the middle), slippery until nearly dry.
		Slippery->Radius = 34.f * Size; // and it shrinks with the mesh as it dries
		Slippery->bSlippery = Fade < 0.85f;
	}
	if (Age >= Life) { Destroy(); }
}

// =============================================================================================
// Spore puff
// =============================================================================================

ACMSporePuff::ACMSporePuff()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
}

void ACMSporePuff::BeginPlay()
{
	Super::BeginPlay();
	FCMVoxelGrid G(7, 7, 6);
	for (int32 Z = 0; Z < 6; ++Z)
		for (int32 Y = 0; Y < 7; ++Y)
			for (int32 X = 0; X < 7; ++X)
			{
				const float D = FVector(X - 3.f, Y - 3.f, (Z - 2.5f) * 1.2f).Size();
				if (D < 3.2f && FMath::FRand() < 0.55f) { G.Set(X, Y, Z, FMath::FRand() < 0.5f ? Spore0 : Spore1); }
			}
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	CMVoxelMesher::BuildSection(Mesh, 0, G, 5.f, FVector(-3.5f, -3.5f, -3.f) * 5.f, false, M);
}

void ACMSporePuff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	Velocity *= FMath::Max(0.f, 1.f - DeltaSeconds * 0.35f);
	SetActorLocation(GetActorLocation() + Velocity * DeltaSeconds);
	const float Grow = 1.f + Age * 0.6f;
	Mesh->SetRelativeScale3D(FVector(Grow));
	Mesh->AddRelativeRotation(FRotator(0.f, 90.f * DeltaSeconds, 0.f));

	// A trail of drifting motes.
	NextMote -= DeltaSeconds;
	if (NextMote <= 0.f)
	{
		NextMote = 0.04f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FMath::VRand() * 18.f * Grow;
			P.Velocity = FMath::VRand() * 25.f + FVector(0, 0, 15.f);
			P.Color = FMath::FRand() < 0.5f ? FLinearColor(0.84f, 0.9f, 0.62f) : FLinearColor(0.7f, 0.8f, 0.45f);
			P.Size = FMath::FRandRange(2.f, 4.f); P.Life = 0.8f; P.Gravity = -20.f; P.Drag = 1.5f;
			FX->Add(P);
		}
	}

	// Hurts and slows the hero on touch (once).
	if (!bHit)
	{
		if (ACMHero* Hero = Cast<ACMHero>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr))
		{
			if (!Hero->IsDead() && FVector::Dist(Hero->GetActorLocation(), GetActorLocation()) < 60.f + 18.f * Grow)
			{
				FCMHit H;
				H.Damage = Damage;
				H.Source = Shooter.Get();
				H.Direction = Velocity.GetSafeNormal2D();
				H.Knockback = 180.f;
				if (Hero->ReceiveHit(H) != ECMHitResult::Ignored)
				{
					if (!Hero->WasLastHitBlocked()) { Hero->ApplySlow(0.6f, 1.2f); }
					bHit = true;
					Age = FMath::Max(Age, 2.0f); // burst apart
				}
			}
		}
	}
	if (Age > 2.4f)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (int32 I = 0; I < 12; ++I)
			{
				FCMVoxelParticle P;
				P.Location = GetActorLocation() + FMath::VRand() * 20.f;
				P.Velocity = FMath::VRand() * 80.f;
				P.Color = FLinearColor(0.84f, 0.9f, 0.62f);
				P.Size = 3.f; P.Life = 0.6f; P.Gravity = -10.f; P.Drag = 2.f;
				FX->Add(P);
			}
		}
		Destroy();
	}
}
