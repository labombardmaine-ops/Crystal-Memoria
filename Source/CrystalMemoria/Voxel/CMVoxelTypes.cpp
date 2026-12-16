#include "Voxel/CMVoxelTypes.h"

namespace CMPal
{
	const TArray<FColor>& Colors()
	{
		static TArray<FColor> Table = []()
		{
			TArray<FColor> C;
			C.SetNum(Count);
			auto S = [&C](uint8 I, uint8 R, uint8 G, uint8 B) { C[I] = FColor(R, G, B, 255); };
			S(Empty, 0, 0, 0);
			S(Grass0, 92, 168, 52);   S(Grass1, 104, 182, 58);  S(Grass2, 80, 150, 46);   S(Grass3, 118, 190, 66);
			S(GrassDark0, 46, 112, 36); S(GrassDark1, 58, 130, 40); S(GrassDark2, 38, 96, 32); S(GrassTip, 132, 196, 70);
			S(Dirt0, 128, 86, 52);    S(Dirt1, 112, 74, 44);    S(Sand0, 226, 196, 128);  S(Sand1, 214, 182, 112);
			S(Sand2, 236, 210, 146);  S(Path0, 196, 156, 98);   S(Path1, 182, 142, 88);   S(Pebble, 168, 164, 156);
			S(Rock0, 150, 72, 50);    S(Rock1, 214, 170, 120);  S(Rock2, 124, 58, 42);    S(Rock3, 186, 120, 80);
			S(RockDark, 72, 38, 30);  S(Stone0, 136, 136, 130); S(Stone1, 112, 112, 108); S(Stone2, 158, 156, 148);
			S(Water0, 64, 156, 200);  S(Water1, 84, 176, 214);  S(WaterDeep, 40, 112, 168); S(Foam, 236, 246, 250);
			S(RiverBed, 150, 134, 96);
			S(Wood0, 150, 104, 62);   S(Wood1, 132, 90, 52);    S(WoodDark, 92, 60, 36);  S(Rope, 196, 170, 120);
			S(Pine0, 38, 104, 52);    S(Pine1, 48, 124, 60);    S(Pine2, 30, 86, 44);     S(Trunk, 96, 62, 40);
			S(FlowerPink, 240, 130, 170); S(FlowerWhite, 248, 248, 240); S(FlowerYellow, 250, 214, 80); S(FlowerBlue, 120, 150, 240);
			S(Skin, 240, 196, 156);   S(SkinShade, 214, 162, 124);
			S(Tunic, 236, 226, 200);  S(Leather, 128, 84, 50);  S(LeatherDark, 92, 58, 34);
			S(Steel, 196, 204, 214);  S(SteelShade, 140, 148, 162);
			S(Crystal, 140, 232, 255); S(CrystalGlow, 210, 250, 255);
			S(Eye, 30, 34, 48);       S(EyeWhite, 250, 250, 250);
			S(CapBlue, 54, 86, 200);  S(CapBlueDark, 36, 58, 150); S(CapSpot, 200, 220, 255); S(Stalk, 236, 228, 210);
			S(BeetleShell, 92, 120, 48); S(BeetleShellDark, 62, 84, 34); S(BeetleBelly, 168, 140, 80);
			S(CrabRed, 210, 92, 60);  S(CrabRedDark, 160, 62, 42); S(CrabClaw, 236, 140, 96);
			S(Horn, 236, 220, 190);
			S(Moss0, 82, 132, 58);    S(Moss1, 64, 108, 46);    S(Shell, 120, 104, 76);   S(SnapSkin, 74, 90, 76);  S(SnapSkinLight, 108, 126, 106); S(SnapSkinDark, 50, 62, 54); S(SnapOutline, 32, 40, 36);
			S(Ivory, 236, 226, 196);  S(MouthRed, 112, 40, 36); S(Plastron, 196, 172, 128); S(SnapBelly, 150, 162, 140);
			S(SnapCrystal, 127, 224, 255); S(SnapCrystalLight, 210, 248, 255); S(CrackDark, 34, 28, 26);
			S(BoarFur, 132, 66, 38); S(BoarFurLight, 164, 92, 54); S(BoarFurDark, 88, 44, 28); S(BoarMane, 56, 34, 24);
			S(BoarPink, 226, 146, 146); S(BoarNostril, 70, 30, 34); S(StarYellow, 255, 224, 70); S(WoodChip, 226, 196, 140);
			S(HeroPink, 222, 66, 138); S(HeroPinkShade, 176, 46, 108); S(HeroTrim, 182, 146, 222); S(HeroPants, 96, 64, 150); S(HeroPantsDark, 70, 46, 116);
			S(HeroHair, 140, 84, 48); S(HeroHairDark, 98, 58, 34);
			S(HeroEye, 120, 64, 170); S(HeroBoot, 126, 82, 46); S(HeroBootLight, 160, 108, 64); S(HeroShieldFace, 128, 60, 132);
			S(WaterShallow, 104, 200, 206); S(WaterMid, 58, 156, 196); S(WaterAbyss, 30, 92, 150); S(BedSand, 196, 178, 128); S(BedMoss, 96, 122, 84);
			S(Reed, 120, 168, 72); S(ReedDark, 82, 128, 52); S(Cattail, 116, 72, 40); S(LilyPad, 76, 156, 72); S(LilyPadDark, 52, 118, 56);
			S(LilyFlower, 246, 180, 210); S(LilyFlowerCore, 252, 222, 96); S(Vine, 70, 140, 60); S(VineDark, 46, 100, 46);
			S(Fall0, 200, 236, 248); S(Fall1, 150, 210, 236);
			S(Leaf0, 92, 176, 70); S(Leaf1, 118, 196, 82); S(Leaf2, 150, 212, 96); S(LeafDark, 62, 130, 56); S(BarkLight, 132, 98, 64);
			S(Fern0, 78, 150, 64); S(Fern1, 104, 172, 70); S(Berry, 210, 50, 70); S(RuinStone0, 172, 170, 160); S(RuinStone1, 140, 138, 132); S(RuinMoss, 104, 140, 80);
			S(Toad0, 108, 172, 80); S(Toad1, 78, 136, 62); S(ToadBelly, 226, 222, 160); S(ToadTongue, 230, 96, 120);
			S(ChestWood, 150, 96, 52); S(ChestWoodDark, 104, 64, 36); S(ChestBand, 230, 186, 70);
			S(Clay, 196, 110, 74); S(ClayDark, 150, 80, 56); S(Bread, 214, 160, 90); S(Linen, 238, 234, 222);
			S(RugRed, 170, 52, 58); S(RugBlue, 58, 86, 150); S(RugCream, 232, 214, 170); S(RugGold, 220, 168, 60);
			S(PotionBlue, 70, 130, 240); S(PotionGreen, 90, 200, 110); S(Iron, 70, 72, 80);
			S(BookRed, 160, 40, 48); S(BookBlue, 44, 70, 140); S(BookGreen, 50, 120, 70);
			S(Soup, 200, 120, 50); S(Cheese, 240, 200, 80); S(Apple, 220, 40, 40); S(Painting0, 96, 160, 220); S(Painting1, 120, 180, 90);
			S(Slime0, 64, 146, 228); S(Slime1, 104, 182, 240); S(SlimeCore, 40, 110, 210); S(SlimeCoreDark, 26, 78, 168);
			S(SlimeEye, 20, 34, 70); S(SlimeShine, 230, 250, 255); S(Spore0, 214, 230, 160); S(Spore1, 186, 210, 120); S(GrassStub, 104, 150, 60);
			S(Gold, 250, 200, 60);    S(GoldDark, 200, 150, 30); S(Heart, 236, 60, 80);    S(HeartDark, 180, 36, 56);
			S(Slash, 160, 240, 255);  S(SlashCore, 240, 255, 255); S(Black, 12, 10, 14);
			S(Plaster0, 236, 226, 204); S(Plaster1, 222, 210, 186);
			S(RoofRed0, 168, 74, 52); S(RoofRed1, 140, 58, 42);
			S(RoofTeal0, 58, 138, 134); S(RoofTeal1, 42, 112, 110);
			S(RoofSlate0, 96, 104, 128); S(RoofSlate1, 76, 82, 104);
			S(WindowGlass, 70, 112, 150); S(PlazaA, 168, 168, 162); S(PlazaB, 146, 146, 142); S(Grout, 118, 116, 110);
			S(HullRed, 176, 64, 54);  S(Sail, 240, 232, 212);
			S(SkinTan, 196, 140, 100); S(HairWhite, 232, 232, 226); S(HairBrown, 110, 70, 42); S(HairBlack, 40, 34, 36);
			S(HairBlonde, 232, 196, 110); S(HairAuburn, 160, 70, 40);
			S(ClothBlue, 64, 104, 180); S(ClothGreen, 76, 140, 76); S(ClothRed, 186, 60, 60); S(ClothYellow, 222, 184, 70);
			S(ClothPurple, 112, 72, 150); S(ClothBrown, 120, 86, 56); S(Apron, 156, 110, 70); S(ApronGreen, 96, 150, 96);
			S(FireRed, 220, 60, 30); S(FireOrange, 255, 140, 40); S(FireYellow, 255, 220, 90); S(FireCore, 255, 250, 210);
			S(Feather, 235, 235, 225); S(PotionRed, 225, 40, 70); S(PotionRedDark, 150, 20, 50); S(PotionGlass, 200, 235, 245); S(Cork, 170, 120, 70);
			S(Marble, 236, 232, 222); S(MarbleShade, 206, 200, 188); S(InlayBlue, 70, 150, 220);
			S(Canyon0, 150, 70, 48); S(Canyon1, 128, 58, 42); S(Canyon2, 106, 46, 36); S(CanyonCap0, 226, 196, 150); S(CanyonCap1, 204, 168, 120); S(CanyonCrack, 62, 28, 24);
			S(Cliff0, 132, 120, 104); S(Cliff1, 114, 104, 92); S(Cliff2, 150, 138, 120); S(CliffCrack, 46, 42, 40);
			S(CatOrange, 232, 146, 60); S(CatGrey, 128, 128, 136); S(DogBrown, 168, 112, 64); S(Fish0, 120, 160, 190);
			S(Bronze, 200, 132, 70); S(Mithril, 180, 220, 240); S(MithrilShade, 120, 170, 200);
			S(CloudWhite, 250, 252, 255); S(CloudShade, 214, 224, 240); S(Mountain0, 112, 96, 150); S(Mountain1, 88, 76, 126); S(StatueStone, 150, 156, 150);
			return C;
		}();
		return Table;
	}

	const TArray<FLinearColor>& LinearColors()
	{
		static TArray<FLinearColor> Table = []()
		{
			TArray<FLinearColor> L;
			for (const FColor& C : Colors()) { L.Add(FLinearColor::FromSRGBColor(C)); }
			return L;
		}();
		return Table;
	}

	uint8 AddColor(const FColor& C)
	{
		TArray<FColor>& Table = const_cast<TArray<FColor>&>(Colors());
		TArray<FLinearColor>& Lin = const_cast<TArray<FLinearColor>&>(LinearColors());
		int32 Best = 1, BestD = MAX_int32;
		for (int32 I = 1; I < Table.Num(); ++I)
		{
			const FColor& T = Table[I];
			const int32 D = FMath::Square(T.R - C.R) + FMath::Square(T.G - C.G) + FMath::Square(T.B - C.B);
			if (D == 0) return (uint8)I;
			if (D < BestD) { BestD = D; Best = I; }
		}
		if (Table.Num() >= 255) return (uint8)Best;
		Table.Add(FColor(C.R, C.G, C.B, 255));
		Lin.Add(FLinearColor::FromSRGBColor(Table.Last()));
		return (uint8)(Table.Num() - 1);
	}

	const FSurface& Surface(uint8 Index)
	{
		static const TArray<FSurface> Table = []()
		{
			TArray<FSurface> T;
			T.SetNum(256);
			auto S = [&T](std::initializer_list<uint8> Ids, float Shine, float Metal, float Glow)
			{
				for (uint8 I : Ids) { T[I].Shine = Shine; T[I].Metal = Metal; T[I].Glow = Glow; }
			};
			// Glowing: crystals, fire, the sword's slash, potions, mushroom spots, dizzy stars.
			S({ Crystal, SnapCrystal }, 0.85f, 0.f, 1.1f);
			S({ CrystalGlow, SnapCrystalLight }, 0.85f, 0.f, 1.8f);
			S({ FireRed }, 0.f, 0.f, 1.4f);
			S({ FireOrange }, 0.f, 0.f, 1.9f);
			S({ FireYellow }, 0.f, 0.f, 2.3f);
			S({ FireCore }, 0.f, 0.f, 2.8f);
			S({ Slash }, 0.f, 0.f, 1.5f);
			S({ SlashCore }, 0.f, 0.f, 2.4f);
			S({ StarYellow }, 0.f, 0.f, 1.4f);
			S({ PotionRed, PotionBlue, PotionGreen }, 0.7f, 0.f, 0.35f);
			S({ CapSpot }, 0.2f, 0.f, 0.3f);
			S({ SlimeShine }, 0.9f, 0.f, 0.4f);
			S({ Heart }, 0.5f, 0.f, 0.3f);
			// Windows glow with warm lamp light after dark.
			S({ WindowGlass }, 0.8f, 0.f, -1.4f);
			// Metals.
			S({ Steel, SteelShade }, 0.6f, 0.85f, 0.f);
			S({ Iron }, 0.4f, 0.6f, 0.f);
			S({ Gold, GoldDark, ChestBand }, 0.55f, 1.f, 0.f);
			S({ Bronze }, 0.5f, 0.9f, 0.f);
			S({ Mithril, MithrilShade }, 0.7f, 0.9f, 0.f);
			// Glossy and wet.
			S({ PotionGlass }, 0.85f, 0.f, 0.f);
			S({ PotionRedDark }, 0.7f, 0.f, 0.f);
			S({ Water0, Water1, WaterDeep, WaterShallow, WaterMid, WaterAbyss, Fall0, Fall1 }, 0.75f, 0.f, 0.f);
			S({ Foam }, 0.3f, 0.f, 0.f);
			S({ Slime0, Slime1, SlimeCore, SlimeCoreDark }, 0.7f, 0.f, 0.f);
			S({ Eye, HeroEye, SlimeEye }, 0.65f, 0.f, 0.f);
			S({ EyeWhite }, 0.4f, 0.f, 0.f);
			S({ Marble, MarbleShade, InlayBlue }, 0.45f, 0.f, 0.f);
			S({ BeetleShell, BeetleShellDark }, 0.5f, 0.f, 0.f);
			S({ Ivory, Horn, Shell }, 0.3f, 0.f, 0.f);
			S({ LilyPad, LilyPadDark, Toad0, Toad1 }, 0.35f, 0.f, 0.f);
			S({ ToadTongue, Apple, Berry, Fish0 }, 0.45f, 0.f, 0.f);
			S({ Soup }, 0.6f, 0.f, 0.f);
			S({ RoofSlate0, RoofSlate1, HeroShieldFace, Black }, 0.25f, 0.f, 0.f);
			S({ Leather, LeatherDark, HeroBoot, HeroBootLight }, 0.2f, 0.f, 0.f);
			S({ Pebble, Cheese }, 0.15f, 0.f, 0.f);
			return T;
		}();
		return Table[Index];
	}
}

void FCMVoxelGrid::Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V)
{
	for (int32 Z = FMath::Min(Z0, Z1); Z <= FMath::Max(Z0, Z1); ++Z)
		for (int32 Y = FMath::Min(Y0, Y1); Y <= FMath::Max(Y0, Y1); ++Y)
			for (int32 X = FMath::Min(X0, X1); X <= FMath::Max(X0, X1); ++X)
				Set(X, Y, Z, V);
}

void FCMVoxelGrid::BoxIfEmpty(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V)
{
	for (int32 Z = FMath::Min(Z0, Z1); Z <= FMath::Max(Z0, Z1); ++Z)
		for (int32 Y = FMath::Min(Y0, Y1); Y <= FMath::Max(Y0, Y1); ++Y)
			for (int32 X = FMath::Min(X0, X1); X <= FMath::Max(X0, X1); ++X)
				if (Get(X, Y, Z) == 0) { Set(X, Y, Z, V); }
}

void FCMVoxelGrid::Ellipsoid(float CX, float CY, float CZ, float RX, float RY, float RZ, uint8 V)
{
	for (int32 Z = FMath::FloorToInt(CZ - RZ); Z <= FMath::CeilToInt(CZ + RZ); ++Z)
		for (int32 Y = FMath::FloorToInt(CY - RY); Y <= FMath::CeilToInt(CY + RY); ++Y)
			for (int32 X = FMath::FloorToInt(CX - RX); X <= FMath::CeilToInt(CX + RX); ++X)
			{
				const float DX = (X + 0.5f - CX) / RX, DY = (Y + 0.5f - CY) / RY, DZ = (Z + 0.5f - CZ) / RZ;
				if (DX * DX + DY * DY + DZ * DZ <= 1.f) { Set(X, Y, Z, V); }
			}
}

bool FCMVoxelGrid::IsEmpty() const
{
	for (uint8 V : Data) { if (V) return false; }
	return true;
}
