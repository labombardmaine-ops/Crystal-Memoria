#include "World/CMRest.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Game/CMSfx.h"
#include "CrystalMemoria.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

ACMArea* CMRest::AreaAt(const UObject* WorldContext, const FVector& Point)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ACMGameMode* GM = World ? World->GetAuthGameMode<ACMGameMode>() : nullptr;
	if (!GM) return nullptr;
	for (ACMArea* A : GM->GetAreas()) { if (A && A->OwnsPoint(Point)) return A; }
	return GM->GetArea();
}

void CMRest::Rest(ACMHero* Hero, const FVector& Respawn, bool bResetEnemies)
{
	if (!Hero || Hero->IsDead()) return;
	Hero->Heal(Hero->MaxHealth);
	Hero->RestoreMP(Hero->MaxMP);
	ACMArea* Area = AreaAt(Hero, Respawn);
	if (UCMGameInstance* GI = Hero->GetGameInstance<UCMGameInstance>())
	{
		GI->CrystalArea = Area ? Area->MapName : FString();
		GI->CrystalRespawn = Respawn;
	}
	// v0.7.9: resting brings the region's defeated enemies back (there is no area load to do it now).
	if (bResetEnemies && Area) { Area->ResetEnemies(); }
	UE_LOG(LogCrystal, Log, TEXT("Rest: HP and MP full, respawn %s in %s"), *Respawn.ToString(), Area ? *Area->MapName : TEXT("?"));
}

ACMBed::ACMBed()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

FText ACMBed::GetInteractVerb() const
{
	return NSLOCTEXT("CM", "PromptSleep", "Sleep");
}

void ACMBed::Interact(ACMHero* Hero)
{
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (!Hero || !GM || IsSleeping()) return;
	const FText Who = Speaker.IsEmpty() ? NSLOCTEXT("CM", "BedName", "Your Bed") : Speaker;
	const FText Ask = !Question.IsEmpty() ? Question : NSLOCTEXT("CM", "BedAsk", "Your own bed, soft and familiar. Get some rest?");
	TWeakObjectPtr<ACMHero> WeakHero(Hero);
	TWeakObjectPtr<ACMBed> Self(this);
	GM->StartDialogue(Who, { Ask }, { NSLOCTEXT("CM", "BedYes", "Sleep"), NSLOCTEXT("CM", "BedNo", "Not now") },
		[WeakHero, Self](int32 Choice)
		{
			if (Choice != 0 || !WeakHero.IsValid() || !Self.IsValid()) return;
			if (Self->Price > 0)
			{
				if (WeakHero->Gold < Self->Price)
				{
					if (ACMGameMode* G = Self->GetWorld()->GetAuthGameMode<ACMGameMode>()) { G->ShowMessage(NSLOCTEXT("CM", "BedPoor", "You don't have enough gold."), 2.5f); }
					return;
				}
				WeakHero->AddGold(-Self->Price);
			}
			Self->Sleep(WeakHero.Get());
		}, this);
}

void ACMBed::Fade(float From, float To, float Seconds)
{
	const ACMHero* H = Sleeper.Get();
	APlayerController* PC = H ? Cast<APlayerController>(H->GetController()) : nullptr;
	if (PC && PC->PlayerCameraManager) { PC->PlayerCameraManager->StartCameraFade(From, To, Seconds, FLinearColor::Black, false, true); }
}

void ACMBed::Sleep(ACMHero* Hero)
{
	if (!Hero || Hero->IsDead() || IsSleeping()) return;
	Sleeper = Hero;
	SleepTime = 0.f;
	bRested = bFadedIn = false;
	Hero->bCutsceneLock = true; // letterbox bars, no input, no HUD
	Fade(0.f, 1.f, 0.9f);
	CMSfx::DuckMusic(this, 0.3f, 4.f);
	UE_LOG(LogCrystal, Log, TEXT("Bed: sleeping"));
}

void ACMBed::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (SleepTime < 0.f) return;
	SleepTime += DeltaSeconds;
	ACMHero* H = Sleeper.Get();
	if (!H) { SleepTime = -1.f; return; }
	if (!bRested && SleepTime >= 1.1f)
	{
		// In the dark: up beside the bed, rested, and the night is over.
		bRested = true;
		H->TeleportTo(WakeSpot, H->GetActorRotation()); // nudged clear of furniture if it overlaps
		H->SetFacingYaw(WakeYaw);
		CMRest::Rest(H, WakeSpot);
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>(); GI && (GI->TimeOfDay >= 19.f || GI->TimeOfDay < 6.f)) { GI->TimeOfDay = 7.f; }
	}
	if (!bFadedIn && SleepTime >= 2.6f)
	{
		bFadedIn = true;
		Fade(1.f, 0.f, 1.2f);
		CMSfx::Play(this, TEXT("CrystalSave"), 0.35f, 1.3f, 0.f);
		H->PlayClip(TEXT("IdleStretch"), ACMHero::EClipLayer::Base, TEXT("woke up in bed")); // only if the clip exists
	}
	if (SleepTime >= 3.6f)
	{
		SleepTime = -1.f;
		H->bCutsceneLock = false;
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
		{
			GM->ShowMessage(NSLOCTEXT("CM", "BedRested", "You feel rested. If you fall, you'll wake up here."), 3.f);
		}
	}
}
