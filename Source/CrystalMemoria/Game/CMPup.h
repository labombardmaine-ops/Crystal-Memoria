#pragma once

#include "CoreMinimal.h"
#include "CMPup.generated.h"

/**
 * v0.8.0 (Matt): the puppy's own stats and needs, kept on the hero (ACMHero::PupStats) so they
 * travel with him between areas and go into the save file (FCMHeroState::Pup).
 *
 * Needs run 0..100 and are stored by index, so a new need is one more ECMPupNeed entry and one
 * more row in the table in CMPup.cpp: older saves simply get its default, and the character
 * window's Puppy page draws every need in the table without knowing their names.
 */
enum class ECMPupNeed : uint8 { Hunger, Play, Energy, Love, Count };

USTRUCT()
struct FCMPupState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) int32 Level = 1;
	UPROPERTY(SaveGame) int32 XP = 0;
	/** -1 is full health (it can't be hurt yet; kept for later). */
	UPROPERTY(SaveGame) float HP = -1.f;
	/** 0..100 by ECMPupNeed. Missing entries (older saves, new needs) read as the need's default. */
	UPROPERTY(SaveGame) TArray<float> Needs;
	/** It went home worn out (Energy ran low): Call waits until it has rested (CMPup::CallFromEnergy). */
	UPROPERTY(SaveGame) bool bTiredHome = false;

	float Need(ECMPupNeed N) const;
	void SetNeed(ECMPupNeed N, float V);
	void AddNeed(ECMPupNeed N, float Delta) { SetNeed(N, Need(N) + Delta); }

	int32 XPToNextLevel() const;
	int32 MaxHP() const;
	int32 CurrentHP() const { return HP < 0.f ? MaxHP() : FMath::Clamp(FMath::CeilToInt(HP), 0, MaxHP()); }
	int32 Attack() const;
	int32 Defense() const;
	/** Adds experience; returns how many levels it went up. */
	int32 AddXP(int32 Amount);
};

/**
 * v0.8.0 (Matt): the pets the hero can take along, chosen with the arrows in the character window.
 * Only the active one is in the world (one ACMPuppy, rebuilt as that pet); the others wait at home
 * with their own stats (ACMHero::PetStash). A new pet is one more ECMPet entry and one more row in
 * CMPet::Table (CMPup.cpp), plus its Content/Models file on the puppy's bone layout.
 */
enum class ECMPet : uint8 { Puppy, Felix, Count };

namespace CMPet
{
	struct FDef
	{
		/** Shown in the character window and on the Pet prompt. */
		const TCHAR* Name;
		/** Content/Models/<Model>: rigid parts with the puppy's bone names (Puppy clips play on it). */
		const TCHAR* Model;
		/** Its model is brought to the puppy's size in rig units (so Puppy clips' steps and hops fit)... */
		float RigScale;
		/** ...and then scaled as a whole to its size in the world (the puppy: 0.85). */
		float BodyScale;
		/** Small enough for PetaDog's pick-up and snuggle (else the quick pet). */
		bool bCanBeHeld;
	};
	CRYSTALMEMORIA_API const FDef& Def(int32 Pet);
	inline int32 Count() { return (int32)ECMPet::Count; }
	/** Felix's world scale, from cm.Pet.FelixScale (tunable without a build). */
	CRYSTALMEMORIA_API float BodyScaleOf(int32 Pet);
}

namespace CMPup
{
	struct FNeedDef
	{
		const TCHAR* Label;
		/** The bar's gradient, top and bottom. */
		FLinearColor Top, Bottom;
		/** A new puppy (and an older save) starts here. */
		float Default;
		/** Lost per minute of play, before anything restores it. */
		float DecayPerMinute;
	};
	const FNeedDef& NeedDef(ECMPupNeed N);
	inline int32 NeedCount() { return (int32)ECMPupNeed::Count; }

	/** Energy under this sends it home to rest on its own. */
	constexpr float TiredBelow = 15.f;
	/** After going home worn out, Call works again from this much Energy. */
	constexpr float CallFromEnergy = 40.f;
	/** A need under this is "low": the bar turns red and it lets him know now and then. */
	constexpr float LowBelow = 25.f;

	// What restores each need (also used by the tests).
	constexpr float FeedHunger = 60.f, BoneHunger = 15.f, BonePlay = 10.f, BoneLove = 5.f;
	constexpr float PetLove = 25.f, TrickPlay = 8.f;
	constexpr float FetchPlay = 12.f, ChasePlay = 30.f, ShowPlay = 20.f, SwimPlay = 25.f;
	constexpr float FetchEnergy = 4.f, ChaseEnergy = 8.f, ShowEnergy = 3.f, SwimEnergy = 8.f, TrickEnergy = 2.f;
	/** Energy per minute: dozing on the spot, curled up against him, on its bed at home. */
	constexpr float NapEnergy = 10.f, SnuggleEnergy = 15.f, HomeEnergy = 18.f, SnuggleLove = 6.f;
	/** Extra Energy per minute while it runs. */
	constexpr float RunEnergy = 2.5f;
}
