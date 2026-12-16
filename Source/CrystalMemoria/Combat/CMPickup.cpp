#include "Combat/CMPickup.h"
#include "Game/CMSfx.h"
#include "Characters/CMHero.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

ACMPickup::ACMPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

ACMPickup* ACMPickup::SpawnPickup(UWorld* World, const FVector& Location, ECMPickupType Type, int32 Amount)
{
	if (!World) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	ACMPickup* Pickup = World->SpawnActor<ACMPickup>(ACMPickup::StaticClass(), FTransform(Location), P);
	if (Pickup)
	{
		Pickup->Type = Type;
		Pickup->Amount = Amount;
		UGameplayStatics::FinishSpawningActor(Pickup, FTransform(Location));
	}
	return Pickup;
}

void ACMPickup::BeginPlay()
{
	Super::BeginPlay();
	using namespace CMPal;
	FCMVoxelGrid G;
	if (Type == ECMPickupType::Gold)
	{
		G.Init(1, 5, 5);
		G.Box(0, 1, 0, 0, 3, 4, Gold); G.Box(0, 0, 1, 0, 4, 3, Gold);
		G.Box(0, 2, 1, 0, 2, 3, GoldDark);
	}
	else if (Type == ECMPickupType::Potion)
	{
		// Round red bottle with a glass neck and a cork.
		G.Init(5, 5, 8);
		G.Box(0, 1, 0, 4, 3, 3, PotionRed); G.Box(1, 0, 0, 3, 4, 3, PotionRed);
		G.Box(1, 1, 0, 3, 3, 0, PotionRedDark);
		G.Box(1, 1, 4, 3, 3, 4, PotionGlass);
		G.Box(2, 2, 5, 2, 2, 5, PotionGlass);
		G.Box(2, 2, 6, 2, 2, 7, Cork);
		G.Set(0, 1, 2, FireCore);
	}
	else if (Type == ECMPickupType::Bone)
	{
		// A little bone for the puppy (v0.8.0).
		G.Init(3, 9, 3);
		G.Box(1, 1, 1, 1, 7, 1, Linen);
		for (const int32 Y : { 0, 1, 7, 8 }) { G.Box(0, Y, 0, 2, Y, 2, Linen); G.Set(1, Y, 1, Ivory); }
	}
	else
	{
		G.Init(1, 7, 6);
		G.Box(0, 1, 3, 0, 2, 5, Heart); G.Box(0, 4, 3, 0, 5, 5, Heart);
		G.Box(0, 0, 3, 0, 6, 4, Heart); G.Box(0, 1, 2, 0, 5, 2, Heart);
		G.Box(0, 2, 1, 0, 4, 1, HeartDark); G.Set(0, 3, 0, HeartDark);
		G.Set(0, 1, 5, Empty); G.Set(0, 5, 5, Empty);
	}
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	CMVoxelMesher::BuildSection(Mesh, 0, G, 7.f, FVector(-G.SX * 3.5f, -G.SY * 3.5f, 0), false, Mat);

	// Pop out with a little random velocity.
	const FVector2D R = FMath::RandPointInCircle(220.f);
	Velocity = FVector(R.X, R.Y, 450.f);
	FHitResult Hit;
	const FVector Start = GetActorLocation() + FVector(0, 0, 100);
	GroundZ = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 1000), ECC_Visibility)
		? Hit.ImpactPoint.Z : GetActorLocation().Z - 60.f;
}

bool ACMPickup::IsWantedBy(const ACMHero* Hero) const
{
	if (!Hero) return false;
	return Type == ECMPickupType::Potion ? Hero->Potions < ACMHero::MaxPotions
		: Type == ECMPickupType::Bone ? Hero->Bones < ACMHero::MaxBones : true;
}

void ACMPickup::CollectFor(ACMHero* Hero)
{
	if (!Hero || IsActorBeingDestroyed()) return;
	if (Type == ECMPickupType::Gold) { Hero->AddGold(Amount); CMSfx::Play(this, TEXT("Coin"), 0.45f, 1.f, 0.04f); }
	else if (Type == ECMPickupType::Bone) { Hero->Bones = FMath::Min(ACMHero::MaxBones, Hero->Bones + Amount); CMSfx::Play(this, TEXT("Coin"), 0.4f, 0.8f, 0.03f); }
	else if (Type == ECMPickupType::Potion) { Hero->Potions = FMath::Min(ACMHero::MaxPotions, Hero->Potions + Amount); CMSfx::Play(this, TEXT("Heart"), 0.5f, 0.85f, 0.f); }
	else { Hero->Heal(Amount); CMSfx::Play(this, TEXT("Heart"), 0.5f, 1.f, 0.02f); }
	Hero->OnPickedUp();
	Destroy();
}

void ACMPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	FVector Loc = GetActorLocation();

	ACMHero* Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Hero && !Hero->IsDead() && Age > 0.4f && IsWantedBy(Hero))
	{
		const FVector To = Hero->GetActorLocation() - Loc;
		if (To.Size2D() < 60.f && FMath::Abs(To.Z) < 150.f)
		{
			CollectFor(Hero);
			return;
		}
		if (To.Size() < 180.f)
		{
			Loc += To.GetSafeNormal() * 600.f * DeltaSeconds;
			SetActorLocation(Loc);
			return;
		}
	}

	// Simple bounce physics then bob.
	if (Velocity.Z != 0.f || Loc.Z > GroundZ + 25.f)
	{
		Velocity.Z -= 1800.f * DeltaSeconds;
		Loc += Velocity * DeltaSeconds;
		if (Loc.Z <= GroundZ + 20.f)
		{
			Loc.Z = GroundZ + 20.f;
			Velocity = FVector(Velocity.X * 0.4f, Velocity.Y * 0.4f, Velocity.Z < -200.f ? -Velocity.Z * 0.35f : 0.f);
			if (Velocity.Z == 0.f) { Velocity = FVector::ZeroVector; }
		}
		SetActorLocation(Loc);
	}
	Mesh->SetRelativeLocation(FVector(0, 0, 6.f + FMath::Sin(Age * 4.f) * 5.f));
	Mesh->SetRelativeRotation(FRotator(0, Age * 180.f, 0));
	const float Life = (Type == ECMPickupType::Potion || Type == ECMPickupType::Bone) ? 45.f : 22.f; // potions linger so a full bag can come back for them
	if (Age > Life - 4.f) { Mesh->SetVisibility(FMath::Fmod(Age, 0.2f) < 0.1f); }
	if (Age > Life) { Destroy(); }
}
