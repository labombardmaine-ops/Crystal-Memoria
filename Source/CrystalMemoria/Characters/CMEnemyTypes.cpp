#include "Characters/CMEnemyTypes.h"
#include "Game/CMBossCard.h"
#include "Game/CMSfx.h"
#include "Game/CMGameInstance.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Effects/CMVoxelFX.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "World/CMArea.h"
#include "Components/PointLightComponent.h"
#include "Characters/CMSlime.h"
#include "Game/CMMusic.h"
#include "CrystalMemoria.h"
#include "Characters/CMWeakPoint.h"
#include "Misc/ScopeExit.h"
#include "Camera/CameraActor.h"
#include "Voxel/CMVoxelMesher.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "World/CMChest.h"
#include "World/CMArena.h"

using namespace CMPal;

// =============================================================================================
// Capling
// =============================================================================================

ACMCapling::ACMCapling()
{
	GetCapsuleComponent()->InitCapsuleSize(32.f, 34.f);
	MaxHealth = 12.f; ContactDamage = 3.f; MoveSpeed = 240.f; XPReward = 3; GoldMin = 1; GoldMax = 3;
	AggroRadius = 650.f;
}

void ACMCapling::BuildBody()
{
	// Stalk with a face (big eyes with glints, a round "o" mouth for spitting), round blue cap with pale spots.
	FCMVoxelGrid G(12, 12, 11);
	G.Box(3, 3, 0, 8, 8, 4, Stalk);
	G.Ellipsoid(6, 6, 6.5f, 6.f, 6.f, 4.f, CapBlue);
	G.Box(0, 0, 4, 11, 11, 4, Empty);
	G.Box(1, 1, 5, 10, 10, 5, CapBlueDark);
	G.Box(3, 3, 4, 8, 8, 4, Stalk); // keep the stalk under the rim
	G.Box(2, 3, 8, 3, 4, 9, CapSpot); G.Box(7, 7, 9, 8, 8, 9, CapSpot); G.Box(8, 2, 7, 9, 3, 8, CapSpot); G.Box(4, 8, 8, 4, 9, 8, CapSpot);
	// Face on the front (+X) of the stalk.
	G.Box(9, 3, 2, 9, 4, 4, Eye); G.Set(9, 4, 4, EyeWhite);
	G.Box(9, 7, 2, 9, 8, 4, Eye); G.Set(9, 8, 4, EyeWhite);
	G.Box(8, 3, 2, 8, 4, 4, Stalk); G.Box(8, 7, 2, 8, 8, 4, Stalk);
	G.Set(9, 5, 1, MouthRed); G.Set(9, 6, 1, MouthRed); G.Set(9, 5, 0, Black); G.Set(9, 6, 0, Black);
	G.Box(8, 5, 0, 8, 6, 1, Stalk);
	AddPart(TEXT("Body"), G, FVector(6, 6, 0), nullptr, FVector::ZeroVector);
}

void ACMCapling::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (!M->IsMovingOnGround()) return;
	M->Velocity = FVector(0, 0, M->Velocity.Z);
	const bool bAggro = DistToHero() < AggroRadius && !Hero->IsDead();

	// Puffing up: face the hero, then spit.
	if (PuffTime >= 0.f)
	{
		PuffTime += DeltaSeconds;
		FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 540.f, false);
		if (PuffTime >= 0.55f) { Spit(); PuffTime = -1.f; NextSpit = Now() + FMath::FRandRange(2.4f, 3.2f); NextHop = Now() + 0.7f; }
		return;
	}
	if (bAggro && DistToHero() < 460.f && DistToHero() > 120.f && Now() >= NextSpit)
	{
		PuffTime = 0.f;
		return;
	}
	if (Now() < NextHop) return;

	FVector Dir;
	if (bAggro)
	{
		// Keep a little distance: hop closer when far, sideways when near.
		const FVector To = DirToHero();
		Dir = DistToHero() > 300.f ? To : (FVector(-To.Y, To.X, 0) * (FMath::RandBool() ? 1.f : -1.f) + To * 0.2f).GetSafeNormal2D();
	}
	else
	{
		const FVector2D R = FMath::RandPointInCircle(WanderRadius);
		Dir = (HomeLocation + FVector(R.X, R.Y, 0) - GetActorLocation()).GetSafeNormal2D();
	}
	LaunchCharacter(Dir * MoveSpeed * 1.3f + FVector(0, 0, 520.f), true, true);
	FaceYaw((bAggro ? DirToHero() : Dir).Rotation().Yaw, 1.f, 9999.f, false);
	NextHop = Now() + FMath::FRandRange(0.7f, 1.1f);
}

void ACMCapling::Spit()
{
	CMSfx::PlayAt(this, TEXT("SporePuff"), GetActorLocation(), 0.7f);
	const FVector Facing = FRotator(0, BodyYaw, 0).Vector();
	const FVector From = GetActorLocation() + Facing * 30.f + FVector(0, 0, -8.f);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform T(FRotator::ZeroRotator, From);
	if (ACMSporePuff* Puff = GetWorld()->SpawnActorDeferred<ACMSporePuff>(ACMSporePuff::StaticClass(), T, this))
	{
		Puff->Velocity = (Hero ? (Hero->GetActorLocation() - From).GetSafeNormal2D() : Facing) * 260.f;
		Puff->Shooter = this;
		Puff->Damage = 3.f;
		Puff->FinishSpawning(T);
	}
	// Recoil: a little hop back.
	LaunchCharacter(-Facing * 120.f + FVector(0, 0, 160.f), true, true);
}

void ACMCapling::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), 8, 130.f, 5.f, 0.55f); }
}

void ACMCapling::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	// Squash before a hop, stretch in the air, swell up before spitting.
	const bool bAir = !GetCharacterMovement()->IsMovingOnGround();
	const float Until = NextHop - Now();
	float Z = 1.f, XY;
	if (PuffTime >= 0.f)
	{
		const float K = FMath::Clamp(PuffTime / 0.55f, 0.f, 1.f);
		XY = 1.f + 0.35f * K + 0.04f * FMath::Sin(AnimTime * 60.f);
		Z = 1.f + 0.15f * K;
	}
	else
	{
		if (bAir) { Z = 1.15f; }
		else if (Until < 0.2f) { Z = 0.75f + Until; }
		XY = 1.f + (1.f - Z) * 0.6f;
	}
	BodyRoot->SetRelativeScale3D(FMath::VInterpTo(BodyRoot->GetRelativeScale3D(), FVector(XY, XY, Z), DeltaSeconds, 18.f));
}

// =============================================================================================
// Reedskitter
// =============================================================================================

ACMReedskitter::ACMReedskitter()
{
	GetCapsuleComponent()->InitCapsuleSize(36.f, 26.f);
	MaxHealth = 18.f; ContactDamage = 6.f; MoveSpeed = 200.f; XPReward = 6; GoldMin = 2; GoldMax = 5;
	AggroRadius = 380.f; WanderRadius = 150.f;
}

void ACMReedskitter::BuildBody()
{
	FCMVoxelGrid G(12, 9, 5);
	G.Ellipsoid(5.5f, 4.5f, 1.5f, 5.5f, 4.f, 3.f, BeetleShell);
	G.Box(0, 0, 0, 11, 8, 0, BeetleBelly);
	G.Box(1, 4, 2, 9, 4, 4, BeetleShellDark); // seam down the back
	G.Box(10, 2, 1, 11, 6, 2, BeetleShellDark); // head
	G.Set(11, 2, 2, EyeWhite); G.Set(11, 6, 2, EyeWhite);
	G.Box(12, 1, 2, 12, 1, 2, Horn); G.Box(12, 7, 2, 12, 7, 2, Horn);
	AddPart(TEXT("Body"), G, FVector(5.5f, 4.5f, -1.f), nullptr, FVector::ZeroVector);
	FCMVoxelGrid Leg(1, 1, 2);
	Leg.Box(0, 0, 0, 0, 0, 1, BeetleShellDark);
	for (int32 I = 0; I < 3; ++I)
	{
		Legs.Add(AddPart(*FString::Printf(TEXT("LegL%d"), I), Leg, FVector(0.5f, 0.5f, 2), nullptr, FVector(2.f + I * 3.f, -4.5f, 1.5f)));
		Legs.Add(AddPart(*FString::Printf(TEXT("LegR%d"), I), Leg, FVector(0.5f, 0.5f, 2), nullptr, FVector(2.f + I * 3.f, 4.5f, 1.5f)));
	}
}

void ACMReedskitter::UpdateAI(float DeltaSeconds)
{
	switch (State)
	{
	case EState::Lurk:
		if (DistToHero() < AggroRadius && !Hero->IsDead())
		{
			State = EState::Lunge; StateTime = 0.f;
			CMSfx::PlayAt(this, TEXT("Skitter"), GetActorLocation(), 0.6f);
			LungeDir = DirToHero();
			FaceYaw(LungeDir.Rotation().Yaw, 1.f, 9999.f, false);
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation(), 12, 150.f, 6.f, 0.65f, -LungeDir * 140.f); }
		}
		else if (FVector::Dist2D(GetActorLocation(), HomeLocation) > 60.f) { MoveToward(HomeLocation, 0.6f); }
		break;
	case EState::Lunge:
		GetCharacterMovement()->Velocity = FVector(LungeDir * 1000.f) + FVector(0, 0, GetCharacterMovement()->Velocity.Z);
		if (StateTime > 0.38f) { State = EState::Recover; StateTime = 0.f; }
		break;
	case EState::Recover:
		Wander(DeltaSeconds);
		if (StateTime > 1.4f) { State = EState::Lurk; StateTime = 0.f; }
		break;
	}
}

void ACMReedskitter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	// Sink into the grass while lurking; a faint rustle gives it away.
	const float Sink = State == EState::Lurk ? -2.5f * BodyVoxelSize : 0.f;
	FVector Loc = BodyRoot->GetRelativeLocation();
	const float Base = -GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Loc.Z = FMath::FInterpTo(Loc.Z, Base + Sink, DeltaSeconds, 8.f);
	const float Rustle = State == EState::Lurk && DistToHero() < AggroRadius * 1.8f ? FMath::Sin(AnimTime * 30.f) * 3.f : 0.f;
	BodyRoot->SetRelativeLocation(FVector(0, 0, Loc.Z));
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, Rustle));
	const float Speed = GetVelocity().Size2D();
	for (int32 I = 0; I < Legs.Num(); ++I)
	{
		Legs[I]->SetRelativeRotation(FRotator(FMath::Sin(AnimTime * 25.f + I * 1.6f) * 40.f * FMath::Min(1.f, Speed / 200.f), 0, 0));
	}
}

// =============================================================================================
// Shoalcrab
// =============================================================================================

ACMShoalcrab::ACMShoalcrab()
{
	GetCapsuleComponent()->InitCapsuleSize(42.f, 30.f);
	MaxHealth = 26.f; ContactDamage = 7.f; MoveSpeed = 240.f; XPReward = 8; GoldMin = 3; GoldMax = 6;
	AggroRadius = 600.f; WanderRadius = 200.f;
}

void ACMShoalcrab::BuildBody()
{
	FCMVoxelGrid G(9, 12, 6);
	G.Ellipsoid(4.5f, 6.f, 2.5f, 4.f, 6.f, 2.8f, CrabRed);
	G.Box(0, 0, 0, 8, 11, 0, CrabRedDark);
	G.Box(7, 4, 4, 7, 4, 6, CrabRedDark); G.Box(7, 7, 4, 7, 7, 6, CrabRedDark); // eye stalks
	G.Set(7, 4, 6, Eye); G.Set(7, 7, 6, Eye);
	AddPart(TEXT("Body"), G, FVector(4.5f, 6.f, -1.f), nullptr, FVector::ZeroVector);
	// Big claws held in front as a shield.
	FCMVoxelGrid C(5, 4, 5);
	C.Box(0, 0, 0, 4, 3, 4, CrabClaw);
	C.Box(4, 0, 2, 4, 3, 2, Empty); // pincer gap
	C.Box(0, 0, 0, 4, 3, 0, CrabRedDark);
	ClawL = AddPart(TEXT("ClawL"), C, FVector(0, 2, 0), nullptr, FVector(6, -4, 1));
	ClawR = AddPart(TEXT("ClawR"), C, FVector(0, 2, 0), nullptr, FVector(6, 4, 1));
	FCMVoxelGrid Leg(1, 1, 3);
	Leg.Box(0, 0, 0, 0, 0, 2, CrabRedDark);
	for (int32 I = 0; I < 3; ++I)
	{
		AddPart(*FString::Printf(TEXT("LegL%d"), I), Leg, FVector(0.5f, 0.5f, 3), nullptr, FVector(-2.f + I * 2.5f, -6.5f, 2.5f));
		AddPart(*FString::Printf(TEXT("LegR%d"), I), Leg, FVector(0.5f, 0.5f, 3), nullptr, FVector(-2.f + I * 2.5f, 6.5f, 2.5f));
	}
}

bool ACMShoalcrab::CanBeHurtBy(const FCMHit& Hit) const
{
	if (Hit.ChargeLevel >= 2) return true;
	const FVector Facing = FRotator(0, BodyYaw, 0).Vector();
	// Hit.Direction points from attacker to us; a frontal hit travels against our facing.
	return FVector::DotProduct(Facing, -Hit.Direction.GetSafeNormal2D()) < 0.45f;
}

void ACMShoalcrab::UpdateAI(float DeltaSeconds)
{
	if (DistToHero() < AggroRadius && !Hero->IsDead())
	{
		// Face the hero, scuttle sideways, and close in slowly.
		const FVector To = DirToHero();
		const FVector Side = FVector(-To.Y, To.X, 0) * StrafeSign;
		if (StateTime > 1.2f) { StrafeSign = -StrafeSign; StateTime = 0.f; }
		const float Dist = DistToHero();
		const FVector Dir = (Side + To * (Dist > 160.f ? 0.6f : 0.2f)).GetSafeNormal2D();
		AddMovementInput(Dir, 0.9f);
	}
	else
	{
		Wander(DeltaSeconds);
	}
}

void ACMShoalcrab::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead || !Hero) return;
	if (DistToHero() < AggroRadius) { FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 720.f, false); }
	const float Snap = FMath::Max(0.f, FMath::Sin(AnimTime * 6.f)) * 20.f;
	ClawL->SetRelativeRotation(FRotator(Snap, 0, 0));
	ClawR->SetRelativeRotation(FRotator(Snap, 0, 0));
	// Tiny puffs as it scuttles.
	DustTimer -= DeltaSeconds;
	if (DustTimer <= 0.f && GetVelocity().Size2D() > 40.f)
	{
		DustTimer = 0.18f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation(), 1, 40.f, 4.f, 0.4f); }
	}
}

// =============================================================================================
// Tuskboar
// =============================================================================================

namespace
{
	constexpr float BoarChargeSpeed = 1250.f;
	constexpr float BoarPawTime = 0.8f;
	constexpr float BoarGoreTime = 0.42f;
	constexpr float BoarRecoverTime = 0.7f;
	constexpr float BoarCrashTime = 0.3f;
	constexpr float BoarDazeTime = 2.5f;
	constexpr float BoarShakeTime = 0.6f;
}

ACMTuskboar::ACMTuskboar()
{
	SpringAmount = 0.6f; // heavy: a firmer spring
	GetCapsuleComponent()->InitCapsuleSize(48.f, 60.f);
	MaxHealth = 44.f; ContactDamage = 9.f; MoveSpeed = 200.f; XPReward = 16; GoldMin = 5; GoldMax = 10;
	AggroRadius = 850.f; WanderRadius = 300.f; HeartChance = 0.3f;
	BodyVoxelSize = 8.f;
	StaggerMax = 24.f; StaggerTime = 2.f; // v0.8.0: big beasts show the stagger gauge
}

void ACMTuskboar::BuildBody()
{
	// Barrel body with a shoulder hump, mottled reddish-brown fur and a spiky dark mane.
	FCMVoxelGrid Body(15, 10, 11);
	Body.Ellipsoid(7.f, 5.f, 4.4f, 7.2f, 4.9f, 4.2f, BoarFur);
	Body.Ellipsoid(10.f, 5.f, 5.6f, 4.2f, 4.4f, 3.6f, BoarFur);
	for (int32 Z = 0; Z < 11; ++Z)
		for (int32 Y = 0; Y < 10; ++Y)
			for (int32 X = 0; X < 15; ++X)
			{
				if (Body.Get(X, Y, Z) == 0) continue;
				const float N = CMHash01(X / 2, Y / 2, Z / 2, 811);
				const float F = CMHash01(X, Y, Z, 812);
				uint8 C = N < 0.22f ? BoarFurDark : (F < 0.3f ? BoarFurLight : BoarFur);
				if (Z <= 1) { C = BoarFurDark; }
				Body.Set(X, Y, Z, C);
			}
	// Mane: spikes along the spine, taller over the shoulders.
	for (int32 X = 1; X < 15; ++X)
	{
		int32 Top = -1;
		for (int32 Z = 10; Z >= 0; --Z) { if (Body.Get(X, 5, Z) || Body.Get(X, 4, Z)) { Top = Z; break; } }
		if (Top < 0 || Top >= 10) continue;
		const int32 H = (X % 2 == 0) ? (X >= 8 ? 2 : 1) : 1;
		for (int32 K = 1; K <= H && Top + K < 11; ++K) { Body.Set(X, 4, Top + K, BoarMane); Body.Set(X, 5, Top + K, BoarMane); }
		if (X % 3 == 0 && Top + 1 < 11) { Body.Set(X, 3, Top, BoarMane); Body.Set(X, 6, Top, BoarMane); }
	}
	BodyPart = AddPart(TEXT("Body"), Body, FVector(7, 5, 0), nullptr, FVector(0, 0, 4));

	// Head: low and forward. Pink snout disc with nostrils, small angry eyes under heavy brows,
	// pointed ears with pink insides, ivory tusks curling up out of the lower jaw.
	FCMVoxelGrid H(10, 10, 10);
	H.Box(0, 2, 1, 5, 7, 6, BoarFur);
	H.Box(0, 3, 7, 3, 6, 7, BoarFur);
	H.Set(0, 2, 6, 0); H.Set(0, 7, 6, 0); H.Set(5, 2, 6, 0); H.Set(5, 7, 6, 0); H.Set(5, 2, 1, 0); H.Set(5, 7, 1, 0);
	H.Box(1, 3, 2, 4, 6, 5, BoarFurLight);
	H.Box(0, 2, 1, 5, 2, 1, BoarFurDark); H.Box(0, 7, 1, 5, 7, 1, BoarFurDark);
	H.Box(0, 4, 8, 2, 5, 8, BoarMane); H.Set(1, 4, 9, BoarMane); H.Set(1, 5, 9, BoarMane);
	H.Box(6, 3, 1, 8, 6, 4, BoarFurLight);
	H.Box(6, 3, 1, 8, 6, 1, BoarFurDark); // jaw line
	H.Box(9, 3, 1, 9, 6, 4, BoarPink);
	H.Set(9, 4, 2, BoarNostril); H.Set(9, 5, 2, BoarNostril);
	H.Set(4, 2, 4, Black); H.Set(4, 7, 4, Black);           // eyes
	H.Box(3, 2, 5, 5, 2, 5, BoarMane); H.Box(3, 7, 5, 5, 7, 5, BoarMane); // heavy brows
	H.Set(5, 3, 6, BoarMane); H.Set(5, 6, 6, BoarMane);
	H.Box(1, 1, 7, 2, 2, 8, BoarFur); H.Box(1, 7, 7, 2, 8, 8, BoarFur); // ears
	H.Set(1, 1, 9, BoarFur); H.Set(1, 8, 9, BoarFur);
	H.Set(2, 1, 8, BoarPink); H.Set(2, 8, 8, BoarPink); H.Set(2, 2, 7, BoarPink); H.Set(2, 7, 7, BoarPink);
	for (int32 S = 0; S < 2; ++S) // tusks
	{
		const int32 Y0 = S == 0 ? 2 : 7, Y1 = S == 0 ? 1 : 8;
		H.Set(6, Y0, 1, Ivory); H.Set(7, Y0, 1, Ivory); H.Set(8, Y1, 2, Ivory); H.Set(8, Y1, 3, Ivory); H.Set(8, Y1, 4, Horn); H.Set(7, Y1, 5, Horn);
	}
	HeadPart = AddPart(TEXT("Head"), H, FVector(0, 4.5f, 3), BodyPart, FVector(6, 0, 1));

	// Dizzy eyes: white swirls over the eyes, shown only while dazed.
	FCMVoxelGrid Dz(3, 10, 3);
	for (int32 Y : { 1, 8 })
	{
		Dz.Set(0, Y, 0, EyeWhite); Dz.Set(2, Y, 0, EyeWhite); Dz.Set(1, Y, 1, EyeWhite); Dz.Set(0, Y, 2, EyeWhite); Dz.Set(2, Y, 2, EyeWhite);
	}
	DizzyEyes = AddPart(TEXT("DizzyEyes"), Dz, FVector(1.5f, 4.5f, 1.5f), HeadPart, FVector(1.5f, 0, 1.5f));
	DizzyEyes->SetVisibility(false);

	// Thin curly tail with a dark tuft.
	FCMVoxelGrid T(3, 1, 5);
	T.Set(2, 0, 4, BoarFur); T.Set(1, 0, 4, BoarFur); T.Set(0, 0, 3, BoarFur); T.Set(1, 0, 2, BoarFur); T.Set(0, 0, 1, BoarMane); T.Set(0, 0, 0, BoarMane);
	TailPart = AddPart(TEXT("Tail"), T, FVector(2.5f, 0.5f, 4), BodyPart, FVector(-7, 0, 6));

	// Short legs with black split hooves.
	FCMVoxelGrid Leg(3, 3, 5);
	Leg.Box(0, 0, 2, 2, 2, 4, BoarFurDark);
	Leg.Box(0, 0, 0, 2, 2, 1, Black);
	Leg.Set(2, 1, 0, BoarMane); Leg.Set(2, 1, 1, BoarMane);
	Legs.Add(AddPart(TEXT("LegFL"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(4, -2.6f, 5)));
	Legs.Add(AddPart(TEXT("LegFR"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(4, 2.6f, 5)));
	Legs.Add(AddPart(TEXT("LegBL"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(-4.2f, -2.6f, 5)));
	Legs.Add(AddPart(TEXT("LegBR"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(-4.2f, 2.6f, 5)));

	// Dizzy stars (shown only while dazed).
	FCMVoxelGrid Star(3, 3, 1);
	Star.Set(1, 0, 0, StarYellow); Star.Set(0, 1, 0, StarYellow); Star.Set(1, 1, 0, StarYellow); Star.Set(2, 1, 0, StarYellow); Star.Set(1, 2, 0, StarYellow);
	for (int32 I = 0; I < 4; ++I)
	{
		UProceduralMeshComponent* P = AddPart(*FString::Printf(TEXT("Star%d"), I), Star, FVector(1.5f, 1.5f, 0.5f), nullptr, FVector::ZeroVector);
		P->SetVisibility(false);
		P->SetCastShadow(false);
		Stars.Add(P);
	}

	Area = ACMArea::Current(this);
}

float ACMTuskboar::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	return State == EState::Dazed || State == EState::Crash ? Damage * 2.f : Damage;
}

void ACMTuskboar::SetState(EState S)
{
	if (S != State)
	{
		if (S == EState::Paw) { CMSfx::PlayAt(this, TEXT("BoarSnort"), GetActorLocation(), 0.75f); }
		else if (S == EState::Crash) { CMSfx::PlayAt(this, TEXT("BoarCrash"), GetActorLocation(), 0.9f); CMSfx::DuckMusic(this, 0.6f, 0.4f); }
		else if (S == EState::Dazed) { CMSfx::PlayAt(this, TEXT("Dizzy"), GetActorLocation(), 0.5f); }
	}
	State = S; StateTime = 0.f;
	GetCharacterMovement()->MaxWalkSpeed = S == EState::Charge ? BoarChargeSpeed : MoveSpeed;
	const bool bDazed = S == EState::Dazed;
	for (UProceduralMeshComponent* P : Stars) { P->SetVisibility(bDazed); }
	DizzyEyes->SetVisibility(bDazed || S == EState::Crash);
}

FVector ACMTuskboar::SnoutLocation() const
{
	return HeadPart->GetComponentTransform().TransformPosition(FVector(10.f * BodyVoxelSize, 0, 0));
}

void ACMTuskboar::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	const float T = Now();
	switch (State)
	{
	case EState::Roam:
		if (T < BackOffUntil)
		{
			MoveToward(GetActorLocation() + BackOffDir * 300.f, 0.6f);
		}
		else if (DistToHero() < AggroRadius && !Hero->IsDead() && StateTime > 1.f && T >= NoChargeUntil)
		{
			SetState(EState::Paw);
			ChargeDir = DirToHero();
		}
		else if (DistToHero() < AggroRadius) { MoveToward(Hero->GetActorLocation(), 0.4f); }
		else { Wander(DeltaSeconds); }
		break;

	case EState::Paw:
	{
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		ChargeDir = DirToHero();
		FaceYaw(ChargeDir.Rotation().Yaw, DeltaSeconds, 720.f, false);
		// Front hoof scrapes the ground: small dust puffs at the hoof.
		if (FX && StateTime < 0.55f && StateTime >= NextPuff)
		{
			NextPuff = StateTime + 0.16f;
			const FVector Hoof = Legs[0]->GetComponentLocation() - FVector(0, 0, 5.f * BodyVoxelSize) - ChargeDir * 10.f;
			FX->Dust(FVector(Hoof.X, Hoof.Y, FX->GroundZ(Hoof)), 4, 45.f, 6.f, 0.5f, -ChargeDir * 90.f);
		}
		// Snort: two grey-white steam puffs out of the snout.
		if (FX && StateTime >= 0.55f && NextPuff < 100.f)
		{
			NextPuff = 1000.f;
			const FVector Snout = SnoutLocation();
			for (int32 I = 0; I < 10; ++I)
			{
				FCMVoxelParticle P;
				P.Location = Snout + FMath::VRand() * 6.f;
				P.Velocity = ChargeDir * FMath::FRandRange(80.f, 160.f) + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(10.f, 60.f));
				P.Color = FMath::RandBool() ? FLinearColor(0.92f, 0.94f, 0.96f) : FLinearColor(0.7f, 0.72f, 0.75f);
				P.Size = FMath::FRandRange(5.f, 8.f); P.Life = FMath::FRandRange(0.45f, 0.7f); P.FadeStart = 0.3f;
				P.Gravity = -60.f; P.Drag = 3.f; P.Grow = 10.f;
				FX->Add(P);
			}
		}
		if (StateTime > BoarPawTime)
		{
			SetState(EState::Charge);
			ChargeStart = LastChargeLoc = GetActorLocation();
			BlockedTime = 0.f;
			ChargeLength = FMath::Clamp(FVector::Dist2D(ChargeStart, Hero->GetActorLocation()) + 120.f, 300.f, 1500.f);
			bGoreHit = false;
		}
		break;
	}

	case EState::Charge:
	{
		FaceYaw(ChargeDir.Rotation().Yaw, DeltaSeconds, 9999.f, false);
		const float Done = FVector::Dist2D(ChargeStart, GetActorLocation());
		const bool bHeroClose = !Hero->IsDead() && DistToHero() < 150.f + 48.f && FVector::DotProduct(DirToHero(), ChargeDir) > 0.2f;
		if (bHeroClose)
		{
			SetState(EState::Gore);
		}
		else if (StateTime > 0.12f && (BlockedTime += (FVector::DotProduct(GetActorLocation() - LastChargeLoc, ChargeDir) < BoarChargeSpeed * 0.45f * DeltaSeconds ? DeltaSeconds : -BlockedTime)) > 0.05f)
		{
			StartCrash(); // slammed into a tree, rock, wall or house: barely moving forward any more
		}
		else if (Done >= ChargeLength || StateTime > 1.6f)
		{
			SetState(EState::Gore);
		}
		if (State == EState::Charge) { M->Velocity = FVector(ChargeDir * BoarChargeSpeed) + FVector(0, 0, M->Velocity.Z); }
		LastChargeLoc = GetActorLocation();
		break;
	}

	case EState::Gore:
	{
		// Skid to a stop while rearing up and hooking the tusks upward.
		M->Velocity = FVector(ChargeDir * BoarChargeSpeed * FMath::Max(0.f, 0.35f - StateTime * 2.f)) + FVector(0, 0, M->Velocity.Z);
		if (StateTime >= 0.1f && NextPuff < 2000.f)
		{
			NextPuff = 3000.f;
			if (FX)
			{
				// White swipe arc in front of the tusks, rising from low to high, with a sparkle.
				const FVector Base = FeetLocation() + ChargeDir * 85.f;
				const FVector Side = FVector::CrossProduct(FVector::UpVector, ChargeDir);
				for (int32 I = 0; I < 14; ++I)
				{
					const float A = FMath::Lerp(-0.9f, 1.1f, I / 13.f);
					FCMVoxelParticle P;
					P.Location = Base + ChargeDir * (FMath::Cos(A) * 55.f) + FVector(0, 0, 45.f + FMath::Sin(A) * 55.f) + Side * FMath::FRandRange(-25.f, 25.f);
					P.Velocity = FVector(0, 0, 120.f) + ChargeDir * 60.f;
					P.Color = FLinearColor(1.f, 1.f, 1.f);
					P.Size = I % 3 == 0 ? 7.f : 5.f; P.Life = 0.22f + I * 0.008f; P.FadeStart = 0.2f;
					P.Gravity = 0.f; P.Drag = 4.f; P.Glow = 1.2f; P.GlowDecay = 3.f;
					FX->Add(P);
				}
				for (int32 I = 0; I < 5; ++I)
				{
					FCMVoxelParticle P;
					P.Location = Base + FVector(0, 0, 100.f);
					P.Velocity = FMath::VRand() * 160.f + FVector(0, 0, 80.f);
					P.Color = FLinearColor(1.f, 0.95f, 0.7f);
					P.Size = 4.f; P.Life = 0.35f; P.FadeStart = 0.3f; P.Gravity = 200.f; P.Glow = 2.f; P.GlowDecay = 4.f; P.SpinSpeed = 600.f;
					FX->Add(P);
				}
			}
			// The gore: hits a hero in front and tosses them up and back.
			if (!Hero->IsDead() && DistToHero() < 190.f && FVector::DotProduct(DirToHero(), ChargeDir) > 0.1f)
			{
				FCMHit Hit;
				Hit.Damage = 12.f; Hit.Source = this; Hit.Direction = ChargeDir; Hit.Knockback = 520.f; Hit.bHeavy = true;
				if (Hero->ReceiveHit(Hit) == ECMHitResult::Damaged)
				{
					const bool bBlocked = Hero->WasLastHitBlocked();
					Hero->LaunchCharacter(ChargeDir * (bBlocked ? 380.f : 520.f) + FVector(0, 0, bBlocked ? 120.f : 560.f), true, true);
					Hero->AddCameraShake(0.5f, 0.25f);
				}
				bGoreHit = true;
			}
		}
		if (StateTime > BoarGoreTime)
		{
			SetState(EState::Recover);
			NextPuff = 0.f;
			if (FX) { FX->DustRing(FeetLocation(), 10, 110.f, 7.f, 0.8f); }
		}
		break;
	}

	case EState::Recover:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (StateTime > BoarRecoverTime)
		{
			SetState(EState::Roam);
			NoChargeUntil = T + 1.f;
		}
		break;

	case EState::Crash:
		if (StateTime > BoarCrashTime) { SetState(EState::Dazed); }
		break;

	case EState::Dazed:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (FX && FMath::FRand() < DeltaSeconds * 6.f)
		{
			// Little sparkles around the circling stars.
			FCMVoxelParticle P;
			P.Location = HeadPart->GetComponentLocation() + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(70.f, 100.f));
			P.Velocity = FVector(0, 0, 30.f);
			P.Color = FLinearColor(1.f, 0.95f, 0.6f);
			P.Size = 3.f; P.Life = 0.4f; P.FadeStart = 0.3f; P.Gravity = 0.f; P.Glow = 2.f; P.GlowDecay = 3.f; P.SpinSpeed = 400.f;
			FX->Add(P);
		}
		if (StateTime > BoarDazeTime) { SetState(EState::Shake); NextPuff = 0.f; }
		break;

	case EState::Shake:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (FX && StateTime >= NextPuff)
		{
			// White motion lines flicking off both sides of the shaking head.
			NextPuff = StateTime + 0.1f;
			const FVector HeadLoc = HeadPart->GetComponentLocation() + FVector(0, 0, 30.f);
			const FVector Side = HeadPart->GetRightVector();
			for (int32 S = -1; S <= 1; S += 2)
			{
				for (int32 K = 0; K < 3; ++K)
				{
					FCMVoxelParticle P;
					P.Location = HeadLoc + Side * S * (45.f + K * 9.f) + FVector(0, 0, K * 6.f - 6.f);
					P.Velocity = Side * S * 220.f;
					P.Color = FLinearColor::White;
					P.Size = 4.f; P.Life = 0.15f; P.FadeStart = 0.2f; P.Gravity = 0.f; P.Drag = 6.f;
					FX->Add(P);
				}
			}
		}
		if (StateTime > BoarShakeTime)
		{
			SetState(EState::Roam);
			NoChargeUntil = T + 2.f;
		}
		break;
	}
}

void ACMTuskboar::StartCrash()
{
	SetState(EState::Crash);
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->Velocity = FVector::ZeroVector;
	LaunchCharacter(-ChargeDir * 260.f + FVector(0, 0, 220.f), true, true);
	Flash(0.5f, FLinearColor(1.f, 1.f, 0.4f));
	if (Hero && !Hero->IsDead() && DistToHero() < 700.f) { Hero->AddCameraShake(0.45f, 0.25f); }

	// Back off sideways after recovering, and don't charge the same wall straight away.
	BackOffDir = (-ChargeDir + FVector::CrossProduct(FVector::UpVector, ChargeDir) * (FMath::RandBool() ? 1.f : -1.f)).GetSafeNormal2D();
	BackOffUntil = Now() + BoarCrashTime + BoarDazeTime + BoarShakeTime + 1.2f;
	NoChargeUntil = BackOffUntil + 1.f;

	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	const FVector Feet = FeetLocation();
	const FVector Contact = Feet + ChargeDir * 70.f + FVector(0, 0, 40.f);

	// What did it run into? Look at the tile just ahead.
	TCHAR Hit = 0;
	FIntPoint Tile(0, 0);
	bool bHigher = false;
	if (Area)
	{
		const FCMTileMap& Map = Area->GetMap();
		const FIntPoint Here = Area->WorldToTile(Feet);
		for (float D : { 60.f, 100.f, 140.f })
		{
			const FIntPoint Ahead = Area->WorldToTile(Feet + ChargeDir * D);
			if (Ahead == Here) continue;
			const TCHAR C = Map.TerrainAt(Ahead.X, Ahead.Y);
			if (C == 'E' || C == 'O' || C == 'H' || Map.HeightAt(Ahead.X, Ahead.Y) > Map.HeightAt(Here.X, Here.Y))
			{
				Hit = C; Tile = Ahead; bHigher = Map.HeightAt(Ahead.X, Ahead.Y) > Map.HeightAt(Here.X, Here.Y);
				break;
			}
		}
	}

	UE_LOG(LogTemp, Verbose, TEXT("Tuskboar crashed into '%c' at tile %d,%d"), Hit ? Hit : TEXT('?'), Tile.X, Tile.Y);
	FX->Dust(Feet + ChargeDir * 40.f, 22, 240.f, 10.f, 1.f, FVector(0, 0, 90.f));
	if (Hit == 'E')
	{
		// Tree: bark splinters, a pale chip mark left on the trunk, leaves raining down.
		const uint32 Seed = CMHash(Tile.X, Tile.Y, 0, 53);
		const float JX = (float)((int32)(Seed % 3) - 1), JY = (float)((int32)((Seed >> 4) % 3) - 1);
		const FVector Origin = Area->GetActorLocation();
		const FVector Trunk(Origin.X + Tile.X * 100.f + 50.f + JX * 12.5f, Origin.Y + Tile.Y * 100.f + 50.f + JY * 12.5f, Feet.Z);
		const FVector ToBoar = (Feet - Trunk).GetSafeNormal2D();
		const FVector Face = Trunk + ToBoar * 14.f;
		const FVector Side = FVector::CrossProduct(FVector::UpVector, ToBoar);
		for (int32 I = 0; I < 7; ++I) // the scuff mark, which stays a while
		{
			FCMVoxelParticle P;
			P.Location = Face + Side * FMath::FRandRange(-9.f, 9.f) + FVector(0, 0, FMath::FRandRange(28.f, 58.f));
			P.Color = Pal[I % 3 == 0 ? CMPal::WoodDark : CMPal::WoodChip];
			P.Size = FMath::FRandRange(4.f, 6.f); P.Life = 25.f; P.FadeStart = 0.92f; P.Gravity = 0.f;
			FX->Add(P);
		}
		for (int32 I = 0; I < 14; ++I) // splinters
		{
			FCMVoxelParticle P;
			P.Location = Face + FVector(0, 0, FMath::FRandRange(25.f, 60.f));
			P.Velocity = ToBoar * FMath::FRandRange(80.f, 260.f) + Side * FMath::FRandRange(-160.f, 160.f) + FVector(0, 0, FMath::FRandRange(100.f, 300.f));
			P.Color = Pal[FMath::RandBool() ? CMPal::WoodChip : CMPal::Trunk];
			P.Size = FMath::FRandRange(3.f, 6.f); P.Life = FMath::FRandRange(0.8f, 1.4f); P.FadeStart = 0.6f; P.bBounce = true; P.SpinSpeed = 500.f;
			FX->Add(P);
		}
		for (int32 I = 0; I < 26; ++I) // leaves
		{
			FCMVoxelParticle P;
			P.Location = Trunk + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(110.f, 190.f));
			P.Velocity = FVector(FMath::FRandRange(-50.f, 50.f), FMath::FRandRange(-50.f, 50.f), FMath::FRandRange(0.f, 60.f));
			static const uint8 Leaves[3] = { CMPal::Pine0, CMPal::Pine1, CMPal::Pine2 };
			P.Color = Pal[Leaves[I % 3]];
			P.Size = FMath::FRandRange(4.f, 7.f); P.Life = FMath::FRandRange(2.f, 3.2f); P.FadeStart = 0.75f;
			P.Gravity = 160.f; P.Drag = 1.6f; P.SpinSpeed = FMath::FRandRange(90.f, 260.f); P.bBounce = false;
			FX->Add(P);
		}
	}
	else if (Hit == 'O' || Hit == 'H' || bHigher)
	{
		// Rock, cliff or wall: grey stone chips (wood for a house).
		const bool bWood = Hit == 'H';
		for (int32 I = 0; I < 20; ++I)
		{
			FCMVoxelParticle P;
			P.Location = Contact + FMath::VRand() * 10.f;
			P.Velocity = -ChargeDir * FMath::FRandRange(80.f, 260.f) + FMath::VRand() * 140.f + FVector(0, 0, FMath::FRandRange(150.f, 350.f));
			P.Color = bWood ? Pal[FMath::RandBool() ? CMPal::Wood0 : CMPal::Plaster0] : Pal[I % 3 == 0 ? CMPal::Stone2 : (I % 2 ? CMPal::Stone0 : CMPal::Stone1)];
			P.Size = FMath::FRandRange(4.f, 8.f); P.Life = FMath::FRandRange(0.8f, 1.5f); P.FadeStart = 0.6f; P.bBounce = true; P.SpinSpeed = 400.f;
			FX->Add(P);
		}
	}
}

void ACMTuskboar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	const float Speed = GetVelocity().Size2D();
	const float Rate = State == EState::Charge ? 24.f : 11.f;
	if (State == EState::Charge && Speed > 400.f)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation() - ChargeDir * 35.f, 3, 60.f, 9.f, 1.2f, -ChargeDir * 140.f); }
	}

	// Legs: trot, paw, tuck under while sitting dazed.
	const float Amp = FMath::Min(1.f, Speed / 200.f) * 35.f;
	for (int32 I = 0; I < Legs.Num(); ++I)
	{
		float A = FMath::Sin(AnimTime * Rate + (I == 0 || I == 3 ? 0.f : PI)) * Amp;
		if (State == EState::Paw && I == 0) { A = -FMath::Abs(FMath::Sin(AnimTime * 16.f)) * 45.f; } // scraping hoof
		if ((State == EState::Dazed || State == EState::Crash) && I >= 2) { A = 70.f; }       // haunches
		Legs[I]->SetRelativeRotation(FMath::RInterpTo(Legs[I]->GetRelativeRotation(), FRotator(A, 0, 0), DeltaSeconds, 25.f));
	}

	// Body: rear for the gore, sit back while dazed, heave while panting.
	float BodyPitch = 0.f, HeadPitch = 0.f, HeadRoll = 0.f, BodyZ = 0.f;
	FVector BodyScale(1.f);
	switch (State)
	{
	case EState::Paw:    HeadPitch = -18.f - 6.f * FMath::Sin(AnimTime * 16.f); break;
	case EState::Charge: HeadPitch = -22.f; break;
	case EState::Gore:
	{
		const float K = FMath::Sin(FMath::Clamp(StateTime / BoarGoreTime, 0.f, 1.f) * PI);
		BodyPitch = 24.f * K; HeadPitch = FMath::Lerp(-22.f, 38.f, FMath::Clamp(StateTime / 0.16f, 0.f, 1.f)) * (StateTime < 0.16f ? 1.f : K);
		break;
	}
	case EState::Recover:
		HeadPitch = -10.f;
		BodyScale = FVector(1.f, 1.f + 0.04f * FMath::Sin(AnimTime * 18.f), 1.f + 0.05f * FMath::Sin(AnimTime * 18.f));
		break;
	case EState::Crash:  BodyPitch = 10.f; HeadPitch = 15.f; break;
	case EState::Dazed:
		BodyPitch = 22.f; BodyZ = -8.f; HeadPitch = -6.f;
		HeadRoll = FMath::Sin(AnimTime * 3.f) * 10.f;
		break;
	case EState::Shake:  HeadRoll = FMath::Sin(StateTime * 55.f) * 28.f * (1.f - StateTime / BoarShakeTime); break;
	default: break;
	}
	HeadPart->SetRelativeRotation(FMath::RInterpTo(HeadPart->GetRelativeRotation(), FRotator(HeadPitch, 0, HeadRoll), DeltaSeconds, State == EState::Shake ? 40.f : 12.f));
	BodyPart->SetRelativeRotation(FMath::RInterpTo(BodyPart->GetRelativeRotation(), FRotator(BodyPitch, 0, 0), DeltaSeconds, 14.f));
	BodyPart->SetRelativeLocation(FMath::VInterpTo(BodyPart->GetRelativeLocation(), FVector(0, 0, 4.f * BodyVoxelSize + BodyZ), DeltaSeconds, 12.f));
	BodyPart->SetRelativeScale3D(BodyScale);
	TailPart->SetRelativeRotation(FRotator(0, FMath::Sin(AnimTime * (State == EState::Recover ? 14.f : 6.f)) * 25.f, 0));
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));

	// Dizzy: stars circle over the head and the swirl eyes spin.
	if (State == EState::Dazed || State == EState::Crash)
	{
		DizzyEyes->SetRelativeRotation(FRotator(AnimTime * 540.f, 0, 0));
		const FVector Center = BodyRoot->GetComponentTransform().InverseTransformPosition(HeadPart->GetComponentLocation()) + FVector(0, 0, 80.f);
		for (int32 I = 0; I < Stars.Num(); ++I)
		{
			const float A = AnimTime * 4.f + I * 2.f * PI / Stars.Num();
			Stars[I]->SetRelativeLocation(Center + FVector(FMath::Cos(A) * 38.f, FMath::Sin(A) * 38.f, FMath::Sin(A * 2.f) * 6.f));
			Stars[I]->SetRelativeRotation(FRotator(0, AnimTime * 300.f, 0));
		}
	}
}

// =============================================================================================
// Giant Crystal Snapper (mini-boss)
// =============================================================================================

const FName ACMCrystalSnapper::BossFlag(TEXT("CrystalSnapper"));

namespace
{
	float SnapEase(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	/** A cluster of 5-8 tall crystal shards leaning outward from its base center. */
	FCMVoxelGrid MakeCrystalCluster(int32 Seed)
	{
		FCMVoxelGrid G(11, 11, 15);
		FRandomStream R(Seed);
		const int32 Count = R.RandRange(5, 8);
		for (int32 I = 0; I < Count; ++I)
		{
			const float A = I * 2.f * PI / Count + R.FRandRange(-0.3f, 0.3f);
			const float Rad = I == 0 ? 0.f : R.FRandRange(1.2f, 2.6f);
			const float BX = 5.f + FMath::Cos(A) * Rad, BY = 5.f + FMath::Sin(A) * Rad;
			const int32 H = I == 0 ? 14 : R.RandRange(6, 12);
			const float Lean = I == 0 ? 0.f : R.FRandRange(1.5f, 3.f);
			const int32 W = H >= 10 ? 2 : 1;
			for (int32 Z = 0; Z < H; ++Z)
			{
				const float T = (float)Z / H;
				const int32 X = FMath::RoundToInt(BX + FMath::Cos(A) * Lean * T);
				const int32 Y = FMath::RoundToInt(BY + FMath::Sin(A) * Lean * T);
				const int32 Wz = Z >= H - 2 ? 1 : W; // pointed tips
				const uint8 C = Z >= H - 3 ? CMPal::SnapCrystalLight : CMPal::SnapCrystal;
				G.Box(X, Y, Z, FMath::Min(X + Wz - 1, 10), FMath::Min(Y + Wz - 1, 10), Z, C);
			}
		}
		return G;
	}
}

ACMCrystalSnapper::ACMCrystalSnapper()
{
	SpringAmount = 0.25f; // the boss barely jiggles
	GetCapsuleComponent()->InitCapsuleSize(120.f, 100.f);
	// v0.8.0 rework: more health for a longer fight with stagger windows; slow and heavy.
	MaxHealth = 450.f; ContactDamage = 6.f; MoveSpeed = 95.f; XPReward = 220; GoldMin = 80; GoldMax = 110;
	AggroRadius = 2500.f; ContactRadius = 110.f; HeartChance = 1.f; PotionChance = 1.f;
	BodyVoxelSize = 9.f;
	HitInvulnerability = 0.2f;
	// The gauge: sword blows on the body fill it a little (their damage), crystal hits a lot
	// (ReceiveWeakPointHit). Full, it collapses for StaggerTime: the sword punish.
	StaggerMax = 100.f; StaggerTime = 6.f; StaggerDecay = 0.05f; StaggerDecayDelay = 4.f;
	TurnRate = 38.f;
	bNoHitStun = true;
}

static TAutoConsoleVariable<int32> CVarSnapperModel(TEXT("cm.Snapper.Model"), 1,
	TEXT("v0.7.8: which Snapper body: 1 = the Behemoth Crystal Snapper (Content/Models/BehemothSnapper.cmvox, 2.8 cm voxels, ")
	TEXT("jointed legs, neck, tail, jaw and tongue), 0 = the classic one (Snapper.cmvox). Read when it spawns."));

static TAutoConsoleVariable<float> CVarSnapperScale(TEXT("cm.Snapper.Scale"), 3.f,
	TEXT("v0.8.0: how much bigger the Snapper is than its v0.7.8 size (Matt: about three times). Read when it spawns."));

static TAutoConsoleVariable<int32> CVarSnapperPreload(TEXT("cm.Snapper.Preload"), 1,
	TEXT("v0.7.8: load the Snapper's sounds and the boss music when it spawns (1) rather than when the fight starts (0)."));

USceneComponent* ACMCrystalSnapper::HeadForTest() const { return HeadPart; }
USceneComponent* ACMCrystalSnapper::KneeForTest(int32 I) const { return KneeParts.IsValidIndex(I) ? KneeParts[I].Get() : nullptr; }
USceneComponent* ACMCrystalSnapper::NeckForTest(int32 I) const { return NeckChain.IsValidIndex(I) ? NeckChain[I].Get() : nullptr; }
void ACMCrystalSnapper::JointDeltasForTest(TArray<TPair<FName, FTransform>>& Out) const
{
	Out.Reset();
	for (const auto& It : JointRest)
	{
		const USceneComponent* C = It.Value.Key.Get();
		if (!C) continue;
		const FTransform& R = It.Value.Value;
		const FTransform Cur = C->GetRelativeTransform();
		// In the parent's frame: the turn about the part's own pivot, and how far the pivot moved (voxels).
		FTransform D;
		D.SetRotation(Cur.GetRotation() * R.GetRotation().Inverse());
		D.SetTranslation((Cur.GetLocation() - R.GetLocation()) / FMath::Max(0.01f, BodyVoxelSize));
		Out.Add({ It.Key, D });
	}
}

float ACMCrystalSnapper::JawForTest() const { return JawPart ? -JawPart->GetRelativeRotation().Pitch : 0.f; }

bool ACMCrystalSnapper::BuildBehemoth()
{
	const double T0 = FPlatformTime::Seconds();
	BodyVoxelSize = 2.8f * BossScale; // the higher-density model, three times the size
	ModelVoxelScale = BossScale; // a voxel size from the model file is scaled up the same way
	const TMap<FName, UProceduralMeshComponent*> M = LoadVoxelModel(TEXT("BehemothSnapper"), CrystalMaterial);
	auto Get = [&M](const TCHAR* N) { return M.FindRef(FName(N)); };
	static const TCHAR* Need[] = { TEXT("Body"), TEXT("Neck1"), TEXT("Neck2"), TEXT("Neck3"), TEXT("Neck4"), TEXT("Head"), TEXT("Jaw"), TEXT("Tail1"),
		TEXT("HipFL"), TEXT("HipFR"), TEXT("HipBL"), TEXT("HipBR"), TEXT("KneeFL"), TEXT("KneeFR"), TEXT("KneeBL"), TEXT("KneeBR"),
		TEXT("FootFL"), TEXT("FootFR"), TEXT("FootBL"), TEXT("FootBR"), TEXT("ShellCrystals") };
	for (const TCHAR* N : Need)
	{
		if (!Get(N))
		{
			UE_LOG(LogCrystal, Warning, TEXT("Snapper: BehemothSnapper.cmvox has no part %s; using the classic body"), N);
			for (UProceduralMeshComponent* P : Parts) { if (P) { P->DestroyComponent(); } }
			Parts.Reset(); PartGrids.Reset(); PartPivots.Reset(); GlowColors.Reset();
			return false;
		}
	}
	bBehemoth = true;
	AnimUnit = 7.f * BossScale;
	// The classic strike stretched a 35 cm neck; this neck runs 56 cm from Neck1 to the head.
	NeckReachScale = 35.f / 56.f;
	ShellPart = Get(TEXT("Body")); NeckPart = Get(TEXT("Neck1")); HeadPart = Get(TEXT("Head")); JawPart = Get(TEXT("Jaw")); TailPart = Get(TEXT("Tail1"));
	TonguePart = Get(TEXT("Tongue"));
	NeckChain = { Get(TEXT("Neck2")), Get(TEXT("Neck3")), Get(TEXT("Neck4")) };
	for (const UProceduralMeshComponent* C : NeckChain) { NeckRest.Add(C->GetRelativeLocation()); }
	for (int32 I = 2; I <= 5; ++I) { if (UProceduralMeshComponent* T = Get(*FString::Printf(TEXT("Tail%d"), I))) { TailChain.Add(T); } }
	FrontLegs = { Get(TEXT("HipFL")), Get(TEXT("HipFR")) };
	BackLegs = { Get(TEXT("HipBL")), Get(TEXT("HipBR")) };
	static const TCHAR* Legs[4] = { TEXT("FL"), TEXT("FR"), TEXT("BL"), TEXT("BR") };
	for (int32 L = 0; L < 4; ++L)
	{
		KneeParts.Add(Get(*FString::Printf(TEXT("Knee%s"), Legs[L])));
		FootParts.Add(Get(*FString::Printf(TEXT("Foot%s"), Legs[L])));
		for (int32 C = 1; C <= 6; ++C) { if (UProceduralMeshComponent* Cl = Get(*FString::Printf(TEXT("Claw%s%d"), Legs[L], C))) { ClawParts.Add(Cl); ClawLeg.Add(L); } }
	}
	Crystals.Add(Get(TEXT("ShellCrystals")));
	HeadRest = HeadPart->GetRelativeLocation();
	for (const auto& It : M)
	{
		const FString N = It.Key.ToString();
		if (It.Value && (N.StartsWith(TEXT("Hip")) || N.StartsWith(TEXT("Knee")) || N.StartsWith(TEXT("Foot")) || N.StartsWith(TEXT("Tail")) || N.StartsWith(TEXT("Neck")) || N == TEXT("Head")))
		{
			JointRest.Add(It.Key, { It.Value, It.Value->GetRelativeTransform() });
		}
	}
	TailYaw = 0.f; TailPitch = 0.f;
	AddCrystalLights();
	int32 Vox = 0; for (const FCMVoxelGrid& G : PartGrids) { for (const uint8 V : G.Data) { Vox += V != 0; } }
	UE_LOG(LogCrystal, Log, TEXT("Snapper: Behemoth body, %d parts, %d voxels, built in %.0f ms"), Parts.Num(), Vox, (FPlatformTime::Seconds() - T0) * 1000.0);
	return true;
}

void ACMCrystalSnapper::BuildBody()
{
	// v0.7.8: load its title card now, not as the fight starts (a big picture: no hitch at the roar).
	FCMBossCard::Find(TEXT("BehemothSnapper"));
	// v0.8.0: three times the size. The capsule grows with it (the actor rises so its feet stay on
	// the ground) and the body is rebuilt from bigger voxels.
	BossScale = FMath::Clamp(CVarSnapperScale.GetValueOnGameThread(), 0.5f, 5.f);
	{
		UCapsuleComponent* Cap = GetCapsuleComponent();
		const float OldHalf = Cap->GetScaledCapsuleHalfHeight();
		const float R = 120.f * BossScale;
		Cap->SetCapsuleSize(R, R);
		AddActorWorldOffset(FVector(0, 0, R - OldHalf));
		BodyRoot->SetRelativeLocation(FVector(0, 0, -R));
		ContactRadius = R + 40.f;
		UCharacterMovementComponent* Mv = GetCharacterMovement();
		Mv->MaxStepHeight = FMath::Max(Mv->MaxStepHeight, 30.f * BossScale);
		Mv->Mass = 5000.f;
	}
	BuildBeam();
	// Voxelized from Matt's 3D model (Tools/voxelize_model.py); the hand-built body below is the fallback.
	if (BodyMaterial) { CrystalMaterial = UMaterialInstanceDynamic::Create(BodyMaterial->Parent.Get(), this); }
	// v0.7.8: its sounds and the boss music load now, while the area builds, not the moment the
	// fight starts (each first play loaded from disk and the frame the roar hit took 120-150 ms).
	if (CVarSnapperPreload.GetValueOnGameThread())
	{
		CMSfx::Preload({ TEXT("AmbSnore"), TEXT("BoarSnort"), TEXT("CrystalShatter"), TEXT("Dizzy"), TEXT("Shockwave"), TEXT("SnapperClack"), TEXT("SnapperRoar"),
			TEXT("SnapperRoarBig"), TEXT("SnapperRoarHalf"), TEXT("SnapperSlam"), TEXT("SnapperStep"), TEXT("TimeSlow") });
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { if (GI->Music) { GI->Music->Preload(TEXT("Boss")); } }
	}
	if (CVarSnapperModel.GetValueOnGameThread() == 1 && BuildBehemoth()) { SpawnWeakPoints(); return; }
	BodyVoxelSize = 7.f * BossScale;
	ModelVoxelScale = BossScale;
	AnimUnit = 7.f * BossScale;
	ON_SCOPE_EXIT { SpawnWeakPoints(); };
	const TMap<FName, UProceduralMeshComponent*> M = LoadVoxelModel(TEXT("Snapper"), CrystalMaterial);
	if (M.Contains(TEXT("Shell")) && M.Contains(TEXT("Head")) && M.Contains(TEXT("Jaw")) && M.Contains(TEXT("Neck")) && M.Contains(TEXT("Tail")))
	{
		ShellPart = M[TEXT("Shell")]; NeckPart = M[TEXT("Neck")]; HeadPart = M[TEXT("Head")]; JawPart = M[TEXT("Jaw")]; TailPart = M[TEXT("Tail")];
		FrontLegs = { M.FindRef(TEXT("LegFL")), M.FindRef(TEXT("LegFR")) };
		BackLegs = { M.FindRef(TEXT("LegBL")), M.FindRef(TEXT("LegBR")) };
		// The Workshop's knee split: each foot hangs from its leg (parented in the file); the
		// BellyXX parts are parented to the shell and need nothing more.
		FootParts = { M.FindRef(TEXT("FootFL")), M.FindRef(TEXT("FootFR")), M.FindRef(TEXT("FootBL")), M.FindRef(TEXT("FootBR")) };
		for (int32 I = 0; M.Contains(*FString::Printf(TEXT("Crystal%d"), I)); ++I) { Crystals.Add(M[*FString::Printf(TEXT("Crystal%d"), I)]); }
		HeadRest = HeadPart->GetRelativeLocation();
		TailYaw = 0.f; TailPitch = 0.f;
		AddCrystalLights();
		// Red eyes over the model's two eye voxels (head voxels 76,16,14 and 76,20,14), two voxels
		// tall, in a glow material of their own so they shine red while the crystals stay cyan.
		{
			FCMVoxelGrid E(1, 5, 2);
			for (int32 Z = 0; Z < 2; ++Z) { E.Set(0, 0, Z, CMPal::MouthRed); E.Set(0, 4, Z, CMPal::MouthRed); }
			EyesPart = AddPart(TEXT("Eyes"), E, FVector(68 - 76, 18 - 16, 10 - 14), HeadPart, FVector(0.2f, 0.f, 0.f));
			if (BodyMaterial && EyesPart)
			{
				EyeMaterial = UMaterialInstanceDynamic::Create(BodyMaterial->Parent.Get(), this);
				EyeMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.05f, 0.02f));
				EyesPart->SetMaterial(0, EyeMaterial);
				EyesPart->SetCastShadow(false);
			}
		}
		return;
	}
	for (UProceduralMeshComponent* P : Parts) { if (P) { P->DestroyComponent(); } }
	Parts.Reset(); PartGrids.Reset(); PartPivots.Reset(); GlowColors.Reset();
	BodyVoxelSize = 9.f * BossScale;

	// ---- Shell: plastron, domed carapace with stepped scutes, overhanging marginal plates,
	// three spike ridges, moss patches and hanging moss. X runs forward.
	const int32 SX = 28, SY = 24, SZ = 21;
	FCMVoxelGrid S(SX, SY, SZ);
	const float CX = 13.5f, CY = 11.5f, Z0 = 5.f;
	auto Radial = [&](int32 X, int32 Y) { return FMath::Sqrt(FMath::Square((X - CX) / 14.f) + FMath::Square((Y - CY) / 12.f)); };
	for (int32 Z = 0; Z < SZ; ++Z)
		for (int32 Y = 0; Y < SY; ++Y)
			for (int32 X = 0; X < SX; ++X)
			{
				const float R = Radial(X, Y);
				if (Z >= 3 && Z < 5 && R <= 0.8f) { S.Set(X, Y, Z, CMPal::Plastron); continue; }
				if (Z >= 5 && R * R + FMath::Square((Z - Z0) / 13.f) <= 1.f) { S.Set(X, Y, Z, SnapSkin); }
			}
	// Marginal plates: a ring of overlapping plates around the rim, every other one hanging lower.
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
		{
			const float R = Radial(X, Y);
			if (R < 0.84f || R > 1.f) continue;
			const float Ang = FMath::Atan2((Y - CY) / 12.f, (X - CX) / 14.f);
			const int32 Seg = FMath::FloorToInt((Ang + PI) / (2.f * PI) * 26.f);
			const float Frac = FMath::Frac((Ang + PI) / (2.f * PI) * 26.f);
			const uint8 C = Frac < 0.15f ? SnapOutline : (Seg % 2 ? SnapSkinDark : SnapSkin);
			for (int32 Z = 5; Z <= 7; ++Z) { if (S.Get(X, Y, Z)) { S.Set(X, Y, Z, C); } }
			if (Seg % 2 == 0) { S.Set(X, Y, 4, C); }
			// Moss strands dripping from the rim.
			if (R > 0.9f && CMHash01(X, Y, 3, 91) < 0.22f)
			{
				const int32 Len = 1 + (int32)(CMHash01(X, Y, 4, 92) * 3.f);
				for (int32 Z = 4; Z >= FMath::Max(0, 4 - Len); --Z) { if (!S.Get(X, Y, Z) || Z == 4) { S.Set(X, Y, Z, CMHash01(X, Y, Z, 93) < 0.5f ? Moss0 : Moss1); } }
			}
		}
	// Scutes: brick-laid cells on the top surface, each a stepped pyramid with a dark outline.
	struct FTop { int32 X, Y, Z; };
	TArray<FTop> Tops;
	for (int32 Y = 0; Y < SY; ++Y)
		for (int32 X = 0; X < SX; ++X)
			for (int32 Z = SZ - 2; Z >= 8; --Z)
			{
				if (S.Get(X, Y, Z)) { Tops.Add({ X, Y, Z }); break; }
			}
	for (const FTop& T : Tops)
	{
		const int32 Cell = 7;
		const int32 Row = (T.X + 2) / Cell;
		const int32 U = (T.X + 2) % Cell, V = (T.Y + (Row % 2 ? 3 : 0) + 1) % Cell;
		const int32 D = FMath::Min(FMath::Min(U, Cell - 1 - U), FMath::Min(V, Cell - 1 - V));
		if (D == 0) { S.Set(T.X, T.Y, T.Z, SnapOutline); continue; }
		const bool bMoss = CMHash01(T.X >> 1, T.Y >> 1, 5, 77) < 0.2f;
		if (D >= 2) { S.Set(T.X, T.Y, T.Z + 1, bMoss ? Moss1 : (D >= 3 ? SnapSkinLight : SnapSkin)); }
		if (D >= 3 && T.Z + 2 < SZ) { S.Set(T.X, T.Y, T.Z + 2, bMoss ? Moss0 : SnapSkinLight); }
		if (bMoss && D == 1) { S.Set(T.X, T.Y, T.Z, Moss0); }
	}
	auto TopZ = [&S, SZ](int32 X, int32 Y) { for (int32 Z = SZ - 1; Z >= 0; --Z) { if (S.Get(X, Y, Z)) return Z; } return 0; };
	// Spike ridges: one down the middle, one either side.
	const int32 RowsY[3] = { 11, 5, 17 };
	for (int32 RI = 0; RI < 3; ++RI)
	{
		for (int32 X = RI == 0 ? 4 : 7; X <= (RI == 0 ? 22 : 19); X += RI == 0 ? 4 : 5)
		{
			const int32 Y = RowsY[RI];
			const int32 Z = FMath::Max(TopZ(X, Y), TopZ(X + 1, Y + 1));
			if (Z + 3 >= SZ) continue;
			S.Box(X, Y, Z + 1, X + 1, Y + 1, Z + 1, SnapSkinDark);
			S.Set(X, Y, Z + 2, SnapSkinLight);
			S.Set(X, Y, Z + 3, Ivory);
		}
	}
	ShellPart = AddPart(TEXT("Shell"), S, FVector(0, 12, 0), nullptr, FVector(-14, 0, 2));

	// ---- Crystal clusters: front-left and front-right shoulders, and the top of the back.
	const FIntPoint Spots[3] = { FIntPoint(19, 4), FIntPoint(19, 19), FIntPoint(8, 12) };
	const FRotator Tilts[3] = { FRotator(-8, 0, -28), FRotator(-8, 0, 28), FRotator(-22, 0, 0) };
	for (int32 I = 0; I < 3; ++I)
	{
		const FIntPoint P = Spots[I];
		UProceduralMeshComponent* C = AddPart(*FString::Printf(TEXT("Crystal%d"), I), MakeCrystalCluster(31 + I * 7), FVector(5.5f, 5.5f, 0),
			ShellPart, FVector(P.X, P.Y - 12, TopZ(P.X, P.Y) - 2));
		C->SetRelativeRotation(Tilts[I]);
		if (I == 2) { C->SetRelativeScale3D(FVector(1.15f)); }
		if (CrystalMaterial) { C->SetMaterial(0, CrystalMaterial); }
		Crystals.Add(C);
	}

	// ---- Neck: thick and wrinkled, paler underneath.
	FCMVoxelGrid N(6, 9, 8);
	for (int32 Z = 0; Z < 8; ++Z)
		for (int32 Y = 0; Y < 9; ++Y)
			for (int32 X = 0; X < 6; ++X)
			{
				if (FMath::Square((Y - 4.f) / 4.5f) + FMath::Square((Z - 3.5f) / 4.f) > 1.f) continue;
				N.Set(X, Y, Z, Z <= 1 ? SnapBelly : (X % 2 ? SnapSkin : SnapSkinDark));
			}
	NeckPart = AddPart(TEXT("Neck"), N, FVector(0, 4.5f, 3.5f), ShellPart, FVector(24, 0, 8));

	// ---- Head: big blocky beaked skull with a hooked tip, upper teeth, glowing cyan eyes.
	FCMVoxelGrid H(14, 11, 9);
	H.Box(0, 1, 1, 10, 9, 6, SnapSkin);
	H.Box(0, 2, 7, 8, 8, 7, SnapSkin);
	H.Box(11, 3, 1, 12, 7, 6, SnapSkinDark);  // beak
	H.Box(13, 4, 0, 13, 6, 4, SnapOutline);   // hooked tip
	H.Box(12, 4, 0, 12, 6, 0, SnapOutline);
	H.Box(1, 2, 1, 10, 8, 1, MouthRed);       // roof of the mouth
	for (int32 X = 2; X <= 10; X += 2) { H.Set(X, 1, 0, Ivory); H.Set(X, 9, 0, Ivory); }
	H.Set(11, 3, 0, Ivory); H.Set(11, 7, 0, Ivory);
	H.Box(8, 1, 5, 9, 1, 5, SnapCrystalLight); H.Box(8, 9, 5, 9, 9, 5, SnapCrystalLight); // eyes
	H.Box(8, 0, 4, 9, 0, 6, SnapOutline); H.Box(8, 10, 4, 9, 10, 6, SnapOutline);
	for (int32 X = 1; X <= 9; ++X)
		for (int32 Y = 2; Y <= 8; ++Y)
		{
			if (CMHash01(X, Y, 8, 55) < 0.18f) { H.Set(X, Y, 8, SnapSkinLight); } // bumps on the crown
		}
	H.Set(4, 0, 3, SnapSkinLight); H.Set(6, 0, 4, SnapSkinLight); H.Set(4, 10, 3, SnapSkinLight); H.Set(6, 10, 4, SnapSkinLight); // cheek bumps
	HeadPart = AddPart(TEXT("Head"), H, FVector(0, 5.5f, 1.f), NeckPart, FVector(5, 0, -1));

	// ---- Lower jaw: paler, red inside, a row of ivory teeth.
	FCMVoxelGrid J(12, 9, 4);
	J.Box(0, 0, 0, 11, 8, 1, SnapBelly);
	J.Box(0, 0, 2, 11, 8, 2, SnapSkinLight);
	J.Box(1, 1, 2, 10, 7, 2, MouthRed);
	for (int32 X = 3; X <= 11; X += 2) { J.Set(X, 0, 3, Ivory); J.Set(X, 8, 3, Ivory); }
	J.Set(11, 3, 3, Ivory); J.Set(11, 5, 3, Ivory);
	JawPart = AddPart(TEXT("Jaw"), J, FVector(0, 4.5f, 3.f), HeadPart, FVector(1, 0, 0));

	// ---- Legs: thick columns with pale round scales, four big ivory claws.
	FCMVoxelGrid L(9, 7, 8);
	for (int32 Z = 0; Z < 8; ++Z)
		for (int32 Y = 0; Y < 7; ++Y)
			for (int32 X = 0; X < 7; ++X)
			{
				if (FMath::Square((X - 3.f) / 3.4f) + FMath::Square((Y - 3.f) / 3.4f) > 1.f) continue;
				L.Set(X, Y, Z, Z == 0 ? SnapSkinDark : (CMHash01(X, Y, Z, 61) < 0.22f ? SnapSkinLight : SnapSkin));
			}
	for (int32 Y = 0; Y <= 6; Y += 2) { L.Box(7, Y, 0, 7, Y, 1, Ivory); L.Set(8, Y, 0, Ivory); }
	FrontLegs.Add(AddPart(TEXT("LegFL"), L, FVector(3.f, 3.f, 8.f), ShellPart, FVector(22, -8, 6)));
	FrontLegs.Add(AddPart(TEXT("LegFR"), L, FVector(3.f, 3.f, 8.f), ShellPart, FVector(22, 8, 6)));
	BackLegs.Add(AddPart(TEXT("LegBL"), L, FVector(3.f, 3.f, 8.f), nullptr, FVector(-8, -8, 8)));
	BackLegs.Add(AddPart(TEXT("LegBR"), L, FVector(3.f, 3.f, 8.f), nullptr, FVector(-8, 8, 8)));

	// ---- Tail: long, thick, tapering, a double row of pale spikes along the top.
	FCMVoxelGrid T(15, 7, 7);
	for (int32 X = 0; X < 15; ++X)
	{
		const float R = 3.f * (1.f - X / 17.f);
		for (int32 Z = 0; Z < 7; ++Z)
			for (int32 Y = 0; Y < 7; ++Y)
			{
				if (FMath::Square((Y - 3.f) / R) + FMath::Square((Z - 2.5f) / R) > 1.f) continue;
				T.Set(X, Y, Z, Z <= 1 ? SnapBelly : SnapSkin);
			}
		if (X % 2 == 0 && X < 13)
		{
			const int32 Top = FMath::Min(6, FMath::RoundToInt(2.5f + R));
			T.Set(X, 2, Top, Ivory); T.Set(X, 4, Top, Ivory);
		}
	}
	TailPart = AddPart(TEXT("Tail"), T, FVector(0, 3.f, 2.5f), nullptr, FVector(-13, 0, 6));
	TailPart->SetRelativeRotation(FRotator(-8, 180, 0));
	HeadRest = FVector(5.f, 0.f, -1.f) * BodyVoxelSize;
	AddCrystalLights();
}

void ACMCrystalSnapper::AddCrystalLights()
{
	for (int32 I = 0; I < Crystals.Num(); ++I)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("CrystalLight%d"), I));
		L->SetupAttachment(Crystals[I]);
		L->SetRelativeLocation(FVector(0, 0, 4.f * AnimUnit));
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetLightColor(CrystalColor());
		L->SetAttenuationRadius(380.f * BossScale);
		L->SetSourceRadius(20.f * BossScale);
		L->SetCastShadows(I == 0); // only the biggest cluster casts shadows, to keep it cheap
		L->RegisterComponent();
		CrystalLights.Add(L);
	}
}

bool ACMCrystalSnapper::IsFromFront(const FCMHit& Hit) const
{
	return FVector::DotProduct(-Hit.Direction.GetSafeNormal2D(), Forward()) > 0.3f;
}

bool ACMCrystalSnapper::CanBeHurtBy(const FCMHit& Hit) const
{
	// The rage scene plays out untouched.
	return State != EState::Enrage;
}

float ACMCrystalSnapper::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	float D = Damage;
	if (IsStaggered())
	{
		// Collapsed: the punish. Sword blows and charged waves bite deep.
		D *= Hit.ChargeLevel >= 1 ? 2.2f : 1.9f;
	}
	else if (State == EState::Recover) { D *= 1.4f; }
	if (Hit.bFire) { D *= 1.15f; } // the moss burns
	return D;
}

ECMHitResult ACMCrystalSnapper::ReceiveHit(const FCMHit& Hit)
{
	// Far too heavy to be knocked about.
	FCMHit H = Hit;
	H.Knockback = 0.f;
	return Super::ReceiveHit(H);
}

void ACMCrystalSnapper::SetState(EState S)
{
	const EState Prev = State;
	State = S;
	StateTime = 0.f;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->MaxWalkSpeed = MoveSpeed;
	if (Prev == EState::BeamCharge && S != EState::BeamFire && ChargeSound) { ChargeSound->FadeOut(0.3f, 0.f); ChargeSound = nullptr; }
	switch (S)
	{
	case EState::Walk:
		NextSignature = Now() + (bPhase3Started ? FMath::FRandRange(3.5f, 5.f) : IsEnraged() ? FMath::FRandRange(4.5f, 6.f) : FMath::FRandRange(5.5f, 7.5f));
		break;
	case EState::Bite:
		bBiteHit = false;
		CMSfx::PlayAt(this, TEXT("BoarSnort"), MouthPoint(), 0.8f, 0.55f);
		break;
	case EState::Rear:
		CMSfx::PlayAt(this, TEXT("SnapperRoar"), GetActorLocation(), 0.9f, 0.85f);
		LungeDir = Forward();
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), 18, 220.f * BossScale, 12.f, 0.8f); }
		break;
	case EState::BeamCharge:
		M->StopMovementImmediately();
		ChargeMoteAcc = 0.f;
		bBeamAimLocked = false;
		UE_LOG(LogCrystal, Log, TEXT("Snapper beam charge (%s)"), bPhase3Started ? TEXT("red") : TEXT("blue"));
		CMSfx::PlayAt(this, TEXT("SnapperRoarHalf"), GetActorLocation(), 0.55f, bPhase3Started ? 0.7f : 0.8f, 0.f);
		ChargeSound = CMSfx::Loop(RootComponent, TEXT("MagicRing"), 0.8f, 6000.f);
		break;
	case EState::BeamFire:
		M->StopMovementImmediately();
		BeamYaw = BodyYaw;
		if (!bBeamAimLocked) { BeamAimDist = Hero ? FMath::Clamp(FVector::Dist2D(Hero->GetActorLocation(), GetActorLocation()), 500.f, 3200.f) : 1500.f; }
		BeamOn = 0.f;
		BeamRockTime = 0.f;
		NextBeamHurt = 0.f;
		ShardDropAcc = 0.f;
		if (ChargeSound) { ChargeSound->FadeOut(0.2f, 0.f); ChargeSound = nullptr; }
		LightFlash = 1.f;
		UE_LOG(LogCrystal, Log, TEXT("Snapper beam fires"));
		CMSfx::PlayAt(this, TEXT("ChargeRelease"), MouthPoint(), 1.f, 0.55f, 0.f);
		CMSfx::PlayAt(this, TEXT("Shockwave"), MouthPoint(), 0.9f, 0.6f, 0.f);
		CMSfx::DuckMusic(this, 0.5f, 1.f);
		if (Hero) { Hero->AddCameraShake(0.9f, 0.5f); }
		break;
	case EState::Recover:
		CMSfx::PlayAt(this, TEXT("Dizzy"), GetActorLocation(), 0.5f, 0.7f);
		break;
	default: break;
	}
}

void ACMCrystalSnapper::HurtHero(float Damage, const FVector& From, float Knockback)
{
	if (!Hero || Hero->IsDead()) return;
	FCMHit H;
	H.Damage = Damage;
	H.Source = this;
	H.Direction = (Hero->GetActorLocation() - From).GetSafeNormal2D();
	H.Knockback = Knockback;
	H.bHeavy = true;
	Hero->ReceiveHit(H);
}

void ACMCrystalSnapper::StartImpact()
{
	LightFlash = 1.f;
	SetState(EState::Impact);
	CMSfx::PlayAt(this, TEXT("SnapperSlam"), GetActorLocation(), 1.f, 1.f, 0.03f);
	CMSfx::PlayAt(this, TEXT("Shockwave"), GetActorLocation(), 0.6f);
	CMSfx::DuckMusic(this, 0.45f, 0.8f);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	const FVector Feet = FeetLocation();
	const FVector Front = Feet + LungeDir * 150.f * BossScale; // under its front feet
	if (Hero) { Hero->AddCameraShake(FMath::Clamp(1.4f - DistToHero() / 1500.f, 0.3f, 1.f), 0.5f); }
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (FX)
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const float GZ = FX->GroundZ(Front) + 2.f;
		FX->DustRing(Front, 40, 520.f * BossScale, 14.f * FMath::Sqrt(BossScale), 1.2f);
		FX->Dust(Front, 24, 260.f * BossScale, 12.f * FMath::Sqrt(BossScale), 1.4f, FVector(0, 0, 1));
		// Stone debris thrown up.
		for (int32 I = 0; I < 40; ++I)
		{
			FCMVoxelParticle P;
			P.Location = FVector(Front.X, Front.Y, GZ) + FMath::VRand() * FVector(60, 60, 10);
			P.Velocity = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0).GetSafeNormal() * FMath::FRandRange(150.f, 500.f) + FVector(0, 0, FMath::FRandRange(500.f, 1000.f));
			P.Color = Pal[FMath::RandBool() ? CMPal::Stone1 : (FMath::RandBool() ? CMPal::Dirt0 : CMPal::RockDark)];
			P.Size = FMath::FRandRange(9.f, 18.f); P.Life = FMath::FRandRange(1.f, 1.6f); P.Gravity = 1800.f; P.bBounce = true; P.SpinSpeed = 300.f;
			FX->Add(P);
		}
		// Cracks: dark voxel lines radiating from the slam, flat on the ground.
		for (int32 L = 0; L < 9; ++L)
		{
			float Yaw = LungeDir.Rotation().Yaw + L * 40.f + FMath::FRandRange(-12.f, 12.f);
			FVector P = FVector(Front.X, Front.Y, GZ);
			const int32 Steps = FMath::RandRange(12, 24);
			for (int32 K = 0; K < Steps; ++K)
			{
				Yaw += FMath::FRandRange(-18.f, 18.f);
				P += FRotator(0, Yaw, 0).Vector() * 13.f;
				FCMVoxelParticle C;
				C.Location = FVector(P.X, P.Y, FX->GroundZ(P) + 1.f);
				C.Color = Pal[CMPal::CrackDark];
				C.Size = FMath::Lerp(14.f, 7.f, (float)K / Steps);
				C.Life = 4.f; C.FadeStart = 0.75f; C.Gravity = 0.f;
				FX->Add(C);
			}
		}
	}
	// Shockwave ring and the crystal shard line(s).
	WaveCenter = Front;
	WaveAge = 0.f;
	bWaveHit = false;
	bShardHit = false;
	Shards.Reset();
	const float T0 = Now();
	// Red (after the rage scene): shard lines burst out toward the hero and to either side.
	if (bPhase3Started)
	{
		const FVector ToHero = Hero ? (Hero->GetActorLocation() - Front).GetSafeNormal2D() : LungeDir;
		for (int32 Li = -1; Li <= 1; ++Li)
		{
			const FVector Dir = ToHero.RotateAngleAxis(Li * 35.f, FVector::UpVector);
			for (int32 K = 1; K <= 12; ++K) { Shards.Add({ Front + Dir * (K * 70.f), T0 + K * 0.05f, false }); }
		}
	}
}

void ACMCrystalSnapper::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	const float S = BossScale;
	switch (State)
	{
	case EState::Sleep:
		// Stepping into the clearing (or hitting it from afar) wakes it, with a scene.
		if (IntroTime < 0.f && Hero && !Hero->IsDead() && (DistToHero() < 1150.f + 200.f * (S - 1.f) || Health < MaxHealth)) { StartIntro(); }
		break;
	case EState::Walk:
	{
		if (Hero->IsDead()) { break; }
		const FVector HL = Hero->GetActorLocation();
		const float MouthD = FVector::Dist2D(MouthGround(), HL);
		// Near its mouth: a quick snap.
		if (MouthD < 120.f * S && Now() > NextBite) { SetState(EState::Bite); break; }
		// A boulder in the way gets bitten to pieces.
		if (RockAhead(260.f * S, 80.f * S) && Now() > NextBite) { SetState(EState::Bite); break; }
		// Beside or behind it, away from the mouth, for a while: it rears and stomps.
		const float Body = GetCapsuleComponent()->GetScaledCapsuleRadius();
		const bool bFlank = DistToHero() < Body + 500.f && FVector::DotProduct(DirToHero(), Forward()) < 0.55f;
		FlankTime = bFlank ? FlankTime + DeltaSeconds : FMath::Max(0.f, FlankTime - DeltaSeconds * 2.f);
		if (FlankTime > (bPhase3Started ? 1.0f : 1.6f) && Now() > NextStomp) { FlankTime = 0.f; SetState(EState::Rear); break; }
		// The beam: its main attack, from range or close.
		if (Now() > NextSignature && DistToHero() < 2600.f) { SetState(EState::BeamCharge); break; }
		// Otherwise lumber after the hero: it turns slowly (circle it to get round its side) and only
		// ever walks the way it faces, never sideways.
		FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, TurnRate, false);
		const float Ahead = FVector::DotProduct(DirToHero(), Forward());
		const FVector Next = GetActorLocation() + Forward() * 200.f;
		const FVector Cur = GetActorLocation();
		const bool bRoom = FVector::Dist2D(ClampToArena(Next, Body), Next) <= FVector::Dist2D(ClampToArena(Cur, Body), Cur) + 1.f; // never further out of the clearing
		if (MouthD > 90.f * S && Ahead > 0.25f && bRoom) { AddMovementInput(Forward(), FMath::Clamp(Ahead, 0.35f, 1.f)); }
		break;
	}
	case EState::Bite:
	{
		// Fast: the jaw gapes for a quarter second, then snaps shut.
		FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 70.f, false);
		if (!bBiteHit && StateTime > 0.28f && StateTime < 0.42f && Hero)
		{
			// A boulder between the jaws and the hero takes the bite instead.
			if (ACMArenaRock* Rk = RockAhead(260.f * S + 100.f, 90.f * S))
			{
				if (FVector::Dist2D(Rk->GetActorLocation(), GetActorLocation()) < DistToHero() + 40.f) { bBiteHit = true; SmashRock(Rk); break; }
			}
			if (FVector::Dist2D(MouthGround(), Hero->GetActorLocation()) < 140.f * S) { bBiteHit = true; HurtHero(bPhase3Started ? 18.f : 14.f, MouthPoint(), 900.f); }
		}
		if (StateTime > 0.75f) { NextBite = Now() + FMath::FRandRange(1.1f, 1.8f); State = EState::Walk; StateTime = 0.f; }
		break;
	}
	case EState::Rear:
	{
		// Rears up on its back legs (a clear tell), then slams down: a shockwave ring to jump.
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (StateTime >= (bPhase3Started ? 0.75f : 0.95f)) { NextStomp = Now() + 5.f; StartImpact(); }
		break;
	}
	case EState::Impact:
		if (StateTime > 0.45f) { SetState(EState::Walk); NextBite = Now() + 0.6f; }
		break;
	case EState::BeamCharge:
		TickBeamCharge(DeltaSeconds);
		break;
	case EState::BeamFire:
		TickBeamFire(DeltaSeconds);
		break;
	case EState::Recover:
		M->Velocity = FVector(0, 0, M->Velocity.Z);
		if (StateTime > (bPhase3Started ? 1.6f : 2.2f)) { SetState(EState::Walk); NextBite = Now() + 0.8f; }
		break;
	case EState::Enrage:
		break; // the rage scene drives it (TickRage)
	}
}

void ACMCrystalSnapper::TickEffects(float DeltaSeconds)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	const float T = Now();

	// Shockwave: an expanding ring of glowing voxels hugging the ground. Jump over it.
	if (WaveAge >= 0.f)
	{
		WaveAge += DeltaSeconds;
		const float Radius = 120.f * BossScale + 1100.f * WaveAge;
		const float GZ = FX->GroundZ(WaveCenter) + 8.f;
		const int32 Count = FMath::Clamp(FMath::RoundToInt(Radius / 14.f), 24, 110);
		for (int32 I = 0; I < Count; ++I)
		{
			const float A = (I + FMath::FRand()) * 2.f * PI / Count;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
			FCMVoxelParticle P;
			P.Location = FVector(WaveCenter.X, WaveCenter.Y, GZ) + Dir * Radius;
			P.Velocity = Dir * 1100.f + FVector(0, 0, FMath::FRandRange(20.f, 120.f));
			P.Color = RedShift > 0.5f ? (FMath::RandBool() ? FLinearColor(1.f, 0.1f, 0.05f) : FLinearColor(1.f, 0.4f, 0.2f)) : (FMath::RandBool() ? FLinearColor(0.05f, 0.55f, 1.f) : FLinearColor(0.2f, 0.85f, 1.f));
			P.Size = FMath::FRandRange(10.f, 15.f); P.Life = 0.12f; P.FadeStart = 0.4f; P.Gravity = 0.f;
			P.Glow = 0.7f; P.GlowDecay = 2.f;
			FX->Add(P);
		}
		if (Hero && !bWaveHit && !Hero->IsDead())
		{
			const float D = FVector::Dist2D(Hero->GetActorLocation(), WaveCenter);
			const bool bAirborne = Hero->GetCharacterMovement()->IsFalling();
			if (FMath::Abs(D - Radius) < 60.f && !bAirborne) { bWaveHit = true; HurtHero(8.f, WaveCenter, 500.f); }
		}
		if (WaveAge > 1.1f) { WaveAge = -1.f; }
	}

	// Shards bursting out of the ground along the line, one after another.
	for (FCMSnapperShard& Sh : Shards)
	{
		if (Sh.bDone || T < Sh.Time) continue;
		Sh.bDone = true;
		// A boulder stops the line: it cracks, and the shards beyond it never come up.
		{
			ACMArenaRock* Hit = nullptr;
			for (const TWeakObjectPtr<ACMArenaRock>& R : Rocks) { if (R.IsValid() && R->IsIntact() && FVector::Dist2D(R->GetActorLocation(), Sh.Location) < R->Radius() + 20.f) { Hit = R.Get(); break; } }
			if (Hit)
			{
				Hit->Crack(GetActorLocation());
				for (FCMSnapperShard& Later : Shards) { if (!Later.bDone && Later.Time >= Sh.Time) { Later.bDone = true; } }
				break;
			}
		}
		const float GZ = FX->GroundZ(Sh.Location);
		for (int32 I = 0; I < 7; ++I)
		{
			FCMVoxelParticle P;
			P.Location = FVector(Sh.Location.X, Sh.Location.Y, GZ) + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(0.f, 40.f));
			P.Velocity = FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(550.f, 950.f));
			P.Color = RedShift > 0.5f ? (I % 3 == 0 ? FLinearColor(1.f, 0.5f, 0.4f) : FLinearColor(1.f, 0.1f, 0.06f)) : (I % 3 == 0 ? Pal[CMPal::SnapCrystalLight] : FLinearColor(0.12f, 0.6f, 1.f));
			P.Size = FMath::FRandRange(13.f, 24.f); P.Life = FMath::FRandRange(0.8f, 1.2f); P.Gravity = 1600.f;
			P.Glow = 1.f; P.GlowDecay = 1.5f; P.MinGlow = 0.25f; P.SpinSpeed = 200.f; P.bBounce = true;
			FX->Add(P);
		}
		FX->Dust(Sh.Location, 4, 120.f, 9.f, 0.8f, FVector(0, 0, 1));
		if (Hero && !bShardHit && FVector::Dist2D(Hero->GetActorLocation(), Sh.Location) < 95.f)
		{
			bShardHit = true;
			HurtHero(10.f, Sh.Location - LungeDir * 50.f, 600.f);
		}
	}

	// A few motes drift around the crystals all the time (the charge pulls in far more: TickBeamCharge).
	if (State != EState::Recover && State != EState::BeamCharge && FMath::FRand() < DeltaSeconds * 6.f * BossScale && Crystals.Num())
	{
		const UProceduralMeshComponent* C = Crystals[FMath::RandRange(0, Crystals.Num() - 1)];
		const float S = BossScale;
		FCMVoxelParticle P;
		P.Location = C->Bounds.Origin + FVector(FMath::FRandRange(-60.f, 60.f) * S, FMath::FRandRange(-60.f, 60.f) * S, FMath::FRandRange(0.f, 80.f) * S);
		P.Velocity = FVector(FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(20.f, 50.f));
		P.Color = bPhase3Started ? FLinearColor(1.f, 0.25f, 0.15f) : Pal[CMPal::SnapCrystalLight];
		P.Size = 7.f; P.Life = 1.4f; P.FadeStart = 0.5f; P.Gravity = 0.f; P.Glow = 0.9f; P.GlowDecay = 0.3f;
		FX->Add(P);
	}

	// Steam wisps from the shell while it recovers.
	if ((State == EState::Recover || IsStaggered()) && FMath::FRand() < DeltaSeconds * 14.f * BossScale)
	{
		FCMVoxelParticle P;
		P.Location = ShellPart->GetComponentTransform().TransformPosition(FVector(FMath::FRandRange(6.f, 22.f), FMath::FRandRange(-8.f, 8.f), 18.f) * AnimUnit);
		P.Velocity = FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(70.f, 140.f));
		P.Color = FLinearColor(0.75f, 0.78f, 0.8f);
		P.Size = FMath::FRandRange(8.f, 12.f); P.Life = 1.4f; P.FadeStart = 0.3f; P.Gravity = -40.f; P.Grow = 10.f; P.Drag = 0.5f;
		FX->Add(P);
	}
}

void ACMCrystalSnapper::StartIntro()
{
	IntroTime = 0.f;
	bRoared = false;
	bBlendBack = false;
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	bQuickIntro = GI && GI->WorldFlags.Contains(TEXT("SnapperIntroSeen"));
	if (GI) { GI->WorldFlags.Add(TEXT("SnapperIntroSeen")); }
	IntroCenter = GetActorLocation();
	if (Hero)
	{
		Hero->bCutsceneLock = true;
		Hero->bSkipCutscene = false;
		Hero->GetCharacterMovement()->StopMovementImmediately();
		IntroStartYaw = (Hero->GetActorLocation() - IntroCenter).Rotation().Yaw;
	}
	// Facing the clearing (where the hero comes from).
	// BodyYaw is only turned onto the mesh by TurnToward, so start from the way the body really
	// faces. The camera is placed toward the hero's side of the clearing, and the Snapper swings
	// round to face it before it roars.
	BodyYaw = BodyRoot->GetRelativeRotation().Yaw;
	IntroFaceYaw = Hero ? (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation().Yaw : BodyYaw;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CineCam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P);
	if (CineCam)
	{
		CineCam->GetCameraComponent()->SetFieldOfView(50.f);
		CineCam->GetCameraComponent()->bConstrainAspectRatio = false;
		TickIntro(0.f);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTargetWithBlend(CineCam, bQuickIntro ? 0.5f : 1.f, VTBlend_EaseInOut, 2.f); }
	}
	if (!bQuickIntro) { SnoreSound = CMSfx::Loop(RootComponent, TEXT("AmbSnore"), 0.9f, 3000.f); }
	if (UCMGameInstance* G = GetGameInstance<UCMGameInstance>()) { if (G->Music) { G->Music->SetAreaFade(0.f); } }
	UE_LOG(LogCrystal, Log, TEXT("Snapper intro (%s)"), bQuickIntro ? TEXT("short") : TEXT("full"));
}

void ACMCrystalSnapper::TickIntro(float DeltaSeconds)
{
	IntroTime += DeltaSeconds;
	const float T = IntroTime;
	// The full scene: 0-5 s orbit, 5-6.2 s it stirs, 6.2 s a 3.5 s roar (its name on the peak,
	// the music after it), then back to the hero.
	const float RoarAt = bQuickIntro ? 0.6f : 6.2f;
	const float RoarLen = bQuickIntro ? 1.9f : 3.5f;
	const float BackAt = RoarAt + RoarLen + (bQuickIntro ? 0.3f : 0.6f);
	const float EndAt = BackAt + (bQuickIntro ? 0.7f : 1.2f);
	if (Hero && Hero->bSkipCutscene && T > 0.4f)
	{
		Hero->bSkipCutscene = false;
		if (!bRoared) { IntroTime = RoarAt; }
		else if (!bBlendBack) { IntroTime = BackAt; }
	}
	const FVector Fwd = Forward();
	// v0.8.0: the camera keeps its framing at three times the size (K), aimed at the real head.
	const float K = 0.4f + 0.6f * BossScale;
	const FVector Head = HeadPart ? HeadPart->Bounds.Origin : GetActorLocation() + Fwd * 220.f * K + FVector(0, 0, 60.f * K);
	FVector CamLoc;
	if (!bQuickIntro && T < 5.f)
	{
		// A slow circle from behind the hero round to the Snapper's face, drifting lower and closer.
		const float P = FMath::SmoothStep(0.f, 1.f, T / 5.f);
		const float FaceYaw = IntroFaceYaw;
		const float Yaw = FMath::Lerp(IntroStartYaw + 70.f, FaceYaw + 18.f, P);
		const float Rad = FMath::Lerp(1500.f, 720.f, P) * K;
		const float H = FMath::Lerp(650.f, 170.f, P) * K;
		CamLoc = IntroCenter + FRotator(0, Yaw, 0).Vector() * Rad + FVector(0, 0, H);
	}
	else
	{
		CamLoc = IntroCenter + FRotator(0, IntroFaceYaw + 18.f, 0).Vector() * 720.f * K + FVector(0, 0, 170.f * K);
	}
	// Waking, it lifts its head and swings round, slow and heavy, to face the camera square,
	// holds a beat, then roars straight into the lens.
	if (T >= RoarAt - (bQuickIntro ? 0.5f : 1.2f) && T < RoarAt + RoarLen)
	{
		const FVector CamFlat = IntroCenter + FRotator(0, IntroFaceYaw + 18.f, 0).Vector() * 720.f * K;
		const float Want = (CamFlat - GetActorLocation()).GetSafeNormal2D().Rotation().Yaw;
		BodyYaw = FMath::FixedTurn(BodyYaw, Want, DeltaSeconds * (bQuickIntro ? 200.f : 130.f));
		BodyRoot->SetRelativeRotation(FRotator(BodyRoot->GetRelativeRotation().Pitch, BodyYaw, BodyRoot->GetRelativeRotation().Roll));
	}
	// Roar: a heavy shake for the whole roar, strongest at the peak, plus a punch-in of the lens.
	float RoarK = 0.f;
	if (bRoared && T < RoarAt + RoarLen)
	{
		const float U = (T - RoarAt) / RoarLen;
		RoarK = FMath::Clamp(FMath::Min(U / 0.18f, (1.f - U) / 0.45f), 0.f, 1.f);
		const float S = (bQuickIntro ? 24.f : 40.f) * RoarK;
		CamLoc += (CamLoc - Head).GetSafeNormal() * 110.f * K * FMath::SmoothStep(0.f, 1.f, FMath::Min(U / 0.2f, 1.f)) * (1.f - FMath::Clamp((U - 0.85f) / 0.15f, 0.f, 1.f)); // pull back to frame the reared head
		CamLoc += FVector(FMath::FRandRange(-S, S), FMath::FRandRange(-S, S), FMath::FRandRange(-S, S));
		RoarEffects(DeltaSeconds, RoarK, bQuickIntro ? 0.6f : 1.f);
	}
	if (CineCam) { CineCam->GetCameraComponent()->SetFieldOfView(50.f - 4.f * RoarK); }
	if (bRoared && !bRoarTitle && T >= RoarAt + (bQuickIntro ? 0.4f : 0.9f))
	{
		bRoarTitle = true;
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
		{
			GM->ShowTitleCard(NSLOCTEXT("CM", "BossTitle", "Giant Crystal Snapper"), bQuickIntro ? 1.9f : 2.7f, TEXT("BehemothSnapper"));
		}
	}
	if (bRoared && !bRoarMusic && T >= RoarAt + RoarLen - 0.5f)
	{
		bRoarMusic = true;
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
		{
			if (GI->Music) { GI->Music->SetAreaFade(1.f); GI->Music->Play(TEXT("Boss"), 0.4f); }
		}
	}
	if (CineCam)
	{
		CineCam->SetActorLocation(CamLoc);
		CineCam->SetActorRotation((Head - CamLoc).Rotation());
	}
	if (!bRoared && T >= RoarAt)
	{
		bRoared = true;
		if (SnoreSound) { SnoreSound->FadeOut(0.3f, 0.f); SnoreSound = nullptr; }
		bRoarTitle = bRoarMusic = false;
		CMSfx::PlayAt(this, bQuickIntro ? TEXT("SnapperRoarHalf") : TEXT("SnapperRoarBig"), GetActorLocation(), 1.f, 1.f, 0.f);
		StartRoarImpact(RoarLen, bQuickIntro ? 0.6f : 1.f);
	}
	if (!bBlendBack && T >= BackAt)
	{
		bBlendBack = true;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (Hero) { PC->SetViewTargetWithBlend(Hero, EndAt - BackAt, VTBlend_EaseInOut, 2.f); }
		}
	}
	if (T >= EndAt) { EndIntro(); }
}

void ACMCrystalSnapper::StartRoarImpact(float Len, float Strength)
{
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), FMath::RoundToInt(40 * Strength * BossScale), 600.f * Strength * BossScale, 14.f, 1.4f); }
	if (Hero)
	{
		// The hero braces and is pushed back a step by the blast.
		const FVector Away = (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		Hero->LaunchCharacter(Away * 520.f * Strength + FVector(0, 0, 60.f * Strength), true, false);
		Hero->AddCameraShake(1.6f * Strength, Len);
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		// v0.7.8: Options > Controller rumble.
		const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		PC->bForceFeedbackEnabled = !GI || GI->bRumble;
		if (PC->bForceFeedbackEnabled) { PC->PlayDynamicForceFeedback(Strength, Len, true, true, true, true); }
	}
}

void ACMCrystalSnapper::RoarEffects(float DeltaSeconds, float K, float Strength)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX || K <= 0.01f) return;
	const FVector Fwd = Forward();
	FVector Mouth = GetActorLocation() + Fwd * 300.f * BossScale + FVector(0, 0, 150.f * BossScale);
	const float SK = 0.4f + 0.6f * BossScale;
	if (HeadPart && JawPart) { Mouth = (HeadPart->Bounds.Origin + JawPart->Bounds.Origin) * 0.5f + Fwd * 50.f; }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd);
	// Lines and arcs radiate across the screen (in the plane facing the camera), like the
	// speed lines of a cartoon, rather than flying into the lens.
	FVector View = Fwd;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->PlayerCameraManager) { View = (Mouth - PC->PlayerCameraManager->GetCameraLocation()).GetSafeNormal(); } }
	const FVector SR = FVector::CrossProduct(FVector::UpVector, View).GetSafeNormal();
	const FVector SU = FVector::CrossProduct(View, SR).GetSafeNormal();
	// Cartoon motion lines: streams of small white voxels shooting out of the open mouth,
	// 14 fixed directions round the mouth so each stream reads as a streak.
	RoarLineAcc += DeltaSeconds * 420.f * K * Strength;
	while (RoarLineAcc >= 1.f)
	{
		RoarLineAcc -= 1.f;
		const int32 Line = FMath::RandRange(0, 13);
		const float A = Line / 14.f * 2.f * PI + 0.2f;
		const FVector Dir = (SR * FMath::Cos(A) + SU * FMath::Sin(A) - View * 0.15f).GetSafeNormal();
		FCMVoxelParticle P;
		P.Location = Mouth + Dir * FMath::FRandRange(120.f, 200.f) * SK;
		P.Velocity = Dir * FMath::FRandRange(1700.f, 2100.f) * SK;
		P.Color = FLinearColor(0.95f, 0.98f, 1.f);
		P.Size = FMath::FRandRange(4.f, 6.f);
		P.Life = 0.45f; P.FadeStart = 0.4f; P.Gravity = 0.f; P.Drag = 1.5f; P.Glow = 3.f; P.GlowDecay = 3.f;
		FX->Add(P);
	}
	// Shockwave arcs: an expanding ring of voxels from the mouth every ~0.35 s.
	RoarRingAcc += DeltaSeconds;
	if (RoarRingAcc >= 0.35f)
	{
		RoarRingAcc = 0.f;
		const int32 N = FMath::RoundToInt(64 * Strength);
		for (int32 I = 0; I < N; ++I)
		{
			const float A = I / (float)N * 2.f * PI;
			const FVector Dir = (SR * FMath::Cos(A) + SU * FMath::Sin(A) - View * 0.1f).GetSafeNormal();
			{
				FCMVoxelParticle P;
				P.Location = Mouth + Dir * 120.f * SK;
				P.Velocity = Dir * 1300.f * SK;
				P.Color = FLinearColor(0.8f, 0.95f, 1.f);
				P.Size = 6.f;
				P.Life = 0.6f; P.FadeStart = 0.3f; P.Gravity = 0.f; P.Drag = 2.f; P.Glow = 2.f; P.GlowDecay = 3.f;
				FX->Add(P);
			}
		}
	}
	// Dust and leaves blown outward across the clearing.
	RoarDustAcc += DeltaSeconds * 30.f * K * Strength;
	while (RoarDustAcc >= 1.f)
	{
		RoarDustAcc -= 1.f;
		const float A = FMath::FRandRange(-PI * 0.6f, PI * 0.6f);
		const FVector Dir = Fwd * FMath::Cos(A) + Side * FMath::Sin(A);
		const FVector G = GetActorLocation() + Dir * FMath::FRandRange(250.f, 900.f) * BossScale;
		FCMVoxelParticle P;
		P.Location = FVector(G.X, G.Y, FX->GroundZ(G) + 10.f);
		P.Velocity = Dir * FMath::FRandRange(700.f, 1100.f) + FVector(0, 0, FMath::FRandRange(80.f, 260.f));
		const bool bLeaf = FMath::FRand() < 0.4f;
		P.Color = bLeaf ? FLinearColor(0.3f, 0.62f, 0.2f) : FLinearColor(0.62f, 0.52f, 0.36f);
		P.Size = bLeaf ? 7.f : 12.f; P.Grow = bLeaf ? 0.f : 18.f;
		P.Life = 1.f; P.FadeStart = 0.4f; P.Gravity = bLeaf ? 150.f : 60.f; P.Drag = 1.2f; P.SpinSpeed = bLeaf ? 400.f : 0.f;
		FX->Add(P);
	}
}

void ACMCrystalSnapper::EndIntro()
{
	IntroTime = 1000.f; // done
	if (Hero) { Hero->bCutsceneLock = false; Hero->bSkipCutscene = false; }
	if (CineCam) { CineCam->Destroy(); CineCam = nullptr; }
	if (SnoreSound) { SnoreSound->Stop(); SnoreSound = nullptr; }
	SetState(EState::Walk);
	NextSignature = Now() + 4.f;
	// Behind the hero, the dead pine at the mouth of the clearing comes crashing down.
	FindArena();
	bFightOn = true;
	if (Hero) { Hero->BossDistMul = FMath::Lerp(1.f, 1.45f, FMath::Clamp((BossScale - 1.f) / 2.f, 0.f, 1.f)); } // pull the camera back for the big fight
	if (ExitTree.IsValid()) { ExitTree->Fall(); }
}

void ACMCrystalSnapper::FindArena()
{
	if (bArenaFound) return;
	bArenaFound = true;
	Home = GetActorLocation();
	HomeYaw = BodyRoot ? BodyRoot->GetRelativeRotation().Yaw : BodyYaw;
	// v0.8.0: the clearing's middle is the map's SnapperArena spot (old maps: five tiles in front of its bed).
	ArenaMid = Home + FVector(0.f, 500.f, 0.f);
	ArenaR = FVector2D(880.f, 700.f);
	if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		for (const ACMArea* A : GM->GetAreas())
		{
			if (!A || !A->OwnsPoint(Home)) continue;
			if (const FCMSpawnEntry* E = A->GetMap().FindSpawn(TEXT("SnapperArena")))
			{
				const FVector W = A->TileToWorld(E->Tile);
				ArenaMid = FVector(W.X, W.Y, Home.Z);
				// 4x the old clearing's area: an oval about 35 x 40 m, its edge a ring of trees.
				ArenaR = FVector2D(1650.f, 1900.f);
			}
		}
	}
	for (TActorIterator<ACMArenaRock> It(GetWorld()); It; ++It) { if (FVector::Dist2D(It->GetActorLocation(), ArenaMid) < FMath::Max(ArenaR.X, ArenaR.Y) + 300.f) { Rocks.Add(*It); } }
	float Best = 4000.f;
	for (TActorIterator<ACMArenaTree> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), Home);
		if (D < Best) { Best = D; ExitTree = *It; }
	}
}

ACMArenaRock* ACMCrystalSnapper::RockAhead(float Reach, float HalfWidth) const
{
	const FVector F = Forward(), L = GetActorLocation();
	ACMArenaRock* Best = nullptr;
	float BestD = Reach + 1.f;
	for (const TWeakObjectPtr<ACMArenaRock>& R : Rocks)
	{
		if (!R.IsValid() || !R->IsIntact()) continue;
		const FVector D = R->GetActorLocation() - L;
		const float Along = FVector::DotProduct(FVector(D.X, D.Y, 0.f), F);
		const float Side = FMath::Abs(F.X * D.Y - F.Y * D.X);
		if (Along < 0.f || Along > Reach + R->Radius() || Side > HalfWidth + R->Radius()) continue;
		if (Along < BestD) { BestD = Along; Best = R.Get(); }
	}
	return Best;
}

void ACMCrystalSnapper::SmashRock(ACMArenaRock* Rock)
{
	if (!Rock) return;
	Rock->Smash(GetActorLocation());
	// It reels from the blow for about a second: a window to hit it.
	GetCharacterMovement()->StopMovementImmediately();
	SetState(EState::Recover);
	StateTime = 1.45f;
	CMSfx::PlayAt(this, TEXT("Dizzy"), GetActorLocation(), 0.8f, 0.8f);
	UE_LOG(LogCrystal, Log, TEXT("Snapper smashed a rock and staggers"));
}

FVector ACMCrystalSnapper::ClampToArena(const FVector& P, float Margin) const
{
	if (!bArenaFound) return P;
	const FVector C = ArenaMid;
	const FVector2D R(FMath::Max(200.f, ArenaR.X - Margin), FMath::Max(200.f, ArenaR.Y - Margin));
	const FVector2D D((P.X - C.X) / R.X, (P.Y - C.Y) / R.Y);
	const float Len = D.Size();
	if (Len <= 1.f) return P;
	return FVector(C.X + D.X / Len * R.X, C.Y + D.Y / Len * R.Y, P.Z);
}

FVector ACMCrystalSnapper::ArenaCenter() const { return bArenaFound ? ArenaMid : GetActorLocation(); }
FVector2D ACMCrystalSnapper::ArenaRadiiForTest() const { return ArenaR; }

void ACMCrystalSnapper::ResetFight()
{
	// The hero fell: the Snapper goes back to its bed whole, the clearing is as it was.
	bAwaitReset = false;
	bFightOn = false;
	Health = MaxHealth;
	GetCharacterMovement()->StopMovementImmediately();
	SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
	BodyYaw = HomeYaw;
	if (BodyRoot) { BodyRoot->SetRelativeRotation(FRotator(0, HomeYaw, 0)); }
	State = EState::Sleep; StateTime = 0.f;
	IntroTime = -1.f;
	bRoared = bBlendBack = bRoarTitle = bRoarMusic = bEnrageRoared = false;
	EnrageRoarTime = -1.f;
	WaveAge = -1.f; Shards.Empty();
	NeckStretch = 1.f;
	// v0.8.0: beam off, gauge empty, no rage scene, crystals blue again.
	Stagger = 0.f; StaggerUntil = -1.f; FlankTime = 0.f;
	BeamOn = 0.f; BeamLen = 0.f; UpdateBeamVisual(0.f);
	if (ChargeSound) { ChargeSound->Stop(); ChargeSound = nullptr; }
	if (RageCam) { RageCam->Destroy(); RageCam = nullptr; }
	if (Hero && RageTime >= 0.f) { Hero->bCutsceneLock = false; }
	RageTime = -1.f; bRageRoared = false;
	if (Hero) { Hero->BossDistMul = 1.f; }
	if (bPhase3Started && CrystalGridsBlue.Num() == Crystals.Num())
	{
		for (int32 I = 0; I < Crystals.Num(); ++I)
		{
			const int32 Idx = Parts.IndexOfByKey(Crystals[I]);
			if (Idx == INDEX_NONE) continue;
			PartGrids[Idx] = CrystalGridsBlue[I];
			CMVoxelMesher::BuildSection(Crystals[I], 0, PartGrids[Idx], BodyVoxelSize, -PartPivots[Idx] * BodyVoxelSize, false, CrystalMaterial ? (UMaterialInterface*)CrystalMaterial : BodyMaterial);
		}
	}
	bPhase3Started = false;
	for (const TWeakObjectPtr<ACMArenaRock>& R : Rocks) { if (R.IsValid()) { R->Restore(); } }
	if (ExitTree.IsValid()) { ExitTree->Raise(); }
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { if (GI->Music) { GI->Music->SetAreaFade(1.f); GI->Music->Play(TEXT("Field"), 2.f); } }
	UE_LOG(LogCrystal, Log, TEXT("Snapper fight reset"));
}

void ACMCrystalSnapper::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	if (!bArenaFound) { FindArena(); }
	if (bFightOn && Hero && Hero->IsDead()) { bAwaitReset = true; }
	if (bAwaitReset && Hero && !Hero->IsDead()) { ResetFight(); return; }
	TickEffects(DeltaSeconds);
	UpdateSeeThrough(DeltaSeconds);
	if (IntroTime >= 0.f && IntroTime < 999.f) { TickIntro(DeltaSeconds); }
	// Below half health: a shorter, half-strength roar as it enrages.
	if (IsEnraged() && !IsPhase3() && !bEnrageRoared && IntroTime >= 999.f)
	{
		bEnrageRoared = true;
		EnrageRoarTime = 0.f;
		CMSfx::PlayAt(this, TEXT("SnapperRoarHalf"), GetActorLocation(), 0.9f, 1.05f, 0.f);
		StartRoarImpact(1.8f, 0.5f);
	}
	// v0.8.0: at 30% health, its rage scene (TickRage turns the crystals red at the roar).
	if (IsPhase3() && !bPhase3Started && RageTime < 0.f && IntroTime >= 999.f && !IsStaggered()) { StartRage(); }
	if (RageTime >= 0.f) { TickRage(DeltaSeconds); }
	UpdateBeamVisual(DeltaSeconds);
	for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints)
	{
		if (!WP) continue;
		WP->Color = FMath::Lerp(FLinearColor(0.25f, 0.85f, 1.f), FLinearColor(1.f, 0.25f, 0.15f), RedShift);
		WP->Glow = FMath::Clamp((CrystalGlow - 0.25f) / 0.7f, 0.f, 1.f);
		WP->bActive = State != EState::Sleep && State != EState::Enrage;
	}
	RedShift = FMath::FInterpConstantTo(RedShift, bPhase3Started ? 1.f : 0.f, DeltaSeconds, 1.2f);
	if (EnrageRoarTime >= 0.f)
	{
		EnrageRoarTime += DeltaSeconds;
		const float U = EnrageRoarTime / 1.8f;
		if (U >= 1.f) { EnrageRoarTime = -1.f; }
		else { RoarEffects(DeltaSeconds, FMath::Clamp(FMath::Min(U / 0.18f, (1.f - U) / 0.45f), 0.f, 1.f), 0.5f); }
	}
	// On the forest path the music fades away as the clearing comes near.
	if (State == EState::Sleep && IntroTime < 0.f && Hero)
	{
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
		{
			if (GI->Music) { GI->Music->SetAreaFade(FMath::Clamp((DistToHero() - 1300.f) / 3200.f, 0.f, 1.f)); }
		}
	}

	// Pose targets per state.
	float ShellPitch = 0.f, FrontLegPitch = 0.f, NeckPitch = 0.f, HeadPitch = 0.f, Jaw = 0.f, HeadFwd = 0.f, Glow = 0.25f;
	const float Speed = GetVelocity().Size2D();
	float Interp = 9.f;
	switch (State)
	{
	case EState::Sleep:
		NeckPitch = -18.f; HeadPitch = -6.f; Glow = 0.12f + 0.08f * FMath::Sin(AnimTime * 1.5f);
		if (IntroTime >= 0.f)
		{
			// Stirring, then rearing up to roar at the hero.
			const float RoarAt = bQuickIntro ? 0.6f : 6.2f;
			const float Stir = FMath::Clamp((IntroTime - (RoarAt - 1.2f)) / 1.2f, 0.f, 1.f);
			NeckPitch = FMath::Lerp(-18.f, 6.f, Stir); HeadPitch = FMath::Lerp(-6.f, 4.f, Stir);
			Glow = FMath::Lerp(Glow, 0.5f, Stir);
			if (bRoared)
			{
				const float RoarLen = bQuickIntro ? 1.9f : 3.5f;
				const float R = FMath::Clamp(1.f - (IntroTime - RoarAt - (RoarLen - 0.3f)) / 0.6f, 0.f, 1.f);
				const float Tremble = FMath::Sin(AnimTime * 47.f) * R;
				ShellPitch = 26.f * R; FrontLegPitch = 55.f * R; NeckPitch = 20.f * R + 2.5f * Tremble; HeadPitch = -12.f * R + 2.f * Tremble;
				Jaw = 58.f * R + 4.f * Tremble; Glow = 0.9f + 0.4f * R;
				Interp = 12.f;
			}
		}
		break;
	case EState::Walk:
		HeadPitch = FMath::Sin(AnimTime * 2.f) * 3.f; Jaw = 4.f + 4.f * FMath::Max(0.f, FMath::Sin(AnimTime * 1.3f));
		break;
	case EState::Bite:
		// Quick: gape (0-0.28 s), snap down and forward (to 0.42 s), pull back.
		if (StateTime < 0.28f) { HeadFwd = -2.f; Jaw = 46.f; NeckPitch = 6.f; Interp = 22.f; }
		else if (StateTime < 0.5f) { HeadFwd = 6.f; Jaw = 0.f; NeckPitch = -14.f; HeadPitch = -6.f; Interp = 40.f; }
		break;
	case EState::Rear:
	{
		const float Dur = bPhase3Started ? 0.75f : 0.95f;
		const float P = SnapEase(StateTime / (Dur * 0.7f));
		ShellPitch = 30.f * P; FrontLegPitch = 70.f * P; NeckPitch = 14.f * P; HeadPitch = -6.f * P; Jaw = 48.f * P;
		Glow = 0.25f + 0.5f * P;
		Interp = 12.f;
		break;
	}
	case EState::BeamCharge:
	{
		// Plants itself, head low and pulled in, jaw opening wider and wider, shaking as it fills.
		const float P = FMath::Clamp(StateTime / ChargeTime(), 0.f, 1.f);
		const float Shake = FMath::Sin(AnimTime * 40.f) * P;
		ShellPitch = -3.f * P; NeckPitch = -6.f + 10.f * P + 1.5f * Shake; HeadPitch = -4.f * P + Shake; HeadFwd = -3.f * P;
		Jaw = 10.f + 40.f * P + 3.f * Shake; Glow = 0.3f + 1.0f * P;
		Interp = 10.f;
		break;
	}
	case EState::BeamFire:
		// Jaw wide, head thrust forward, the whole body braced against the blast.
		ShellPitch = -5.f; NeckPitch = 2.f + 1.5f * FMath::Sin(AnimTime * 50.f); HeadPitch = -3.f; HeadFwd = 3.f; Jaw = 55.f;
		Glow = 1.3f; Interp = 14.f;
		break;
	case EState::Enrage:
		break; // posed in TickRage's block below
	case EState::Impact:
		ShellPitch = -9.f; FrontLegPitch = -15.f; NeckPitch = -16.f; HeadPitch = -10.f; Jaw = 0.f; HeadFwd = 2.f; Glow = 0.8f;
		Interp = 30.f;
		break;
	case EState::Recover:
		ShellPitch = -3.f; NeckPitch = -20.f; HeadPitch = -12.f; Jaw = 14.f + 10.f * FMath::Abs(FMath::Sin(AnimTime * 7.f)); Glow = 0.05f;
		Interp = 5.f;
		break;
	}
	// The rage scene: it shudders, head low, then rears and roars as the crystals turn red.
	if (State == EState::Enrage)
	{
		const float T = RageTime;
		const float Shudder = FMath::Sin(AnimTime * 38.f) * FMath::Clamp((T - 0.5f) / 0.8f, 0.f, 1.f);
		if (T < 1.6f) { NeckPitch = -18.f + 3.f * Shudder; HeadPitch = -10.f + 2.f * Shudder; Jaw = 8.f + 6.f * FMath::Abs(Shudder); ShellPitch = -4.f; Glow = 0.4f + 0.4f * FMath::Abs(Shudder); Interp = 8.f; }
		else
		{
			const float R = FMath::Clamp(1.f - (T - 4.0f) / 0.6f, 0.f, 1.f);
			const float Tremble = FMath::Sin(AnimTime * 47.f) * R;
			ShellPitch = 28.f * R; FrontLegPitch = 60.f * R; NeckPitch = 20.f * R + 2.5f * Tremble; HeadPitch = -12.f * R + 2.f * Tremble;
			Jaw = 60.f * R + 4.f * Tremble; Glow = 1.0f + 0.4f * R; Interp = 12.f;
		}
	}
	// Staggered: collapsed flat, legs splayed, head on the ground, jaw hanging, crystals dim.
	if (IsStaggered())
	{
		ShellPitch = -6.f; FrontLegPitch = -25.f; NeckPitch = -32.f; HeadPitch = -14.f; HeadFwd = 2.f;
		Jaw = 18.f + 6.f * FMath::Abs(FMath::Sin(AnimTime * 3.f)); Glow = 0.f; Interp = 7.f;
	}
	auto Pitch = [DeltaSeconds, Interp](UProceduralMeshComponent* C, float Target, float Yaw = 0.f, float Roll = 0.f)
	{
		const FRotator R = C->GetRelativeRotation();
		C->SetRelativeRotation(FRotator(FMath::FInterpTo(R.Pitch, Target, DeltaSeconds, Interp), Yaw, Roll));
	};
	Pitch(ShellPart, ShellPitch);
	Pitch(NeckPart, bBehemoth ? NeckPitch * 0.4f : NeckPitch);
	for (UProceduralMeshComponent* N : NeckChain) { Pitch(N, NeckPitch * 0.2f); } // the Behemoth's neck bends along its length
	Pitch(HeadPart, HeadPitch);
	Pitch(JawPart, -Jaw);
	if (TonguePart) { Pitch(TonguePart, Jaw * 0.3f); } // the tongue lifts a little as the jaw drops
	HeadPart->SetRelativeLocation(FMath::VInterpTo(HeadPart->GetRelativeLocation(), HeadRest + FVector(HeadFwd * AnimUnit, 0.f, 0.f), DeltaSeconds, Interp));
	// The neck stretches along its length for the strike; the head is scaled back so only the
	// neck grows, and it rides out on the end of it.
	NeckStretch = FMath::FInterpTo(NeckStretch, 1.f, DeltaSeconds, 10.f);
	{
		const float Stretch = 1.f + (NeckStretch - 1.f) * NeckReachScale;
		NeckPart->SetRelativeScale3D(FVector(Stretch, 1.f, 1.f));
		HeadPart->SetRelativeScale3D(FVector(1.f / Stretch, 1.f, 1.f));
	}

	// Walking: a heavy, stompy gait. Diagonal leg pairs lift, reach and plant;
	// the body rocks from one side to the other as the weight lands, and every footfall thuds.
	const float Gait = FMath::Min(1.f, Speed / 100.f);
	const float PrevPhase = StepPhase;
	StepPhase += DeltaSeconds * (1.6f + Speed / 60.f) * (Gait > 0.05f ? 1.f : 0.f);
	const float Sn = FMath::Sin(StepPhase);
	const float Swing = Sn * 26.f * Gait;
	if (LegRest.Num() == 0) { for (UProceduralMeshComponent* L : { FrontLegs[0], FrontLegs[1], BackLegs[0], BackLegs[1] }) { LegRest.Add(L ? L->GetRelativeLocation() : FVector::ZeroVector); } }
	{
		// A leg swinging forward is lifted off the ground; the planted ones stay down.
		const float Lift = 3.5f * AnimUnit * Gait;
		UProceduralMeshComponent* Legs[4] = { FrontLegs[0], FrontLegs[1], BackLegs[0], BackLegs[1] };
		const float Sign[4] = { 1.f, -1.f, -1.f, 1.f };
		for (int32 I = 0; I < 4; ++I)
		{
			if (!Legs[I]) continue;
			Pitch(Legs[I], (I < 2 ? FrontLegPitch : 0.f) + Swing * Sign[I]);
			const float Up = FMath::Max(0.f, Sign[I] * FMath::Cos(StepPhase)) * Lift;
			Legs[I]->SetRelativeLocation(FMath::VInterpTo(Legs[I]->GetRelativeLocation(), LegRest[I] + FVector(0, 0, Up), DeltaSeconds, 20.f));
			// The foot tips its toes down as its leg lifts, and plants flat again (Workshop walk: up to
			// 18 degrees, same phase as the lift). Reared up, the front feet hang a little.
			if (FootParts.IsValidIndex(I) && FootParts[I])
			{
				const float Tip = FMath::Max(0.f, Sign[I] * FMath::Cos(StepPhase)) * 18.f * Gait;
				Pitch(FootParts[I], -Tip - (I < 2 ? FMath::Max(0.f, FrontLegPitch) * 0.3f : 0.f));
			}
			// Behemoth: the knee bends as the leg lifts (the shin swings forward), and planted it
			// straightens under the weight.
			if (KneeParts.IsValidIndex(I) && KneeParts[I])
			{
				const float Up01 = FMath::Max(0.f, Sign[I] * FMath::Cos(StepPhase)) * Gait;
				Pitch(KneeParts[I], Up01 * 22.f + (I < 2 ? -FMath::Max(0.f, FrontLegPitch) * 0.4f : 0.f));
			}
		}
		// The claws curl as their foot lifts and spread flat as it plants.
		for (int32 C = 0; C < ClawParts.Num(); ++C)
		{
			const int32 L = ClawLeg[C];
			const float Up01 = FMath::Max(0.f, Sign[L] * FMath::Cos(StepPhase)) * Gait;
			if (ClawParts[C]) { Pitch(ClawParts[C], -Up01 * 20.f); }
		}
	}
	{
		const FRotator BR = BodyRoot->GetRelativeRotation();
		BodyRoot->SetRelativeRotation(FRotator(BR.Pitch, BR.Yaw, FMath::FInterpTo(BR.Roll, Sn * 3.f * Gait, DeltaSeconds, 10.f)));
	}
	if (Gait > 0.3f && FMath::FloorToInt(PrevPhase / PI) != FMath::FloorToInt(StepPhase / PI))
	{
		const FVector Foot = FeetLocation() + Forward() * 120.f * BossScale + FVector::CrossProduct(FVector::UpVector, Forward()) * (Sn > 0.f ? 110.f : -110.f) * BossScale;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(Foot, 10, 110.f * BossScale, 11.f * FMath::Sqrt(BossScale), 0.9f); }
		CMSfx::PlayAt(this, TEXT("SnapperStep"), Foot, 0.55f, FMath::FRandRange(0.9f, 1.05f), 0.05f);
		if (Hero && DistToHero() < 1000.f * BossScale) { Hero->AddCameraShake(0.15f + 0.05f * BossScale, 0.2f); }
	}
	if (bBehemoth)
	{
		// Five tail pieces: the sway travels down the tail, each piece a little behind the last.
		TailPart->SetRelativeRotation(FRotator(TailPitch * 0.4f, TailYaw * 0.5f + FMath::Sin(AnimTime * 1.6f) * 4.f, 0.f));
		for (int32 I = 0; I < TailChain.Num(); ++I)
		{
			if (TailChain[I]) { TailChain[I]->SetRelativeRotation(FRotator(TailPitch * 0.15f, TailYaw * 0.12f + FMath::Sin(AnimTime * 1.6f - (I + 1) * 0.6f) * (4.f + I * 1.5f), 0.f)); }
		}
	}
	else { TailPart->SetRelativeRotation(FRotator(TailPitch, TailYaw + FMath::Sin(AnimTime * 1.6f) * 10.f, 0.f)); }
	// Panting while it recovers, slow breathing while asleep.
	// Asleep, the shell rises and falls with deep, slow breaths (bigger while the camera looks).
	const float SleepBreath = (IntroTime >= 0.f && !bRoared) ? 0.05f : 0.025f;
	const float Breath = State == EState::Recover ? 0.035f * FMath::Sin(AnimTime * 9.f) : State == EState::Sleep && !bRoared ? SleepBreath * FMath::Sin(AnimTime * 1.3f) : 0.f;
	BodyRoot->SetRelativeScale3D(FVector(1.f, 1.f, 1.f + Breath));

	CrystalGlow = FMath::FInterpTo(CrystalGlow, Glow, DeltaSeconds, 6.f);
	LightFlash = FMath::Max(0.f, LightFlash - DeltaSeconds * 3.f);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(AnimTime * 2.1f);
	for (int32 I = 0; I < CrystalLights.Num(); ++I)
	{
		const float P = 0.85f + 0.15f * FMath::Sin(AnimTime * 2.1f + I * 1.7f);
		CrystalLights[I]->SetIntensity((22.f + 80.f * CrystalGlow + 220.f * LightFlash) * P * BossScale * BossScale);
		if (RedShift > 0.f) { CrystalLights[I]->SetLightColor(CrystalColor()); }
	}
	if (EyesPart)
	{
		// Shut while it sleeps; open and glowing once it stirs, brighter roaring or enraged.
		const bool bAwake = State != EState::Sleep || (IntroTime >= 0.f && IntroTime >= (bQuickIntro ? 0.1f : 5.0f));
		EyesPart->SetVisibility(bAwake);
		const bool bRoaring = (State == EState::Sleep && bRoared) || State == EState::Rear || State == EState::BeamCharge || State == EState::BeamFire || EnrageRoarTime >= 0.f || (State == EState::Enrage && bRageRoared);
		EyeGlow = FMath::FInterpTo(EyeGlow, bRoaring ? 1.f : (IsEnraged() ? 0.85f : 0.6f), DeltaSeconds, 8.f);
		if (EyeMaterial) { EyeMaterial->SetScalarParameterValue(TEXT("Flash"), EyeGlow); }
	}
	if (CrystalMaterial)
	{
		// Capped so the crystals stay cyan instead of blowing out to white (brighter while charging a beam).
		const float Cap = (State == EState::BeamCharge || State == EState::BeamFire) ? 0.95f : 0.62f;
		CrystalMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(FMath::Min(Cap, CrystalGlow * 0.7f + 0.06f * Pulse + 0.15f * LightFlash), FlashAmount));
		// Phase 3: the crystals burn red (the flash pushed up so the red covers their cyan).
		CrystalMaterial->SetVectorParameterValue(TEXT("FlashColor"), CrystalColor());
		if (RedShift > 0.f) { CrystalMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(FMath::Lerp(0.f, 0.4f, RedShift), FMath::Min(Cap, CrystalGlow * 0.7f + 0.06f * Pulse + 0.15f * LightFlash))); }
	}
}

void ACMCrystalSnapper::DeathBurst(const FCMHit& Hit)
{
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->DefeatedBosses.Add(BossFlag); }
	// Slow motion and a shake, the body flashes, then it explodes and the crystals shatter into glowing shards.
	UWorld* World = GetWorld();
	if (Hero) { Hero->AddCameraShake(1.f, 0.9f); Hero->LevelUpHoldUntil = World->GetTimeSeconds() + 7.f; Hero->OnBossBeaten(); }
	Flash(1.f, FLinearColor::White);
	WaveAge = -1.f;
	Shards.Reset();
	FTimerHandle Burst, Restore;
	TWeakObjectPtr<ACMCrystalSnapper> Self(this);
	World->GetTimerManager().SetTimer(Burst, FTimerDelegate::CreateWeakLambda(World, [Self]()
	{
		if (!Self.IsValid()) return;
		for (UPointLightComponent* L : Self->CrystalLights) { L->SetVisibility(false); } // the crystals shatter, their light goes out
		Self->BurstIntoVoxels(Self->GetActorLocation() - FVector(0, 0, 100.f), 3500, true, 1.1f, 2.f, SnapCrystal);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(Self.Get())) { FX->DustRing(Self->FeetLocation(), 36, 480.f, 15.f, 1.4f); }
	}), 0.06f, false);
	// A few seconds of slow motion while it bursts apart, then the magic ring gathers in the
	// middle of the clearing and leaves the boss chest.
	UGameplayStatics::SetGlobalTimeDilation(this, 0.25f);
	CMSfx::Play(this, TEXT("TimeSlow"), 0.8f, 1.f, 0.f);
	FVector ChestAt = GetActorLocation() + FVector(0, 500.f, 0);
	if (const ACMGameMode* GM = World->GetAuthGameMode<ACMGameMode>())
	{
		// v0.7.9: the chest spot is in the boss's own region, wherever the hero is right now.
		for (const ACMArea* Area : GM->GetAreas())
		{
			if (!Area || !Area->OwnsPoint(GetActorLocation())) continue;
			if (const FCMSpawnEntry* E = Area->GetMap().FindSpawn(TEXT("BossChest"))) { ChestAt = Area->TileToWorld(E->Tile); }
		}
	}
	World->GetTimerManager().SetTimer(Restore, FTimerDelegate::CreateWeakLambda(World, [World, ChestAt]()
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
		FTimerHandle RingT;
		World->GetTimerManager().SetTimer(RingT, FTimerDelegate::CreateWeakLambda(World, [World, ChestAt]()
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FTransform T(FRotator::ZeroRotator, ChestAt);
			if (ACMMagicRing* Ring = World->SpawnActorDeferred<ACMMagicRing>(ACMMagicRing::StaticClass(), T, nullptr, nullptr, P.SpawnCollisionHandlingOverride))
			{
				Ring->ChestId = TEXT("BossChest_Snapper");
				Ring->FinishSpawning(T);
			}
		}), 0.9f, false);
	}), 0.65f, false); // 0.65 s of game time = 2.6 s of real time at quarter speed
}

void ACMCrystalSnapper::Die(const FCMHit& Hit)
{
	Super::Die(Hit);
	CMSfx::PlayAt(this, TEXT("CrystalShatter"), GetActorLocation(), 1.f, 1.f, 0.f);
	// v0.8.0: beam out, weak points gone, the camera comes back in, no rage scene left hanging.
	BeamOn = 0.f; UpdateBeamVisual(0.f);
	if (ChargeSound) { ChargeSound->Stop(); ChargeSound = nullptr; }
	for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints) { if (WP) { WP->Destroy(); } }
	WeakPoints.Reset();
	if (Hero) { Hero->BossDistMul = 1.f; if (RageTime >= 0.f) { Hero->bCutsceneLock = false; } }
	if (RageCam) { RageCam->Destroy(); RageCam = nullptr; }
	RageTime = -1.f;
	// The broken boulders stay broken; the fallen pine splinters apart a moment later, opening the path.
	bFightOn = false;
	for (const TWeakObjectPtr<ACMArenaRock>& R : Rocks) { if (R.IsValid()) { R->Commit(); } }
	if (ExitTree.IsValid())
	{
		TWeakObjectPtr<ACMArenaTree> T = ExitTree;
		FTimerHandle TH;
		GetWorldTimerManager().SetTimer(TH, [T]() { if (T.IsValid()) { T->Splinter(); } }, 3.5f, false);
	}
	// The boss music ends with it; the meadow's music returns once the chest is opened.
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { if (GI->Music) { GI->Music->Stop(2.f); } }
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(NSLOCTEXT("CM", "BossDown", "The Giant Crystal Snapper is defeated. The old cave lies open."));
	}
}
