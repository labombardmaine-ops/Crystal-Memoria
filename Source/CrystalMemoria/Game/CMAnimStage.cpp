#include "Game/CMAnimStage.h"
#include "Characters/CMHero.h"
#include "Characters/CMPuppy.h"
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

TArray<FString> ACMAnimStage::ListClips(const FString& InRig) const
{
	TArray<FString> Names;
	for (const FString& Key : CMAnim::FLibrary::Get().Keys())
	{
		FString Rig, Name;
		if (Key.Split(TEXT("/"), &Rig, &Name) && Rig == InRig) { Names.Add(Name); }
	}
	return Names;
}

void ACMAnimStage::RefreshClips()
{
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
	const FString Cur = Clips.IsValidIndex(Index) ? Clips[Index] : FString();
	FString NewStudio, NewStudioRig;
	for (const FString& Key : Lib.Keys())
	{
		FString Rig, Name;
		if (!Key.Split(TEXT("/"), &Rig, &Name) || (Rig != TEXT("Hero") && Rig != TEXT("Puppy"))) continue;
		const CMAnim::FClip* C = Lib.Find(Rig, FName(*Name));
		if (!C || !C->bStudio) { StudioStamps.Remove(Key); continue; }
		const FDateTime* Old = StudioStamps.Find(Key);
		if (!Old || *Old != C->Stamp)
		{
			StudioStamps.Add(Key, C->Stamp);
			if (bStampsKnown) { NewStudio = Name; NewStudioRig = Rig; }
		}
	}
	Clips = ListClips(SubjectRig());
	Index = FMath::Max(0, Clips.IndexOfByKey(Cur));
	if (!NewStudio.IsEmpty())
	{
		// A clip just arrived from the Animation Studio: show it (on its own rig) and, for the
		// hero, make its contact sheet.
		if (NewStudioRig != SubjectRig()) { SetSubject(NewStudioRig == TEXT("Puppy") ? 1 : 0); }
		Select(Clips.IndexOfByKey(NewStudio));
		if (Subject == 0) { QueueSheet(NewStudio); }
		Say(FString::Printf(TEXT("New from the Studio: %s/%s%s"), *NewStudioRig, *NewStudio, Subject == 0 ? TEXT(" (contact sheet on its way)") : TEXT("")), 5.f);
	}
	bStampsKnown = true;
}

void ACMAnimStage::SetSubject(int32 NewSubject)
{
	NewSubject = FMath::Clamp(NewSubject, 0, 1);
	if (NewSubject == 1 && !Puppy.IsValid()) { Say(TEXT("No puppy here"), 2.f); return; }
	if (NewSubject == Subject) return;
	SubjectIndex[Subject] = Index;
	Subject = NewSubject;
	Clips = ListClips(SubjectRig());
	Index = Clips.Num() ? FMath::Clamp(SubjectIndex[Subject], 0, Clips.Num() - 1) : 0;
	if (Subject == 1 && SubjectIndex[1] == 0) { Index = FMath::Max(0, Clips.IndexOfByKey(TEXT("Idle"))); }
	PlayCurrent();
	Say(FString::Printf(TEXT("Subject: %s"), Subject == 1 ? TEXT("Puppy") : TEXT("Hero")), 2.f);
}

void ACMAnimStage::PlacePuppy()
{
	ACMPuppy* P = Puppy.Get();
	if (!P) return;
	if (!P->IsStaged()) { P->SetStaged(true); }
	// Beside him, facing the same way he does.
	const FVector Spot = GetActorLocation() + FVector(0.f, 170.f, 0.f);
	const float Yaw = Hero.IsValid() && Hero->BodyRoot ? Hero->BodyRoot->GetComponentRotation().Yaw : 0.f;
	if (FVector::Dist(P->GetActorLocation(), Spot) > 1.f || FMath::Abs(FMath::FindDeltaAngleDegrees(P->GetActorRotation().Yaw, Yaw)) > 0.5f) { P->StagePlace(Spot, Yaw); }
}

float ACMAnimStage::SubjectTime() const
{
	if (Subject == 1) { return Puppy.IsValid() ? Puppy->StageLayer.Time : 0.f; }
	if (!Hero.IsValid()) return 0.f;
	return LayerMode == 1 ? Hero->AnimBase.Time : LayerMode == 2 ? Hero->AnimOver.Time : LayerMode == 3 ? Hero->AnimFace.Time : Hero->AnimPreviewLayer.Time;
}

void ACMAnimStage::Select(int32 NewIndex)
{
	if (Clips.Num() == 0) return;
	Index = (NewIndex % Clips.Num() + Clips.Num()) % Clips.Num();
	PlayCurrent();
}

void ACMAnimStage::PlayCurrent()
{
	if (Subject == 1)
	{
		ACMPuppy* P = Puppy.Get();
		if (!P || !Clips.IsValidIndex(Index)) return;
		P->StagePlay(FName(*Clips[Index]));
		P->StageRate = Speeds[SpeedIdx];
		P->bStagePaused = bPaused;
		return;
	}
	ACMHero* H = Hero.Get();
	if (!H || !Clips.IsValidIndex(Index) || H->IsAnimPreviewBusy()) return;
	// Clear the live layers, then play alone or on the chosen layer.
	H->CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("base"));
	H->CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("overlay"));
	H->CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("face"));
	if (LayerMode == 0) { H->CMAnimPlay(Clips[Index]); }
	else { H->CMAnimPlay(TEXT("Hero"), Clips[Index], LayerName(LayerMode)); }
	H->AnimPreviewRate = Speeds[SpeedIdx];
	H->bAnimPreviewPaused = bPaused;
}

void ACMAnimStage::StepFrames(int32 N)
{
	if (Subject == 1)
	{
		if (ACMPuppy* P = Puppy.Get())
		{
			bPaused = true;
			P->bStagePaused = true;
			P->StageLayer.Time = FMath::Max(0.f, P->StageLayer.Time + N / 30.f);
		}
		return;
	}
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
	if (!Puppy.IsValid())
	{
		Puppy = ACMPuppy::Get(GetWorld());
		if (Puppy.IsValid()) { PlacePuppy(); Puppy->StagePlay(TEXT("Idle")); }
	}
	PlacePuppy();
	if (Subject == 1 && !Puppy.IsValid()) { SetSubject(0); }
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
		if (Pressed(EKeys::Tab)) { SetSubject(1 - Subject); }
		if (Subject == 0 && Pressed(EKeys::L)) { LayerMode = (LayerMode + 1) % 4; Say(FString::Printf(TEXT("Layer: %s"), LayerName(LayerMode)), 1.5f); PlayCurrent(); }
		if (Pressed(EKeys::Enter)) { PlayCurrent(); }
		if (Pressed(EKeys::Right) || Pressed(EKeys::Gamepad_DPad_Right)) { Select(Index + 1); }
		if (Pressed(EKeys::Left) || Pressed(EKeys::Gamepad_DPad_Left)) { Select(Index - 1); }
		if (Pressed(EKeys::SpaceBar) || Pressed(EKeys::Gamepad_FaceButton_Bottom))
		{
			bPaused = !bPaused;
			if (Subject == 1) { if (Puppy.IsValid()) { Puppy->bStagePaused = bPaused; } }
			else { H->bAnimPreviewPaused = bPaused; }
		}
		if (Pressed(EKeys::Period) || Pressed(EKeys::Gamepad_RightShoulder)) { StepFrames(1); }
		if (Pressed(EKeys::Comma) || Pressed(EKeys::Gamepad_LeftShoulder)) { StepFrames(-1); }
		const FKey SpeedKeys[4] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
		for (int32 I = 0; I < 4; ++I) { if (Pressed(SpeedKeys[I])) { SpeedIdx = I; } }
		if (Pressed(EKeys::Gamepad_FaceButton_Left)) { SpeedIdx = (SpeedIdx + 1) % 4; }
		if (Subject == 1) { if (Puppy.IsValid()) { Puppy->StageRate = Speeds[SpeedIdx]; } }
		else { H->AnimPreviewRate = Speeds[SpeedIdx]; }
		if (Pressed(EKeys::T) || Pressed(EKeys::Gamepad_FaceButton_Top)) { bTreadmill = !bTreadmill; Say(bTreadmill ? TEXT("Treadmill on") : TEXT("Treadmill off"), 1.5f); }
		if (Pressed(EKeys::G) || Pressed(EKeys::Gamepad_FaceButton_Right)) { bGear = !bGear; }
		if (Pressed(EKeys::B) || Pressed(EKeys::Gamepad_LeftTrigger)) { bBow = !bBow; }
		if (Pressed(EKeys::P) || Pressed(EKeys::Gamepad_Special_Left))
		{
			if (Subject == 1) { Say(TEXT("Contact sheets are for the Hero only for now"), 2.f); }
			else if (Clips.IsValidIndex(Index)) { QueueSheet(Clips[Index]); Say(TEXT("Contact sheet queued"), 2.f); }
		}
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
		else if (!H->bAnimPreview && Subject == 0) { PlayCurrent(); }
	}
	ApplyGear();

	// Treadmill: the floor slides back under the subject at the clip's ground speed.
	const CMAnim::FClip* C = Clips.IsValidIndex(Index) ? CMAnim::FLibrary::Get().Find(SubjectRig(), FName(*Clips[Index])) : nullptr;
	if (Subject == 1)
	{
		if (bTreadmill && C && C->MoveSpeed > 0.f && Puppy.IsValid() && !Puppy->bStagePaused)
		{
			Scroll = FMath::Fmod(Scroll + C->MoveSpeed * ACMPuppy::BodyScale * Puppy->StageRate * DeltaSeconds, 100.f);
		}
	}
	else if (bTreadmill && C && C->MoveSpeed > 0.f && !H->bAnimPreviewPaused && !H->IsAnimPreviewBusy())
	{
		Scroll = FMath::Fmod(Scroll + C->MoveSpeed * H->HeroScale * H->AnimPreviewRate * DeltaSeconds, 100.f);
	}
	const FVector Fwd = FRotator(0, H->BodyYaw, 0).Vector();
	Floor->SetRelativeLocation(-Fwd * Scroll);

	// The camera orbits the subject's middle, in its own facing frame (the puppy is framed closer).
	if (Cam)
	{
		const bool bPup = Subject == 1 && Puppy.IsValid();
		const FVector Feet = bPup ? Puppy->GetActorLocation() : H->GetActorLocation() - FVector(0, 0, H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		const float Frame = bPup ? 0.36f : 1.f;
		const FVector Target = Feet + FVector(0, 0, LookZ * H->HeroScale * Frame);
		const float Facing = bPup ? Puppy->GetActorRotation().Yaw : (H->BodyRoot ? H->BodyRoot->GetComponentRotation().Yaw : H->BodyYaw);
		const FVector Dir = FRotator(OrbitPitch, Facing + OrbitYaw, 0).Vector();
		Cam->SetActorLocationAndRotation(Target + Dir * Dist * H->HeroScale * Frame, (-Dir).Rotation());
		if (PC && PC->GetViewTarget() != Cam) { PC->SetViewTarget(Cam); }
	}
	// Logged two frames after the key, once gear and clip changes have been applied.
	if (LogFrames > 0 && --LogFrames == 0)
	{
		UE_LOG(LogCrystal, Log, TEXT("AnimStage state: subject=%s clip=%s t=%.3f speed=%g paused=%d treadmill=%d gear=%d bow=%d scroll=%.1f cam=(yaw %.0f pitch %.0f dist %.0f z %.0f) sword=%d bowpart=%d"),
				*SubjectRig(), Clips.IsValidIndex(Index) ? *Clips[Index] : TEXT("-"), SubjectTime(), Speeds[SpeedIdx], bPaused ? 1 : 0, bTreadmill ? 1 : 0, bGear ? 1 : 0, bBow ? 1 : 0, Scroll,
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
	Kit->Text(FString::Printf(TEXT("HERO ANIMATION STAGE: %s"), Subject == 1 ? TEXT("PUPPY") : TEXT("HERO")), X0 + 16.f * S, Y0 + 12.f * S, Kit->FontPx(2.5f), UCMUIKit::GoldText);
	float Y = Y0 + 12.f * S + Line * 1.6f;
	const FString Ex = Lib.ExchangeFolder();
	Kit->Text(Ex.IsEmpty() ? TEXT("Studio folder: off") : FString::Printf(TEXT("Studio folder: %s"), *Ex), X0 + 16.f * S, Y, Kit->FontPx(1.5f), UCMUIKit::TextDim);
	Y += Line;
	for (int32 I = 0; I < Clips.Num(); ++I)
	{
		const CMAnim::FClip* C = Lib.Find(SubjectRig(), FName(*Clips[I]));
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
		const CMAnim::FClip* C = Lib.Find(SubjectRig(), FName(*Clips[Index]));
		const float RW = 470.f * S, RX = Canvas->ClipX - RW - 24.f * S;
		Kit->Glass(RX, Y0, RW, Line * 5.4f, 0.85f);
		float RY = Y0 + 12.f * S;
		Kit->Text(Clips[Index], RX + 16.f * S, RY, Kit->FontPx(2.5f), UCMUIKit::Accent);
		RY += Line * 1.4f;
		if (C)
		{
			const float T = C->Wrap(SubjectTime());
			Kit->Text(FString::Printf(TEXT("%.3f / %.2f s  %s  frame %d"), T, C->Duration, C->bLoop ? TEXT("loop") : TEXT("once"), FMath::FloorToInt(T * 30.f + 0.001f)), RX + 16.f * S, RY, Px, UCMUIKit::TextColor);
			RY += Line;
			Kit->Text(FString::Printf(TEXT("%s copy  |  speed %gx%s  |  layer %s"), C->bStudio ? TEXT("Studio") : TEXT("built-in"), Speeds[SpeedIdx], bPaused ? TEXT("  PAUSED") : TEXT(""), Subject == 1 ? TEXT("alone") : LayerName(LayerMode)), RX + 16.f * S, RY, Px, UCMUIKit::TextColor);
			RY += Line;
			Kit->Text(FString::Printf(TEXT("treadmill %s%s  |  sword+shield %s  |  bow %s"), bTreadmill ? TEXT("on") : TEXT("off"),
				bTreadmill && C->MoveSpeed <= 0.f ? TEXT(" (no moveSpeed)") : TEXT(""), bGear ? TEXT("on") : TEXT("off"), bBow ? TEXT("on") : TEXT("off")), RX + 16.f * S, RY, Kit->FontPx(1.5f), UCMUIKit::TextDim);
		}
	}

	// Bottom: the keys.
	const TCHAR* Keys[] = {
		TEXT("Left/Right  or  D-pad: previous / next clip      Tab: switch Hero / Puppy"),
		TEXT("Space  or  A: pause      , .  or  LB RB: step one frame (1/30 s)"),
		TEXT("1 2 3 4  or  X: speed 1x 0.5x 0.25x 0.1x      T  or  Y: treadmill"),
		TEXT("G  or  pad B: sword and shield      B  or  LT: bow      P  or  View: save contact sheet"),
		TEXT("A/D orbit   W/S zoom   R/F tilt   Q/E height   Home: reset   (right stick: orbit, zoom)"),
		TEXT("L: play alone / on the base / overlay / face layer (over his idle)      Enter: play again"),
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
