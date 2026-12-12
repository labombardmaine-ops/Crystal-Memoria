#include "Characters/CMCombatCharacter.h"
#include "Effects/CMVoxelFX.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "TimerManager.h"

ACMCombatCharacter::ACMCombatCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetupAttachment(GetCapsuleComponent());

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->MaxStepHeight = 30.f;
	Move->bConstrainToPlane = false;
	Move->GravityScale = 2.f;
	Move->BrakingDecelerationWalking = 4000.f;
	Move->GroundFriction = 10.f;
}

void ACMCombatCharacter::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;

	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")))
	{
		BodyMaterial = UMaterialInstanceDynamic::Create(Base, this);
	}
	// Keep the voxel body's feet on the capsule bottom.
	BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	BuildBody();
}

UProceduralMeshComponent* ACMCombatCharacter::AddPart(FName Name, const FCMVoxelGrid& Grid, const FVector& Pivot,
	USceneComponent* Parent, const FVector& LocalOffsetVoxels)
{
	UProceduralMeshComponent* Part = NewObject<UProceduralMeshComponent>(this, Name);
	Part->SetupAttachment(Parent ? Parent : BodyRoot.Get());
	Part->SetRelativeLocation(LocalOffsetVoxels * BodyVoxelSize);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(true);
	Part->RegisterComponent();
	CMVoxelMesher::BuildSection(Part, 0, Grid, BodyVoxelSize, -Pivot * BodyVoxelSize, false, BodyMaterial);
	Parts.Add(Part);
	PartGrids.Add(Grid);
	PartPivots.Add(Pivot);
	return Part;
}

FVector ACMCombatCharacter::FeetLocation() const
{
	return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void ACMCombatCharacter::BurstIntoVoxels(const FVector& Away, int32 MaxVoxels, bool bRadial, float Power, float LifeScale, uint8 GlowColor)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();

	int32 Total = 0;
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		if (!Parts[I] || !Parts[I]->IsVisible()) continue;
		for (const uint8 V : PartGrids[I].Data) { Total += V != 0; }
	}
	const float Keep = Total > MaxVoxels ? (float)MaxVoxels / Total : 1.f;
	const FVector Center = GetActorLocation();
	FVector Push = (Center - Away).GetSafeNormal2D();
	if (Push.IsNearlyZero()) { Push = FVector::ForwardVector; }

	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		UProceduralMeshComponent* Part = Parts[I];
		if (!Part || !Part->IsVisible()) continue;
		const FCMVoxelGrid& G = PartGrids[I];
		const FTransform CT = Part->GetComponentTransform();
		const float Size = BodyVoxelSize * CT.GetScale3D().GetMax();
		for (int32 Z = 0; Z < G.SZ; ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X)
				{
					const uint8 V = G.Get(X, Y, Z);
					if (!V || (Keep < 1.f && FMath::FRand() > Keep)) continue;
					FCMVoxelParticle P;
					P.Location = CT.TransformPosition((FVector(X, Y, Z) + 0.5f - PartPivots[I]) * BodyVoxelSize);
					P.Color = Pal.IsValidIndex(V) ? Pal[V] : FLinearColor::White;
					P.Size = Size * 0.95f;
					const FVector Out = (P.Location - Center).GetSafeNormal();
					if (bRadial)
					{
						const FVector Flat = FVector(Out.X, Out.Y, 0.f).GetSafeNormal();
						P.Velocity = (Flat.IsNearlyZero() ? FMath::VRand() : Flat) * FMath::FRandRange(350.f, 1000.f) * Power
							+ FVector(0, 0, FMath::FRandRange(450.f, 1050.f) * Power) + FMath::VRand() * 120.f;
					}
					else
					{
						const FVector Dir = FRotator(FMath::FRandRange(12.f, 50.f), Push.Rotation().Yaw + FMath::FRandRange(-35.f, 35.f), 0.f).Vector();
						P.Velocity = Dir * FMath::FRandRange(380.f, 780.f) * Power + Out * 120.f;
					}
					P.Life = FMath::FRandRange(1.2f, 1.8f) * LifeScale;
					P.FadeStart = 0.55f;
					P.Gravity = 1500.f;
					P.Drag = 0.4f;
					P.Glow = 1.f;
					P.GlowDecay = 4.f;
					P.SpinSpeed = FMath::FRandRange(-600.f, 600.f);
					P.bBounce = true;
					if (GlowColor != 0 && V == GlowColor)
					{
						// Crystal shards: fly highest, keep glowing, fade last.
						P.Velocity.Z += FMath::FRandRange(500.f, 800.f) * Power;
						P.Size *= 1.25f;
						P.MinGlow = 0.6f;
						P.Life *= 1.35f;
						P.FadeStart = 0.7f;
					}
					FX->Add(P);
				}
	}
	BodyRoot->SetVisibility(false, true);
}

bool ACMCombatCharacter::IsInvulnerable() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() - LastHitTime < HitInvulnerability;
}

ECMHitResult ACMCombatCharacter::ReceiveHit(const FCMHit& Hit)
{
	if (bDead || IsInvulnerable()) return ECMHitResult::Ignored;
	if (!CanBeHurtBy(Hit))
	{
		OnBlocked(Hit);
		return ECMHitResult::Blocked;
	}

	const float Damage = FMath::Max(1.f, FMath::RoundToFloat(ModifyDamage(Hit, Hit.Damage)));
	Health = FMath::Max(0.f, Health - Damage);
	LastHitTime = GetWorld()->GetTimeSeconds();
	Flash(1.f);

	FVector Dir = Hit.Direction.GetSafeNormal2D();
	if (Dir.IsNearlyZero() && Hit.Source) { Dir = (GetActorLocation() - Hit.Source->GetActorLocation()).GetSafeNormal2D(); }
	LaunchCharacter(Dir * Hit.Knockback + FVector(0, 0, Hit.Knockback * 0.35f), true, true);

	OnHurt(Hit);
	if (Health <= 0.f)
	{
		Die(Hit);
		return ECMHitResult::Killed;
	}
	return ECMHitResult::Damaged;
}

void ACMCombatCharacter::OnBlocked(const FCMHit& Hit)
{
	Flash(0.6f, FLinearColor(0.6f, 0.8f, 1.f));
}

void ACMCombatCharacter::Heal(float Amount)
{
	if (bDead) return;
	Health = FMath::Min(MaxHealth, Health + Amount);
	Flash(0.5f, FLinearColor(0.4f, 1.f, 0.5f));
}

void ACMCombatCharacter::Die(const FCMHit& Hit)
{
	bDead = true;
	DeathTime = GetWorld()->GetTimeSeconds();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
}

void ACMCombatCharacter::Flash(float Strength, FLinearColor Color)
{
	FlashAmount = Strength;
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(TEXT("FlashColor"), Color);
	}
}

void ACMCombatCharacter::FaceYaw(float TargetYaw, float DeltaSeconds, float DegreesPerSecond, bool bSnap8)
{
	if (bSnap8) { TargetYaw = FMath::RoundToFloat(TargetYaw / 45.f) * 45.f; }
	const float Delta = FMath::FindDeltaAngleDegrees(BodyYaw, TargetYaw);
	const float StepDeg = DegreesPerSecond * DeltaSeconds;
	BodyYaw = FRotator::NormalizeAxis(BodyYaw + FMath::Clamp(Delta, -StepDeg, StepDeg));
	BodyRoot->SetRelativeRotation(FRotator(BodyRoot->GetRelativeRotation().Pitch, BodyYaw, BodyRoot->GetRelativeRotation().Roll));
}

void ACMCombatCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FlashAmount > 0.f)
	{
		FlashAmount = FMath::Max(0.f, FlashAmount - DeltaSeconds * 6.f);
		if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), FlashAmount); }
	}

	if (bDead)
	{
		// Shrink, spin and vanish.
		const float T = (GetWorld()->GetTimeSeconds() - DeathTime) / 0.5f;
		const float S = FMath::Max(0.01f, 1.f - T);
		BodyRoot->SetRelativeScale3D(FVector(S + T * 0.6f, S + T * 0.6f, S));
		BodyRoot->AddLocalRotation(FRotator(0, 900.f * DeltaSeconds, 0));
		if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Min(1.f, T * 2.f)); }
	}
}
