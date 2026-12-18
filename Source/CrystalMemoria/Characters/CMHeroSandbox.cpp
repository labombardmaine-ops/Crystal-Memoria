// Combat sandbox: one enemy (or a few) in front of the hero, endless health and MP, hitboxes drawn,
// respawn on death. For tuning feel with the Balance Editor: change a number, save the CSV, kill the
// enemy, and the one that respawns has the new number.
#include "Characters/CMHero.h"
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMSlime.h"
#include "Game/CMBalance.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Engine/World.h"

namespace
{
	UClass* SandboxClass(const FString& Name)
	{
		if (Name.Equals(TEXT("Slime"), ESearchCase::IgnoreCase)) return ACMSlime::StaticClass();
		if (Name.Equals(TEXT("Capling"), ESearchCase::IgnoreCase)) return ACMCapling::StaticClass();
		if (Name.Equals(TEXT("Reedskitter"), ESearchCase::IgnoreCase)) return ACMReedskitter::StaticClass();
		if (Name.Equals(TEXT("Shoalcrab"), ESearchCase::IgnoreCase)) return ACMShoalcrab::StaticClass();
		if (Name.Equals(TEXT("Tuskboar"), ESearchCase::IgnoreCase)) return ACMTuskboar::StaticClass();
		if (Name.Equals(TEXT("CrystalSnapper"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("Snapper"), ESearchCase::IgnoreCase)) return ACMCrystalSnapper::StaticClass();
		return nullptr;
	}
}

void ACMHero::CMSandbox(const FString& Enemy, int32 Count)
{
	UWorld* W = GetWorld(); if (!W) return;
	for (const TWeakObjectPtr<ACMEnemy>& E : SandboxEnemies) if (E.IsValid()) E->Destroy();
	SandboxEnemies.Reset(); SandboxDeadAt.Reset();
	if (Enemy.IsEmpty() || Enemy.Equals(TEXT("Off"), ESearchCase::IgnoreCase))
	{
		W->GetTimerManager().ClearTimer(SandboxTimer);
		UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
		SandboxType.Reset();
		UE_LOG(LogTemp, Log, TEXT("Sandbox: off"));
		return;
	}
	if (!SandboxClass(Enemy)) { UE_LOG(LogTemp, Warning, TEXT("Sandbox: no enemy called %s (Slime, Capling, Reedskitter, Shoalcrab, Tuskboar, CrystalSnapper)"), *Enemy); return; }
	// Clear the stage: other enemies within 40 m go.
	for (TActorIterator<ACMEnemy> It(W); It; ++It) if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 4000.f) It->Destroy();
	SandboxType = Enemy;
	Count = FMath::Clamp(Count, 1, 8);
	for (int32 i = 0; i < Count; ++i) { SandboxEnemies.Add(nullptr); SandboxDeadAt.Add(-1.f); SandboxSpawn(i); }
	W->GetTimerManager().SetTimer(SandboxTimer, FTimerDelegate::CreateUObject(this, &ACMHero::SandboxTick), 1.f / 30.f, true);
	UE_LOG(LogTemp, Log, TEXT("Sandbox: %d x %s; balance from %s"), Count, *Enemy, *FCMBalance::Path());
}

ACMEnemy* ACMHero::SandboxSpawn(int32 Index)
{
	UWorld* W = GetWorld(); UClass* Cls = SandboxClass(SandboxType);
	if (!W || !Cls || !SandboxEnemies.IsValidIndex(Index)) return nullptr;
	const FVector Fwd = FRotator(0, GetActorRotation().Yaw, 0).Vector(), Side = FVector(-Fwd.Y, Fwd.X, 0);
	const int32 N = SandboxEnemies.Num();
	const FVector Loc = GetActorLocation() + Fwd * 600.f + Side * ((Index - (N - 1) * 0.5f) * 250.f) + FVector(0, 0, 120.f);
	FActorSpawnParameters P; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ACMEnemy* E = W->SpawnActor<ACMEnemy>(Cls, Loc, (-Fwd).Rotation(), P);
	if (E) E->HomeLocation = Loc;
	SandboxEnemies[Index] = E; SandboxDeadAt[Index] = -1.f;
	return E;
}

void ACMHero::SandboxTick()
{
	UWorld* W = GetWorld(); if (!W || SandboxType.IsEmpty()) return;
	const float T = W->GetTimeSeconds();
	if (bSandboxGod) Health = MaxHealth;
	if (bSandboxResources) { MP = MaxMP; Stamina = MaxStamina; Arrows = MaxArrows; }
	for (int32 i = 0; i < SandboxEnemies.Num(); ++i)
	{
		ACMEnemy* E = SandboxEnemies[i].Get();
		if (!E || E->IsDead())
		{
			if (SandboxDeadAt[i] < 0.f) SandboxDeadAt[i] = T;
			else if (bSandboxRespawn && T - SandboxDeadAt[i] > 1.5f) SandboxSpawn(i);
			continue;
		}
		if (!bSandboxHitboxes) continue;
		const FVector Feet = E->GetActorLocation() - FVector(0, 0, E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f);
		DrawDebugCircle(W, Feet, E->ContactRadius + GetCapsuleComponent()->GetScaledCapsuleRadius(), 48, FColor::Red, false, -1.f, 0, 2.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
		DrawDebugCircle(W, Feet, E->AggroRadius, 64, FColor(255, 200, 60, 120), false, -1.f, 0, 1.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
		const UCapsuleComponent* C = E->GetCapsuleComponent();
		DrawDebugCapsule(W, C->GetComponentLocation(), C->GetScaledCapsuleHalfHeight(), C->GetScaledCapsuleRadius(), C->GetComponentQuat(), FColor::Cyan, false, -1.f, 0, 1.f);
		DrawDebugString(W, E->GetActorLocation() + FVector(0, 0, C->GetScaledCapsuleHalfHeight() + 40.f), FString::Printf(TEXT("%s  %.0f / %.0f"), *FCMBalance::RowOf(E), E->Health, E->MaxHealth), nullptr, FColor::White, 0.f, true);
	}
}

void ACMHero::CMSandboxSet(const FString& What, float Value)
{
	const bool On = Value != 0.f;
	if (What.Equals(TEXT("God"), ESearchCase::IgnoreCase)) bSandboxGod = On;
	else if (What.Equals(TEXT("Resources"), ESearchCase::IgnoreCase)) bSandboxResources = On;
	else if (What.Equals(TEXT("Hitboxes"), ESearchCase::IgnoreCase)) bSandboxHitboxes = On;
	else if (What.Equals(TEXT("Respawn"), ESearchCase::IgnoreCase)) bSandboxRespawn = On;
	else if (What.Equals(TEXT("SlowMo"), ESearchCase::IgnoreCase)) UGameplayStatics::SetGlobalTimeDilation(this, FMath::Clamp(Value, 0.05f, 2.f));
	else UE_LOG(LogTemp, Warning, TEXT("CMSandboxSet: God, Resources, Hitboxes, Respawn (0/1) or SlowMo <scale>"));
}
