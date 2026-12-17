// v0.8.0: the hero's cm-anim clip player (see Characters/CMAnimClip.h and Docs/HeroRig.md).
#include "Characters/CMHero.h"
#include "World/CMSlippery.h"
#include "World/CMChest.h"
#include "Characters/CMSkelBody.h"
#include "Characters/CMPuppy.h"
#include "Characters/CMNPC.h"
#include "Characters/CMEnemy.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "Game/CMGameMode.h"
#include "World/CMArea.h"
#include "Engine/OverlapResult.h"
#include "UObject/UObjectIterator.h"
#include "EngineUtils.h"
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
	TAutoConsoleVariable<FString> CVarSleepIntro(TEXT("cm.Sleep.Intro"), TEXT("SleepySit"), TEXT("v0.8.0: the clips he plays in turn as he dozes off, before the Sleeping loop (missing ones are skipped). Default: the Studio's linked set, Sleepy sit then its sitting Sleeping loop."));
	TAutoConsoleVariable<float> CVarSleepAfter(TEXT("cm.Sleep.After"), 30.f, TEXT("Seconds of standing idle (no input, out of a fight) before he falls asleep (FallAsleep, then Sleeping), when those clips exist."));
	TAutoConsoleVariable<int32> CVarSlipAlways(TEXT("cm.Slip.Always"), 0, TEXT("1: every slippery patch he walks into makes him slip (test helper; normally the patch's chance)."));
	TAutoConsoleVariable<int32> CVarWaveAlways(TEXT("cm.Anim.WaveAlways"), 0, TEXT("1: the hero always waves at a villager in front (test helper; normally 40%)."));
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
	for (const FFacePart& F : FaceParts) { if (F.Comp.IsValid()) { Add(*F.Name.ToString(), F.Comp.Get()); } }
	for (USceneComponent* B : BangParts) { if (B) { Add(*B->GetName(), B); } }
	// The upper body: everything but the root and the legs (an unmasked act clip played while he moves).
	UpperBodyNames.Reset();
	for (const auto& B : AnimBones) { if (!LowerBody().Contains(B.Key)) { UpperBodyNames.Add(B.Key); } }
	UpperBodyNames.Add(TEXT("Hem")); UpperBodyNames.Add(TEXT("Hair"));
	AnimBase.Rig = AnimOver.Rig = AnimFace.Rig = AnimPreviewLayer.Rig = AnimBangs.Rig = TEXT("Hero");
}

// ---------------------------------------------------------------------------------------------
// v0.8.0 face rig
// ---------------------------------------------------------------------------------------------

void ACMHero::BuildFace()
{
	FaceParts.Reset(); FaceNames.Reset();
	if (!SkelBody || !Head) return;
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), TEXT("HeroFace.cmface.json"));
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		UE_LOG(LogCrystal, Warning, TEXT("Face: can't read %s"), *Path);
		return;
	}
	// Colours: the Studio palette indices used by the face, as game colours.
	TMap<int32, uint8> Pal;
	if (const TSharedPtr<FJsonObject>* PO; J->TryGetObjectField(TEXT("palette"), PO))
	{
		for (const auto& It : (*PO)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>& C = It.Value->AsArray();
			if (C.Num() < 3) continue;
			Pal.Add(FCString::Atoi(*It.Key), CMPal::AddColor(FColor((uint8)C[0]->AsNumber(), (uint8)C[1]->AsNumber(), (uint8)C[2]->AsNumber())));
		}
	}
	auto Vec = [](const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		const TArray<TSharedPtr<FJsonValue>>& A = O->GetArrayField(F);
		return FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber());
	};
	constexpr float Vox = 3.f; // rig voxels, cm at 100% (the body scale comes from BodyRoot)
	for (const TSharedPtr<FJsonValue>& PV : J->GetArrayField(TEXT("parts")))
	{
		const TSharedPtr<FJsonObject> P = PV->AsObject();
		const FString Name = P->GetStringField(TEXT("name"));
		const FVector Size = Vec(P, TEXT("size")), Pivot = Vec(P, TEXT("pivot")), Offset = Vec(P, TEXT("offset"));
		FCMVoxelGrid G(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z));
		const TArray<TSharedPtr<FJsonValue>>& Cells = P->GetArrayField(TEXT("cells"));
		int32 YMin = MAX_int32, ZMin = MAX_int32;
		for (const TSharedPtr<FJsonValue>& CV : Cells)
		{
			const TArray<TSharedPtr<FJsonValue>>& C = CV->AsArray();
			YMin = FMath::Min(YMin, (int32)C[0]->AsNumber()); ZMin = FMath::Min(ZMin, (int32)C[1]->AsNumber());
		}
		for (const TSharedPtr<FJsonValue>& CV : Cells)
		{
			const TArray<TSharedPtr<FJsonValue>>& C = CV->AsArray();
			const int32 Idx = (int32)C[2]->AsNumber();
			const uint8* Col = Pal.Find(Idx);
			if (!Col) { UE_LOG(LogCrystal, Warning, TEXT("Face: %s uses colour %d not in the face palette"), *Name, Idx); continue; }
			G.Set(0, (int32)C[0]->AsNumber() - YMin, (int32)C[1]->AsNumber() - ZMin, *Col);
		}
		UProceduralMeshComponent* Part = NewObject<UProceduralMeshComponent>(this, FName(*(TEXT("Face_") + Name)));
		Part->SetupAttachment(Head);
		Part->SetRelativeLocation(Offset * Vox);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		CMVoxelMesher::BuildSection(Part, 0, G, Vox, -Pivot * Vox, false, BodyMaterial.Get());
		FFacePart F;
		F.Name = FName(*Name);
		F.Comp = Part;
		F.bRestShown = !P->GetBoolField(TEXT("hidden"));
		Part->SetVisibility(F.bRestShown);
		FaceParts.Add(F);
		FaceNames.Add(F.Name);
	}
	bFaceOn = true;
	UE_LOG(LogCrystal, Log, TEXT("Face: %d parts from %s"), FaceParts.Num(), *Path);
}

static TAutoConsoleVariable<float> CVarBangsScale(TEXT("cm.Bangs.Scale"), 1.f,
	TEXT("v0.7.8: how far the always-on BangsSway clip swings the fringe (1 as authored; tests look at 2)."));

static TAutoConsoleVariable<float> CVarBangsFollow(TEXT("cm.Bangs.Follow"), 0.f,
	TEXT("v0.7.8: how much of the Hair spring's sway the fringe locks ride (read when the body is built). Off: at 0.4 the locks twitched while he ran, slashed and rolled."));

void ACMHero::BuildBangs()
{
	for (USceneComponent* B : BangParts) { if (B) { B->DestroyComponent(); } }
	BangParts.Reset(); BangNames.Reset();
	if (!Head) return;
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), TEXT("HeroBangs.json"));
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		UE_LOG(LogCrystal, Warning, TEXT("Bangs: can't read %s"), *Path);
		return;
	}
	constexpr float Vox = 3.f;
	for (const TSharedPtr<FJsonValue>& PV : J->GetArrayField(TEXT("parts")))
	{
		const TSharedPtr<FJsonObject> P = PV->AsObject();
		const FName Name(*P->GetStringField(TEXT("name")));
		const TArray<TSharedPtr<FJsonValue>>& O = P->GetArrayField(TEXT("offset"));
		USceneComponent* C = NewObject<USceneComponent>(this, Name);
		C->SetupAttachment(Head);
		C->SetRelativeLocation(FVector(O[0]->AsNumber(), O[1]->AsNumber(), O[2]->AsNumber()) * Vox);
		C->RegisterComponent();
		BangParts.Add(C); BangNames.Add(Name);
		if (SkelBody)
		{
			SkelBody->Bind(Name, C);
			if (CVarBangsFollow.GetValueOnGameThread() > 0.f) { SkelBody->AddSpringFollower(Name, TEXT("Hair"), CVarBangsFollow.GetValueOnGameThread()); }
		}
	}
	AnimBangs.Rig = TEXT("Hero");
	UE_LOG(LogCrystal, Log, TEXT("Bangs: %d locks from %s"), BangParts.Num(), *Path);
}

bool ACMHero::IsFacePartShown(FName Part) const
{
	for (const FFacePart& F : FaceParts) { if (F.Name == Part) { return F.Comp.IsValid() && F.Comp->IsVisible(); } }
	return false;
}

void ACMHero::ResetFaceToRest()
{
	for (const FFacePart& F : FaceParts)
	{
		UProceduralMeshComponent* C = F.Comp.Get();
		if (!C) continue;
		C->SetRelativeLocation(AnimRestLoc.FindRef(F.Name));
		C->SetRelativeRotation(AnimRestRot.FindRef(F.Name));
		C->SetRelativeScale3D(AnimRestScale.Contains(F.Name) ? AnimRestScale[F.Name] : FVector::OneVector);
	}
}

bool ACMHero::ClipKeysEyes(const FLayer& L) const
{
	if (L.Weight <= 0.f) return false;
	const FClip* C = L.CurrentClip();
	if (!C) return false;
	for (const auto& T : C->Tracks)
	{
		const FString N = T.Key.ToString();
		if (N.StartsWith(TEXT("Eye")) || N.StartsWith(TEXT("Lid"))) return true;
	}
	return false;
}

void ACMHero::ApplyFaceVisibility(const TMap<FName, FBonePose>& Pose)
{
	if (FaceParts.Num() == 0) return;
	// The face only shows over the skinned body (the classic voxel head has its own painted face).
	bFaceOn = SkelBody && SkelBody->IsBodyShown();
	const bool bBlink = BlinkLeft > 0.f;
	for (const FFacePart& F : FaceParts)
	{
		UProceduralMeshComponent* C = F.Comp.Get();
		if (!C) continue;
		if (!bFaceOn) { C->SetVisibility(false); continue; }
		const FBonePose* P = Pose.Find(F.Name);
		if (P && P->W[Show] > 0.f) continue; // a clip's show key wins (set in ApplyClipPose)
		bool bVis = F.bRestShown;
		if (bBlink)
		{
			if (F.Name == TEXT("EyeL") || F.Name == TEXT("EyeR")) { bVis = false; }
			else if (F.Name == TEXT("EyeClosedL") || F.Name == TEXT("EyeClosedR")) { bVis = true; }
		}
		if (C->IsVisible() != bVis) { C->SetVisibility(bVis); }
	}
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
		ResetFaceToRest();
		AnimPreviewLayer.Evaluate(Pose);
		ApplyClipPose(Pose);
		UpdateClipShows(Pose);
		BlinkLeft = 0.f;
		ApplyFaceVisibility(Pose);
		return;
	}
	ResetFaceToRest();
	if (bClipsEnabled) { TickClipTriggers(DeltaSeconds, Speed); }
	TickBallThrow(DeltaSeconds); // the fetch ball leaves his hand with or without clips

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
	if (!Over.IsNone() && !ReqOver.IsNone() && bReqOverStarted) { ReqOver = NAME_None; } // a game move took the overlay
	if (Over.IsNone() && !ReqOver.IsNone() && bClipsEnabled && !bDead)
	{
		const FClip* RC = Lib.Find(Rig, ReqOver);
		if (!RC) { ReqOver = NAME_None; }
		else if (!bReqOverStarted) { Over = ReqOver; bOverRestart = true; bReqOverStarted = true; }
		else if (AnimOver.Current == ReqOver && (RC->bLoop || AnimOver.Time < RC->Duration)) { Over = ReqOver; }
		else { ReqOver = NAME_None; }
	}
	AnimLastActTime = bBowAct ? ActTime : -1.f;
	AnimLastSwingTime = SwingTime;
	const bool bSlashClip = Over == TEXT("Slash") || Over == TEXT("SlashBack");
	const bool bChargeClip = Over == TEXT("ChargeUp") || Over == TEXT("ChargeHold");
	// The roll and the fall have their own clips when the Studio made them (Dodge, Death); otherwise
	// they stay procedural.
	const FClip* DodgeC = (bClipsEnabled && DodgeTime >= 0.f && !bDead) ? Lib.Find(Rig, TEXT("Dodge")) : nullptr;
	const FClip* DeathC = (bClipsEnabled && bDead) ? Lib.Find(Rig, TEXT("Death")) : nullptr;
	bDodgeClip = DodgeC != nullptr;
	bDeathClip = DeathC != nullptr;
	const bool bBusy = !bClipsEnabled || bDead || DodgeTime >= 0.f || (SwingTime >= 0.f && !bSlashClip) || SpinTime >= 0.f || bAir || LandSquash > 0.f;
	if (bBusy && !OnceBase.IsNone()) { OnceBase = NAME_None; } // a roll, a swing or a fall ends a once clip

	// Locomotion: idle, walk or run by speed; play rate keeps the feet on the ground. In a dialogue
	// he talks (Talk), and a requested once clip (a fidget, a chest, a fanfare) takes the base.
	FName Loco = Speed < 30.f ? FName(TEXT("Idle")) : Speed < 330.f ? FName(TEXT("Walk")) : FName(TEXT("Run"));
	const FClip* LocoClip = Lib.Find(Rig, Loco);
	if (!LocoClip && Loco == TEXT("Run")) { Loco = TEXT("Walk"); LocoClip = Lib.Find(Rig, Loco); }
	if (Speed < 30.f && IsInDialogue())
	{
		if (const FClip* TC = Lib.Find(Rig, TEXT("Talk"))) { Loco = TEXT("Talk"); LocoClip = TC; }
	}
	const FClip* OnceC = OnceBase.IsNone() ? nullptr : Lib.Find(Rig, OnceBase);
	if (!OnceBase.IsNone() && !OnceC) { OnceBase = NAME_None; }
	if (OnceC && bOnceBaseStarted && AnimBase.Current == OnceBase && !OnceC->bLoop && AnimBase.Time >= OnceC->Duration + OnceBaseHold)
	{
		OnceBase = NAME_None; OnceC = nullptr; // done: back to the state it came from
	}
	if (DeathC)
	{
		AnimBase.Play(TEXT("Death"));
		AnimBase.Rate = 1.f;
	}
	else if (DodgeC)
	{
		// Stretched over the roll, which keeps its own movement, timing and stamina cost.
		AnimBase.Play(TEXT("Dodge"), DodgeTime < AnimLastDodgeTime || AnimBase.Current != TEXT("Dodge"));
		AnimBase.Rate = DodgeC->Duration / FMath::Max(0.05f, DodgeDuration);
	}
	else if (bBusy || (!LocoClip && !OnceC)) { AnimBase.Stop(0.1f); }
	else if (OnceC)
	{
		AnimBase.Play(OnceBase, !bOnceBaseStarted);
		AnimBase.Rate = 1.f;
		bOnceBaseStarted = true;
	}
	else
	{
		AnimBase.Play(Loco);
		AnimBase.Rate = LocoClip->MoveSpeed > 0.f ? FMath::Clamp(Speed / (LocoClip->MoveSpeed * HeroScale), 0.4f, 2.5f) : 1.f;
	}
	AnimLastDodgeTime = DodgeTime;
	if (Over.IsNone()) { AnimOver.Stop(0.12f); }
	else
	{
		AnimOver.Play(Over, bOverRestart);
		AnimOver.Rate = OverRate;
	}

	// The face layer: a requested face clip, else FaceTalk in a dialogue, FaceDetermined while charging.
	FName FaceClip = NAME_None;
	bool bFaceRestart = false;
	if (!ReqFace.IsNone())
	{
		const FClip* FC = Lib.Find(Rig, ReqFace);
		if (!FC) { ReqFace = NAME_None; }
		else if (!bReqFaceStarted) { FaceClip = ReqFace; bFaceRestart = true; bReqFaceStarted = true; }
		else if (AnimFace.Current == ReqFace && (bReqFaceLoop || FC->bLoop || AnimFace.Time < FC->Duration)) { FaceClip = ReqFace; }
		else { ReqFace = NAME_None; }
	}
	if (FaceClip.IsNone() && bClipsEnabled && !bDead)
	{
		if (IsInDialogue() && Lib.Find(Rig, TEXT("FaceTalk"))) { FaceClip = TEXT("FaceTalk"); }
		else if (bCharging && Lib.Find(Rig, TEXT("FaceDetermined"))) { FaceClip = TEXT("FaceDetermined"); }
	}
	if (FaceClip.IsNone() || FaceNames.Num() == 0) { AnimFace.Stop(0.15f); }
	else { AnimFace.Play(FaceClip, bFaceRestart); AnimFace.Rate = 1.f; }

	bClipFootsteps = false;
	auto OnEv = [this](FName E) { OnClipEvent(E); };
	AnimBase.Advance(DeltaSeconds, OnEv);
	AnimOver.Advance(DeltaSeconds, OnEv);
	AnimFace.Advance(DeltaSeconds, OnEv);
	// The fringe sways on its own, always (a clip that keys the bangs writes over it).
	if (BangNames.Num() > 0)
	{
		if (AnimBangs.Current.IsNone() && Lib.Find(TEXT("Hero"), TEXT("BangsSway"))) { AnimBangs.Play(TEXT("BangsSway")); }
		AnimBangs.Advance(DeltaSeconds, [](FName) {});
	}

	// Root motion: a once clip that moves or turns _root moves and turns him for real (not on the
	// Stage, which keeps him on his spot and shows the clip's own root instead).
	{
		const FClip* BC = AnimBase.CurrentClip();
		const bool bRM = !bCutsceneLock && OnceC && BC && !DeathC && !DodgeC && AnimBase.Current == OnceBase && bOnceBaseStarted;
		if (bRM) { TickRootMotion(BC, AnimBase.Time); }
		else { RootMotionClip = NAME_None; }
		if (!RootMotionNames.Contains(AnimBase.Current) && !RootMotionNames.Contains(AnimBase.Previous)) { RootMotionNames.Reset(); }
	}

	// Blink every 3 to 6 s, unless a clip is doing the eyes; never when he is down.
	BlinkLeft = FMath::Max(0.f, BlinkLeft - DeltaSeconds);
	NextBlink -= DeltaSeconds;
	if (NextBlink <= 0.f)
	{
		NextBlink = FMath::FRandRange(3.f, 6.f);
		if (!bDead && !ClipKeysEyes(AnimBase) && !ClipKeysEyes(AnimOver) && !ClipKeysEyes(AnimFace)) { BlinkLeft = 0.1f; }
	}
	if (bDead || ClipKeysEyes(AnimBase) || ClipKeysEyes(AnimOver) || ClipKeysEyes(AnimFace)) { BlinkLeft = 0.f; }
	if (const FClip* C = AnimBase.CurrentClip())
	{
		for (const FAnimEvent& E : C->Events) { if (E.Name.ToString().StartsWith(TEXT("Foot"))) { bClipFootsteps = AnimBase.Weight > 0.5f; break; } }
	}

	// The arms and torso belong to the procedural poses while blocking, acting, or charging
	// without a charge clip, and while the sword is being put away. A masked overlay clip
	// (a Slash made for the upper body) leaves the legs to Walk or Run.
	// The body starts each frame upright and the clips tip it from there, so a clip that lays him
	// down (Sleeping, Slip, KnockDown) can never leave its last angle behind once it has faded out.
	// Not while the game itself is posing the body: the drowning sway, a roll or a fall without clips.
	if (DrownTime < 0.f && !(DodgeTime >= 0.f && !bDodgeClip) && !(bDead && !bDeathClip) && FlounderTime < 0.f)
	{
		const FRotator R0 = BodyRoot->GetRelativeRotation();
		if (!FMath::IsNearlyZero(R0.Pitch, 0.01f) || !FMath::IsNearlyZero(R0.Roll, 0.01f)) { // A rotation read back past 90 deg of pitch comes as (180-p, yaw+180, roll+180):
			// undo that flip, or he would stand up facing backwards.
			const float Yaw = FMath::Abs(FRotator::NormalizeAxis(R0.Roll)) > 90.f ? FRotator::NormalizeAxis(R0.Yaw + 180.f) : R0.Yaw;
			BodyRoot->SetRelativeRotation(FRotator(0.f, Yaw, 0.f)); }
	}
	const bool bUpperBusy = !OnceC && !DeathC && !DodgeC && (BlockPose > 0.05f || (ActWeight() > 0.f && !bActClip) || (bCharging && !bChargeClip) || SheatheAnim >= 0.f);
	if (BangNames.Num() > 0)
	{
		AnimBangs.Evaluate(Pose, &BangNames);
		const float Sc = CVarBangsScale.GetValueOnGameThread();
		if (Sc != 1.f) { for (const FName& N : BangNames) { if (FBonePose* BP = Pose.Find(N)) { BP->V[Pitch] *= Sc; BP->V[Yaw] *= Sc; BP->V[Roll] *= Sc; } } }
	}
	AnimBase.Evaluate(Pose, bUpperBusy ? &LowerBody() : nullptr);
	if (FBonePose* RP = Pose.Find(RootTrack))
	{
		// Root channels already turned into real movement aren't shown again (also while one fades out).
		if (RootMotionNames.Contains(AnimBase.Current) || RootMotionNames.Contains(AnimBase.Previous)) { RP->W[X] = RP->W[Y] = RP->W[Yaw] = 0.f; }
		// Once the roll is over, the Dodge clip fading out mustn't put its own forward path back.
		if (!DodgeC && (AnimBase.Current == TEXT("Dodge") || AnimBase.Previous == TEXT("Dodge"))) { RP->W[X] = RP->W[Y] = 0.f; }
		// The roll keeps its own movement: the Dodge clip's forward root path is fitted to the roll's
		// distance and shown relative to where the roll has got him, fading to nothing at its end, so
		// he lands exactly where the roll puts him.
		if (DodgeC && AnimBase.Current == TEXT("Dodge") && RP->W[X] > 0.f)
		{
			const float Dur = FMath::Max(0.01f, DodgeC->Duration);
			float EndX = 0.f, CX = 0.f;
			if (DodgeC->Eval(RootTrack, X, Dur, EndX) && FMath::Abs(EndX) > 1.f && DodgeC->Eval(RootTrack, X, FMath::Min(AnimBase.Time, Dur), CX))
			{
				const float Planned = DodgeSpeed * DodgeDuration;
				const float Gone = FVector::DotProduct(GetActorLocation() - DodgeStartLoc, DodgeDir.GetSafeNormal2D());
				const float Fade = FMath::Clamp((1.f - AnimBase.Time / Dur) / 0.15f, 0.f, 1.f);
				RP->V[X] = (CX / EndX * Planned - Gone) / FMath::Max(0.01f, HeroScale) * Fade;
			}
		}
	}
	// An act clip with no mask of its own (Hurt, Potion, Cast) leaves the legs to Walk or Run while he moves.
	const FClip* OC = AnimOver.CurrentClip();
	const bool bOverUpper = Speed >= 30.f && OC && OC->Mask.Num() == 0 && !ReqOver.IsNone() && AnimOver.Current == ReqOver && UpperBodyNames.Num() > 0;
	AnimOver.Evaluate(Pose, bOverUpper ? &UpperBodyNames : nullptr);
	// Face parts: face clip > overlay > base > blink and rest (later layers write over earlier ones).
	if (FaceNames.Num() > 0) { AnimFace.Evaluate(Pose, &FaceNames); }
	if (Pose.Num() > 0) { ApplyClipPose(Pose); }
	// The procedural poses only ever set the body's height: when no clip moves it sideways any more,
	// put it back on him (else the last clip offset would stay).
	{
		const FBonePose* RPose = Pose.Find(RootTrack);
		const bool bXYNow = RPose && (RPose->W[X] > 0.f || RPose->W[Y] > 0.f) && !((DodgeTime >= 0.f && !bDodgeClip) || (bDead && !bDeathClip));
		if (!bXYNow && bClipRootXY)
		{
			const FVector L = BodyRoot->GetRelativeLocation();
			BodyRoot->SetRelativeLocation(FVector(0.f, 0.f, L.Z));
		}
		bClipRootXY = bXYNow;
	}
	UpdateClipShows(Pose);
	ApplyFaceVisibility(Pose);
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
		if (FaceNames.Contains(B)) continue; // the face's own rest and blink (ApplyFaceVisibility)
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
			if ((DodgeTime >= 0.f && !bDodgeClip) || (bDead && !bDeathClip)) continue;
			// x/y are the clip's forward and right: turned to the way he faces (BodyYaw).
			FVector L = BodyRoot->GetRelativeLocation();
			const FVector Base(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FRotator Facing(0.f, BodyYaw, 0.f);
			const FVector Off = Facing.UnrotateVector(L - Base) / FMath::Max(0.01f, HeroScale);
			L = Base + Facing.RotateVector(FVector(Blend(Off.X, P.V[X], P.W[X]), Blend(Off.Y, P.V[Y], P.W[Y]), Blend(Off.Z, P.V[Z], P.W[Z]))) * HeroScale;
			BodyRoot->SetRelativeLocation(L);
			// Pitch and roll blend over what the game put there (upright, or a drowning sway), never
			// over last frame's clip result: else a clip fading out (Sleeping, Slip) would leave its
			// last angle on him for good once no clip keys the root any more.
			// (The body was stood upright at the start of this frame's pose, see TickClips.)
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
	if (Event == TEXT("LidOpen") || Event == TEXT("ChestSpin"))
	{
		if (ACMChest* Ch = PendingChest.Get())
		{
			if (Event == TEXT("ChestSpin")) { Ch->Spin(0.45f); }
			else { Ch->LidOpen(); PendingChest.Reset(); }
		}
		return;
	}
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
		// ThrowBall's Release lets the puppy's ball go; the bow's lets the arrow go.
		if (ACMPuppy* P = BallPup.Get(); P && OnceBase == TEXT("ThrowBall")) { BallPup.Reset(); BallThrowAt = -1.f; P->LaunchBall(HandLocation()); }
		else { ReleaseArrow(); }
	}
	else if (Event == TEXT("Zzz")) { SleepZ(); }
	else if (Event == TEXT("Give")) { if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->OnTreatGiven(); } }
	else if (Event == TEXT("BubbleStart")) { NoseBubble(false); }
	else if (Event == TEXT("BubblePop")) { NoseBubble(true); }
	else if (Event == TEXT("Heart")) { if (ACMPuppy* P = PettingPup.Get()) { P->SpawnHeart(); } }
	else if (Event == TEXT("StandUp"))
	{
		if (ACMPuppy* P = PettingPup.Get()) { P->React(TEXT("HappyHop"), 4.f, TEXT("petted")); }
	}
	UE_LOG(LogCrystal, Verbose, TEXT("Clip event %s"), *E);
}

void ACMHero::CMAnimPlay(const FString& A, const FString& B, const FString& C)
{
	const bool bRigForm = !B.IsEmpty() && (A == TEXT("Hero") || A == TEXT("Puppy"));
	if (bRigForm && !C.IsEmpty())
	{
		// On a live layer: CMAnimPlay <Rig> <Clip> base|overlay|face.
		FLibrary::Get().Poll(true);
		bAnimPreview = false;
		AnimPreviewLayer.Weight = AnimPreviewLayer.TargetWeight = 0.f;
		const FString L = C.ToLower();
		const bool bNone = B == TEXT("None");
		if (A == TEXT("Puppy"))
		{
			if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->ForceReact(bNone ? NAME_None : FName(*B)); }
			return;
		}
		if (L == TEXT("face"))
		{
			if (bNone) { ReqFace = NAME_None; return; }
			if (PlayClip(FName(*B), EClipLayer::Face, TEXT("CMAnimPlay"))) { bReqFaceLoop = true; }
		}
		else if (L == TEXT("overlay"))
		{
			if (bNone) { ReqOver = NAME_None; return; }
			PlayClip(FName(*B), EClipLayer::Overlay, TEXT("CMAnimPlay"));
		}
		else
		{
			if (bNone) { OnceBase = NAME_None; return; }
			PlayClip(FName(*B), EClipLayer::Base, TEXT("CMAnimPlay"));
		}
		return;
	}
	if (bRigForm && A == TEXT("Puppy"))
	{
		if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->ForceReact(B == TEXT("None") ? NAME_None : FName(*B)); }
		return;
	}
	// One clip alone on the hero (the Stage's preview): CMAnimPlay <Clip> or CMAnimPlay Hero <Clip>.
	const FString Clip = bRigForm ? B : A;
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

// ---------------------------------------------------------------------------------------------
// v0.8.0: clips at moments the game already has (each only when its clip exists)
// ---------------------------------------------------------------------------------------------

void ACMHero::TickMenuPose(float DeltaRealSeconds, FName Clip)
{
	if (!bPreviewModel) return;
	if (AnimPreviewLayer.Current != Clip || !bAnimPreview)
	{
		if (!FLibrary::Get().Find(TEXT("Hero"), Clip)) return; // no such clip: he stands in his rest pose
		bAnimPreview = true;
		AnimPreviewLayer.Rig = TEXT("Hero");
		AnimPreviewLayer.Current = Clip; AnimPreviewLayer.Previous = NAME_None;
		AnimPreviewLayer.Time = 0.f; AnimPreviewLayer.Fade = 1.f; AnimPreviewLayer.Rate = 1.f;
	}
	ApplyClips(FMath::Min(DeltaRealSeconds, 0.1f), 0.f);
	if (SkelBody) { SkelBody->Sync(); } // its own tick does not run while the menu pauses the game
}

bool ACMHero::HasClip(FName Clip) const
{
	return FLibrary::Get().Find(TEXT("Hero"), Clip) != nullptr;
}

bool ACMHero::PlayClip(FName Clip, EClipLayer Layer, const TCHAR* Why, float Hold)
{
	static const TCHAR* LayerNames[] = { TEXT("base"), TEXT("overlay"), TEXT("face") };
	const FClip* C = FLibrary::Get().Find(TEXT("Hero"), Clip);
	if (!C)
	{
		UE_LOG(LogCrystal, Log, TEXT("Clip trigger: %s absent (%s)"), *Clip.ToString(), Why);
		return false;
	}
	switch (Layer)
	{
	case EClipLayer::Base:
		OnceBase = Clip; OnceBaseHold = FMath::Max(0.f, Hold); bOnceBaseStarted = false; bOnceCancelOnMove = Hold <= 0.f; bOnceNoCancel = false;
		break;
	case EClipLayer::Overlay:
		ReqOver = Clip; bReqOverStarted = false;
		break;
	case EClipLayer::Face:
		ReqFace = Clip; bReqFaceStarted = false; bReqFaceLoop = false;
		break;
	}
	UE_LOG(LogCrystal, Log, TEXT("Clip trigger: %s played on %s (%s)"), *Clip.ToString(), LayerNames[(int32)Layer], Why);
	return true;
}

bool ACMHero::OnceBlocksLoco() const
{
	return !OnceBase.IsNone();
}

FName ACMHero::ActClipName() const
{
	switch (ActKind)
	{
	case ActHurt: return TEXT("Hurt");
	case ActPotion: return TEXT("Potion");
	case ActCast: return TEXT("Cast");
	default: return NAME_None;
	}
}

bool ACMHero::NearEnemy(float Range) const
{
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden()) continue;
		if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < Range) return true;
	}
	return false;
}

void ACMHero::TickClipTriggers(float DeltaSeconds, float Speed)
{
	FLibrary& Lib = FLibrary::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bInput = !FMath::IsNearlyZero(InputRight) || !FMath::IsNearlyZero(InputUp) || bAttackHeld;
	const bool bActing = SwingTime >= 0.f || DodgeTime >= 0.f || SpinTime >= 0.f || ActTime >= 0.f;
	const bool bDialogue = IsInDialogue();

	// Asleep: the first input plays WakeUp (when it exists) instead of snapping to the idle.
	const bool bNudged = bNudgeWake;
	bNudgeWake = false;
	if (SleepStage == 2 && OnceBase == TEXT("Sleeping") && (bInput || bNudged || Speed >= 30.f) && Lib.Find(TEXT("Hero"), TEXT("WakeUp")))
	{
		if (PlayClip(TEXT("WakeUp"), EClipLayer::Base, TEXT("woken by input"))) { bOnceNoCancel = true; SleepStage = 3; WakeClock = 0.f; }
	}
	else if (bNudged && (SleepStage == 1 || SleepStage == 2) && !OnceBase.IsNone()) { OnceBase = NAME_None; } // no WakeUp clip, or still dozing off
	// A once clip on the base gives way to any input (a fanfare only once its pose is being held).
	if (!OnceBase.IsNone() && (bInput || Speed >= 30.f))
	{
		const FClip* C = Lib.Find(TEXT("Hero"), OnceBase);
		const bool bInHold = C && bOnceBaseStarted && AnimBase.Current == OnceBase && AnimBase.Time >= C->Duration;
		if (SlipStage == 1 && bInHold && bInput) { OnceBase = NAME_None; } // input skips the sit: he gets up now
		else if ((bOnceCancelOnMove || bInHold) && !bOnceNoCancel && !bCutsceneLock) { OnceBase = NAME_None; }
	}
	TickSlip(DeltaSeconds, Speed);
	TickSleep(DeltaSeconds, Speed, bInput, bActing, bDialogue);
	if (PettingPup.IsValid() && OnceBase != TEXT("PetaDog")) { PettingPup.Reset(); }
	if (bActClip && ActTime < 0.f) { bActClip = false; }

	// Idle fidgets: after 8 to 12 s standing about out of a fight.
	const bool bIdle = Speed < 30.f && !bDead && !bDialogue && !bActing && !bInput && !bCutsceneLock && OnceBase.IsNone() && ReqOver.IsNone()
		&& GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround() && DrownTime < 0.f;
	if (!bIdle) { IdleClock = 0.f; }
	else
	{
		IdleClock += DeltaSeconds;
		if (IdleClock >= NextFidget)
		{
			IdleClock = 0.f;
			NextFidget = FMath::FRandRange(8.f, 12.f);
			if (!NearEnemy(1200.f))
			{
				static const TCHAR* Fidgets[] = { TEXT("IdleStretch"), TEXT("IdleYawn"), TEXT("IdleScratchHead"), TEXT("IdleKickDirt"), TEXT("IdleShiftWeight"), TEXT("LookAround") };
				TArray<FName> Have;
				for (const TCHAR* F : Fidgets) { if (Lib.Find(TEXT("Hero"), F) && FName(F) != LastFidget) { Have.Add(F); } }
				if (Have.Num() == 0 && !LastFidget.IsNone() && Lib.Find(TEXT("Hero"), LastFidget)) { Have.Add(LastFidget); } // only one exists
				if (Have.Num() > 0)
				{
					LastFidget = Have[FMath::RandRange(0, Have.Num() - 1)];
					PlayClip(LastFidget, EClipLayer::Base, TEXT("idle fidget"));
				}
				else { UE_LOG(LogCrystal, Log, TEXT("Clip trigger: IdleFidget absent (idle fidget)")); }
			}
		}
	}

	// Wave to a villager in front of him as he passes.
	if (Now >= NextWaveScan)
	{
		NextWaveScan = Now + 0.4;
		const bool bCanWave = !bDead && !bDialogue && !bCutsceneLock && bSwordSheathed && !bAttackHeld && ChargeProgress <= 0.f && !bActing
			&& Now >= NextWaveAllowed && ReqOver.IsNone() && OnceBase.IsNone();
		if (bCanWave && !NearEnemy(1200.f))
		{
			const FVector Fwd = GetFacing().GetSafeNormal2D();
			for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It)
			{
				const FVector To = (It->GetActorLocation() - GetActorLocation()) * FVector(1, 1, 0);
				const float D = To.Size();
				if (D > 600.f || D < 1.f || FVector::DotProduct(To / D, Fwd) < 0.5f) continue;
				const TWeakObjectPtr<AActor> Key(*It);
				if (const double* Cd = WaveCooldown.Find(Key); Cd && Now < *Cd) continue;
				WaveCooldown.Add(Key, Now + 60.0); // one chance per villager a minute
				if (FMath::FRand() < 0.4f || CVarWaveAlways.GetValueOnGameThread() != 0)
				{
					NextWaveAllowed = Now + 15.0;
					if (PlayClip(TEXT("Wave"), EClipLayer::Overlay, TEXT("villager in front")))
					{
						if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("PlayBow"), 60.f, TEXT("hero waves")); }
					}
				}
				break;
			}
		}
	}

	// Dialogue: Talk and FaceTalk play by themselves; the puppy tilts its head.
	if (bDialogue && !bWasInDialogue)
	{
		UE_LOG(LogCrystal, Log, TEXT("Clip trigger: Talk %s, FaceTalk %s (dialogue)"), Lib.Find(TEXT("Hero"), TEXT("Talk")) ? TEXT("played") : TEXT("absent"),
			Lib.Find(TEXT("Hero"), TEXT("FaceTalk")) ? TEXT("played") : TEXT("absent"));
		if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("HeadTilt"), 20.f, TEXT("hero talks")); }
	}
	bWasInDialogue = bDialogue;

	// Level up: a cheer.
	if (LevelSeen < 0) { LevelSeen = Level; }
	if (Level > LevelSeen)
	{
		LevelSeen = Level;
		if (OnceBase.IsNone() && !bDead) { PlayClip(TEXT("Cheer"), EClipLayer::Base, TEXT("level up")); }
		if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("HappyHop"), 10.f, TEXT("level up")); }
	}
}

void ACMHero::OnPickedUp()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextPickUpClip || bDead || !ReqOver.IsNone()) return;
	NextPickUpClip = Now + 1.5;
	// Items fly to him and he does not stop: only an upper-body (masked) clip may play.
	const FClip* C = FLibrary::Get().Find(TEXT("Hero"), TEXT("PickUp"));
	if (C && C->Mask.Num() == 0) { UE_LOG(LogCrystal, Log, TEXT("Clip trigger: PickUp skipped (the clip has no mask)")); return; }
	PlayClip(TEXT("PickUp"), EClipLayer::Overlay, TEXT("picked something up"));
}

void ACMHero::OnDoorLocked()
{
	if (OnceBase.IsNone() && !bDead) { PlayClip(TEXT("DoorLocked"), EClipLayer::Base, TEXT("locked door")); }
	if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("HeadTilt"), 20.f, TEXT("locked door")); }
}

void ACMHero::OnBossBeaten()
{
	TArray<FName> Have;
	for (const TCHAR* F : { TEXT("Fanfare1"), TEXT("Fanfare2"), TEXT("Fanfare3"), TEXT("Fanfare4") }) { if (HasClip(F)) { Have.Add(F); } }
	if (Have.Num() > 0 && !bDead)
	{
		const FName Pick = Have[FMath::RandRange(0, Have.Num() - 1)];
		// Held until the boss chest has come (about 6 s after the fall).
		const FClip* C = FLibrary::Get().Find(TEXT("Hero"), Pick);
		PlayClip(Pick, EClipLayer::Base, TEXT("boss beaten"), FMath::Max(0.5f, 6.f - (C ? C->Duration : 0.f)));
	}
	else { UE_LOG(LogCrystal, Log, TEXT("Clip trigger: Fanfare absent (boss beaten)")); }
	if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("Celebrate"), 0.f, TEXT("boss beaten")); }
}

void ACMHero::OnDialogueChoice(int32 Choice)
{
	PlayClip(Choice == 0 ? FName(TEXT("Nod")) : FName(TEXT("HeadShake")), EClipLayer::Overlay, TEXT("dialogue choice"));
}

void ACMHero::TickRootMotion(const FClip* C, float Time)
{
	const FTrack* Tr = C->Tracks.Find(RootTrack);
	if (!Tr || (!Tr->Has(X) && !Tr->Has(Y) && !Tr->Has(Yaw))) { RootMotionClip = NAME_None; return; }
	const float T = FMath::Clamp(Time, 0.f, C->Duration);
	auto Sample = [C](float At)
	{
		float VX = 0.f, VY = 0.f, VW = 0.f;
		C->Eval(RootTrack, X, At, VX); C->Eval(RootTrack, Y, At, VY); C->Eval(RootTrack, Yaw, At, VW);
		return FVector(VX, VY, VW);
	};
	if (RootMotionClip != C->Name || T < RootMotionPrevT)
	{
		RootMotionClip = C->Name;
		RootMotionPrev = Sample(0.f);
	}
	RootMotionNames.Add(C->Name);
	RootMotionPrevT = T;
	const FVector Cur = Sample(T);
	// The clip's path is in the frame he faced when it started; his facing has since turned by the
	// clip's own yaw so far.
	const float StartYaw = BodyYaw - RootMotionPrev.Z;
	const FVector D = FRotator(0.f, StartYaw, 0.f).RotateVector(FVector(Cur.X - RootMotionPrev.X, Cur.Y - RootMotionPrev.Y, 0.f)) * HeroScale;
	if (D.SizeSquared2D() > 0.0001f)
	{
		// Walls stop it (swept); so do ledges: no floor under the new spot, no move.
		const FVector Feet = FeetLocation() + D;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(CMRootMotion), false, this);
		FHitResult Hit;
		const bool bFloor = GetWorld()->LineTraceSingleByObjectType(Hit, Feet + FVector(0, 0, 40.f), Feet - FVector(0, 0, 60.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
		if (bFloor) { AddActorWorldOffset(D, true); }
	}
	if (!FMath::IsNearlyZero(Cur.Z - RootMotionPrev.Z))
	{
		BodyYaw = FRotator::NormalizeAxis(BodyYaw + (Cur.Z - RootMotionPrev.Z));
		const FRotator R = BodyRoot->GetRelativeRotation();
		BodyRoot->SetRelativeRotation(FRotator(R.Pitch, BodyYaw, R.Roll));
	}
	RootMotionPrev = Cur;
}

void ACMHero::TickSlip(float DeltaSeconds, float Speed)
{
	if (SlipStage > 0)
	{
		if (bDead) { SlipStage = 0; return; }
		if (SlipStage == 1 && OnceBase != TEXT("Slip"))
		{
			// Sat long enough (or input skipped the sit): up again.
			if (PlayClip(TEXT("SlipGetUp"), EClipLayer::Base, TEXT("getting up"))) { bOnceNoCancel = true; SlipStage = 2; }
			else { SlipStage = 0; }
		}
		else if (SlipStage == 2 && OnceBase != TEXT("SlipGetUp")) { SlipStage = 0; }
		InsideSlippery.Reset();
		return;
	}
	TArray<TWeakObjectPtr<UCMSlipperyComponent>> Inside;
	const FVector Feet = FeetLocation();
	for (const TWeakObjectPtr<UCMSlipperyComponent>& W : UCMSlipperyComponent::All())
	{
		if (W.IsValid() && W->Contains(Feet)) { Inside.Add(W); }
	}
	const bool bCan = !bDead && Speed >= 150.f && GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround() && DodgeTime < 0.f
		&& !IsInDialogue() && !bCutsceneLock && SwingTime < 0.f && SpinTime < 0.f && ActTime < 0.f && OnceBase.IsNone() && DrownTime < 0.f
		&& GetWorld()->GetTimeSeconds() >= NextSlipAllowed;
	for (const TWeakObjectPtr<UCMSlipperyComponent>& W : Inside)
	{
		if (InsideSlippery.Contains(W) || !bCan) continue; // only a patch just stepped into counts
		if (FMath::FRand() < W->SlipChance || CVarSlipAlways.GetValueOnGameThread() != 0)
		{
			if (TryStartSlip(TEXT("slippery ground"))) { NextSlipAllowed = GetWorld()->GetTimeSeconds() + W->Cooldown; }
		}
		break; // one roll of the dice per step
	}
	InsideSlippery = MoveTemp(Inside);
}

void ACMHero::TickSleep(float DeltaSeconds, float Speed, bool bInput, bool bActing, bool bDialogue)
{
	SleepingTime = SleepStage == 2 ? SleepingTime + DeltaSeconds : 0.f;
	if (!bClipsEnabled) { SleepStage = 0; SleepClock = 0.f; return; }
	FLibrary& Lib = FLibrary::Get();
	const bool bQuiet = !bInput && Speed < 30.f && !bDead && !bDialogue && !bActing && !bCutsceneLock && SlipStage == 0 && DrownTime < 0.f
		&& ReqOver.IsNone() && GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround();
	if (SleepStage == 0)
	{
		SleepClock = bQuiet ? SleepClock + DeltaSeconds : 0.f;
		// Only once nothing else plays on the base (an idle fidget finishes first), and never near a fight.
		if (SleepClock >= CVarSleepAfter.GetValueOnGameThread() && OnceBase.IsNone())
		{
			if (NearEnemy(1200.f)) { SleepClock = 0.f; return; }
			// Not while the puppy is playing a game with him, doing a trick or eating what he gave it.
			if (const ACMPuppy* Pup = ACMPuppy::Get(GetWorld()))
			{
				const FName Act = Pup->ActivityName();
				if (Act == TEXT("Fetch") || Act == TEXT("Chase") || Act == TEXT("TailShow") || Act == TEXT("Trick") || Act == TEXT("Eat") || Act == TEXT("Chew")) { SleepClock = 0.f; return; }
			}
			// Only where he can lie down clear of things; looked at again every 3 s.
			FString Why;
			if (!CanNapHere(&Why))
			{
				if (Why != LastNapBlock) { UE_LOG(LogCrystal, Log, TEXT("Sleep: no room to lie down here (%s)"), *Why); LastNapBlock = Why; }
				SleepClock = CVarSleepAfter.GetValueOnGameThread() - 3.f;
				return;
			}
			LastNapBlock.Reset();
			if (!Lib.Find(TEXT("Hero"), TEXT("Sleeping")))
			{
				if (!bSleepAbsentLogged) { UE_LOG(LogCrystal, Log, TEXT("Clip trigger: Sleeping absent (idle %.0f s)"), SleepClock); bSleepAbsentLogged = true; }
				SleepClock = 0.f;
				return;
			}
			SleepClock = 0.f;
			// The dozing-off clips that exist (get sleepy, sit down, ...), then the Sleeping loop.
			SleepIntro.Reset(); SleepIntroIdx = 0;
			TArray<FString> Names; CVarSleepIntro.GetValueOnGameThread().ParseIntoArray(Names, TEXT(","));
			for (FString& Nm : Names) { Nm.TrimStartAndEndInline(); if (!Nm.IsEmpty() && Lib.Find(TEXT("Hero"), FName(*Nm))) { SleepIntro.Add(FName(*Nm)); } }
			if (SleepIntro.Num() && PlayClip(SleepIntro[0], EClipLayer::Base, TEXT("idle a long while"))) { SleepStage = 1; }
			else if (PlayClip(TEXT("Sleeping"), EClipLayer::Base, TEXT("idle a long while"))) { SleepStage = 2; }
		}
		return;
	}
	if (SleepStage == 1)
	{
		const FName Cur = SleepIntro.IsValidIndex(SleepIntroIdx) ? SleepIntro[SleepIntroIdx] : NAME_None;
		const FClip* C = Cur.IsNone() ? nullptr : Lib.Find(TEXT("Hero"), Cur);
		if (OnceBase != Cur || !C) { SleepStage = 0; StandUpright(); UE_LOG(LogCrystal, Log, TEXT("Sleep: woken while dozing off")); return; }
		// Each clip runs straight into the next, and the last into the sleeping loop (no step back through the idle).
		if (bOnceBaseStarted && AnimBase.Current == OnceBase && AnimBase.Time >= C->Duration - 0.05f && bQuiet)
		{
			if (SleepIntro.IsValidIndex(SleepIntroIdx + 1))
			{
				++SleepIntroIdx;
				if (!PlayClip(SleepIntro[SleepIntroIdx], EClipLayer::Base, TEXT("dozing off"))) { SleepStage = 0; StandUpright(); }
			}
			else if (PlayClip(TEXT("Sleeping"), EClipLayer::Base, TEXT("fell asleep"))) { SleepStage = 2; }
		}
		return;
	}
	if (SleepStage == 3)
	{
		// Getting up: it plays out, but a move held past the first 0.9 s cuts straight to walking.
		WakeClock += DeltaSeconds;
		const bool bMove = !FMath::IsNearlyZero(InputRight) || !FMath::IsNearlyZero(InputUp);
		if (OnceBase != TEXT("WakeUp")) { SleepStage = 0; UE_LOG(LogCrystal, Log, TEXT("Sleep: up again")); }
		else if (bMove && WakeClock >= 0.9f) { OnceBase = NAME_None; bOnceNoCancel = false; SleepStage = 0; UE_LOG(LogCrystal, Log, TEXT("Sleep: up again (walked off at %.1f s)"), WakeClock); }
		if (SleepStage == 0) { StandUpright(); }
		return;
	}
	if (OnceBase != TEXT("Sleeping")) { SleepStage = 0; StandUpright(); UE_LOG(LogCrystal, Log, TEXT("Sleep: woken up")); }
}

bool ACMHero::CanNapHere(FString* Why) const
{
	auto No = [Why](const FString& W) { if (Why) { *Why = W; } return false; };
	const UCharacterMovementComponent* MC = GetCharacterMovement();
	if (!MC || !MC->IsMovingOnGround()) return No(TEXT("not on the ground"));
	if (DrownTime >= 0.f) return No(TEXT("water"));
	const FVector Feet = FeetLocation();
	const FVector Fwd = FRotator(0.f, BodyYaw, 0.f).Vector();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMNapRoom), false, this);
	if (const ACMPuppy* Pup = ACMPuppy::Get(GetWorld())) { Q.AddIgnoredActor(Pup); }
	// The floor under where he lies (Sleeping lays him back along -Fwd, about 1.8 m): level, no
	// step or drop, no water, nothing slippery.
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	for (int32 I = 0; I <= 4; ++I)
	{
		for (int32 J = -1; J <= 1; ++J)
		{
			const FVector P = Feet - Fwd * (I * 50.f - 15.f) + Right * (J * 45.f);
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 60.f), P - FVector(0, 0, 80.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return No(TEXT("a drop"));
			if (FMath::Abs(Hit.ImpactPoint.Z - Feet.Z) > 12.f) return No(FString::Printf(TEXT("uneven ground (%.0f cm)"), Hit.ImpactPoint.Z - Feet.Z));
			if (Hit.ImpactNormal.Z < 0.94f) return No(TEXT("a slope"));
			if (GM && GM->GetArea())
			{
				const FIntPoint T = GM->GetArea()->WorldToTile(Hit.ImpactPoint);
				const TCHAR C = GM->GetArea()->GetMap().TerrainAt(T.X, T.Y);
				if (C == TEXT('W') || C == TEXT('w')) return No(TEXT("water"));
			}
		}
	}
	for (TObjectIterator<UCMSlipperyComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && FVector::Dist2D(It->GetComponentLocation(), Feet - Fwd * 90.f) < 200.f) return No(TEXT("a slippery puddle"));
	}
	// Nothing standing in that space: walls, fences, props, trees, chests, doors, people.
	const FVector Center = Feet - Fwd * 85.f + FVector(0, 0, 8.f + 45.f);
	const FCollisionShape Box = FCollisionShape::MakeBox(FVector(115.f, 60.f, 45.f));
	TArray<FOverlapResult> Hits;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic); Obj.AddObjectTypesToQuery(ECC_WorldDynamic); Obj.AddObjectTypesToQuery(ECC_Pawn); Obj.AddObjectTypesToQuery(ECC_PhysicsBody);
	if (GetWorld()->OverlapMultiByObjectType(Hits, Center, FRotator(0.f, BodyYaw, 0.f).Quaternion(), Obj, Box, Q))
	{
		for (const FOverlapResult& O : Hits)
		{
			const UPrimitiveComponent* C = O.GetComponent();
			if (!C || C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore) continue;
			const AActor* A = O.GetActor();
			return No(FString::Printf(TEXT("%s in the way"), A ? *A->GetName() : *C->GetName()));
		}
	}
	return true;
}

bool ACMHero::NudgeAwake(const TCHAR* Why)
{
	if (SleepStage == 0) return false;
	if (SleepStage != 3) { bNudgeWake = true; UE_LOG(LogCrystal, Log, TEXT("Sleep: woken by %s"), Why); }
	return true;
}

void ACMHero::StandUpright()
{
	// Leaving sleep: the actor itself is never tipped (only yaw); the body's tilt is the clip
	// blend's to fade (ApplyClipPose), so only the actor is squared up here.
	const FRotator A = GetActorRotation();
	if (!FMath::IsNearlyZero(A.Pitch) || !FMath::IsNearlyZero(A.Roll)) { SetActorRotation(FRotator(0.f, A.Yaw, 0.f)); }
}

FRotator ACMHero::BodyTiltForTest() const
{
	const FRotator R = BodyRoot->GetRelativeRotation();
	return FRotator(FRotator::NormalizeAxis(R.Pitch), FMath::FindDeltaAngleDegrees(BodyYaw, R.Yaw), FRotator::NormalizeAxis(R.Roll));
}

FVector ACMHero::FaceFront() const
{
	// Between the eyes and the mouth of the face rig, a little in front; the head bone otherwise.
	FVector Sum = FVector::ZeroVector; int32 N = 0;
	for (const FFacePart& F : FaceParts)
	{
		if ((F.Name == TEXT("EyeL") || F.Name == TEXT("EyeR") || F.Name == TEXT("MouthNeutral")) && F.Comp.IsValid()) { Sum += F.Comp->Bounds.Origin; ++N; }
	}
	const TWeakObjectPtr<USceneComponent>* HeadB = AnimBones.Find(TEXT("Head"));
	const USceneComponent* HeadC = HeadB ? HeadB->Get() : nullptr;
	if (N > 0)
	{
		const FVector Mid = Sum / N;
		const FVector Out = HeadC ? (Mid - HeadC->GetComponentLocation()).GetSafeNormal() : FVector::UpVector;
		return Mid + Out * 4.f;
	}
	return HeadC ? HeadC->GetComponentLocation() + FVector(0, 0, 10.f) : GetActorLocation() + FVector(0, 0, 60.f);
}

void ACMHero::SleepZ()
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!FX || !PC || !PC->PlayerCameraManager) return;
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector Right = FRotationMatrix(FRotator(0, CamRot.Yaw, 0)).GetUnitAxis(EAxis::Y);
	const FVector Up = FVector::UpVector;
	// A little voxel "Z" (the same look as the puppy's), a bit bigger, drifting up and sideways.
	const FVector Base = FaceFront() + FVector(0, 0, 26.f) + Right * 10.f;
	const float S = 4.6f;
	const int32 Cells[7][2] = { {0, 2}, {1, 2}, {2, 2}, {1, 1}, {0, 0}, {1, 0}, {2, 0} };
	for (const auto& C : Cells)
	{
		FCMVoxelParticle P;
		P.Location = Base + Right * (C[0] - 1) * S + Up * (C[1] - 1) * S;
		P.Velocity = FVector(0, 0, 22.f) + Right * 9.f;
		P.Color = FLinearColor(0.82f, 0.9f, 1.f);
		P.Size = S * 0.9f; P.Life = 2.6f; P.FadeStart = 0.55f; P.Gravity = 0.f;
		P.Glow = 0.35f; P.GlowDecay = 0.3f; P.MinGlow = 0.15f;
		FX->Add(P);
	}
}

void ACMHero::NoseBubble(bool bPop)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const FVector At = FaceFront();
	if (!bPop)
	{
		// It grows until the clip's BubblePop: its life runs to the next pop in the playing clip.
		float Life = 1.2f;
		if (const FClip* C = AnimBase.CurrentClip())
		{
			const float T = AnimBase.Time;
			for (const FAnimEvent& E : C->Events) { if (E.Name == TEXT("BubblePop") && E.T > T) { Life = E.T - T; break; } }
		}
		BubbleLife = Life;
		FCMVoxelParticle P;
		P.Location = At; P.Velocity = FVector::ZeroVector;
		P.Color = FLinearColor(0.7f, 0.88f, 1.f);
		P.Size = 2.f; P.Grow = 11.f / FMath::Max(0.3f, Life); P.Life = Life; P.FadeStart = 0.97f; P.Gravity = 0.f;
		P.Glow = 0.5f; P.GlowDecay = 0.f; P.MinGlow = 0.5f;
		FX->Add(P);
		return;
	}
	// Pop: a few droplets.
	for (int32 I = 0; I < 6; ++I)
	{
		FCMVoxelParticle P;
		P.Location = At + FMath::VRand() * 3.f;
		P.Velocity = FMath::VRand() * 45.f + FVector(0, 0, 20.f);
		P.Color = FLinearColor(0.75f, 0.9f, 1.f);
		P.Size = 1.6f; P.Life = 0.4f; P.FadeStart = 0.3f; P.Gravity = 300.f;
		P.Glow = 0.4f; P.GlowDecay = 2.f;
		FX->Add(P);
	}
}

FVector ACMHero::HandLocation() const
{
	return HandR ? HandR->GetComponentLocation() : GetActorLocation() + GetFacing().GetSafeNormal2D() * 30.f + FVector(0, 0, 20.f);
}

FVector ACMHero::HandsMidpoint() const
{
	if (HandL && HandR) return (HandL->GetComponentLocation() + HandR->GetComponentLocation()) * 0.5f;
	return HandLocation();
}

void ACMHero::TurnToYaw(float InYaw)
{
	BodyYaw = FRotator::NormalizeAxis(InYaw);
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
}

void ACMHero::PupGesture(FName Clip)
{
	if (bClipsEnabled && HasClip(Clip)) { PlayClip(Clip, EClipLayer::Base, TEXT("puppy wheel")); return; }
	UE_LOG(LogCrystal, Log, TEXT("Clip trigger: %s absent (puppy wheel)"), *Clip.ToString());
	if (Clip == TEXT("GiveTreat")) { StartAct(ActInteract, 0.45f); }
}

void ACMHero::PetPuppy(ACMPuppy* Pup)
{
	if (!Pup || PetWithClip(Pup)) return;
	BodyYaw = (Pup->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	StartAct(ActInteract, 0.45f);
	Pup->PetPlain(this);
}

void ACMHero::ThrowBallFor(ACMPuppy* Pup, const FVector& Spot)
{
	if (!Pup) return;
	BodyYaw = (Spot - GetActorLocation()).Rotation().Yaw;
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	BallPup = Pup;
	const FClip* C = bClipsEnabled ? FLibrary::Get().Find(TEXT("Hero"), TEXT("ThrowBall")) : nullptr;
	float ReleaseAt = -1.f;
	if (C) { for (const FAnimEvent& E : C->Events) { if (E.Name == TEXT("Release")) { ReleaseAt = E.T; break; } } }
	if (C && PlayClip(TEXT("ThrowBall"), EClipLayer::Base, TEXT("fetch")))
	{
		// The ball goes on the clip's Release (a timer stands in when the clip has none).
		bBallWaitsForEvent = ReleaseAt >= 0.f;
		BallThrowAt = ReleaseAt >= 0.f ? ReleaseAt + 0.6f : FMath::Min(0.45f, C->Duration * 0.5f);
	}
	else
	{
		UE_LOG(LogCrystal, Log, TEXT("Clip trigger: ThrowBall absent (fetch)"));
		StartAct(ActInteract, 0.45f);
		bBallWaitsForEvent = false;
		BallThrowAt = 0.25f;
	}
}

void ACMHero::TickBallThrow(float DeltaSeconds)
{
	if (BallThrowAt < 0.f) return;
	ACMPuppy* P = BallPup.Get();
	if (!P) { BallThrowAt = -1.f; return; }
	BallThrowAt -= DeltaSeconds;
	if (BallThrowAt <= 0.f)
	{
		BallThrowAt = -1.f;
		BallPup.Reset();
		P->LaunchBall(HandLocation());
	}
}

bool ACMHero::PetWithClip(ACMPuppy* Pup)
{
	const FClip* C = bClipsEnabled ? FLibrary::Get().Find(TEXT("Hero"), TEXT("PetaDog")) : nullptr;
	// v0.8.0 (Matt): PetaDog picks the pet up; a big dog (Felix) gets the quick pet instead.
	if (!Pup || !C || !Pup->CanBeHeld()) return false;
	// Kneel facing it, with it at the clip's reach (the hand ends about 45 cm in front of his feet).
	const FVector To = (Pup->GetActorLocation() - FeetLocation()) * FVector(1, 1, 0);
	const FVector Dir = To.IsNearlyZero() ? GetFacing().GetSafeNormal2D() : To.GetSafeNormal();
	const float Reach = 45.f * HeroScale / 0.85f;
	const FVector Want = Pup->GetActorLocation() - Dir * Reach;
	const FVector Move = (Want - FeetLocation()) * FVector(1, 1, 0);
	if (Move.Size2D() < 80.f) { AddActorWorldOffset(Move, true); }
	BodyYaw = Dir.Rotation().Yaw;
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	if (!PlayClip(TEXT("PetaDog"), EClipLayer::Base, TEXT("petting the puppy"))) return false;
	PettingPup = Pup;
	// Something in his way stopped him short: the puppy steps up to the clip's reach instead.
	const FVector PupAt = FeetLocation() + Dir * Reach;
	Pup->BeginPet(this, C->Duration, &PupAt);
	return true;
}

bool ACMHero::TryStartSlip(const TCHAR* Why)
{
	if (!HasClip(TEXT("Slip")) || !HasClip(TEXT("SlipGetUp")))
	{
		UE_LOG(LogCrystal, Log, TEXT("Clip trigger: Slip absent (%s)"), Why);
		return false;
	}
	if (bDead || SlipStage > 0) return false;
	PlayClip(TEXT("Slip"), EClipLayer::Base, Why, 0.6f);
	bOnceNoCancel = true;
	SlipStage = 1;
	bAttackHeld = false; ChargeProgress = 0.f;
	if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("HeadTilt"), 10.f, TEXT("hero slipped")); }
	return true;
}

void ACMHero::CMSlip()
{
	TryStartSlip(TEXT("CMSlip"));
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
	// Full turns (v0.8.0): a clip that ends at +-360 must not unwind a whole turn when it crossfades
	// into the next clip or when its layer fades out, while inside the clip 0 -> 360 still spins.
	{
		auto MakeClip = [](const TCHAR* Name, float End, bool bYaw)
		{
			FClip C;
			C.Name = Name; C.Duration = 1.f; C.bLoop = false; C.BlendIn = 0.2f;
			FTrack& T = C.Tracks.Add(TEXT("Torso"));
			FAnimKey K0; K0.T = 0.f; K0.V = 0.f; K0.Ease = EEase::Linear;
			FAnimKey K1; K1.T = 1.f; K1.V = End; K1.Ease = EEase::Linear;
			T.Channels[bYaw ? Yaw : Pitch] = { K0, K1 };
			return C;
		};
		FLibrary::Get().AddForTest(TEXT("_Test"), MakeClip(TEXT("Spin"), -360.f, true));
		FLibrary::Get().AddForTest(TEXT("_Test"), MakeClip(TEXT("Still"), 0.f, true));
		auto Check = [&](bool bOk, const FString& What) { ++Total; if (bOk) { ++Pass; } else { UE_LOG(LogCrystal, Warning, TEXT("CMAnimTest: full turn: %s"), *What); } };
		FLayer L; L.Rig = TEXT("_Test");
		L.Play(TEXT("Spin")); L.Weight = L.TargetWeight = 1.f; L.Fade = 1.f; L.Previous = NAME_None;
		auto NoEv = [](FName) {};
		// Inside the clip: the keys as authored (a real spin through -180).
		L.Time = 0.5f;
		{ TMap<FName, FBonePose> P; L.Evaluate(P); Check(FMath::IsNearlyEqual(P[TEXT("Torso")].V[Yaw], -180.f, 0.01f), FString::Printf(TEXT("mid-spin yaw %.2f, want -180"), P[TEXT("Torso")].V[Yaw])); }
		// Crossfade from its last frame (-360) into a clip at 0: every step stays within a few degrees of 0.
		L.Time = 1.f;
		L.Play(TEXT("Still"));
		float WorstTurn = 0.f;
		for (int32 I = 0; I <= 20; ++I)
		{
			L.Fade = I / 20.f;
			TMap<FName, FBonePose> P; L.Evaluate(P);
			WorstTurn = FMath::Max(WorstTurn, FMath::Abs(P[TEXT("Torso")].V[Yaw]));
		}
		Check(WorstTurn < 1.f, FString::Printf(TEXT("crossfade out of a -360 end turns %.1f deg (want ~0)"), WorstTurn));
		// A layer fading out over one below it that holds 0.
		FLayer Below; Below.Rig = TEXT("_Test"); Below.Play(TEXT("Still")); Below.Weight = Below.TargetWeight = 1.f; Below.Fade = 1.f; Below.Previous = NAME_None;
		FLayer Top; Top.Rig = TEXT("_Test"); Top.Play(TEXT("Spin")); Top.Fade = 1.f; Top.Previous = NAME_None; Top.Time = 1.f;
		WorstTurn = 0.f;
		for (int32 I = 0; I <= 20; ++I)
		{
			Top.Weight = I / 20.f;
			TMap<FName, FBonePose> P; Below.Evaluate(P); Top.Evaluate(P);
			WorstTurn = FMath::Max(WorstTurn, FMath::Abs(FMath::FindDeltaAngleDegrees(0.f, P[TEXT("Torso")].V[Yaw])));
			if (I == 20) { Check(FMath::IsNearlyEqual(P[TEXT("Torso")].V[Yaw], -360.f, 0.01f), TEXT("a full-weight layer keeps its own value")); }
		}
		Check(WorstTurn < 1.f, FString::Printf(TEXT("a -360 layer fading over 0 turns %.1f deg (want ~0)"), WorstTurn));
		// And the hero's own blend into a part (ApplyClipPose) takes the short way too.
		Check(FMath::Abs(FMath::FindDeltaAngleDegrees(0.f, BlendAngle(0.f, -360.f, 0.5f))) < 0.01f, TEXT("BlendAngle(0, -360, 0.5) is a whole turn"));
		(void)NoEv;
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

void ACMHero::CMAnimSheetAll(const FString& Filter)
{
	FLibrary::Get().Poll(true);
	SheetAllQueue.Reset();
	for (const FString& K : FLibrary::Get().Keys())
	{
		FString Rig, Clip;
		if (K.Split(TEXT("/"), &Rig, &Clip) && Rig == TEXT("Hero") && (Filter.IsEmpty() || Clip.Contains(Filter))) { SheetAllQueue.Add(FName(*Clip)); }
	}
	SheetAllQueue.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
	UE_LOG(LogCrystal, Log, TEXT("CMAnimSheetAll: %d clips queued"), SheetAllQueue.Num());
}

void ACMHero::TickAnimPreview()
{
	if (!PreviewJob.IsSet() && SheetAllQueue.Num() > 0)
	{
		const FName C = SheetAllQueue[0];
		SheetAllQueue.RemoveAt(0);
		StartContactSheet(C, FPaths::ProjectSavedDir() / TEXT("AnimPreview") / TEXT("Sheets") / C.ToString() + TEXT(".jpg"));
		if (SheetAllQueue.Num() == 0) { UE_LOG(LogCrystal, Log, TEXT("CMAnimSheetAll: last one started")); }
	}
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
		// Set the time; the next tick poses it, and the one after captures it, so the skinned body
		// (posed after the hero ticks, drawn a tick later) matches the parts and the face.
		AnimPreviewLayer.Time = J.bSheet ? SheetTime(J, J.Frame / 2) : J.Frame / J.Fps;
		J.Phase = 1;
		return;
	}
	if (J.Phase == 1) { J.Phase = 2; return; }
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
