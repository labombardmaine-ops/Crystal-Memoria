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
};

namespace CMItems
{
	/** Every item in the game. */
	CRYSTALMEMORIA_API const TArray<FCMItemDef>& All();
	/** Item by id, or null. */
	CRYSTALMEMORIA_API const FCMItemDef* Find(FName Id);
	/** Starting gear for a new journey: weapon, armor, shield. */
	CRYSTALMEMORIA_API FName StartingItem(ECMEquipSlot Slot);
	/** "Weapon", "Armor", "Shield". */
	CRYSTALMEMORIA_API FText SlotName(ECMEquipSlot Slot);
}
