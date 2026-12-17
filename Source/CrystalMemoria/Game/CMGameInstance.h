#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "CMGameInstance.generated.h"

class ACMHero;

/** The hero's progress, carried across level travel and stored in save files. */
USTRUCT()
struct FCMHeroState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) bool bValid = false;
	UPROPERTY(SaveGame) int32 Level = 1;
	UPROPERTY(SaveGame) int32 XP = 0;
	UPROPERTY(SaveGame) int32 Gold = 0;
	UPROPERTY(SaveGame) float Health = 0.f;
	UPROPERTY(SaveGame) float MaxHealth = 0.f;
	UPROPERTY(SaveGame) float MP = 0.f;
	UPROPERTY(SaveGame) float MaxMP = 0.f;
	UPROPERTY(SaveGame) float Attack = 0.f;
	UPROPERTY(SaveGame) float ChargeSpeed = 1.f;
	UPROPERTY(SaveGame) int32 TotalXP = 0;
	UPROPERTY(SaveGame) int32 Potions = 0;
	/** Items owned, and the one worn in each slot (weapon, armor, shield). */
	UPROPERTY(SaveGame) TArray<FName> Inventory;
	UPROPERTY(SaveGame) FName Weapon;
	UPROPERTY(SaveGame) FName Armor;
	UPROPERTY(SaveGame) FName Shield;
	/** v0.6: stamina, chosen attribute raises, button bindings (Y X B, D-pad up right down left), boots. */
	UPROPERTY(SaveGame) float MaxStamina = 0.f;
	UPROPERTY(SaveGame) int32 DefenseBonus = 0;
	UPROPERTY(SaveGame) int32 PendingLevelUps = 0;
	UPROPERTY(SaveGame) TArray<FName> Binds;
	UPROPERTY(SaveGame) bool bHasBoots = false;
	UPROPERTY(SaveGame) int32 Herbs = 0;
	UPROPERTY(SaveGame) int32 Shards = 0;
	UPROPERTY(SaveGame) int32 LanternStage = 0;
	/** v0.8.0: arrows in the quiver (-1 in older saves: they start with 20). */
	UPROPERTY(SaveGame) int32 Arrows = -1;
	/** v0.8.0: puppy treats, whether the 3 + 3 to try them were given (older saves: no), the puppy's order. */
	UPROPERTY(SaveGame) int32 Bones = 0;
	UPROPERTY(SaveGame) int32 PuppyFood = 0;
	UPROPERTY(SaveGame) bool bPupTreatsGiven = false;
	UPROPERTY(SaveGame) int32 PuppyOrder = 0;
};

/** One save file ("File 1..3"), written only at a Memory Crystal. */
UCLASS()
class CRYSTALMEMORIA_API UCMSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) int32 Version = 1;
	UPROPERTY(SaveGame) FCMHeroState Hero;
	/** Area map name (e.g. Tidewell) and the crystal the hero returns to. */
	UPROPERTY(SaveGame) FString Area;
	UPROPERTY(SaveGame) FString AreaDisplayName;
	UPROPERTY(SaveGame) FVector CrystalRespawn = FVector::ZeroVector;
	UPROPERTY(SaveGame) TArray<FName> RevealedRegions;
	UPROPERTY(SaveGame) TArray<FName> DefeatedBosses;
	UPROPERTY(SaveGame) TArray<FName> OpenedChests;
	UPROPERTY(SaveGame) float PlayTime = 0.f;
	/** v0.6: one-off world events (statue used, ...) and the hour of the day (0..24). */
	UPROPERTY(SaveGame) TArray<FName> WorldFlags;
	UPROPERTY(SaveGame) float TimeOfDay = -1.f;
	UPROPERTY(SaveGame) FDateTime SavedAt;
};

/** Options that are not display settings (those live in GameUserSettings). */
UCLASS()
class CRYSTALMEMORIA_API UCMSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) bool bDepthOfField = true;
	/** v0.7.1: the hero's silhouette through walls and trees (off by default). */
	UPROPERTY(SaveGame) bool bHeroOutline = false;
	/** v0.8.0: arrows and fireballs aim at the nearest enemy ahead (on by default). */
	UPROPERTY(SaveGame) bool bProjectileLockOn = true;
	/** v0.7.8: lock-on mode, 0 off, 1 auto, 2 only while L1 / Left Alt is held. -1 in older saves
	 * (then bProjectileLockOn decides: on is auto, off is off). */
	UPROPERTY(SaveGame) int32 LockOnMode = -1;
	/** v0.7.8: button prompts, 0 Xbox style, 1 PlayStation style. */
	UPROPERTY(SaveGame) int32 PromptStyle = 0;
	/** v0.7.8: controller rumble (on by default). */
	UPROPERTY(SaveGame) bool bRumble = true;
	/** v0.7.8: HUD display, 0 on, 1 off, 2 dynamic (fades when nothing is happening). */
	UPROPERTY(SaveGame) int32 HudMode = 0;
	/** v0.8.0: a gamepad still plays the game while another window has focus (off by default). */
	UPROPERTY(SaveGame) bool bBackgroundPad = false;
	/** v0.8.0: music and sounds keep playing while another window has focus (off by default). */
	UPROPERTY(SaveGame) bool bBackgroundAudio = false;
	UPROPERTY(SaveGame) float MusicVolume = 0.8f;
	UPROPERTY(SaveGame) float SoundVolume = 0.8f;
	/** v0.8.0 options rebuild. Scalability, VSync, frame cap and resolution scale live in GameUserSettings. */
	UPROPERTY(SaveGame) float MasterVolume = 1.f;
	UPROPERTY(SaveGame) bool bMotionBlur = false;
	UPROPERTY(SaveGame) bool bRayTracing = true;
	/** 0 TSR, 1 TAA, 2 FXAA, 3 off. */
	UPROPERTY(SaveGame) int32 AAMethod = 0;
	/** 0..1, 0.5 is the engine's normal 2.2 display gamma. */
	UPROPERTY(SaveGame) float Brightness = 0.5f;
	UPROPERTY(SaveGame) bool bShowFps = false;
	/** 0 full, 1 reduced, 2 off. */
	UPROPERTY(SaveGame) int32 CameraShake = 0;
	/** 0 slow, 1 normal, 2 fast, 3 instant. */
	UPROPERTY(SaveGame) int32 TextSpeed = 1;
	/** Voxel material detail for the material upgrade, 0 low, 1 medium, 2 high (cvar cm.VoxelMaterialQuality). */
	UPROPERTY(SaveGame) int32 VoxelMaterialQuality = 2;
	/** Virtual shadow maps (true) or classic cascaded shadows (cheaper). */
	UPROPERTY(SaveGame) bool bVirtualShadows = true;
};

/** What the file picker shows for a slot. */
struct FCMSlotInfo
{
	bool bUsed = false;
	FString AreaName;
	int32 Level = 1;
	int32 Gold = 0;
	float PlayTime = 0.f;
	FDateTime SavedAt;
};

/** Lives for the whole session: travel state, save files and options. */
UCLASS()
class CRYSTALMEMORIA_API UCMGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 3;

	virtual void Init() override;
	virtual void Shutdown() override;

	/** Development trip test (-CMTripTest=N): area-to-area legs still to walk, legs done, overhead first. */
	int32 TripTestLeft = -1; int32 TripTestDone = 0; bool bTripTestOverhead = false;

	/** Background music (keeps playing across level loads). */
	UPROPERTY() TObjectPtr<class UCMMusic> Music;

	/** Map name of the area the hero just left (picks the "Entry_<Area>" spawn on arrival). */
	UPROPERTY() FName CameFromArea;

	UPROPERTY() FCMHeroState HeroState;

	/** Area and location of the last Memory Crystal touched (respawn point while in that area). */
	UPROPERTY() FString CrystalArea;
	UPROPERTY() FVector CrystalRespawn = FVector::ZeroVector;

	/** World map regions uncovered from the clouds, and mini-bosses already beaten. */
	UPROPERTY() TSet<FName> RevealedRegions;
	UPROPERTY() TSet<FName> DefeatedBosses;
	/** Treasure chests already opened on this journey. */
	UPROPERTY() TSet<FName> OpenedChests;
	/** Seconds played on this journey (game time, not counting menus). */
	UPROPERTY() float PlayTime = 0.f;
	/** v0.8.0: the puppy is well fed until PlayTime reaches this. */
	float PupFedUntil = -1.f;
	/** One-off world events (an ancient statue used, ...). */
	UPROPERTY() TSet<FName> WorldFlags;
	/** Hour of the day, 0..24 (carried across areas and saved). */
	UPROPERTY() float TimeOfDay = 9.f;
	/** File this journey was loaded from or last saved to (-1 = none). */
	int32 CurrentSlot = -1;
	/** Set by LoadFromSlot: the next hero appears at the saved crystal. */
	bool bSpawnAtCrystal = false;
	/** v0.7.8 (dev): CMLayoutReload puts the hero back here after rebuilding the area. */
	bool bDevReload = false; FVector DevReloadAt = FVector::ZeroVector; float DevReloadYaw = 0.f;
	/** The title screen shows once, at startup. */
	bool bTitleDone = false;
	/** Set by Return to Title: the title opens on the next level even when -NoTitle was given. */
	bool bForceTitle = false;
	/** Set when leaving an area through an exit: the next level opens with the wipe finishing in this screen direction. */
	bool bTransitionIn = false;
	FVector2D TransitionDir = FVector2D(1, 0);

	// --- Save files ---
	FCMSlotInfo GetSlotInfo(int32 Slot) const;
	bool AnySaveExists() const;
	/** Slot saved most recently, or -1. */
	int32 MostRecentSlot() const;
	bool SaveToSlot(int32 Slot, const ACMHero* Hero, const FString& AreaName, const FString& AreaDisplayName);
	/** Reads a file and travels to its crystal. */
	bool LoadFromSlot(int32 Slot);
	/** Fresh journey state (used by New Game). */
	void ResetJourney();

	// --- Options ---
	bool bDepthOfField = true;
	bool bHeroOutline = false;
	/** 0 off, 1 auto (the default), 2 hold L1 / Left Alt. */
	int32 LockOnMode = 1;
	int32 PromptStyle = 0;
	bool bRumble = true;
	int32 HudMode = 0;
	/** Puts the button prompt style into effect everywhere (the UI kit draws every prompt). */
	void ApplyPromptStyle();
	bool bBackgroundPad = false;
	bool bBackgroundAudio = false;
	/** Puts the two background options into effect (gamepad focus rule, unfocused volume). */
	void ApplyBackground();
	float MusicVolume = 0.8f;
	float SoundVolume = 0.8f;
	float MasterVolume = 1.f;
	bool bMotionBlur = false;
	bool bRayTracing = true;
	int32 AAMethod = 0;
	float Brightness = 0.5f;
	bool bShowFps = false;
	int32 CameraShake = 0;
	int32 TextSpeed = 1;
	int32 VoxelMaterialQuality = 2;
	bool bVirtualShadows = true;
	/** Options > Dev (development builds; not saved). */
	bool bDevGod = false, bDevInfiniteMP = false, bDevInfiniteStamina = false, bDevNoClip = false, bDevCamPositioner = false;
	/** First run (no hardware benchmark yet): benchmark the PC and pick the quality preset from it;
	 * a result below High also turns ray tracing off. */
	void AutoDetectGraphics();
	/** Puts the game's own graphics options into effect (ray tracing, AA method, brightness, text speed, voxel materials). */
	void ApplyGraphics();
	/** Camera shake strength multiplier for the Camera shake option (1, 0.4 or 0). */
	float CameraShakeScale() const { return CameraShake == 2 ? 0.f : CameraShake == 1 ? 0.4f : 1.f; }
	void SaveSettings();
	/** Pushes the music and sound volumes to the sound mix. */
	void ApplyAudio(UObject* Context);

	static FString SlotName(int32 Slot) { return FString::Printf(TEXT("CMFile%d"), Slot + 1); }

	/** Reads the settings file (also used by the dev test that checks options are saved). */
	void LoadSettings();
};
