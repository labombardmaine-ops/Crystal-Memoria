// v0.8.0: the hero's bow (drawn, strung and released), the quiver, and projectile lock-on.
#include "Characters/CMHero.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMWeakPoint.h"
#include "Characters/CMPuppy.h"
#include "Combat/CMProjectile.h"
#include "CrystalMemoria.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameMode.h"
#include "Game/CMSfx.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// The bow's grid (fine voxels, like the other gear): limbs along Z, the belly bowed toward +X,
	// the string on the -X side. The grip (the pivot) is in the middle.
	constexpr int32 BowH = 57; // about half the hero's height
	const FVector BowPivot(6.f, 1.5f, 28.5f);
	// String ends (the limb tips) and its straight rest line, in the bow part's own units.
	FVector BowTip(bool bTop, float Unit) { return FVector((3.0f - BowPivot.X) * Unit, 0.f, ((bTop ? BowH - 0.5f : 0.5f) - BowPivot.Z) * Unit); }
	float BowGearScale() { return 0.5f; }
}

FVector ACMHero::SwordInHandLoc() const
{
	return FVector(0.7f, 0.f, -1.5f) * BodyVoxelSize;
}

int32 ACMHero::AddArrows(int32 N)
{
	const int32 Take = FMath::Clamp(N, 0, MaxArrows - Arrows);
	Arrows += Take;
	return Take;
}

void ACMHero::BuildBow()
{
	using namespace CMPal;
	// Light, warm wood so it stands out against the tunic and the grass; a dark leather grip.
	const uint8 Wood = AddColor(FColor(214, 160, 92)), WoodDark = AddColor(FColor(150, 98, 50)), WoodLight = AddColor(FColor(236, 188, 118));
	const uint8 Wrap = AddColor(FColor(70, 44, 30)), Cap = AddColor(FColor(160, 166, 172));
	// v0.8.0: limbs 2-3 voxels thick (they read as a stick at 1), a deeper curve, a dark back edge.
	FCMVoxelGrid G(9, 3, BowH);
	const float C = (BowH - 1) * 0.5f;
	for (int32 Z = 0; Z < BowH; ++Z)
	{
		const float T = (Z - C) / C; // -1 .. 1
		// The belly bows toward +X; past 80% of each limb the tips curl forward again (a recurve).
		const float A = FMath::Abs(T);
		int32 X = 1 + FMath::RoundToInt(5.f * (1.f - T * T));
		if (A > 0.8f) { X += FMath::RoundToInt((A - 0.8f) / 0.2f * 2.f); }
		const bool bTip = A > 0.9f;
		const int32 Y0 = bTip ? 1 : 0, Y1 = bTip ? 1 : 2;
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			G.Set(X, Y, Z, (Z % 5 == 0) ? WoodLight : Wood);
			G.Set(FMath::Min(X + 1, 8), Y, Z, WoodDark);
		}
	}
	for (int32 Z = 24; Z <= 33; ++Z) { G.Box(5, 0, Z, 8, 2, Z, (Z % 2) ? Wrap : LeatherDark); } // grip wrap
	G.Set(3, 1, 0, Cap); G.Set(3, 1, BowH - 1, Cap);                                              // tips
	BowPart = AddPart(TEXT("Bow"), G, BowPivot, HandL, FVector(0.6f, 0.f, -0.6f));
	BowPart->SetRelativeScale3D(FVector(BowGearScale()));
	// Rest in the left fist: the limbs run along the hand's X (up when the arm points ahead) and
	// the string faces the archer.
	BowPart->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	BowPart->SetCastShadow(true);

	// The string: two thin segments from the tips to the nocking point, stretched each tick.
	FCMVoxelGrid S(1, 1, 1);
	S.Set(0, 0, 0, AddColor(FColor(226, 214, 186)));
	auto MakeString = [&](const TCHAR* Name)
	{
		UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this, Name);
		P->SetupAttachment(BowPart);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCastShadow(false);
		P->RegisterComponent();
		CMVoxelMesher::BuildSection(P, 0, S, BodyVoxelSize, FVector(-0.5f, -0.5f, 0.f) * BodyVoxelSize, false, BodyMaterial);
		return P;
	};
	BowStringA = MakeString(TEXT("BowStringA"));
	BowStringB = MakeString(TEXT("BowStringB"));

	// The nocked arrow, the same model as the one that flies, at the same world size.
	NockArrow = NewObject<UProceduralMeshComponent>(this, TEXT("NockArrow")); // v0.8.0: not "Arrow", which clashes with ACharacter's editor-only arrow (PIE crash)
	NockArrow->SetupAttachment(BowPart);
	NockArrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NockArrow->SetCastShadow(true);
	NockArrow->RegisterComponent();
	const float VS = ACMProjectile::ArrowVoxel / (BowGearScale() * HeroScale);
	CMVoxelMesher::BuildSection(NockArrow, 0, ACMProjectile::MakeArrowGrid(), VS, FVector(0.f, -1.5f, -1.5f) * VS, false, BodyMaterial);

	for (UPrimitiveComponent* P : { (UPrimitiveComponent*)BowPart, (UPrimitiveComponent*)BowStringA, (UPrimitiveComponent*)BowStringB, (UPrimitiveComponent*)NockArrow })
	{
		P->SetVisibility(false);
	}
}

void ACMHero::TickBow(float DeltaSeconds)
{
	if (!BowPart) return;
	const bool bBowAct = ActKind == ActBow && ActTime >= 0.f;
	// Shown from the start of the shot until a moment after it.
	if (bBowAct) { BowShownTime = 0.25f; }
	else { BowShownTime -= DeltaSeconds; }
	// A show key in a playing clip (BowShot) overrides the game's choice for the bow and arrow.
	const bool bClipBow = ClipShown.Contains(TEXT("Bow")) || bAnimPreview;
	const bool bClipArrow = ClipShown.Contains(TEXT("Arrow")) || bAnimPreview;
	const bool bShow = bClipBow ? BowPart->IsVisible() : (bBowAct || BowShownTime > 0.f);
	if (!bClipBow) { BowPart->SetVisibility(bShow); }
	BowStringA->SetVisibility(bShow);
	BowStringB->SetVisibility(bShow);
	if (!bShow) { if (!bClipArrow) { NockArrow->SetVisibility(false); } return; }

	// The release: on the BowShot clip's "Release" event (or at the end of a clip that has none);
	// without the clip, 0.3 s into the shot.
	const bool bClipShot = BowClipActive();
	if (bBowAct && bArrowPending)
	{
		if (!bClipShot) { if (ActTime >= 0.30f) { ReleaseArrow(); } }
		else if (const CMAnim::FClip* BC = CMAnim::FLibrary::Get().Find(TEXT("Hero"), TEXT("BowShot")))
		{
			const bool bHasRelease = BC->Events.ContainsByPredicate([](const CMAnim::FAnimEvent& E) { return E.Name == TEXT("Release"); });
			if (!bHasRelease && ActTime >= ActDuration - 0.05f) { ReleaseArrow(); }
		}
	}
	// A clip that moves the Arrow part places the nock itself; the string follows it.
	bool bClipArrowPose = false;
	if (bClipShot)
	{
		if (const CMAnim::FClip* BC = AnimOver.CurrentClip())
		{
			if (const CMAnim::FTrack* T = BC->Tracks.Find(TEXT("Arrow"))) { bClipArrowPose = T->Has(CMAnim::X) || T->Has(CMAnim::Y) || T->Has(CMAnim::Z); }
		}
	}

	const float Unit = BodyVoxelSize;
	const FVector Top = BowTip(true, Unit), Bot = BowTip(false, Unit);
	const FVector Rest((Top.X + Bot.X) * 0.5f, 0.f, 0.f);
	FVector Nock = Rest;
	if (bClipArrowPose && bArrowPending)
	{
		Nock = NockArrow->GetRelativeLocation();
	}
	else if (bArrowPending && bBowAct)
	{
		// Drawn: the nocking point follows the right hand, never forward of the rest line and
		// never further than a full draw.
		const FTransform BT = BowPart->GetComponentTransform();
		const FVector Hand = BT.InverseTransformPosition(HandR ? HandR->GetComponentLocation() : GetActorLocation());
		FVector Pull = Hand - Rest;
		Pull.X = FMath::Min(Pull.X, 0.f);
		Pull = Pull.GetClampedToMaxSize(Unit * 14.f);
		const float Draw = FMath::SmoothStep(0.05f, 0.24f, ActTime);
		Nock = Rest + Pull * Draw;
	}
	else if (BowSnapTime >= 0.f)
	{
		// Released: the string snaps forward past straight and quivers to a stop.
		BowSnapTime += DeltaSeconds;
		const float A = Unit * 2.2f * FMath::Exp(-BowSnapTime * 14.f) * FMath::Cos(BowSnapTime * 95.f);
		Nock = Rest + FVector(A, 0.f, 0.f);
		if (BowSnapTime > 0.6f) { BowSnapTime = -1.f; }
	}
	auto Stretch = [&](UProceduralMeshComponent* P, const FVector& From, const FVector& To)
	{
		const FVector D = To - From;
		const float Len = D.Size();
		P->SetRelativeLocation(From);
		P->SetRelativeRotation(FRotationMatrix::MakeFromZ(Len > 0.01f ? D / Len : FVector::UpVector).Rotator());
		P->SetRelativeScale3D(FVector(0.35f, 0.35f, FMath::Max(0.01f, Len / Unit)));
	};
	Stretch(BowStringA, Top, Nock);
	Stretch(BowStringB, Bot, Nock);
	if (!bClipArrow) { NockArrow->SetVisibility(bArrowPending && bBowAct); }
	if (!bAnimPreview && !bClipArrowPose)
	{
		// Nock on the string, the point out past the grip.
		const FVector Dir = (FVector(Unit * 0.5f, 0.f, 0.f) - Nock).GetSafeNormal();
		NockArrow->SetRelativeLocationAndRotation(Nock, Dir.Rotation());
	}
}

static TAutoConsoleVariable<float> CVarLockRange(TEXT("cm.Lock.Range"), 1850.f,
	TEXT("v0.8.0: how far auto lock-on reaches for an enemy, in cm (was 1300: Matt wanted it to pick enemies up earlier)."));

AActor* ACMHero::FindLockTarget() const
{
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	// v0.7.8: off, auto, or only while L1 / Left Alt is held.
	if (GI && (GI->LockOnMode == 0 || (GI->LockOnMode == 2 && !bLockHeld))) return nullptr;
	// The nearest living enemy within about 18 m (cm.Lock.Range) and 70 degrees either side of where he faces.
	const float Range = CVarLockRange.GetValueOnGameThread();
	const FVector Me = GetActorLocation();
	const FVector Fwd = FacingVector();
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(70.f));
	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		ACMEnemy* E = *It;
		if (!E || E->IsDead() || E->IsHidden()) continue;
		const FVector D = E->GetActorLocation() - Me;
		const float Dist = D.Size2D();
		if (Dist > Range || Dist < 1.f || FMath::Abs(D.Z) > 500.f) continue;
		const float Cos = FVector::DotProduct(D.GetSafeNormal2D(), Fwd);
		if (Cos < CosCone) continue;
		// Nearest first, with a nudge toward what is straight ahead.
		const float Score = Dist * (1.f + 0.6f * (1.f - Cos));
		if (Score < BestScore) { BestScore = Score; Best = E; }
	}
	// v0.8.0: an enemy with weak points (the Snapper's crystals) hands the lock to the weak point
	// most in front of him; he picks another by turning.
	if (ACMEnemy* E = Cast<ACMEnemy>(Best))
	{
		if (ACMWeakPoint* WP = ACMWeakPoint::BestFor(E, Me, Fwd)) { return WP; }
	}
	return Best;
}

FVector ACMHero::AimDirection(const FVector& From, AActor*& OutTarget) const
{
	OutTarget = FindLockTarget();
	if (!OutTarget) { return FacingVector(); }
	// Aim at the target's middle, level-ish so shots don't dive into the ground.
	FVector To = OutTarget->GetActorLocation();
	FVector D = To - From;
	// A weak point high on a big body: aim straight at it (up the shell); anything else level-ish.
	if (!OutTarget->IsA<ACMWeakPoint>()) { D.Z = FMath::Clamp(D.Z, -0.25f * D.Size2D(), 0.25f * D.Size2D()); }
	return D.GetSafeNormal();
}

void ACMHero::ReleaseArrow()
{
	if (!bArrowPending) return;
	bArrowPending = false;
	BowSnapTime = 0.f;
	if (NockArrow && !bAnimPreview && !ClipShown.Contains(TEXT("Arrow"))) { NockArrow->SetVisibility(false); }
	CMSfx::Play(this, TEXT("BowRelease"), 0.7f);
	if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("WatchArrow"), 8.f, TEXT("hero fires the bow"), true); }
	if (bAnimPreview) return;
	// The arrow leaves from where the nocked arrow is (the Arrow part), toward the target or
	// straight ahead.
	FVector From = NockArrow ? NockArrow->GetComponentLocation() : BowPart ? BowPart->GetComponentLocation() : GetActorLocation() + FacingVector() * 50.f;
	AActor* Target = nullptr;
	const FVector Dir = AimDirection(From, Target);
	From += Dir * 30.f * HeroScale;
	const FTransform T(Dir.Rotation(), From);
	if (ACMProjectile* P = GetWorld()->SpawnActorDeferred<ACMProjectile>(ACMProjectile::StaticClass(), T, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		P->Setup(ECMProjectileKind::Arrow, GetAttackPower());
		P->SetHoming(Target); // arrows curve only toward a weak point (see ACMProjectile::Tick)
		UGameplayStatics::FinishSpawningActor(P, T);
	}
}

void ACMHero::CMLockOn(int32 On)
{
	// 0 off, 1 auto, 2 hold L1 / Left Alt.
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->LockOnMode = FMath::Clamp(On, 0, 2); }
}

bool ACMHero::BowClipActive() const
{
	return !bAnimPreview && ActKind == ActBow && ActTime >= 0.f && AnimOver.Current == TEXT("BowShot") && AnimOver.TargetWeight > 0.f;
}
