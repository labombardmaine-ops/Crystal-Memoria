#include "World/CMChest.h"
#include "CrystalMemoria.h"
#include "Game/CMSfx.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Game/CMMusic.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

using namespace CMWorld;

namespace
{
	// The chest is built from voxels a little smaller than the world's, like the characters.
	constexpr float ChestVoxel = 7.f;
	constexpr int32 ChestW = 12, ChestD = 8, ChestH = 6, LidH = 4;
}

ACMChest::ACMChest()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Base = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Base"));
	Base->SetupAttachment(Root);
	Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LidPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LidPivot"));
	LidPivot->SetupAttachment(Root);
	// Hinge along the back top edge.
	LidPivot->SetRelativeLocation(FVector(-ChestD * 0.5f * ChestVoxel, 0, ChestH * ChestVoxel));
	Lid = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Lid"));
	Lid->SetupAttachment(LidPivot);
	Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(ChestD * 0.5f * ChestVoxel, ChestW * 0.5f * ChestVoxel, 40.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 40.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0, 0, 70.f));
	Light->SetLightColor(FLinearColor(1.f, 0.8f, 0.35f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(450.f);
	Light->SetCastShadows(false);
	ItemMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ItemMesh"));
	ItemMesh->SetupAttachment(Root);
	ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ItemMesh->SetVisibility(false);
}

void ACMChest::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));

	// The boss chest is royal purple with gold; the ordinary one is wood with brass bands.
	const uint8 WoodA = bBossChest ? CMPal::Mountain0 : CMPal::ChestWood;
	const uint8 WoodB = bBossChest ? CMPal::Mountain1 : CMPal::ChestWoodDark;
	const uint8 Band = bBossChest ? CMPal::Gold : CMPal::ChestBand;
	if (bBossChest)
	{
		SetActorScale3D(FVector(1.7f));
		Light->SetLightColor(FLinearColor(1.f, 0.85f, 0.5f));
		Light->SetAttenuationRadius(700.f);
	}
	// Body: planks (alternating shades), dark corners, a gold band and lock on the front (+X).
	FCMVoxelGrid B(ChestD, ChestW, ChestH);
	for (int32 Z = 0; Z < ChestH; ++Z)
		for (int32 Y = 0; Y < ChestW; ++Y)
			for (int32 X = 0; X < ChestD; ++X)
			{
				const bool bEdgeX = X == 0 || X == ChestD - 1, bEdgeY = Y == 0 || Y == ChestW - 1;
				uint8 C = (Z & 1) ? WoodA : WoodB;
				if (bEdgeX && bEdgeY) { C = WoodB; }
				if (Y == 2 || Y == ChestW - 3) { C = Band; }
				if (bBossChest && Z == 0) { C = Band; }
				if (Z == ChestH - 1 && !bEdgeX && !bEdgeY) { C = CMPal::RockDark; } // dark inside, seen when open
				B.Set(X, Y, Z, C);
			}
	B.Box(ChestD - 1, ChestW / 2 - 1, ChestH - 3, ChestD - 1, ChestW / 2, ChestH - 1, Band); // lock plate
	if (bBossChest) { B.Set(ChestD - 1, ChestW / 2, ChestH - 3, CMPal::CrystalGlow); }
	B.Set(ChestD - 1, ChestW / 2 - 1, ChestH - 2, CMPal::RockDark);
	CMVoxelMesher::BuildSection(Base, 0, B, ChestVoxel, FVector(-ChestD * 0.5f, -ChestW * 0.5f, 0) * ChestVoxel, false, Mat);

	// Lid: a rounded top, built relative to the hinge at the back edge.
	FCMVoxelGrid L(ChestD, ChestW, LidH);
	for (int32 Z = 0; Z < LidH; ++Z)
		for (int32 Y = 0; Y < ChestW; ++Y)
			for (int32 X = 0; X < ChestD; ++X)
			{
				const float DX = FMath::Abs(X + 0.5f - ChestD * 0.5f);
				if (Z >= 2 && DX > ChestD * 0.5f - (Z - 1) * 1.5f) continue;
				uint8 C = (X & 1) ? WoodA : WoodB;
				if (Y == 0 || Y == ChestW - 1 || Y == 2 || Y == ChestW - 3) { C = Band; }
				L.Set(X, Y, Z, C);
			}
	L.Box(ChestD - 1, ChestW / 2 - 1, 0, ChestD - 1, ChestW / 2, 1, Band);
	CMVoxelMesher::BuildSection(Lid, 0, L, ChestVoxel, FVector(0, -ChestW * 0.5f, 0) * ChestVoxel, false, Mat);

	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		if (GI->OpenedChests.Contains(ChestId))
		{
			bOpened = true;
			LidPivot->SetRelativeRotation(FRotator(-105.f, 0, 0));
		}
	}

	if (bBossChest && ItemReward == TEXT("Boots"))
	{
		// The Jumping Boots: green leather with white wings at the ankles, a gold buckle.
		FCMVoxelGrid G(8, 13, 10);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Y0 = Side * 7;
			G.Box(0, Y0, 0, 7, Y0 + 5, 1, CMPal::LeatherDark);   // sole and toe
			G.Box(0, Y0, 2, 7, Y0 + 5, 3, CMPal::Grass1);        // foot
			G.Box(4, Y0, 4, 7, Y0 + 5, 8, CMPal::Grass0);        // shaft
			G.Box(4, Y0, 9, 7, Y0 + 5, 9, CMPal::Grass3);        // cuff
			G.Box(3, Y0 + 2, 5, 3, Y0 + 3, 5, CMPal::Gold);      // buckle
			const int32 WY = Side == 0 ? Y0 - 0 : Y0 + 5;        // wing on the outer side
			G.Box(5, WY, 6, 7, WY, 8, CMPal::CloudWhite);
			G.Set(6, WY, 9, CMPal::CloudWhite);
		}
		CMVoxelMesher::BuildSection(ItemMesh, 0, G, 4.f, FVector(-4.f, -6.5f, 0.f) * 4.f, false, Mat);
	}
	if (bPopIn && !bOpened)
	{
		// The level-up panel waits for the chest (up to half a minute).
		if (ACMHero* H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0))) { H->LevelUpHoldUntil = GetWorld()->GetTimeSeconds() + 30.f; }
		PopTime = 0.f;
		SetActorScale3D(FVector(0.01f));
	}
}

void ACMChest::Open(ACMHero* Hero, float WaitLid)
{
	if (bOpened || !Hero) return;
	bOpened = true;
	OpenTime = 0.f;
	Opener = Hero;
	if (WaitLid >= 0.f) { LidWait = FMath::Max(0.05f, WaitLid); SetActorTickEnabled(true); }
	if (bBossChest)
	{
		// A little ceremony: the hero holds still, the camera leans in, the chest rattles...
		Opener = Hero;
		Hero->bCutsceneLock = true;
		// A camera off to the side, low, so the chest and the hero are both in the shot.
		const FVector ToHero = (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const FVector Side = ToHero.RotateAngleAxis(80.f, FVector::UpVector);
		const FVector CamLoc = GetActorLocation() + Side * 760.f + ToHero * 120.f + FVector(0, 0, 330.f);
		const FVector Look = FMath::Lerp(GetActorLocation(), Hero->GetActorLocation(), 0.3f) + FVector(0, 0, 110.f);
		FActorSpawnParameters CP;
		CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		CineCam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform((Look - CamLoc).Rotation(), CamLoc), CP);
		if (CineCam)
		{
			CineCam->GetCameraComponent()->SetFieldOfView(48.f);
			CineCam->GetCameraComponent()->bConstrainAspectRatio = false;
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTargetWithBlend(CineCam, 0.f); } // a clean cut
		}
		CMSfx::PlayAt(this, TEXT("ChestBig"), GetActorLocation(), 0.9f, 1.f, 0.f);
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->OpenedChests.Add(ChestId); }
		SetActorTickEnabled(true);
		return;
	}
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->OpenedChests.Add(ChestId); }
	if (LidWait >= 0.f) { OpenTime = -1.f; return; } // the lid and the loot come with the clip's LidOpen
	GiveLoot(Hero);
}

void ACMChest::LidOpen()
{
	if (LidWait < 0.f) return;
	LidWait = -1.f;
	if (bBossChest) return; // the ceremony goes on from its hold (TickBossOpen)
	OpenTime = 0.f;
	if (ACMHero* H = Opener.Get()) { GiveLoot(H); }
}

void ACMChest::Spin(float Seconds)
{
	SpinDur = FMath::Max(0.05f, Seconds);
	SpinLeft = SpinDur;
	SpinFromYaw = GetActorRotation().Yaw;
	SetActorTickEnabled(true);
}

void ACMChest::GiveLoot(ACMHero* Hero)
{
	CMSfx::PlayAt(this, TEXT("ChestOpen"), GetActorLocation(), 0.8f, 1.f, 0.f);
	Hero->AddGold(GoldReward);
	Hero->Potions = FMath::Min(ACMHero::MaxPotions, Hero->Potions + PotionReward);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(PotionReward > 0
			? FText::Format(NSLOCTEXT("CM", "ChestGoldPotion", "Found {0} gold and a potion!"), GoldReward)
			: FText::Format(NSLOCTEXT("CM", "ChestGold", "Found {0} gold!"), GoldReward), 3.f);
	}
}

void ACMChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (PopTime >= 0.f)
	{
		// Grows in with a bounce after the flash.
		PopTime += DeltaSeconds;
		const float T = FMath::Clamp(PopTime / 0.6f, 0.f, 1.f);
		const float C1 = 1.70158f, C3 = C1 + 1.f;
		const float S = 1.f + C3 * FMath::Pow(T - 1.f, 3.f) + C1 * FMath::Pow(T - 1.f, 2.f);
		SetActorScale3D(FVector(FMath::Max(0.01f, S) * (bBossChest ? 1.7f : 1.f)));
		if (T >= 1.f) { PopTime = -1.f; }
	}
	if (SpinLeft >= 0.f)
	{
		SpinLeft = FMath::Max(0.f, SpinLeft - DeltaSeconds);
		const float U = 1.f - SpinLeft / SpinDur;
		const float E = U * U * (3.f - 2.f * U);
		SetActorRotation(FRotator(0.f, SpinFromYaw + 180.f * E, 0.f));
		if (SpinLeft <= 0.f) { SpinLeft = -1.f; }
	}
	if (LidWait >= 0.f)
	{
		LidWait -= DeltaSeconds;
		if (LidWait <= 0.f)
		{
			UE_LOG(LogCrystal, Log, TEXT("Chest %s: no LidOpen from the clip, opening anyway"), *ChestId.ToString());
			LidWait = 0.f; // LidOpen() needs it >= 0
			LidOpen();
		}
	}
	if (bBossChest && OpenTime >= 0.f) { TickBossOpen(DeltaSeconds); return; }
	if (OpenTime < 0.f) return;
	OpenTime += DeltaSeconds;
	// Lid swings up with a small overshoot.
	const float T = FMath::Clamp(OpenTime / 0.45f, 0.f, 1.f);
	const float Ease = 1.f - FMath::Pow(1.f - T, 3.f);
	const float Over = FMath::Sin(T * PI) * 12.f;
	LidPivot->SetRelativeRotation(FRotator(-105.f * Ease - Over * (1.f - T), 0, 0));
	// Golden glow and sparkles rising out of the chest, fading over two seconds.
	const float Glow = FMath::Clamp(1.f - (OpenTime - 0.3f) / 1.8f, 0.f, 1.f);
	Light->SetIntensity(60.f * Glow * FMath::Min(1.f, OpenTime * 4.f));
	SparkleTimer -= DeltaSeconds;
	if (Glow > 0.f && SparkleTimer <= 0.f)
	{
		SparkleTimer = 0.04f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			FCMVoxelParticle P;
			P.Location = GetActorLocation() + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-35.f, 35.f), ChestH * ChestVoxel);
			P.Velocity = FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(180.f, 320.f));
			P.Color = FMath::RandBool() ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(1.f, 1.f, 0.7f);
			P.Size = FMath::FRandRange(4.f, 7.f);
			P.Life = 0.9f;
			P.Gravity = -60.f;
			P.Drag = 1.5f;
			P.Glow = 3.f;
			P.GlowDecay = 2.f;
			P.MinGlow = 0.6f;
			P.SpinSpeed = 300.f;
			FX->Add(P);
		}
	}
	if (Glow <= 0.f && OpenTime > 2.5f) { SetActorTickEnabled(false); }
}

void ACMChest::TickBossOpen(float DeltaSeconds)
{
	OpenTime += DeltaSeconds;
	RattleTime += DeltaSeconds;
	// While the hero's clip hasn't reached its LidOpen yet, the lid keeps rattling just before it bursts.
	if (LidWait >= 0.f) { OpenTime = FMath::Min(OpenTime, 0.85f); }
	const float T = OpenTime;
	ACMHero* Hero = Opener.Get();
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	const FVector Top = GetActorLocation() + FVector(0, 0, ChestH * ChestVoxel * GetActorScale3D().Z);
	// 0 - 0.9 s: the lid rattles and light leaks out of the seam.
	if (T < 0.9f)
	{
		LidPivot->SetRelativeRotation(FRotator(-4.f * FMath::Abs(FMath::Sin(RattleTime * 38.f)) * (T / 0.9f), 0, 0));
		Light->SetIntensity(30.f + 60.f * T);
	}
	else
	{
		// Bursts open.
		const float L = FMath::Clamp((T - 0.9f) / 0.3f, 0.f, 1.f);
		LidPivot->SetRelativeRotation(FRotator(-112.f * (1.f - FMath::Pow(1.f - L, 3.f)), 0, 0));
		const float Glow = T < 3.6f ? 1.f : FMath::Clamp(1.f - (T - 3.6f) / 1.5f, 0.f, 1.f);
		Light->SetIntensity(320.f * Glow);
		// Beams of light: bright voxels streaming straight up in a ring of columns.
		SparkleTimer -= DeltaSeconds;
		if (FX && Glow > 0.f && SparkleTimer <= 0.f)
		{
			SparkleTimer = 0.016f;
			for (int32 K = 0; K < 6; ++K)
			{
				const float A = K * PI / 3.f + T * 0.6f;
				FCMVoxelParticle P;
				P.Location = Top + FVector(FMath::Cos(A) * 34.f, FMath::Sin(A) * 34.f, 0.f) + FVector(FMath::FRandRange(-5.f, 5.f), FMath::FRandRange(-5.f, 5.f), 0.f);
				P.Velocity = FVector(0, 0, FMath::FRandRange(520.f, 700.f));
				P.Color = K % 2 ? FLinearColor(1.f, 0.9f, 0.55f) : FLinearColor(0.7f, 0.95f, 1.f);
				P.Size = FMath::FRandRange(4.f, 7.f);
				P.Life = 0.7f * Glow;
				P.Gravity = 0.f;
				P.Glow = 4.f; P.GlowDecay = 1.5f; P.MinGlow = 1.f;
				FX->Add(P);
			}
		}
	}
	if (T > 1.3f && !bGaveItem && ItemReward.IsNone()) { bGaveItem = true; }
	// 1.2 - 2.4 s: the item rises out of the chest, spinning, and hangs there glowing.
	if (!ItemReward.IsNone() && T > 1.2f)
	{
		ItemMesh->SetVisibility(T < 5.3f);
		const float R = FMath::Clamp((T - 1.2f) / 1.2f, 0.f, 1.f);
		const float Rise = (1.f - FMath::Pow(1.f - R, 3.f)) * 42.f + 4.f * FMath::Sin(T * 3.f);
		const float Spin = T < 2.4f ? (T - 1.2f) * 540.f : 648.f + (T - 2.4f) * 90.f;
		FVector Loc(0, 0, ChestH * ChestVoxel + Rise);
		float Scale = 1.f;
		if (T > 5.f && Hero)
		{
			// Flies to the hero and is gone.
			const float F = FMath::Clamp((T - 5.f) / 0.3f, 0.f, 1.f);
			const FVector HeroLocal = GetActorTransform().InverseTransformPosition(Hero->GetActorLocation());
			Loc = FMath::Lerp(Loc, HeroLocal, F);
			Scale = 1.f - F;
		}
		ItemMesh->SetRelativeLocation(Loc);
		ItemMesh->SetRelativeRotation(FRotator(0, Spin, 0));
		ItemMesh->SetRelativeScale3D(FVector(FMath::Max(0.01f, Scale)));
		if (T > 1.3f && T - DeltaSeconds <= 1.3f) { CMSfx::Play(this, TEXT("Fanfare"), 0.9f, 1.f, 0.f); CMSfx::DuckMusic(this, 0.2f, 3.f); }
		if (T > 2.4f && !bGaveItem)
		{
			bGaveItem = true;
			if (Hero && ItemReward == TEXT("Boots"))
			{
				Hero->GiveBoots();
				if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
				{
					GM->ShowMessage(NSLOCTEXT("CM", "GotBoots", "You got the Jumping Boots!"), 2.6f);
				}
			}
		}
	}
	if (T > 5.f && !bFinished)
	{
		bFinished = true;
		if (Hero)
		{
			if (CineCam)
			{
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTargetWithBlend(Hero, 0.f); }
			}
			Hero->bCutsceneLock = false;
			Hero->LevelUpHoldUntil = GetWorld()->GetTimeSeconds() + 2.5f;
			Hero->CineDistMul = 1.f;
			Hero->CinePitch = 0.f;
			if (ItemReward == TEXT("Boots"))
			{
				// The boots are not put on a button for you: the tip says where to do it.
				if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
				{
					GM->ShowMessage(FText::FromString(TEXT("Put the Jumping Boots on a button in Menu > Equipment. Space jumps too.")), 7.f);
				}
			}
		}
		// The area's music comes back.
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
		{
			if (GI->Music) { GI->Music->SetAreaFade(1.f); GI->Music->Play(TEXT("Field"), 2.5f); }
		}
	}
	if (T > 6.f)
	{
		if (CineCam) { CineCam->Destroy(); CineCam = nullptr; }
		SetActorTickEnabled(false);
	}
}

// =================================================================================================
// Magic ring
// =================================================================================================

ACMMagicRing::ACMMagicRing()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(0, 0, 120.f));
	Light->SetLightColor(FLinearColor(0.6f, 0.85f, 1.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(1400.f);
	Light->SetCastShadows(false);
}

void ACMMagicRing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Age <= 0.f) { CMSfx::PlayAt(this, TEXT("MagicRing"), GetActorLocation(), 0.9f, 1.f, 0.f); }
	Age += DeltaSeconds;
	const float Gather = 2.6f;
	if (Age < Gather)
	{
		// Two counter-turning rings of glowing voxels spiral in to the middle as they rise.
		const float P = Age / Gather;
		const float R = Radius * FMath::Pow(1.f - P, 1.3f) + 20.f;
		Light->SetIntensity(40.f + 260.f * P);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (int32 Ring = 0; Ring < 2; ++Ring)
				for (int32 K = 0; K < 20; ++K)
				{
					const float A = K * 2.f * PI / 20.f + (Ring ? -1.f : 1.f) * Age * (2.2f + 3.f * P);
					FCMVoxelParticle Pt;
					Pt.Location = GetActorLocation() + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 30.f + 140.f * P + Ring * 30.f);
					Pt.Velocity = FVector(0, 0, 30.f);
					const int32 C = (K + Ring) % 3;
					Pt.Color = C == 0 ? FLinearColor(0.45f, 0.9f, 1.f) : (C == 1 ? FLinearColor(0.8f, 0.55f, 1.f) : FLinearColor(1.f, 0.88f, 0.45f));
					Pt.Size = 7.f;
					Pt.Life = 0.22f;
					Pt.Gravity = 0.f;
					Pt.Glow = 5.f; Pt.GlowDecay = 2.f; Pt.MinGlow = 1.f;
					FX->Add(Pt);
				}
		}
	}
	else if (!bFlashed)
	{
		bFlashed = true;
		CMSfx::PlayAt(this, TEXT("FlashBoom"), GetActorLocation(), 1.f, 1.f, 0.f);
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ScreenFlash(FLinearColor(1.f, 1.f, 1.f, 0.95f), 0.9f); }
		Light->SetIntensity(1200.f);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(GetActorLocation(), 30, 420.f, 12.f, 1.f); }
		if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) { if (ACMHero* H = Cast<ACMHero>(P)) { H->AddCameraShake(0.6f, 0.5f); } }
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform T(FRotator(0, 90.f, 0), GetActorLocation());
		if (ACMChest* Chest = GetWorld()->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), T, nullptr, nullptr, Params.SpawnCollisionHandlingOverride))
		{
			Chest->ChestId = ChestId;
			Chest->bBossChest = true;
			Chest->ItemReward = TEXT("Boots");
			Chest->GoldReward = 0;
			Chest->PotionReward = 0;
			Chest->bPopIn = true;
			Chest->FinishSpawning(T);
		}
	}
	else
	{
		Light->SetIntensity(FMath::Max(0.f, Light->Intensity - DeltaSeconds * 1500.f));
		if (Age > Gather + 1.5f) { Destroy(); }
	}
}
