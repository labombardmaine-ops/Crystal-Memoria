#include "Characters/CMEnemyTypes.h"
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

using namespace CMPal;

// =============================================================================================
// Capling
// =============================================================================================

ACMCapling::ACMCapling()
{
	GetCapsuleComponent()->InitCapsuleSize(32.f, 34.f);
	MaxHealth = 12.f; ContactDamage = 4.f; MoveSpeed = 260.f; XPReward = 3; GoldMin = 1; GoldMax = 3;
	AggroRadius = 650.f;
}

void ACMCapling::BuildBody()
{
	// Stalk with face, round blue cap with pale spots.
	FCMVoxelGrid G(12, 12, 11);
	G.Box(3, 3, 0, 8, 8, 4, Stalk);
	G.Box(8, 4, 2, 8, 4, 3, Eye); G.Box(8, 7, 2, 8, 7, 3, Eye);
	G.Ellipsoid(6, 6, 6.5f, 6.f, 6.f, 4.f, CapBlue);
	G.Box(0, 0, 4, 11, 11, 4, Empty);
	G.Box(1, 1, 5, 10, 10, 5, CapBlueDark);
	G.Box(3, 3, 4, 8, 8, 4, Stalk); // keep the stalk under the rim
	G.Box(2, 3, 8, 3, 4, 9, CapSpot); G.Box(7, 7, 9, 8, 8, 9, CapSpot); G.Box(8, 2, 7, 9, 3, 8, CapSpot); G.Box(4, 8, 8, 4, 9, 8, CapSpot);
	G.Box(8, 4, 2, 8, 4, 3, Eye); G.Box(8, 7, 2, 8, 7, 3, Eye);
	AddPart(TEXT("Body"), G, FVector(6, 6, 0), nullptr, FVector::ZeroVector);
}

void ACMCapling::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (!M->IsMovingOnGround()) return;
	M->Velocity = FVector(0, 0, M->Velocity.Z);
	if (Now() < NextHop) return;

	FVector Dir;
	if (DistToHero() < AggroRadius && !Hero->IsDead()) { Dir = DirToHero(); }
	else
	{
		const FVector2D R = FMath::RandPointInCircle(WanderRadius);
		Dir = (HomeLocation + FVector(R.X, R.Y, 0) - GetActorLocation()).GetSafeNormal2D();
	}
	LaunchCharacter(Dir * MoveSpeed * 1.3f + FVector(0, 0, 520.f), true, true);
	FaceYaw(Dir.Rotation().Yaw, 1.f, 9999.f, false);
	NextHop = Now() + FMath::FRandRange(0.7f, 1.1f);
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
	// Squash before a hop, stretch in the air.
	const bool bAir = !GetCharacterMovement()->IsMovingOnGround();
	const float Until = NextHop - Now();
	float Z = 1.f;
	if (bAir) { Z = 1.15f; }
	else if (Until < 0.2f) { Z = 0.75f + Until; }
	const float XY = 1.f + (1.f - Z) * 0.6f;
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
// Thornhorn
// =============================================================================================

ACMThornhorn::ACMThornhorn()
{
	GetCapsuleComponent()->InitCapsuleSize(48.f, 60.f);
	MaxHealth = 44.f; ContactDamage = 9.f; MoveSpeed = 200.f; XPReward = 16; GoldMin = 5; GoldMax = 10;
	AggroRadius = 850.f; WanderRadius = 300.f; HeartChance = 0.3f;
	BodyVoxelSize = 8.f;
}

void ACMThornhorn::BuildBody()
{
	// Stocky four-legged brute with a heavy brow and two forward horns.
	FCMVoxelGrid Body(12, 9, 7);
	Body.Ellipsoid(6, 4.5f, 3.5f, 6.f, 4.5f, 3.5f, HornBrown);
	Body.Box(0, 0, 0, 11, 8, 1, HornBrownDark);
	Body.Box(2, 3, 6, 8, 5, 7, HornBrownDark); // mane ridge
	AddPart(TEXT("Body"), Body, FVector(6, 4.5f, 0), nullptr, FVector(0, 0, 5));

	FCMVoxelGrid H(6, 7, 6);
	H.Box(0, 0, 0, 5, 6, 4, HornBrown);
	H.Box(4, 1, 0, 5, 5, 1, HornBrownDark); // snout
	H.Set(5, 2, 1, Black); H.Set(5, 4, 1, Black);
	H.Box(5, 1, 3, 5, 1, 3, BossCrystal); H.Box(5, 5, 3, 5, 5, 3, BossCrystal); // eyes
	H.Box(0, 0, 4, 5, 6, 4, HornBrownDark); // brow
	H.Box(3, 0, 5, 5, 0, 5, Horn); H.Box(3, 6, 5, 5, 6, 5, Horn);
	FCMVoxelGrid Horns(5, 9, 3);
	Horns.Box(0, 0, 0, 4, 0, 0, Horn); Horns.Box(3, 0, 1, 4, 0, 2, Horn);
	Horns.Box(0, 8, 0, 4, 8, 0, Horn); Horns.Box(3, 8, 1, 4, 8, 2, Horn);
	HeadPart = AddPart(TEXT("Head"), H, FVector(0, 3.5f, 2), nullptr, FVector(10, 0, 9));
	AddPart(TEXT("Horns"), Horns, FVector(0, 4.5f, 0), HeadPart, FVector(4, 0, 3));

	FCMVoxelGrid Leg(3, 3, 5);
	Leg.Box(0, 0, 0, 2, 2, 4, HornBrownDark);
	Leg.Box(0, 0, 0, 2, 2, 0, Black);
	Legs.Add(AddPart(TEXT("LegFL"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(3.5f, -3, 5)));
	Legs.Add(AddPart(TEXT("LegFR"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(3.5f, 3, 5)));
	Legs.Add(AddPart(TEXT("LegBL"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(-3.5f, -3, 5)));
	Legs.Add(AddPart(TEXT("LegBR"), Leg, FVector(1.5f, 1.5f, 5), nullptr, FVector(-3.5f, 3, 5)));
}

float ACMThornhorn::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	return State == EState::Stunned ? Damage * 2.f : Damage;
}

void ACMThornhorn::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	switch (State)
	{
	case EState::Roam:
		if (DistToHero() < AggroRadius && !Hero->IsDead() && StateTime > 1.f)
		{
			State = EState::Windup; StateTime = 0.f;
			ChargeDir = DirToHero();
		}
		else if (DistToHero() < AggroRadius) { MoveToward(Hero->GetActorLocation(), 0.4f); }
		else { Wander(DeltaSeconds); }
		break;
	case EState::Windup:
		ChargeDir = DirToHero();
		FaceYaw(ChargeDir.Rotation().Yaw, DeltaSeconds, 720.f, false);
		if (StateTime > 0.85f)
		{
			State = EState::Charge; StateTime = 0.f;
			M->MaxWalkSpeed = 1250.f;
		}
		break;
	case EState::Charge:
		M->Velocity = FVector(ChargeDir * 1250.f) + FVector(0, 0, M->Velocity.Z);
		FaceYaw(ChargeDir.Rotation().Yaw, DeltaSeconds, 9999.f, false);
		// Slammed into a cliff, tree or boulder?
		if (StateTime > 0.15f && GetVelocity().Size2D() < 400.f)
		{
			State = EState::Stunned; StateTime = 0.f;
			M->MaxWalkSpeed = MoveSpeed;
			LaunchCharacter(-ChargeDir * 300.f + FVector(0, 0, 300.f), true, true);
			Flash(0.5f, FLinearColor(1.f, 1.f, 0.4f));
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation() + ChargeDir * 40.f, 26, 260.f, 10.f, 1.f, FVector(0, 0, 90.f)); }
		}
		else if (StateTime > 1.4f)
		{
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), 14, 180.f, 9.f, 0.9f); }
			State = EState::Roam; StateTime = 0.f;
			M->MaxWalkSpeed = MoveSpeed;
		}
		break;
	case EState::Stunned:
		if (StateTime > 1.6f) { State = EState::Roam; StateTime = 0.f; }
		break;
	}
}

void ACMThornhorn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	const float Speed = GetVelocity().Size2D();
	const float Rate = State == EState::Charge ? 22.f : 10.f;
	// Charging: a thick trail of dust kicked up behind the hooves.
	if (State == EState::Charge && Speed > 400.f)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation() - ChargeDir * 35.f, 3, 60.f, 9.f, 1.2f, -ChargeDir * 140.f); }
	}
	const float Amp = FMath::Min(1.f, Speed / 200.f) * 35.f;
	for (int32 I = 0; I < Legs.Num(); ++I)
	{
		float A = FMath::Sin(AnimTime * Rate + (I == 0 || I == 3 ? 0.f : PI)) * Amp;
		if (State == EState::Windup && I == 0) { A = FMath::Sin(AnimTime * 18.f) * 40.f; } // pawing
		Legs[I]->SetRelativeRotation(FRotator(A, 0, 0));
	}
	float HeadPitch = 0.f, Roll = 0.f;
	if (State == EState::Windup) { HeadPitch = -20.f; }
	else if (State == EState::Charge) { HeadPitch = -25.f; }
	else if (State == EState::Stunned) { Roll = FMath::Sin(AnimTime * 14.f) * 10.f; }
	HeadPart->SetRelativeRotation(FMath::RInterpTo(HeadPart->GetRelativeRotation(), FRotator(HeadPitch, 0, 0), DeltaSeconds, 10.f));
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, Roll));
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
	GetCapsuleComponent()->InitCapsuleSize(120.f, 100.f);
	MaxHealth = 300.f; ContactDamage = 9.f; MoveSpeed = 140.f; XPReward = 150; GoldMin = 60; GoldMax = 80;
	AggroRadius = 1000.f; ContactRadius = 110.f; HeartChance = 1.f; PotionChance = 1.f;
	BodyVoxelSize = 9.f;
	HitInvulnerability = 0.25f;
}

void ACMCrystalSnapper::BuildBody()
{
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
	if (BodyMaterial) { CrystalMaterial = UMaterialInstanceDynamic::Create(BodyMaterial->Parent.Get(), this); }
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
}

bool ACMCrystalSnapper::IsFromFront(const FCMHit& Hit) const
{
	return FVector::DotProduct(-Hit.Direction.GetSafeNormal2D(), Forward()) > 0.3f;
}

bool ACMCrystalSnapper::CanBeHurtBy(const FCMHit& Hit) const
{
	// Raised claws and the shell deflect blows from the front while it rears and lunges.
	if ((State == EState::Rear || State == EState::Lunge) && IsFromFront(Hit)) return false;
	return true;
}

float ACMCrystalSnapper::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	float D = Damage;
	if (State == EState::Rear || State == EState::Lunge) { D *= 0.5f; } // from behind: glancing blows on the shell
	if (State == EState::Recover)
	{
		D *= 1.6f;
		if (Hit.ChargeLevel >= 3) { D *= 1.4f; }
		if (Hit.bFire) { D *= 1.3f; }
	}
	if (Hit.bFire) { D *= 1.15f; } // the moss burns
	return D;
}

void ACMCrystalSnapper::SetState(EState S)
{
	State = S;
	StateTime = 0.f;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->MaxWalkSpeed = S == EState::Lunge ? 1700.f : MoveSpeed;
	switch (S)
	{
	case EState::Walk:
		NextSignature = Now() + (IsEnraged() ? FMath::FRandRange(2.5f, 3.5f) : FMath::FRandRange(3.5f, 5.f));
		break;
	case EState::Bite:
		bBiteHit = false;
		break;
	case EState::Rear:
		LungeTarget = Hero ? Hero->GetActorLocation() : GetActorLocation() + Forward() * 600.f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), 14, 220.f, 10.f, 0.8f); }
		break;
	case EState::Lunge:
	{
		LungeDir = (LungeTarget - GetActorLocation()).GetSafeNormal2D();
		if (LungeDir.IsNearlyZero()) { LungeDir = Forward(); }
		const float Dist = FMath::Clamp(FVector::Dist2D(LungeTarget, GetActorLocation()), 350.f, 680.f);
		LungeTarget = GetActorLocation() + LungeDir * Dist;
		BodyYaw = LungeDir.Rotation().Yaw;
		break;
	}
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
	Hero->ReceiveHit(H);
}

void ACMCrystalSnapper::StartImpact()
{
	SetState(EState::Impact);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	const FVector Feet = FeetLocation();
	const FVector Front = Feet + LungeDir * 230.f;
	if (Hero) { Hero->AddCameraShake(FMath::Clamp(1.4f - DistToHero() / 1500.f, 0.3f, 1.f), 0.5f); }
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (FX)
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const float GZ = FX->GroundZ(Front) + 2.f;
		FX->DustRing(Front, 30, 520.f, 14.f, 1.2f);
		FX->Dust(Front, 18, 260.f, 12.f, 1.4f, FVector(0, 0, 1));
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
	const int32 Lines = IsEnraged() ? 2 : 1;
	const float Side = FMath::RandBool() ? 30.f : -30.f;
	for (int32 Li = 0; Li < Lines; ++Li)
	{
		const FVector Dir = Li == 0 ? LungeDir : LungeDir.RotateAngleAxis(Side, FVector::UpVector);
		for (int32 K = 1; K <= 8; ++K) { Shards.Add({ Front + Dir * (K * 50.f), T0 + K * 0.06f, false }); }
	}
}

void ACMCrystalSnapper::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	switch (State)
	{
	case EState::Sleep:
		if (DistToHero() < AggroRadius * 0.75f || Health < MaxHealth)
		{
			if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
			{
				GM->ShowMessage(NSLOCTEXT("CM", "BossWake", "The Giant Crystal Snapper awakens!"));
			}
			if (Hero) { Hero->AddCameraShake(0.5f, 0.4f); }
			SetState(EState::Walk);
			NextSignature = Now() + 2.f;
		}
		break;
	case EState::Walk:
		if (Hero->IsDead()) { break; }
		if (DistToHero() > 230.f) { MoveToward(Hero->GetActorLocation(), 1.f); }
		if (DistToHero() < 330.f && Now() > NextBite) { SetState(EState::Bite); break; }
		if (Now() > NextSignature && DistToHero() < 1100.f) { SetState(EState::Rear); }
		break;
	case EState::Bite:
	{
		FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 300.f, false);
		if (!bBiteHit && StateTime > 0.42f && StateTime < 0.55f && Hero)
		{
			const FVector Mouth = GetActorLocation() + Forward() * 300.f;
			if (FVector::Dist2D(Mouth, Hero->GetActorLocation()) < 170.f) { bBiteHit = true; HurtHero(11.f, GetActorLocation(), 650.f); }
		}
		if (StateTime > 0.95f) { NextBite = Now() + FMath::FRandRange(1.6f, 2.6f); State = EState::Walk; StateTime = 0.f; }
		break;
	}
	case EState::Rear:
	{
		const float Dur = IsEnraged() ? 0.8f : 1.f;
		FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 160.f, false);
		if (Hero && StateTime < Dur * 0.8f) { LungeTarget = Hero->GetActorLocation(); }
		if (StateTime >= Dur) { SetState(EState::Lunge); }
		break;
	}
	case EState::Lunge:
	{
		M->Velocity = FVector(LungeDir * 1500.f) + FVector(0, 0, M->Velocity.Z);
		const float Left = FVector::DotProduct(LungeTarget - GetActorLocation(), LungeDir);
		const bool bBlocked = StateTime > 0.15f && GetVelocity().Size2D() < 400.f;
		if (Left <= 0.f || StateTime > 0.6f || bBlocked) { StartImpact(); }
		break;
	}
	case EState::Impact:
		if (StateTime > 0.35f) { SetState(EState::Recover); }
		break;
	case EState::Recover:
		if (StateTime > 2.5f) { SetState(EState::Walk); NextBite = Now() + 0.8f; }
		break;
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
		const float Radius = 120.f + 950.f * WaveAge;
		const float GZ = FX->GroundZ(WaveCenter) + 8.f;
		const int32 Count = FMath::Clamp(FMath::RoundToInt(Radius / 14.f), 16, 64);
		for (int32 I = 0; I < Count; ++I)
		{
			const float A = (I + FMath::FRand()) * 2.f * PI / Count;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
			FCMVoxelParticle P;
			P.Location = FVector(WaveCenter.X, WaveCenter.Y, GZ) + Dir * Radius;
			P.Velocity = Dir * 950.f + FVector(0, 0, FMath::FRandRange(20.f, 120.f));
			P.Color = FMath::RandBool() ? FLinearColor(0.05f, 0.55f, 1.f) : FLinearColor(0.2f, 0.85f, 1.f);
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
		if (WaveAge > 0.75f) { WaveAge = -1.f; }
	}

	// Shards bursting out of the ground along the line, one after another.
	for (FCMSnapperShard& Sh : Shards)
	{
		if (Sh.bDone || T < Sh.Time) continue;
		Sh.bDone = true;
		const float GZ = FX->GroundZ(Sh.Location);
		for (int32 I = 0; I < 7; ++I)
		{
			FCMVoxelParticle P;
			P.Location = FVector(Sh.Location.X, Sh.Location.Y, GZ) + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(0.f, 40.f));
			P.Velocity = FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(550.f, 950.f));
			P.Color = I % 3 == 0 ? Pal[CMPal::SnapCrystalLight] : FLinearColor(0.12f, 0.6f, 1.f);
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

	// Crystal motes swirl in toward the shell while it rears.
	if (State == EState::Rear)
	{
		for (const UProceduralMeshComponent* C : Crystals)
		{
			const FVector Target = C->GetComponentLocation() + FVector(0, 0, 60.f);
			for (int32 I = 0; I < 2; ++I)
			{
				const FVector Off = FMath::VRand() * FMath::FRandRange(180.f, 320.f);
				FCMVoxelParticle P;
				P.Location = Target + Off;
				P.Velocity = -Off / 0.35f;
				P.Color = Pal[CMPal::SnapCrystalLight];
				P.Size = FMath::FRandRange(5.f, 9.f); P.Life = 0.35f; P.FadeStart = 0.7f; P.Gravity = 0.f;
				P.Glow = 1.2f; P.GlowDecay = 0.f;
				FX->Add(P);
			}
		}
	}
	else if (State != EState::Recover && FMath::FRand() < DeltaSeconds * 6.f && Crystals.Num())
	{
		// A few motes drift around the crystals all the time.
		const UProceduralMeshComponent* C = Crystals[FMath::RandRange(0, Crystals.Num() - 1)];
		FCMVoxelParticle P;
		P.Location = C->GetComponentLocation() + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(20.f, 140.f));
		P.Velocity = FVector(FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(20.f, 50.f));
		P.Color = Pal[CMPal::SnapCrystalLight];
		P.Size = 5.f; P.Life = 1.4f; P.FadeStart = 0.5f; P.Gravity = 0.f; P.Glow = 0.9f; P.GlowDecay = 0.3f;
		FX->Add(P);
	}

	// Steam wisps from the shell while it recovers.
	if (State == EState::Recover && FMath::FRand() < DeltaSeconds * 14.f)
	{
		FCMVoxelParticle P;
		P.Location = ShellPart->GetComponentTransform().TransformPosition(FVector(FMath::FRandRange(6.f, 22.f), FMath::FRandRange(-8.f, 8.f), 18.f) * BodyVoxelSize);
		P.Velocity = FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(70.f, 140.f));
		P.Color = FLinearColor(0.75f, 0.78f, 0.8f);
		P.Size = FMath::FRandRange(8.f, 12.f); P.Life = 1.4f; P.FadeStart = 0.3f; P.Gravity = -40.f; P.Grow = 10.f; P.Drag = 0.5f;
		FX->Add(P);
	}
}

void ACMCrystalSnapper::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	TickEffects(DeltaSeconds);

	// Pose targets per state.
	float ShellPitch = 0.f, FrontLegPitch = 0.f, NeckPitch = 0.f, HeadPitch = 0.f, Jaw = 0.f, HeadFwd = 0.f, Glow = 0.25f;
	const float Speed = GetVelocity().Size2D();
	float Interp = 9.f;
	switch (State)
	{
	case EState::Sleep:
		NeckPitch = -18.f; HeadPitch = -6.f; Glow = 0.12f + 0.08f * FMath::Sin(AnimTime * 1.5f);
		break;
	case EState::Walk:
		HeadPitch = FMath::Sin(AnimTime * 2.f) * 3.f; Jaw = 4.f + 4.f * FMath::Max(0.f, FMath::Sin(AnimTime * 1.3f));
		break;
	case EState::Bite:
		if (StateTime < 0.35f) { HeadFwd = -2.f; Jaw = 42.f; NeckPitch = 8.f; }
		else if (StateTime < 0.6f) { HeadFwd = 4.f; Jaw = 0.f; NeckPitch = -4.f; Interp = 30.f; }
		break;
	case EState::Rear:
	{
		const float Dur = IsEnraged() ? 0.8f : 1.f;
		const float P = SnapEase(StateTime / (Dur * 0.7f));
		ShellPitch = 34.f * P; FrontLegPitch = 75.f * P; NeckPitch = 14.f * P; HeadPitch = -6.f * P; Jaw = 48.f * P;
		Glow = 0.25f + 0.7f * P + 0.12f * FMath::Sin(AnimTime * 30.f) * P;
		Interp = 14.f;
		break;
	}
	case EState::Lunge:
		ShellPitch = -6.f; FrontLegPitch = -30.f; NeckPitch = -6.f; Jaw = 25.f + 22.f * FMath::Abs(FMath::Sin(AnimTime * 22.f)); HeadFwd = 3.f; Glow = 0.9f;
		Interp = 22.f;
		break;
	case EState::Impact:
		ShellPitch = -9.f; FrontLegPitch = -15.f; NeckPitch = -16.f; HeadPitch = -10.f; Jaw = 0.f; HeadFwd = 2.f; Glow = 0.8f;
		Interp = 30.f;
		break;
	case EState::Recover:
		ShellPitch = -3.f; NeckPitch = -20.f; HeadPitch = -12.f; Jaw = 14.f + 10.f * FMath::Abs(FMath::Sin(AnimTime * 7.f)); Glow = 0.f;
		Interp = 5.f;
		break;
	}
	auto Pitch = [DeltaSeconds, Interp](UProceduralMeshComponent* C, float Target, float Yaw = 0.f, float Roll = 0.f)
	{
		const FRotator R = C->GetRelativeRotation();
		C->SetRelativeRotation(FRotator(FMath::FInterpTo(R.Pitch, Target, DeltaSeconds, Interp), Yaw, Roll));
	};
	Pitch(ShellPart, ShellPitch);
	Pitch(NeckPart, NeckPitch);
	Pitch(HeadPart, HeadPitch);
	Pitch(JawPart, -Jaw);
	HeadPart->SetRelativeLocation(FMath::VInterpTo(HeadPart->GetRelativeLocation(), FVector(5.f + HeadFwd, 0.f, -1.f) * BodyVoxelSize, DeltaSeconds, Interp));

	// Walking: diagonal leg pairs swing, each footfall stomps up dust.
	const float Gait = FMath::Min(1.f, Speed / 100.f);
	const float PrevPhase = StepPhase;
	StepPhase += DeltaSeconds * (2.f + Speed / 45.f) * (Gait > 0.05f ? 1.f : 0.f);
	const float Swing = FMath::Sin(StepPhase) * 22.f * Gait;
	Pitch(FrontLegs[0], FrontLegPitch + Swing);
	Pitch(FrontLegs[1], FrontLegPitch - Swing);
	Pitch(BackLegs[0], -Swing);
	Pitch(BackLegs[1], Swing);
	if (Gait > 0.3f && FMath::FloorToInt(PrevPhase / PI) != FMath::FloorToInt(StepPhase / PI))
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation() + Forward() * 120.f, 6, 110.f, 10.f, 0.8f); }
		if (Hero && DistToHero() < 900.f) { Hero->AddCameraShake(0.12f, 0.15f); }
	}
	TailPart->SetRelativeRotation(FRotator(-8.f, 180.f + FMath::Sin(AnimTime * 1.6f) * 10.f, 0.f));
	// Panting while it recovers, slow breathing while asleep.
	const float Breath = State == EState::Recover ? 0.035f * FMath::Sin(AnimTime * 9.f) : State == EState::Sleep ? 0.02f * FMath::Sin(AnimTime * 1.5f) : 0.f;
	BodyRoot->SetRelativeScale3D(FVector(1.f, 1.f, 1.f + Breath));

	CrystalGlow = FMath::FInterpTo(CrystalGlow, Glow, DeltaSeconds, 6.f);
	if (CrystalMaterial)
	{
		CrystalMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(CrystalGlow, FlashAmount));
		CrystalMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.45f, 0.88f, 1.f));
	}
}

void ACMCrystalSnapper::DeathBurst(const FCMHit& Hit)
{
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->DefeatedBosses.Add(BossFlag); }
	// Slow motion and a shake, the body flashes, then it explodes and the crystals shatter into glowing shards.
	UWorld* World = GetWorld();
	UGameplayStatics::SetGlobalTimeDilation(this, 0.3f);
	if (Hero) { Hero->AddCameraShake(1.f, 0.9f); }
	Flash(1.f, FLinearColor::White);
	WaveAge = -1.f;
	Shards.Reset();
	FTimerHandle Burst, Restore;
	TWeakObjectPtr<ACMCrystalSnapper> Self(this);
	World->GetTimerManager().SetTimer(Burst, FTimerDelegate::CreateWeakLambda(World, [Self]()
	{
		if (!Self.IsValid()) return;
		Self->BurstIntoVoxels(Self->GetActorLocation() - FVector(0, 0, 100.f), 3500, true, 1.1f, 2.f, SnapCrystal);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(Self.Get())) { FX->DustRing(Self->FeetLocation(), 36, 480.f, 15.f, 1.4f); }
	}), 0.06f, false);
	// 0.6 s of real time at 0.3 dilation.
	World->GetTimerManager().SetTimer(Restore, FTimerDelegate::CreateWeakLambda(World, [World]()
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
	}), 0.18f, false);
}

void ACMCrystalSnapper::Die(const FCMHit& Hit)
{
	Super::Die(Hit);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(NSLOCTEXT("CM", "BossDown", "The Giant Crystal Snapper is defeated. The old cave lies open."));
	}
}
