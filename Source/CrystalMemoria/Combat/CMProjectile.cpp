#include "Combat/CMProjectile.h"
#include "Game/CMSfx.h"
#include "CrystalMemoria.h"
#include "Characters/CMEnemy.h"
#include "World/CMArea.h"
#include "EngineUtils.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Effects/CMVoxelFX.h"
#include "Characters/CMHero.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float FireballRadius = 150.f;
	constexpr float BurstDuration = 0.3f;
}

ACMProjectile::ACMProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	InitialLifeSpan = 5.f;
}

void ACMProjectile::Setup(ECMProjectileKind InKind, float InAttack)
{
	Kind = InKind;
	AttackPower = InAttack;
	Speed = Kind == ECMProjectileKind::Arrow ? 1800.f : 1100.f;
	Range = Kind == ECMProjectileKind::Arrow ? 1100.f : 1000.f;
	// Arrows can lie where they land for up to 30 s; fireballs burst within a second.
	InitialLifeSpan = Kind == ECMProjectileKind::Arrow ? 45.f : 5.f;
}

FCMVoxelGrid ACMProjectile::MakeArrowGrid()
{
	using namespace CMPal;
	const uint8 Wood = AddColor(FColor(150, 98, 54)), WoodGrain = AddColor(FColor(118, 74, 40));
	const uint8 Tip = AddColor(FColor(150, 156, 164)), TipDark = AddColor(FColor(98, 104, 112)), TipEdge = AddColor(FColor(196, 202, 208));
	const uint8 Fletch = AddColor(FColor(168, 46, 40)), FletchDark = AddColor(FColor(110, 30, 28));
	FCMVoxelGrid G(20, 3, 3);
	for (int32 X = 1; X <= 16; ++X) { G.Set(X, 1, 1, X % 5 == 2 ? WoodGrain : Wood); }
	G.Set(0, 1, 1, LeatherDark);                                     // nock
	G.Box(1, 0, 1, 4, 0, 1, Fletch); G.Box(1, 2, 1, 4, 2, 1, Fletch); // fletching vanes
	G.Box(1, 1, 2, 4, 1, 2, FletchDark); G.Box(1, 1, 0, 3, 1, 0, FletchDark);
	G.Box(17, 0, 1, 17, 2, 1, TipDark); G.Box(17, 1, 0, 17, 1, 2, TipDark); // broadhead
	G.Set(18, 1, 1, Tip); G.Set(18, 0, 1, TipEdge); G.Set(18, 2, 1, TipEdge);
	G.Set(19, 1, 1, TipEdge);
	return G;
}

void ACMProjectile::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")))
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
	}
	if (Kind == ECMProjectileKind::Arrow) { BuildArrow(); } else { BuildFireball(); }
	for (TActorIterator<ACMArea> It(GetWorld()); It; ++It) { Area = *It; break; }
}

void ACMProjectile::BuildArrow()
{
	// v0.8.0: a wooden arrow, 64 cm, with a steel broadhead (the old one was 1.4 m and glowed
	// white). The actor sits at the arrow's middle.
	const float VS = ArrowVoxel;
	CMVoxelMesher::BuildSection(Mesh, 0, MakeArrowGrid(), VS, FVector(-10 * VS, -1.5f * VS, -1.5f * VS), false, Material);
	Mesh->SetCastShadow(true);
}

void ACMProjectile::BuildFireball()
{
	// A ball of flame: white-hot core, yellow and orange shell, red flecks.
	using namespace CMPal;
	const int32 N = 9;
	FCMVoxelGrid G(N, N, N);
	const float C = (N - 1) * 0.5f;
	for (int32 Z = 0; Z < N; ++Z)
		for (int32 Y = 0; Y < N; ++Y)
			for (int32 X = 0; X < N; ++X)
			{
				const float D = FVector(X - C, Y - C, Z - C).Size();
				if (D > 4.3f) continue;
				const float Noise = CMHash01(X, Y, Z, 91);
				uint8 V = D < 1.6f ? FireCore : D < 2.8f ? FireYellow : D < 3.7f ? FireOrange : FireRed;
				if (D >= 3.7f && Noise < 0.35f) continue; // ragged edge
				if (V == FireOrange && Noise < 0.2f) V = FireRed;
				G.Set(X, Y, Z, V);
			}
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("Flash"), 0.25f);
		Material->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.35f, 0.05f));
	}
	CMVoxelMesher::BuildSection(Mesh, 0, G, 10.f, FVector(-C - 0.5f, -C - 0.5f, -C - 0.5f) * 10.f, false, Material);
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(Root);
	Light->SetIntensity(9000.f);
	Light->SetAttenuationRadius(450.f);
	Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.2f));
	Light->SetCastShadows(false);
	Light->RegisterComponent();
}

void ACMProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	if (StuckTime >= 0.f)
	{
		// Stuck in a wall, a tree, the ground or an enemy: wait, then shrink away.
		StuckTime += DeltaSeconds;
		if (bStuckToActor)
		{
			// In an enemy: it falls out when the enemy dies, or works loose after a while.
			const ACMEnemy* E = Cast<ACMEnemy>(GetAttachParentActor());
			if (!E || E->IsDead() || StuckTime > 8.f) { DropToGround(); return; }
		}
		else { TryPickup(); if (IsActorBeingDestroyed()) { return; } }
		const float Left = StuckLife - StuckTime;
		if (Left < 0.6f) { Mesh->SetRelativeScale3D(FVector(FMath::Max(0.f, Left / 0.6f))); }
		if (Left <= 0.f) { Destroy(); }
		return;
	}

	if (BurstTime >= 0.f)
	{
		// Expanding, fading burst.
		BurstTime += DeltaSeconds;
		const float T = FMath::Clamp(BurstTime / BurstDuration, 0.f, 1.f);
		Mesh->SetRelativeScale3D(FVector(1.f + T * 2.2f));
		if (Material) { Material->SetScalarParameterValue(TEXT("Flash"), 0.35f - T * 0.25f); }
		if (Light) { Light->SetIntensity(14000.f * (1.f - T)); }
		Mesh->SetVisibility(T < 0.85f || FMath::Fmod(BurstTime, 0.06f) < 0.03f);
		if (T >= 1.f) { Destroy(); }
		return;
	}

	if (Kind == ECMProjectileKind::Fireball)
	{
		// Lock-on: curve gently toward the target (at most 100 degrees a second).
		if (const AActor* T = HomingTarget.Get())
		{
			const ACMEnemy* E = Cast<ACMEnemy>(T);
			if (E && !E->IsDead())
			{
				const FVector Want = (T->GetActorLocation() - GetActorLocation()).GetSafeNormal();
				const FQuat Q = FQuat::FindBetweenNormals(GetActorForwardVector(), Want);
				const float Max = FMath::DegreesToRadians(100.f) * DeltaSeconds;
				FVector Axis; float Ang; Q.ToAxisAndAngle(Axis, Ang);
				if (Ang > 1e-3f) { SetActorRotation((FQuat(Axis, FMath::Min(Ang, Max)) * GetActorQuat()).Rotator()); }
			}
		}
	}
	const FVector Fwd = GetActorForwardVector();
	const FVector From = GetActorLocation();
	const float Step = Speed * DeltaSeconds;
	const FVector To = From + Fwd * Step;

	// Walls and terrain come from the tile map, so shots fly over water and low steps
	// but stop at cliffs, ledges, trees, rocks, fences and houses.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CMProjectile), false, this);
	Params.AddIgnoredActor(GetOwner());
	float WallDist = -1.f;
	for (int32 I = 1; I <= 4; ++I)
	{
		const float D = Step * I / 4.f;
		if (IsBlocked(From + Fwd * D)) { WallDist = D; break; }
	}
	const bool bWall = WallDist >= 0.f;

	// Enemies along this step.
	TArray<FOverlapResult> Overlaps;
	const FVector Mid = (From + To) * 0.5f;
	const float HalfLen = Step * 0.5f + (Kind == ECMProjectileKind::Arrow ? 30.f : 40.f);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Mid, GetActorQuat(), FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeBox(FVector(HalfLen, 30.f, 70.f)), Params);
	ACMEnemy* Target = nullptr;
	float Best = TNumericLimits<float>::Max();
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead()) continue;
		const float D = FVector::Dist(From, Enemy->GetActorLocation());
		if (D < Best) { Best = D; Target = Enemy; }
	}
	if (Target && (!bWall || Best <= WallDist + 40.f))
	{
		HitEnemy(Target);
		return;
	}
	if (bWall)
	{
		if (Kind == ECMProjectileKind::Fireball) { Explode(From + Fwd * FMath::Max(0.f, WallDist - 20.f)); }
		else { Stick(From + Fwd * (WallDist + 6.f), nullptr); }
		return;
	}

	SetActorLocation(To);
	Traveled += Step;
	if (Kind == ECMProjectileKind::Fireball)
	{
		Mesh->SetRelativeRotation(FRotator(Age * 300.f, Age * 420.f, 0));
		// A flickering, slightly pulsing ball.
		Mesh->SetRelativeScale3D(FVector(1.f + 0.08f * FMath::Sin(Age * 37.f) + 0.05f * FMath::Sin(Age * 61.f)));
		if (Material) { Material->SetScalarParameterValue(TEXT("Flash"), 0.2f + 0.1f * FMath::Sin(Age * 30.f)); }
		if (Light) { Light->SetIntensity(9000.f * (0.85f + 0.1f * FMath::Sin(Age * 23.f) + 0.05f * FMath::Sin(Age * 51.f))); }
		ShedFlames(DeltaSeconds, Fwd);
	}
	if (Traveled >= Range)
	{
		if (Kind == ECMProjectileKind::Fireball) { Explode(To); }
		else
		{
			// Spent: drop into the ground, tip first.
			SetActorRotation(FRotator(-40.f, GetActorRotation().Yaw, 0));
			const ACMArea* A = Area.Get();
			const float Ground = A ? A->TileToWorld(A->WorldToTile(To)).Z : To.Z - 60.f;
			Stick(FVector(To.X, To.Y, Ground + 10.f), nullptr);
		}
	}
}

bool ACMProjectile::IsBlocked(const FVector& P) const
{
	const ACMArea* A = Area.Get();
	if (!A) return false;
	const FIntPoint T = A->WorldToTile(P);
	const FCMTileMap& Map = A->GetMap();
	if (!Map.InBounds(T.X, T.Y)) return true;
	const TCHAR C = Map.TerrainAt(T.X, T.Y);
	if (C == 'R' || C == 'E' || C == 'O' || C == 'H' || C == 'F' || C == 'C' || C == 'Q' || C == 'M') return true;
	return A->TileToWorld(T).Z + 30.f > P.Z; // ground rising above the shot
}

void ACMProjectile::HitEnemy(ACMEnemy* Enemy)
{
	if (Kind == ECMProjectileKind::Fireball)
	{
		Explode(GetActorLocation());
		return;
	}
	FCMHit Hit;
	Hit.Damage = AttackPower * 0.6f;
	Hit.Source = GetOwner();
	Hit.Direction = GetActorForwardVector();
	Hit.Knockback = 250.f;
	Hit.ChargeLevel = 0; // a guarding Shoalcrab blocks arrows from the front
	Enemy->ReceiveHit(Hit);
	CMSfx::PlayAt(this, TEXT("ArrowHit"), GetActorLocation(), 0.6f);
	UE_LOG(LogCrystal, Log, TEXT("Arrow hit %s for %.1f"), *Enemy->GetName(), Hit.Damage);
	if (Enemy->IsDead()) { Stick(GetActorLocation(), nullptr); DropToGround(); return; }
	// Stick into the enemy, a little way in from the near side.
	const FVector ToE = (Enemy->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float R = Enemy->GetSimpleCollisionRadius();
	Stick(Enemy->GetActorLocation() - ToE * R * 0.7f + FVector(0, 0, FMath::FRandRange(-10.f, 20.f)), Enemy);
}

void ACMProjectile::Stick(const FVector& At, AActor* Into)
{
	SetActorLocation(At);
	StuckTime = 0.f;
	StuckLife = FMath::FRandRange(15.f, 30.f); // v0.8.0: three times as long as before
	if (Into)
	{
		AttachToActor(Into, FAttachmentTransformRules::KeepWorldTransform);
		bStuckToActor = true;
	}
	else
	{
		CMSfx::PlayAt(this, TEXT("ArrowThunk"), At, 0.55f);
	}
}

void ACMProjectile::Explode(const FVector& At)
{
	SetActorLocation(At);
	BurstTime = 0.f;
	CMSfx::PlayAt(this, TEXT("FireBurst"), At, 0.75f);
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CMFireball), false, this);
	Params.AddIgnoredActor(GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(FireballRadius), Params);
	TSet<ACMEnemy*> Done;
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || Done.Contains(Enemy)) continue;
		Done.Add(Enemy);
		FCMHit Hit;
		Hit.Damage = AttackPower * 1.6f;
		Hit.Source = GetOwner();
		const FVector Away = (Enemy->GetActorLocation() - At).GetSafeNormal2D();
		Hit.Direction = Away.IsNearlyZero() ? GetActorForwardVector() : Away;
		Hit.Knockback = 650.f;
		Hit.ChargeLevel = 2; // breaks a Shoalcrab's guard
		Hit.bFire = true;
		Enemy->ReceiveHit(Hit);
		UE_LOG(LogCrystal, Log, TEXT("Fireball hit %s for %.1f"), *Enemy->GetName(), Hit.Damage);
	}
}

void ACMProjectile::ShedFlames(float DeltaSeconds, const FVector& Fwd)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const FVector P = GetActorLocation();
	// Flames licking off the ball and streaming back into a trail.
	FlameAcc += DeltaSeconds * 170.f;
	while (FlameAcc >= 1.f)
	{
		FlameAcc -= 1.f;
		const FVector Off = FMath::VRand() * FMath::FRandRange(18.f, 40.f);
		const float Heat = FMath::FRand();
		FCMVoxelParticle F;
		F.Location = P + Off;
		F.Velocity = -Fwd * FMath::FRandRange(150.f, 420.f) + Off * 1.5f + FVector(0, 0, FMath::FRandRange(40.f, 140.f));
		F.Color = Heat < 0.25f ? FLinearColor(1.f, 0.95f, 0.6f) : Heat < 0.6f ? FLinearColor(1.f, 0.7f, 0.15f) : FLinearColor(1.f, 0.35f, 0.05f);
		F.Size = FMath::FRandRange(9.f, 17.f);
		F.Life = FMath::FRandRange(0.3f, 0.55f); F.FadeStart = 0.3f;
		F.Gravity = -300.f; F.Drag = 3.5f; F.Grow = -22.f;
		F.Glow = 3.5f; F.GlowDecay = 6.f; F.MinGlow = 0.6f;
		FX->Add(F);
	}
	// Grey smoke puffing up from the trail and drifting away.
	SmokeAcc += DeltaSeconds * 40.f;
	while (SmokeAcc >= 1.f)
	{
		SmokeAcc -= 1.f;
		FCMVoxelParticle S;
		S.Location = P - Fwd * FMath::FRandRange(40.f, 90.f) + FMath::VRand() * 15.f;
		S.Velocity = -Fwd * 60.f + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(60.f, 120.f));
		const float G = FMath::FRandRange(0.08f, 0.16f);
		S.Color = FLinearColor(G, G, G * 1.05f);
		S.Size = FMath::FRandRange(12.f, 18.f);
		S.Life = FMath::FRandRange(1.f, 1.6f); S.FadeStart = 0.4f;
		S.Gravity = -60.f; S.Drag = 1.5f; S.Grow = 14.f; S.SpinSpeed = FMath::FRandRange(-90.f, 90.f);
		FX->Add(S);
	}
}

void ACMProjectile::DropToGround()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bStuckToActor = false;
	// Lie on the ground below, almost flat, pointing any which way.
	FVector P = GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMArrowDrop), false, this);
	Q.AddIgnoredActor(GetOwner());
	float Ground = P.Z - 80.f;
	if (const ACMArea* A = Area.Get()) { Ground = A->TileToWorld(A->WorldToTile(P)).Z; }
	if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 50.f), P - FVector(0, 0, 600.f), ECC_Visibility, Q)
		&& !Cast<APawn>(Hit.GetActor())) { Ground = Hit.ImpactPoint.Z; }
	SetActorLocationAndRotation(FVector(P.X, P.Y, Ground + 3.f), FRotator(-8.f, FMath::FRandRange(0.f, 360.f), 0.f));
	Mesh->SetRelativeScale3D(FVector::OneVector);
	StuckTime = 0.f;
	StuckLife = FMath::FRandRange(15.f, 30.f);
}

void ACMProjectile::TryPickup()
{
	ACMHero* Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Hero || Hero->IsDead() || Hero->Arrows >= ACMHero::MaxArrows || StuckTime < 0.4f) return;
	const FVector D = Hero->GetActorLocation() - GetActorLocation();
	// Walk over it, or up to it where it stands in a wall or a tree.
	if (D.Size2D() > 75.f || FMath::Abs(D.Z) > 170.f) return;
	if (Hero->AddArrows(1) > 0)
	{
		CMSfx::PlayAt(this, TEXT("Coin"), GetActorLocation(), 0.35f, 1.6f);
		UE_LOG(LogCrystal, Log, TEXT("Picked up an arrow: %d"), Hero->Arrows);
		Hero->OnPickedUp();
		Destroy();
	}
}
