#include "Game/CMGameMode.h"
#include "Game/CMCinematic.h"
#include "Game/CMBossCard.h"
#include "Game/CMHUD.h"
#include "CrystalMemoria.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "Game/CMGameInstance.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "World/CMDayNight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "Game/CMPlayerController.h"
#include "Game/CMMenu.h"
#include "Game/CMMusic.h"
#include "World/CMWorldMap.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

float ACMGameMode::TypeSpeed = 60.f;

static TAutoConsoleVariable<int32> CVarOpenWorld(TEXT("cm.OpenWorld"), 1, TEXT("v0.7.9: 1 = every region of World.txt in one seamless world; 0 = one area per level with a load between them, as before. Read when a level loads."));

ACMGameMode::ACMGameMode()
{
	DefaultPawnClass = ACMHero::StaticClass();
	HUDClass = ACMHUD::StaticClass();
	PlayerControllerClass = ACMPlayerController::StaticClass();
}

void ACMGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	EnsureLighting();
	FindOrCreateArea();
}

ACMArea* ACMGameMode::FindOrCreateArea()
{
	if (Area) return Area;
	UWorld* World = GetWorld();
	FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	FString MapFile = DefaultMapName;
	if (LevelName.StartsWith(TEXT("L_"))) { MapFile = LevelName.RightChop(2); }
	TArray<ACMArea*> Placed;
	for (TActorIterator<ACMArea> It(World); It; ++It) { Placed.Add(*It); }
	if (Placed.Num() > 0) { MapFile = Placed[0]->MapName; }

	// v0.7.9: the open world. Whichever level this is, every region is here, each at its place.
	if (CVarOpenWorld.GetValueOnGameThread() != 0) { WorldData = FCMWorldData::Load(); }
	if (WorldData.IsValid() && WorldData->Find(MapFile) == INDEX_NONE) { WorldData.Reset(); } // a place outside the world (an interior)
	if (WorldData.IsValid())
	{
		for (int32 I = 0; I < WorldData->Regions.Num(); ++I)
		{
			const FCMRegion& R = WorldData->Regions[I];
			ACMArea* A = nullptr;
			for (ACMArea* P : Placed) { if (P->MapName == R.Name) { A = P; break; } }
			if (A)
			{
				A->SetWorld(WorldData, I);
			}
			else
			{
				const FTransform T(FVector(R.Offset.X * CMWorld::TileSize, R.Offset.Y * CMWorld::TileSize, 0.f));
				FActorSpawnParameters P;
				P.bDeferConstruction = true;
				A = World->SpawnActor<ACMArea>(ACMArea::StaticClass(), T, P);
				if (A)
				{
					A->MapName = R.Name;
					A->SetWorld(WorldData, I);
					A->FinishSpawning(T);
				}
			}
			if (!A) continue;
			Areas.Add(A);
			if (R.Name == MapFile) { Area = A; }
		}
		if (!Area && Areas.Num() > 0) { Area = Areas[0]; }
	}
	else
	{
		Area = Placed.Num() > 0 ? Placed[0] : nullptr;
		if (!Area)
		{
			FActorSpawnParameters P;
			P.bDeferConstruction = true;
			Area = World->SpawnActor<ACMArea>(ACMArea::StaticClass(), FTransform::Identity, P);
			if (Area)
			{
				Area->MapName = MapFile;
				Area->FinishSpawning(FTransform::Identity);
			}
		}
		if (Area) { Areas.Add(Area); }
	}
	for (ACMArea* A : Areas) { if (A) { A->EnsureBuilt(); } }
	return Area;
}

ACMArea* ACMGameMode::GetArea() const
{
	if (Areas.Num() > 1)
	{
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const FVector At = Pawn->GetActorLocation();
			for (ACMArea* A : Areas) { if (A && A->OwnsPoint(At)) return A; }
		}
	}
	return Area;
}

ACMArea* ACMGameMode::AreaNamed(const FString& MapName) const
{
	for (ACMArea* A : Areas) { if (A && A->MapName == MapName) return A; }
	return nullptr;
}

void ACMGameMode::UpdateWorld()
{
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	// Walking into another region: its name, its music, its enemies back at their posts.
	ACMArea* Now = GetArea();
	if (Now && LastArea.Get() != Now)
	{
		if (LastArea.IsValid())
		{
			UE_LOG(LogCrystal, Log, TEXT("World: the hero walked from %s into %s"), *LastArea->MapName, *Now->MapName);
			// v0.8.0 (Matt): the first visit plays a camera pan with the name written large; later visits just show the name.
			ACMHero* H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0));
			ACMCinematic* Cine = ACMCinematic::Get(this);
			const bool bFirst = GI && !GI->RevealedRegions.Contains(FName(*Now->MapName));
			if (bFirst && H && Cine && !H->bCutsceneLock && !H->IsDead())
			{
				const FVector Dir = H->GetVelocity().GetSafeNormal2D();
				Cine->PlayAreaIntro(H, Now->DisplayName, H->GetActorLocation() + Dir * 1300.f, Dir);
			}
			if (!Cine || !Cine->IsPlaying()) { ShowMessage(Now->DisplayName, 4.f); }
			if (GI && GI->Music) { GI->Music->Play(UCMMusic::TrackForArea(Now->MapName), 2.5f); }
			Now->ResetEnemies();
		}
		if (GI) { GI->RevealedRegions.Add(FName(*Now->MapName)); }
		LastArea = Now;
	}
	// Characters where the ground is not built (yet, or any more) are held still, so they neither
	// fall nor wander off; they carry on when the hero comes near.
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		ACharacter* C = *It;
		if (C == Hero) continue;
		bool bLive = true;
		const FVector At = C->GetActorLocation();
		for (ACMArea* A : Areas) { if (A && A->OwnsPoint(At)) { bLive = A->IsGroundLive(At); break; } }
		const bool bHeld = Asleep.Contains(C);
		if (bLive == !bHeld) continue;
		C->SetActorTickEnabled(bLive);
		if (UCharacterMovementComponent* Move = C->GetCharacterMovement()) { Move->SetComponentTickEnabled(bLive); }
		if (bLive) { Asleep.Remove(C); } else { Asleep.Add(C); }
	}
	for (auto It = Asleep.CreateIterator(); It; ++It) { if (!It->IsValid()) { It.RemoveCurrent(); } }
}

void ACMGameMode::EnsureLighting()
{
	UWorld* World = GetWorld();
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) { return; } // level already has lighting

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Warm late-afternoon sun with long shadows.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-38.f, -35.f, 0.f), P);
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(7.f);
		L->SetLightColor(FLinearColor(1.f, 0.9f, 0.76f));
		L->SetAtmosphereSunLight(true);
		L->SetDynamicShadowCascades(4);
	}

	AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	USkyAtmosphereComponent* Atmo = NewObject<USkyAtmosphereComponent>(Sky, TEXT("SkyAtmosphere"));
	Sky->SetRootComponent(Atmo);
	Atmo->RegisterComponent();

	ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	if (USkyLightComponent* SL = SkyLight->GetLightComponent())
	{
		SL->SetMobility(EComponentMobility::Movable);
		SL->bRealTimeCapture = true;
		SL->SetIntensity(1.2f);
		SL->RecaptureSky();
	}

	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, -200), FRotator::ZeroRotator, P);
	if (UExponentialHeightFogComponent* F = Fog->GetComponent())
	{
		// Clear around the player, thickening with distance so the far sea melts into the sky.
		F->SetFogDensity(0.03f);
		F->SetFogHeightFalloff(0.2f);
		F->SetStartDistance(3500.f);
		F->SetFogMaxOpacity(1.f);
		F->SetFogInscatteringColor(FLinearColor(0.55f, 0.7f, 0.95f));
	}

	APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	PPV->bUnbound = true;
	FPostProcessSettings& S = PPV->Settings;
	S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = 1.f;
	S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = 1.f;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.6f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.5f;
	S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.05f, 1.05f, 1.05f, 1.f);
	S.bOverride_WhiteTemp = true; S.WhiteTemp = 6100.f;
}

APawn* ACMGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	ACMArea* A = FindOrCreateArea();
	if (!A) return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	FTransform T(FRotator::ZeroRotator, A->GetPlayerStart(GI ? GI->CameFromArea : NAME_None));
	const bool bFromSave = GI && GI->bSpawnAtCrystal;
	// Loading a file: appear beside the crystal it was saved at.
	if (GI && GI->bSpawnAtCrystal)
	{
		GI->bSpawnAtCrystal = false;
		// v0.7.9: the crystal's region is in this world, wherever the level began.
		if (const ACMArea* CA = AreaNamed(GI->CrystalArea))
		{
			// v0.8: saves from before Tidewell's rebuild land beside its Memory Crystal. (v0.7.9: saves
			// from before the open world too: their positions were in the area's own frame.)
			GI->CrystalRespawn = CA->SnapToCrystal(GI->CrystalRespawn);
			T.SetLocation(GI->CrystalRespawn);
		}
	}
	// v0.7.8 (dev): CMLayoutReload rebuilt the area; put the hero back where he stood.
	const bool bDevReload = GI && GI->bDevReload;
	if (bDevReload) { GI->bDevReload = false; T = FTransform(FRotator::ZeroRotator, GI->DevReloadAt); }
	// v0.7.9: the ground around the spot, built and solid before he stands on it.
	for (ACMArea* Each : Areas) { if (Each) { Each->PrimeStreaming(T.GetLocation()); } }
	APawn* Pawn = SpawnDefaultPawnAtTransform(NewPlayer, T);
	if (ACMHero* Hero = Cast<ACMHero>(Pawn); Hero && bDevReload) { Hero->SetFacingYaw(GI->DevReloadYaw); return Pawn; }
	// v0.8: arriving from another area may face a set way (Tidewell: west, out of the gate tunnel into town).
	float Yaw = 0.f;
	if (ACMHero* Hero = Cast<ACMHero>(Pawn); Hero && GI && !bFromSave && A->GetArrivalYaw(GI->CameFromArea, Yaw)) 
	{
		Hero->SetFacingYaw(Yaw);
		UE_LOG(LogCrystal, Log, TEXT("Arrival from %s at %s facing yaw %.0f"), *GI->CameFromArea.ToString(), *T.GetLocation().ToString(), Yaw);
	}
	return Pawn;
}

void ACMGameMode::StartPlay()
{
	Super::StartPlay();
	// The day and night cycle, the sky, clouds and distant mountains.
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ACMDayNight>(ACMDayNight::StaticClass(), FTransform::Identity, P);
	}
	ACMArea* Here = GetArea();
	if (Here) { ShowMessage(Here->DisplayName, 4.f); }
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		if (Here) { GI->RevealedRegions.Add(FName(*Here->MapName)); }
		if (Here && Here->IsInWorld() && GI->Music) { GI->Music->Play(UCMMusic::TrackForArea(Here->MapName), 1.5f); }
		GI->ApplyAudio(this);
	}
	LastArea = Here;
	ACMCinematic::Get(this); // v0.8.0: the camera scenes (area intros, the sleep camera)
	UpdateWorld();
	GetWorldTimerManager().SetTimer(WorldTimer, this, &ACMGameMode::UpdateWorld, 0.2f, true);
}

void ACMGameMode::ShowMessage(const FText& Text, float Seconds)
{
	Message = Text;
	MessageStart = GetWorld()->GetRealTimeSeconds();
	MessageEnd = MessageStart + Seconds;
}

FText ACMGameMode::GetMessage() const { return Message; }

void ACMGameMode::ShowTitleCard(const FText& Text, float Seconds, FName Boss)
{
	TitleCard = Text;
	TitleStart = GetWorld()->GetRealTimeSeconds();
	TitleBoss = NAME_None;
	if (const FCMBossCard* C = Boss.IsNone() ? nullptr : FCMBossCard::Find(Boss))
	{
		TitleBoss = Boss; Seconds = C->Total(); TitleFadeIn = C->FadeIn; TitleFadeOut = C->FadeOut; TitleExit = C->Exit;
		FCMBossCard::WatchSkip(true);
		UE_LOG(LogTemp, Log, TEXT("BossCard: showing %s (%s, %.1f s)"), *Boss.ToString(), C->bSplash ? TEXT("splash") : TEXT("overlay"), Seconds);
	}
	TitleEnd = TitleStart + Seconds;
}

float ACMGameMode::GetTitleCardAlpha() const
{
	if (TitleBoss.IsNone()) return -1.f;
	const float T = GetWorld()->GetRealTimeSeconds();
	if (T < TitleStart || T > TitleEnd) return -1.f;
	const float Out = TitleExit != 0 ? 1.f : FMath::Clamp((TitleEnd - T) / TitleFadeOut, 0.f, 1.f);
	return FMath::SmoothStep(0.f, 1.f, FMath::Min(FMath::Clamp((T - TitleStart) / TitleFadeIn, 0.f, 1.f), Out));
}

float ACMGameMode::GetTitleCardExit() const
{
	if (TitleBoss.IsNone() || TitleExit == 0) return 0.f;
	const float T = GetWorld()->GetRealTimeSeconds();
	if (T < TitleStart || T > TitleEnd) return 0.f;
	return FMath::Clamp(1.f - (TitleEnd - T) / TitleFadeOut, 0.f, 1.f);
}

void ACMGameMode::SkipTitleCard()
{
	const float T = GetWorld()->GetRealTimeSeconds();
	if (TitleBoss.IsNone() || T > TitleEnd) return;
	if (TitleExit != 0)
	{
		// A swipe or fold: carry on from where it is, quickly.
		const float Done = GetTitleCardExit();
		TitleFadeOut = 0.45f;
		TitleEnd = FMath::Min(TitleEnd, T + 0.45f * (1.f - Done));
		UE_LOG(LogTemp, Log, TEXT("BossCard: skipped at %.2f s"), T - TitleStart);
		return;
	}
	const float A = FMath::Max(0.f, GetTitleCardAlpha());
	TitleFadeOut = 0.3f;
	TitleEnd = FMath::Min(TitleEnd, T + 0.3f * A); // fade out from where it is
	UE_LOG(LogTemp, Log, TEXT("BossCard: skipped at %.2f s"), T - TitleStart);
}

float ACMGameMode::GetTitleCardProgress() const
{
	const float T = GetWorld()->GetRealTimeSeconds();
	if (T < TitleStart || T > TitleEnd || TitleEnd <= TitleStart) return -1.f;
	return (T - TitleStart) / (TitleEnd - TitleStart);
}

void ACMGameMode::ShowBubble(AActor* Over, const FText& Text, float Seconds, float Height)
{
	const float Now = GetWorld()->GetTimeSeconds();
	Bubbles.RemoveAll([Now, Over](const FBubble& B) { return B.End < Now || !B.Actor.IsValid() || B.Actor.Get() == Over; });
	FBubble B;
	B.Actor = Over; B.Text = Text; B.Start = Now; B.End = Now + Seconds; B.Height = Height;
	Bubbles.Add(B);
}

void ACMGameMode::ScreenFlash(const FLinearColor& Color, float Seconds)
{
	FlashColor = Color;
	FlashStart = GetWorld()->GetRealTimeSeconds();
	FlashEnd = FlashStart + Seconds;
}

FLinearColor ACMGameMode::GetScreenFlash() const
{
	const float T = GetWorld()->GetRealTimeSeconds();
	if (T > FlashEnd || FlashEnd <= FlashStart) return FLinearColor::Transparent;
	FLinearColor C = FlashColor;
	C.A *= FMath::Square(1.f - (T - FlashStart) / (FlashEnd - FlashStart));
	return C;
}

float ACMGameMode::GetMessageAlpha() const
{
	const float T = GetWorld()->GetRealTimeSeconds();
	if (T > MessageEnd) return 0.f;
	return FMath::Clamp(FMath::Min((T - MessageStart) * 4.f, (MessageEnd - T) * 2.f), 0.f, 1.f);
}

void ACMGameMode::OnHeroDied(ACMHero* Hero)
{
	ShowMessage(NSLOCTEXT("CM", "Fallen", "You have fallen... the crystal remembers you."), 2.5f);
	TWeakObjectPtr<ACMHero> WeakHero(Hero);
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, [this, WeakHero]()
	{
		if (WeakHero.IsValid() && Area)
		{
			WeakHero->Revive(GetRespawnLocation());
		}
	}, 2.5f, false);
}

FVector ACMGameMode::GetRespawnLocation() const
{
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	if (const ACMArea* CA = GI && !GI->CrystalArea.IsEmpty() ? AreaNamed(GI->CrystalArea) : nullptr)
	{
		return CA->SnapToCrystal(GI->CrystalRespawn); // last Memory Crystal touched in this area (v0.8: moved if from an older layout)
	}
	return Area ? Area->GetPlayerStart(GI ? GI->CameFromArea : NAME_None) : FVector::ZeroVector;
}

void ACMGameMode::StartDialogue(const FText& Speaker, const TArray<FText>& Pages, const TArray<FText>& Choices, TFunction<void(int32)> OnChoice, AActor* SpeakerActor)
{
	if (Pages.Num() == 0) return;
	DialogueActor = SpeakerActor;
	DialogueSpeaker = Speaker;
	DialoguePages = Pages;
	DialoguePage = 0;
	DialogueChoices = Choices;
	DialogueOnChoice = MoveTemp(OnChoice);
	DialoguePageStart = GetWorld()->GetRealTimeSeconds();
}

void ACMGameMode::AdvanceDialogue()
{
	// First press while the line is still typing shows it in full.
	const float FullTime = GetDialoguePage().ToString().Len() / TypeSpeed;
	if (GetDialoguePageAge() < FullTime)
	{
		DialoguePageStart -= FullTime;
		return;
	}
	if (IsDialogueChoosing()) return; // waits for ChooseDialogue
	if (++DialoguePage >= DialoguePages.Num())
	{
		DialoguePages.Reset();
		DialoguePage = 0;
		return;
	}
	DialoguePageStart = GetWorld()->GetRealTimeSeconds();
}

bool ACMGameMode::IsDialogueChoosing() const
{
	return IsDialogueOpen() && IsLastDialoguePage() && DialogueChoices.Num() > 0
		&& GetDialoguePageAge() >= GetDialoguePage().ToString().Len() / TypeSpeed;
}

void ACMGameMode::ChooseDialogue(int32 Index)
{
	if (!IsDialogueChoosing()) return;
	TFunction<void(int32)> Callback = MoveTemp(DialogueOnChoice);
	DialoguePages.Reset();
	DialogueChoices.Reset();
	DialoguePage = 0;
	if (Callback) { Callback(Index); }
}

float ACMGameMode::GetDialoguePageAge() const
{
	return GetWorld()->GetRealTimeSeconds() - DialoguePageStart;
}

void ACMGameMode::TravelToArea(FName AreaName)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastTravelAttempt < 2.f) return;
	LastTravelAttempt = Now;
	const FString Package = FString::Printf(TEXT("/Game/Maps/L_%s"), *AreaName.ToString());
	if (FPackageName::DoesPackageExist(Package))
	{
		// Remember where the hero came from (to arrive at the matching entrance) and their progress.
		if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
		{
			GI->CameFromArea = GetArea() ? FName(*GetArea()->MapName) : NAME_None;
			if (const ACMHero* Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)))
			{
				Hero->SaveState(GI->HeroState);
			}
		}
		const FName Level(*FString::Printf(TEXT("L_%s"), *AreaName.ToString()));
		// Blur and wipe across the screen in the direction the hero is heading, then load.
		APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
		ACMPlayerController* CPC = Cast<ACMPlayerController>(PC);
		UCMMenu* Menu = CPC ? CPC->GetMenu() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Menu && Pawn)
		{
			FVector2D Dir(1, 0);
			const FVector V = Pawn->GetVelocity().GetSafeNormal2D();
			FVector2D A, B;
			if (!V.IsNearlyZero() && PC->ProjectWorldLocationToScreen(Pawn->GetActorLocation(), A) && PC->ProjectWorldLocationToScreen(Pawn->GetActorLocation() + V * 200.f, B))
			{
				const FVector2D D = B - A;
				Dir = FMath::Abs(D.X) >= FMath::Abs(D.Y) ? FVector2D(FMath::Sign(D.X), 0) : FVector2D(0, FMath::Sign(D.Y));
			}
			TWeakObjectPtr<ACMGameMode> Self(this);
			Menu->StartTransitionOut(Dir, [Self, Level]() { if (Self.IsValid()) { UGameplayStatics::OpenLevel(Self.Get(), Level); } });
		}
		else
		{
			UGameplayStatics::OpenLevel(this, Level);
		}
	}
	else
	{
		ShowMessage(FText::Format(NSLOCTEXT("CM", "NotBuilt", "The road to {0} is not open yet."), FText::FromName(AreaName)));
	}
}
