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
// Mossback (mini-boss)
// =============================================================================================

ACMMossback::ACMMossback()
{
	GetCapsuleComponent()->InitCapsuleSize(110.f, 80.f);
	MaxHealth = 220.f; ContactDamage = 10.f; MoveSpeed = 150.f; XPReward = 120; GoldMin = 50; GoldMax = 70;
	AggroRadius = 900.f; HeartChance = 1.f; PotionChance = 1.f;
	BodyVoxelSize = 10.f;
	HitInvulnerability = 0.25f;
}

void ACMMossback::BuildBody()
{
	// Domed shell covered in moss, crystal set into the top.
	FCMVoxelGrid S(22, 20, 13);
	S.Ellipsoid(11, 10, 2.f, 11.f, 10.f, 11.f, Shell);
	S.Box(0, 0, 0, 21, 19, 1, ShellDark);
	for (int32 Z = 3; Z < 13; ++Z)
		for (int32 Y = 0; Y < 20; ++Y)
			for (int32 X = 0; X < 22; ++X)
			{
				if (S.Get(X, Y, Z) && !S.Get(X, Y, Z + 1))
				{
					const float N = CMHash01(X >> 1, Y >> 1, 0, 77);
					S.Set(X, Y, Z, N < 0.45f ? Moss0 : N < 0.8f ? Moss1 : Shell);
				}
			}
	ShellPart = AddPart(TEXT("Shell"), S, FVector(11, 10, 0), nullptr, FVector(0, 0, 3));

	FCMVoxelGrid C(4, 4, 5);
	C.Box(1, 1, 0, 2, 2, 4, BossCrystal);
	C.Box(0, 1, 0, 3, 2, 2, BossCrystal);
	C.Box(1, 0, 0, 2, 3, 2, BossCrystal);
	CrystalPart = AddPart(TEXT("Crystal"), C, FVector(2, 2, 0), ShellPart, FVector(0, 0, 11.5f));
	if (BodyMaterial)
	{
		CrystalMaterial = UMaterialInstanceDynamic::Create(BodyMaterial->Parent.Get(), this);
		CrystalPart->SetMaterial(0, CrystalMaterial);
	}

	FCMVoxelGrid H(7, 7, 6);
	H.Box(0, 0, 0, 6, 6, 5, Moss1);
	H.Box(0, 0, 0, 6, 6, 0, Moss0);
	H.Set(6, 1, 3, Gold); H.Set(6, 5, 3, Gold);
	H.Box(6, 2, 1, 6, 4, 1, Black);
	HeadPart = AddPart(TEXT("Head"), H, FVector(0, 3.5f, 0), nullptr, FVector(10, 0, 3));

	FCMVoxelGrid Leg(5, 5, 4);
	Leg.Box(0, 0, 0, 4, 4, 3, Moss1);
	Leg.Box(0, 0, 0, 4, 4, 0, ShellDark);
	Legs.Add(AddPart(TEXT("LegFL"), Leg, FVector(2.5f, 2.5f, 4), nullptr, FVector(6, -7, 4)));
	Legs.Add(AddPart(TEXT("LegFR"), Leg, FVector(2.5f, 2.5f, 4), nullptr, FVector(6, 7, 4)));
	Legs.Add(AddPart(TEXT("LegBL"), Leg, FVector(2.5f, 2.5f, 4), nullptr, FVector(-6, -7, 4)));
	Legs.Add(AddPart(TEXT("LegBR"), Leg, FVector(2.5f, 2.5f, 4), nullptr, FVector(-6, 7, 4)));
}

void ACMMossback::SetState(EState S)
{
	if (State == EState::Roll && S == EState::Rest)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FeetLocation(), 28, 320.f, 12.f, 1.f); }
	}
	State = S;
	StateTime = 0.f;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->MaxWalkSpeed = S == EState::Roll ? 1000.f : MoveSpeed;
	const bool bTucked = S == EState::Roll;
	HeadPart->SetVisibility(!bTucked);
	for (UProceduralMeshComponent* L : Legs) { L->SetVisibility(!bTucked); }
	if (S == EState::Roll) { RollDir = DirToHero(); NextSteer = Now() + 0.9f; }
}

float ACMMossback::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	float D = Damage;
	if (State == EState::Rest) { D *= 1.5f; }
	if (Hit.ChargeLevel >= 3) { D *= 1.5f; }
	if (Hit.bFire) { D *= 1.3f; } // dry moss burns
	return D;
}

void ACMMossback::UpdateAI(float DeltaSeconds)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	switch (State)
	{
	case EState::Sleep:
		if (DistToHero() < AggroRadius * 0.7f)
		{
			if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
			{
				GM->ShowMessage(NSLOCTEXT("CM", "BossWake", "The Mossback stirs!"));
			}
			SetState(EState::Walk);
		}
		break;
	case EState::Walk:
		MoveToward(Hero->GetActorLocation(), 1.f);
		if (StateTime > 3.f) { SetState(EState::Roll); }
		break;
	case EState::Roll:
		if (Now() > NextSteer)
		{
			RollDir = (RollDir * 0.3f + DirToHero()).GetSafeNormal2D();
			NextSteer = Now() + 0.9f;
		}
		M->Velocity = FVector(RollDir * 1000.f) + FVector(0, 0, M->Velocity.Z);
		// Bounce off walls.
		if (StateTime > 0.2f && GetVelocity().Size2D() < 300.f) { RollDir = -RollDir; }
		if (StateTime > 3.2f) { SetState(EState::Rest); }
		break;
	case EState::Rest:
		if (StateTime > 2.8f) { SetState(EState::Walk); }
		break;
	}
}

void ACMMossback::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead) return;
	if (State == EState::Roll)
	{
		ShellPart->AddLocalRotation(FRotator(0, 720.f * DeltaSeconds, 0));
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(FeetLocation() - RollDir * 80.f, 2, 70.f, 10.f, 1.f, -RollDir * 100.f); }
	}
	else
	{
		ShellPart->SetRelativeRotation(FMath::RInterpTo(ShellPart->GetRelativeRotation(), FRotator::ZeroRotator, DeltaSeconds, 8.f));
		const float Speed = GetVelocity().Size2D();
		for (int32 I = 0; I < Legs.Num(); ++I)
		{
			Legs[I]->SetRelativeRotation(FRotator(FMath::Sin(AnimTime * 6.f + (I == 0 || I == 3 ? 0.f : PI)) * 25.f * FMath::Min(1.f, Speed / 100.f), 0, 0));
		}
	}
	if (CrystalMaterial)
	{
		const float Glow = State == EState::Rest ? 0.6f + 0.4f * FMath::Sin(AnimTime * 8.f) : 0.1f;
		CrystalMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(Glow, FlashAmount));
		CrystalMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.8f, 0.5f, 1.f));
	}
	BodyRoot->SetRelativeScale3D(FVector(1.f, 1.f, State == EState::Sleep ? 0.92f + 0.03f * FMath::Sin(AnimTime * 1.5f) : 1.f));
}

void ACMMossback::DeathBurst(const FCMHit& Hit)
{
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->DefeatedBosses.Add(TEXT("Mossback")); }
	// Slow motion and a shake, the shell flashes, then the whole body explodes outward.
	UWorld* World = GetWorld();
	UGameplayStatics::SetGlobalTimeDilation(this, 0.3f);
	if (Hero) { Hero->AddCameraShake(1.f, 0.9f); }
	Flash(1.f, FLinearColor::White);
	FTimerHandle Burst, Restore;
	TWeakObjectPtr<ACMMossback> Self(this);
	World->GetTimerManager().SetTimer(Burst, FTimerDelegate::CreateWeakLambda(World, [Self]()
	{
		if (!Self.IsValid()) return;
		Self->BurstIntoVoxels(Self->GetActorLocation() - FVector(0, 0, 100.f), 3000, true, 1.f, 2.f, BossCrystal);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(Self.Get())) { FX->DustRing(Self->FeetLocation(), 32, 420.f, 14.f, 1.3f); }
	}), 0.06f, false);
	// 0.6 s of real time at 0.3 dilation.
	World->GetTimerManager().SetTimer(Restore, FTimerDelegate::CreateWeakLambda(World, [World]()
	{
		UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
	}), 0.18f, false);
}

void ACMMossback::Die(const FCMHit& Hit)
{
	Super::Die(Hit);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(NSLOCTEXT("CM", "BossDown", "The Mossback is defeated. The old cave lies open."));
	}
}
