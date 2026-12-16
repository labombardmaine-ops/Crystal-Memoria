#include "Game/CMGameInstance.h"
#include "Game/CMUIKit.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "Game/CMAnimStage.h"
#include "Game/CMMusic.h"
#include "Characters/CMHero.h"
#include "CrystalMemoria.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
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
	RevealedRegions = { TEXT("Tidewell"), TEXT("Meadow") };
	DefeatedBosses.Reset();
	OpenedChests.Reset();
	PlayTime = 0.f;
	WorldFlags.Reset();
	TimeOfDay = 9.f;
	HeroName = DefaultHeroName();
	BirthMonth = 0;
	CurrentSlot = -1;
	bSpawnAtCrystal = false;
}

FString UCMGameInstance::HeroNameOf(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UCMGameInstance* GI = World ? World->GetGameInstance<UCMGameInstance>() : nullptr;
	return GI && !GI->HeroName.IsEmpty() ? GI->HeroName : DefaultHeroName();
}

FString UCMGameInstance::MonthName(int32 Month)
{
	static const TCHAR* Names[12] = { TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"), TEXT("May"), TEXT("June"),
		TEXT("July"), TEXT("August"), TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December") };
	return Month >= 1 && Month <= 12 ? FString(Names[Month - 1]) : FString();
}

FCMSlotInfo UCMGameInstance::GetSlotInfo(int32 Slot) const
{
	FCMSlotInfo Info;
	if (!UGameplayStatics::DoesSaveGameExist(SlotName(Slot), 0)) return Info;
	if (const UCMSaveGame* S = Cast<UCMSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName(Slot), 0)))
	{
		Info.bUsed = true;
		Info.HeroName = S->HeroName.IsEmpty() ? DefaultHeroName() : S->HeroName;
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
	S->HeroName = HeroName.IsEmpty() ? DefaultHeroName() : HeroName;
	S->BirthMonth = BirthMonth;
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
	HeroName = S->HeroName.IsEmpty() ? DefaultHeroName() : S->HeroName; // older saves: the default name
	BirthMonth = FMath::Clamp(S->BirthMonth, 0, 12);
	CurrentSlot = Slot;
	bSpawnAtCrystal = true;
	bTitleDone = true;
	UE_LOG(LogCrystal, Log, TEXT("Load %s: %s, area %s, level %d"), *SlotName(Slot), *HeroName, *S->Area, S->Hero.Level);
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

void UCMGameInstance::ApplyAudio(UObject* Context)
{
	USoundMix* Mix = LoadObject<USoundMix>(nullptr, TEXT("/Game/Audio/SM_CMVolume.SM_CMVolume"));
	USoundClass* MusicClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/Audio/SC_Music.SC_Music"));
	USoundClass* Sfx = LoadObject<USoundClass>(nullptr, TEXT("/Game/Audio/SC_SFX.SC_SFX"));
	if (!Mix || !Context) return;
	if (MusicClass) { UGameplayStatics::SetSoundMixClassOverride(Context, Mix, MusicClass, MusicVolume, 1.f, 0.1f, true); }
	if (Sfx) { UGameplayStatics::SetSoundMixClassOverride(Context, Mix, Sfx, SoundVolume, 1.f, 0.1f, true); }
	UGameplayStatics::PushSoundMixModifier(Context, Mix);
}
