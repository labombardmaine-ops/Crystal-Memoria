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
	/** v0.8.0: the hero's name, typed on New Game (empty in older saves: they load as "Hiro"). */
	UPROPERTY(SaveGame) FString HeroName;
	/** v0.8.0: the month of birth picked on New Game, 1..12 (0 in older saves: not asked). Not used yet. */
	UPROPERTY(SaveGame) int32 BirthMonth = 0;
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
};

/** What the file picker shows for a slot. */
struct FCMSlotInfo
{
	bool bUsed = false;
	FString HeroName;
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
	/** v0.8.0: the hero's name (New Game's name entry; saved) and month of birth (1..12, 0 unknown; saved, not used yet). */
	UPROPERTY() FString HeroName;
	UPROPERTY() int32 BirthMonth = 0;
	/** The name the hero has until the player gives another. */
	static FString DefaultHeroName() { return TEXT("Hiro"); }
	/** The hero's name for display, from any object in a world (the default when there is no game instance). */
	static FString HeroNameOf(const UObject* WorldContext);
	/** "January" .. "December" for 1..12, empty otherwise. */
	static FString MonthName(int32 Month);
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
	void SaveSettings();
	/** Pushes the music and sound volumes to the sound mix. */
	void ApplyAudio(UObject* Context);

	static FString SlotName(int32 Slot) { return FString::Printf(TEXT("CMFile%d"), Slot + 1); }

	/** Reads the settings file (also used by the dev test that checks options are saved). */
	void LoadSettings();
};
