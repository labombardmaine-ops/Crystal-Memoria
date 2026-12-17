// v0.8.0: the puppy wheel's orders (Follow, Stay, Go Home), treats (Feed, Give Bone and its trick),
// the games (fetch, chase, tail-chase show), its home by the Hero's House, and taking cover in a
// fight. Each clip plays only when it exists; every option has a simple stand-in without its clips.
#include "Characters/CMPuppy.h"
#include "Characters/CMHero.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMEnemyTypes.h"
#include "CrystalMemoria.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameMode.h"
#include "Game/CMMenu.h"
#include "Game/CMPlayerController.h"
#include "Game/CMSfx.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "World/CMArea.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const FString PupRigP(TEXT("Puppy"));
	const FName PHeadP(TEXT("Head"));
	constexpr float RunSpeed = 560.f, TrotSpeed = 300.f;
	/** Puppy food keeps it "well fed" this long (game seconds of play). */
	constexpr float FedFor = 300.f;

	bool HasPupClip(FName C) { return !C.IsNone() && CMAnim::FLibrary::Get().Find(PupRigP, C) != nullptr; }
	float PupClipLen(FName C, float Default)
	{
		const CMAnim::FClip* Cl = CMAnim::FLibrary::Get().Find(PupRigP, C);
		return Cl ? FMath::Max(0.4f, Cl->Duration) : Default;
	}
	UCMMenu* MenuOf(const ACMHero* H)
	{
		const ACMPlayerController* PC = H ? Cast<ACMPlayerController>(H->GetController()) : nullptr;
		return PC ? PC->GetMenu() : nullptr;
	}
	float PlayTimeOf(const UObject* O)
	{
		const UCMGameInstance* GI = O ? Cast<UCMGameInstance>(UGameplayStatics::GetGameInstance(O)) : nullptr;
		return GI ? GI->PlayTime : 0.f;
	}
}

// ---------------------------------------------------------------------------------------------
// Walking on its own (off the hero's trail)
// ---------------------------------------------------------------------------------------------

bool ACMPuppy::IsWaterAt(const FVector& P) const
{
	const ACMArea* Area = GetArea();
	if (!Area) return false;
	const FIntPoint T = Area->WorldToTile(P);
	const TCHAR Ter = Area->GetMap().TerrainAt(T.X, T.Y);
	if (Ter != TEXT('W') && Ter != TEXT('w')) return false;
	// A bridge or boardwalk over the water stands well above its surface.
	return P.Z < Area->TileToWorld(T).Z + 20.f;
}

bool ACMPuppy::CanStandAt(const FVector& From, const FVector& To, float& OutZ) const
{
	float Z;
	if (!GroundAt(FVector(To.X, To.Y, From.Z), Z)) return false;
	if (Z - From.Z > 40.f || From.Z - Z > 60.f) return false;
	const FVector P(To.X, To.Y, Z);
	if (IsDeepAt(P) || IsWaterAt(P)) return false;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyWalk), false, this);
	if (const AActor* H = Hero.Get()) { Q.AddIgnoredActor(H); }
	if (GetWorld()->LineTraceTestByObjectType(From + FVector(0, 0, 35.f), P + FVector(0, 0, 35.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return false;
	OutZ = Z;
	return true;
}

bool ACMPuppy::PathClear(const FVector& From, const FVector& To, float MaxStep) const
{
	const float Len = FVector::Dist2D(From, To);
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 50.f));
	FVector Cur = From;
	for (int32 I = 1; I <= N; ++I)
	{
		const FVector Next = FMath::Lerp(From, To, (float)I / N);
		float Z;
		if (!CanStandAt(Cur, Next, Z)) return false;
		Cur = FVector(Next.X, Next.Y, Z);
	}
	return true;
}

bool ACMPuppy::StepToward(const FVector& Target, float WantSpeed, float Dt, float Accept)
{
	const FVector Me = GetActorLocation();
	const FVector To = (Target - Me) * FVector(1, 1, 0);
	const float Dist = To.Size();
	if (Dist <= Accept)
	{
		Speed = FMath::FInterpTo(Speed, 0.f, Dt, 10.f);
		if (Speed < 8.f) { Speed = 0.f; }
		StuckTime = 0.f;
		return true;
	}
	// Ease in near the end.
	const float Want = FMath::Min(WantSpeed, 80.f + Dist * 3.f);
	Speed = FMath::FInterpTo(Speed, Want, Dt, Want > Speed ? 5.f : 9.f);
	const float Step = FMath::Min(Dist, Speed * Dt);
	const FVector Dir = To / Dist;
	bool bMoved = false;
	for (const float Ang : { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f })
	{
		const FVector D = Dir.RotateAngleAxis(Ang, FVector::UpVector);
		const FVector Next = Me + D * FMath::Max(Step, 1.f);
		float Z;
		if (!CanStandAt(Me, Next, Z)) continue;
		SetActorLocation(FVector(Next.X, Next.Y, Z));
		Yaw = FMath::FixedTurn(Yaw, D.Rotation().Yaw, 600.f * Dt);
		SetActorRotation(FRotator(0, Yaw, 0));
		bMoved = true;
		break;
	}
	if (!bMoved) { StuckTime += Dt; Speed = FMath::FInterpTo(Speed, 0.f, Dt, 12.f); }
	else { StuckTime = FMath::Max(0.f, StuckTime - Dt * 0.5f); }
	return false;
}

// ---------------------------------------------------------------------------------------------
// The wheel
// ---------------------------------------------------------------------------------------------

FName ACMPuppy::ActivityName() const
{
	static const TCHAR* Names[] = { TEXT("None"), TEXT("Rejoin"), TEXT("GoHome"), TEXT("Eat"), TEXT("Trick"), TEXT("Chew"), TEXT("Fetch"), TEXT("Chase"), TEXT("TailShow"), TEXT("Cover"), TEXT("Snuggle"), TEXT("Swim"), TEXT("Gather") };
	return FName(Names[(int32)Activity]);
}

bool ACMPuppy::IsAtHomeSpot() const
{
	return Order == EOrder::Home && bHaveBed && Activity == EAct::None && FVector::Dist2D(GetActorLocation(), BedSpot) < 90.f;
}

FString ACMPuppy::CmdBlocked(const ACMHero* H, ECmd C) const
{
	if (!H) return TEXT("Not now");
	if (bFightNear) return TEXT("Not now");
	switch (C)
	{
	case ECmd::Feed:
		if (H->PuppyFood <= 0) return TEXT("No food");
		if (PlayTimeOf(this) < (Cast<UCMGameInstance>(UGameplayStatics::GetGameInstance(this)) ? Cast<UCMGameInstance>(UGameplayStatics::GetGameInstance(this))->PupFedUntil : 0.f)) return TEXT("Not hungry");
		return FString();
	case ECmd::Bone:
		if (H->Bones <= 0) return TEXT("No bones");
		return FString();
	case ECmd::Home:
		if (Order == EOrder::Home) return TEXT("Already home");
		return FString();
	case ECmd::Follow:
		// v0.8.0 (Matt): home worn out, it rests a while first.
		if (Order == EOrder::Home && H->PupStats.bTiredHome && H->PupStats.Need(ECMPupNeed::Energy) < CMPup::CallFromEnergy) return TEXT("Too tired");
		return FString();
	case ECmd::Play:
		if (H->PupStats.Need(ECMPupNeed::Energy) < CMPup::TiredBelow + 5.f) return TEXT("Too tired");
		return FString();
	default:
		return FString();
	}
}

void ACMPuppy::OnHeroInteract(ACMHero* H)
{
	if (!H) return;
	// The ball lies at his feet after a fetch: throw it again (three throws a game).
	if (Activity == EAct::Fetch && Phase == 5 && ThrowsForTest < 3)
	{
		FVector Spot;
		if (FindThrowSpot(H, Spot))
		{
			ActTarget = Spot;
			Phase = 0; PhaseTime = 0.f;
			SetBall(EBall::Held);
			H->ThrowBallFor(this, Spot);
			return;
		}
		// Nowhere clear to throw from here: the game ends happily rather than the wheel popping up.
		UE_LOG(LogCrystal, Log, TEXT("Puppy fetch: no clear throw from here, game over"));
		EndActivity(H, true);
		return;
	}
	if (UCMMenu* M = MenuOf(H)) { M->OpenPupWheel(this); }
}

void ACMPuppy::SetOrder(EOrder O, ACMHero* H)
{
	Order = O;
	if (H) { H->PuppyOrder = (int32)O; }
	UE_LOG(LogCrystal, Log, TEXT("Puppy: order %s"), O == EOrder::Follow ? TEXT("Follow") : O == EOrder::Stay ? TEXT("Stay") : TEXT("Home"));
}

void ACMPuppy::Command(ACMHero* H, ECmd C)
{
	if (!H) return;
	const FString Why = CmdBlocked(H, C);
	if (!Why.IsEmpty()) { UE_LOG(LogCrystal, Log, TEXT("Puppy wheel: %d refused (%s)"), (int32)C, *Why); return; }
	// Whatever it was doing stops (a game, a trick, a treat), then the new choice.
	if (Activity != EAct::None && Activity != EAct::Cover) { EndActivity(H, false); }
	UE_LOG(LogCrystal, Log, TEXT("Puppy wheel: %s"), C == ECmd::Follow ? TEXT("Follow") : C == ECmd::Stay ? TEXT("Stay") : C == ECmd::Home ? TEXT("Go Home")
		: C == ECmd::Feed ? TEXT("Feed") : C == ECmd::Bone ? TEXT("Give Bone") : C == ECmd::Pet ? TEXT("Pet") : TEXT("Play"));
	switch (C)
	{
	case ECmd::Follow:
		H->PupGesture(TEXT("Whistle"));
		H->PupStats.bTiredHome = false;
		SetOrder(EOrder::Follow, H);
		bAway = false;
		SetActorHiddenInGame(false);
		if (CanMakeSound(H)) { Yip(); }
		StartActivity(EAct::Rejoin, H);
		break;
	case ECmd::Stay:
		H->PupGesture(TEXT("PointStay"));
		SetOrder(EOrder::Stay, H);
		Speed = 0.f;
		SetMode(EMode::Sit);
		HeroStill = 0.f;
		break;
	case ECmd::Home:
	{
		// PointHome points about 80 degrees to his right: turn him so home is on that side.
		SetupHome();
		const FVector HomeDir = bHaveBed ? (BedSpot - HeroFeet(H)) : (GetActorLocation() - HeroFeet(H));
		if (!HomeDir.IsNearlyZero(1.f) && H->HasClip(TEXT("PointHome"))) { H->TurnToYaw(HomeDir.Rotation().Yaw - 80.f); }
		H->PupGesture(TEXT("PointHome"));
		SetOrder(EOrder::Home, H);
		if (CanMakeSound(H)) { Yip(); }
		StartActivity(EAct::GoHome, H);
		break;
	}
	case ECmd::Feed:
		H->PuppyFood = FMath::Max(0, H->PuppyFood - 1);
		if (UCMGameInstance* GI = Cast<UCMGameInstance>(UGameplayStatics::GetGameInstance(this))) { GI->PupFedUntil = GI->PlayTime + FedFor; }
		StartActivity(EAct::Eat, H);
		BeginTreat(H, TEXT("Food"));
		break;
	case ECmd::Bone:
		H->Bones = FMath::Max(0, H->Bones - 1);
		StartActivity(EAct::Trick, H);
		break;
	case ECmd::Pet:
		H->PetPuppy(this);
		break;
	case ECmd::Play:
		StartGame(H);
		break;
	default: break;
	}
}

void ACMPuppy::PetPlain(ACMHero* H)
{
	PetTime = 0.f;
	PetLength = 1.4f;
	if (Mode == EMode::Sleep || Mode == EMode::LieDown || Mode == EMode::Scratch) { SetMode(EMode::Sit); }
	if (H) { Yaw = (HeroFeet(H) - GetActorLocation()).Rotation().Yaw; SetActorRotation(FRotator(0, Yaw, 0)); }
	if (CanMakeSound(H)) { Yip(); } else { AnimOver.Play(FName(TEXT("Bark")), true); }
	for (int32 I = 0; I < 3; ++I) { SpawnHeart(); }
	AddNeed(ECMPupNeed::Love, CMPup::PetLove);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: petted"));
}

// ---------------------------------------------------------------------------------------------
// Activities
// ---------------------------------------------------------------------------------------------

TArray<FName> ACMPuppy::TrickList()
{
	TArray<FName> L;
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
	for (const FString& K : Lib.Keys())
	{
		FString Rig, Clip;
		if (!K.Split(TEXT("/"), &Rig, &Clip) || Rig != PupRigP || !Clip.StartsWith(TEXT("Trick"))) continue;
		if (Lib.Find(PupRigP, FName(*Clip))) { L.AddUnique(FName(*Clip)); }
	}
	for (const TCHAR* C : { TEXT("Sit"), TEXT("Bark"), TEXT("TailChase"), TEXT("PlayBow"), TEXT("Celebrate") })
	{
		if (HasPupClip(C)) { L.AddUnique(FName(C)); }
	}
	L.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	return L;
}

void ACMPuppy::StartActivity(EAct A, ACMHero* H)
{
	Activity = A;
	Phase = 0;
	ActTime = PhaseTime = 0.f;
	StuckTime = 0.f;
	PetTime = -1.f;
	if (Mode == EMode::Sleep || Mode == EMode::LieDown || Mode == EMode::Scratch) { SetMode(EMode::Stand); }
	switch (A)
	{
	case EAct::Eat:
		EnsureProps();
		break;
	case EAct::Trick:
	{
		TArray<FName> L = TrickList();
		if (L.Num() > 1) { L.Remove(LastTrick); }
		LastTrick = L.Num() ? L[FMath::RandRange(0, L.Num() - 1)] : NAME_None;
		++TricksForTest;
		UE_LOG(LogCrystal, Log, TEXT("Puppy trick: %s (of %d)"), LastTrick.IsNone() ? TEXT("spin (no trick clips)") : *LastTrick.ToString(), TrickList().Num());
		if (H) { Yaw = (HeroFeet(H) - GetActorLocation()).Rotation().Yaw; SetActorRotation(FRotator(0, Yaw, 0)); }
		if (!LastTrick.IsNone()) { AnimOver.Play(LastTrick, true); }
		break;
	}
	default: break;
	}
}

void ACMPuppy::EndActivity(ACMHero* H, bool bRejoin)
{
	const EAct Was = Activity;
	Activity = EAct::None;
	Phase = 0;
	ShowQueue.Reset();
	if (BallState != EBall::Hidden)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(BallLocation(), 4, 30.f, 3.f, 0.3f); }
		SetBall(EBall::Hidden);
	}
	if (BoneMesh) { BoneMesh->SetVisibility(false); }
	if (BowlMesh) { BowlMesh->SetVisibility(false); }
	if (HandBone) { HandBone->SetVisibility(false); }
	TreatPending = NAME_None;
	if (H && H->IsThrowingBallFor(this)) { H->CancelBallThrow(); }
	UE_LOG(LogCrystal, Log, TEXT("Puppy: %s ends"), *FName(Was == EAct::None ? TEXT("None") : Was == EAct::Fetch ? TEXT("fetch") : Was == EAct::Chase ? TEXT("chase") : Was == EAct::TailShow ? TEXT("tail-chase show")
		: Was == EAct::Swim ? TEXT("swim") : Was == EAct::Cover ? TEXT("cover") : Was == EAct::Eat ? TEXT("eating") : Was == EAct::Chew || Was == EAct::Trick ? TEXT("bone") : Was == EAct::GoHome ? TEXT("going home") : TEXT("rejoin")).ToString());
	if (bRejoin && H && Order == EOrder::Follow)
	{
		Activity = EAct::Rejoin;
		ActTime = PhaseTime = 0.f;
	}
}

void ACMPuppy::StartGame(ACMHero* H)
{
	static const FName Games[] = { FName(TEXT("Fetch")), FName(TEXT("Chase")), FName(TEXT("TailShow")) };
	TArray<FName> Pick;
	for (const FName G : Games) { if (G != PrevGameForPick) { Pick.Add(G); } }
	FName G = !ForceGame.IsNone() ? ForceGame : Pick[FMath::RandRange(0, Pick.Num() - 1)];
	ForceGame = NAME_None;
	FVector Spot = FVector::ZeroVector;
	if (G == TEXT("Fetch") && !FindThrowSpot(H, Spot))
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy game: no safe spot to throw the ball here, another game"));
		G = PrevGameForPick == TEXT("Chase") ? FName(TEXT("TailShow")) : FName(TEXT("Chase"));
	}
	PrevGameForPick = G;
	LastGame = G;
	UE_LOG(LogCrystal, Log, TEXT("Puppy game: %s"), *G.ToString());
	if (G == TEXT("Fetch"))
	{
		StartActivity(EAct::Fetch, H);
		ThrowsForTest = 0;
		ActTarget = Spot;
		EnsureProps();
		SetBall(EBall::Held);
		H->ThrowBallFor(this, Spot);
	}
	else if (G == TEXT("Chase"))
	{
		StartActivity(EAct::Chase, H);
		AnimOver.Play(FName(TEXT("PlayBow")), true);
		if (CanMakeSound(H)) { Yip(false); }
	}
	else
	{
		StartActivity(EAct::TailShow, H);
		ShowQueue.Reset();
		for (const TCHAR* C : { TEXT("TailChase"), TEXT("Celebrate"), TEXT("TailChase"), TEXT("PlayBow") }) { ShowQueue.Add(C); }
		ShowNext = 0.f;
	}
}

bool ACMPuppy::FindThrowSpot(const ACMHero* H, FVector& Out) const
{
	if (!H) return false;
	const FVector F = HeroFeet(H);
	const FVector Fwd = H->GetFacing().GetSafeNormal2D().IsNearlyZero() ? FVector(1, 0, 0) : H->GetFacing().GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyThrow), false, this);
	Q.AddIgnoredActor(H);
	// 6-10 m first; a shorter toss only when nothing that long is clear (a narrow lane).
	for (const float Dist : { 800.f, 700.f, 900.f, 600.f, 1000.f, 480.f, 380.f })
	{
		for (const float Ang : { 0.f, 20.f, -20.f, 40.f, -40.f, 65.f, -65.f, 90.f, -90.f, 115.f, -115.f, 140.f, -140.f, 160.f, -160.f, 180.f })
		{
			const FVector D = Fwd.RotateAngleAxis(Ang, FVector::UpVector);
			const FVector T = F + D * Dist;
			float Z;
			if (!GroundAt(FVector(T.X, T.Y, F.Z), Z) || FMath::Abs(Z - F.Z) > 60.f) continue;
			const FVector TG(T.X, T.Y, Z);
			// It rolls on a little: that has to be dry, level ground too.
			const FVector Roll = TG + D * 70.f;
			float RZ;
			if (!GroundAt(FVector(Roll.X, Roll.Y, Z), RZ) || FMath::Abs(RZ - Z) > 30.f || IsWaterAt(FVector(Roll.X, Roll.Y, RZ)) || IsDeepAt(FVector(Roll.X, Roll.Y, RZ))) continue;
			// Nothing in the way of the flight (low, and at the top of the arc), and a walk for the puppy.
			if (GetWorld()->LineTraceTestByObjectType(F + FVector(0, 0, 60.f), TG + FVector(0, 0, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
			const FVector Mid = (F + TG) * 0.5f + FVector(0, 0, Dist * 0.22f);
			if (GetWorld()->LineTraceTestByObjectType(F + FVector(0, 0, 60.f), Mid, FCollisionObjectQueryParams(ECC_WorldStatic), Q)
				|| GetWorld()->LineTraceTestByObjectType(Mid, TG + FVector(0, 0, 40.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
			if (!PathClear(F, Roll)) continue;
			Out = TG;
			return true;
		}
	}
	return false;
}

void ACMPuppy::LaunchBall(const FVector& From)
{
	if (Activity != EAct::Fetch) return;
	BallFrom = From;
	BallTo = ActTarget;
	BallDur = FMath::Clamp(FVector::Dist2D(From, BallTo) / 900.f, 0.55f, 1.2f);
	BallTime = 0.f;
	BallBounces = 0;
	SetBall(EBall::Flying);
	Phase = 1; PhaseTime = 0.f;
	++ThrowsForTest;
	CMSfx::PlayAt(this, TEXT("UIMove"), From, 0.25f, 0.7f, 0.05f);
	UE_LOG(LogCrystal, Log, TEXT("Puppy fetch: throw %d, %.0f cm"), ThrowsForTest, FVector::Dist2D(From, BallTo));
}

FVector ACMPuppy::BallLocation() const
{
	return BallMesh ? BallMesh->GetComponentLocation() : GetActorLocation();
}

void ACMPuppy::SetBall(EBall S)
{
	EnsureProps();
	BallState = S;
	if (!BallMesh) return;
	BallMesh->SetVisibility(S != EBall::Hidden);
	if (S == EBall::Carried)
	{
		if (UProceduralMeshComponent* Hd = Parts.FindRef(PHeadP))
		{
			BallMesh->SetUsingAbsoluteLocation(false);
			BallMesh->AttachToComponent(Hd, FAttachmentTransformRules::KeepRelativeTransform);
			BallMesh->SetRelativeLocation(FVector(30.f, 0.f, 0.f));
		}
	}
	else if (BallMesh->GetAttachParent() != Root)
	{
		const FVector At = BallMesh->GetComponentLocation();
		BallMesh->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
		BallMesh->SetUsingAbsoluteLocation(true);
		BallMesh->SetWorldLocation(At);
	}
	else { BallMesh->SetUsingAbsoluteLocation(true); }
}

void ACMPuppy::TickBall(float Dt)
{
	if (!BallMesh) return;
	switch (BallState)
	{
	case EBall::Held:
		if (const ACMHero* H = Hero.Get()) { BallMesh->SetWorldLocation(H->HandLocation()); }
		break;
	case EBall::Flying:
	{
		BallTime += Dt;
		const float U = FMath::Clamp(BallTime / BallDur, 0.f, 1.f);
		const float Arc = FVector::Dist2D(BallFrom, BallTo) * 0.22f;
		FVector P = FMath::Lerp(BallFrom, BallTo + FVector(0, 0, 5.f), U);
		P.Z += FMath::Sin(U * PI) * Arc;
		BallMesh->SetWorldLocation(P);
		BallMesh->AddWorldRotation(FRotator(-720.f * Dt, 0, 0));
		if (U >= 1.f)
		{
			// Lands, bounces twice and rolls on a little.
			const FVector Dir = (BallTo - BallFrom).GetSafeNormal2D();
			BallVel = Dir * 260.f + FVector(0, 0, 260.f);
			BallState = EBall::Rolling;
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(BallTo, 3, 30.f, 2.5f, 0.3f); }
		}
		break;
	}
	case EBall::Rolling:
	{
		FVector P = BallMesh->GetComponentLocation();
		BallVel.Z -= 1400.f * Dt;
		FVector Next = P + BallVel * Dt;
		float Z;
		if (!GroundAt(FVector(Next.X, Next.Y, P.Z), Z) || IsWaterAt(FVector(Next.X, Next.Y, Z)) || Z > P.Z + 15.f) { Next = FVector(P.X, P.Y, Next.Z); BallVel.X = BallVel.Y = 0.f; Z = P.Z - 5.f; GroundAt(P, Z); }
		if (Next.Z <= Z + 5.f)
		{
			Next.Z = Z + 5.f;
			if (BallBounces < 2 && BallVel.Z < -120.f) { BallVel.Z = -BallVel.Z * 0.4f; ++BallBounces; }
			else { BallVel.Z = 0.f; BallVel *= FMath::Max(0.f, 1.f - 3.f * Dt); }
		}
		BallMesh->SetWorldLocation(Next);
		BallMesh->AddWorldRotation(FRotator(-BallVel.Size2D() * 1.5f * Dt, 0, 0));
		if (BallVel.Z == 0.f && BallVel.Size2D() < 12.f) { BallState = EBall::Resting; }
		break;
	}
	default: break;
	}
}

void ACMPuppy::EnsureProps()
{
	if (BallMesh) return;
	using namespace CMPal;
	auto Make = [this](const TCHAR* Name, const FCMVoxelGrid& G, float VS) -> UProceduralMeshComponent*
	{
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, Name);
		M->SetupAttachment(Root);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(true);
		M->RegisterComponent();
		CMVoxelMesher::BuildSection(M, 0, G, VS, FVector(-G.SX * 0.5f * VS, -G.SY * 0.5f * VS, -G.SZ * 0.5f * VS), false, Material);
		M->SetUsingAbsoluteLocation(true);
		M->SetVisibility(false);
		return M;
	};
	// A red ball with a cream band (5 voxels across, 9 cm).
	{
		FCMVoxelGrid G(5, 5, 5);
		for (int32 Z = 0; Z < 5; ++Z) for (int32 Y = 0; Y < 5; ++Y) for (int32 X = 0; X < 5; ++X)
		{
			const float D = FVector(X - 2.f, Y - 2.f, Z - 2.f).Size();
			if (D <= 2.45f) { G.Set(X, Y, Z, Z == 2 ? Linen : (D > 2.f && (X + Y + Z) % 3 == 0 ? HeartDark : Heart)); }
		}
		BallMesh = Make(TEXT("PupBall"), G, 1.8f);
	}
	// A bone (held crosswise in the mouth).
	{
		FCMVoxelGrid G(3, 11, 3);
		G.Box(1, 1, 1, 1, 9, 1, Linen);
		for (const int32 Y : { 0, 1, 9, 10 }) { G.Box(0, Y, 0, 2, Y, 2, Linen); G.Set(1, Y, 1, Ivory); }
		G.Set(0, 0, 0, Empty); G.Set(2, 0, 2, Empty); G.Set(0, 10, 2, Empty); G.Set(2, 10, 0, Empty);
		BoneMesh = Make(TEXT("PupBone"), G, 1.6f);
		HandBone = Make(TEXT("PupHandBone"), G, 1.6f);
		if (UProceduralMeshComponent* Hd = Parts.FindRef(PHeadP))
		{
			BoneMesh->SetUsingAbsoluteLocation(false);
			BoneMesh->AttachToComponent(Hd, FAttachmentTransformRules::KeepRelativeTransform);
			BoneMesh->SetRelativeLocation(FVector(29.f, 0.f, 1.f));
		}
	}
	// A little food bowl with kibble.
	{
		FCMVoxelGrid G(9, 9, 4);
		for (int32 Y = 0; Y < 9; ++Y) for (int32 X = 0; X < 9; ++X)
		{
			const float D = FVector2D(X - 4.f, Y - 4.f).Size();
			if (D > 4.4f) continue;
			G.Set(X, Y, 0, ClothBlue);
			if (D > 3.2f) { G.Set(X, Y, 1, ClothBlue); G.Set(X, Y, 2, ClothBlue); }
			else if (D < 3.f) { G.Set(X, Y, 1, (X + Y) % 2 ? Bread : WoodChip); if (D < 2.f && (X * 3 + Y) % 3 == 0) { G.Set(X, Y, 2, Bread); } }
		}
		BowlMesh = Make(TEXT("PupBowl"), G, 2.2f);
	}
}

void ACMPuppy::TickOrder(ACMHero* H, float Dt)
{
	if (!bOrderSynced)
	{
		bOrderSynced = true;
		Order = (EOrder)FMath::Clamp(H->PuppyOrder, 0, 2);
		SetupHome();
		if (Order == EOrder::Home)
		{
			if (bHaveBed)
			{
				// Arriving in town (or loading a file) while it lives at home: it is on its bed.
				float Z;
				const FVector At = GroundAt(BedSpot, Z) ? FVector(BedSpot.X, BedSpot.Y, Z) : BedSpot;
				SetActorLocation(At);
				bPlaced = true;
				SetMode(EMode::Sit);
				UE_LOG(LogCrystal, Log, TEXT("Puppy: at home on its bed"));
			}
			else
			{
				bAway = true;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: at home in Tidewell (not here)"));
			}
		}
	}
	SetActorHiddenInGame(bAway);

	// A fight: a bark of alarm, then off to cover (following); waiting or at home it only cowers.
	if (bHolding || bAway) return;
	if (bFightNear)
	{
		FightCalm = 0.f;
		FightLength += Dt;
		if (Order == EOrder::Follow && Activity != EAct::Cover)
		{
			if (Activity != EAct::None && Activity != EAct::Rejoin) { EndActivity(H, false); }
			if (UCMMenu* M = MenuOf(H); M && M->IsPupWheelOpen()) { M->Close(); }
			Activity = EAct::Cover;
			Phase = 0; ActTime = PhaseTime = 0.f;
			bAtCover = false;
			CoverPickTime = -100.f;
			FightLength = 0.f;
			UE_LOG(LogCrystal, Log, TEXT("Puppy: a fight, taking cover"));
		}
		else if (Order != EOrder::Follow && Activity != EAct::Cover && NearestEnemy < 900.f)
		{
			if (Activity != EAct::None) { EndActivity(H, false); }
			React(TEXT("Cower"), 6.f, TEXT("fight near its spot"));
		}
	}
	else if (Activity == EAct::Cover)
	{
		FightCalm += Dt;
		if (FightCalm >= 2.f)
		{
			bAtCover = false;
			const bool bBig = FightLength > 20.f;
			UE_LOG(LogCrystal, Log, TEXT("Puppy: the fight is over (%.0f s), back to the hero"), FightLength);
			Activity = EAct::Rejoin;
			Phase = 0; ActTime = PhaseTime = 0.f;
			// v0.8.0 (Matt): done hiding, it does its best to bring him the coins and hearts left lying about.
			GatherSkip.Reset();
			if (ACMPickup* First = FindGatherTarget(H))
			{
				Activity = EAct::Gather;
				GatherTarget = First;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: gathering what the fight left"));
			}
			ResetReactions();
			React(bBig && HasPupClip(TEXT("Celebrate")) ? FName(TEXT("Celebrate")) : FName(TEXT("HappyHop")), 0.f, TEXT("fight over"));
		}
	}
}

bool ACMPuppy::PickCover(ACMHero* H)
{
	CoverPickTime = GetWorld()->GetTimeSeconds();
	const FVector HF = HeroFeet(H);
	// Where the fight is: the enemies near him.
	FVector Sum = FVector::ZeroVector; int32 N = 0;
	TArray<FVector> Foes;
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden() || It->IsA(ACMCrystalSnapper::StaticClass())) continue;
		if (FVector::Dist2D(It->GetActorLocation(), HF) > 1400.f) continue;
		Sum += It->GetActorLocation(); ++N; Foes.Add(It->GetActorLocation());
	}
	if (N == 0) { Sum = NearestEnemyAt; N = 1; Foes.Add(NearestEnemyAt); }
	FightCenter = Sum / N;
	FVector Away = (HF - FightCenter).GetSafeNormal2D();
	if (Away.IsNearlyZero()) { Away = -H->GetFacing().GetSafeNormal2D(); }
	const FVector Me = GetActorLocation();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyCover), false, this);
	Q.AddIgnoredActor(H);
	float Best = -1e9f; FVector BestP = FVector::ZeroVector; bool bBestCover = false;
	for (const float R : { 350.f, 500.f, 650.f, 800.f, 950.f, 1100.f })
	{
		for (float Ang = -90.f; Ang <= 90.f; Ang += 22.5f)
		{
			const FVector C0 = HF + Away.RotateAngleAxis(Ang, FVector::UpVector) * R;
			float Z;
			if (!GroundAt(FVector(C0.X, C0.Y, HF.Z), Z) || FMath::Abs(Z - HF.Z) > 120.f) continue;
			const FVector C(C0.X, C0.Y, Z);
			if (IsDeepAt(C) || IsWaterAt(C)) continue;
			bool bNearFoe = false;
			for (const FVector& F : Foes) { if (FVector::Dist2D(F, C) < 550.f) { bNearFoe = true; break; } }
			if (bNearFoe) continue;
			// Never on the enemies' side of him.
			if (FVector::DotProduct((C - HF).GetSafeNormal2D(), (FightCenter - HF).GetSafeNormal2D()) > 0.1f) continue;
			// Cover: something solid between the fight and the spot, close to the spot.
			FHitResult Hit;
			const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, FightCenter + FVector(0, 0, 50.f), C + FVector(0, 0, 30.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
			const bool bCover = bHit && FVector::Dist2D(Hit.ImpactPoint, C) < 260.f;
			const bool bStandOff = !bCover && R >= 800.f && R <= 1000.f;
			if (!bCover && !bStandOff) continue;
			if (!PathClear(Me, C)) continue;
			const float Score = (bCover ? 1000.f : 0.f) - FVector::Dist2D(Me, C) * 0.6f + FVector::Dist2D(FightCenter, C) * 0.2f;
			if (Score > Best) { Best = Score; BestP = C; bBestCover = bCover; }
		}
	}
	if (Best <= -1e8f)
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy: no cover or open ground to back off to, hangs back on his trail"));
		bCoverIsCover = false;
		return false;
	}
	CoverSpot = BestP;
	bCoverIsCover = bBestCover;
	bAtCover = false;
	UE_LOG(LogCrystal, Log, TEXT("Puppy: %s at %s (%.0f cm from him, %.0f from the fight)"), bBestCover ? TEXT("cover") : TEXT("stand-off"),
		*BestP.ToCompactString(), FVector::Dist2D(BestP, HF), FVector::Dist2D(BestP, FightCenter));
	return true;
}

void ACMPuppy::TickActivity(ACMHero* H, float Dt)
{
	ActTime += Dt;
	PhaseTime += Dt;
	const FVector HF = HeroFeet(H);
	const float HeroDist = FVector::Dist2D(HF, GetActorLocation());
	auto FaceHero = [&]() { if (HeroDist > 20.f) { Yaw = FMath::FixedTurn(Yaw, (HF - GetActorLocation()).Rotation().Yaw, 300.f * Dt); SetActorRotation(FRotator(0, Yaw, 0)); } };
	// Wandered too far or stuck behind something: pop back in behind him and follow.
	auto GiveUp = [&](const TCHAR* Why)
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy: %s, catches up behind him"), Why);
		EndActivity(H, false);
		bWantPop = true; PopWait = 0.f;
		Follow(H, Dt);
	};
	// Games end when he walks off.
	if ((Activity == EAct::Fetch || Activity == EAct::Chase || Activity == EAct::TailShow) && HeroDist > 1300.f && !(Activity == EAct::Fetch && Phase >= 1 && Phase <= 3))
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy game: he walked away, game over"));
		EndActivity(H, true);
		return;
	}

	switch (Activity)
	{
	case EAct::None:
		// Waiting where it was told to stay, or at home: it idles there (UpdateIdle), looking at him.
		Speed = FMath::FInterpTo(Speed, 0.f, Dt, 10.f);
		if (Speed < 5.f) { Speed = 0.f; }
		if (Order == EOrder::Home && bHaveBed && FVector::Dist2D(GetActorLocation(), BedSpot) > 120.f) { StartActivity(EAct::GoHome, H); }
		if (HeroDist < 700.f && Mode != EMode::Sleep && Mode != EMode::LieDown) { FaceHero(); }
		break;

	case EAct::Rejoin:
	{
		// Run back to him, then follow his trail again.
		if (HeroDist > 2400.f || StuckTime > 2.f) { GiveUp(TEXT("too far to run back")); return; }
		if (StepToward(HF, HeroDist > 600.f ? RunSpeed : TrotSpeed + 100.f, Dt, 170.f))
		{
			Activity = EAct::None;
			RejoinTrail(H);
			Speed = 0.f;
			UE_LOG(LogCrystal, Log, TEXT("Puppy: back with the hero"));
		}
		break;
	}

	case EAct::GoHome:
	{
		if (!bHaveBed)
		{
			// Another area: it trots off away from him and is gone (it will be on its bed in town).
			const FVector Away = (GetActorLocation() - HF).GetSafeNormal2D().IsNearlyZero() ? FVector(1, 0, 0) : (GetActorLocation() - HF).GetSafeNormal2D();
			if (Phase == 0) { ActTarget = GetActorLocation() + Away * 900.f; Phase = 1; }
			StepToward(ActTarget, RunSpeed, Dt, 30.f);
			if (PhaseTime > 2.4f || StuckTime > 1.f || (!IsOnScreen(GetActorLocation()) && PhaseTime > 0.6f))
			{
				if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(GetActorLocation(), 10, 70.f, 4.f, 0.45f); }
				bAway = true;
				Activity = EAct::None;
				Speed = 0.f;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: ran off home to Tidewell"));
			}
			break;
		}
		const float BedDist = FVector::Dist2D(GetActorLocation(), BedSpot);
		const bool bArrived = StepToward(BedSpot, BedDist > 600.f ? RunSpeed : TrotSpeed, Dt, 25.f);
		if (!bArrived && (StuckTime > 1.5f || BedDist > 3500.f) && !IsOnScreen(GetActorLocation()) && !IsOnScreen(BedSpot))
		{
			SetActorLocation(BedSpot);
			UE_LOG(LogCrystal, Log, TEXT("Puppy: skipped ahead to its bed"));
		}
		else if (!bArrived && StuckTime > 4.f)
		{
			// Truly stuck in view: a little puff and it is on its bed.
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(GetActorLocation(), 10, 70.f, 4.f, 0.45f); }
			SetActorLocation(BedSpot);
		}
		if (bArrived || FVector::Dist2D(GetActorLocation(), BedSpot) < 30.f)
		{
			Activity = EAct::None;
			Speed = 0.f;
			Yaw = BedYawFacing();
			SetActorRotation(FRotator(0, Yaw, 0));
			SetMode(EMode::Sit);
			HeroStill = 0.f;
			UE_LOG(LogCrystal, Log, TEXT("Puppy: home, on its bed"));
		}
		break;
	}

	case EAct::Eat:
		Speed = 0.f;
		if (!TreatPending.IsNone()) { FaceHero(); PhaseTime = 0.f; break; }
		if (Phase == 0 && PhaseTime > 0.3f)
		{
			Phase = 1; PhaseTime = 0.f;
			if (HasPupClip(TEXT("Eat"))) { AnimOver.Play(FName(TEXT("Eat")), true); }
		}
		if (Phase == 1 && FMath::Fmod(PhaseTime, 0.5f) < Dt && CanMakeSound(H)) { CMSfx::PlayAt(this, TEXT("Coin"), GetActorLocation(), 0.06f, 0.5f, 0.1f); }
		if (Phase == 1 && PhaseTime > FMath::Max(3.5f, HasPupClip(TEXT("Eat")) ? PupClipLen(TEXT("Eat"), 3.5f) : 0.f))
		{
			if (BowlMesh) { BowlMesh->SetVisibility(false); }
			ResetReactions();
			React(TEXT("HappyHop"), 0.f, TEXT("fed"));
			for (int32 I = 0; I < 3; ++I) { SpawnHeart(); }
			Activity = EAct::None;
			AddNeed(ECMPupNeed::Hunger, CMPup::FeedHunger);
			UE_LOG(LogCrystal, Log, TEXT("Puppy: ate, well fed"));
			if (Order == EOrder::Follow) { Activity = EAct::Rejoin; ActTime = PhaseTime = 0.f; }
		}
		break;

	case EAct::Trick:
	{
		Speed = 0.f;
		FaceHero();
		const float Len = LastTrick.IsNone() ? 1.5f : PupClipLen(LastTrick, 1.5f);
		if (PhaseTime >= FMath::Max(1.f, Len))
		{
			// The bone, its reward: he holds it out (GiveTreat), then it chews. TrickSit, TrickShake
			// and TrickWave end sitting, the others standing.
			AnimOver.Stop(0.25f);
			const bool bEndsSitting = LastTrick == TEXT("TrickSit") || LastTrick == TEXT("TrickShake") || LastTrick == TEXT("TrickWave") || LastTrick == TEXT("Sit");
			SetMode(bEndsSitting ? EMode::Sit : EMode::Stand);
			AddNeed(ECMPupNeed::Play, CMPup::TrickPlay);
			AddNeed(ECMPupNeed::Energy, -CMPup::TrickEnergy);
			GainXP(H, 3, TEXT("a trick"));
			Activity = EAct::Chew;
			Phase = 0; PhaseTime = 0.f;
			BeginTreat(H, TEXT("Bone"));
		}
		break;
	}

	case EAct::Chew:
		Speed = 0.f;
		if (!TreatPending.IsNone()) { FaceHero(); PhaseTime = 0.f; break; }
		if (HasPupClip(TEXT("ChewBone")) && AnimOver.Current != TEXT("ChewBone")) { AnimOver.Play(FName(TEXT("ChewBone")), true); }
		if (PhaseTime > 6.f)
		{
			if (BoneMesh) { BoneMesh->SetVisibility(false); }
			AnimOver.Stop(0.2f);
			ResetReactions();
			React(TEXT("HappyHop"), 0.f, TEXT("bone finished"));
			AddNeed(ECMPupNeed::Hunger, CMPup::BoneHunger);
			AddNeed(ECMPupNeed::Play, CMPup::BonePlay);
			AddNeed(ECMPupNeed::Love, CMPup::BoneLove);
			Activity = EAct::None;
			if (Order == EOrder::Follow) { Activity = EAct::Rejoin; ActTime = PhaseTime = 0.f; }
		}
		break;

	case EAct::Fetch:
		switch (Phase)
		{
		case 0: // he winds up; the ball leaves his hand on the clip's Release (or the hero's timer)
			Speed = 0.f;
			FaceHero();
			if (PhaseTime > 4.f) { LaunchBall(H->HandLocation()); }
			break;
		case 1: // off it goes after it
		{
			if (BallState == EBall::Flying && BallTime < 0.15f) { Speed = 0.f; break; }
			const FVector Ball = BallState == EBall::Flying ? BallTo : BallLocation();
			const bool bAt = StepToward(Ball, RunSpeed + 60.f, Dt, 26.f);
			if (StuckTime > 2.5f) { GiveUp(TEXT("can't reach the ball")); return; }
			if (bAt && (BallState == EBall::Resting || BallState == EBall::Rolling))
			{
				Phase = 2; PhaseTime = 0.f;
				SetBall(EBall::Resting);
				if (HasPupClip(TEXT("FetchPickUp"))) { AnimOver.Play(FName(TEXT("FetchPickUp")), true); }
			}
			break;
		}
		case 2: // picks it up
			Speed = 0.f;
			// FetchPickUp's Grab takes the ball (OnPupEvent); this is the stand-in and the safety net.
			if (PhaseTime > (HasPupClip(TEXT("FetchPickUp")) ? PupClipLen(TEXT("FetchPickUp"), 0.4f) : 0.35f) || BallState == EBall::Carried)
			{
				SetBall(EBall::Carried);
				Phase = 3; PhaseTime = 0.f;
				if (HasPupClip(TEXT("Fetch"))) { AnimOver.Play(FName(TEXT("Fetch")), true); }
			}
			break;
		case 3: // brings it back
		{
			const FVector Drop = HF + (GetActorLocation() - HF).GetSafeNormal2D() * 60.f;
			if (HasPupClip(TEXT("Fetch")) && AnimOver.Current != TEXT("Fetch") && Speed > 100.f) { AnimOver.Play(FName(TEXT("Fetch")), true); }
			if (StuckTime > 2.5f) { GiveUp(TEXT("can't bring the ball back")); return; }
			if (StepToward(Drop, RunSpeed, Dt, 25.f))
			{
				Phase = 4; PhaseTime = 0.f;
				AnimOver.Stop(0.1f);
				if (HasPupClip(TEXT("FetchDrop"))) { AnimOver.Play(FName(TEXT("FetchDrop")), true); }
			}
			break;
		}
		case 4: // drops it at his feet, happy
			Speed = 0.f;
			FaceHero();
			if (PhaseTime > (HasPupClip(TEXT("FetchDrop")) ? PupClipLen(TEXT("FetchDrop"), 0.4f) : 0.3f) || (BallState == EBall::Resting && PhaseTime > 0.1f))
			{
				AnimOver.Stop(0.3f); // FetchDrop ends looking up: back to the idle
				const FVector At = BallLocation();
				float Z = At.Z;
				GroundAt(At, Z);
				SetBall(EBall::Resting);
				BallMesh->SetWorldLocation(FVector(At.X, At.Y, Z + 5.f));
				ResetReactions();
				React(TEXT("HappyHop"), 0.f, TEXT("brought the ball back"));
				AddNeed(ECMPupNeed::Play, CMPup::FetchPlay);
				AddNeed(ECMPupNeed::Energy, -CMPup::FetchEnergy);
				GainXP(H, 2, TEXT("fetch"));
				Phase = 5; PhaseTime = 0.f;
				UE_LOG(LogCrystal, Log, TEXT("Puppy fetch: ball dropped at his feet (%d of 3)"), ThrowsForTest);
			}
			break;
		case 5: // waits for another throw (Interact), up to three; then the game is over
			Speed = 0.f;
			FaceHero();
			if (PhaseTime > 9.f || ThrowsForTest >= 3)
			{
				if (ThrowsForTest >= 3 && PhaseTime < 1.2f) break;
				EndActivity(H, true);
			}
			break;
		default: break;
		}
		break;

	case EAct::Chase:
	{
		if (Phase == 0)
		{
			Speed = 0.f;
			FaceHero();
			if (PhaseTime > 1.f) { Phase = 1; PhaseTime = 0.f; ActTarget = FVector(0.f, 0.f, 0.f); }
			break;
		}
		// Loops and figure-eights round him; darts away when he walks at it.
		ActTarget.X += Dt * 1.55f; // the curve's parameter
		const FVector HV = H->GetVelocity() * FVector(1, 1, 0);
		const FVector ToMe = (GetActorLocation() - HF) * FVector(1, 1, 0);
		if (HV.Size() > 120.f && HeroDist < 230.f && FVector::DotProduct(HV.GetSafeNormal(), ToMe.GetSafeNormal()) > 0.6f && PhaseTime - ActTarget.Y > 0.8f)
		{
			ActTarget.X += PI * 0.8f; ActTarget.Y = PhaseTime;
			if (CanMakeSound(H) && FMath::FRand() < 0.5f) { Yip(false); }
		}
		const float T = ActTarget.X;
		const float R = 330.f;
		const FVector Loop(FMath::Sin(T) * R, FMath::Sin(T) * FMath::Cos(T) * R * 1.3f, 0.f);
		FVector Want = HF + Loop.RotateAngleAxis(ActTime * 12.f, FVector::UpVector);
		float Z;
		if (!CanStandAt(GetActorLocation(), GetActorLocation() + (Want - GetActorLocation()).GetSafeNormal2D() * 40.f, Z)) { ActTarget.X += Dt * 3.f; }
		StepToward(Want, RunSpeed, Dt, 30.f);
		if (StuckTime > 2.5f) { GiveUp(TEXT("chase stuck")); return; }
		if (PhaseTime > 15.f)
		{
			if (CanMakeSound(H)) { Yip(false); }
			ResetReactions();
			React(TEXT("HappyHop"), 0.f, TEXT("chase over"));
			AddNeed(ECMPupNeed::Play, CMPup::ChasePlay);
			AddNeed(ECMPupNeed::Energy, -CMPup::ChaseEnergy);
			GainXP(H, 4, TEXT("chase"));
			EndActivity(H, true);
		}
		break;
	}

	case EAct::TailShow:
	{
		Speed = 0.f;
		if (PhaseTime >= ShowNext)
		{
			while (ShowQueue.Num() && !HasPupClip(ShowQueue[0])) { ShowQueue.RemoveAt(0); }
			if (ShowQueue.Num())
			{
				const FName C = ShowQueue[0];
				ShowQueue.RemoveAt(0);
				AnimOver.Play(C, true);
				ShowNext = PhaseTime + PupClipLen(C, 1.5f) + 0.15f;
				if (C == TEXT("Celebrate") && CanMakeSound(H)) { Yip(false); }
			}
			else if (Phase == 0 && ShowNext <= 0.f)
			{
				// No clips: a couple of quick spins.
				Phase = 1; ShowNext = PhaseTime + 2.f;
			}
			else
			{
				UE_LOG(LogCrystal, Log, TEXT("Puppy game: tail-chase show done"));
				AddNeed(ECMPupNeed::Play, CMPup::ShowPlay);
				AddNeed(ECMPupNeed::Energy, -CMPup::ShowEnergy);
				GainXP(H, 2, TEXT("tail-chase show"));
				EndActivity(H, true);
				break;
			}
		}
		if (Phase == 1)
		{
			Yaw += 600.f * Dt;
			SetActorRotation(FRotator(0, Yaw, 0));
		}
		break;
	}

	case EAct::Swim:
		TickSwim(H, Dt);
		break;

	case EAct::Gather:
		TickGather(H, Dt);
		break;

	case EAct::Snuggle:
	{
		// The Studio's clips: walk over, SnuggleIn (2.5 s), SnuggleSleep looping along his right
		// side facing his head; he wakes: SnuggleWake (1.5 s), then on as usual.
		const FVector HFwd = H->GetFacing().GetSafeNormal2D().IsNearlyZero() ? FVector(1, 0, 0) : H->GetFacing().GetSafeNormal2D();
		const FVector HRight = FVector::CrossProduct(FVector::UpVector, HFwd);
		const bool bHeUp = !H->IsAsleep() || H->IsWaking();
		if (Phase == 3)
		{
			Speed = 0.f;
			if (PhaseTime >= PupClipLen(TEXT("SnuggleWake"), 1.5f))
			{
				AnimOver.Stop(0.25f);
				SetMode(EMode::Stand);
				EndActivity(H, false);
			}
			break;
		}
		if (bHeUp)
		{
			if (Phase >= 1 && HasPupClip(TEXT("SnuggleWake")))
			{
				AnimOver.Play(FName(TEXT("SnuggleWake")), false);
				Phase = 3; PhaseTime = 0.f;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: he wakes, SnuggleWake"));
			}
			else
			{
				if (Phase >= 1) { AnimOver.Stop(0.25f); }
				EndActivity(H, false);
			}
			break;
		}
		if (Phase == 0)
		{
			if (PhaseTime < Dt * 1.5f)
			{
				// 80 cm behind his standing spot (toward his head) and 60 cm to his right.
				ActTarget = HF - HFwd * 80.f + HRight * 60.f;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: he has slept a while, comes to snuggle"));
			}
			const bool bThere = StepToward(ActTarget, 150.f, Dt, 10.f);
			if (bThere || PhaseTime > 8.f || StuckTime > 1.5f)
			{
				if (!bThere)
				{
					// Blocked on the way: settle where it is if that is not inside him.
					if (FVector::Dist2D(GetActorLocation(), HF) < 60.f) { break; }
				}
				Yaw = FRotator::NormalizeAxis(HFwd.Rotation().Yaw + 180.f);
				SetActorRotation(FRotator(0, Yaw, 0));
				Speed = 0.f;
				SetMode(EMode::Stand);
				AnimOver.Play(FName(TEXT("SnuggleIn")), false);
				Phase = 1; PhaseTime = 0.f;
				UE_LOG(LogCrystal, Log, TEXT("Puppy: SnuggleIn (%.0f cm from him)"), FVector::Dist2D(GetActorLocation(), HF));
			}
		}
		else if (Phase == 1 && PhaseTime >= PupClipLen(TEXT("SnuggleIn"), 2.5f) - 0.05f)
		{
			AnimOver.Play(FName(TEXT("SnuggleSleep")), true);
			Phase = 2; PhaseTime = 0.f;
			UE_LOG(LogCrystal, Log, TEXT("Puppy: curled up asleep against him"));
		}
		if (Phase >= 1) { Speed = 0.f; }
		break;
	}
	case EAct::Cover:
	{
		const bool bRepick = GetWorld()->GetTimeSeconds() - CoverPickTime > 1.5f
			&& (CoverPickTime < 0.f || NearestEnemy < 500.f || FVector::Dist2D(CoverSpot, HF) > 1500.f);
		if (bRepick && !PickCover(H))
		{
			// Nowhere better: hang back along his trail as before.
			bAtCover = false;
			Gap = 450.f;
			if (StuckTime > 0.f || PhaseTime > 0.f) { RejoinTrail(H); }
			Activity = EAct::Cover;
			Follow(H, Dt);
			CoverSpot = GetActorLocation();
			bCoverIsCover = false;
			break;
		}
		if (!bAtCover)
		{
			if (StepToward(CoverSpot, RunSpeed, Dt, 25.f)) { bAtCover = true; SetMode(EMode::Stand); }
			else if (StuckTime > 2.f) { CoverPickTime = -100.f; StuckTime = 0.f; }
		}
		else
		{
			// Peeking out at the fight; a growl only from safety.
			Speed = 0.f;
			Yaw = FMath::FixedTurn(Yaw, (FightCenter - GetActorLocation()).Rotation().Yaw, 300.f * Dt);
			SetActorRotation(FRotator(0, Yaw, 0));
			if (NearestEnemy < 900.f && NearestEnemy > 500.f) { React(TEXT("Growl"), 12.f, TEXT("from cover"), true); }
			if (NearestEnemy < 700.f) { React(TEXT("Cower"), 8.f, TEXT("enemy near its cover")); }
		}
		break;
	}
	default: break;
	}
}

float ACMPuppy::BedYawFacing() const
{
	return BedYaw;
}

void ACMPuppy::SetupHome()
{
	// v0.7.9: home is in Tidewell wherever in the world the hero is.
	const ACMGameMode* HomeGM = GetWorld() ? GetWorld()->GetAuthGameMode<ACMGameMode>() : nullptr;
	const ACMArea* A = HomeGM ? HomeGM->AreaNamed(TEXT("Tidewell")) : nullptr;
	if (!A) { bHaveBed = false; return; }
	const CMWorld::FHouse* HH = A->GetHouses().FindByPredicate([](const CMWorld::FHouse& Hs) { return Hs.Interior == CMWorld::InteriorHero; });
	if (!HH) { bHaveBed = false; return; }
	// Just outside the door, a couple of tiles to its side.
	FIntPoint Door, Out, Side;
	const int32 MX = (HH->Min.X + HH->Max.X) / 2, MY = (HH->Min.Y + HH->Max.Y) / 2;
	switch (HH->Door)
	{
	case 0: Door = FIntPoint(MX, HH->Max.Y); Out = FIntPoint(0, 1); Side = FIntPoint(1, 0); break;
	case 1: Door = FIntPoint(MX, HH->Min.Y); Out = FIntPoint(0, -1); Side = FIntPoint(1, 0); break;
	case 2: Door = FIntPoint(HH->Max.X, MY); Out = FIntPoint(1, 0); Side = FIntPoint(0, 1); break;
	default: Door = FIntPoint(HH->Min.X, MY); Out = FIntPoint(-1, 0); Side = FIntPoint(0, 1); break;
	}
	bHaveBed = false;
	for (const int32 S : { 2, -2, 3, -3, 1, -1 })
	{
		for (const int32 O : { 1, 2 })
		{
			const FIntPoint T = Door + Out * O + Side * S;
			const FVector W = A->TileToWorld(T);
			float Z;
			if (!GroundAt(W + FVector(0, 0, 40.f), Z)) continue;
			const FVector P(W.X, W.Y, Z);
			if (A->HouseAt(P) >= 0 || IsDeepAt(P) || IsWaterAt(P)) continue;
			// Clear of the wall (a short look sideways and outwards).
			FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyBed), false, this);
			bool bTight = false;
			for (const FVector D : { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) })
			{
				if (GetWorld()->LineTraceTestByObjectType(P + FVector(0, 0, 20.f), P + FVector(0, 0, 20.f) + D * 45.f, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) { bTight = true; break; }
			}
			if (bTight) continue;
			BedSpot = P;
			BedYaw = FVector(Out.X, Out.Y, 0).Rotation().Yaw;
			bHaveBed = true;
			break;
		}
		if (bHaveBed) break;
	}
	if (!bHaveBed) { UE_LOG(LogCrystal, Warning, TEXT("Puppy: no spot for its bed by the Hero's House")); return; }
	if (!Bed)
	{
		// A round dog bed: a blue rim around a cream cushion.
		FActorSpawnParameters P;
		P.Owner = this;
		Bed = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FRotator(0, BedYaw, 0), BedSpot), P);
		if (Bed)
		{
			UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Bed, TEXT("DogBed"));
			Bed->SetRootComponent(M);
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->RegisterComponent();
			using namespace CMPal;
			FCMVoxelGrid G(17, 13, 5);
			for (int32 Y = 0; Y < 13; ++Y) for (int32 X = 0; X < 17; ++X)
			{
				const float D = FVector2D((X - 8.f) / 8.4f, (Y - 6.f) / 6.4f).Size();
				if (D > 1.f) continue;
				G.Set(X, Y, 0, ClothBlue);
				if (D > 0.72f) { for (int32 Z = 1; Z <= ((X + Y) % 5 == 0 ? 3 : 2); ++Z) { G.Set(X, Y, Z, (Z == 2 && (X % 3 == 0)) ? RugBlue : ClothBlue); } }
				else { G.Set(X, Y, 1, ((X * 7 + Y * 3) % 11 == 0) ? Linen : RugCream); }
			}
			CMVoxelMesher::BuildSection(M, 0, G, 4.f, FVector(-G.SX * 2.f, -G.SY * 2.f, -2.f), false, Material);
			M->SetWorldLocationAndRotation(BedSpot, FRotator(0, BedYaw, 0));
			UE_LOG(LogCrystal, Log, TEXT("Puppy: its bed by the Hero's House at %s"), *BedSpot.ToCompactString());
		}
	}
}

void ACMPuppy::AnimateActivity(float Dt)
{
	// Stand-ins on top of the clips: eating bob, chewing, a low crouch in cover.
	UProceduralMeshComponent* Hd = Parts.FindRef(PHeadP);
	if (Activity == EAct::Eat && Phase == 1 && Hd && !HasPupClip(TEXT("Eat")))
	{
		Hd->AddRelativeRotation(FRotator(-32.f + FMath::Sin(ActTime * 14.f) * 7.f, 0, 0));
	}
	if (Activity == EAct::Chew && Hd && !HasPupClip(TEXT("ChewBone")))
	{
		Hd->AddRelativeRotation(FRotator(-14.f + FMath::Sin(ActTime * 9.f) * 4.f, FMath::Sin(ActTime * 4.5f) * 10.f, FMath::Sin(ActTime * 9.f) * 5.f));
	}
	if (Activity == EAct::Fetch && Phase == 2 && Hd && !HasPupClip(TEXT("FetchPickUp")))
	{
		Hd->AddRelativeRotation(FRotator(-35.f, 0, 0));
	}
	if (Activity == EAct::Cover && bAtCover)
	{
		FVector L = BodyRoot->GetRelativeLocation();
		L.Z -= 3.f;
		BodyRoot->SetRelativeLocation(L);
		BodyRoot->AddRelativeRotation(FRotator(-4.f, 0, 0));
	}
	TickBall(Dt);
	if (!TreatPending.IsNone())
	{
		if (const ACMHero* H = Hero.Get())
		{
			const FVector Hand = H->HandLocation();
			if (TreatPending == TEXT("Food") && BowlMesh) { BowlMesh->SetWorldLocation(Hand + FVector(0, 0, -4.f)); }
			else if (HandBone) { HandBone->SetWorldLocation(Hand); HandBone->SetWorldRotation(FRotator(0, H->GetFacing().Rotation().Yaw, 0)); }
		}
		TreatWait -= Dt;
		if (TreatWait <= 0.f) { OnTreatGiven(); }
	}
}

void ACMPuppy::OnPupEvent(FName Event)
{
	if (Event == TEXT("Grab") && Activity == EAct::Fetch && Phase == 2 && BallState != EBall::Carried)
	{
		SetBall(EBall::Carried);
		Phase = 3; PhaseTime = 0.f;
		UE_LOG(LogCrystal, Log, TEXT("Puppy fetch: Grab"));
	}
	else if (Event == TEXT("Drop") && Activity == EAct::Fetch && Phase == 4 && BallState == EBall::Carried)
	{
		const FVector At = BallLocation();
		SetBall(EBall::Resting);
		float Z = At.Z;
		GroundAt(At, Z);
		if (BallMesh) { BallMesh->SetWorldLocation(FVector(At.X, At.Y, Z + 5.f)); }
		UE_LOG(LogCrystal, Log, TEXT("Puppy fetch: Drop"));
	}
	else if (Event == TEXT("Bark"))
	{
		if (CanMakeSound(Hero.Get())) { CMSfx::PlayAt(this, TEXT("PupYip"), GetActorLocation() + FVector(0, 0, 40.f), 0.34f, FMath::FRandRange(0.96f, 1.1f) * (CanBeHeld() ? 1.f : 0.72f), 0.04f); } // a big dog barks lower
	}
}

void ACMPuppy::BeginTreat(ACMHero* H, FName Kind)
{
	if (!H) return;
	EnsureProps();
	TreatPending = Kind;
	// Stand where the treat ends up: GiveTreat's hand finishes about 57 cm ahead, 40 up and 33 to
	// his right (at the rig's full size), so its mouth (about 28 cm in front of it) meets it there.
	const FVector Fwd = H->GetFacing().GetSafeNormal2D().IsNearlyZero() ? FVector(1, 0, 0) : H->GetFacing().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	const float K = H->GetActorScale3D().X > 0.f ? 0.85f : 0.85f;
	const FVector HF = HeroFeet(H);
	const FVector Treat = HF + (Fwd * 57.f + Right * 33.f) * K;
	const FVector Out = (Treat - HF).GetSafeNormal2D();
	const FVector Stand = Treat + Out * 28.f;
	float Z;
	if (CanStandAt(GetActorLocation(), Stand, Z) || (GroundAt(FVector(Stand.X, Stand.Y, HF.Z), Z) && FMath::Abs(Z - HF.Z) < 30.f && !IsDeepAt(FVector(Stand.X, Stand.Y, Z))))
	{
		SetActorLocation(FVector(Stand.X, Stand.Y, Z));
	}
	Yaw = (-Out).Rotation().Yaw;
	SetActorRotation(FRotator(0, Yaw, 0));
	Speed = 0.f;
	const bool bClip = H->HasClip(TEXT("GiveTreat"));
	H->PupGesture(TEXT("GiveTreat"));
	// Give at 0.70 s in the clip; a timer stands in when there is no clip (or the event never comes).
	TreatWait = bClip ? 1.6f : 0.35f;
	if (Kind == TEXT("Food")) { if (BowlMesh) { BowlMesh->SetVisibility(true); } }
	else if (HandBone) { HandBone->SetVisibility(true); }
	UE_LOG(LogCrystal, Log, TEXT("Puppy: he holds out the %s"), Kind == TEXT("Food") ? TEXT("food") : TEXT("bone"));
}

void ACMPuppy::OnTreatGiven()
{
	if (TreatPending.IsNone()) return;
	const FName Kind = TreatPending;
	TreatPending = NAME_None;
	TreatWait = 0.f;
	if (Kind == TEXT("Food"))
	{
		// The bowl on the ground just in front of its nose.
		if (BowlMesh)
		{
			const FVector Fwd = FRotator(0, Yaw, 0).Vector();
			FVector P = GetActorLocation() + Fwd * 28.f;
			float Z = P.Z;
			GroundAt(P, Z);
			BowlMesh->SetWorldLocation(FVector(P.X, P.Y, Z + 4.f));
			BowlMesh->SetVisibility(true);
		}
		Phase = 0; PhaseTime = 0.f;
	}
	else
	{
		if (HandBone) { HandBone->SetVisibility(false); }
		if (BoneMesh) { BoneMesh->SetVisibility(true); }
		SetMode(EMode::Sit);
		Phase = 0; PhaseTime = 0.f;
		if (HasPupClip(TEXT("ChewBone"))) { AnimOver.Play(FName(TEXT("ChewBone")), true); }
	}
	UE_LOG(LogCrystal, Log, TEXT("Puppy: Give, %s"), Kind == TEXT("Food") ? TEXT("eats") : TEXT("chews its bone"));
}

// ---------------------------------------------------------------------------------------------
// v0.8.0: a swim
// ---------------------------------------------------------------------------------------------

static TAutoConsoleVariable<float> CVarPupSwimAfter(TEXT("cm.Pup.SwimAfter"), 150.f,
	TEXT("v0.8.0: seconds away from docks and ponds before the puppy goes for a swim the next time he stops by the water (0 = never)."));

namespace
{
	bool IsOpenWater(TCHAR T) { return T == TEXT('W'); }
}

void ACMPuppy::TickSwimUrge(ACMHero* H, float Dt)
{
	const ACMArea* Area = GetArea();
	const float After = CVarPupSwimAfter.GetValueOnGameThread();
	if (!Area || !H || After <= 0.f) return;
	SwimCheck -= Dt;
	if (SwimCheck > 0.f) return;
	const float Step = 0.5f;
	SwimCheck = Step;
	// Is he on a dock or by open water (within about 3 m)?
	const FIntPoint T = Area->WorldToTile(HeroFeet(H));
	const FCMTileMap& M = Area->GetMap();
	bool bNear = M.TerrainAt(T.X, T.Y) == TEXT('K');
	for (int32 DY = -3; DY <= 3 && !bNear; ++DY)
		for (int32 DX = -3; DX <= 3 && !bNear; ++DX) { bNear = IsOpenWater(M.TerrainAt(T.X + DX, T.Y + DY)); }
	if (!bNear) { AwayFromWater += Step; NearWaterFor = 0.f; return; }
	NearWaterFor += Step;
	// The first visit counts as after a long while too.
	if (AwayFromWater < After && GetWorld()->GetTimeSeconds() > 20.f) { AwayFromWater = 0.f; return; }
	if (NearWaterFor < 1.5f) return; // let him arrive
	if (Activity != EAct::None || Order != EOrder::Follow || bFightNear || H->AsleepFor() > 0.f || H->IsInDialogue() || !HasPupClip(TEXT("Swim"))) return;
	if (!PlanSwim(H)) { AwayFromWater = 0.f; return; }
	AwayFromWater = 0.f;
	StartActivity(EAct::Swim, H);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: off for a swim"));
}

bool ACMPuppy::PlanSwim(const ACMHero* H)
{
	const ACMArea* Area = GetArea();
	if (!Area) return false;
	const FCMTileMap& M = Area->GetMap();
	const FVector Me = GetActorLocation();
	const FIntPoint C = Area->WorldToTile(H ? HeroFeet(H) : Me);
	// The nearest open-water tile with land (or a dock) beside it that the puppy can stand on, and
	// a spot a little way out from it with water all round to paddle about in.
	float Best = 1e12f;
	bool bFound = false;
	for (int32 DY = -7; DY <= 7; ++DY)
		for (int32 DX = -7; DX <= 7; ++DX)
		{
			const FIntPoint W(C.X + DX, C.Y + DY);
			if (!IsOpenWater(M.TerrainAt(W.X, W.Y))) continue;
			static const int32 N4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			for (int32 K = 0; K < 4; ++K)
			{
				const FIntPoint L(W.X + N4[K][0], W.Y + N4[K][1]);
				const TCHAR LT = M.TerrainAt(L.X, L.Y);
				if (IsOpenWater(LT) || LT == TEXT('w') || LT == TEXT('R') || LT == TEXT('H') || LT == TEXT('Q')) continue;
				// Out from the bank, the way the water goes: two tiles further must still be open water.
				const FIntPoint Out(W.X - N4[K][0] * 2, W.Y - N4[K][1] * 2);
				if (!IsOpenWater(M.TerrainAt(Out.X, Out.Y))) continue;
				FVector Bank = Area->TileToWorld(L);
				float Z;
				if (!GroundAt(Bank + FVector(0, 0, 200.f), Z)) continue;
				Bank.Z = Z;
				if (IsWaterAt(Bank) || IsDeepAt(Bank)) continue;
				const float D = FVector::DistSquared2D(Bank, Me);
				if (D >= Best) continue;
				Best = D;
				const FVector Edge = (Area->TileToWorld(L) + Area->TileToWorld(W)) * 0.5f;
				SwimBank = FVector(FMath::Lerp(Bank.X, Edge.X, 0.6f), FMath::Lerp(Bank.Y, Edge.Y, 0.6f), Z); // right at the edge
				SwimBankZ = Z;
				SwimSurfaceZ = Area->TileToWorld(W).Z - 12.5f;
				SwimEntry = Area->TileToWorld(W); SwimEntry.Z = SwimSurfaceZ;
				SwimCenter = Area->TileToWorld(FIntPoint(W.X - N4[K][0], W.Y - N4[K][1])); SwimCenter.Z = SwimSurfaceZ;
				bFound = true;
			}
		}
	return bFound && Best < FMath::Square(1800.f);
}

bool ACMPuppy::StartSwimForTest()
{
	ACMHero* H = Hero.Get();
	if (!H || !PlanSwim(H)) return false;
	StartActivity(EAct::Swim, H);
	return true;
}

void ACMPuppy::Droplets(int32 Count, float Spread)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const FVector C = GetActorLocation() + FVector(0, 0, 22.f);
	for (int32 I = 0; I < Count; ++I)
	{
		FCMVoxelParticle P;
		P.Color = FMath::RandBool() ? FLinearColor(0.85f, 0.94f, 1.f) : FLinearColor(0.6f, 0.82f, 0.95f);
		P.Size = FMath::FRandRange(2.5f, 4.5f);
		P.Life = FMath::FRandRange(0.35f, 0.6f);
		P.FadeStart = 0.4f;
		P.Gravity = 900.f;
		P.Glow = 0.25f; P.GlowDecay = 0.6f; P.MinGlow = 0.1f;
		const float A = FMath::FRandRange(0.f, 2.f * PI);
		const float S = FMath::FRandRange(0.5f, 1.f) * Spread;
		P.Location = C + FVector(FMath::Cos(A) * 8.f, FMath::Sin(A) * 8.f, FMath::FRandRange(-6.f, 6.f));
		P.Velocity = FVector(FMath::Cos(A) * S, FMath::Sin(A) * S, FMath::FRandRange(60.f, 200.f));
		FX->Add(P);
	}
}

void ACMPuppy::TickSwim(ACMHero* H, float Dt)
{
	const FVector Me = GetActorLocation();
	auto FaceDir = [&](const FVector& D, float Rate) { if (!D.IsNearlyZero()) { Yaw = FMath::FixedTurn(Yaw, D.Rotation().Yaw, Rate * Dt); SetActorRotation(FRotator(0, Yaw, 0)); } };
	// A fight breaks out: straight back to land.
	if (bFightNear && Phase < 3) { Phase = Phase >= 2 ? 3 : 5; PhaseTime = 0.f; }
	switch (Phase)
	{
	case 0: // run to the edge
		if (StuckTime > 2.5f || PhaseTime > 8.f) { UE_LOG(LogCrystal, Log, TEXT("Puppy: can't reach the water, no swim")); EndActivity(H, true); return; }
		if (StepToward(SwimBank, RunSpeed, Dt, 18.f))
		{
			Phase = 1; PhaseTime = 0.f;
			if (CanMakeSound(H)) { Yip(false); }
			if (HasPupClip(TEXT("RunandJump"))) { AnimOver.Play(FName(TEXT("RunandJump")), true); }
		}
		break;
	case 1: // the leap: an arc from the edge out into the water
	{
		constexpr float Dur = 0.55f;
		const float A = FMath::Clamp(PhaseTime / Dur, 0.f, 1.f);
		FVector P = FMath::Lerp(SwimBank, SwimEntry, A);
		P.Z = FMath::Lerp(SwimBankZ, SwimSurfaceZ - 10.f, A) + 4.f * 45.f * A * (1.f - A);
		SetActorLocation(P);
		FaceDir(SwimEntry - SwimBank, 900.f);
		Speed = 300.f;
		if (A >= 1.f)
		{
			Droplets(26, 140.f);
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FVector(P.X, P.Y, SwimSurfaceZ + 2.f), 14, 90.f, 4.f, 0.8f); }
			CMSfx::PlayAt(this, TEXT("Splash"), P, 0.5f, 1.2f, 0.1f);
			AnimOver.Stop(0.1f);
			Phase = 2; PhaseTime = 0.f; ActTarget = FVector(FMath::FRandRange(0.f, 6.f), 0.f, 0.f);
		}
		break;
	}
	case 2: // paddle about in a lazy loop
	case 3: // and back to the edge
	{
		FVector Want;
		if (Phase == 2)
		{
			ActTarget.X += Dt * 0.7f;
			const float R = 110.f;
			Want = SwimCenter + FVector(FMath::Cos(ActTarget.X) * R, FMath::Sin(ActTarget.X * 1.3f) * R * 0.7f, 0.f);
			if (PhaseTime > 9.f) { Phase = 3; PhaseTime = 0.f; }
		}
		else { Want = SwimEntry; }
		// Keep to open water.
		const ACMArea* Area = GetArea();
		if (Area && !IsOpenWater(Area->GetMap().TerrainAt(Area->WorldToTile(Want).X, Area->WorldToTile(Want).Y))) { Want = SwimCenter; ActTarget.X += Dt * 2.f; }
		const FVector To = (Want - Me) * FVector(1, 1, 0);
		const float Dist = To.Size();
		const float SwimSpeed = 120.f;
		const FVector Step = Dist > 1.f ? To / Dist * FMath::Min(Dist, SwimSpeed * Dt) : FVector::ZeroVector;
		SetActorLocation(FVector(Me.X + Step.X, Me.Y + Step.Y, SwimSurfaceZ - 10.f + FMath::Sin(ActTime * 5.f) * 1.5f));
		FaceDir(To, 240.f);
		Speed = SwimSpeed;
		// A wake behind it.
		if (FMath::Fmod(PhaseTime, 0.25f) < Dt)
		{
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(FVector(Me.X, Me.Y, SwimSurfaceZ + 2.f), 4, 30.f, 3.f, 0.7f); }
		}
		if (Phase == 3 && Dist < 25.f)
		{
			Phase = 4; PhaseTime = 0.f;
			Droplets(12, 80.f);
		}
		if (Phase == 3 && PhaseTime > 12.f) { Phase = 4; PhaseTime = 0.f; } // whatever happens, out it comes
		break;
	}
	case 4: // hop out onto the bank
	{
		constexpr float Dur = 0.45f;
		const float A = FMath::Clamp(PhaseTime / Dur, 0.f, 1.f);
		FVector P = FMath::Lerp(SwimEntry, SwimBank, A);
		P.Z = FMath::Lerp(SwimSurfaceZ - 10.f, SwimBankZ, A) + 4.f * 30.f * A * (1.f - A);
		SetActorLocation(P);
		FaceDir(SwimBank - SwimEntry, 900.f);
		Speed = 200.f;
		if (A >= 1.f)
		{
			// A step clear of the water, then the shake.
			Phase = 5; PhaseTime = 0.f; Speed = 0.f;
			const FVector Away = (SwimBank - SwimEntry).GetSafeNormal2D();
			ActTarget = SwimBank + Away * 60.f;
		}
		break;
	}
	case 5: // a step up the bank
		if (StepToward(ActTarget, TrotSpeed, Dt, 15.f) || PhaseTime > 1.5f || StuckTime > 0.6f)
		{
			Phase = 6; PhaseTime = 0.f; Speed = 0.f;
			if (HasPupClip(TEXT("ShakeOff"))) { AnimOver.Play(FName(TEXT("ShakeOff")), true); }
		}
		break;
	case 6: // shake off
	{
		Speed = 0.f;
		const float Len = HasPupClip(TEXT("ShakeOff")) ? PupClipLen(TEXT("ShakeOff"), 1.6f) : 1.6f;
		if (PhaseTime < Len * 0.85f && FMath::Fmod(PhaseTime, 0.08f) < Dt) { Droplets(6, 220.f); }
		if (!HasPupClip(TEXT("ShakeOff"))) { BodyRoot->AddRelativeRotation(FRotator(0, 0, FMath::Sin(PhaseTime * 40.f) * 18.f)); }
		if (PhaseTime >= Len)
		{
			ResetReactions();
			React(TEXT("HappyHop"), 0.f, TEXT("swim"));
			AddNeed(ECMPupNeed::Play, CMPup::SwimPlay);
			AddNeed(ECMPupNeed::Energy, -CMPup::SwimEnergy);
			EndActivity(H, true);
		}
		break;
	}
	}
}
