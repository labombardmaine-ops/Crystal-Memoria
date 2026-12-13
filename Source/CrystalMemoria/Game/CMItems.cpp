#include "Game/CMItems.h"

namespace CMItems
{
	const TArray<FCMItemDef>& All()
	{
		static TArray<FCMItemDef> Items = []()
		{
			TArray<FCMItemDef> L;
			auto Add = [&L](const TCHAR* Id, FText Name, ECMEquipSlot Slot, int32 Atk, int32 Def, FText Desc, const TCHAR* Icon)
			{
				FCMItemDef D;
				D.Id = Id; D.Name = Name; D.Slot = Slot; D.Attack = Atk; D.Defense = Def; D.Description = Desc; D.Icon = Icon;
				L.Add(D);
			};
			Add(TEXT("CrystalBlade"), NSLOCTEXT("CM", "ItemBlade", "Crystal Blade"), ECMEquipSlot::Weapon, 2, 0,
				NSLOCTEXT("CM", "ItemBladeD", "A steel blade with a vein of living crystal. It hums when it stores a memory."), TEXT("Sword"));
			Add(TEXT("TravelersTunic"), NSLOCTEXT("CM", "ItemTunic", "Traveler's Tunic"), ECMEquipSlot::Armor, 0, 1,
				NSLOCTEXT("CM", "ItemTunicD", "Rose linen trimmed in lavender. Light and warm."), TEXT("Tunic"));
			Add(TEXT("DriftwoodBuckler"), NSLOCTEXT("CM", "ItemBuckler", "Driftwood Buckler"), ECMEquipSlot::Shield, 0, 1,
				NSLOCTEXT("CM", "ItemBucklerD", "A small round shield of sea-worn wood with a crystal stud."), TEXT("Shield"));
			return L;
		}();
		return Items;
	}

	const FCMItemDef* Find(FName Id)
	{
		return All().FindByPredicate([Id](const FCMItemDef& D) { return D.Id == Id; });
	}

	FName StartingItem(ECMEquipSlot Slot)
	{
		switch (Slot)
		{
		case ECMEquipSlot::Weapon: return TEXT("CrystalBlade");
		case ECMEquipSlot::Armor: return TEXT("TravelersTunic");
		case ECMEquipSlot::Shield: return TEXT("DriftwoodBuckler");
		default: return NAME_None;
		}
	}

	FText SlotName(ECMEquipSlot Slot)
	{
		switch (Slot)
		{
		case ECMEquipSlot::Weapon: return NSLOCTEXT("CM", "SlotWeapon", "Weapon");
		case ECMEquipSlot::Armor: return NSLOCTEXT("CM", "SlotArmor", "Armor");
		default: return NSLOCTEXT("CM", "SlotShield", "Shield");
		}
	}
}
