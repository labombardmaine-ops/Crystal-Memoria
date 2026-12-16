#pragma once

#include "CoreMinimal.h"

/**
 * Palette indices shared by terrain, props and characters.
 * Index 0 is always empty space. Colors are authored in sRGB.
 */
namespace CMPal
{
	enum : uint8
	{
		Empty = 0,
		// Grass
		Grass0, Grass1, Grass2, Grass3, GrassDark0, GrassDark1, GrassDark2, GrassTip,
		// Ground
		Dirt0, Dirt1, Sand0, Sand1, Sand2, Path0, Path1, Pebble,
		// Rock (striped cliffs)
		Rock0, Rock1, Rock2, Rock3, RockDark, Stone0, Stone1, Stone2,
		// Water
		Water0, Water1, WaterDeep, Foam, RiverBed,
		// Wood
		Wood0, Wood1, WoodDark, Rope,
		// Foliage
		Pine0, Pine1, Pine2, Trunk,
		// Flowers
		FlowerPink, FlowerWhite, FlowerYellow, FlowerBlue,
		// Characters
		Skin, SkinShade, Tunic, 
		Leather, LeatherDark, Steel, SteelShade, Crystal, CrystalGlow, Eye, EyeWhite,
		// Enemies
		CapBlue, CapBlueDark, CapSpot, Stalk, BeetleShell, BeetleShellDark, BeetleBelly,
		CrabRed, CrabRedDark, CrabClaw, Horn, Moss0, Moss1, Shell, 
		
		// Pickups and effects
		Gold, GoldDark, Heart, HeartDark, Slash, SlashCore, Black,
		// Town: buildings, plaza, boats
		Plaster0, Plaster1, RoofRed0, RoofRed1, RoofTeal0, RoofTeal1, RoofSlate0, RoofSlate1,
		WindowGlass, PlazaA, PlazaB, Grout, HullRed, Sail,
		// Villagers
		SkinTan, HairWhite, HairBrown, HairBlack, HairBlonde, HairAuburn,
		ClothBlue, ClothGreen, ClothRed, ClothYellow, ClothPurple, ClothBrown, Apron, ApronGreen,
		// Projectiles and potions
		FireRed, FireOrange, FireYellow, FireCore, Feather, PotionRed, PotionRedDark, PotionGlass, Cork,
		// Giant Crystal Snapper
		SnapSkin, SnapSkinLight, SnapSkinDark, SnapOutline, Ivory, MouthRed, Plastron, SnapBelly,
		SnapCrystal, SnapCrystalLight, CrackDark,
		// Tuskboar
		BoarFur, BoarFurLight, BoarFurDark, BoarMane, BoarPink, BoarNostril, StarYellow, WoodChip,
		// Hero (rose tunic, magenta cape)
		HeroPink, HeroPinkShade, HeroTrim, HeroPants, HeroPantsDark, 
		HeroHair, HeroHairDark, HeroEye, HeroBoot, HeroBootLight, HeroShieldFace,
		// Water and banks (v0.4)
		WaterShallow, WaterMid, WaterAbyss, BedSand, BedMoss, Reed, ReedDark, Cattail, LilyPad, LilyPadDark,
		LilyFlower, LilyFlowerCore, Vine, VineDark, Fall0, Fall1,
		// World dressing (v0.4)
		Leaf0, Leaf1, Leaf2, LeafDark, BarkLight, Fern0, Fern1, Berry, RuinStone0, RuinStone1, RuinMoss,
		Toad0, Toad1, ToadBelly, ToadTongue, ChestWood, ChestWoodDark, ChestBand,
		// Interiors and shops (v0.5)
		Clay, ClayDark, Bread, Linen, RugRed, RugBlue, RugCream, RugGold, PotionBlue, PotionGreen, Iron,
		BookRed, BookBlue, BookGreen, Soup, Cheese, Apple, Painting0, Painting1,
		// Slime, spores, cut grass (v0.5)
		Slime0, Slime1, SlimeCore, SlimeCoreDark, SlimeEye, SlimeShine, Spore0, Spore1, GrassStub,
		// v0.6: plaza, cliffs, animals, gear, sky (the palette holds 255 colors, voxel models add theirs)
		Marble, MarbleShade, InlayBlue, Canyon0, Canyon1, Canyon2, CanyonCap0, CanyonCap1, CanyonCrack,
		Cliff0, Cliff1, Cliff2, CliffCrack, CatOrange, CatGrey, DogBrown, Fish0, Bronze, Mithril, MithrilShade,
		CloudWhite, CloudShade, Mountain0, Mountain1, StatueStone,
		Count
	};

	/** sRGB colors for every palette index. */
	CRYSTALMEMORIA_API const TArray<FColor>& Colors();

	/** Linear colors (what the vertex color material expects). */
	CRYSTALMEMORIA_API const TArray<FLinearColor>& LinearColors();

	/**
	 * Palette index for an extra color (voxelized models bring their own colors). Reuses an
	 * identical entry; appends otherwise, up to 255 entries, then falls back to the nearest one.
	 */
	CRYSTALMEMORIA_API uint8 AddColor(const FColor& C);

	/**
	 * v0.8.0 voxel look: how a palette color's surface behaves in M_Voxel. All zero is the old
	 * matte look, so colors not listed here (and voxel model colors) render as before.
	 *   Shine: 0 matte (roughness 0.85) .. 1 glossy (roughness 0.1)
	 *   Metal: 0 .. 1 metallic
	 *   Glow:  > 0 glows in its own color, always; < 0 glows warm lamp light at night only
	 */
	struct FSurface { float Shine = 0.f, Metal = 0.f, Glow = 0.f; };
	CRYSTALMEMORIA_API const FSurface& Surface(uint8 Index);
}

/** Dense 3D voxel volume of palette indices. */
struct CRYSTALMEMORIA_API FCMVoxelGrid
{
	int32 SX = 0, SY = 0, SZ = 0;
	TArray<uint8> Data;

	FCMVoxelGrid() = default;
	FCMVoxelGrid(int32 InX, int32 InY, int32 InZ) { Init(InX, InY, InZ); }

	void Init(int32 InX, int32 InY, int32 InZ)
	{
		SX = InX; SY = InY; SZ = InZ;
		Data.SetNumZeroed(SX * SY * SZ);
	}

	FORCEINLINE bool InBounds(int32 X, int32 Y, int32 Z) const
	{
		return X >= 0 && Y >= 0 && Z >= 0 && X < SX && Y < SY && Z < SZ;
	}
	FORCEINLINE uint8 Get(int32 X, int32 Y, int32 Z) const
	{
		return InBounds(X, Y, Z) ? Data[(Z * SY + Y) * SX + X] : 0;
	}
	FORCEINLINE void Set(int32 X, int32 Y, int32 Z, uint8 V)
	{
		if (InBounds(X, Y, Z)) { Data[(Z * SY + Y) * SX + X] = V; }
	}

	/** Fills an inclusive box. */
	void Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V);
	/** Fills a box only where the volume is currently empty. */
	void BoxIfEmpty(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V);
	/** Fills a solid ellipsoid. */
	void Ellipsoid(float CX, float CY, float CZ, float RX, float RY, float RZ, uint8 V);
	/** Mirrors the +Y half onto the -Y half (for symmetric character parts built on one side). */
	bool IsEmpty() const;
};

/** Mesh buffers produced by the mesher. */
struct CRYSTALMEMORIA_API FCMMeshData
{
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	/**
	 * v0.8.0 voxel look, one entry per vertex (all four corners of a quad alike):
	 *   UV1 = the quad's size in voxels (W, H); UVs runs 0..W, 0..H across it
	 *   UV2 = (edge bits, glow): bit 0 the quad's -U side is an outer cube edge, 1 +U, 2 -V, 3 +V
	 *   UV3 = (shine, metal), see CMPal::FSurface
	 * Meshes built by hand may leave these short: PadExtras() fills them with zeros (the old look).
	 */
	TArray<FVector2D> UV1, UV2, UV3;

	void Reset()
	{
		Vertices.Reset(); Triangles.Reset(); Normals.Reset(); UVs.Reset(); Colors.Reset();
		UV1.Reset(); UV2.Reset(); UV3.Reset();
	}
	void PadExtras()
	{
		const int32 N = Vertices.Num();
		if (UV1.Num() < N) { UV1.AddZeroed(N - UV1.Num()); }
		if (UV2.Num() < N) { UV2.AddZeroed(N - UV2.Num()); }
		if (UV3.Num() < N) { UV3.AddZeroed(N - UV3.Num()); }
	}
	bool IsEmpty() const { return Triangles.Num() == 0; }
};

/** Small deterministic hash used for color variation. */
FORCEINLINE uint32 CMHash(int32 X, int32 Y, int32 Z = 0, uint32 Seed = 0)
{
	uint32 H = (uint32)X * 374761393u + (uint32)Y * 668265263u + (uint32)Z * 2246822519u + Seed * 3266489917u;
	H = (H ^ (H >> 13)) * 1274126177u;
	return H ^ (H >> 16);
}
FORCEINLINE float CMHash01(int32 X, int32 Y, int32 Z = 0, uint32 Seed = 0)
{
	return (CMHash(X, Y, Z, Seed) & 0xFFFF) / 65535.f;
}
