#include "Characters/CMEnemy.h"
#include "Game/CMSfx.h"
#include "Characters/CMHero.h"
#include "Combat/CMPickup.h"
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
}

void ACMEnemy::BeginPlay()
{
	Super::BeginPlay();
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

	// Stunned briefly after taking a hit.
	if (Now() - LastHitTime > 0.25f)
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
	if (Hero) { Hero->AddXP(XPReward); }

	const FVector Loc = GetActorLocation();
	const int32 Gold = FMath::RandRange(GoldMin, GoldMax);
	if (Gold > 0) { ACMPickup::SpawnPickup(GetWorld(), Loc, ECMPickupType::Gold, Gold); }
	if (FMath::FRand() < HeartChance) { ACMPickup::SpawnPickup(GetWorld(), Loc + FVector(30, 30, 0), ECMPickupType::Heart, 8); }
	if (FMath::FRand() < PotionChance) { ACMPickup::SpawnPickup(GetWorld(), Loc + FVector(-30, 30, 0), ECMPickupType::Potion, 1); }
}
