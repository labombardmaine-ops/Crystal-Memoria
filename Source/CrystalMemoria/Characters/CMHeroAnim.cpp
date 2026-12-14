// v0.8.0: the hero's cm-anim clip player (see Characters/CMAnimClip.h and Docs/HeroRig.md).
#include "Characters/CMHero.h"
#include "Characters/CMSkelBody.h"
#include "Characters/CMPuppy.h"
#include "CrystalMemoria.h"
#include "Game/CMSfx.h"
#include "Game/CMItems.h"
#include "Game/CMPixelFontData.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ImageUtils.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"

using namespace CMAnim;

namespace
{
	const FName RootTrack(TEXT("_root"));
	const TArray<FName>& LowerBody()
	{
		static const TArray<FName> L = { FName(TEXT("_root")), FName(TEXT("LegL")), FName(TEXT("ShinL")), FName(TEXT("FootL")),
			FName(TEXT("LegR")), FName(TEXT("ShinR")), FName(TEXT("FootR")) };
		return L;
	}
	float Blend(float P, float V, float W) { return W >= 0.999f ? V : FMath::Lerp(P, V, W); }
	float BlendAngle(float P, float V, float W)
	{
		if (W >= 0.999f) return V;
		// Take the short way round from the procedural angle to the clip's.
		const float PNear = V + FMath::FindDeltaAngleDegrees(V, P);
		return FMath::Lerp(PNear, V, W);
	}
}

void ACMHero::BindAnimBones()
{
	AnimBones.Reset(); AnimRestLoc.Reset(); AnimRestRot.Reset(); AnimRestScale.Reset();
	auto Add = [this](const TCHAR* Name, USceneComponent* C)
	{
		if (!C) return;
		AnimBones.Add(Name, C);
		AnimRestLoc.Add(Name, C->GetRelativeLocation());
		AnimRestRot.Add(Name, C->GetRelativeRotation());
		AnimRestScale.Add(Name, C->GetRelativeScale3D());
	};
	Add(TEXT("Torso"), Torso); Add(TEXT("Head"), Head);
	Add(TEXT("ArmL"), ArmL); Add(TEXT("ForearmL"), ForearmL); Add(TEXT("HandL"), HandL);
	Add(TEXT("ArmR"), ArmR); Add(TEXT("ForearmR"), ForearmR); Add(TEXT("HandR"), HandR);
	Add(TEXT("LegL"), LegL); Add(TEXT("ShinL"), ShinL); Add(TEXT("FootL"), FootL);
	Add(TEXT("LegR"), LegR); Add(TEXT("ShinR"), ShinR); Add(TEXT("FootR"), FootR);
	Add(TEXT("Shield"), ShieldPart); Add(TEXT("Scabbard"), Scabbard);
	Add(TEXT("Bow"), BowPart); Add(TEXT("Arrow"), NockArrow);
	Add(TEXT("Lantern"), LanternPivot);
	// The sword's rest is in the right hand (it is also parked on the back when sheathed).
	if (Sword)
	{
		AnimBones.Add(TEXT("Sword"), Sword.Get());
		AnimRestLoc.Add(TEXT("Sword"), SwordInHandLoc());
		AnimRestRot.Add(TEXT("Sword"), FRotator(-10.f, 0, 0));
		AnimRestScale.Add(TEXT("Sword"), Sword->GetRelativeScale3D());
	}
	AnimBase.Rig = AnimOver.Rig = AnimPreviewLayer.Rig = TEXT("Hero");
}

void ACMHero::ApplyClips(float DeltaSeconds, float Speed)
{
	FLibrary& Lib = FLibrary::Get();
	Lib.Poll();
	if (AnimBones.Num() == 0) { BindAnimBones(); }
	else if (LanternPivot && !AnimBones.Contains(TEXT("Lantern")))
	{
		// The lantern arrives later (bought mid-game): bind just it, so the other parts keep the
		// rests captured at build time rather than whatever pose they are in now.
		AnimBones.Add(TEXT("Lantern"), LanternPivot.Get());
		AnimRestLoc.Add(TEXT("Lantern"), LanternPivot->GetRelativeLocation());
		AnimRestRot.Add(TEXT("Lantern"), LanternPivot->GetRelativeRotation());
		AnimRestScale.Add(TEXT("Lantern"), LanternPivot->GetRelativeScale3D());
	}

	TMap<FName, FBonePose> Pose;
	if (bAnimPreview)
	{
		// CMAnimPlay / CMAnimPreview: one clip, nothing else.
		AnimPreviewLayer.Weight = AnimPreviewLayer.TargetWeight = 1.f;
		if (!PreviewJob.IsSet() && !bAnimPreviewPaused) { AnimPreviewLayer.Advance(DeltaSeconds * AnimPreviewRate, [this](FName E) { OnClipEvent(E); }); }
		AnimPreviewLayer.Evaluate(Pose);
		ApplyClipPose(Pose);
		UpdateClipShows(Pose);
		return;
	}

	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bAir = Move && Move->IsFalling();
	const bool bCharging = bAttackHeld && ChargeHeldTime > 0.2f && SwingTime < 0.f;
	const FString& Rig = AnimBase.Rig;

	// The overlay layer (Animation Studio names): BowShot while shooting, Slash on a sword swing
	// (SlashBack, if there is one, on every second swing), ChargeUp once when a charge starts and
	// then ChargeHold looping while the button is held. Each falls back to the procedural pose
	// when its clip is missing; the spin (Spin) and the hurt/cast/potion acts stay procedural.
	FName Over = NAME_None;
	bool bOverRestart = false;
	float OverRate = 1.f;
	const bool bBowAct = ActKind == ActBow && ActTime >= 0.f;
	const bool bOverIdle = AnimOver.TargetWeight <= 0.f;
	if (bClipsEnabled && !bDead && bBowAct && Lib.Find(Rig, TEXT("BowShot")))
	{
		Over = TEXT("BowShot");
		bOverRestart = AnimOver.Current != Over || bOverIdle || ActTime < AnimLastActTime;
	}
	else if (bClipsEnabled && !bDead && SwingTime >= 0.f && SpinTime < 0.f)
	{
		const FName S = (SwingSide < 0 && Lib.Find(Rig, TEXT("SlashBack"))) ? FName(TEXT("SlashBack")) : FName(TEXT("Slash"));
		if (const FClip* SC = Lib.Find(Rig, S))
		{
			Over = S;
			bOverRestart = AnimOver.Current != Over || bOverIdle || SwingTime < AnimLastSwingTime;
			// The clip is stretched to the weapon's swing time, so the hit lands on its beat.
			OverRate = SC->Duration / FMath::Max(0.05f, SwingDuration);
		}
	}
	else if (bClipsEnabled && !bDead && bCharging && DodgeTime < 0.f && SpinTime < 0.f)
	{
		const FClip* Up = Lib.Find(Rig, TEXT("ChargeUp"));
		const bool bInUp = AnimOver.Current == TEXT("ChargeUp") && !bOverIdle;
		const bool bInHold = AnimOver.Current == TEXT("ChargeHold") && !bOverIdle;
		if (Up && !bInUp && !bInHold) { Over = TEXT("ChargeUp"); bOverRestart = true; }
		else if (Up && bInUp && AnimOver.Time < Up->Duration) { Over = TEXT("ChargeUp"); }
		else if (Lib.Find(Rig, TEXT("ChargeHold"))) { Over = TEXT("ChargeHold"); }
		else if (Up) { Over = TEXT("ChargeUp"); } // no hold clip: stay on the last frame
	}
	AnimLastActTime = bBowAct ? ActTime : -1.f;
	AnimLastSwingTime = SwingTime;
	const bool bSlashClip = Over == TEXT("Slash") || Over == TEXT("SlashBack");
	const bool bChargeClip = Over == TEXT("ChargeUp") || Over == TEXT("ChargeHold");
	const bool bBusy = !bClipsEnabled || bDead || DodgeTime >= 0.f || (SwingTime >= 0.f && !bSlashClip) || SpinTime >= 0.f || bAir || LandSquash > 0.f;

	// Locomotion: idle, walk or run by speed; play rate keeps the feet on the ground.
	FName Loco = Speed < 30.f ? FName(TEXT("Idle")) : Speed < 330.f ? FName(TEXT("Walk")) : FName(TEXT("Run"));
	const FClip* LocoClip = Lib.Find(Rig, Loco);
	if (!LocoClip && Loco == TEXT("Run")) { Loco = TEXT("Walk"); LocoClip = Lib.Find(Rig, Loco); }
	if (bBusy || !LocoClip) { AnimBase.Stop(0.1f); }
	else
	{
		AnimBase.Play(Loco);
		AnimBase.Rate = LocoClip->MoveSpeed > 0.f ? FMath::Clamp(Speed / (LocoClip->MoveSpeed * HeroScale), 0.4f, 2.5f) : 1.f;
	}
	if (Over.IsNone()) { AnimOver.Stop(0.12f); }
	else
	{
		AnimOver.Play(Over, bOverRestart);
		AnimOver.Rate = OverRate;
	}

	bClipFootsteps = false;
	auto OnEv = [this](FName E) { OnClipEvent(E); };
	AnimBase.Advance(DeltaSeconds, OnEv);
	AnimOver.Advance(DeltaSeconds, OnEv);
	if (const FClip* C = AnimBase.CurrentClip())
	{
		for (const FAnimEvent& E : C->Events) { if (E.Name.ToString().StartsWith(TEXT("Foot"))) { bClipFootsteps = AnimBase.Weight > 0.5f; break; } }
	}

	// The arms and torso belong to the procedural poses while blocking, acting, or charging
	// without a charge clip, and while the sword is being put away. A masked overlay clip
	// (a Slash made for the upper body) leaves the legs to Walk or Run.
	const bool bUpperBusy = BlockPose > 0.05f || ActWeight() > 0.f || (bCharging && !bChargeClip) || SheatheAnim >= 0.f;
	AnimBase.Evaluate(Pose, bUpperBusy ? &LowerBody() : nullptr);
	AnimOver.Evaluate(Pose);
	if (Pose.Num() > 0) { ApplyClipPose(Pose); }
	UpdateClipShows(Pose);
}

void ACMHero::UpdateClipShows(const TMap<FName, FBonePose>& Pose)
{
	// Gear visibility: the game decides (sword in hand or sheathed, shield and lantern as
	// equipped, the bow while shooting); a show key in a playing clip overrides that for as long
	// as the clip drives it, then the game's choice comes back.
	TSet<FName> Now;
	for (const auto& It : Pose) { if (It.Value.W[Show] > 0.f) { Now.Add(It.Key); } }
	for (const FName& B : ClipShown)
	{
		if (Now.Contains(B)) continue;
		const TWeakObjectPtr<USceneComponent>* CP = AnimBones.Find(B);
		USceneComponent* C = CP ? CP->Get() : nullptr;
		if (!C || B == TEXT("Bow") || B == TEXT("Arrow")) continue; // TickBow sets these every frame
		bool bVis = true;
		if (B == TEXT("Shield")) { bVis = CMItems::Find(Equipped[(int32)ECMEquipSlot::Shield]) != nullptr; }
		C->SetVisibility(bVis, true); // the lantern's light is re-set by TickLantern every frame
	}
	ClipShown = MoveTemp(Now);
}

FRotator ACMHero::ComposeRest(const FRotator& Rest, const FRotator& Clip)
{
	return (Rest.Quaternion() * Clip.Quaternion()).Rotator();
}

void ACMHero::ApplyClipPose(const TMap<FName, FBonePose>& Pose)
{
	for (const auto& It : Pose)
	{
		const FName Bone = It.Key;
		const FBonePose& P = It.Value;
		if (Bone == RootTrack)
		{
			if (DodgeTime >= 0.f || bDead) continue;
			FVector L = BodyRoot->GetRelativeLocation();
			const FVector Base(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FVector Off = (L - Base) / FMath::Max(0.01f, HeroScale);
			L = Base + FVector(Blend(Off.X, P.V[X], P.W[X]), Blend(Off.Y, P.V[Y], P.W[Y]), Blend(Off.Z, P.V[Z], P.W[Z])) * HeroScale;
			BodyRoot->SetRelativeLocation(L);
			const FRotator R = BodyRoot->GetRelativeRotation();
			BodyRoot->SetRelativeRotation(FRotator(BlendAngle(R.Pitch, P.V[Pitch], P.W[Pitch]),
				BodyYaw + BlendAngle(FMath::FindDeltaAngleDegrees(BodyYaw, R.Yaw), P.V[Yaw], P.W[Yaw]), BlendAngle(R.Roll, P.V[Roll], P.W[Roll])));
			continue;
		}
		if (Bone == TEXT("Hem") || Bone == TEXT("Hair"))
		{
			// Spring bones: the clip's angle, with the spring's sway added on top.
			if (SkelBody) { SkelBody->SetSpringOffset(Bone, FRotator(P.V[Pitch] * P.W[Pitch], P.V[Yaw] * P.W[Yaw], P.V[Roll] * P.W[Roll])); }
			continue;
		}
		const TWeakObjectPtr<USceneComponent>* CP = AnimBones.Find(Bone);
		USceneComponent* C = CP ? CP->Get() : nullptr;
		if (!C) continue;
		if (Bone == TEXT("Sword") && bSwordSheathed)
		{
			if (P.W[Show] > 0.f) { C->SetVisibility(P.V[Show] > 0.5f, true); }
			continue;
		}
		const FRotator RR = AnimRestRot.FindRef(Bone);
		const FVector RL = AnimRestLoc.FindRef(Bone);
		const FVector RS = AnimRestScale.FindRef(Bone);
		if (P.W[Pitch] > 0.f || P.W[Yaw] > 0.f || P.W[Roll] > 0.f)
		{
			// Rule (v0.8.0, see Docs/HeroRig.md): composed. Final = Rest * Clip as quaternions, so a clip
			// value of 0,0,0 leaves the part at rest and the keys turn it about its rested local axes.
			const FRotator Cur = (RR.Quaternion().Inverse() * C->GetRelativeRotation().Quaternion()).Rotator();
			const FRotator Clip(BlendAngle(Cur.Pitch, P.V[Pitch], P.W[Pitch]), BlendAngle(Cur.Yaw, P.V[Yaw], P.W[Yaw]), BlendAngle(Cur.Roll, P.V[Roll], P.W[Roll]));
			C->SetRelativeRotation(ComposeRest(RR, Clip));
		}
		if (P.W[X] > 0.f || P.W[Y] > 0.f || P.W[Z] > 0.f)
		{
			// Offsets are cm on the 100% rig; the parts live under the scaled BodyRoot, so the
			// body scale applies by itself.
			const FVector Cur = C->GetRelativeLocation() - RL;
			C->SetRelativeLocation(RL + FVector(Blend(Cur.X, P.V[X], P.W[X]), Blend(Cur.Y, P.V[Y], P.W[Y]), Blend(Cur.Z, P.V[Z], P.W[Z])));
		}
		if (P.W[SX] > 0.f || P.W[SY] > 0.f || P.W[SZ] > 0.f)
		{
			const FVector Cur = C->GetRelativeScale3D();
			C->SetRelativeScale3D(FVector(Blend(Cur.X, P.V[SX] * RS.X, P.W[SX]), Blend(Cur.Y, P.V[SY] * RS.Y, P.W[SY]), Blend(Cur.Z, P.V[SZ] * RS.Z, P.W[SZ])));
		}
		if (P.W[Show] > 0.f) { C->SetVisibility(P.V[Show] > 0.5f, true); }
	}
}

void ACMHero::OnClipEvent(FName Event)
{
	const FString E = Event.ToString();
	if (E.StartsWith(TEXT("Foot")))
	{
		if (bAnimPreview || !GetCharacterMovement() || !GetCharacterMovement()->IsMovingOnGround()) return;
		const bool bLeft = E.EndsWith(TEXT("L"));
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			const FVector Side = FRotator(0, BodyYaw, 0).RotateVector(FVector(0, (bLeft ? -12.f : 12.f) * HeroScale, 0));
			if (GetVelocity().Size2D() > 330.f) { FX->Dust(FeetLocation() + Side, 3, 45.f, 5.f, 0.5f, -GetVelocity() * 0.12f); }
		}
		CMSfx::Play(this, StepSound(), 0.32f, 1.f, 0.1f);
	}
	else if (Event == TEXT("Release"))
	{
		ReleaseArrow();
	}
	UE_LOG(LogCrystal, Verbose, TEXT("Clip event %s"), *E);
}

void ACMHero::CMAnimPlay(const FString& Clip)
{
	if (Clip.IsEmpty() || Clip == TEXT("None"))
	{
		bAnimPreview = false;
		AnimPreviewLayer.Weight = AnimPreviewLayer.TargetWeight = 0.f;
		return;
	}
	FLibrary::Get().Poll(true);
	if (!FLibrary::Get().Find(TEXT("Hero"), FName(*Clip)))
	{
		UE_LOG(LogCrystal, Warning, TEXT("CMAnimPlay: no clip Hero/%s in %s"), *Clip, *FLibrary::Get().Folder());
		return;
	}
	bAnimPreview = true;
	AnimPreviewLayer.Rig = TEXT("Hero");
	AnimPreviewLayer.Current = FName(*Clip); AnimPreviewLayer.Previous = NAME_None;
	AnimPreviewLayer.Time = 0.f; AnimPreviewLayer.Fade = 1.f; AnimPreviewLayer.Rate = 1.f;
}

void ACMHero::CMAnimTest()
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tools/anim/clip_test_vectors.json"));
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		UE_LOG(LogCrystal, Error, TEXT("CMAnimTest: can't read %s"), *Path);
		return;
	}
	static const TMap<FString, int32> Chan = { {TEXT("pitch"), Pitch}, {TEXT("yaw"), Yaw}, {TEXT("roll"), Roll}, {TEXT("x"), X}, {TEXT("y"), Y},
		{TEXT("z"), Z}, {TEXT("sx"), SX}, {TEXT("sy"), SY}, {TEXT("sz"), SZ}, {TEXT("show"), Show} };
	int32 Pass = 0, Total = 0, Shown = 0;
	float Worst = 0.f;
	for (const TSharedPtr<FJsonValue>& CV : J->GetArrayField(TEXT("clips")))
	{
		const TSharedPtr<FJsonObject> CO = CV->AsObject();
		FClip Clip;
		FString Err;
		if (!ParseClip(CO->GetObjectField(TEXT("clip")), Clip, &Err)) { UE_LOG(LogCrystal, Error, TEXT("CMAnimTest: parse failed: %s"), *Err); continue; }
		for (const auto& Ex : CO->GetObjectField(TEXT("expected"))->Values)
		{
			FString Track, Ch;
			const FString Key(*Ex.Key);
			Key.Split(TEXT("."), &Track, &Ch, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			const int32* CI = Chan.Find(Ch);
			for (const TSharedPtr<FJsonValue>& PV : Ex.Value->AsArray())
			{
				const TArray<TSharedPtr<FJsonValue>>& Pair = PV->AsArray();
				const float T = (float)Pair[0]->AsNumber(), Want = (float)Pair[1]->AsNumber();
				float Got = NAN;
				const bool bHas = CI && Clip.Eval(FName(*Track), *CI, T, Got);
				const float D = bHas ? FMath::Abs(Got - Want) : 1e9f;
				++Total;
				if (D <= 0.01f) { ++Pass; Worst = FMath::Max(Worst, D); }
				else if (Shown++ < 12) { UE_LOG(LogCrystal, Warning, TEXT("CMAnimTest: %s %s t=%.3f want %.4f got %.4f"), *Clip.Name.ToString(), *Key, T, Want, Got); }
			}
		}
	}
	// Gear rest rule: a part with a rest rotation turns about its rested local axes (Rest * Clip).
	// Play a pose keying Bow pitch/yaw on the live Bow part and check its relative orientation.
	if (BowPart && AnimRestRot.Contains(TEXT("Bow")))
	{
		const FRotator RR = AnimRestRot[TEXT("Bow")];
		const FRotator Keys[] = { FRotator(0, 0, 0), FRotator(30.f, 0, 0), FRotator(0, 25.f, 0), FRotator(-20.f, 15.f, 10.f) };
		const FRotator Saved = BowPart->GetRelativeRotation();
		for (const FRotator& K : Keys)
		{
			TMap<FName, FBonePose> Pose;
			FBonePose& BP = Pose.Add(TEXT("Bow"));
			BP.V[Pitch] = K.Pitch; BP.V[Yaw] = K.Yaw; BP.V[Roll] = K.Roll;
			BP.W[Pitch] = BP.W[Yaw] = BP.W[Roll] = 1.f;
			ApplyClipPose(Pose);
			const FQuat Want = RR.Quaternion() * K.Quaternion();
			const float Err = FMath::RadiansToDegrees(Want.AngularDistance(BowPart->GetRelativeRotation().Quaternion()));
			++Total;
			if (Err <= 0.05f) { ++Pass; }
			else { UE_LOG(LogCrystal, Warning, TEXT("CMAnimTest: Bow rest rule, keys %s: off by %.3f deg"), *K.ToString(), Err); }
		}
		BowPart->SetRelativeRotation(Saved);
	}
	UE_LOG(LogCrystal, Log, TEXT("CMAnimTest: %d/%d passed (worst passing error %.5f)"), Pass, Total, Worst);
}

void ACMHero::CMAnimPreview(const FString& Rig, const FString& Clip, int32 Frames, float Fps, const FString& View)
{
	FLibrary::Get().Poll(true);
	const FClip* C = FLibrary::Get().Find(Rig, FName(*Clip));
	if (!C) { UE_LOG(LogCrystal, Warning, TEXT("CMAnimPreview: no clip %s/%s in %s"), *Rig, *Clip, *FLibrary::Get().Folder()); return; }
	CMAnimPlay(Clip);
	AnimPreviewLayer.Rig = Rig;
	FAnimPreviewJob Job;
	Job.Clip = FName(*Clip);
	Job.Frames = FMath::Clamp(Frames, 1, 600);
	Job.Fps = FMath::Clamp(Fps, 1.f, 120.f);
	Job.View = View.ToLower();
	Job.Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AnimPreview") / Rig / Clip);
	IFileManager::Get().DeleteDirectory(*Job.Dir, false, true);
	IFileManager::Get().MakeDirectory(*Job.Dir, true);
	PreviewJob = Job;
	EnsurePreviewCapture();
	// Say which copy is playing: a Studio override from the exchange folder or the Content/Anim clip.
	const FString Source = FString::Printf(TEXT("%s %s"), C->bStudio ? TEXT("Studio override") : TEXT("Content/Anim"), *C->Path);
	FFileHelper::SaveStringToFile(Source + LINE_TERMINATOR, *(Job.Dir / TEXT("source.txt")));
	UE_LOG(LogCrystal, Log, TEXT("CMAnimPreview: %s/%s, %d frames at %.0f fps, view %s -> %s (playing the %s)"), *Rig, *Clip, Job.Frames, Job.Fps, *Job.View, *Job.Dir, *Source);
}

static TAutoConsoleVariable<float> CVarPreviewDist(TEXT("cm.Anim.PreviewDist"), 620.f, TEXT("CMAnimPreview camera distance (cm at 100% scale)."));
static TAutoConsoleVariable<float> CVarPreviewHeight(TEXT("cm.Anim.PreviewHeight"), 112.f, TEXT("CMAnimPreview look-at height above the feet (cm at 100% scale)."));

void ACMHero::TickAnimPreview()
{
	if (!PreviewJob.IsSet() || !PreviewCapture) return;
	FAnimPreviewJob& J = PreviewJob.GetValue();
	// The camera looks at the hero's middle from the chosen side, in his own facing frame.
	const FString View = J.bSheet ? FString(J.Frame % 2 == 0 ? TEXT("front") : TEXT("side")) : J.View;
	const float Yaw = View == TEXT("front") ? 0.f : View == TEXT("side") ? 90.f : View == TEXT("back") ? 180.f : View == TEXT("left") ? -90.f : 35.f;
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Target = Feet + FVector(0, 0, CVarPreviewHeight.GetValueOnGameThread() * HeroScale);
	// Frame the body as it actually faces (the actor itself may be turned), a little above, looking down.
	const float Facing = BodyRoot ? BodyRoot->GetComponentRotation().Yaw : BodyYaw;
	const FVector Dir = FRotator(10.f, Facing + Yaw, 0).Vector();
	PreviewCapture->SetWorldLocationAndRotation(Target + Dir * CVarPreviewDist.GetValueOnGameThread() * HeroScale, (-Dir).Rotation());
	if (J.Phase == 0)
	{
		// Pose this frame now; it is drawn on the next tick.
		AnimPreviewLayer.Time = J.bSheet ? SheetTime(J, J.Frame / 2) : J.Frame / J.Fps;
		J.Phase = 1;
		return;
	}
	PreviewCapture->CaptureScene();
	FlushRenderingCommands();
	TArray<FColor> Pixels;
	if (FTextureRenderTargetResource* R = PreviewTarget->GameThread_GetRenderTargetResource()) { R->ReadPixels(Pixels); }
	if (J.bSheet) { for (FColor& P : Pixels) { P.A = 255; } J.Shots.Add(MoveTemp(Pixels)); }
	else if (Pixels.Num() == 720 * 720)
	{
		for (FColor& P : Pixels) { P.A = 255; }
		const FString Path = J.Dir / FString::Printf(TEXT("frame_%03d.png"), J.Frame);
		FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), 720, 720));
	}
	J.Phase = 0;
	if (++J.Frame >= J.Frames)
	{
		if (J.bSheet) { ComposeContactSheet(J); }
		else { UE_LOG(LogCrystal, Log, TEXT("CMAnimPreview: wrote %d frames to %s"), J.Frames, *J.Dir); }
		PreviewJob.Reset();
		CMAnimPlay(TEXT("None"));
	}
}

void ACMHero::CMAnimList()
{
	FLibrary& Lib = FLibrary::Get();
	Lib.Poll(true);
	UE_LOG(LogCrystal, Log, TEXT("CMAnimList: %d Content/Anim clips, %d Studio overrides (%s)"), Lib.Num(), Lib.NumStudio(),
		Lib.ExchangeFolder().IsEmpty() ? TEXT("exchange folder off") : *Lib.ExchangeFolder());
	for (const FString& Key : Lib.Keys())
	{
		FString R, N; Key.Split(TEXT("/"), &R, &N);
		if (const FClip* C = Lib.Find(R, FName(*N)))
		{
			UE_LOG(LogCrystal, Log, TEXT("  %s: %.2fs%s, %d tracks, %d events, %s"), *Key, C->Duration, C->bLoop ? TEXT(" loop") : TEXT(""),
				C->Tracks.Num(), C->Events.Num(), C->bStudio ? TEXT("Studio override") : TEXT("Content/Anim"));
		}
	}
}

void ACMHero::CMAnimAdopt(const FString& RigFilter, const FString& ClipFilter)
{
#if UE_BUILD_SHIPPING
	UE_LOG(LogCrystal, Warning, TEXT("CMAnimAdopt: not in Shipping builds"));
#else
	FLibrary& Lib = FLibrary::Get();
	const FString Ex = Lib.ExchangeFolder();
	if (Ex.IsEmpty() || !IFileManager::Get().DirectoryExists(*Ex))
	{
		UE_LOG(LogCrystal, Warning, TEXT("CMAnimAdopt: no exchange folder (%s)"), Ex.IsEmpty() ? TEXT("cm.Anim.ExchangeDir is blank") : *Ex);
		return;
	}
	if (AnimBones.Num() == 0) { BindAnimBones(); }
	// The parts a Hero clip may key: every bound part, the root and the two spring bones.
	TMap<FString, TArray<FName>> Rigs;
	TArray<FName>& Hero = Rigs.Add(TEXT("Hero"));
	AnimBones.GetKeys(Hero);
	for (const TCHAR* N : { TEXT("_root"), TEXT("Hem"), TEXT("Hair"), TEXT("Sword"), TEXT("Shield"), TEXT("Scabbard"), TEXT("Lantern"), TEXT("Bow"), TEXT("Arrow") }) { Hero.AddUnique(N); }
	Rigs.Add(TEXT("Puppy"), ACMPuppy::RigBones());
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Ex, TEXT("*.cmanim.json"), true, false);
	Files.Sort();
	int32 Adopted = 0, Rejected = 0;
	TArray<FString> Report;
	for (const FString& File : Files)
	{
		const FString Rig = FPaths::GetCleanFilename(FPaths::GetPath(File));
		const FString Name = FPaths::GetCleanFilename(File).LeftChop(FString(TEXT(".cmanim.json")).Len());
		if (!RigFilter.IsEmpty() && !Rig.Equals(RigFilter, ESearchCase::IgnoreCase)) continue;
		if (!ClipFilter.IsEmpty() && !Name.Equals(ClipFilter, ESearchCase::IgnoreCase)) continue;
		const TArray<FString> Problems = ValidateClipFile(File, Rigs);
		if (Problems.Num() > 0)
		{
			++Rejected;
			const FString Line = FString::Printf(TEXT("REJECTED %s/%s: %s"), *Rig, *Name, *FString::Join(Problems, TEXT("; ")));
			UE_LOG(LogCrystal, Warning, TEXT("CMAnimAdopt: %s"), *Line);
			Report.Add(Line);
			continue;
		}
		const FString Dest = Lib.Folder() / Rig / FPaths::GetCleanFilename(File);
		if (IFileManager::Get().Copy(*Dest, *File, true, true) == COPY_OK)
		{
			++Adopted;
			const FString Line = FString::Printf(TEXT("adopted %s/%s -> %s"), *Rig, *Name, *Dest);
			UE_LOG(LogCrystal, Log, TEXT("CMAnimAdopt: %s"), *Line);
			Report.Add(Line);
		}
		else
		{
			++Rejected;
			Report.Add(FString::Printf(TEXT("FAILED %s/%s: couldn't write %s"), *Rig, *Name, *Dest));
			UE_LOG(LogCrystal, Warning, TEXT("CMAnimAdopt: couldn't write %s"), *Dest);
		}
	}
	Report.Insert(FString::Printf(TEXT("CMAnimAdopt from %s: %d adopted, %d rejected"), *Ex, Adopted, Rejected), 0);
	FFileHelper::SaveStringArrayToFile(Report, *(FPaths::ProjectSavedDir() / TEXT("AnimAdopt.txt")));
	UE_LOG(LogCrystal, Log, TEXT("%s (report: Saved/AnimAdopt.txt)"), *Report[0]);
	Lib.Poll(true);
#endif
}

void ACMHero::CMAnimDumpRig()
{
	if (AnimBones.Num() == 0) { BindAnimBones(); }
	TMap<const USceneComponent*, FName> Names;
	for (const auto& It : AnimBones) { if (It.Value.IsValid()) { Names.Add(It.Value.Get(), It.Key); } }
	FString J = TEXT("{\n \"units\": \"cm at 100% body scale, degrees; parent space\",\n \"bodyScale\": ") + FString::SanitizeFloat(HeroScale) + TEXT(",\n \"parts\": [\n");
	TArray<FName> Keys; AnimBones.GetKeys(Keys);
	for (int32 I = 0; I < Keys.Num(); ++I)
	{
		const FName K = Keys[I];
		const USceneComponent* C = AnimBones[K].Get();
		if (!C) continue;
		const USceneComponent* P = C->GetAttachParent();
		FString Parent = P ? (Names.Contains(P) ? Names[P].ToString() : P->GetName()) : TEXT("");
		if (P == BodyRoot) { Parent = TEXT("_root"); }
		const FVector L = AnimRestLoc[K]; const FRotator R = AnimRestRot[K]; const FVector S = AnimRestScale[K];
		J += FString::Printf(TEXT("  {\"name\": \"%s\", \"parent\": \"%s\", \"restLoc\": [%.3f, %.3f, %.3f], \"restRot\": [%.3f, %.3f, %.3f], \"restScale\": [%.4f, %.4f, %.4f], \"visibleAtRest\": %s}%s\n"),
			*K.ToString(), *Parent, L.X, L.Y, L.Z, R.Pitch, R.Yaw, R.Roll, S.X, S.Y, S.Z, C->IsVisible() ? TEXT("true") : TEXT("false"), I + 1 < Keys.Num() ? TEXT(",") : TEXT(""));
	}
	J += TEXT(" ]\n}\n");
	const FString Path = FPaths::ProjectSavedDir() / TEXT("HeroRigParts.json");
	FFileHelper::SaveStringToFile(J, *Path);
	UE_LOG(LogCrystal, Log, TEXT("CMAnimDumpRig: %d parts -> %s"), Keys.Num(), *Path);
}

void ACMHero::EnsurePreviewCapture()
{
	if (!PreviewTarget)
	{
		PreviewTarget = NewObject<UTextureRenderTarget2D>(this);
		PreviewTarget->RenderTargetFormat = RTF_RGBA8_SRGB;
		PreviewTarget->ClearColor = FLinearColor::Black;
		PreviewTarget->InitAutoFormat(720, 720);
		PreviewTarget->UpdateResourceImmediate(true);
	}
	if (!PreviewCapture)
	{
		PreviewCapture = NewObject<USceneCaptureComponent2D>(this);
		PreviewCapture->TextureTarget = PreviewTarget;
		PreviewCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		PreviewCapture->bCaptureEveryFrame = false;
		PreviewCapture->bCaptureOnMovement = false;
		PreviewCapture->bAlwaysPersistRenderingState = true;
		PreviewCapture->FOVAngle = 35.f;
		PreviewCapture->ShowFlags.SetDepthOfField(false);
		PreviewCapture->ShowFlags.SetMotionBlur(false);
		PreviewCapture->ShowFlags.SetFog(false);
		PreviewCapture->PostProcessSettings.bOverride_VignetteIntensity = true; PreviewCapture->PostProcessSettings.VignetteIntensity = 0.f;
		PreviewCapture->PostProcessSettings.bOverride_AutoExposureMethod = true; PreviewCapture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		PreviewCapture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true; PreviewCapture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		PreviewCapture->PostProcessSettings.bOverride_AutoExposureBias = true; PreviewCapture->PostProcessSettings.AutoExposureBias = 0.5f;
		// Only the hero, on a plain background, so walls and grass never get in the way.
		PreviewCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		PreviewCapture->ShowOnlyActors.Add(this);
		PreviewCapture->RegisterComponentWithWorld(GetWorld());
	}
}

float ACMHero::SheetTime(const FAnimPreviewJob& J, int32 Index) const
{
	// 8 evenly spaced frames: a loop's last frame would repeat its first, a one-shot ends on its last.
	return J.bLoop ? J.Dur * Index / 8.f : J.Dur * Index / 7.f;
}

bool ACMHero::StartContactSheet(FName Clip, const FString& OutJpg)
{
	if (PreviewJob.IsSet()) return false;
	FLibrary::Get().Poll(true);
	const FClip* C = FLibrary::Get().Find(TEXT("Hero"), Clip);
	if (!C) return false;
	CMAnimPlay(Clip.ToString());
	FAnimPreviewJob Job;
	Job.Clip = Clip;
	Job.bSheet = true;
	Job.Frames = 16;
	Job.OutJpg = OutJpg;
	Job.Dur = C->Duration;
	Job.bLoop = C->bLoop;
	Job.Source = C->bStudio ? TEXT("Studio") : TEXT("built-in");
	PreviewJob = Job;
	EnsurePreviewCapture();
	UE_LOG(LogCrystal, Log, TEXT("CMAnimSheet: %s (%.2fs, %s) -> %s"), *Clip.ToString(), C->Duration, *Job.Source, *OutJpg);
	return true;
}

void ACMHero::CMAnimSheet(const FString& Clip)
{
	const FString Ex = FLibrary::Get().ExchangeFolder();
	const FString Dir = Ex.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("AnimPreview") : Ex / TEXT("_preview");
	if (!StartContactSheet(FName(*Clip), Dir / TEXT("Hero") / Clip + TEXT(".jpg"))) { UE_LOG(LogCrystal, Warning, TEXT("CMAnimSheet: busy or no clip Hero/%s"), *Clip); }
}

namespace
{
	/** Draws pixel-font text into an image (Px = size of one font pixel). */
	void SheetText(TArray<FColor>& Img, int32 W, int32 H, int32 X, int32 Y, const FString& S, int32 Px, FColor Col)
	{
		for (TCHAR Ch : S)
		{
			const int32 G = FMath::Clamp((int32)Ch - 32, 0, 94);
			for (int32 Row = 0; Row < 8; ++Row)
				for (int32 Cx = 0; Cx < 5; ++Cx)
				{
					if (!(CMPixelFontData::Rows[G][Row] & (1 << (4 - Cx)))) continue;
					for (int32 dy = 0; dy < Px; ++dy)
						for (int32 dx = 0; dx < Px; ++dx)
						{
							const int32 PX = X + (Cx - CMPixelFontData::FirstCol[G]) * Px + dx, PY = Y + Row * Px + dy;
							if (PX >= 0 && PX < W && PY >= 0 && PY < H) { Img[PY * W + PX] = Col; }
						}
				}
			X += CMPixelFontData::Advance[G] * Px;
		}
	}
}

void ACMHero::ComposeContactSheet(const FAnimPreviewJob& J)
{
	// 8 columns (time) x 2 rows (front, side), 240 px cells cut from the middle of the 720 px frames.
	const int32 Cell = 240, Top = 64, Lab = 26, Cols = 8;
	const int32 W = Cols * Cell, H = Top + 2 * (Cell + Lab);
	TArray<FColor> Img; Img.Init(FColor(24, 26, 32), W * H);
	for (int32 I = 0; I < J.Shots.Num() && I < 16; ++I)
	{
		const TArray<FColor>& S = J.Shots[I];
		if (S.Num() != 720 * 720) continue;
		const int32 Col = I / 2, Row = I % 2;
		const int32 OX = Col * Cell, OY = Top + Row * (Cell + Lab) + Lab;
		// 3x3 box filter from the 720 frame down to the 240 cell.
		for (int32 y = 0; y < Cell; ++y)
			for (int32 x = 0; x < Cell; ++x)
			{
				int32 R = 0, Gc = 0, B = 0;
				for (int32 a = 0; a < 3; ++a) for (int32 b = 0; b < 3; ++b) { const FColor& P = S[(y * 3 + a) * 720 + x * 3 + b]; R += P.R; Gc += P.G; B += P.B; }
				Img[(OY + y) * W + OX + x] = FColor(R / 9, Gc / 9, B / 9);
			}
		SheetText(Img, W, H, OX + 6, OY - Lab + 6, FString::Printf(TEXT("%s t=%.3fs"), Row == 0 ? TEXT("front") : TEXT("side"), SheetTime(J, Col)), 2, FColor(220, 225, 235));
	}
	SheetText(Img, W, H, 12, 12, FString::Printf(TEXT("Hero/%s   %.2f s %s   %s clip"), *J.Clip.ToString(), J.Dur, J.bLoop ? TEXT("loop") : TEXT("once"), *J.Source), 4, FColor(255, 214, 64));
	SheetText(Img, W, H, 12, 48 - 6, FString::Printf(TEXT("8 evenly spaced frames, in game at %.0f%% body scale"), HeroScale * 100.f), 2, FColor(170, 175, 190));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(J.OutJpg), true);
	const bool bOk = FImageUtils::SaveImageByExtension(*J.OutJpg, FImageView(Img.GetData(), W, H));
	UE_LOG(LogCrystal, Log, TEXT("CMAnimSheet: %s %s"), bOk ? TEXT("wrote") : TEXT("FAILED to write"), *J.OutJpg);
}
