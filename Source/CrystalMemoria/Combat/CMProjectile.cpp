#include "Combat/CMProjectile.h"
#include "Game/CMSfx.h"
#include "CrystalMemoria.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMWeakPoint.h"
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
	/** v0.7.8: a fireball flies until it hits something; past this it fizzles out. */
	constexpr float FireMaxAge = 9.f;
}

float ACMProjectile::LastFireTravel = 0.f;
FString ACMProjectile::LastFireEnd;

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
	// v0.7.8: a fireball has no range: it flies until it hits an enemy, a wall or the ground
	// (FireMaxAge at most). Arrows can lie where they land for up to 30 s.
	if (Kind == ECMProjectileKind::Fireball) { Range = TNumericLimits<float>::Max(); }
	InitialLifeSpan = Kind == ECMProjectileKind::Arrow ? 45.f : FireMaxAge + 2.f;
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
	Area = ACMArea::Current(this);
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
	// v0.7.8: a clump of flames rather than a ball: a small white-hot heart at the front, with
	// tongues of flame licking back from it, yellow to orange to red toward their tips. A few
	// shapes, flickered through while it flies; the long trail comes from ShedFlames.
	using namespace CMPal;
	constexpr int32 NX = 20, NY = 11, NZ = 11;
	constexpr float VS = 8.5f;
	const FVector Head(15.5f, 5.5f, 5.5f); // the heart's centre, in voxels
	for (int32 Frame = 0; Frame < FireFrames; ++Frame)
	{
		FCMVoxelGrid G(NX, NY, NZ);
		const uint32 Seed = 131 + Frame * 977;
		// The heart: a lumpy blob, hottest in the middle.
		for (int32 Z = 0; Z < NZ; ++Z)
			for (int32 Y = 0; Y < NY; ++Y)
				for (int32 X = 9; X < NX; ++X)
				{
					const FVector P(X + 0.5f, Y + 0.5f, Z + 0.5f);
					const FVector D = P - Head;
					const float R = FVector(D.X * (D.X < 0.f ? 0.7f : 1.15f), D.Y, D.Z).Size(); // drawn back a little
					const float N = CMHash01(X, Y, Z, Seed);
					if (R > 3.6f + N * 0.9f) continue;
					G.Set(X, Y, Z, R < 1.0f ? FireCore : R < 2.0f ? FireYellow : (N < 0.35f ? FireRed : FireOrange));
				}
		// Tongues: each starts in the heart and wavers back and out, thinning to a red tip.
		const int32 NumTongues = 7;
		for (int32 T = 0; T < NumTongues; ++T)
		{
			const float A = (T + CMHash01(T, Frame, 1, Seed) * 0.6f) / NumTongues * 2.f * PI;
			const float Spread = 1.6f + CMHash01(T, Frame, 2, Seed) * 1.8f;
			const int32 Len = 7 + (int32)(CMHash01(T, Frame, 3, Seed) * 8.f);
			const float Wob = CMHash01(T, Frame, 4, Seed) * 2.f * PI;
			for (int32 I = 0; I < Len; ++I)
			{
				const float F = (float)I / Len;
				const float Out = Spread * FMath::Sqrt(F) * 1.6f + 0.6f * FMath::Sin(F * 5.f + Wob);
				const float CY = Head.Y + FMath::Cos(A) * Out, CZ = Head.Z + FMath::Sin(A) * Out + F * 1.2f; // flames rise a little
				const int32 X = (int32)(Head.X - 1.f - I);
				if (X < 0) break;
				const uint8 V = F < 0.1f ? FireYellow : F < 0.5f ? FireOrange : FireRed;
				const float Thick = (1.f - F) * 1.3f;
				for (int32 DZ = -1; DZ <= 1; ++DZ)
					for (int32 DY = -1; DY <= 1; ++DY)
					{
						if (DY * DY + DZ * DZ > Thick * Thick + 0.3f) continue;
						G.Set(X, (int32)(CY + DY), (int32)(CZ + DZ), V);
					}
			}
		}
		CMVoxelMesher::BuildSection(Mesh, Frame, G, VS, -Head * VS, false, Material);
		Mesh->SetMeshSectionVisible(Frame, Frame == 0);
	}
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("Flash"), 0.14f);
		Material->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.3f, 0.04f));
	}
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
			const ACMWeakPoint* W = Cast<ACMWeakPoint>(T);
			if ((E && !E->IsDead()) || (W && W->IsTargetable()))
			{
				const FVector Want = (T->GetActorLocation() - GetActorLocation()).GetSafeNormal();
				const FQuat Q = FQuat::FindBetweenNormals(GetActorForwardVector(), Want);
				const float Max = FMath::DegreesToRadians(100.f) * DeltaSeconds;
				FVector Axis; float Ang; Q.ToAxisAndAngle(Axis, Ang);
				if (Ang > 1e-3f) { SetActorRotation((FQuat(Axis, FMath::Min(Ang, Max)) * GetActorQuat()).Rotator()); }
			}
		}
	}
	// v0.8.0: an arrow loosed at a weak point (a Snapper crystal) curves a little toward it, and
	// flies far enough to reach it.
	ACMWeakPoint* AimWP = Cast<ACMWeakPoint>(HomingTarget.Get());
	if (AimWP && !AimWP->IsTargetable()) { AimWP = nullptr; }
	if (AimWP && Kind == ECMProjectileKind::Arrow)
	{
		Range = FMath::Max(Range, 2400.f);
		const FVector Want = (AimWP->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		if (FVector::DotProduct(Want, GetActorForwardVector()) > 0.5f)
		{
			const FQuat Q = FQuat::FindBetweenNormals(GetActorForwardVector(), Want);
			const float Max = FMath::DegreesToRadians(90.f) * DeltaSeconds;
			FVector Axis; float Ang; Q.ToAxisAndAngle(Axis, Ang);
			if (Ang > 1e-3f) { SetActorRotation((FQuat(Axis, FMath::Min(Ang, Max)) * GetActorQuat()).Rotator()); }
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
	// Weak points first: they sit on (inside) their enemy's big capsule.
	{
		FVector At;
		if (ACMWeakPoint* WP = ACMWeakPoint::FirstOnPath(GetWorld(), From, To, Kind == ECMProjectileKind::Arrow ? 12.f : 30.f, At))
		{
			if (!bWall || FVector::Dist(From, At) <= WallDist + 40.f) { HitWeakPoint(WP, At); return; }
		}
	}
	// Flying at a weak point, the shot passes over its enemy's body until it is level with the point.
	const ACMEnemy* PassOver = nullptr;
	if (AimWP && FVector::DotProduct(AimWP->GetActorLocation() - From, Fwd) > AimWP->GetRadius()) { PassOver = AimWP->GetEnemy(); }
	ACMEnemy* Target = nullptr;
	float Best = TNumericLimits<float>::Max();
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || Enemy == PassOver) continue;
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
		if (Kind == ECMProjectileKind::Fireball) { Traveled += WallDist; LastFireEnd = TEXT("wall"); Explode(From + Fwd * FMath::Max(0.f, WallDist - 20.f)); }
		else { Stick(From + Fwd * (WallDist + 6.f), nullptr); }
		return;
	}

	SetActorLocation(To);
	Traveled += Step;
	if (Kind == ECMProjectileKind::Fireball)
	{
		// The clump points along its flight and turns slowly about it, flickering between its shapes.
		Mesh->SetRelativeRotation(FRotator(0.f, 0.f, Age * 140.f));
		FrameTime += DeltaSeconds;
		if (FrameTime >= 0.055f)
		{
			FrameTime = 0.f;
			Mesh->SetMeshSectionVisible(FireFrame, false);
			FireFrame = (FireFrame + 1 + FMath::RandRange(0, FireFrames - 2)) % FireFrames;
			Mesh->SetMeshSectionVisible(FireFrame, true);
		}
		Mesh->SetRelativeScale3D(FVector(1.f + 0.1f * FMath::Sin(Age * 29.f), 1.f + 0.07f * FMath::Sin(Age * 37.f), 1.f + 0.07f * FMath::Sin(Age * 41.f + 1.f)));
		if (Material) { Material->SetScalarParameterValue(TEXT("Flash"), 0.12f + 0.06f * FMath::Sin(Age * 30.f)); }
		if (Light) { Light->SetIntensity(9000.f * (0.85f + 0.1f * FMath::Sin(Age * 23.f) + 0.05f * FMath::Sin(Age * 51.f))); }
		ShedFlames(DeltaSeconds, Fwd, Step);
		if (Age >= FireMaxAge) { LastFireEnd = TEXT("fizzled"); Explode(To); return; }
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
		LastFireEnd = TEXT("enemy");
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

void ACMProjectile::HitWeakPoint(ACMWeakPoint* WP, const FVector& At)
{
	ACMEnemy* Enemy = WP->GetEnemy();
	if (Kind == ECMProjectileKind::Fireball)
	{
		FCMHit Hit;
		Hit.Damage = AttackPower * 1.6f;
		Hit.Source = GetOwner();
		Hit.Direction = GetActorForwardVector();
		Hit.Knockback = 0.f;
		Hit.ChargeLevel = 2;
		Hit.bFire = true;
		WP->ReceiveHit(Hit);
		UE_LOG(LogCrystal, Log, TEXT("Fireball hit weak point %d of %s for %.1f"), WP->GetIndex(), Enemy ? *Enemy->GetName() : TEXT("-"), Hit.Damage);
		LastFireEnd = TEXT("weakpoint");
		BlastSkip = Enemy;
		Explode(At);
		return;
	}
	FCMHit Hit;
	Hit.Damage = AttackPower * 0.6f;
	Hit.Source = GetOwner();
	Hit.Direction = GetActorForwardVector();
	Hit.Knockback = 0.f;
	WP->ReceiveHit(Hit);
	CMSfx::PlayAt(this, TEXT("ArrowHit"), At, 0.6f, 1.25f);
	UE_LOG(LogCrystal, Log, TEXT("Arrow hit weak point %d of %s for %.1f"), WP->GetIndex(), Enemy ? *Enemy->GetName() : TEXT("-"), Hit.Damage);
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		// Crystal chips off the point.
		for (int32 I = 0; I < 10; ++I)
		{
			FCMVoxelParticle P;
			P.Location = At;
			P.Velocity = (FMath::VRand() - GetActorForwardVector()).GetSafeNormal() * FMath::FRandRange(200.f, 520.f);
			P.Color = WP->Color;
			P.Size = FMath::FRandRange(5.f, 9.f); P.Life = 0.5f; P.Gravity = 900.f; P.Glow = 2.f; P.GlowDecay = 3.f;
			FX->Add(P);
		}
	}
	if (!Enemy || Enemy->IsDead()) { Stick(At, nullptr); DropToGround(); return; }
	// Stuck in the crystal: it rides on the part the weak point rides on.
	SetActorLocation(At);
	StuckTime = 0.f;
	StuckLife = FMath::FRandRange(15.f, 30.f);
	if (USceneComponent* Part = WP->GetRootComponent()->GetAttachParent()) { AttachToComponent(Part, FAttachmentTransformRules::KeepWorldTransform); }
	else { AttachToActor(Enemy, FAttachmentTransformRules::KeepWorldTransform); }
	bStuckToActor = true;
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
	LastFireTravel = Traveled;
	CMSfx::PlayAt(this, TEXT("FireBurst"), At, 0.75f);
	// v0.7.8: the clump bursts into a ring of flame tongues.
	Mesh->SetRelativeRotation(FRotator(0.f, 0.f, FMath::FRandRange(0.f, 360.f)));
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		for (int32 I = 0; I < 36; ++I)
		{
			const FVector Dir = FMath::VRand();
			FCMVoxelParticle F;
			F.Location = At + Dir * 20.f;
			F.Velocity = Dir * FMath::FRandRange(250.f, 520.f) + FVector(0, 0, 120.f);
			const float Heat = FMath::FRand();
			F.Color = Heat < 0.3f ? FLinearColor(1.f, 0.9f, 0.5f) : Heat < 0.7f ? FLinearColor(1.f, 0.6f, 0.12f) : FLinearColor(0.95f, 0.28f, 0.05f);
			F.Size = FMath::FRandRange(10.f, 18.f); F.Life = FMath::FRandRange(0.35f, 0.6f); F.FadeStart = 0.3f;
			F.Gravity = -200.f; F.Drag = 4.f; F.Grow = -20.f; F.Glow = 3.5f; F.GlowDecay = 5.f; F.MinGlow = 0.5f;
			FX->Add(F);
		}
	}
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CMFireball), false, this);
	Params.AddIgnoredActor(GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(FireballRadius), Params);
	TSet<ACMEnemy*> Done;
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || Done.Contains(Enemy) || Enemy == BlastSkip.Get()) continue;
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

void ACMProjectile::ShedFlames(float DeltaSeconds, const FVector& Fwd, float StepLen)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const FVector P = GetActorLocation();
	// v0.7.8: a long trail in three parts. Close behind the clump: flames, white-yellow at the core
	// cooling through orange to deep red as they age and shrink (colors are linear, so the reds are
	// low numbers). Then sparse embers that darken. Last, a thin grey smoke that fades. The trail
	// tapers: flames spawn in a narrower band and smaller the older the step behind is.
	auto Lin = [](float R, float G, float B) { return FLinearColor(FMath::Pow(R, 2.2f), FMath::Pow(G, 2.2f), FMath::Pow(B, 2.2f), 1.f); };
	FlameAcc += DeltaSeconds * 220.f;
	while (FlameAcc >= 1.f)
	{
		FlameAcc -= 1.f;
		const float Back = FMath::FRand(); // 0 right behind the clump .. 1 the far end of this step
		const FVector Off = FMath::VRand() * FMath::FRandRange(2.f, 14.f - 6.f * Back);
		const bool bCore = FMath::FRand() < 0.35f;
		FCMVoxelParticle F;
		F.Location = P - Fwd * (22.f + Back * StepLen) + Off;
		F.Velocity = -Fwd * FMath::FRandRange(20.f, 70.f) + Off * 0.8f + FVector(0, 0, FMath::FRandRange(10.f, 50.f));
		F.bColorOverLife = true;
		F.Color = bCore ? Lin(1.f, 0.92f, 0.55f) : Lin(1.f, 0.74f, 0.12f);      // white-yellow core / yellow
		F.ColorMid = Lin(0.98f, 0.42f, 0.04f);                                        // orange
		F.ColorEnd = Lin(0.55f, 0.07f, 0.02f);                                     // deep red
		F.Size = FMath::FRandRange(13.f, 19.f) * (1.f - 0.3f * Back);
		// Short-lived, so the flame part stays about the first third of the trail.
		F.Life = FMath::FRandRange(0.4f, 0.6f); F.FadeStart = 0.7f;
		F.Gravity = -120.f; F.Drag = 2.5f; F.Grow = -20.f;
		F.Glow = bCore ? 0.6f : 0.35f; F.GlowDecay = 1.2f; F.MinGlow = 0.f;
		FX->Add(F);
	}
	// Embers: sparse small sparks further back that darken from orange to dull red and go out.
	EmberAcc += DeltaSeconds * 40.f;
	while (EmberAcc >= 1.f)
	{
		EmberAcc -= 1.f;
		FCMVoxelParticle E;
		E.Location = P - Fwd * FMath::FRandRange(80.f, 220.f + StepLen) + FMath::VRand() * 10.f;
		E.Velocity = FMath::VRand() * 35.f + FVector(0, 0, FMath::FRandRange(15.f, 50.f));
		E.bColorOverLife = true;
		E.Color = Lin(1.f, 0.6f, 0.15f); E.ColorMid = Lin(0.8f, 0.22f, 0.04f); E.ColorEnd = Lin(0.25f, 0.05f, 0.02f);
		E.Size = FMath::FRandRange(3.5f, 5.5f); E.Life = FMath::FRandRange(0.6f, 1.f); E.FadeStart = 0.4f;
		E.Gravity = -30.f; E.Drag = 1.4f; E.Glow = 2.f; E.GlowDecay = 2.5f; E.MinGlow = 0.f; E.SpinSpeed = 300.f;
		FX->Add(E);
	}
	// Thin grey smoke only at the far end, small, rising and fading.
	SmokeAcc += DeltaSeconds * 9.f;
	while (SmokeAcc >= 1.f)
	{
		SmokeAcc -= 1.f;
		FCMVoxelParticle S;
		S.Location = P - Fwd * FMath::FRandRange(300.f, 480.f) + FMath::VRand() * 8.f;
		S.Velocity = -Fwd * 30.f + FVector(FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(40.f, 90.f));
		const float G = FMath::FRandRange(0.1f, 0.16f); // linear: a mid grey
		S.Color = FLinearColor(G, G, G * 1.05f);
		S.Size = FMath::FRandRange(4.f, 6.f);
		S.Life = FMath::FRandRange(0.8f, 1.3f); S.FadeStart = 0.15f;
		S.Gravity = -50.f; S.Drag = 1.5f; S.Grow = 5.f; S.SpinSpeed = FMath::FRandRange(-90.f, 90.f);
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
