#include "Game/CMCinematic.h"
#include "Characters/CMHero.h"
#include "CrystalMemoria.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<float> CVarCineSleepAfter(TEXT("cm.Cine.SleepAfter"), 3.5f,
	TEXT("v0.8.0: seconds the hero sleeps before the bars come in and the camera circles him (0 = off)."));
static TAutoConsoleVariable<int32> CVarCineIntro(TEXT("cm.Cine.AreaIntro"), 1,
	TEXT("v0.8.0: 1 = the first visit to a region plays its camera pan and title, 0 = just the name."));

namespace
{
	float EaseOut3(float U) { U = FMath::Clamp(U, 0.f, 1.f); return 1.f - FMath::Pow(1.f - U, 3.f); }
	constexpr float PickupStart = 0.2f, PickupLen = 1.2f, FirstLetter = 1.0f, PanDeg = 28.f;
}

ACMCinematic::ACMCinematic()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ACMCinematic* ACMCinematic::Find(const UObject* Context)
{
	UWorld* W = Context ? Context->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ACMCinematic> It(W); It; ++It) { return *It; }
	return nullptr;
}

ACMCinematic* ACMCinematic::Get(const UObject* Context)
{
	if (ACMCinematic* C = Find(Context)) return C;
	UWorld* W = Context ? Context->GetWorld() : nullptr;
	if (!W || !W->IsGameWorld()) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return W->SpawnActor<ACMCinematic>(ACMCinematic::StaticClass(), FTransform::Identity, P);
}

bool ACMCinematic::WantsLetterbox() const
{
	return Kind != EKind::None && !bReturning;
}

float ACMCinematic::TitleFadeAt() const
{
	return Title.Len() / LetterRate + 2.4f;
}

float ACMCinematic::GetTitleTime() const
{
	if (Kind != EKind::Intro || Title.IsEmpty()) return -1.f;
	const float TT = T - FirstLetter;
	return TT >= 0.f && TT <= TitleFadeAt() + TitleFadeLen ? TT : -1.f;
}

void ACMCinematic::EnsureCam(const FVector& Loc, const FRotator& Rot, float FOV)
{
	if (!Cam)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(Rot, Loc), P);
		if (!Cam) return;
		Cam->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	Cam->SetActorLocationAndRotation(Loc, Rot);
	Cam->GetCameraComponent()->SetFieldOfView(FOV);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { PC->SetViewTargetWithBlend(Cam, 0.f); }
}

void ACMCinematic::PlayAreaIntro(ACMHero* InHero, const FText& InTitle, const FVector& InFocus, const FVector& MoveDir)
{
	if (!InHero || CVarCineIntro.GetValueOnGameThread() == 0) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	if (Kind == EKind::Sleep) { Finish(); }
	Hero = InHero;
	Kind = EKind::Intro;
	T = 0.f;
	bReturning = false;
	Title = InTitle.ToString().ToUpper();
	Focus = InFocus;
	StartLoc = PC->PlayerCameraManager->GetCameraLocation();
	StartRot = PC->PlayerCameraManager->GetCameraRotation();
	StartFOV = PC->PlayerCameraManager->GetFOVAngle();
	// Up high and off to one side of the way he came in, a little behind him, looking into the area.
	FVector Fwd = MoveDir.GetSafeNormal2D();
	if (Fwd.IsNearlyZero()) { Fwd = (InFocus - InHero->GetActorLocation()).GetSafeNormal2D(); }
	if (Fwd.IsNearlyZero()) { Fwd = FVector::ForwardVector; }
	const FVector Side(-Fwd.Y, Fwd.X, 0.f);
	const float Sgn = FMath::RandBool() ? 1.f : -1.f;
	OrbitDir = (Side * Sgn * 0.85f - Fwd * 0.55f).GetSafeNormal2D();
	OrbitR = 2000.f;
	OrbitH = 1350.f;
	IntroLen = FirstLetter + TitleFadeAt() + 0.2f;
	InHero->bCutsceneLock = true;
	InHero->bSkipCutscene = false;
	EnsureCam(StartLoc, StartRot, StartFOV);
	SetActorTickEnabled(true);
	UE_LOG(LogCrystal, Log, TEXT("Cinematic: area intro for %s (%.1f s)"), *Title, IntroLen + 0.55f);
}

void ACMCinematic::ReturnToGame(float BlendTime)
{
	if (bReturning) return;
	bReturning = true;
	ReturnT = BlendTime;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && Hero.IsValid())
	{
		// The intro zips back (sharp ease in); the sleep camera eases home.
		PC->SetViewTargetWithBlend(Hero.Get(), BlendTime, Kind == EKind::Intro ? VTBlend_EaseIn : VTBlend_EaseInOut, Kind == EKind::Intro ? 3.f : 2.f);
	}
}

void ACMCinematic::Finish()
{
	if (Kind == EKind::Intro && Hero.IsValid()) { Hero->bCutsceneLock = false; Hero->bSkipCutscene = false; }
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && Hero.IsValid() && Cam && PC->GetViewTarget() == Cam) { PC->SetViewTargetWithBlend(Hero.Get(), 0.f); }
	Kind = EKind::None;
	bReturning = false;
	Title.Reset();
}

void ACMCinematic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (!Hero.IsValid()) { Hero = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)); }
	if (!Hero.IsValid()) return;
	if (bReturning)
	{
		ReturnT -= Dt;
		if (ReturnT <= 0.f) { Finish(); }
		// The cinematic camera holds its last pose while the view blends away from it.
		return;
	}
	if (Kind == EKind::Intro) { TickIntro(Dt); }
	else { TickSleep(Dt); }
}

void ACMCinematic::TickIntro(float Dt)
{
	T += Dt;
	if (!Cam) { Finish(); return; }
	auto OrbitPose = [this](float Deg, FVector& OutLoc, FRotator& OutRot)
	{
		const FVector D = OrbitDir.RotateAngleAxis(Deg, FVector::UpVector);
		OutLoc = Focus + D * OrbitR + FVector(0, 0, OrbitH);
		OutRot = (Focus + FVector(0, 0, 80.f) - OutLoc).Rotation();
	};
	// The pan: slow and steady after the quick lift, easing off towards the end.
	const float PanU = FMath::Clamp((T - PickupStart) / FMath::Max(IntroLen - PickupStart, 1.f), 0.f, 1.f);
	const float Deg = PanDeg * (PanU * 0.75f + 0.25f * EaseOut3(PanU));
	FVector PanLoc; FRotator PanRot;
	OrbitPose(Deg, PanLoc, PanRot);
	// Height settles a little as it pans.
	PanLoc.Z -= 180.f * PanU;
	PanRot = (Focus + FVector(0, 0, 80.f) - PanLoc).Rotation();
	// The lift: from the game camera to the pan, fast at first, then slowing into it.
	const float E = EaseOut3((T - PickupStart) / PickupLen);
	const FVector Loc = FMath::Lerp(StartLoc, PanLoc, E);
	const FRotator Rot = FQuat::Slerp(StartRot.Quaternion(), PanRot.Quaternion(), E).Rotator();
	Cam->SetActorLocationAndRotation(Loc, Rot);
	Cam->GetCameraComponent()->SetFieldOfView(FMath::Lerp(StartFOV, 46.f, E));
	// A button hurries it along; otherwise the zip back starts as the letters fade.
	if (Hero->bSkipCutscene && T > 0.6f) { Hero->bSkipCutscene = false; T = FMath::Max(T, FirstLetter + TitleFadeAt()); }
	if (T >= FirstLetter + TitleFadeAt() + 0.15f) { ReturnToGame(0.55f); }
}

void ACMCinematic::TickSleep(float Dt)
{
	const float After = CVarCineSleepAfter.GetValueOnGameThread();
	ACMHero* H = Hero.Get();
	const bool bAsleep = After > 0.f && H->AsleepFor() >= After && !H->bCutsceneLock && !H->IsDead();
	if (Kind == EKind::None)
	{
		if (!bAsleep) return;
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (!PC || !PC->PlayerCameraManager) return;
		Kind = EKind::Sleep;
		T = 0.f;
		SleepIn = 0.f;
		StartLoc = PC->PlayerCameraManager->GetCameraLocation();
		StartRot = PC->PlayerCameraManager->GetCameraRotation();
		StartFOV = PC->PlayerCameraManager->GetFOVAngle();
		SleepYaw = (StartLoc - H->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw;
		EnsureCam(StartLoc, StartRot, StartFOV);
		UE_LOG(LogCrystal, Log, TEXT("Cinematic: sleep camera"));
	}
	if (!bAsleep && H->AsleepFor() <= 0.f) { ReturnToGame(1.0f); return; }
	if (!Cam) { Finish(); return; }
	T += Dt;
	SleepIn = FMath::Min(1.f, SleepIn + Dt / 3.f);
	SleepYaw += 5.f * Dt; // a slow circle
	const FVector Feet = H->GetActorLocation() - FVector(0, 0, H->GetSimpleCollisionHalfHeight());
	const FVector Around = FRotator(0.f, SleepYaw, 0.f).Vector();
	const FVector Target = Feet + Around * 520.f + FVector(0, 0, 230.f + 20.f * FMath::Sin(T * 0.3f));
	const FVector Look = Feet + FVector(0, 0, 35.f);
	const float E = FMath::SmoothStep(0.f, 1.f, SleepIn);
	const FVector Loc = FMath::Lerp(StartLoc, Target, E);
	const FRotator Rot = FQuat::Slerp(StartRot.Quaternion(), (Look - Loc).Rotation().Quaternion(), E).Rotator();
	Cam->SetActorLocationAndRotation(Loc, Rot);
	Cam->GetCameraComponent()->SetFieldOfView(FMath::Lerp(StartFOV, 40.f, E));
}
