#include "World/CMLife.h"
#include "World/CMSea.h"
#include "World/CMArea.h"
#include "World/CMDayNight.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "Game/CMSfx.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "EngineUtils.h"

using namespace CMPal;

namespace
{
	UMaterialInterface* LifeMat() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")); }

	const ACMArea* AreaOf(const UObject* Ctx)
	{
		const UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
		const ACMGameMode* GM = W ? W->GetAuthGameMode<ACMGameMode>() : nullptr;
		return GM ? GM->GetArea() : nullptr;
	}

	bool Walkable(TCHAR T) { return T == 'G' || T == 'g' || T == 'S' || T == 'D' || T == 'P' || T == 'T' || T == 'K' || T == 'B'; }

	UProceduralMeshComponent* NewMesh(AActor* Owner, USceneComponent* Parent, FName Name)
	{
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Owner, Name);
		M->SetupAttachment(Parent);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent();
		return M;
	}
}

// =================================================================================================
// Animals
// =================================================================================================

ACMAnimal::ACMAnimal()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetupAttachment(Root);
	Body = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(BodyRoot);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Head = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(BodyRoot);
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Tail = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Tail"));
	Tail->SetupAttachment(BodyRoot);
	Tail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

FText ACMAnimal::GetInteractVerb() const
{
	return Kind == TEXT("Chicken") ? NSLOCTEXT("CM", "VerbTalk", "Talk") : NSLOCTEXT("CM", "VerbPet", "Pet");
}

void ACMAnimal::BeginPlay()
{
	Super::BeginPlay();
	Home = GetActorLocation();
	Target = Home;
	Yaw = FMath::FRandRange(0.f, 360.f);
	Phase = FMath::FRandRange(0.f, 10.f);
	Speed = Kind == TEXT("Dog") ? 150.f : Kind == TEXT("Chicken") ? 60.f : 75.f;
	V = Kind == TEXT("Dog") ? 6.f : 5.f;
	Build();
}

void ACMAnimal::Build()
{
	UMaterialInterface* Mat = LifeMat();
	// Each model faces +X; the body's pivot is its belly-center on the ground.
	if (Kind == TEXT("Chicken"))
	{
		const uint8 Feather = Variant % 2 ? Sand0 : EyeWhite;
		const uint8 Wing = Variant % 2 ? Sand1 : Linen;
		FCMVoxelGrid B(8, 6, 8);
		B.Box(1, 2, 0, 1, 2, 2, Gold); B.Box(1, 3, 0, 1, 3, 2, Gold);     // legs
		B.Box(0, 1, 3, 6, 4, 6, Feather);                                   // body
		B.Box(0, 1, 6, 1, 4, 7, Feather);                                   // tail feathers
		B.Box(2, 0, 4, 5, 0, 5, Wing); B.Box(2, 5, 4, 5, 5, 5, Wing);       // wings
		CMVoxelMesher::BuildSection(Body, 0, B, V, FVector(-4.f, -3.f, 0.f) * V, false, Mat);
		FCMVoxelGrid H(5, 4, 6);
		H.Box(0, 0, 0, 3, 3, 3, Feather);
		H.Box(4, 1, 1, 4, 2, 1, Gold);                                      // beak
		H.Box(4, 1, 0, 4, 2, 0, ClothRed);                                  // wattle
		H.Box(1, 1, 4, 3, 2, 5, ClothRed);                                  // comb
		H.Set(3, 0, 2, Eye); H.Set(3, 3, 2, Eye);
		CMVoxelMesher::BuildSection(Head, 0, H, V, FVector(-2.f, -2.f, 0.f) * V, false, Mat);
		Head->SetRelativeLocation(FVector(2.5f, 0, 6.f) * V);
		return;
	}
	if (Kind == TEXT("Dog"))
	{
		const uint8 Coat = HairBrown, Patch = Variant % 2 ? EyeWhite : HairAuburn;
		FCMVoxelGrid B(12, 6, 8);
		for (int32 X : {1, 9}) { B.Box(X, 0, 0, X + 1, 1, 3, Coat); B.Box(X, 4, 0, X + 1, 5, 3, Coat); } // legs
		B.Box(0, 0, 4, 11, 5, 7, Coat);                                     // body
		B.Box(4, 0, 6, 7, 1, 7, Patch); B.Box(3, 4, 5, 6, 5, 7, Patch);     // patches
		B.Box(9, 1, 4, 11, 4, 4, Patch);                                    // pale chest
		B.Box(9, 0, 7, 10, 5, 7, ClothRed);                                 // collar
		CMVoxelMesher::BuildSection(Body, 0, B, V, FVector(-6.f, -3.f, 0.f) * V, false, Mat);
		FCMVoxelGrid H(8, 6, 7);
		H.Box(0, 0, 0, 4, 5, 4, Coat);
		H.Box(5, 1, 0, 7, 4, 2, Patch);                                     // muzzle
		H.Box(7, 2, 1, 7, 3, 2, Eye);                                       // nose
		H.Set(4, 1, 3, Eye); H.Set(4, 4, 3, Eye);
		H.Box(0, 0, 3, 1, 0, 6, HairBlack); H.Box(0, 5, 3, 1, 5, 6, HairBlack); // floppy ears
		CMVoxelMesher::BuildSection(Head, 0, H, V, FVector(-2.f, -3.f, 0.f) * V, false, Mat);
		Head->SetRelativeLocation(FVector(5.5f, 0, 6.f) * V);
		FCMVoxelGrid T(2, 2, 5);
		T.Box(0, 0, 0, 1, 1, 4, Coat); T.Box(0, 0, 4, 1, 1, 4, Patch);
		CMVoxelMesher::BuildSection(Tail, 0, T, V, FVector(-1.f, -1.f, 0.f) * V, false, Mat);
		Tail->SetRelativeLocation(FVector(-6.f, 0, 7.f) * V);
		return;
	}
	// Cats: a ginger tabby and a grey one with white socks.
	const uint8 Coat = Variant % 2 ? Stone1 : HairAuburn;
	const uint8 Stripe = Variant % 2 ? Stone2 : ClothBrown;
	const uint8 Belly = Variant % 2 ? EyeWhite : Sand0;
	FCMVoxelGrid B(10, 4, 6);
	for (int32 X : {0, 8}) { B.Box(X, 0, 0, X + 1, 0, 2, Belly); B.Box(X, 3, 0, X + 1, 3, 2, Belly); }
	B.Box(0, 0, 3, 9, 3, 5, Coat);
	for (int32 X = 1; X < 9; X += 3) { B.Box(X, 0, 5, X, 3, 5, Stripe); }
	B.Box(1, 1, 3, 8, 2, 3, Belly);
	CMVoxelMesher::BuildSection(Body, 0, B, V, FVector(-5.f, -2.f, 0.f) * V, false, Mat);
	FCMVoxelGrid H(5, 6, 6);
	H.Box(0, 0, 0, 4, 5, 3, Coat);
	H.Box(4, 2, 0, 4, 3, 1, Belly);                                         // muzzle
	H.Set(4, 1, 2, ClothGreen); H.Set(4, 4, 2, ClothGreen);                  // green eyes
	H.Box(1, 0, 4, 2, 1, 5, Coat); H.Box(1, 4, 4, 2, 5, 5, Coat);           // ears
	H.Set(2, 1, 4, ClothRed); H.Set(2, 4, 4, ClothRed);
	CMVoxelMesher::BuildSection(Head, 0, H, V, FVector(-2.f, -3.f, 0.f) * V, false, Mat);
	Head->SetRelativeLocation(FVector(5.f, 0, 4.f) * V);
	FCMVoxelGrid T(1, 1, 8);
	T.Box(0, 0, 0, 0, 0, 7, Coat); T.Set(0, 0, 7, Stripe);
	CMVoxelMesher::BuildSection(Tail, 0, T, V, FVector(-0.5f, -0.5f, 0.f) * V, false, Mat);
	Tail->SetRelativeLocation(FVector(-5.f, 0, 5.f) * V);
}

float ACMAnimal::GroundAt(const FVector& P, bool& bOk) const
{
	bOk = false;
	const ACMArea* A = AreaOf(this);
	if (!A) { bOk = true; return P.Z; }
	const FIntPoint T = A->WorldToTile(P);
	const FIntPoint HT = A->WorldToTile(Home);
	if (!Walkable(A->GetMap().TerrainAt(T.X, T.Y))) return P.Z;
	if (A->GetMap().HeightAt(T.X, T.Y) != A->GetMap().HeightAt(HT.X, HT.Y)) return P.Z;
	if (A->HouseAt(P) != INDEX_NONE) return P.Z;
	bOk = true;
	return A->TileToWorld(T).Z;
}

bool ACMAnimal::PickTarget()
{
	const float R = Kind == TEXT("Chicken") ? 220.f : 380.f;
	for (int32 Try = 0; Try < 8; ++Try)
	{
		const FVector C = Home + FVector(FMath::FRandRange(-R, R), FMath::FRandRange(-R, R), 0.f);
		// Every step of the way must be open ground at home height.
		bool bClear = true;
		const FVector From = GetActorLocation();
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(From, C) / 25.f));
		for (int32 S = 1; S <= Steps && bClear; ++S)
		{
			bool bOk;
			GroundAt(FMath::Lerp(From, C, S / (float)Steps), bOk);
			bClear = bOk;
		}
		if (bClear) { Target = C; return true; }
	}
	return false;
}

void ACMAnimal::Interact(ACMHero* Hero)
{
	ReactTime = 0.f;
	bWalking = false;
	IdleTime = 2.f;
	if (Hero) { Yaw = (Hero->GetActorLocation() - GetActorLocation()).Rotation().Yaw; }
	FText Say;
	FName Sound;
	const int32 R = FMath::RandRange(0, 2);
	if (Kind == TEXT("Chicken"))
	{
		Sound = TEXT("Cluck");
		Say = R == 0 ? NSLOCTEXT("CM", "Ch1", "Cluck cluck!") : R == 1 ? NSLOCTEXT("CM", "Ch2", "Bawk?") : NSLOCTEXT("CM", "Ch3", "Buk-buk-BAWK!");
	}
	else if (Kind == TEXT("Dog"))
	{
		Sound = TEXT("Bark");
		Say = R == 0 ? NSLOCTEXT("CM", "Dg1", "Woof! Woof!") : R == 1 ? NSLOCTEXT("CM", "Dg2", "Arf!") : NSLOCTEXT("CM", "Dg3", "Wuff! *wag wag*");
		FollowTime = 12.f; // tags along for a bit
	}
	else
	{
		Sound = TEXT("Meow");
		Say = R == 0 ? NSLOCTEXT("CM", "Ct1", "Meow!") : R == 1 ? NSLOCTEXT("CM", "Ct2", "Mrrrow~") : NSLOCTEXT("CM", "Ct3", "Prrr... *purr*");
	}
	CMSfx::PlayAt(this, Sound, GetActorLocation(), 0.8f, 1.f, 0.08f);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ShowBubble(this, Say, 1.8f, Kind == TEXT("Dog") ? 95.f : 70.f); }
	// A couple of little hearts for the pets.
	if (Kind != TEXT("Chicken"))
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (int32 K = 0; K < 4; ++K)
			{
				FCMVoxelParticle P;
				P.Location = GetActorLocation() + FVector(FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(-15.f, 15.f), 50.f);
				P.Velocity = FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(80.f, 140.f));
				P.Color = FLinearColor(1.f, 0.35f, 0.5f);
				P.Size = 5.f; P.Life = 0.9f; P.Gravity = -40.f; P.Drag = 1.f;
				P.Glow = 1.5f; P.GlowDecay = 1.f; P.MinGlow = 0.4f;
				FX->Add(P);
			}
		}
	}
}

void ACMAnimal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	Phase += Dt;
	// Chickens roost at night (they hide away like the villagers); cats and the dog stay out.
	if (Kind == TEXT("Chicken"))
	{
		const float H = ACMDayNight::GetHour(this);
		const bool bRoost = H >= 21.f || H < 6.f;
		if (bRoost != IsHidden()) { SetActorHiddenInGame(bRoost); }
		if (bRoost) return;
	}
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	FVector Loc = GetActorLocation();
	if (ReactTime >= 0.f) { ReactTime += Dt; if (ReactTime > 1.2f) { ReactTime = -1.f; } }
	FollowTime -= Dt;
	if (Kind == TEXT("Dog") && Hero && FollowTime > 0.f && ReactTime < 0.f)
	{
		// Trot after the hero, staying a little behind, never too far from home.
		const FVector HL = Hero->GetActorLocation();
		const float D = FVector::Dist2D(HL, Loc);
		if (D > 170.f && FVector::Dist2D(HL, Home) < 900.f) { Target = HL; bWalking = true; }
		else if (D <= 170.f) { bWalking = false; IdleTime = 0.5f; }
	}
	if (bWalking && ReactTime < 0.f)
	{
		FVector To = Target - Loc; To.Z = 0.f;
		const float Dist = To.Size();
		const float Spd = (Kind == TEXT("Dog") && FollowTime > 0.f) ? Speed * 1.4f : Speed;
		if (Dist < 12.f) { bWalking = false; IdleTime = FMath::FRandRange(1.5f, 5.f); }
		else
		{
			const FVector Step = To / Dist * FMath::Min(Dist, Spd * Dt);
			bool bOk;
			const float GZ = GroundAt(Loc + Step, bOk);
			if (!bOk) { bWalking = false; IdleTime = 0.6f; }
			else
			{
				Loc += Step;
				Loc.Z = FMath::FInterpTo(Loc.Z, GZ, Dt, 12.f);
				SetActorLocation(Loc);
				Yaw = FMath::FixedTurn(Yaw, To.Rotation().Yaw, 400.f * Dt);
			}
		}
	}
	else if (ReactTime < 0.f)
	{
		IdleTime -= Dt;
		if (IdleTime <= 0.f) { bWalking = PickTarget(); IdleTime = FMath::FRandRange(1.f, 3.f); }
	}
	// Poses: a trotting bob, the chicken's pecking, wagging and swishing tails, a hop when petted.
	const float Gait = bWalking ? FMath::Abs(FMath::Sin(Phase * (Kind == TEXT("Chicken") ? 16.f : 11.f))) : 0.f;
	float Hop = 0.f;
	if (ReactTime >= 0.f)
	{
		const float H1 = FMath::Clamp(ReactTime / 0.35f, 0.f, 1.f);
		Hop = FMath::Sin(H1 * PI) * (Kind == TEXT("Dog") ? 22.f : 12.f);
	}
	BodyRoot->SetRelativeLocation(FVector(0, 0, Gait * 2.5f + Hop));
	BodyRoot->SetRelativeRotation(FRotator(0, Yaw, 0));
	if (Kind == TEXT("Chicken"))
	{
		const bool bPeck = !bWalking && FMath::Fmod(Phase + Variant * 1.3f, 2.6f) < 0.5f;
		Head->SetRelativeRotation(FRotator(bPeck ? -55.f * FMath::Abs(FMath::Sin(Phase * 18.f)) : 4.f * FMath::Sin(Phase * 3.f), 0, 0));
		Head->SetRelativeLocation(FVector(bPeck ? 3.5f : 2.5f, 0, bPeck ? 4.5f : 6.f) * V);
	}
	else if (Kind == TEXT("Dog"))
	{
		const float Wag = (ReactTime >= 0.f || FollowTime > 0.f) ? 40.f : 15.f;
		Tail->SetRelativeRotation(FRotator(-30.f, 0, Wag * FMath::Sin(Phase * (ReactTime >= 0.f ? 30.f : 14.f))));
		Head->SetRelativeRotation(FRotator(ReactTime >= 0.f ? 15.f : 3.f * FMath::Sin(Phase * 2.f), 0, 0));
	}
	else
	{
		Tail->SetRelativeRotation(FRotator(-25.f + 10.f * FMath::Sin(Phase * 1.3f), 0, 20.f * FMath::Sin(Phase * 0.9f)));
		Head->SetRelativeRotation(FRotator(0, 10.f * FMath::Sin(Phase * 0.5f + Variant), 0));
	}
}

// =================================================================================================
// Birds
// =================================================================================================

ACMBirdFlock::ACMBirdFlock()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ACMBirdFlock::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LifeMat();
	const float BV = bGulls ? 4.5f : 3.5f;
	const uint8 C0 = bGulls ? EyeWhite : ClothBrown, C1 = bGulls ? Stone1 : HairBrown, Tip = bGulls ? HairBlack : Sand0;
	for (int32 I = 0; I < Count; ++I)
	{
		FBird B;
		FCMVoxelGrid G(7, 3, 5);
		G.Box(0, 0, 1, 4, 2, 3, C0);              // body
		G.Box(4, 0, 2, 5, 2, 4, C0);              // head
		G.Set(6, 1, 3, Gold);                     // beak
		G.Set(5, 0, 3, Eye); G.Set(5, 2, 3, Eye);
		G.Box(0, 1, 2, 0, 1, 3, C1);              // tail
		G.Set(2, 1, 0, Gold); G.Set(3, 1, 0, Gold); // legs
		B.Body = NewMesh(this, Root, *FString::Printf(TEXT("Bird%d"), I));
		CMVoxelMesher::BuildSection(B.Body, 0, G, BV, FVector(-3.f, -1.5f, 0.f) * BV, false, Mat);
		FCMVoxelGrid Wg(4, 4, 1);
		Wg.Box(0, 0, 0, 3, 2, 0, C1); Wg.Box(0, 3, 0, 2, 3, 0, Tip);
		B.WingL = NewMesh(this, B.Body, *FString::Printf(TEXT("BirdWL%d"), I));
		B.WingR = NewMesh(this, B.Body, *FString::Printf(TEXT("BirdWR%d"), I));
		CMVoxelMesher::BuildSection(B.WingL, 0, Wg, BV, FVector(-2.f, 0.f, 0.f) * BV, false, Mat);
		CMVoxelMesher::BuildSection(B.WingR, 0, Wg, BV, FVector(-2.f, 0.f, 0.f) * BV, false, Mat);
		B.WingL->SetRelativeLocation(FVector(0, 1.5f, 3.f) * BV);
		B.WingR->SetRelativeLocation(FVector(0, -1.5f, 3.f) * BV);
		B.WingR->SetRelativeScale3D(FVector(1, -1, 1));
		const float A = I * 2.f * PI / Count + FMath::FRandRange(-0.4f, 0.4f);
		B.Spot = FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * FMath::FRandRange(40.f, 110.f);
		B.Pos = B.Spot;
		B.Yaw = FMath::FRandRange(0.f, 360.f);
		B.Phase = FMath::FRandRange(0.f, 6.f);
		B.FlyDir = (FVector(FMath::Cos(A), FMath::Sin(A), 0.f) + FVector(0, 0, 0.9f)).GetSafeNormal();
		Meshes.Add(B.Body); Meshes.Add(B.WingL); Meshes.Add(B.WingR);
		Birds.Add(B);
	}
}

void ACMBirdFlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	StateTime += Dt;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	const float HeroD = Hero ? FVector::Dist2D(Hero->GetActorLocation(), GetActorLocation()) : 99999.f;
	switch (State)
	{
	case EState::Ground:
		if (HeroD < 320.f)
		{
			State = EState::Flee; StateTime = 0.f;
			CMSfx::PlayAt(this, TEXT("BirdFlap"), GetActorLocation(), 0.8f, 1.f, 0.1f);
		}
		break;
	case EState::Flee:
		if (StateTime > 3.f) { State = EState::Away; StateTime = 0.f; for (FBird& B : Birds) { B.Body->SetVisibility(false, true); } }
		break;
	case EState::Away:
		if (StateTime > 10.f && HeroD > 650.f)
		{
			State = EState::Return; StateTime = 0.f;
			for (FBird& B : Birds) { B.Body->SetVisibility(true, true); B.Pos = B.Spot + B.FlyDir * 1600.f; }
		}
		break;
	case EState::Return:
		if (HeroD < 320.f) { State = EState::Flee; StateTime = 0.f; }
		else if (StateTime > 3.2f) { State = EState::Ground; StateTime = 0.f; for (FBird& B : Birds) { B.Pos = B.Spot; } }
		break;
	}
	for (int32 I = 0; I < Birds.Num(); ++I)
	{
		FBird& B = Birds[I];
		B.Phase += Dt;
		float Flap = 0.f;
		if (State == EState::Ground)
		{
			// Peck, look about, and now and then hop to a new spot.
			B.Hop -= Dt;
			if (B.Hop <= 0.f)
			{
				B.Hop = FMath::FRandRange(1.2f, 3.5f);
				B.Spot += FVector(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), 0.f);
				B.Spot = B.Spot.GetClampedToMaxSize(130.f);
				B.Yaw += FMath::FRandRange(-90.f, 90.f);
			}
			B.Pos = FMath::VInterpTo(B.Pos, B.Spot, Dt, 8.f);
			const float HopZ = FVector::Dist2D(B.Pos, B.Spot) > 3.f ? 6.f : 0.f;
			const bool bPeck = FMath::Fmod(B.Phase, 2.f) < 0.3f;
			B.Body->SetRelativeLocation(B.Pos + FVector(0, 0, HopZ));
			B.Body->SetRelativeRotation(FRotator(bPeck ? -35.f : 0.f, B.Yaw, 0));
		}
		else if (State == EState::Flee)
		{
			// Burst up and away, each its own way, wings beating hard.
			const float Speed = 420.f + I * 40.f;
			B.Pos += B.FlyDir * Speed * Dt * FMath::Min(1.f, StateTime * 3.f);
			B.Body->SetRelativeLocation(B.Pos);
			B.Body->SetRelativeRotation(FRotator(25.f, B.FlyDir.Rotation().Yaw, 0));
			Flap = 1.f;
		}
		else if (State == EState::Return)
		{
			// Glide back down along the same line and land.
			const float T = FMath::Clamp(StateTime / 3.f, 0.f, 1.f);
			const float E = 1.f - FMath::Pow(1.f - T, 2.f);
			B.Pos = B.Spot + B.FlyDir * 1600.f * (1.f - E);
			B.Body->SetRelativeLocation(B.Pos);
			B.Body->SetRelativeRotation(FRotator(-10.f * (1.f - T), (-B.FlyDir).Rotation().Yaw, 0));
			Flap = T > 0.75f ? 1.f : 0.25f;
			B.Yaw = (-B.FlyDir).Rotation().Yaw;
		}
		const float WingAngle = Flap > 0.f ? 60.f * FMath::Sin(B.Phase * (Flap > 0.5f ? 28.f : 10.f)) * Flap : 0.f;
		B.WingL->SetRelativeRotation(FRotator(0, 0, -WingAngle));
		B.WingR->SetRelativeRotation(FRotator(0, 0, WingAngle));
	}
}

// =================================================================================================
// Fish
// =================================================================================================

ACMFishSchool::ACMFishSchool()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ACMFishSchool::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LifeMat();
	for (int32 I = 0; I < Count; ++I)
	{
		FFish F;
		FCMVoxelGrid G(6, 3, 2);
		const uint8 Back = I % 3 == 0 ? HairAuburn : SteelShade, Belly = I % 3 == 0 ? Gold : Steel;
		G.Box(1, 0, 0, 4, 2, 0, Belly); G.Box(1, 0, 1, 4, 2, 1, Back);
		G.Box(0, 1, 0, 0, 1, 1, Back);              // tail
		G.Set(5, 1, 0, Back); G.Set(5, 1, 1, Back); // nose
		G.Set(4, 0, 1, Eye); G.Set(4, 2, 1, Eye);
		F.Mesh = NewMesh(this, Root, *FString::Printf(TEXT("Fish%d"), I));
		CMVoxelMesher::BuildSection(F.Mesh, 0, G, 4.f, FVector(-3.f, -1.5f, -1.f) * 4.f, false, Mat);
		F.Pos = FVector(FMath::FRandRange(-Radius, Radius) * 0.6f, FMath::FRandRange(-Radius, Radius) * 0.6f, 0.f);
		F.Vel = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * 40.f;
		F.Phase = FMath::FRandRange(0.f, 6.f);
		Meshes.Add(F.Mesh);
		Fish.Add(F);
	}
}

void ACMFishSchool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Center = GetActorLocation();
	Cooldown -= Dt;
	const bool bScare = Hero && FVector::Dist2D(Hero->GetActorLocation(), Center) < Radius + 160.f && Hero->GetVelocity().Size2D() > 30.f;
	for (FFish& F : Fish)
	{
		F.Phase += Dt;
		if (bScare && F.Scatter <= 0.f && Cooldown <= 0.f)
		{
			// Dart straight away from the hero.
			FVector Away = (Center + F.Pos - Hero->GetActorLocation()); Away.Z = 0.f;
			F.Vel = Away.GetSafeNormal() * FMath::FRandRange(380.f, 520.f);
			F.Scatter = 1.2f;
		}
		if (F.Scatter > 0.f)
		{
			F.Scatter -= Dt;
			F.Vel *= FMath::Exp(-1.8f * Dt);
			if (F.Scatter <= 0.f) { Cooldown = 2.f; }
		}
		else
		{
			// Lazy wandering: turn a little, steer back toward the middle of the school.
			const FVector Wander = FVector(FMath::Cos(F.Phase * 0.7f), FMath::Sin(F.Phase * 0.9f), 0.f) * 20.f;
			const FVector Back = -F.Pos * 0.5f;
			F.Vel = FMath::VInterpTo(F.Vel, (Back + Wander).GetClampedToMaxSize(45.f), Dt, 0.8f);
		}
		F.Pos += F.Vel * Dt;
		F.Pos = F.Pos.GetClampedToMaxSize(Radius * 2.5f);
		F.Mesh->SetRelativeLocation(F.Pos + FVector(0, 0, FMath::Sin(F.Phase * 2.f) * 1.5f));
		if (F.Vel.SizeSquared2D() > 4.f)
		{
			const float Wiggle = FMath::Sin(F.Phase * (F.Scatter > 0.f ? 30.f : 9.f)) * 12.f;
			F.Mesh->SetRelativeRotation(FRotator(0, F.Vel.Rotation().Yaw + Wiggle, 0));
		}
	}
}

// =================================================================================================
// Foam
// =================================================================================================

ACMFoam::ACMFoam()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ACMFoam::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!Hero || !FX) return;
	const FVector HL = Hero->GetActorLocation();
	// v0.7.1: the sea's own surface (ACMSea) swells, breaks and foams now; no particle waves.
	if (bOcean && ACMSea::Get(this)) { return; }
	if (bOcean) { TickWaves(FMath::Min(DeltaSeconds, 0.1f), HL, FX); }
	Acc += FMath::Min(DeltaSeconds, 0.1f);
	const float Every = 0.03f;
	while (Acc > Every)
	{
		Acc -= Every;
		// A handful of random tries per tick; only points near the hero get foam.
		for (int32 Try = 0; Try < 6; ++Try)
		{
			const bool bFall = FallPoints.Num() > 0 && FMath::RandRange(0, 3) == 0;
			const TArray<FVector>& Src = bFall ? FallPoints : ShorePoints;
			if (Src.Num() == 0) continue;
			const FVector P = Src[FMath::RandRange(0, Src.Num() - 1)];
			if (FVector::DistSquared2D(P, HL) > FMath::Square(1700.f)) continue;
			FCMVoxelParticle Pt;
			const float J = bFall ? 70.f : 45.f;
			Pt.Location = P + FVector(FMath::FRandRange(-J, J), FMath::FRandRange(-J, J), FMath::FRandRange(0.f, 3.f));
			Pt.Velocity = bFall ? FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(60.f, 160.f))
			                    : FVector(FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(4.f, 14.f));
			Pt.Color = FLinearColor(0.92f, 0.97f, 1.f);
			Pt.Size = bFall ? FMath::FRandRange(5.f, 9.f) : FMath::FRandRange(4.f, 8.f);
			Pt.Life = bFall ? FMath::FRandRange(0.5f, 0.9f) : FMath::FRandRange(0.9f, 1.8f);
			Pt.FadeStart = 0.15f;
			Pt.Gravity = bFall ? 420.f : 12.f;
			Pt.Drag = bFall ? 1.f : 2.f;
			Pt.Glow = 0.35f; Pt.GlowDecay = 0.5f; Pt.MinGlow = 0.15f;
			Pt.Grow = bFall ? 4.f : -1.5f;
			FX->Add(Pt);
			break;
		}
	}
}

void ACMFoam::TickWaves(float Dt, const FVector& HL, UCMVoxelFX* FX)
{
	// Start a swell now and then at a stretch of shore near the hero; never two on the same stretch,
	// and the gaps are irregular so they don't arrive in step.
	NextWave -= Dt;
	if (NextWave <= 0.f && ShorePoints.Num() == ShoreDirs.Num() && ShorePoints.Num() > 0)
	{
		NextWave = FMath::FRandRange(0.6f, 2.2f);
		for (int32 Try = 0; Try < 12; ++Try)
		{
			const int32 I = FMath::RandRange(0, ShorePoints.Num() - 1);
			const FVector P = ShorePoints[I];
			if (ShoreBeach.IsValidIndex(I) && !ShoreBeach[I]) continue;
			if (FVector::DistSquared2D(P, HL) > FMath::Square(1900.f)) continue;
			if (Waves.ContainsByPredicate([&](const FWave& W) { return FVector::DistSquared2D(W.Center, P) < FMath::Square(420.f); })) continue;
			FWave W;
			W.Center = P;
			W.Dir = ShoreDirs[I];
			W.Side = FVector(-W.Dir.Y, W.Dir.X, 0.f);
			W.HalfLen = FMath::FRandRange(110.f, 230.f);
			W.Dur = FMath::FRandRange(2.6f, 4.2f);
			Waves.Add(W);
			break;
		}
	}
	const FLinearColor White(0.95f, 0.98f, 1.f), Crest(0.75f, 0.9f, 1.f);
	for (int32 K = Waves.Num() - 1; K >= 0; --K)
	{
		FWave& W = Waves[K];
		W.T += Dt / W.Dur;
		// Rolls in from about two tiles out, easing as it reaches the sand.
		const float E = 1.f - FMath::Square(1.f - FMath::Min(W.T, 1.f));
		const float Out = (1.f - E) * 210.f;
		if (!W.bBroke)
		{
			// The crest: a ragged line of pale voxels that rises as it nears the shore.
			const int32 N = FMath::RoundToInt(W.HalfLen / 8.f);
			for (int32 J = -N; J <= N; ++J)
			for (int32 Row = 0; Row < 2; ++Row)
			{
				if (FMath::FRand() > 0.8f - 0.3f * Row) continue;
				const float Along = J * 8.f + FMath::FRandRange(-3.f, 3.f);
				const float Bow = FMath::Square(Along / W.HalfLen) * 30.f; // the middle runs ahead
				FCMVoxelParticle Pt;
				Pt.Location = W.Center - W.Dir * (Out + Bow + Row * 10.f) + W.Side * Along + FVector(0, 0, 3.f + E * 9.f - Row * 4.f);
				Pt.Velocity = W.Dir * 60.f + FVector(0, 0, 6.f);
				Pt.Color = (E > 0.5f || Row == 0) ? White : Crest;
				Pt.Size = FMath::FRandRange(8.f, 10.f + E * 5.f);
				Pt.Life = 0.3f; Pt.FadeStart = 0.5f; Pt.Gravity = 0.f; Pt.Drag = 1.f;
				Pt.Glow = 0.3f; Pt.GlowDecay = 0.5f; Pt.MinGlow = 0.2f;
				FX->Add(Pt);
			}
			if (W.T >= 1.f)
			{
				W.bBroke = true;
				// Break: a burst of white foam that splashes up and spills onto the sand, then lingers.
				for (int32 J = 0; J < FMath::RoundToInt(W.HalfLen * 0.6f); ++J)
				{
					const float Along = FMath::FRandRange(-W.HalfLen, W.HalfLen);
					FCMVoxelParticle Pt;
					Pt.Location = W.Center + W.Side * Along + FVector(0, 0, 4.f);
					Pt.Velocity = W.Dir * FMath::FRandRange(40.f, 120.f) + W.Side * FMath::FRandRange(-25.f, 25.f) + FVector(0, 0, FMath::FRandRange(60.f, 170.f));
					Pt.Color = White; Pt.Size = FMath::FRandRange(5.f, 10.f);
					Pt.Life = FMath::FRandRange(0.5f, 0.9f); Pt.FadeStart = 0.3f; Pt.Gravity = 600.f; Pt.Drag = 0.8f;
					Pt.Glow = 0.4f; Pt.GlowDecay = 0.6f; Pt.MinGlow = 0.2f;
					FX->Add(Pt);
				}
				for (int32 J = 0; J < FMath::RoundToInt(W.HalfLen * 0.5f); ++J)
				{
					const float Along = FMath::FRandRange(-W.HalfLen, W.HalfLen);
					FCMVoxelParticle Pt;
					Pt.Location = W.Center + W.Side * Along + W.Dir * FMath::FRandRange(0.f, 45.f) + FVector(0, 0, 3.f);
					Pt.Velocity = W.Dir * FMath::FRandRange(10.f, 30.f);
					Pt.Color = White; Pt.Size = FMath::FRandRange(8.f, 12.f);
					Pt.Life = FMath::FRandRange(1.6f, 2.8f); Pt.FadeStart = 0.35f; Pt.Gravity = 0.f; Pt.Drag = 1.5f; Pt.Grow = -2.f;
					Pt.Glow = 0.3f; Pt.GlowDecay = 0.3f; Pt.MinGlow = 0.15f;
					FX->Add(Pt);
				}
			}
		}
		if (W.T > 1.4f) { Waves.RemoveAtSwap(K); }
	}
}

// =============================================================================================
// Swaying evergreens
// =============================================================================================

ACMTreeSway::ACMTreeSway()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

void ACMTreeSway::AddTree(const FCMVoxelGrid& Grid, const FVector& PivotVoxel, const FVector& Location, float VSize, UMaterialInterface* Mat)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("Canopy%d"), Trees.Num()));
	M->SetupAttachment(Root);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetWorldLocation(Location);
	M->RegisterComponent();
	M->SetWorldLocation(Location);
	CMVoxelMesher::BuildSection(M, 0, Grid, VSize, -PivotVoxel * VSize, false, Mat);
	FTree T;
	T.Mesh = M;
	T.Loc = Location;
	T.Phase = FMath::Frac(Location.X * 0.00137f + Location.Y * 0.00071f) * 2.f * PI * 3.f;
	T.Rate = 0.8f + 0.4f * FMath::Frac(Location.X * 0.0031f - Location.Y * 0.0027f);
	Trees.Add(T);
	Meshes.Add(M);
}

void ACMTreeSway::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	Time += Dt;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Hero) return;
	const FVector HL = Hero->GetActorLocation();
	// Who might brush a tree: every character near the hero.
	TArray<const ACharacter*, TInlineAllocator<32>> Movers;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden() && FVector::DistSquared2D(It->GetActorLocation(), HL) < FMath::Square(2600.f)) { Movers.Add(*It); }
	}
	// The wind gusts slowly, so the whole wood breathes rather than ticking like a metronome.
	const float Gust = 0.7f + 0.3f * FMath::Sin(Time * 0.23f) + 0.15f * FMath::Sin(Time * 0.61f + 1.f);
	for (FTree& T : Trees)
	{
		if (FVector::DistSquared2D(T.Loc, HL) > FMath::Square(3000.f)) continue;
		// Brushing: a character passing within reach of the canopy shoves it away and sets it shivering.
		for (const ACharacter* C : Movers)
		{
			const FVector D = C->GetActorLocation() - T.Loc;
			const float R = FVector(D.X, D.Y, 0.f).Size();
			const float Reach = 85.f + C->GetSimpleCollisionRadius();
			if (R > Reach || R < 1.f) continue;
			const float Speed = C->GetVelocity().Size2D();
			if (Speed < 20.f) continue;
			const FVector2D Away(-D.X / R, -D.Y / R);
			const float Push = (1.f - R / Reach) * FMath::Min(Speed, 600.f) * 0.09f;
			T.LeanVel += Away * Push * Dt * 60.f;
		}
		// Spring back to upright with a little wobble.
		const FVector2D Acc = -T.Lean * 55.f - T.LeanVel * 4.f;
		T.LeanVel += Acc * Dt;
		T.Lean += T.LeanVel * Dt;
		T.Lean.X = FMath::Clamp(T.Lean.X, -9.f, 9.f); T.Lean.Y = FMath::Clamp(T.Lean.Y, -9.f, 9.f);
		// Wind: a slow lean one way plus a faster flutter, each tree on its own phase and pace.
		const float W = Gust * (1.1f * FMath::Sin(Time * 0.9f * T.Rate + T.Phase) + 0.35f * FMath::Sin(Time * 2.3f * T.Rate + T.Phase * 1.7f));
		const float Wy = Gust * 0.5f * FMath::Sin(Time * 0.7f * T.Rate + T.Phase * 0.6f);
		// Lean.X tilts toward +X (pitch about Y), Lean.Y toward +Y (roll about X).
		const float TiltX = T.Lean.X + W, TiltY = T.Lean.Y + Wy;
		T.Mesh->SetRelativeRotation(FRotator(-TiltX, 0.f, TiltY));
	}
}
