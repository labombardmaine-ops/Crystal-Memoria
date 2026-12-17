#pragma once

#include "CoreMinimal.h"

/** Where an item is worn. */
enum class ECMEquipSlot : uint8 { Weapon, Armor, Shield, Count };

/** One piece of equipment. Icons are pixel-art names known to UCMUIKit::DrawIcon. */
struct FCMItemDef
{
	FName Id;
	FText Name;
	ECMEquipSlot Slot = ECMEquipSlot::Weapon;
	int32 Attack = 0;
	int32 Defense = 0;
	FText Description;
	FName Icon;
	/** Shop price in gold; 0 = never sold. */
	int32 Price = 0;
	/** Weapons: blade length in hero voxels, swing reach and swing time multipliers. */
	int32 BladeLength = 15;
	float ReachScale = 1.f;
	float SwingTimeScale = 1.f;
	/** Weapons: blade color (palette index; 0 = plain steel) - the Crystal Blade has a crystal fuller. */
	bool bCrystalFuller = false;
	/** Shields: share of a frontal hit's damage stopped while blocking (0.67 = take one third). */
	float BlockPct = 0.f;
	/** Shields: look (0 = round wood, 1 = iron-banded kite). */
	int32 Look = 0;
};

namespace CMItems
{
	/** Every item in the game. */
	CRYSTALMEMORIA_API const TArray<FCMItemDef>& All();
	/** Item by id, or null. */
	CRYSTALMEMORIA_API const FCMItemDef* Find(FName Id);
	/** Starting gear for a new journey: weapon, armor, shield. */
	CRYSTALMEMORIA_API FName StartingItem(ECMEquipSlot Slot);
	/** Item ids a shop sells ("Weapon"); "Potion" stands for a potion. */
	CRYSTALMEMORIA_API TArray<FName> ShopStock(FName Shop);
	constexpr int32 PotionPrice = 15;
	constexpr int32 HerbPrice = 12;
	constexpr int32 ArrowBundlePrice = 10; // v0.8.0: 10 arrows for 10 gold
	constexpr int32 ArrowBundle = 10;
	constexpr int32 BonePrice = 5;      // v0.8.0 puppy treats
	constexpr int32 PuppyFoodPrice = 3;
	/** "+2 Attack", "+1 Defense, blocks 67%". */
	CRYSTALMEMORIA_API FString StatLine(const FCMItemDef& Def);
	/** The short bonus for a bag box's corner: "+2" (attack for a weapon, defense otherwise). */
	CRYSTALMEMORIA_API FString StatBonus(const FCMItemDef& Def);
	/** "Weapon", "Armor", "Shield". */
	CRYSTALMEMORIA_API FText SlotName(ECMEquipSlot Slot);
}
