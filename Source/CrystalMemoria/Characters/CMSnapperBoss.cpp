// v0.8.0: the Giant Crystal Snapper rework (Matt's design). Its crystal weak points, the crystal
// beam (charge, blast, sweep), its stagger collapse and its rage scene at 30% health. The rest of
// the Snapper (body, walk, bite, stomp, wake-up scene, death) is in CMEnemyTypes.cpp.
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMWeakPoint.h"
#include "Characters/CMHero.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Effects/CMVoxelFX.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Game/CMGameMode.h"
#include "Game/CMSfx.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Voxel/CMVoxelMesher.h"
#include "World/CMArena.h"
#include "CrystalMemoria.h"

namespace
{
	float BossEase(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	/** How far the beam reaches (cm). */
	constexpr float BeamMaxLen = 3800.f;
}

FName ACMCrystalSnapper::StateNameForTest() const
{
	if (IsStaggered()) return TEXT("Staggered");
	switch (State)
	{
	case EState::Sleep: return TEXT("Sleep");
	case EState::Walk: return TEXT("Walk");
	case EState::Bite: return TEXT("Bite");
	case EState::Rear: return TEXT("Rear");
	case EState::Impact: return TEXT("Impact");
	case EState::Recover: return TEXT("Recover");
	case EState::BeamCharge: return TEXT("BeamCharge");
	case EState::BeamFire: return TEXT("BeamFire");
	case EState::Enrage: return TEXT("Enrage");
	}
	return NAME_None;
}

FVector ACMCrystalSnapper::MouthPoint() const
{
	if (HeadPart && JawPart) { return (HeadPart->Bounds.Origin + JawPart->Bounds.Origin) * 0.5f + Forward() * 25.f * BossScale; }
	return GetActorLocation() + Forward() * 300.f * BossScale + FVector(0, 0, 100.f * BossScale);
}

FVector ACMCrystalSnapper::MouthGround() const
{
	const FVector M = MouthPoint();
	return FVector(M.X, M.Y, FeetLocation().Z);
}

float ACMCrystalSnapper::ChargeTime() const
{
	return bPhase3Started ? 2.0f : IsEnraged() ? 2.4f : 2.8f;
}

void ACMCrystalSnapper::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints) { if (WP) { WP->Destroy(); } }
	WeakPoints.Reset();
	if (RageCam) { RageCam->Destroy(); RageCam = nullptr; }
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------
// Weak points: one per crystal cluster.
// ---------------------------------------------------------------------------------------------

void ACMCrystalSnapper::SpawnWeakPoints()
{
	if (WeakPoints.Num() || !GetWorld()) return;
	struct FSpot { USceneComponent* Part; FVector Local; float Radius; };
	TArray<FSpot> Spots;
	const float VS = BodyVoxelSize;
	auto VoxelsOf = [this](UProceduralMeshComponent* C, TArray<FVector>& Out, FVector& Pivot) -> bool
	{
		const int32 Idx = Parts.IndexOfByKey(C);
		if (Idx == INDEX_NONE) return false;
		const FCMVoxelGrid& G = PartGrids[Idx];
		Pivot = PartPivots[Idx];
		for (int32 Z = 0; Z < G.SZ; ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X) { if (G.Get(X, Y, Z)) { Out.Add(FVector(X + 0.5f, Y + 0.5f, Z + 0.5f)); } }
		return Out.Num() > 0;
	};
	auto Spread = [](const TArray<FVector>& V, const FVector& C) { double Sum = 0.0; for (const FVector& P : V) { Sum += FVector::DistSquared2D(P, C); } return V.Num() ? (float)FMath::Sqrt(Sum / V.Num()) : 1.f; };
	if (Crystals.Num() >= 2)
	{
		// The classic body: each cluster is its own part.
		for (UProceduralMeshComponent* C : Crystals)
		{
			TArray<FVector> V; FVector Pivot;
			if (!C || !VoxelsOf(C, V, Pivot)) continue;
			FVector Mid = FVector::ZeroVector; for (const FVector& P : V) { Mid += P; } Mid /= V.Num();
			Spots.Add({ C, (Mid - Pivot) * VS, FMath::Clamp(Spread(V, Mid) * VS, 40.f * BossScale, 110.f * BossScale) });
		}
	}
	else if (Crystals.Num() == 1 && Crystals[0])
	{
		// The Behemoth: every cluster on one part. Split its voxels into four groups (k-means on the
		// shell's surface, height counting half), one weak point at the middle of each.
		TArray<FVector> V; FVector Pivot;
		if (VoxelsOf(Crystals[0].Get(), V, Pivot))
		{
			constexpr int32 K = 4;
			auto D2 = [](const FVector& A, const FVector& B) { return FMath::Square(A.X - B.X) + FMath::Square(A.Y - B.Y) + 0.25f * FMath::Square(A.Z - B.Z); };
			TArray<FVector> C; C.Add(V[0]);
			// Spread the starting points: each next one the voxel farthest from those chosen.
			while (C.Num() < K)
			{
				int32 Far = 0; float FarD = -1.f;
				for (int32 I = 0; I < V.Num(); I += 7)
				{
					float Dm = TNumericLimits<float>::Max();
					for (const FVector& Cc : C) { Dm = FMath::Min(Dm, D2(V[I], Cc)); }
					if (Dm > FarD) { FarD = Dm; Far = I; }
				}
				C.Add(V[Far]);
			}
			TArray<int32> Of; Of.SetNumZeroed(V.Num());
			for (int32 It = 0; It < 12; ++It)
			{
				for (int32 I = 0; I < V.Num(); ++I)
				{
					int32 Best = 0; float BestD = TNumericLimits<float>::Max();
					for (int32 J = 0; J < K; ++J) { const float D = D2(V[I], C[J]); if (D < BestD) { BestD = D; Best = J; } }
					Of[I] = Best;
				}
				TArray<FVector> Sum; Sum.SetNumZeroed(K); TArray<int32> N; N.SetNumZeroed(K);
				for (int32 I = 0; I < V.Num(); ++I) { Sum[Of[I]] += V[I]; N[Of[I]]++; }
				for (int32 J = 0; J < K; ++J) { if (N[J]) { C[J] = Sum[J] / N[J]; } }
			}
			for (int32 J = 0; J < K; ++J)
			{
				TArray<FVector> Mine; for (int32 I = 0; I < V.Num(); ++I) { if (Of[I] == J) { Mine.Add(V[I]); } }
				if (Mine.Num() < 40) continue; // a stray speck, not a cluster
				Spots.Add({ Crystals[0].Get(), (C[J] - Pivot) * VS, FMath::Clamp(Spread(Mine, C[J]) * VS, 40.f * BossScale, 110.f * BossScale) });
			}
		}
	}
	FActorSpawnParameters P;
	P.Owner = this;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		if (ACMWeakPoint* WP = GetWorld()->SpawnActor<ACMWeakPoint>(ACMWeakPoint::StaticClass(), FTransform::Identity, P))
		{
			WP->Setup(this, I, Spots[I].Part, Spots[I].Local, Spots[I].Radius);
			WP->bActive = false; // from the moment it wakes
			WeakPoints.Add(WP);
		}
	}
	UE_LOG(LogCrystal, Log, TEXT("Snapper: %d crystal weak points (scale %.1f)"), WeakPoints.Num(), BossScale);
}

void ACMCrystalSnapper::AddStagger(float Amount)
{
	if (StaggerMax <= 0.f || IsStaggered() || bDead || State == EState::Enrage) return;
	Stagger += Amount;
	LastStaggerHit = Now();
	if (Stagger >= StaggerMax)
	{
		Stagger = 0.f;
		StaggerUntil = Now() + StaggerTime;
		OnStaggered();
	}
}

ECMHitResult ACMCrystalSnapper::ReceiveWeakPointHit(int32 Index, const FCMHit& Hit)
{
	const bool bCharged = CrystalsCharged();
	FCMHit H = Hit;
	if (bCharged) { H.Damage *= 1.5f; } // a lit crystal takes a real hit
	const ECMHitResult R = ReceiveHit(H);
	if (R != ECMHitResult::Damaged) return R;
	// On top of what the hit itself adds: crystal hits fill the gauge fast, twice as fast while lit.
	AddStagger(Hit.Damage * (bCharged ? 3.f : 1.4f));
	const ACMWeakPoint* WP = WeakPoints.IsValidIndex(Index) ? WeakPoints[Index].Get() : nullptr;
	const FVector At = WP ? WP->GetActorLocation() : GetActorLocation();
	CMSfx::PlayAt(this, TEXT("CrystalShatter"), At, bCharged ? 0.5f : 0.3f, 1.6f);
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		for (int32 I = 0; I < (bCharged ? 26 : 12); ++I)
		{
			FCMVoxelParticle P;
			P.Location = At + FMath::VRand() * 20.f * BossScale;
			P.Velocity = FMath::VRand() * FMath::FRandRange(250.f, 650.f) + FVector(0, 0, 300.f);
			P.Color = BeamColor();
			P.Size = FMath::FRandRange(6.f, 12.f); P.Life = 0.6f; P.Gravity = 1200.f; P.Glow = 2.5f; P.GlowDecay = 3.f; P.bBounce = true;
			FX->Add(P);
		}
	}
	LightFlash = FMath::Max(LightFlash, bCharged ? 0.6f : 0.3f);
	UE_LOG(LogCrystal, Log, TEXT("Snapper weak point %d hit (%s): gauge %.0f%%"), Index, bCharged ? TEXT("lit") : TEXT("dim"), GetStaggerFraction() * 100.f);
	return R;
}

void ACMCrystalSnapper::OnStaggered()
{
	Super::OnStaggered();
	const bool bBroke = State == EState::BeamCharge || State == EState::BeamFire;
	UE_LOG(LogCrystal, Log, TEXT("Snapper staggered%s"), bBroke ? TEXT(" (its beam broken)") : TEXT(""));
	// It collapses where it stands: crystals burst and go dark, it groans, the ground shakes.
	BeamOn = 0.f;
	if (ChargeSound) { ChargeSound->FadeOut(0.2f, 0.f); ChargeSound = nullptr; }
	SetState(EState::Walk);
	NextSignature = Now() + StaggerTime + 3.f;
	NextBite = Now() + StaggerTime + 0.8f;
	NextStomp = Now() + StaggerTime + 2.f;
	LightFlash = 1.f;
	CMSfx::PlayAt(this, TEXT("CrystalShatter"), GetActorLocation(), 0.9f, 0.8f, 0.f);
	CMSfx::PlayAt(this, TEXT("SnapperSlam"), GetActorLocation(), 0.8f, 0.8f, 0.f);
	CMSfx::PlayAt(this, TEXT("Dizzy"), GetActorLocation(), 0.9f, 0.6f);
	if (Hero) { Hero->AddCameraShake(0.7f, 0.5f); }
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		FX->DustRing(FeetLocation(), 36, 420.f * BossScale, 14.f, 1.2f);
		for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints)
		{
			if (!WP) continue;
			for (int32 I = 0; I < 24; ++I)
			{
				FCMVoxelParticle P;
				P.Location = WP->GetActorLocation();
				P.Velocity = FMath::VRand() * FMath::FRandRange(300.f, 800.f) + FVector(0, 0, 400.f);
				P.Color = BeamColor();
				P.Size = FMath::FRandRange(8.f, 15.f); P.Life = 0.9f; P.Gravity = 1400.f; P.Glow = 2.f; P.GlowDecay = 2.f; P.bBounce = true;
				FX->Add(P);
			}
		}
	}
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(NSLOCTEXT("CM", "SnapperStagger", "The Snapper collapses! Strike now!"));
	}
}

// ---------------------------------------------------------------------------------------------
// The crystal beam.
// ---------------------------------------------------------------------------------------------

void ACMCrystalSnapper::BuildBeam()
{
	// A long bar of glowing voxels: a rounded 5 x 5 profile one voxel long (1 cm voxels), stretched
	// along X to the beam's length and widened to its width each frame.
	FCMVoxelGrid G(1, 5, 5);
	for (int32 Z = 0; Z < 5; ++Z)
		for (int32 Y = 0; Y < 5; ++Y)
		{
			const bool bCorner = (Y == 0 || Y == 4) && (Z == 0 || Z == 4);
			if (bCorner) continue;
			const bool bCore = Y >= 1 && Y <= 3 && Z >= 1 && Z <= 3;
			G.Set(0, Y, Z, bCore ? CMPal::CloudWhite : CMPal::SnapCrystalLight);
		}
	BeamCore = NewObject<UProceduralMeshComponent>(this, TEXT("SnapperBeam"));
	BeamCore->SetupAttachment(RootComponent);
	BeamCore->SetUsingAbsoluteLocation(true);
	BeamCore->SetUsingAbsoluteRotation(true);
	BeamCore->SetUsingAbsoluteScale(true);
	BeamCore->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeamCore->SetCastShadow(false);
	BeamCore->RegisterComponent();
	if (BodyMaterial) { BeamCoreMat = UMaterialInstanceDynamic::Create(BodyMaterial->Parent.Get(), this); }
	CMVoxelMesher::BuildSection(BeamCore, 0, G, 1.f, FVector(0.f, -2.5f, -2.5f), false, BeamCoreMat ? (UMaterialInterface*)BeamCoreMat : BodyMaterial);
	BeamCore->SetVisibility(false);
	auto MakeLight = [this](const TCHAR* Name) {
		UPointLightComponent* L = NewObject<UPointLightComponent>(this, Name);
		L->SetupAttachment(RootComponent);
		L->SetUsingAbsoluteLocation(true);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetAttenuationRadius(1400.f);
		L->SetSourceRadius(60.f);
		L->SetCastShadows(false);
		L->RegisterComponent();
		return L;
	};
	BeamLight = MakeLight(TEXT("BeamLight"));
	BeamEndLight = MakeLight(TEXT("BeamEndLight"));
}

void ACMCrystalSnapper::TickBeamCharge(float DeltaSeconds)
{
	// Planted, turning slowly to the hero; crystals brighten; motes stream in out of the air,
	// faster and faster, then run from the crystals to a ball of light growing in its mouth.
	GetCharacterMovement()->Velocity = FVector(0, 0, GetCharacterMovement()->Velocity.Z);
	const float Dur = ChargeTime();
	// It turns to the hero while it charges, then locks its aim for the last moments (a glint
	// and a click give it away): the beam fires straight along that line and does not follow,
	// so stepping out of it is the dodge.
	const float LockAt = Dur - BeamLockLead();
	if (StateTime < LockAt) { FaceYaw(DirToHero().Rotation().Yaw, DeltaSeconds, 45.f, false); }
	else if (!bBeamAimLocked)
	{
		bBeamAimLocked = true;
		BeamAimDist = Hero ? FMath::Clamp(FVector::Dist2D(Hero->GetActorLocation(), GetActorLocation()), 500.f, 3200.f) : 1500.f;
		LightFlash = FMath::Max(LightFlash, 0.6f);
		CMSfx::PlayAt(this, TEXT("SnapperClack"), MouthPoint(), 0.7f, 1.3f, 0.f);
	}
	const float P = FMath::Clamp(StateTime / Dur, 0.f, 1.f);
	const FLinearColor Col = BeamColor();
	const FVector Mouth = MouthPoint();
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		const float S = BossScale;
		ChargeMoteAcc += DeltaSeconds * (60.f + 160.f * P) * FMath::Sqrt(S);
		while (ChargeMoteAcc >= 1.f)
		{
			ChargeMoteAcc -= 1.f;
			// Into a crystal: from a wide sphere round it, arriving together.
			FVector Target = GetActorLocation() + FVector(0, 0, 250.f * S);
			if (WeakPoints.Num()) { if (const ACMWeakPoint* WP = WeakPoints[FMath::RandRange(0, WeakPoints.Num() - 1)]) { Target = WP->GetActorLocation(); } }
			const bool bToMouth = P > 0.55f && FMath::FRand() < 0.45f;
			FVector From;
			float Life;
			if (bToMouth) { From = Target; Target = Mouth; Life = 0.35f; } // crystal to mouth
			else { From = Target + FMath::VRand() * FMath::FRandRange(380.f, 700.f) * S; From.Z = FMath::Max(From.Z, FeetLocation().Z + 40.f); Life = FMath::Lerp(0.9f, 0.45f, P); }
			FCMVoxelParticle M;
			M.Location = From;
			M.Velocity = (Target - From) / Life;
			const bool bBright = FMath::FRand() < 0.35f;
			M.Color = bBright ? FMath::Lerp(Col, FLinearColor::White, 0.6f) : Col;
			M.Size = FMath::FRandRange(6.f, 11.f) * FMath::Sqrt(S); M.Life = Life; M.FadeStart = 0.85f; M.Gravity = 0.f;
			M.Glow = 1.6f; M.GlowDecay = 0.f;
			FX->Add(M);
		}
		// The ball in its mouth: sparks orbiting tighter and brighter.
		if (P > 0.4f && FMath::FRand() < DeltaSeconds * 70.f)
		{
			const FVector Off = FMath::VRand() * 40.f * S * (1.f + P);
			FCMVoxelParticle B;
			B.Location = Mouth + Off;
			B.Velocity = -Off * 2.5f;
			B.Color = FMath::Lerp(Col, FLinearColor::White, 0.5f);
			B.Size = 8.f * FMath::Sqrt(S) * P; B.Life = 0.3f; B.Gravity = 0.f; B.Glow = 3.f; B.GlowDecay = 2.f;
			FX->Add(B);
		}
	}
	if (BeamLight)
	{
		BeamLight->SetWorldLocation(Mouth);
		BeamLight->SetLightColor(Col);
		BeamLight->SetIntensity(4000.f * P * P * BossScale);
	}
	if (Hero && FMath::Fmod(StateTime, 0.5f) < DeltaSeconds) { Hero->AddCameraShake(0.08f + 0.25f * P, 0.4f); }
	if (StateTime >= Dur) { SetState(EState::BeamFire); }
}

void ACMCrystalSnapper::TickBeamFire(float DeltaSeconds)
{
	GetCharacterMovement()->Velocity = FVector(0, 0, GetCharacterMovement()->Velocity.Z);
	const float Dur = BeamTime();
	// On fast, off at the end.
	const float Want = StateTime < Dur - 0.35f ? 1.f : 0.f;
	BeamOn = FMath::FInterpConstantTo(BeamOn, Want, DeltaSeconds, Want > BeamOn ? 5.f : 3.f);
	// The beam does not track: it holds the line it locked at the end of the charge.
	FaceYaw(BeamYaw, DeltaSeconds, 400.f, false);
	// Aim: along BeamYaw, down to chest height where the hero stood at the lock, on into the ground beyond.
	const FVector Mouth = MouthPoint();
	const FVector Dir2 = FRotator(0, BeamYaw, 0).Vector();
	FVector AimAt = GetActorLocation() + Dir2 * BeamAimDist;
	AimAt.Z = FeetLocation().Z + 80.f;
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { AimAt.Z = FX->GroundZ(AimAt) + 80.f; }
	const FVector Dir = (AimAt - Mouth).GetSafeNormal();
	BeamFrom = Mouth;
	BeamLen = FMath::Min(BeamMaxLen, BeamLen + DeltaSeconds * 12000.f);
	FVector End = Mouth + Dir * BeamLen;
	// Rocks stop it (they crack, then shatter after a second of it); so does the ground.
	ACMArenaRock* Blocker = nullptr;
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(SnapperBeam), false, this);
		if (Hero) { Q.AddIgnoredActor(Hero); }
		for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints) { if (WP) { Q.AddIgnoredActor(WP); } }
		if (GetWorld()->LineTraceSingleByChannel(Hit, Mouth, End, ECC_Visibility, Q))
		{
			End = Hit.ImpactPoint;
			Blocker = Cast<ACMArenaRock>(Hit.GetActor());
		}
	}
	// Rocks found by distance too (their blocker may not answer a visibility trace).
	if (!Blocker)
	{
		float BestT = 2.f;
		for (const TWeakObjectPtr<ACMArenaRock>& R : Rocks)
		{
			if (!R.IsValid() || !R->IsIntact()) continue;
			const FVector RL = R->GetActorLocation();
			const FVector C = FMath::ClosestPointOnSegment(FVector(RL.X, RL.Y, Mouth.Z), FVector(Mouth.X, Mouth.Y, Mouth.Z), FVector(End.X, End.Y, Mouth.Z));
			if (FVector::Dist2D(C, RL) > R->Radius() + 30.f) continue;
			// Only if the beam is low enough there to strike it (rocks are about 2 m tall).
			const float T = FVector::Dist2D(Mouth, C) / FMath::Max(1.f, FVector::Dist2D(Mouth, End));
			const float ZAt = FMath::Lerp(Mouth.Z, End.Z, T);
			if (ZAt > RL.Z + 260.f || T >= BestT) continue;
			BestT = T; Blocker = R.Get();
		}
		if (Blocker) { End = FMath::Lerp(Mouth, End, BestT); }
	}
	BeamTo = End;
	if (Blocker && BeamOn > 0.5f)
	{
		if (BeamRockTime <= 0.f) { Blocker->Crack(GetActorLocation()); }
		BeamRockTime += DeltaSeconds;
		if (BeamRockTime > 1.f) { Blocker->Smash(GetActorLocation()); BeamRockTime = 0.f; UE_LOG(LogCrystal, Log, TEXT("Snapper beam shattered a boulder")); }
	}
	else { BeamRockTime = 0.f; }
	// The hero, anywhere along it.
	const float HitR = 80.f * FMath::Sqrt(BossScale);
	if (Hero && !Hero->IsDead() && BeamOn > 0.6f && Now() >= NextBeamHurt)
	{
		const FVector HL = Hero->GetActorLocation();
		const FVector C = FMath::ClosestPointOnSegment(HL, BeamFrom, BeamTo);
		if (FVector::Dist(C, HL) < HitR + Hero->GetCapsuleComponent()->GetScaledCapsuleRadius())
		{
			NextBeamHurt = Now() + 0.45f;
			BeamHits++;
			HurtHero(bPhase3Started ? 13.f : 10.f, C - Dir2 * 100.f, 750.f);
			UE_LOG(LogCrystal, Log, TEXT("Snapper beam hits the hero"));
		}
	}
	// Red: shards erupt one after another along the scorched line where it strikes the ground.
	if (bPhase3Started && BeamOn > 0.6f && !Blocker)
	{
		ShardDropAcc += DeltaSeconds;
		if (ShardDropAcc >= 0.14f)
		{
			ShardDropAcc = 0.f;
			bShardHit = false;
			Shards.Add({ FVector(BeamTo.X, BeamTo.Y, BeamTo.Z), Now() + 0.35f, false });
		}
	}
	// Where it strikes: a blast of dust, glowing chips and scorch marks.
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		if (BeamOn > 0.3f)
		{
			const FLinearColor Col = BeamColor();
			if (FMath::FRand() < DeltaSeconds * 30.f) { FX->Dust(BeamTo, 3, 160.f * BossScale * 0.5f, 14.f, 0.7f, FVector(0, 0, 1)); }
			for (int32 I = 0; I < 3; ++I)
			{
				FCMVoxelParticle P;
				P.Location = BeamTo + FMath::VRand() * 30.f;
				P.Velocity = (FMath::VRand() + FVector(0, 0, 1.2f)).GetSafeNormal() * FMath::FRandRange(300.f, 800.f) - Dir * 200.f;
				P.Color = FMath::RandBool() ? Col : FMath::Lerp(Col, FLinearColor::White, 0.6f);
				P.Size = FMath::FRandRange(7.f, 13.f); P.Life = FMath::FRandRange(0.4f, 0.8f); P.Gravity = 1500.f; P.Glow = 2.5f; P.GlowDecay = 2.5f; P.bBounce = true;
				FX->Add(P);
			}
			if (FMath::FRand() < DeltaSeconds * 25.f)
			{
				FCMVoxelParticle Sc;
				Sc.Location = FVector(BeamTo.X, BeamTo.Y, FX->GroundZ(BeamTo) + 1.f) + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 0.f);
				Sc.Color = FLinearColor(0.05f, 0.05f, 0.06f);
				Sc.Size = FMath::FRandRange(16.f, 26.f); Sc.Life = 5.f; Sc.FadeStart = 0.7f; Sc.Gravity = 0.f;
				FX->Add(Sc);
			}
			// Sparks spinning off the length of the beam.
			for (int32 I = 0; I < 4; ++I)
			{
				FCMVoxelParticle P;
				P.Location = FMath::Lerp(BeamFrom, BeamTo, FMath::FRand()) + FMath::VRand() * HitR * 0.8f;
				P.Velocity = FMath::VRand() * 150.f + Dir * 900.f;
				P.Color = FMath::Lerp(Col, FLinearColor::White, 0.4f);
				P.Size = FMath::FRandRange(5.f, 9.f); P.Life = 0.3f; P.Gravity = 0.f; P.Glow = 3.f; P.GlowDecay = 4.f;
				FX->Add(P);
			}
		}
	}
	if (Hero && FMath::Fmod(StateTime, 0.3f) < DeltaSeconds) { Hero->AddCameraShake(0.35f * BeamOn, 0.35f); }
	if (StateTime >= Dur) { BeamOn = 0.f; BeamLen = 0.f; SetState(EState::Recover); }
}

void ACMCrystalSnapper::UpdateBeamVisual(float DeltaSeconds)
{
	if (!BeamCore) return;
	const bool bShow = BeamOn > 0.01f && State == EState::BeamFire && !bDead;
	BeamCore->SetVisibility(bShow);
	if (BeamEndLight) { BeamEndLight->SetIntensity(bShow ? 6000.f * BeamOn * BossScale : 0.f); }
	if (BeamLight && State != EState::BeamCharge) { BeamLight->SetIntensity(bShow ? 5000.f * BeamOn * BossScale : FMath::Max(0.f, BeamLight->Intensity - DeltaSeconds * 20000.f)); }
	if (!bShow) return;
	const FVector D = BeamTo - BeamFrom;
	const float Len = FMath::Max(1.f, D.Size());
	// Thick and humming: the width flickers a little, and it swells in at the start.
	const float W = 2.f * 80.f * FMath::Sqrt(BossScale) * BeamOn * (0.92f + 0.08f * FMath::Sin(AnimTime * 60.f));
	BeamCore->SetWorldLocationAndRotation(BeamFrom, D.Rotation());
	BeamCore->SetWorldScale3D(FVector(Len, W / 5.f, W / 5.f));
	const FLinearColor Col = BeamColor();
	if (BeamCoreMat)
	{
		BeamCoreMat->SetVectorParameterValue(TEXT("FlashColor"), Col);
		BeamCoreMat->SetScalarParameterValue(TEXT("Flash"), 0.85f + 0.15f * FMath::Sin(AnimTime * 45.f));
	}
	if (BeamLight) { BeamLight->SetWorldLocation(BeamFrom); BeamLight->SetLightColor(Col); }
	if (BeamEndLight) { BeamEndLight->SetWorldLocation(BeamTo - D / Len * 60.f); BeamEndLight->SetLightColor(Col); }
}

// ---------------------------------------------------------------------------------------------
// The rage scene at 30% health.
// ---------------------------------------------------------------------------------------------

void ACMCrystalSnapper::StartRage()
{
	UE_LOG(LogCrystal, Log, TEXT("Snapper rage scene"));
	SetState(EState::Enrage);
	RageTime = 0.f;
	bRageRoared = false;
	BeamOn = 0.f; BeamLen = 0.f;
	WaveAge = -1.f; Shards.Reset();
	GetCharacterMovement()->StopMovementImmediately();
	if (Hero)
	{
		Hero->bCutsceneLock = true;
		Hero->bSkipCutscene = false;
		Hero->GetCharacterMovement()->StopMovementImmediately();
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	RageCam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P);
	if (RageCam)
	{
		RageCam->GetCameraComponent()->SetFieldOfView(50.f);
		RageCam->GetCameraComponent()->bConstrainAspectRatio = false;
		TickRage(0.f);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTargetWithBlend(RageCam, 0.6f, VTBlend_EaseInOut, 2.f); }
	}
	CMSfx::PlayAt(this, TEXT("BoarSnort"), GetActorLocation(), 1.f, 0.4f, 0.f);
	CMSfx::DuckMusic(this, 0.35f, 4.5f);
}

void ACMCrystalSnapper::TickRage(float DeltaSeconds)
{
	RageTime += DeltaSeconds;
	constexpr float RoarAt = 1.6f, BackAt = 4.0f, EndAt = 4.8f;
	if (Hero && Hero->bSkipCutscene && RageTime > 0.4f)
	{
		Hero->bSkipCutscene = false;
		if (!bRageRoared) { RageTime = RoarAt; }
		else if (RageTime < BackAt) { RageTime = BackAt; }
	}
	const float K = 0.4f + 0.6f * BossScale;
	const FVector Head = HeadPart ? HeadPart->Bounds.Origin : GetActorLocation() + FVector(0, 0, 200.f * K);
	// From in front and to one side, low, pushing slowly in on its face.
	const float Push = BossEase(RageTime / BackAt);
	FVector CamLoc = GetActorLocation() + FRotator(0, BodyYaw + 32.f, 0).Vector() * FMath::Lerp(1350.f, 1000.f, Push) * K + FVector(0, 0, FMath::Lerp(180.f, 120.f, Push) * K);
	if (bRageRoared && RageTime < BackAt)
	{
		const float U = (RageTime - RoarAt) / (BackAt - RoarAt);
		const float RoarK = FMath::Clamp(FMath::Min(U / 0.15f, (1.f - U) / 0.4f), 0.f, 1.f);
		const float Sh = 30.f * RoarK;
		CamLoc += FVector(FMath::FRandRange(-Sh, Sh), FMath::FRandRange(-Sh, Sh), FMath::FRandRange(-Sh, Sh));
		RoarEffects(DeltaSeconds, RoarK, 0.8f);
		if (RageCam) { RageCam->GetCameraComponent()->SetFieldOfView(50.f - 5.f * RoarK); }
		// Red sparks blasting off the crystals.
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (const TObjectPtr<ACMWeakPoint>& WP : WeakPoints)
			{
				if (!WP || FMath::FRand() > DeltaSeconds * 40.f * RoarK) continue;
				FCMVoxelParticle P;
				P.Location = WP->GetActorLocation();
				P.Velocity = (FMath::VRand() + FVector(0, 0, 1.f)).GetSafeNormal() * FMath::FRandRange(400.f, 900.f);
				P.Color = FMath::RandBool() ? FLinearColor(1.f, 0.1f, 0.05f) : FLinearColor(1.f, 0.45f, 0.2f);
				P.Size = FMath::FRandRange(8.f, 14.f); P.Life = 0.8f; P.Gravity = 900.f; P.Glow = 2.5f; P.GlowDecay = 2.f;
				FX->Add(P);
			}
		}
	}
	if (RageCam)
	{
		RageCam->SetActorLocation(CamLoc);
		RageCam->SetActorRotation((Head - CamLoc).Rotation());
	}
	if (!bRageRoared && RageTime >= RoarAt)
	{
		// The roar: the crystals flash and burn red.
		bRageRoared = true;
		LightFlash = 1.f;
		EnrageRoarTime = -1.f;
		bEnrageRoared = true;
		TurnCrystalsRed();
		CMSfx::PlayAt(this, TEXT("SnapperRoarBig"), GetActorLocation(), 1.f, 0.9f, 0.f);
		CMSfx::PlayAt(this, TEXT("CrystalShatter"), GetActorLocation(), 0.8f, 0.7f, 0.f);
		StartRoarImpact(BackAt - RoarAt, 0.8f);
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ScreenFlash(FLinearColor(1.f, 0.1f, 0.05f, 0.35f), 0.4f); }
	}
	if (RageTime >= BackAt && RageTime - DeltaSeconds < BackAt)
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (Hero) { PC->SetViewTargetWithBlend(Hero, EndAt - BackAt, VTBlend_EaseInOut, 2.f); } }
	}
	if (RageTime >= EndAt)
	{
		RageTime = -1.f;
		if (Hero) { Hero->bCutsceneLock = false; Hero->bSkipCutscene = false; }
		if (RageCam) { RageCam->Destroy(); RageCam = nullptr; }
		if (!bRageRoared) { TurnCrystalsRed(); bRageRoared = true; }
		// Straight into its first red charge.
		SetState(EState::BeamCharge);
	}
}

void ACMCrystalSnapper::TurnCrystalsRed()
{
	if (bPhase3Started) return;
	bPhase3Started = true;
	// Recolour the crystal voxels red (light, mid and dark by brightness) and rebuild them.
	if (CrystalGridsBlue.Num() == 0)
	{
		for (UProceduralMeshComponent* C : Crystals) { const int32 Idx = Parts.IndexOfByKey(C); CrystalGridsBlue.Add(Idx != INDEX_NONE ? PartGrids[Idx] : FCMVoxelGrid()); }
	}
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	for (UProceduralMeshComponent* C : Crystals)
	{
		const int32 Idx = Parts.IndexOfByKey(C);
		if (Idx == INDEX_NONE) continue;
		FCMVoxelGrid& G = PartGrids[Idx];
		for (uint8& V : G.Data)
		{
			if (!V) continue;
			const float L = Pal.IsValidIndex(V) ? Pal[V].GetLuminance() : 0.5f;
			V = L > 0.62f ? CMPal::PotionRed : (L > 0.35f ? CMPal::FireRed : CMPal::PotionRedDark);
		}
		CMVoxelMesher::BuildSection(C, 0, G, BodyVoxelSize, -PartPivots[Idx] * BodyVoxelSize, false, CrystalMaterial ? (UMaterialInterface*)CrystalMaterial : BodyMaterial);
	}
	UE_LOG(LogCrystal, Log, TEXT("Snapper phase 3 (red)"));
}
