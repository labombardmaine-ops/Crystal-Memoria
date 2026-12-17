#include "Game/CMItems.h"

namespace CMItems
{
	const TArray<FCMItemDef>& All()
	{
		static TArray<FCMItemDef> Items = []()
		{
			TArray<FCMItemDef> L;
			auto Add = [&L](const TCHAR* Id, FText Name, ECMEquipSlot Slot, int32 Atk, int32 Def, FText Desc, const TCHAR* Icon, int32 Price) -> FCMItemDef&
			{
				FCMItemDef D;
				D.Id = Id; D.Name = Name; D.Slot = Slot; D.Attack = Atk; D.Defense = Def; D.Description = Desc; D.Icon = Icon; D.Price = Price;
				return L.Add_GetRef(D);
			};
			// --- Weapons ---
			{
				FCMItemDef& D = Add(TEXT("Dagger"), NSLOCTEXT("CM", "ItemDagger", "Dagger"), ECMEquipSlot::Weapon, 0, 0,
					NSLOCTEXT("CM", "ItemDaggerD", "A short knife your grandmother gave you. Quick in the hand, but it barely reaches."), TEXT("Sword"), 0);
				D.BladeLength = 8; D.ReachScale = 0.75f; D.SwingTimeScale = 0.85f;
			}
			{
				FCMItemDef& D = Add(TEXT("ShortSword"), NSLOCTEXT("CM", "ItemShortSword", "Short Sword"), ECMEquipSlot::Weapon, 2, 0,
					NSLOCTEXT("CM", "ItemShortSwordD", "A plain, honest steel blade from the Tidewell forge. Good reach and a solid bite."), TEXT("Sword"), 80);
				D.BladeLength = 13; D.ReachScale = 1.f; D.SwingTimeScale = 1.f;
			}
			{
				FCMItemDef& D = Add(TEXT("CrystalBlade"), NSLOCTEXT("CM", "ItemBlade", "Crystal Blade"), ECMEquipSlot::Weapon, 4, 0,
					NSLOCTEXT("CM", "ItemBladeD", "A steel blade with a vein of living crystal. It hums when it stores a memory."), TEXT("Sword"), 0);
				D.BladeLength = 15; D.ReachScale = 1.08f; D.bCrystalFuller = true;
			}
			// --- Armor ---
			Add(TEXT("TravelersTunic"), NSLOCTEXT("CM", "ItemTunic", "Traveler's Tunic"), ECMEquipSlot::Armor, 0, 1,
				NSLOCTEXT("CM", "ItemTunicD", "Rose linen with a leather strap across the chest. Light and warm."), TEXT("Tunic"), 0);
			Add(TEXT("LeatherArmor"), NSLOCTEXT("CM", "ItemLeather", "Leather Armor"), ECMEquipSlot::Armor, 0, 3,
				NSLOCTEXT("CM", "ItemLeatherD", "A boiled-leather vest worn over the tunic. Turns aside teeth and thorns."), TEXT("Vest"), 90).Look = 1;
			// --- Shields ---
			{
				FCMItemDef& D = Add(TEXT("WoodenShield"), NSLOCTEXT("CM", "ItemWoodShield", "Wooden Shield"), ECMEquipSlot::Shield, 0, 1,
					NSLOCTEXT("CM", "ItemWoodShieldD", "Round planks in a studded iron rim. Raise it to take only a third of a blow from the front."), TEXT("Shield"), 40);
				D.BlockPct = 0.67f;
			}
			{
				FCMItemDef& D = Add(TEXT("DriftwoodBuckler"), NSLOCTEXT("CM", "ItemBuckler", "Driftwood Buckler"), ECMEquipSlot::Shield, 0, 1,
					NSLOCTEXT("CM", "ItemBucklerD", "A small round shield of sea-worn wood with a crystal stud."), TEXT("Shield"), 0);
				D.BlockPct = 0.67f; D.Look = 2;
			}
			{
				FCMItemDef& D = Add(TEXT("IronShield"), NSLOCTEXT("CM", "ItemIronShield", "Steel Shield"), ECMEquipSlot::Shield, 0, 2,
					NSLOCTEXT("CM", "ItemIronShieldD", "A polished steel kite shield. Raised, it stops four fifths of a frontal blow."), TEXT("Shield"), 150);
				D.BlockPct = 0.8f; D.Look = 1;
			}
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
		case ECMEquipSlot::Weapon: return TEXT("Dagger");
		case ECMEquipSlot::Armor: return TEXT("TravelersTunic");
		default: return NAME_None;
		}
	}

	TArray<FName> ShopStock(FName Shop)
	{
		if (Shop == TEXT("Weapon")) { return { TEXT("WoodenShield"), TEXT("ShortSword"), TEXT("LeatherArmor"), TEXT("IronShield") }; }
		return { TEXT("Potion"), TEXT("Herb"), TEXT("Arrows"), TEXT("Lantern"), TEXT("Bone"), TEXT("PuppyFood") };
	}

	FString StatLine(const FCMItemDef& Def)
	{
		switch (Def.Slot)
		{
		case ECMEquipSlot::Weapon: return FString::Printf(TEXT("+%d Attack"), Def.Attack);
		case ECMEquipSlot::Shield: return FString::Printf(TEXT("+%d Defense, blocks %d%%"), Def.Defense, FMath::RoundToInt(Def.BlockPct * 100.f));
		default: return FString::Printf(TEXT("+%d Defense"), Def.Defense);
		}
	}

	FString StatBonus(const FCMItemDef& Def)
	{
		return FString::Printf(TEXT("+%d"), Def.Slot == ECMEquipSlot::Weapon ? Def.Attack : Def.Defense);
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
