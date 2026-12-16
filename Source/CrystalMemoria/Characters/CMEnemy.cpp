#include "Characters/CMEnemy.h"
#include "Game/CMSfx.h"
#include "Characters/CMHero.h"
#include "Characters/CMPuppy.h"
#include "Combat/CMPickup.h"
#include "Game/CMGameMode.h"
#include "World/CMArea.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

ACMEnemy::ACMEnemy()
{
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	HitInvulnerability = 0.15f;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	SpringRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SpringRoot"));
	SpringRoot->SetupAttachment(GetCapsuleComponent());
	BodyRoot->SetupAttachment(SpringRoot);
}

void ACMEnemy::SpringKick(float Stretch, FVector2D InLean)
{
	SqV += Stretch;
	LeanV += InLean;
}

ECMHitResult ACMEnemy::ReceiveHit(const FCMHit& Hit)
{
	const ECMHitResult R = Super::ReceiveHit(Hit);
	if (R == ECMHitResult::Damaged || R == ECMHitResult::Blocked)
	{
		// Squash on the blow and rock back away from it.
		const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Hit.Direction.GetSafeNormal2D());
		const float K = R == ECMHitResult::Damaged ? 1.f : 0.5f;
		SpringKick(-4.5f * K, FVector2D(-Local.X, Local.Y) * 260.f * K);
	}
	if (StaggerMax > 0.f && R == ECMHitResult::Damaged && !IsStaggered())
	{
		const float Build = Hit.Damage * (1.f + 0.6f * Hit.ChargeLevel) * (Hit.bHeavy ? 1.5f : 1.f);
		Stagger += Build;
		LastStaggerHit = Now();
		if (Stagger >= StaggerMax)
		{
			Stagger = 0.f;
			StaggerUntil = Now() + StaggerTime;
			OnStaggered();
		}
	}
	return R;
}

void ACMEnemy::OnStaggered()
{
	SpringKick(-7.f, FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 320.f);
	GetCharacterMovement()->StopMovementImmediately();
}

void ACMEnemy::TickSpring(float Dt)
{
	if (!SpringRoot || Dt <= 0.f) return;
	Dt = FMath::Min(Dt, 1.f / 30.f);
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Vel = GetVelocity();
	const bool bFalling = Move && Move->IsFalling();
	// Landing squash and take-off stretch.
	if (bWasFalling && !bFalling) { SpringKick(-FMath::Clamp(-LastVel.Z / 600.f, 0.3f, 1.4f) * 4.f); }
	if (!bWasFalling && bFalling && Vel.Z > 50.f) { SpringKick(3.f); }
	bWasFalling = bFalling;
	// A little bounce in every step while walking.
	const float Speed = Vel.Size2D();
	if (!bFalling && Speed > 30.f)
	{
		const float Prev = StepPhase;
		StepPhase += Dt * (2.2f + Speed / 140.f);
		if (FMath::FloorToInt(StepPhase) != FMath::FloorToInt(Prev)) { SpringKick(0.9f * FMath::Clamp(Speed / 300.f, 0.3f, 1.f)); }
	}
	// Lean into acceleration (rocks back on a sudden start, forward on a stop).
	const FVector Acc = (Vel - LastVel) / Dt;
	LastVel = Vel;
	const FVector LA = GetActorTransform().InverseTransformVectorNoScale(FVector(Acc.X, Acc.Y, 0.f));
	const FVector2D LeanTarget(FMath::Clamp(-LA.X * 0.004f, -7.f, 7.f), FMath::Clamp(LA.Y * 0.004f, -7.f, 7.f));
	// Underdamped springs: they overshoot and wobble back to rest.
	SqV += (-210.f * Sq - 7.5f * SqV) * Dt;
	Sq = FMath::Clamp(Sq + SqV * Dt, -0.35f, 0.35f);
	LeanV += (-160.f * (Lean - LeanTarget) - 9.f * LeanV) * Dt;
	Lean += LeanV * Dt;
	Lean.X = FMath::Clamp(Lean.X, -14.f, 14.f); Lean.Y = FMath::Clamp(Lean.Y, -14.f, 14.f);
	const float Z = 1.f + Sq * 0.6f * SpringAmount;
	const float XY = 1.f / FMath::Sqrt(FMath::Max(Z, 0.3f));
	SpringRoot->SetRelativeScale3D(FVector(XY, XY, Z));
	// Lean is in actor space; BodyRoot carries the body's own facing, so this tilts around the feet.
	SpringRoot->SetRelativeRotation(FRotator(Lean.X * SpringAmount, 0.f, Lean.Y * SpringAmount));
}

void ACMEnemy::BeginPlay()
{
	Super::BeginPlay();
	// The spring pivots at the feet: SpringRoot sits there and BodyRoot rides on it.
	if (SpringRoot && BodyRoot)
	{
		SpringRoot->SetRelativeLocation(BodyRoot->GetRelativeLocation());
		BodyRoot->SetRelativeLocation(FVector::ZeroVector);
	}
	if (HomeLocation.IsZero()) { HomeLocation = GetActorLocation(); }
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	BodyYaw = GetActorRotation().Yaw;
	SetActorRotation(FRotator::ZeroRotator);
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	NextWanderTime = Now() + FMath::FRandRange(0.5f, 2.f);
	AnimTime = FMath::FRandRange(0.f, 10.f);
}

float ACMEnemy::Now() const { return GetWorld()->GetTimeSeconds(); }

float ACMEnemy::DistToHero() const
{
	return Hero ? FVector::Dist2D(Hero->GetActorLocation(), GetActorLocation()) : BIG_NUMBER;
}

FVector ACMEnemy::DirToHero() const
{
	return Hero ? (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : FVector::ForwardVector;
}

void ACMEnemy::MoveToward(const FVector& Target, float SpeedScale)
{
	const FVector Dir = (Target - GetActorLocation()).GetSafeNormal2D();
	if (!Dir.IsNearlyZero())
	{
		AddMovementInput(Dir, SpeedScale);
	}
}

void ACMEnemy::Wander(float DeltaSeconds)
{
	if (Now() >= NextWanderTime)
	{
		const FVector2D R = FMath::RandPointInCircle(WanderRadius);
		WanderTarget = HomeLocation + FVector(R.X, R.Y, 0);
		NextWanderTime = Now() + FMath::FRandRange(2.f, 4.f);
	}
	if (FVector::Dist2D(WanderTarget, GetActorLocation()) > 40.f)
	{
		MoveToward(WanderTarget, 0.5f);
	}
}

void ACMEnemy::UpdateAI(float DeltaSeconds)
{
	if (DistToHero() < AggroRadius && !Hero->IsDead())
	{
		MoveToward(Hero->GetActorLocation());
	}
	else
	{
		Wander(DeltaSeconds);
	}
}

void ACMEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead)
	{
		if (Now() - DeathTime > 0.55f) { Destroy(); }
		return;
	}
	if (!Hero) { Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)); }
	if (!Hero) return;

	AnimTime += DeltaSeconds;
	StateTime += DeltaSeconds;
	TickSpring(DeltaSeconds);

	// The stagger gauge drains once the hero stops landing hits.
	if (Stagger > 0.f && Now() - LastStaggerHit > StaggerDecayDelay)
	{
		Stagger = FMath::Max(0.f, Stagger - StaggerMax * StaggerDecay * DeltaSeconds);
	}
	// Staggered: reel in place, wobbling, until it wears off.
	if (IsStaggered())
	{
		if (FMath::Fmod(AnimTime, 0.45f) < DeltaSeconds) { SpringKick(-1.6f, FVector2D(FMath::Sin(AnimTime * 7.f), FMath::Cos(AnimTime * 5.f)) * 90.f); }
	}
	// Stunned briefly after taking a hit.
	else if (Now() - LastHitTime > 0.25f)
	{
		UpdateAI(DeltaSeconds);
	}

	const FVector Vel = GetVelocity();
	if (Vel.Size2D() > 20.f) { FaceYaw(Vel.Rotation().Yaw, DeltaSeconds, 540.f, false); }

	// Contact damage.
	if (IsContactDangerous() && !Hero->IsDead())
	{
		const FVector Delta = Hero->GetActorLocation() - GetActorLocation();
		const float Reach = ContactRadius + Hero->GetCapsuleComponent()->GetScaledCapsuleRadius();
		if (Delta.Size2D() < Reach && FMath::Abs(Delta.Z) < 150.f)
		{
			FCMHit Hit;
			Hit.Damage = CurrentContactDamage();
			Hit.Source = this;
			Hit.Direction = Delta.GetSafeNormal2D();
			Hit.Knockback = 700.f;
			Hero->ReceiveHit(Hit);
		}
	}
}

void ACMEnemy::DeathBurst(const FCMHit& Hit)
{
	const FVector Away = Hero ? Hero->GetActorLocation() : GetActorLocation() - Hit.Direction * 100.f;
	BurstIntoVoxels(Away, 600, false, 1.f, 1.f);
}

void ACMEnemy::Die(const FCMHit& Hit)
{
	Super::Die(Hit);
	DeathBurst(Hit);
	CMSfx::PlayAt(this, TEXT("EnemyDeath"), GetActorLocation(), 0.8f);
	if (Hero)
	{
		Hero->AddXP(XPReward);
		// v0.8.0 (Matt): the puppy learns from his fights too, half as much (it was there, hiding).
		if (ACMPuppy* Pup = ACMPuppy::Get(GetWorld()); Pup && !Pup->IsAway()) { Pup->GainXP(Hero, (XPReward + 1) / 2, TEXT("a fight he won")); }
	}

	const FVector Loc = GetActorLocation();
	const int32 Gold = FMath::RandRange(GoldMin, GoldMax);
	if (Gold > 0) { ACMPickup::SpawnPickup(GetWorld(), Loc, ECMPickupType::Gold, Gold); }
	if (FMath::FRand() < HeartChance) { ACMPickup::SpawnPickup(GetWorld(), Loc + FVector(30, 30, 0), ECMPickupType::Heart, 8); }
	if (FMath::FRand() < PotionChance) { ACMPickup::SpawnPickup(GetWorld(), Loc + FVector(-30, 30, 0), ECMPickupType::Potion, 1); }
	// v0.8.0: now and then a bone for the puppy, from the meadow's monsters.
	if (const ACMGameMode* GMB = GetWorld()->GetAuthGameMode<ACMGameMode>(); GMB && GMB->GetArea() && GMB->GetArea()->MapName == TEXT("Meadow") && FMath::FRand() < 0.1f)
	{
		ACMPickup::SpawnPickup(GetWorld(), Loc + FVector(30, -30, 0), ECMPickupType::Bone, 1);
	}
}
