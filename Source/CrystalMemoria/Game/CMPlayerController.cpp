#include "Game/CMPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "World/CMLayout.h"
#include "RHIStats.h"
#include "Components/LightComponent.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Containers/Ticker.h"
#include "Game/CMAnimStage.h"
#include "Game/CMHUD.h"
#include "Game/CMMenu.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameMode.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "InputKeyEventArgs.h"
#include "Containers/Ticker.h"
#include "CrystalMemoria.h"
#include "World/CMDayNight.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"

ACMPlayerController::ACMPlayerController()
{
	bShowMouseCursor = false;
}

UCMMenu* ACMPlayerController::GetMenu() const
{
	const ACMHUD* H = Cast<ACMHUD>(MyHUD);
	return H ? H->GetMenu() : nullptr;
}

bool ACMPlayerController::IsTitleOpen() const
{
	const UCMMenu* M = GetMenu();
	return M && M->IsTitle();
}

bool ACMPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Key.IsGamepadKey())
	{
		if (Params.Event == IE_Pressed || (Params.Event == IE_Axis && FMath::Abs(Params.AmountDepressed) > 0.5f)) { bUsingGamepad = true; }
	}
	else if (Params.Event == IE_Pressed) { bUsingGamepad = false; }
	// The Hero Animation Stage uses Tab to switch between the Hero and the Puppy (not the menu).
	const bool bStageKey = Params.Key == EKeys::Tab && ACMAnimStage::Get(GetWorld());
	if (UCMMenu* M = GetMenu(); M && !bStageKey)
	{
		if (Params.Event == IE_Axis) { M->HandleAxis(Params.Key, Params.AmountDepressed); }
		if (M->HandleKey(Params.Key, Params.Event))
		{
			// Releases always reach the game too, so no key is left "held" behind a menu.
			if (Params.Event == IE_Released) { return Super::InputKey(Params); }
			return true;
		}
	}
	return Super::InputKey(Params);
}

void ACMPlayerController::CMLayoutReload()
{
#if !UE_BUILD_SHIPPING
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	ACMHero* Hero = Cast<ACMHero>(GetPawn());
	if (!GI || !GM || !GM->GetArea() || !Hero) return;
	Hero->SaveState(GI->HeroState);
	GI->bDevReload = true;
	GI->DevReloadAt = Hero->GetActorLocation();
	GI->DevReloadYaw = Hero->GetActorRotation().Yaw;
	GI->CameFromArea = NAME_None;
	UE_LOG(LogCrystal, Log, TEXT("Layout: reloading %s"), *GM->GetArea()->MapName);
	UGameplayStatics::OpenLevel(this, FName(*FString::Printf(TEXT("L_%s"), *GM->GetArea()->MapName)));
#endif
}

void ACMPlayerController::CMLayoutInfo()
{
	const TArray<FString>& R = CMLayout::LastReport();
	if (R.Num() == 0) { UE_LOG(LogCrystal, Log, TEXT("Layout: no layout file applied (folder %s)"), *CMLayout::ExchangeDir()); }
	for (const FString& L : R) { UE_LOG(LogCrystal, Log, TEXT("Layout info: %s"), *L); }
	if (GEngine)
	{
		for (int32 I = R.Num() - 1; I >= 0; --I) { GEngine->AddOnScreenDebugMessage(-1, 15.f, FColor::Cyan, R[I]); }
		if (R.Num() == 0) { GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Cyan, FString::Printf(TEXT("No layout file applied (folder %s)"), *CMLayout::ExchangeDir())); }
	}
}

void ACMPlayerController::CMMenu(int32 Tab) { if (UCMMenu* M = GetMenu()) { M->OpenPause(Tab); } }

void ACMPlayerController::CMMenuKey(FName Key)
{
	if (UCMMenu* M = GetMenu())
	{
		M->HandleKey(FKey(Key), IE_Pressed);
		M->HandleKey(FKey(Key), IE_Released);
	}
}

void ACMPlayerController::CMOptions(FName FocusId)
{
	if (UCMMenu* M = GetMenu()) { M->DevOptions(FocusId); }
}

void ACMPlayerController::CMFocus(FName FocusId)
{
	if (UCMMenu* M = GetMenu()) { M->DevFocus = FocusId; }
}

void ACMPlayerController::CMUpdates(int32 View)
{
	if (UCMMenu* M = GetMenu()) { M->DevUpdateView(View); }
}

void ACMPlayerController::CMChoose(int32 Index)
{
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		// Finish the typewriter first so the choice is live.
		if (!GM->IsDialogueChoosing()) { GM->AdvanceDialogue(); }
		GM->ChooseDialogue(Index);
	}
}

void ACMPlayerController::CMSaveFile(int32 File)
{
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	const ACMHero* Hero = Cast<ACMHero>(GetPawn());
	if (GI && GM && GM->GetArea() && Hero)
	{
		GI->SaveToSlot(File - 1, Hero, GM->GetArea()->MapName, GM->GetArea()->DisplayName.ToString());
	}
}

void ACMPlayerController::CMLoadFile(int32 File)
{
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->LoadFromSlot(File - 1); }
}

void ACMPlayerController::CMTitle() { if (UCMMenu* M = GetMenu()) { M->OpenTitle(); } }
void ACMPlayerController::CMCloseMenu() { if (UCMMenu* M = GetMenu()) { M->Close(); } }
void ACMPlayerController::CMSavePicker() { if (UCMMenu* M = GetMenu()) { M->OpenSavePicker(); } }

void ACMPlayerController::CMAfter(float Seconds, const FString& Command)
{
	TWeakObjectPtr<ACMPlayerController> Self(this);
	const FString Cmd = Command.Replace(TEXT("+"), TEXT(" ")); // "+" stands for a space inside -ExecCmds
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self, Cmd](float) -> bool
	{
		if (Self.IsValid()) { Self->ConsoleCommand(Cmd); }
		return false;
	}), FMath::Max(0.f, Seconds));
}

void ACMPlayerController::CMOverhead(int32 LongPx, float MarginTiles, float ExposureBias, float PitchDeg)
{
	ACMArea* Area = nullptr;
	Area = ACMArea::Current(this);
	if (!Area) { UE_LOG(LogCrystal, Warning, TEXT("CMOverhead: no area")); return; }
	Area->ForceLoadAll(); // v0.7.9: the picture needs every chunk, not just those around the hero
	const FCMTileMap& M = Area->GetMap();
	UE_LOG(LogCrystal, Log, TEXT("Overhead: area %s is %d x %d tiles"), *Area->MapName, M.Width, M.Height);
	for (int32 I = 0; I < Area->GetHouses().Num(); ++I)
	{
		const CMWorld::FHouse& H = Area->GetHouses()[I];
		UE_LOG(LogCrystal, Log, TEXT("Overhead: house %d min %d %d max %d %d door %d shop %d"), I, H.Min.X, H.Min.Y, H.Max.X, H.Max.Y, H.Door, H.Shop);
	}
	// World rectangle: the map plus a margin, in tiles. Tile (x, y) spans [x, x+1) * TileSize from the actor.
	const float TS = CMWorld::TileSize;
	const FVector O = Area->GetActorLocation();
	const float X0 = O.X - MarginTiles * TS, X1 = O.X + (M.Width + MarginTiles) * TS;
	const float Y0 = O.Y - MarginTiles * TS, Y1 = O.Y + (M.Height + MarginTiles) * TS;
	// The picture: x tiles to the right, y tiles down (north up).
	// v0.8 pass 2: a pitch above -90 tilts the view to look north (still orthographic), so cliff
	// and house faces that face south show, as on a hand-drawn town map; the picture's height
	// shrinks to the ground's apparent depth.
	const float Pitch = FMath::Clamp(PitchDeg, -90.f, -30.f);
	const float WX = X1 - X0, WY = (Y1 - Y0) * FMath::Sin(FMath::DegreesToRadians(-Pitch));
	const int32 PxW = WX >= WY ? LongPx : FMath::RoundToInt(LongPx * WX / WY);
	const int32 PxH = WX >= WY ? FMath::RoundToInt(LongPx * WY / WX) : LongPx;

	UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
	RT->RenderTargetFormat = RTF_RGBA8_SRGB;
	RT->ClearColor = FLinearColor::Black;
	RT->InitAutoFormat(PxW, PxH);
	RT->UpdateResourceImmediate(true);

	USceneCaptureComponent2D* C = NewObject<USceneCaptureComponent2D>(this);
	C->ProjectionType = ECameraProjectionMode::Orthographic;
	C->OrthoWidth = WX;
	C->TextureTarget = RT;
	C->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	C->bCaptureEveryFrame = false;
	C->bCaptureOnMovement = false;
	C->bAlwaysPersistRenderingState = true;
	C->ShowFlags.SetFog(false);
	C->ShowFlags.SetVolumetricFog(false);
	C->ShowFlags.SetDepthOfField(false);
	C->ShowFlags.SetMotionBlur(false);
	C->PostProcessSettings.bOverride_DepthOfFieldFstop = true; C->PostProcessSettings.DepthOfFieldFstop = 32.f;
	C->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true; C->PostProcessSettings.DepthOfFieldFocalDistance = 0.f;
	C->PostProcessSettings.bOverride_VignetteIntensity = true; C->PostProcessSettings.VignetteIntensity = 0.f;
	if (ExposureBias > -50.f)
	{
		// A fixed exposure (EV100 = ExposureBias): auto exposure in a one-off capture overshoots.
		C->PostProcessSettings.bOverride_AutoExposureMethod = true; C->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		C->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true; C->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		C->PostProcessSettings.bOverride_AutoExposureBias = true; C->PostProcessSettings.AutoExposureBias = ExposureBias;
	}
	if (APawn* P = GetPawn()) { C->HiddenActors.Add(P); }
	C->RegisterComponentWithWorld(GetWorld());
	// Straight down; image up = world -Y (north), image right = world +X.
	const FRotator Rot(Pitch, -90.f, 0.f);
	C->SetWorldLocationAndRotation(FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, O.Z) - Rot.Vector() * 40000.f, Rot);

	ACMDayNight* Sky = nullptr;
	for (TActorIterator<ACMDayNight> It(GetWorld()); It; ++It) { Sky = *It; Sky->SetCloudsHidden(true); break; }
	TWeakObjectPtr<ACMDayNight> SkyW(Sky);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Overhead") / (Area->MapName + (ExposureBias > -50.f ? FString::Printf(TEXT("_overhead_ev%+.1f"), ExposureBias) : FString(TEXT("_overhead")))
		+ (Pitch > -89.f ? FString::Printf(TEXT("_p%.0f"), -Pitch) : FString()) + TEXT(".png"));
	TWeakObjectPtr<ACMPlayerController> Self(this);
	TSharedRef<int32> Count = MakeShared<int32>(0);
	// Capture over several frames so shadows and lighting settle, then save the last one.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self, C, RT, Path, Count, PxW, PxH, SkyW](float) -> bool
	{
		if (!Self.IsValid() || !IsValid(C)) return false;
		C->CaptureScene();
		if (++(*Count) < 24) return true;
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		if (FTextureRenderTargetResource* R = RT->GameThread_GetRenderTargetResource()) { R->ReadPixels(Pixels); }
		if (Pixels.Num() == PxW * PxH)
		{
			for (FColor& P : Pixels) { P.A = 255; }
			FImageView View(Pixels.GetData(), PxW, PxH);
			const bool bOk = FImageUtils::SaveImageByExtension(*Path, View);
			UE_LOG(LogCrystal, Log, TEXT("Overhead: saved %s (%d x %d) %s"), *Path, PxW, PxH, bOk ? TEXT("ok") : TEXT("FAILED"));
		}
		else { UE_LOG(LogCrystal, Warning, TEXT("Overhead: read %d pixels, expected %d"), Pixels.Num(), PxW * PxH); }
		C->DestroyComponent();
		if (SkyW.IsValid()) { SkyW->SetCloudsHidden(false); }
		return false;
	}), 0.1f);
}

void ACMPlayerController::CMPerf(float Seconds, const FString& Tag)
{
#if !UE_BUILD_SHIPPING
	// What is in the world: procedural mesh components, their sections and triangles (visible ones).
	int32 Pmc = 0, Sections = 0, Shadowed = 0; int64 Tris = 0; int32 Ism = 0; int64 Instances = 0;
	for (TObjectIterator<UProceduralMeshComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || !It->IsRegistered() || !It->IsVisible()) continue;
		++Pmc; Shadowed += It->CastShadow ? 1 : 0;
		for (int32 S = 0; S < It->GetNumSections(); ++S) { if (const FProcMeshSection* Sec = It->GetProcMeshSection(S)) { if (Sec->bSectionVisible && Sec->ProcIndexBuffer.Num()) { ++Sections; Tris += Sec->ProcIndexBuffer.Num() / 3; } } }
	}
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It) { if (It->GetWorld() == GetWorld() && It->IsRegistered()) { ++Ism; Instances += It->GetInstanceCount(); } }
	int32 Lights = 0; for (TObjectIterator<ULightComponent> It; It; ++It) { if (It->GetWorld() == GetWorld() && It->IsRegistered() && It->IsVisible() && It->Intensity > 0.f) { ++Lights; } }
	struct FAcc { double T = 0; int32 N = 0; double Game = 0, Render = 0, Gpu = 0; double Draws = 0, Prims = 0; TArray<float> Dts; };
	TSharedRef<FAcc> A = MakeShared<FAcc>();
	const FString Info = FString::Printf(TEXT("pmc %d (shadow %d) sections %d tris %lld ism %d (%lld inst) lights %d"), Pmc, Shadowed, Sections, Tris, Ism, Instances, Lights);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([A, Seconds, Tag, Info](float Dt) -> bool
	{
		A->T += Dt; ++A->N; A->Dts.Add(Dt);
		A->Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
		A->Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		A->Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
		A->Draws += GNumDrawCallsRHI[0]; A->Prims += GNumPrimitivesDrawnRHI[0];
		if (A->T < Seconds) return true;
		A->Dts.Sort();
		const float P95 = A->Dts[FMath::Min(A->Dts.Num() - 1, (int32)(A->Dts.Num() * 0.95f))];
		const float P99 = A->Dts[FMath::Min(A->Dts.Num() - 1, (int32)(A->Dts.Num() * 0.99f))];
		UE_LOG(LogCrystal, Log, TEXT("CMPerf %s: %.1f fps avg (%.2f ms; p95 %.2f ms, p99 %.2f ms) game %.2f render %.2f gpu %.2f ms, draws %.0f prims %.0f; %s"),
			*Tag, A->N / A->T, 1000.0 * A->T / A->N, P95 * 1000.f, P99 * 1000.f, A->Game / A->N, A->Render / A->N, A->Gpu / A->N, A->Draws / A->N, A->Prims / A->N, *Info);
		return false;
	}));
#endif
}
