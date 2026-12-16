#include "Characters/CMWeakPoint.h"
#include "Characters/CMEnemy.h"
#include "EngineUtils.h"
#include "Engine/World.h"

ACMWeakPoint::ACMWeakPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	SetActorEnableCollision(false);
}

void ACMWeakPoint::Setup(ACMEnemy* InEnemy, int32 InIndex, USceneComponent* Part, const FVector& Offset, float InRadius)
{
	Enemy = InEnemy;
	Index = InIndex;
	Radius = InRadius;
	if (Part)
	{
		AttachToComponent(Part, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorRelativeLocation(Offset);
	}
}

bool ACMWeakPoint::IsTargetable() const
{
	const ACMEnemy* E = Enemy.Get();
	return bActive && E && !E->IsDead() && !E->IsHidden();
}

ECMHitResult ACMWeakPoint::ReceiveHit(const FCMHit& Hit)
{
	ACMEnemy* E = Enemy.Get();
	if (!E || !IsTargetable()) return ECMHitResult::Ignored;
	return E->ReceiveWeakPointHit(Index, Hit);
}

ACMWeakPoint* ACMWeakPoint::BestFor(const ACMEnemy* InEnemy, const FVector& Origin, const FVector& Dir)
{
	if (!InEnemy) return nullptr;
	ACMWeakPoint* Best = nullptr;
	float BestCos = -2.f;
	const FVector D2 = Dir.GetSafeNormal2D();
	for (TActorIterator<ACMWeakPoint> It(InEnemy->GetWorld()); It; ++It)
	{
		if (It->Enemy.Get() != InEnemy || !It->IsTargetable()) continue;
		// Flat angle, so the one most in front of the hero wins whatever its height.
		const float Cos = FVector::DotProduct((It->GetActorLocation() - Origin).GetSafeNormal2D(), D2);
		if (Cos > BestCos) { BestCos = Cos; Best = *It; }
	}
	return Best;
}

ACMWeakPoint* ACMWeakPoint::FirstOnPath(UWorld* World, const FVector& From, const FVector& To, float Extra, FVector& OutAt)
{
	if (!World) return nullptr;
	ACMWeakPoint* Best = nullptr;
	float BestT = 2.f;
	for (TActorIterator<ACMWeakPoint> It(World); It; ++It)
	{
		if (!It->IsTargetable()) continue;
		const FVector P = It->GetActorLocation();
		const FVector C = FMath::ClosestPointOnSegment(P, From, To);
		if (FVector::Dist(C, P) > It->Radius + Extra) continue;
		const float Len = FVector::Dist(From, To);
		const float T = Len > 1.f ? FVector::Dist(From, C) / Len : 0.f;
		if (T < BestT) { BestT = T; Best = *It; OutAt = C; }
	}
	return Best;
}
