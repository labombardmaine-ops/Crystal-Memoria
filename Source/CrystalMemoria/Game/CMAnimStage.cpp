#include "Game/CMAnimStage.h"
#include "Characters/CMHero.h"
#include "Characters/CMAnimClip.h"
#include "CrystalMemoria.h"
#include "Game/CMUIKit.h"
#include "Game/CMItems.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"



namespace
{
	const float Speeds[4] = { 1.f, 0.5f, 0.25f, 0.1f };
	const float FloorVoxel = 25.f;     // 4 voxels to the metre
	const int32 FloorSize = 96;        // 24 m square
}

ACMAnimStage::ACMAnimStage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Floor = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Floor"));
	Floor->SetupAttachment(Root);
	Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Floor->SetCastShadow(false);
}

bool ACMAnimStage::Requested()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return FParse::Param(FCommandLine::Get(), TEXT("CMStage"));
#endif
}

ACMAnimStage* ACMAnimStage::Get(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ACMAnimStage> It(const_cast<UWorld*>(World)); It; ++It) { return *It; }
	return nullptr;
}

void ACMAnimStage::BeginPlay()
{
	Super::BeginPlay();
	// A plain floor with a faint metre grid; it scrolls under the feet in treadmill mode.
	using namespace CMPal;
	FCMVoxelGrid G(FloorSize, FloorSize, 1);
	for (int32 Y = 0; Y < FloorSize; ++Y)
		for (int32 X = 0; X < FloorSize; ++X)
		{
			G.Set(X, Y, 0, (X % 4 == 0 || Y % 4 == 0) ? Stone0 : Stone1);
		}
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	CMVoxelMesher::BuildSection(Floor, 0, G, FloorVoxel, FVector(-FloorSize * FloorVoxel * 0.5f, -FloorSize * FloorVoxel * 0.5f, -FloorVoxel), false, Mat);

	Cam = GetWorld()->SpawnActor<ACameraActor>(GetActorLocation(), FRotator::ZeroRotator);
	if (Cam && Cam->GetCameraComponent())
	{
		Cam->GetCameraComponent()->SetFieldOfView(40.f);
		Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->ConsoleCommand(TEXT("CMHour 12"));
	}
	Say(TEXT("Hero Animation Stage: saving is off while it runs"), 5.f);
	UE_LOG(LogCrystal, Log, TEXT("AnimStage: open at %s"), *GetActorLocation().ToString());
}

void ACMAnimStage::Say(const FString& S, float Seconds)
{
	Status = S;
	StatusUntil = FPlatformTime::Seconds() + Seconds;
	UE_LOG(LogCrystal, Log, TEXT("AnimStage: %s"), *S);
}

FString ACMAnimStage::SheetPath(const FString& Clip) const
{
	const FString Ex = CMAnim::FLibrary::Get().ExchangeFolder();
	const bool bEx = !Ex.IsEmpty() && IFileManager::Get().DirectoryExists(*Ex);
	return (bEx ? Ex / TEXT("_preview") : FPaths::ProjectSavedDir() / TEXT("AnimPreview")) / TEXT("Hero") / Clip + TEXT(".jpg");
}

void ACMAnimStage::QueueSheet(const FString& Clip)
{
	SheetQueue.Remove(Clip);
	SheetQueue.Add(Clip);
}

void ACMAnimStage::PlaceHero()
{
	ACMHero* H = Hero.Get();
	if (!H) return;
	H->bCutsceneLock = true;
	if (UCharacterMovementComponent* M = H->GetCharacterMovement()) { M->StopMovementImmediately(); M->DisableMovement(); }
	const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	H->SetActorLocation(GetActorLocation() + FVector(0, 0, Half), false, nullptr, ETeleportType::ResetPhysics);
	H->BodyYaw = 0.f;
	H->SetSwordSheathed(false);
	bPlaced = true;
}

void ACMAnimStage::RefreshClips()
{
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
	const FString Cur = Clips.IsValidIndex(Index) ? Clips[Index] : FString();
	TArray<FString> Names;
	FString NewStudio;
	for (const FString& Key : Lib.Keys())
	{
		FString Rig, Name;
		if (!Key.Split(TEXT("/"), &Rig, &Name) || Rig != TEXT("Hero")) continue;
		Names.Add(Name);
		const CMAnim::FClip* C = Lib.Find(Rig, FName(*Name));
		if (!C || !C->bStudio) { StudioStamps.Remove(Name); continue; }
		const FDateTime* Old = StudioStamps.Find(Name);
		if (!Old || *Old != C->Stamp)
		{
			StudioStamps.Add(Name, C->Stamp);
			if (bStampsKnown) { NewStudio = Name; }
		}
	}
	Clips = Names;
	Index = FMath::Max(0, Clips.IndexOfByKey(Cur));
	if (!NewStudio.IsEmpty())
	{
		// A clip just arrived from the Animation Studio: show it and make its contact sheet.
		Select(Clips.IndexOfByKey(NewStudio));
		QueueSheet(NewStudio);
		Say(FString::Printf(TEXT("New from the Studio: %s (contact sheet on its way)"), *NewStudio), 5.f);
	}
	bStampsKnown = true;
}

void ACMAnimStage::Select(int32 NewIndex)
{
	if (Clips.Num() == 0) return;
	Index = (NewIndex % Clips.Num() + Clips.Num()) % Clips.Num();
	PlayCurrent();
}

void ACMAnimStage::PlayCurrent()
{
	ACMHero* H = Hero.Get();
	if (!H || !Clips.IsValidIndex(Index) || H->IsAnimPreviewBusy()) return;
	H->CMAnimPlay(Clips[Index]);
	H->AnimPreviewRate = Speeds[SpeedIdx];
	H->bAnimPreviewPaused = bPaused;
}

void ACMAnimStage::StepFrames(int32 N)
{
	ACMHero* H = Hero.Get();
	if (!H || H->IsAnimPreviewBusy()) return;
	bPaused = true;
	H->bAnimPreviewPaused = true;
	H->AnimPreviewLayer.Time = FMath::Max(0.f, H->AnimPreviewLayer.Time + N / 30.f);
}

void ACMAnimStage::ApplyGear()
{
	ACMHero* H = Hero.Get();
	if (!H) return;
	// A show key in the playing clip wins (the hero applies it); otherwise the toggles decide.
	auto Set = [H](FName Part, USceneComponent* C, bool bOn) { if (C && !H->ClipShown.Contains(Part)) { C->SetVisibility(bOn, true); } };
	const bool bShield = CMItems::Find(H->Equipped[(int32)ECMEquipSlot::Shield]) != nullptr;
	Set(TEXT("Sword"), H->Sword.Get(), bGear);
	Set(TEXT("Shield"), H->ShieldPart, bGear && bShield);
	Set(TEXT("Bow"), H->BowPart, bBow);
	Set(TEXT("Arrow"), H->NockArrow, bBow);
}

void ACMAnimStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Hero.IsValid())
	{
		Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0));
		if (!Hero.IsValid()) return;
		bPlaced = false;
	}
	ACMHero* H = Hero.Get();
	if (!bPlaced) { PlaceHero(); RefreshClips(); Select(FMath::Max(0, Clips.IndexOfByKey(TEXT("Idle")))); }
	// Keep him on the stage, whatever the rest of the game does.
	if (FVector::Dist2D(H->GetActorLocation(), GetActorLocation()) > 50.f) { PlaceHero(); }
	H->bCutsceneLock = true;
	H->BodyYaw = 0.f;
	if (!H->GetActorRotation().IsNearlyZero(0.5f)) { H->SetActorRotation(FRotator::ZeroRotator); }

	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRefresh) { NextRefresh = Now + 0.5; RefreshClips(); }

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (PC && !H->IsAnimPreviewBusy())
	{
		bool bAny = false;
		auto Pressed = [PC, &bAny](const FKey& K) { const bool b = PC->WasInputKeyJustPressed(K); bAny |= b; return b; };
		const float Dist0 = Dist, Yaw0 = OrbitYaw, Pitch0 = OrbitPitch, Look0 = LookZ;
		if (Pressed(EKeys::Right) || Pressed(EKeys::Gamepad_DPad_Right)) { Select(Index + 1); }
		if (Pressed(EKeys::Left) || Pressed(EKeys::Gamepad_DPad_Left)) { Select(Index - 1); }
		if (Pressed(EKeys::SpaceBar) || Pressed(EKeys::Gamepad_FaceButton_Bottom)) { bPaused = !bPaused; H->bAnimPreviewPaused = bPaused; }
		if (Pressed(EKeys::Period) || Pressed(EKeys::Gamepad_RightShoulder)) { StepFrames(1); }
		if (Pressed(EKeys::Comma) || Pressed(EKeys::Gamepad_LeftShoulder)) { StepFrames(-1); }
		const FKey SpeedKeys[4] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
		for (int32 I = 0; I < 4; ++I) { if (Pressed(SpeedKeys[I])) { SpeedIdx = I; } }
		if (Pressed(EKeys::Gamepad_FaceButton_Left)) { SpeedIdx = (SpeedIdx + 1) % 4; }
		H->AnimPreviewRate = Speeds[SpeedIdx];
		if (Pressed(EKeys::T) || Pressed(EKeys::Gamepad_FaceButton_Top)) { bTreadmill = !bTreadmill; Say(bTreadmill ? TEXT("Treadmill on") : TEXT("Treadmill off"), 1.5f); }
		if (Pressed(EKeys::G) || Pressed(EKeys::Gamepad_FaceButton_Right)) { bGear = !bGear; }
		if (Pressed(EKeys::B) || Pressed(EKeys::Gamepad_LeftTrigger)) { bBow = !bBow; }
		if (Pressed(EKeys::P) || Pressed(EKeys::Gamepad_Special_Left)) { if (Clips.IsValidIndex(Index)) { QueueSheet(Clips[Index]); Say(TEXT("Contact sheet queued"), 2.f); } }
		if (Pressed(EKeys::Home)) { OrbitYaw = 35.f; OrbitPitch = 8.f; Dist = 950.f; LookZ = 105.f; }
		// Camera: A/D orbit, W/S zoom, Q/E height; the right stick orbits and zooms.
		const float Dt = FMath::Min(DeltaSeconds, 0.05f);
		if (PC->IsInputKeyDown(EKeys::A)) { OrbitYaw += 90.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::D)) { OrbitYaw -= 90.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::W)) { Dist -= 300.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::S)) { Dist += 300.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::E)) { LookZ += 80.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::Q)) { LookZ -= 80.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::R)) { OrbitPitch += 40.f * Dt; }
		if (PC->IsInputKeyDown(EKeys::F)) { OrbitPitch -= 40.f * Dt; }
		OrbitYaw -= PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX) * 120.f * Dt;
		Dist -= PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY) * 300.f * Dt;
		OrbitPitch += PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY) * 40.f * Dt;
		Dist = FMath::Clamp(Dist, 150.f, 2000.f);
		LookZ = FMath::Clamp(LookZ, 0.f, 260.f);
		OrbitPitch = FMath::Clamp(OrbitPitch, -20.f, 75.f);
		// One line per key press (and per camera move that ends), so a scripted run can check every key.
		const bool bCamMoved = Dist != Dist0 || OrbitYaw != Yaw0 || OrbitPitch != Pitch0 || LookZ != Look0;
		if (bAny || (bCamMovedLast && !bCamMoved)) { LogFrames = 2; }
		bCamMovedLast = bCamMoved;
	}

	// Contact sheets wait their turn; when one finishes, the current clip comes back.
	if (!H->IsAnimPreviewBusy())
	{
		if (SheetQueue.Num() > 0)
		{
			const FString C = SheetQueue[0];
			SheetQueue.RemoveAt(0);
			const FString Path = SheetPath(C);
			if (H->StartContactSheet(FName(*C), Path)) { Say(FString::Printf(TEXT("Contact sheet: %s"), *Path), 6.f); }
		}
		else if (!H->bAnimPreview) { PlayCurrent(); }
	}
	ApplyGear();

	// Treadmill: the floor slides back under him at the clip's ground speed.
	const CMAnim::FClip* C = Clips.IsValidIndex(Index) ? CMAnim::FLibrary::Get().Find(TEXT("Hero"), FName(*Clips[Index])) : nullptr;
	if (bTreadmill && C && C->MoveSpeed > 0.f && !H->bAnimPreviewPaused && !H->IsAnimPreviewBusy())
	{
		Scroll = FMath::Fmod(Scroll + C->MoveSpeed * H->HeroScale * H->AnimPreviewRate * DeltaSeconds, 100.f);
	}
	const FVector Fwd = FRotator(0, H->BodyYaw, 0).Vector();
	Floor->SetRelativeLocation(-Fwd * Scroll);

	// The camera orbits his middle, in his own facing frame.
	if (Cam)
	{
		const FVector Feet = H->GetActorLocation() - FVector(0, 0, H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const FVector Target = Feet + FVector(0, 0, LookZ * H->HeroScale);
		const float Facing = H->BodyRoot ? H->BodyRoot->GetComponentRotation().Yaw : H->BodyYaw;
		const FVector Dir = FRotator(OrbitPitch, Facing + OrbitYaw, 0).Vector();
		Cam->SetActorLocationAndRotation(Target + Dir * Dist * H->HeroScale, (-Dir).Rotation());
		if (PC && PC->GetViewTarget() != Cam) { PC->SetViewTarget(Cam); }
	}
	// Logged two frames after the key, once gear and clip changes have been applied.
	if (LogFrames > 0 && --LogFrames == 0)
	{
		UE_LOG(LogCrystal, Log, TEXT("AnimStage state: clip=%s t=%.3f speed=%g paused=%d treadmill=%d gear=%d bow=%d scroll=%.1f cam=(yaw %.0f pitch %.0f dist %.0f z %.0f) sword=%d bowpart=%d"),
				Clips.IsValidIndex(Index) ? *Clips[Index] : TEXT("-"), H->AnimPreviewLayer.Time, Speeds[SpeedIdx], bPaused ? 1 : 0, bTreadmill ? 1 : 0, bGear ? 1 : 0, bBow ? 1 : 0, Scroll,
				OrbitYaw, OrbitPitch, Dist, LookZ, H->Sword && H->Sword->IsVisible() ? 1 : 0, H->BowPart && H->BowPart->IsVisible() ? 1 : 0);
	}
}

void ACMAnimStage::DrawOverlay(UCanvas* Canvas, UCMUIKit* Kit)
{
	if (!Canvas || !Kit) return;
	Kit->Begin(Canvas);
	const float S = Kit->Scale();
	const float Px = Kit->FontPx(2.f), Small = Kit->FontPx(2.f), Line = UCMUIKit::LineHeight(Px) + 4.f * S;
	ACMHero* H = Hero.Get();
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();

	// Left: the clip list.
	const float X0 = 24.f * S, Y0 = 24.f * S, PW = 430.f * S;
	const float PH = (3 + Clips.Num()) * Line + 24.f * S;
	Kit->Glass(X0, Y0, PW, PH, 0.85f);
	Kit->Text(TEXT("HERO ANIMATION STAGE"), X0 + 16.f * S, Y0 + 12.f * S, Kit->FontPx(2.5f), UCMUIKit::GoldText);
	float Y = Y0 + 12.f * S + Line * 1.6f;
	const FString Ex = Lib.ExchangeFolder();
	Kit->Text(Ex.IsEmpty() ? TEXT("Studio folder: off") : FString::Printf(TEXT("Studio folder: %s"), *Ex), X0 + 16.f * S, Y, Kit->FontPx(1.5f), UCMUIKit::TextDim);
	Y += Line;
	for (int32 I = 0; I < Clips.Num(); ++I)
	{
		const CMAnim::FClip* C = Lib.Find(TEXT("Hero"), FName(*Clips[I]));
		const bool bCur = I == Index;
		const FString Tag = C && C->bStudio ? TEXT("Studio") : TEXT("built-in");
		const FLinearColor Col = bCur ? UCMUIKit::Accent : UCMUIKit::TextColor;
		Kit->Text(FString::Printf(TEXT("%s %s"), bCur ? TEXT(">") : TEXT(" "), *Clips[I]), X0 + 16.f * S, Y, Px, Col);
		Kit->TextRight(Tag, X0 + PW - 16.f * S, Y, Px, C && C->bStudio ? UCMUIKit::GoldText : UCMUIKit::TextDim);
		Y += Line;
	}

	// Right: what is playing.
	if (H && Clips.IsValidIndex(Index))
	{
		const CMAnim::FClip* C = Lib.Find(TEXT("Hero"), FName(*Clips[Index]));
		const float RW = 470.f * S, RX = Canvas->ClipX - RW - 24.f * S;
		Kit->Glass(RX, Y0, RW, Line * 5.4f, 0.85f);
		float RY = Y0 + 12.f * S;
		Kit->Text(Clips[Index], RX + 16.f * S, RY, Kit->FontPx(2.5f), UCMUIKit::Accent);
		RY += Line * 1.4f;
		if (C)
		{
			const float T = C->Wrap(H->AnimPreviewLayer.Time);
			Kit->Text(FString::Printf(TEXT("%.3f / %.2f s  %s  frame %d"), T, C->Duration, C->bLoop ? TEXT("loop") : TEXT("once"), FMath::FloorToInt(T * 30.f + 0.001f)), RX + 16.f * S, RY, Px, UCMUIKit::TextColor);
			RY += Line;
			Kit->Text(FString::Printf(TEXT("%s copy  |  speed %gx%s"), C->bStudio ? TEXT("Studio") : TEXT("built-in"), Speeds[SpeedIdx], bPaused ? TEXT("  PAUSED") : TEXT("")), RX + 16.f * S, RY, Px, UCMUIKit::TextColor);
			RY += Line;
			Kit->Text(FString::Printf(TEXT("treadmill %s%s  |  sword+shield %s  |  bow %s"), bTreadmill ? TEXT("on") : TEXT("off"),
				bTreadmill && C->MoveSpeed <= 0.f ? TEXT(" (no moveSpeed)") : TEXT(""), bGear ? TEXT("on") : TEXT("off"), bBow ? TEXT("on") : TEXT("off")), RX + 16.f * S, RY, Kit->FontPx(1.5f), UCMUIKit::TextDim);
		}
	}

	// Bottom: the keys.
	const TCHAR* Keys[] = {
		TEXT("Left/Right  or  D-pad: previous / next clip"),
		TEXT("Space  or  A: pause      , .  or  LB RB: step one frame (1/30 s)"),
		TEXT("1 2 3 4  or  X: speed 1x 0.5x 0.25x 0.1x      T  or  Y: treadmill"),
		TEXT("G  or  pad B: sword and shield      B  or  LT: bow      P  or  View: save contact sheet"),
		TEXT("A/D orbit   W/S zoom   R/F tilt   Q/E height   Home: reset   (right stick: orbit, zoom)"),
	};
	const float KH = UE_ARRAY_COUNT(Keys) * Line + 20.f * S;
	const float KY = Canvas->ClipY - KH - 24.f * S;
	Kit->Glass(X0, KY, Canvas->ClipX - 2.f * X0, KH, 0.8f);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Keys); ++I) { Kit->Text(Keys[I], X0 + 16.f * S, KY + 10.f * S + I * Line, Small, UCMUIKit::TextColor); }

	if (FPlatformTime::Seconds() < StatusUntil || (H && H->IsAnimPreviewBusy()))
	{
		const FString Msg = (H && H->IsAnimPreviewBusy()) ? TEXT("Rendering contact sheet...") : Status;
		Kit->TextCentered(Msg, Canvas->ClipX * 0.5f, KY - Line * 1.5f, Px, UCMUIKit::GoldText);
	}
}
