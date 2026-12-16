#include "Game/CMGameInstance.h"
#include "Game/CMUIKit.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "Game/CMAnimStage.h"
#include "Game/CMMusic.h"
#include "Game/CMGameMode.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Characters/CMHero.h"
#include "CrystalMemoria.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

namespace
{
	const TCHAR* SettingsSlot = TEXT("CMSettings");
}

void UCMGameInstance::Init()
{
	Super::Init();
	LoadSettings();
	ApplyBackground();
	ApplyPromptStyle();
	ApplyGraphics();
	ResetJourney();
	Music = NewObject<UCMMusic>(this);
	Music->Start(this);
}

void UCMGameInstance::Shutdown()
{
	if (Music) { Music->Shutdown(); }
	Super::Shutdown();
}

void UCMGameInstance::ResetJourney()
{
	HeroState = FCMHeroState();
	CameFromArea = NAME_None;
	CrystalArea.Reset();
	CrystalRespawn = FVector::ZeroVector;
	RevealedRegions = { TEXT("Tidewell") }; // v0.8.0: the Meadow is drawn on the map from the start (World.txt), but its first visit still plays the area intro
	DefeatedBosses.Reset();
	OpenedChests.Reset();
	PlayTime = 0.f;
	WorldFlags.Reset();
	TimeOfDay = 9.f;
	CurrentSlot = -1;
	bSpawnAtCrystal = false;
}

FCMSlotInfo UCMGameInstance::GetSlotInfo(int32 Slot) const
{
	FCMSlotInfo Info;
	if (!UGameplayStatics::DoesSaveGameExist(SlotName(Slot), 0)) return Info;
	if (const UCMSaveGame* S = Cast<UCMSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName(Slot), 0)))
	{
		Info.bUsed = true;
		Info.AreaName = S->AreaDisplayName.IsEmpty() ? S->Area : S->AreaDisplayName;
		Info.Level = S->Hero.Level;
		Info.Gold = S->Hero.Gold;
		Info.PlayTime = S->PlayTime;
		Info.SavedAt = S->SavedAt;
	}
	return Info;
}

bool UCMGameInstance::AnySaveExists() const
{
	return MostRecentSlot() >= 0;
}

int32 UCMGameInstance::MostRecentSlot() const
{
	int32 Best = -1;
	FDateTime BestTime;
	for (int32 I = 0; I < NumSlots; ++I)
	{
		const FCMSlotInfo Info = GetSlotInfo(I);
		if (Info.bUsed && (Best < 0 || Info.SavedAt > BestTime)) { Best = I; BestTime = Info.SavedAt; }
	}
	return Best;
}

bool UCMGameInstance::SaveToSlot(int32 Slot, const ACMHero* Hero, const FString& AreaName, const FString& AreaDisplayName)
{
	if (!Hero || Slot < 0 || Slot >= NumSlots) return false;
	if (ACMAnimStage::Requested()) { UE_LOG(LogCrystal, Log, TEXT("Save skipped: the Hero Animation Stage never writes saves")); return false; }
	UCMSaveGame* S = Cast<UCMSaveGame>(UGameplayStatics::CreateSaveGameObject(UCMSaveGame::StaticClass()));
	Hero->SaveState(S->Hero);
	S->Area = AreaName;
	S->AreaDisplayName = AreaDisplayName;
	S->CrystalRespawn = CrystalRespawn;
	S->RevealedRegions = RevealedRegions.Array();
	S->DefeatedBosses = DefeatedBosses.Array();
	S->OpenedChests = OpenedChests.Array();
	S->PlayTime = PlayTime;
	S->WorldFlags = WorldFlags.Array();
	S->TimeOfDay = TimeOfDay;
	S->SavedAt = FDateTime::Now();
	const bool bOk = UGameplayStatics::SaveGameToSlot(S, SlotName(Slot), 0);
	if (bOk) { CurrentSlot = Slot; }
	UE_LOG(LogCrystal, Log, TEXT("Save to %s: %s (area %s, level %d)"), *SlotName(Slot), bOk ? TEXT("ok") : TEXT("FAILED"), *AreaName, S->Hero.Level);
	return bOk;
}

bool UCMGameInstance::LoadFromSlot(int32 Slot)
{
	const UCMSaveGame* S = UGameplayStatics::DoesSaveGameExist(SlotName(Slot), 0)
		? Cast<UCMSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName(Slot), 0)) : nullptr;
	if (!S) return false;
	ResetJourney();
	HeroState = S->Hero;
	HeroState.bValid = true;
	CrystalArea = S->Area;
	CrystalRespawn = S->CrystalRespawn;
	RevealedRegions = TSet<FName>(S->RevealedRegions);
	DefeatedBosses = TSet<FName>(S->DefeatedBosses);
	OpenedChests = TSet<FName>(S->OpenedChests);
	WorldFlags = TSet<FName>(S->WorldFlags);
	TimeOfDay = S->TimeOfDay >= 0.f ? S->TimeOfDay : 9.f; // older saves start in the morning
	// Saves from before the Giant Crystal Snapper replaced the Mossback.
	if (DefeatedBosses.Remove(TEXT("Mossback")) > 0) { DefeatedBosses.Add(TEXT("CrystalSnapper")); }
	PlayTime = S->PlayTime;
	CurrentSlot = Slot;
	bSpawnAtCrystal = true;
	bTitleDone = true;
	UE_LOG(LogCrystal, Log, TEXT("Load %s: area %s, level %d"), *SlotName(Slot), *S->Area, S->Hero.Level);
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		UGameplayStatics::OpenLevel(World, FName(*FString::Printf(TEXT("L_%s"), *S->Area)));
	}
	return true;
}

void UCMGameInstance::LoadSettings()
{
	if (!UGameplayStatics::DoesSaveGameExist(SettingsSlot, 0)) return;
	if (const UCMSettingsSave* S = Cast<UCMSettingsSave>(UGameplayStatics::LoadGameFromSlot(SettingsSlot, 0)))
	{
		bDepthOfField = S->bDepthOfField;
		bHeroOutline = S->bHeroOutline;
		LockOnMode = S->LockOnMode >= 0 ? FMath::Clamp(S->LockOnMode, 0, 2) : (S->bProjectileLockOn ? 1 : 0);
		PromptStyle = FMath::Clamp(S->PromptStyle, 0, 1);
		bRumble = S->bRumble;
		HudMode = FMath::Clamp(S->HudMode, 0, 2);
		bBackgroundPad = S->bBackgroundPad;
		bBackgroundAudio = S->bBackgroundAudio;
		MusicVolume = S->MusicVolume;
		SoundVolume = S->SoundVolume;
		MasterVolume = FMath::Clamp(S->MasterVolume, 0.f, 1.f);
		bMotionBlur = S->bMotionBlur;
		bRayTracing = S->bRayTracing;
		AAMethod = FMath::Clamp(S->AAMethod, 0, 3);
		Brightness = FMath::Clamp(S->Brightness, 0.f, 1.f);
		bShowFps = S->bShowFps;
		CameraShake = FMath::Clamp(S->CameraShake, 0, 2);
		TextSpeed = FMath::Clamp(S->TextSpeed, 0, 3);
		VoxelMaterialQuality = FMath::Clamp(S->VoxelMaterialQuality, 0, 2);
		bVirtualShadows = S->bVirtualShadows;
	}
}

void UCMGameInstance::SaveSettings()
{
	if (ACMAnimStage::Requested()) return; // the stage keeps its own (unsaved) settings
	UCMSettingsSave* S = Cast<UCMSettingsSave>(UGameplayStatics::CreateSaveGameObject(UCMSettingsSave::StaticClass()));
	S->bDepthOfField = bDepthOfField;
	S->bHeroOutline = bHeroOutline;
	S->bProjectileLockOn = LockOnMode != 0; // what older builds read
	S->LockOnMode = LockOnMode;
	S->PromptStyle = PromptStyle;
	S->bRumble = bRumble;
	S->HudMode = HudMode;
	S->bBackgroundPad = bBackgroundPad;
	S->bBackgroundAudio = bBackgroundAudio;
	S->MusicVolume = MusicVolume;
	S->SoundVolume = SoundVolume;
	S->MasterVolume = MasterVolume;
	S->bMotionBlur = bMotionBlur;
	S->bRayTracing = bRayTracing;
	S->AAMethod = AAMethod;
	S->Brightness = Brightness;
	S->bShowFps = bShowFps;
	S->CameraShake = CameraShake;
	S->TextSpeed = TextSpeed;
	S->VoxelMaterialQuality = VoxelMaterialQuality;
	S->bVirtualShadows = bVirtualShadows;
	UGameplayStatics::SaveGameToSlot(S, SettingsSlot, 0);
}

void UCMGameInstance::ApplyPromptStyle()
{
	UCMUIKit::PromptStyle = FMath::Clamp(PromptStyle, 0, 1);
}

void UCMGameInstance::ApplyBackground()
{
	// The gamepad: Slate polls pads only while the game is the active app when this is set (keyboard
	// and mouse are focus-only anyway: Windows sends their keys to the focused window alone).
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.RequireFocusForGamepadInput"))) { V->Set(bBackgroundPad ? 0 : 1, ECVF_SetByCode); }
	// Keep the game running at full speed behind another window (no idling when not in front).
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.IdleWhenNotForeground"))) { V->Set(0, ECVF_SetByCode); }
	// The sound: the engine scales all audio by this while the window is not focused.
	FApp::SetUnfocusedVolumeMultiplier(bBackgroundAudio ? 1.f : 0.f);
	UE_LOG(LogCrystal, Log, TEXT("Background options: controller %s, audio %s"), bBackgroundPad ? TEXT("on") : TEXT("off"), bBackgroundAudio ? TEXT("on") : TEXT("off"));
}

static TAutoConsoleVariable<int32> CVarVoxelMaterialQuality(TEXT("cm.VoxelMaterialQuality"), 2,
	TEXT("Voxel material detail from Options > Graphics: 0 low, 1 medium, 2 high. The voxel materials read it."));

void UCMGameInstance::ApplyGraphics()
{
	// Set by code: these cvars are project settings, which outrank game-setting priority.
	auto SetCVar = [](const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { V->Set(Value, ECVF_SetByCode); }
	};
	// Lumen's hardware ray tracing; off falls back to software Lumen (faster on most GPUs).
	SetCVar(TEXT("r.Lumen.HardwareRayTracing"), bRayTracing ? 1 : 0);
	// With it off the ray tracing scene (the BVH over every voxel chunk) isn't built at all.
	SetCVar(TEXT("r.RayTracing.Enable"), bRayTracing ? 1 : 0);
	SetCVar(TEXT("r.Shadow.Virtual.Enable"), bVirtualShadows ? 1 : 0);
	static const int32 AAValues[4] = { 4, 2, 1, 0 }; // TSR, TAA, FXAA, none
	SetCVar(TEXT("r.AntiAliasingMethod"), AAValues[FMath::Clamp(AAMethod, 0, 3)]);
	SetCVar(TEXT("cm.VoxelMaterialQuality"), FMath::Clamp(VoxelMaterialQuality, 0, 2));
	// Brightness through the display gamma: 0.5 is the normal 2.2.
	if (GEngine) { GEngine->DisplayGamma = 1.7f + FMath::Clamp(Brightness, 0.f, 1.f); }
	static const float TextSpeeds[4] = { 30.f, 60.f, 110.f, 100000.f };
	ACMGameMode::TypeSpeed = TextSpeeds[FMath::Clamp(TextSpeed, 0, 3)];
	UE_LOG(LogCrystal, Log, TEXT("Graphics options: ray tracing %d, AA %d, gamma %.2f, text speed %d, voxel materials %d"),
		bRayTracing ? 1 : 0, AAMethod, GEngine ? GEngine->DisplayGamma : 0.f, TextSpeed, VoxelMaterialQuality);
}

void UCMGameInstance::AutoDetectGraphics()
{
	UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!GUS || ACMAnimStage::Requested() || FParse::Param(FCommandLine::Get(), TEXT("NoBenchmark"))) return;
	if (GUS->GetLastGPUBenchmarkResult() >= 0.f) return; // already done once
	GUS->RunHardwareBenchmark();
	GUS->ApplyHardwareBenchmarkResults(); // sets the groups (and render resolution), applies and saves
	const int32 Level = GUS->GetShadowQuality();
	bRayTracing = Level >= 2;
	ApplyGraphics();
	SaveSettings();
	UE_LOG(LogCrystal, Log, TEXT("First run: hardware benchmark GPU %.0f CPU %.0f, quality %d, ray tracing %s"),
		GUS->GetLastGPUBenchmarkResult(), GUS->GetLastCPUBenchmarkResult(), Level, bRayTracing ? TEXT("on") : TEXT("off"));
}

void UCMGameInstance::ApplyAudio(UObject* Context)
{
	USoundMix* Mix = LoadObject<USoundMix>(nullptr, TEXT("/Game/Audio/SM_CMVolume.SM_CMVolume"));
	USoundClass* MusicClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Audio/SC_Music.SC_Music"));
	USoundClass* Sfx = LoadObject<USoundClass>(nullptr, TEXT("/Game/Audio/SC_SFX.SC_SFX"));
	if (!Mix || !Context) return;
	if (MusicClass) { UGameplayStatics::SetSoundMixClassOverride(Context, Mix, MusicClass, MusicVolume * MasterVolume, 1.f, 0.1f, true); }
	if (Sfx) { UGameplayStatics::SetSoundMixClassOverride(Context, Mix, Sfx, SoundVolume * MasterVolume, 1.f, 0.1f, true); }
	UGameplayStatics::PushSoundMixModifier(Context, Mix);
}
