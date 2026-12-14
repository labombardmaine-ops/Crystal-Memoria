#include "World/CMTownProps.h"

// Helpers live in an unnamed namespace inside CMTownProps, so unity builds cannot mix them up
// with other files' helpers of the same name.
namespace CMTownProps { namespace
{
	constexpr int32 PropTileVoxels = 8; // voxels per tile

	/** A grid addressed in world voxels (the chunk's own grids are offset by OX, OY). */
	struct FPW
	{
		FCMVoxelGrid& G; int32 OX, OY;
		void Set(int32 X, int32 Y, int32 Z, uint8 V) const { G.Set(X - OX, Y - OY, Z, V); }
		uint8 Get(int32 X, int32 Y, int32 Z) const { return G.Get(X - OX, Y - OY, Z); }
		void Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V) const
		{
			// Clamp to the grid first: props are far bigger than the part inside one chunk.
			const int32 A = FMath::Max(X0, OX), B = FMath::Min(X1, OX + G.SX - 1);
			const int32 C = FMath::Max(Y0, OY), D = FMath::Min(Y1, OY + G.SY - 1);
			const int32 E = FMath::Max(Z0, 0), F = FMath::Min(Z1, G.SZ - 1);
			for (int32 Z = E; Z <= F; ++Z) for (int32 Y = C; Y <= D; ++Y) for (int32 X = A; X <= B; ++X) { G.Set(X - OX, Y - OY, Z, V); }
		}
		bool Touches(int32 X0, int32 Y0, int32 X1, int32 Y1) const { return X1 >= OX && Y1 >= OY && X0 < OX + G.SX && Y0 < OY + G.SY; }
	};

	uint8 StoneAt(int32 X, int32 Y, int32 Z, uint32 Seed)
	{
		// Coursed stone: rows of blocks three voxels high, joints staggered, a little color noise.
		const int32 Course = Z / 3;
		if (Z % 3 == 2) return CMPal::Grout;
		const float R = CMHash01((X + Y + Course * 3) / 5, Course, 0, Seed);
		return R < 0.35f ? CMPal::Stone0 : R < 0.75f ? CMPal::Stone1 : R < 0.92f ? CMPal::Stone2 : CMPal::RuinStone0;
	}

	uint8 PlankAt(int32 Along, int32 Z)
	{
		return Z % 4 == 3 ? CMPal::WoodDark : ((Along / 5 + Z / 4) % 2 ? CMPal::Wood0 : CMPal::Wood1);
	}

	/** A hip roof over [X0..X1] x [Y0..Y1] from Z, stepping in one voxel per voxel of height. */
	void HipRoof(const FPW& W, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z, uint8 A, uint8 B, int32 MaxRise = 99)
	{
		for (int32 K = 0; K < MaxRise && X0 + K <= X1 - K && Y0 + K <= Y1 - K; ++K)
		{
			for (int32 Y = Y0 + K; Y <= Y1 - K; ++Y)
				for (int32 X = X0 + K; X <= X1 - K; ++X)
				{
					const bool bEdge = X == X0 + K || X == X1 - K || Y == Y0 + K || Y == Y1 - K;
					W.Set(X, Y, Z + K, bEdge ? ((X + Y + K) % 3 == 0 ? B : A) : B);
				}
		}
	}

	/** A gable roof along X: rises toward the middle Y, with shingle rows. */
	void GableRoofX(const FPW& W, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z, uint8 A, uint8 B)
	{
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const int32 Rise = (FMath::Min(2 * Y - 2 * Y0, 2 * Y1 - 2 * Y) + 1) / 3;
			for (int32 X = X0; X <= X1; ++X)
			{
				W.Set(X, Y, Z + Rise, (Y % 3 == 0) ? B : A);
				if (X == X0 || X == X1) { for (int32 K = 0; K < Rise; ++K) { W.Set(X, Y, Z + K, CMPal::WoodDark); } } // gable ends
			}
		}
	}

	void Barrel(const FPW& W, int32 X, int32 Y, int32 Z)
	{
		for (int32 K = 0; K <= 6; ++K)
			for (int32 J = 0; J < 4; ++J) for (int32 I = 0; I < 4; ++I)
			{
				if ((I == 0 || I == 3) && (J == 0 || J == 3)) continue;
				const bool bBand = K == 1 || K == 5;
				W.Set(X + I, Y + J, Z + K, bBand ? CMPal::Iron : (K == 6 ? CMPal::WoodDark : (((I + J) & 1) ? CMPal::Wood0 : CMPal::Wood1)));
			}
	}

	void Crate(const FPW& W, int32 X, int32 Y, int32 Z, int32 N)
	{
		for (int32 K = 0; K < N; ++K) for (int32 J = 0; J < N; ++J) for (int32 I = 0; I < N; ++I)
		{
			const int32 Edges = (I == 0 || I == N - 1) + (J == 0 || J == N - 1) + (K == 0 || K == N - 1);
			W.Set(X + I, Y + J, Z + K, Edges >= 2 ? CMPal::ChestWoodDark : CMPal::ChestWood);
		}
	}

	void Disc(const FPW& W, float CX, float CY, int32 Z, float R, uint8 V)
	{
		for (int32 Y = FMath::FloorToInt(CY - R); Y <= FMath::CeilToInt(CY + R); ++Y)
			for (int32 X = FMath::FloorToInt(CX - R); X <= FMath::CeilToInt(CX + R); ++X)
			{
				if (FMath::Square(X + 0.5f - CX) + FMath::Square(Y + 0.5f - CY) <= R * R) { W.Set(X, Y, Z, V); }
			}
	}

	// ------------------------------------------------------------------------------------------
	// Buildings that stand as scenery (no interior).

	void BuildManor(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, bool bDome)
	{
		// The house sits back from the footprint so the front steps and columns fit before it.
		const int32 BX0 = X0 + 4, BX1 = X1 - 4, BY0 = Y0 + 6, BY1 = Y1 - 10;
		const int32 WallH = 30, CXm = (X0 + X1) / 2;
		for (int32 Y = BY0; Y <= BY1; ++Y)
			for (int32 X = BX0; X <= BX1; ++X)
			{
				const bool bWallX = X == BX0 || X == BX0 + 1 || X == BX1 || X == BX1 - 1;
				const bool bWallY = Y == BY0 || Y == BY0 + 1 || Y == BY1 || Y == BY1 - 1;
				if (!bWallX && !bWallY) { S.Set(X, Y, Z0, CMPal::Stone2); continue; }
				for (int32 Z = 0; Z < WallH; ++Z)
				{
					uint8 V;
					const bool bCorner = bWallX && bWallY;
					if (Z < 4) V = StoneAt(X, Y, Z, 401);                                  // plinth
					else if (bCorner || (bWallY && ((X - BX0) % 26 < 2))) V = (Z / 2) % 2 ? CMPal::Stone2 : CMPal::Stone1; // quoins and pilasters
					else if (Z == 15 || Z >= WallH - 2) V = CMPal::Stone2;                // string course and cornice
					else V = CMHash01(X, Y, Z, 403) < 0.5f ? CMPal::Plaster0 : CMPal::Plaster1;
					S.Set(X, Y, Z0 + Z, V);
				}
			}
		// Windows on the south and the sides: two rows, framed, with sills.
		auto Window = [&](int32 X, int32 Y, int32 Z, bool bAlongX)
		{
			for (int32 K = 0; K < 7; ++K)
				for (int32 I = 0; I < 4; ++I)
				{
					const int32 WX = bAlongX ? X + I : X, WY = bAlongX ? Y : Y + I;
					const bool bFrame = K == 0 || K == 6 || I == 0 || I == 3;
					S.Set(WX, WY, Z + K, bFrame ? CMPal::WoodDark : (K == 3 ? CMPal::WoodDark : CMPal::WindowGlass));
				}
		};
		for (int32 X = BX0 + 6; X + 4 < BX1 - 4; X += 13)
		{
			if (FMath::Abs(X + 2 - CXm) < 9) continue; // the door
			Window(X, BY1, Z0 + 6, true);
			Window(X, BY1, Z0 + 18, true);
		}
		Window(CXm - 2, BY1, Z0 + 18, true);
		for (int32 Y = BY0 + 8; Y + 4 < BY1 - 4; Y += 14) { Window(BX0, Y, Z0 + 8, false); Window(BX1, Y, Z0 + 8, false); }
		// The front door: tall double doors, banded, shut. Columns and a pediment frame it.
		for (int32 K = 0; K < 15; ++K)
			for (int32 I = -4; I <= 3; ++I)
			{
				const bool bBand = K == 3 || K == 10;
				S.Set(CXm + I, BY1, Z0 + K, (I == 0 || I == -1) ? CMPal::WoodDark : bBand ? CMPal::ChestBand : CMPal::ChestWoodDark);
				S.Set(CXm + I, BY1 - 1, Z0 + K, CMPal::ChestWoodDark);
			}
		S.Set(CXm + 1, BY1 + 1, Z0 + 7, CMPal::Gold); S.Set(CXm - 2, BY1 + 1, Z0 + 7, CMPal::Gold);
		for (const int32 Off : { -9, -8, 7, 8 })
			for (int32 Z = 2; Z < 22; ++Z)
			{
				S.Set(CXm + Off, BY1 + 5, Z0 + Z, Z % 9 == 0 ? CMPal::MarbleShade : CMPal::Marble);
				S.Set(CXm + Off, BY1 + 6, Z0 + Z, CMPal::Marble);
			}
		// The portico roof with a pediment.
		for (int32 Y = BY1; Y <= BY1 + 7; ++Y)
			for (int32 X = CXm - 11; X <= CXm + 10; ++X)
			{
				S.Set(X, Y, Z0 + 22, CMPal::Marble);
				const int32 Rise = (11 - FMath::Abs(2 * X + 1 - 2 * CXm) / 2) / 2;
				for (int32 K = 0; K <= Rise; ++K) { S.Set(X, BY1 + 7, Z0 + 23 + K, K == Rise ? CMPal::RoofSlate1 : CMPal::MarbleShade); }
				S.Set(X, Y, Z0 + 23 + Rise, Y % 2 ? CMPal::RoofSlate0 : CMPal::RoofSlate1);
			}
		// Steps up to the door.
		for (int32 St = 0; St < 3; ++St) { S.Box(CXm - 10, BY1 + 1, Z0 + St - 1, CXm + 9, BY1 + 9 - St * 2, Z0 + St - 1, CMPal::Stone2); }
		// The roof: slate, hipped.
		HipRoof(S, BX0 - 2, BY0 - 2, BX1 + 2, BY1 + 2, Z0 + WallH, CMPal::RoofSlate0, CMPal::RoofSlate1, 14);
		// Chimneys.
		for (const int32 CX : { BX0 + 12, BX1 - 14 }) { S.Box(CX, BY0 + 10, Z0 + WallH, CX + 3, BY0 + 13, Z0 + WallH + 18, CMPal::Stone1); S.Box(CX - 1, BY0 + 9, Z0 + WallH + 19, CX + 4, BY0 + 14, Z0 + WallH + 19, CMPal::Stone2); }
		if (bDome)
		{
			// An observatory dome on a drum: marble ribs over blue panels, a gold finial.
			const float DX = CXm, DY = (BY0 + BY1) / 2.f, R = 13.f;
			const int32 DrumZ = Z0 + WallH + 10;
			for (int32 Z = Z0 + WallH; Z < DrumZ; ++Z) { Disc(S, DX, DY, Z, R + 1.f, Z == DrumZ - 1 ? CMPal::Stone2 : CMPal::Marble); }
			for (int32 K = 0; K <= 13; ++K)
			{
				const float RR = R * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square(K / 13.5f)));
				for (int32 Y = FMath::FloorToInt(DY - RR); Y <= FMath::CeilToInt(DY + RR); ++Y)
					for (int32 X = FMath::FloorToInt(DX - RR); X <= FMath::CeilToInt(DX + RR); ++X)
					{
						const float D2 = FMath::Square(X + 0.5f - DX) + FMath::Square(Y + 0.5f - DY);
						if (D2 > RR * RR) continue;
						const float Ang = FMath::Atan2(Y + 0.5f - DY, X + 0.5f - DX);
						const bool bRib = FMath::Frac(Ang / (2.f * PI) * 8.f + 0.5f) < 0.18f;
						S.Set(X, Y, DrumZ + K, bRib ? CMPal::Marble : (K % 4 == 3 ? CMPal::InlayBlue : CMPal::RugBlue));
					}
			}
			for (int32 K = 0; K < 5; ++K) { S.Set(int32(DX), int32(DY), DrumZ + 14 + K, CMPal::Gold); }
		}
	}

	void BuildWatchtower(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		const float CX = (X0 + X1 + 1) / 2.f, CY = (Y0 + Y1 + 1) / 2.f;
		const float R = 14.f;
		const int32 ShaftH = 46;
		for (int32 Z = 0; Z < ShaftH; ++Z)
		{
			const float RR = R + (Z < 4 ? 2.f : 0.f) - Z * 0.03f;
			for (int32 Y = FMath::FloorToInt(CY - RR); Y <= FMath::CeilToInt(CY + RR); ++Y)
				for (int32 X = FMath::FloorToInt(CX - RR); X <= FMath::CeilToInt(CX + RR); ++X)
				{
					const float D = FMath::Sqrt(FMath::Square(X + 0.5f - CX) + FMath::Square(Y + 0.5f - CY));
					if (D > RR || D < RR - 3.f) continue;
					uint8 V = StoneAt(X * 2, Y * 2, Z, 409);
					const bool bSouth = Y > CY + 6.f;
					if (bSouth && FMath::Abs(X + 0.5f - CX) < 3.5f && Z < 14) V = (Z < 13 && FMath::Abs(X + 0.5f - CX) < 2.5f) ? CMPal::ChestWoodDark : CMPal::Stone2; // the locked door
					if (Z >= 22 && Z <= 28 && (Z % 24 < 6) && FMath::Abs(X + 0.5f - CX) < 1.f) V = CMPal::Black; // arrow slit (south and north)
					if (Z >= 30 && Z <= 36 && FMath::Abs(Y + 0.5f - CY) < 1.f) V = CMPal::Black;                  // (east and west)
					S.Set(X, Y, Z0 + Z, V);
				}
		}
		S.Set(int32(CX + 1.5f), int32(CY + R + 0.5f), Z0 + 6, CMPal::Iron); // a lock on the door
		// The corbelled top: a wider platform ring with merlons.
		for (int32 K = 0; K < 4; ++K) { Disc(S, CX, CY, Z0 + ShaftH + K, R + 1.f + K * 0.6f, K == 3 ? CMPal::Stone2 : CMPal::Stone1); }
		const float TR = R + 2.6f;
		for (int32 Y = FMath::FloorToInt(CY - TR); Y <= FMath::CeilToInt(CY + TR); ++Y)
			for (int32 X = FMath::FloorToInt(CX - TR); X <= FMath::CeilToInt(CX + TR); ++X)
			{
				const float D = FMath::Sqrt(FMath::Square(X + 0.5f - CX) + FMath::Square(Y + 0.5f - CY));
				if (D > TR || D < TR - 2.f) continue;
				const float Ang = FMath::Atan2(Y + 0.5f - CY, X + 0.5f - CX);
				const bool bMerlon = FMath::Frac(Ang / (2.f * PI) * 12.f) < 0.5f;
				S.Box(X, Y, Z0 + ShaftH + 4, X, Y, Z0 + ShaftH + (bMerlon ? 8 : 5), CMPal::Stone1);
			}
		// Four posts and a conical red roof over the lookout.
		for (const FVector2D& Off : { FVector2D(-8, -8), FVector2D(7, -8), FVector2D(-8, 7), FVector2D(7, 7) }) { S.Box(int32(CX + Off.X), int32(CY + Off.Y), Z0 + ShaftH + 4, int32(CX + Off.X), int32(CY + Off.Y), Z0 + ShaftH + 13, CMPal::WoodDark); }
		for (int32 K = 0; K < 16; ++K) { Disc(S, CX, CY, Z0 + ShaftH + 14 + K, (R + 3.f) * (1.f - K / 16.f) + 0.6f, (K % 3 == 2) ? CMPal::RoofRed1 : CMPal::RoofRed0); }
		// A pennant on the spire.
		const int32 TopZ = Z0 + ShaftH + 30;
		for (int32 K = 0; K < 8; ++K) { S.Set(int32(CX), int32(CY), TopZ + K, CMPal::WoodDark); }
		for (int32 I = 1; I <= 6; ++I) for (int32 K = 4; K < 8 - I / 3; ++K) { S.Set(int32(CX) + I, int32(CY), TopZ + K, CMPal::ClothBlue); }
	}

	void BuildStable(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		const int32 WallH = 18;
		// Back and side walls of planks; the south side is open between posts, with stall doors.
		for (int32 Y = Y0 + 1; Y <= Y1 - 1; ++Y)
			for (int32 X = X0 + 1; X <= X1 - 1; ++X)
			{
				const bool bBack = Y <= Y0 + 2, bSide = X <= X0 + 2 || X >= X1 - 2, bFront = Y >= Y1 - 2;
				if (bBack || bSide)
				{
					for (int32 Z = 0; Z < WallH; ++Z) { S.Set(X, Y, Z0 + Z, (bSide && bBack) ? CMPal::WoodDark : PlankAt(bBack ? X : Y, Z)); }
				}
				else if (bFront)
				{
					const bool bPost = (X - X0) % 12 == 0;
					if (bPost) { S.Box(X, Y, Z0, X, Y, Z0 + WallH - 1, CMPal::WoodDark); }
					else
					{
						// Half doors with a cross brace.
						const int32 U = (X - X0) % 12;
						for (int32 Z = 0; Z < 8; ++Z) { S.Set(X, Y, Z0 + Z, (U == Z + 2 || U == 10 - Z) ? CMPal::WoodDark : CMPal::Wood1); }
					}
					S.Set(X, Y, Z0 + WallH - 1, CMPal::WoodDark);
				}
				else
				{
					// Straw on the floor; stall partitions; hay piles at the back.
					S.Set(X, Y, Z0, CMHash01(X, Y, 0, 419) < 0.5f ? CMPal::Bread : CMPal::Apron);
					if ((X - X0) % 12 == 0) { S.Box(X, Y, Z0, X, Y, Z0 + 7, CMPal::Wood0); }
					else if (Y <= Y0 + 5 && CMHash01(X >> 1, Y >> 1, 1, 421) < 0.7f) { S.Box(X, Y, Z0, X, Y, Z0 + 3 + (CMHash(X, Y, 2, 423) % 3), CMPal::Bread); }
				}
			}
		GableRoofX(S, X0, Y0 - 1, X1, Y1 + 2, Z0 + WallH, CMPal::Bread, CMPal::Apron);
		// A hay loft opening on the gable end, and a lantern hook.
		S.Box(X0, (Y0 + Y1) / 2 - 2, Z0 + WallH + 2, X0, (Y0 + Y1) / 2 + 1, Z0 + WallH + 5, CMPal::Black);
	}

	void BuildGateTower(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, bool bNorth)
	{
		// v0.8 pass 2: the south tower is a low bastion (no roof), so from the game camera, which
		// looks north, it no longer hides the gate arch and the tunnel mouth behind it.
		const int32 H = bNorth ? 38 : 13;
		S.Box(X0 + 1, Y0 + 1, Z0, X1 - 1, Y1 - 1, Z0 + 1, CMPal::Stone2);
		for (int32 Z = 0; Z < H; ++Z)
			for (int32 Y = Y0 + 1; Y <= Y1 - 1; ++Y)
				for (int32 X = X0 + 1; X <= X1 - 1; ++X)
				{
					const bool bShell = X <= X0 + 2 || X >= X1 - 2 || Y <= Y0 + 2 || Y >= Y1 - 2;
					if (!bShell) continue;
					uint8 V = StoneAt(X, Y, Z, 431);
					const bool bCorner = (X <= X0 + 2 || X >= X1 - 2) && (Y <= Y0 + 2 || Y >= Y1 - 2);
					if (bCorner && (Z / 3) % 2 == 0) V = CMPal::Stone2;
					// Arrow slits facing west (the town) and east (the road in).
					if ((X <= X0 + 1 || X >= X1 - 1) && FMath::Abs(Y * 2 + 1 - (Y0 + Y1 + 1)) <= 1 && Z >= 16 && Z <= 24) V = CMPal::Black;
					S.Set(X, Y, Z0 + Z, V);
				}
		// Corbels and crenellations.
		S.Box(X0, Y0, Z0 + H, X1, Y1, Z0 + H + 1, CMPal::Stone2);
		for (int32 Y = Y0; Y <= Y1; ++Y)
			for (int32 X = X0; X <= X1; ++X)
			{
				const bool bEdge = X == X0 || X == X1 || Y == Y0 || Y == Y1;
				if (bEdge && ((X + Y) / 3) % 2 == 0) { S.Box(X, Y, Z0 + H + 2, X, Y, Z0 + H + 4, CMPal::Stone1); }
			}
		if (!bNorth)
		{
			// Flagstones on the bastion's top, and a lantern post at its corner by the road.
			S.Box(X0 + 1, Y0 + 1, Z0 + H + 1, X1 - 1, Y1 - 1, Z0 + H + 1, CMPal::Stone0);
			return;
		}
		// A pyramid roof of slate on the inner part.
		HipRoof(S, X0 + 3, Y0 + 3, X1 - 3, Y1 - 3, Z0 + H + 2, CMPal::RoofSlate0, CMPal::RoofSlate1);
		// A town banner hanging on the west face (blue with a gold crystal).
		const int32 BY = bNorth ? Y1 - 8 : Y0 + 3;
		for (int32 Z = 18; Z < 32; ++Z)
			for (int32 I = 0; I < 6; ++I)
			{
				const bool bCrystal = FMath::Abs(I * 2 - 5) + FMath::Abs(Z * 2 - 51) <= 7;
				S.Set(X0, BY + I, Z0 + Z, Z == 31 ? CMPal::WoodDark : bCrystal ? CMPal::Gold : CMPal::ClothBlue);
			}
	}

	/**
	 * An arch across a north-south gap (the road runs west-east under it), one tile thick so the hero
	 * is out of sight under it only for a step. bGrand: the East Gate (crest, open gate leaves);
	 * else the small side gate in the town wall.
	 */
	void BuildGateArch(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, bool bGrand)
	{
		const int32 Top = bGrand ? 34 : 25, OpenBase = bGrand ? 24 : 19, Bump = bGrand ? 6 : 3;
		const int32 AX0 = (X0 + X1) / 2 - 4, AX1 = AX0 + 7;
		const float Span = float(Y1 - Y0 + 1);
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const float T = (Y + 0.5f - Y0) / Span;
			const int32 Open = OpenBase + FMath::RoundToInt(Bump * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square(2.f * T - 1.f))));
			for (int32 X = AX0; X <= AX1; ++X)
			{
				for (int32 Z = Open; Z < Top; ++Z)
				{
					const bool bVoussoir = Z < Open + 3;
					S.Set(X, Y, Z0 + Z, bVoussoir ? ((Y / 3) % 2 ? CMPal::Stone2 : CMPal::Stone1) : StoneAt(X, Y, Z, 433));
				}
				// The raised portcullis: its iron teeth just show under the arch.
				if (bGrand && X == (X0 + X1) / 2 && Y % 3 == 1) { S.Set(X, Y, Z0 + Open - 1, CMPal::Iron); S.Set(X, Y, Z0 + Open - 2, CMPal::Iron); }
				// Crenellated walkway on top.
				const bool bEdge = X == AX0 || X == AX1;
				S.Set(X, Y, Z0 + Top, CMPal::Stone2);
				if (bEdge && (Y / 3) % 2 == 0) { S.Box(X, Y, Z0 + Top + 1, X, Y, Z0 + Top + 3, CMPal::Stone1); }
			}
		}
		if (!bGrand) return;
		// A keystone with the town crest over the arch, both faces.
		const int32 MY = (Y0 + Y1) / 2;
		for (const int32 X : { AX0 - 1, AX1 + 1 })
			for (int32 Z = 27; Z < 33; ++Z) for (int32 Y = MY - 2; Y <= MY + 3; ++Y) { S.Set(X, Y, Z0 + Z, (FMath::Abs(Y * 2 - 2 * MY - 1) + FMath::Abs(Z * 2 - 59)) <= 5 ? CMPal::Crystal : CMPal::Stone2); }
		// Open gate leaves folded against the towers, on the town side.
		for (int32 Z = 0; Z < 20; ++Z)
			for (int32 I = 0; I < 8; ++I)
			{
				const uint8 V = (Z == 4 || Z == 15) ? CMPal::Iron : PlankAt(I, Z);
				S.Set(X0 + I, Y0, Z0 + Z, V);
				S.Set(X0 + I, Y1, Z0 + Z, V);
			}
	}

	// ------------------------------------------------------------------------------------------
	// Street furniture.

	void BuildWell(const FPW& S, int32 X0, int32 Y0, int32 Z0)
	{
		const float CX = X0 + 4.f, CY = Y0 + 4.f;
		for (int32 Z = 0; Z < 5; ++Z)
			for (int32 Y = Y0 - 2; Y <= Y0 + 10; ++Y)
				for (int32 X = X0 - 2; X <= X0 + 10; ++X)
				{
					const float D = FMath::Sqrt(FMath::Square(X + 0.5f - CX) + FMath::Square(Y + 0.5f - CY));
					if (D <= 5.2f && D >= 3.2f) { S.Set(X, Y, Z0 + Z, Z == 4 ? CMPal::Stone2 : StoneAt(X * 3, Y * 3, Z, 437)); }
					else if (D < 3.2f && Z == 2) { S.Set(X, Y, Z0 + Z, CMPal::WaterDeep); }
				}
		for (const int32 X : { X0 - 1, X0 + 8 }) { S.Box(X, Y0 + 3, Z0 + 4, X, Y0 + 4, Z0 + 15, CMPal::WoodDark); }
		S.Box(X0 - 1, Y0 + 4, Z0 + 12, X0 + 8, Y0 + 4, Z0 + 12, CMPal::Wood0); // the windlass
		for (int32 Z = Z0 + 6; Z < Z0 + 12; ++Z) { S.Set(X0 + 4, Y0 + 4, Z, CMPal::Rope); }
		S.Box(X0 + 3, Y0 + 3, Z0 + 5, X0 + 5, Y0 + 5, Z0 + 6, CMPal::Wood1); // bucket
		for (int32 Y = Y0 - 1; Y <= Y0 + 8; ++Y)
		{
			const int32 Rise = (FMath::Min(Y - (Y0 - 1), Y0 + 8 - Y) + 1) / 2;
			S.Box(X0 - 3, Y, Z0 + 16 + Rise, X0 + 10, Y, Z0 + 16 + Rise, (Y % 2) ? CMPal::RoofRed0 : CMPal::RoofRed1);
		}
	}

	void BuildTrough(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		const int32 A = X0 + 1, B = X1 - 1, C = Y0 + 2, D = Y1 - 2;
		for (int32 Y = C; Y <= D; ++Y)
			for (int32 X = A; X <= B; ++X)
			{
				const bool bRim = X == A || X == B || Y == C || Y == D;
				S.Box(X, Y, Z0, X, Y, Z0 + (bRim ? 3 : 1), bRim ? CMPal::WoodDark : CMPal::Wood1);
				if (!bRim) { S.Set(X, Y, Z0 + 2, CMPal::WaterShallow); }
			}
	}

	void BuildStall(const FPW& S, const FPW& D, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, bool bGreen, uint32 Seed)
	{
		// Counter across the front (south), posts at the corners, a striped awning sloping forward.
		for (int32 Y = Y1 - 5; Y <= Y1 - 2; ++Y)
			for (int32 X = X0 + 1; X <= X1 - 1; ++X)
			{
				for (int32 Z = 0; Z < 6; ++Z) { S.Set(X, Y, Z0 + Z, Z == 5 ? CMPal::Wood0 : PlankAt(X, Z + 1)); }
				// Goods on the counter.
				static const uint8 Goods[6] = { CMPal::Apple, CMPal::Bread, CMPal::Cheese, CMPal::PotionBlue, CMPal::Fish0, CMPal::Berry };
				if (CMHash01(X >> 1, Y, 0, Seed) < 0.55f) { S.Set(X, Y, Z0 + 6, Goods[CMHash(X >> 2, 0, 1, Seed) % 6]); }
			}
		for (const int32 X : { X0 + 1, X1 - 1 })
			for (const int32 Y : { Y0 + 2, Y1 - 1 }) { S.Box(X, Y, Z0, X, Y, Z0 + (Y == Y0 + 2 ? 19 : 16), CMPal::WoodDark); }
		const uint8 A = bGreen ? CMPal::ClothGreen : CMPal::ClothRed;
		for (int32 Y = Y0 + 1; Y <= Y1 + 2; ++Y)
		{
			const int32 Z = Z0 + 20 - (Y - Y0) / 4;
			for (int32 X = X0; X <= X1; ++X) { D.Set(X, Y, Z, ((X - X0) / 3) % 2 ? CMPal::Linen : A); }
			if (Y == Y1 + 2) { for (int32 X = X0; X <= X1; X += 2) { D.Set(X, Y, Z - 1, ((X - X0) / 3) % 2 ? CMPal::Linen : A); } } // scalloped edge
		}
		// A crate and a basket behind.
		Crate(S, X0 + 3, Y0 + 3, Z0, 4);
	}

	void BuildAwning(const FPW& D, int32 X0, int32 X1, int32 Y1, int32 Z0, uint8 A)
	{
		// From the wall top of the house front, sloping down over the street.
		for (int32 Y = Y1 + 1; Y <= Y1 + 7; ++Y)
		{
			const int32 Z = Z0 + 21 - (Y - Y1) / 2;
			for (int32 X = X0; X <= X1; ++X) { D.Set(X, Y, Z, ((X - X0) / 3) % 2 ? CMPal::Linen : A); }
			if (Y == Y1 + 7) { for (int32 X = X0; X <= X1; X += 2) { D.Set(X, Y, Z - 1, ((X - X0) / 3) % 2 ? CMPal::Linen : A); } }
		}
		for (const int32 X : { X0, X1 }) for (int32 Y = Y1 + 1; Y <= Y1 + 5; ++Y) { D.Set(X, Y, Z0 + 21 - (Y - Y1), CMPal::Iron); } // brackets
	}

	void BuildCrane(const FPW& S, const FPW& D, int32 X0, int32 Y0, int32 Z0)
	{
		// A wooden dock crane: a braced base, a tall post, a jib out over the water (south).
		S.Box(X0, Y0, Z0, X0 + 7, Y0 + 7, Z0 + 1, CMPal::WoodDark);
		S.Box(X0 + 3, Y0 + 3, Z0 + 2, X0 + 4, Y0 + 4, Z0 + 40, CMPal::WoodDark);
		for (int32 K = 0; K < 8; ++K) { S.Set(X0 + 3 - K / 3, Y0 + 3, Z0 + 2 + K, CMPal::Wood1); S.Set(X0 + 4 + K / 3, Y0 + 4, Z0 + 2 + K, CMPal::Wood1); }
		S.Box(X0 + 2, Y0 + 2, Z0 + 10, X0 + 5, Y0 + 5, Z0 + 12, CMPal::Wood0); // the winch drum
		for (int32 Y = Y0 + 1; Y <= Y0 + 28; ++Y) { D.Box(X0 + 3, Y, Z0 + 38, X0 + 4, Y, Z0 + 39, CMPal::Wood0); }
		for (int32 K = 0; K < 14; ++K) { D.Set(X0 + 3, Y0 + 4 + K, Z0 + 24 + K, CMPal::WoodDark); } // brace
		for (int32 Z = Z0 + 18; Z < Z0 + 38; ++Z) { D.Set(X0 + 3, Y0 + 27, Z, CMPal::Rope); }
		for (int32 K = 0; K < 30; ++K) { D.Set(X0 + 4, Y0 + 4 + K * 23 / 30, Z0 + 12 + K * 27 / 30, CMPal::Rope); } // the hauling line
		FPW DD = D; Crate(DD, X0 + 1, Y0 + 25, Z0 + 12, 6); // a crate swinging from the hook
	}

	void BuildCrates(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, uint32 Seed)
	{
		for (int32 X = X0 + 1; X + 5 <= X1; X += 7)
		{
			const uint32 H = CMHash(X, Y0, 0, Seed);
			if (H % 5 == 0) continue; // gaps to walk between
			if (H % 3 == 0) { Barrel(S, X, Y0 + 2, Z0); Barrel(S, X + 1, Y0 + 7, Z0); continue; }
			Crate(S, X, Y0 + 1, Z0, 6);
			if (H % 2) { Crate(S, X + 1, Y0 + 2, Z0 + 6, 4); }
			if (Y1 - Y0 > 10) { Crate(S, X, Y0 + 8, Z0, 5); }
		}
	}

	void BuildTables(const FPW& S, const FCMTileMap& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, uint32 Seed)
	{
		const int32 Gap = (X0 + X1) / 2; // keep the middle (the door) clear
		for (int32 X = X0 + 2; X + 7 <= X1; X += 16)
		{
			if (FMath::Abs(X + 3 - Gap) < 14) continue;
			const int32 Y = Y0 + 4;
			const TCHAR T = Map.TerrainAt(X / PropTileVoxels, Y / PropTileVoxels);
			if (T != 'G' && T != 'g' && T != 'S' && T != 'P' && T != 'D') continue;
			S.Box(X, Y, Z0 + 5, X + 7, Y + 3, Z0 + 5, CMPal::Wood0);
			for (const int32 LX : { X + 1, X + 6 }) { S.Box(LX, Y + 1, Z0, LX, Y + 2, Z0 + 4, CMPal::WoodDark); }
			S.Box(X, Y - 3, Z0 + 2, X + 7, Y - 2, Z0 + 2, CMPal::Wood1); S.Set(X, Y - 3, Z0 + 1, CMPal::WoodDark); S.Set(X + 7, Y - 2, Z0 + 1, CMPal::WoodDark);
			S.Box(X, Y + 5, Z0 + 2, X + 7, Y + 6, Z0 + 2, CMPal::Wood1); S.Set(X, Y + 6, Z0 + 1, CMPal::WoodDark); S.Set(X + 7, Y + 5, Z0 + 1, CMPal::WoodDark);
			// Mugs and a plate.
			S.Set(X + 2, Y + 1, Z0 + 6, CMPal::Iron); S.Set(X + 5, Y + 2, Z0 + 6, CMPal::Iron);
			if (CMHash(X, Y, 0, Seed) & 1) { S.Set(X + 3, Y + 2, Z0 + 6, CMPal::Bread); }
			// A parasol over every other table.
			if ((X / 16) % 2 == 0)
			{
				S.Box(X + 3, Y + 1, Z0 + 6, X + 3, Y + 1, Z0 + 18, CMPal::WoodDark);
				for (int32 K = 0; K < 3; ++K) { Disc(S, X + 3.5f, Y + 1.5f, Z0 + 19 + K, 6.f - K * 2.f, K % 2 ? CMPal::Linen : CMPal::ClothRed); }
			}
		}
	}

	void BuildCart(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		// A hand cart loaded with barrels, and a couple more barrels beside it.
		const int32 CX0 = X0 + 2, CX1 = X0 + 17, CY0 = Y0 + 3, CY1 = Y0 + 10;
		S.Box(CX0, CY0, Z0 + 4, CX1, CY1, Z0 + 4, CMPal::Wood1);
		for (int32 X = CX0; X <= CX1; ++X) { S.Set(X, CY0, Z0 + 5, CMPal::WoodDark); S.Set(X, CY1, Z0 + 5, CMPal::WoodDark); }
		for (const int32 Y : { CY0 - 1, CY1 + 1 })
			for (int32 Z = 0; Z <= 7; ++Z) for (int32 X = CX0 + 4; X <= CX0 + 11; ++X)
			{
				const float D = FMath::Sqrt(FMath::Square(X + 0.5f - (CX0 + 8.f)) + FMath::Square(Z + 0.5f - 4.f));
				if (D <= 4.f && (D >= 3.f || D < 1.f || FMath::Abs(X + 0.5f - (CX0 + 8.f)) < 0.6f)) { S.Set(X, Y, Z0 + Z, D >= 3.f ? CMPal::WoodDark : CMPal::Wood0); }
			}
		for (int32 K = 0; K < 8; ++K) { S.Set(CX1 + 1 + K, CY0 + 1, Z0 + 4 - K / 3, CMPal::Wood0); S.Set(CX1 + 1 + K, CY1 - 1, Z0 + 4 - K / 3, CMPal::Wood0); } // shafts
		Barrel(S, CX0 + 1, CY0 + 2, Z0 + 5); Barrel(S, CX0 + 6, CY0 + 2, Z0 + 5); Barrel(S, CX0 + 11, CY0 + 2, Z0 + 5);
		if (X1 - X0 > 26) { Barrel(S, X1 - 6, Y0 + 2, Z0); Barrel(S, X1 - 6, Y0 + 7, Z0); }
		(void)Y1;
	}

	void BuildHorse(const FPW& S, int32 X0, int32 Y0, int32 Z0, uint32 Seed)
	{
		// A horse standing side-on (along X), body, legs, a neck and head up front, mane and tail.
		const bool bFlip = Seed & 1;
		const uint8 Coat = (Seed >> 1) % 3 == 0 ? CMPal::CatGrey : (Seed >> 1) % 3 == 1 ? CMPal::DogBrown : CMPal::BoarFurDark;
		const uint8 Dark = CMPal::HairBlack;
		auto P = [&](int32 L, int32 W, int32 Z, uint8 V) { S.Set(bFlip ? X0 + 15 - L : X0 + L, Y0 + W, Z0 + Z, V); };
		for (int32 L = 2; L <= 12; ++L) for (int32 W = 2; W <= 5; ++W) for (int32 Z = 8; Z <= 13; ++Z)
		{
			if ((L == 2 || L == 12) && (Z == 8 || Z == 13)) continue;
			P(L, W, Z, Coat);
		}
		for (const int32 L : { 3, 4, 10, 11 }) for (const int32 W : { 2, 5 }) for (int32 Z = 0; Z < 8; ++Z) { if (L == 4 || L == 10) continue; P(L, W, Z, Z < 2 ? Dark : Coat); }
		for (int32 K = 0; K < 6; ++K) for (int32 W = 3; W <= 4; ++W) { P(12 + K / 2, W, 13 + K, Coat); P(11 + K / 2, W, 14 + K, Dark); } // neck and mane
		for (int32 L = 14; L <= 17; ++L) for (int32 W = 3; W <= 4; ++W) for (int32 Z = 17; Z <= 19; ++Z) { P(L, W, Z, (L == 17 && Z == 17) ? Dark : Coat); } // head
		P(15, 2, 19, CMPal::Eye); P(15, 5, 19, CMPal::Eye);
		P(14, 3, 20, Coat); P(14, 4, 20, Coat); // ears
		for (int32 K = 0; K < 6; ++K) { P(1, 3 + (K & 1), 12 - K, Dark); } // tail
	}

	void BuildHedge(const FPW& S, const FCMTileMap& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		// v0.8 pass 2: four voxels thick across a run, whichever way it runs.
		const bool bAlongX = (X1 - X0) >= (Y1 - Y0);
		const int32 HX0 = bAlongX ? X0 : X0 + 2, HX1 = bAlongX ? X1 : X1 - 2;
		const int32 HY0 = bAlongX ? Y0 + 2 : Y0, HY1 = bAlongX ? Y1 - 2 : Y1;
		for (int32 Y = HY0; Y <= HY1; ++Y)
			for (int32 X = HX0; X <= HX1; ++X)
			{
				const TCHAR T = Map.TerrainAt(X / PropTileVoxels, Y / PropTileVoxels);
				if (T != 'G' && T != 'g' && T != 'T') continue; // never across a road
				const int32 H = 5 + (CMHash01(X >> 1, Y >> 1, 0, 449) < 0.4f ? 1 : 0);
				for (int32 Z = 0; Z < H; ++Z)
				{
					const float R = CMHash01(X, Y, Z, 451);
					if (Z == H - 1 && R < 0.25f) continue;
					S.Set(X, Y, Z0 + Z, R < 0.45f ? CMPal::LeafDark : R < 0.85f ? CMPal::Leaf0 : (R < 0.9f ? CMPal::FlowerWhite : CMPal::Leaf1));
				}
			}
	}

	void BuildFallenTree(const FPW& S, const FPW& B, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0)
	{
		// A storm-felled oak across the path: the trunk along X, a root plate at the west end,
		// broken limbs with dying leaves at the east. The whole footprint blocks.
		const float CY = (Y0 + Y1 + 1) / 2.f;
		for (int32 X = X0 + 3; X <= X1 - 2; ++X)
		{
			const float R = 4.2f - (X - X0) * 0.04f;
			for (int32 Z = 0; Z <= 9; ++Z)
				for (int32 Y = int32(CY - 6); Y <= int32(CY + 6); ++Y)
				{
					const float D = FMath::Sqrt(FMath::Square(Y + 0.5f - CY) + FMath::Square(Z + 0.5f - R));
					if (D <= R) { S.Set(X, Y, Z0 + Z, D > R - 1.f ? (CMHash01(X, Y, Z, 457) < 0.3f ? CMPal::BarkLight : CMPal::Trunk) : CMPal::Wood0); }
				}
		}
		// The root plate, standing up on edge, with earth caught in it.
		for (int32 Z = 0; Z < 16; ++Z)
			for (int32 Y = int32(CY - 9); Y <= int32(CY + 9); ++Y)
			{
				const float D = FMath::Sqrt(FMath::Square(Y + 0.5f - CY) + FMath::Square(Z + 0.5f - 6.f));
				if (D > 8.5f) continue;
				for (int32 X = X0; X <= X0 + 2; ++X) { S.Set(X, Y, Z0 + Z, CMHash01(X, Y, Z, 461) < 0.55f ? CMPal::Dirt0 : CMPal::Trunk); }
			}
		// Limbs with leaves.
		for (int32 K = 0; K < 10; ++K)
		{
			S.Set(X1 - 6 + K / 3, int32(CY) - K, Z0 + 4 + K / 2, CMPal::Trunk);
			S.Set(X1 - 10 + K / 2, int32(CY) + K, Z0 + 3 + K / 3, CMPal::Trunk);
		}
		for (int32 Z = 0; Z < 10; ++Z)
			for (int32 Y = Y0 - 2; Y <= Y1 + 2; ++Y)
				for (int32 X = X1 - 14; X <= X1 + 2; ++X)
				{
					const float R = CMHash01(X >> 1, Y >> 1, Z >> 1, 463);
					const float D = FMath::Square((X - (X1 - 5)) / 9.f) + FMath::Square((Y + 0.5f - CY) / 10.f) + FMath::Square((Z - 5) / 6.f);
					if (D < 1.f && R < 0.45f) { S.Set(X, Y, Z0 + Z, R < 0.15f ? CMPal::Leaf2 : R < 0.3f ? CMPal::LeafDark : CMPal::FlowerYellow); }
				}
		B.Box(X0, Y0, Z0, X1, Y1, Z0 + 22, 1);
	}

	void BuildRockslide(const FPW& S, const FPW& B, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, uint32 Seed)
	{
		// A heap of fallen boulders and scree filling the road.
		const float CX = (X0 + X1 + 1) / 2.f, CY = (Y0 + Y1 + 1) / 2.f;
		for (int32 I = 0; I < 14; ++I)
		{
			const float BX = X0 + 2 + CMHash01(I, 0, 0, Seed) * (X1 - X0 - 4);
			const float BY = Y0 + 1 + CMHash01(I, 1, 0, Seed) * (Y1 - Y0 - 2);
			const float Center = 1.f - FMath::Abs(BX - CX) / (X1 - X0 + 1);
			const float R = 2.5f + CMHash01(I, 2, 0, Seed) * 3.5f;
			const float BZ = R * 0.6f + Center * 7.f;
			for (int32 Z = 0; Z <= int32(BZ + R); ++Z)
				for (int32 Y = int32(BY - R); Y <= int32(BY + R); ++Y)
					for (int32 X = int32(BX - R); X <= int32(BX + R); ++X)
					{
						const float D = FMath::Square((X + 0.5f - BX) / R) + FMath::Square((Y + 0.5f - BY) / R) + FMath::Square((Z + 0.5f - BZ) / (R * 0.85f));
						if (D > 1.f && Z > 0) continue;
						if (D > 1.f && (FMath::Square(X + 0.5f - BX) + FMath::Square(Y + 0.5f - BY) > R * R * 1.4f)) continue;
						const float N = CMHash01(X, Y, Z, Seed + 7);
						S.Set(X, Y, Z0 + Z, N < 0.3f ? CMPal::Rock0 : N < 0.55f ? CMPal::Rock1 : N < 0.8f ? CMPal::Rock2 : CMPal::RockDark);
					}
		}
		// Scree spilling south.
		for (int32 Y = Y1 + 1; Y <= Y1 + 6; ++Y)
			for (int32 X = X0; X <= X1; ++X) { if (CMHash01(X, Y, 0, Seed + 9) < 0.25f - (Y - Y1) * 0.03f) { S.Set(X, Y, Z0, CMPal::Pebble); } }
		B.Box(X0, Y0, Z0, X1, Y1, Z0 + 24, 1);
		(void)CY;
	}

	/** A few barrels standing together (v0.8 pass 2), one lying on its side now and then. */
	void BuildBarrels(const FPW& S, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, uint32 Seed)
	{
		int32 K = 0;
		for (int32 Y = Y0 + 1; Y + 4 <= Y1; Y += 5)
			for (int32 X = X0 + (K & 1); X + 4 <= X1 + 1; X += 4, ++K)
			{
				if (CMHash(X, Y, 0, Seed) % 4 == 0) continue;
				Barrel(S, X, Y, Z0);
				if (CMHash(X, Y, 1, Seed) % 3 == 0) { Crate(S, X, Y, Z0 + 7, 4); }
			}
		if (K == 0) { Barrel(S, X0 + 2, Y0 + 2, Z0); }
	}

	/**
	 * A small drop in the stream (v0.8 pass 2): a ledge of mossy stones across the water, with
	 * white water spilling over and between them. Only on water tiles.
	 */
	void BuildRapids(const FPW& S, const FPW& D, const FCMTileMap& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, int32 Z0, bool bAcrossX, uint32 Seed)
	{
		auto IsWet = [&](int32 X, int32 Y) { const TCHAR T = Map.TerrainAt(X / PropTileVoxels, Y / PropTileVoxels); return T == 'W' || T == 'w'; };
		const int32 L0 = bAcrossX ? X0 : Y0, L1 = bAcrossX ? X1 : Y1;
		const int32 C = bAcrossX ? (Y0 + Y1) / 2 : (X0 + X1) / 2;
		for (int32 A = L0; A <= L1; ++A)
		{
			// The ledge wanders a little and is two or three voxels deep.
			const int32 Off = FMath::RoundToInt((CMHash01(A / 3, 0, 0, Seed) - 0.5f) * 3.f);
			const float R = CMHash01(A / 2, 1, 0, Seed);
			for (int32 Dd = -1; Dd <= 1 + (R > 0.6f ? 1 : 0); ++Dd)
			{
				const int32 X = bAcrossX ? A : C + Off + Dd, Y = bAcrossX ? C + Off + Dd : A;
				if (!IsWet(X, Y)) continue;
				const bool bStone = R < 0.55f || Dd == -1;
				const int32 Top = bStone ? Z0 + (R < 0.18f ? 1 : 0) : Z0 - 2;
				for (int32 Z = Z0 - 8; Z <= Top; ++Z)
				{
					const float N = CMHash01(X, Y, Z, Seed + 1);
					S.Set(X, Y, Z, Z == Top && N < 0.45f ? CMPal::Moss0 : (N < 0.5f ? CMPal::Stone0 : CMPal::Stone1));
				}
				// White water over the low gaps and just below the ledge.
				if (!bStone) { D.Set(X, Y, Z0 - 1, CMPal::Foam); }
			}
			for (int32 Dd = 2; Dd <= 4; ++Dd)
			{
				const int32 X = bAcrossX ? A : C + Off + Dd + 1, Y = bAcrossX ? C + Off + Dd + 1 : A;
				if (IsWet(X, Y) && CMHash01(X, Y, 3, Seed) < 0.7f - Dd * 0.12f) { D.Set(X, Y, Z0 - 1, CMPal::Foam); }
			}
		}
	}
} } // namespace CMTownProps::(unnamed)

int32 CMTownProps::Height(FName Type)
{
	static const TMap<FName, int32> Heights = {
		{ TEXT("Manor"), 64 }, { TEXT("Watchtower"), 84 }, { TEXT("Stable"), 32 }, { TEXT("GatehouseTower"), 52 },
		{ TEXT("GateArch"), 44 }, { TEXT("SideGate"), 30 }, { TEXT("Well"), 22 }, { TEXT("Trough"), 6 }, { TEXT("MarketStall"), 22 },
		{ TEXT("Awning"), 24 }, { TEXT("Crane"), 42 }, { TEXT("Crates"), 14 }, { TEXT("OutdoorTables"), 24 },
		{ TEXT("BarrelsCart"), 14 }, { TEXT("Horse"), 22 }, { TEXT("Hedge"), 8 }, { TEXT("FallenTree"), 24 },
		{ TEXT("Rockslide"), 26 }, { TEXT("Barrels"), 12 }, { TEXT("Rapids"), 3 },
	};
	const int32* H = Heights.Find(Type);
	return H ? *H : 0;
}

void CMTownProps::Build(FCMVoxelGrid& Solid, FCMVoxelGrid& Decor, FCMVoxelGrid& Block, int32 OX, int32 OY, int32 Z0, const FCMPropEntry& P, const FCMTileMap& Map)
{
	const FPW S{ Solid, OX, OY }, D{ Decor, OX, OY }, B{ Block, OX, OY };
	const int32 X0 = P.Min.X * PropTileVoxels, Y0 = P.Min.Y * PropTileVoxels, X1 = P.Max.X * PropTileVoxels + PropTileVoxels - 1, Y1 = P.Max.Y * PropTileVoxels + PropTileVoxels - 1;
	if (!S.Touches(X0 - 16, Y0 - 16, X1 + 16, Y1 + 16)) return;
	const uint32 Seed = CMHash(P.Min.X, P.Min.Y, 0, 467);
	const FName T = P.Type;
	if (T == TEXT("Manor")) { BuildManor(S, X0, Y0, X1, Y1, Z0, P.Get(TEXT("dome")) == TEXT("1")); }
	else if (T == TEXT("Watchtower")) { BuildWatchtower(S, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("Stable")) { BuildStable(S, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("GatehouseTower")) { BuildGateTower(S, X0, Y0, X1, Y1, Z0, Map.TerrainAt(P.Min.X, P.Max.Y + 1) == 'P'); }
	else if (T == TEXT("GateArch")) { BuildGateArch(S, X0, Y0, X1, Y1, Z0, true); }
	else if (T == TEXT("SideGate")) { BuildGateArch(S, X0, Y0, X1, Y1, Z0, false); }
	else if (T == TEXT("Well")) { BuildWell(S, X0, Y0, Z0); }
	else if (T == TEXT("Trough")) { BuildTrough(S, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("MarketStall")) { BuildStall(S, D, X0, Y0, X1, Y1, Z0, P.Get(TEXT("awning")) == TEXT("green"), Seed); }
	else if (T == TEXT("Awning")) { BuildAwning(D, X0, X1, Y1, Z0, P.Get(TEXT("stripes")) == TEXT("green") ? CMPal::ClothGreen : CMPal::ClothRed); }
	else if (T == TEXT("Crane")) { BuildCrane(S, D, X0, Y0, Z0); }
	else if (T == TEXT("Crates")) { BuildCrates(S, X0, Y0, X1, Y1, Z0, Seed); }
	else if (T == TEXT("OutdoorTables")) { BuildTables(S, Map, X0, Y0, X1, Y1, Z0, Seed); }
	else if (T == TEXT("BarrelsCart")) { BuildCart(S, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("Horse")) { BuildHorse(S, X0 - 4, Y0, Z0, Seed); }
	else if (T == TEXT("Hedge")) { BuildHedge(S, Map, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("FallenTree")) { BuildFallenTree(S, B, X0, Y0, X1, Y1, Z0); }
	else if (T == TEXT("Rockslide")) { BuildRockslide(S, B, X0, Y0, X1, Y1, Z0, Seed); }
	else if (T == TEXT("Barrels")) { BuildBarrels(S, X0, Y0, X1, Y1, Z0, Seed); }
	else if (T == TEXT("Rapids")) { BuildRapids(S, D, Map, X0, Y0, X1, Y1, Z0, P.Get(TEXT("across")) == TEXT("x"), Seed); }
}

void CMTownProps::BuildShip(FCMVoxelGrid& G, int32 Z0, int32 Masts)
{
	// A three-masted cargo ship at anchor, bow to the east. Hull length L along X, centered in G.
	const int32 L = FMath::Min(G.SX - 8, 136), XS = (G.SX - L) / 2, CYv = G.SY / 2;
	const FPW W{ G, 0, 0 };
	const int32 Deck = Z0 + 7;
	for (int32 I = 0; I < L; ++I)
	{
		const float T = I / float(L - 1);
		// Half-width: a rounded stern, full amidships, a sharp bow.
		const float HW = T > 0.72f ? 17.f * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square((T - 0.72f) / 0.28f))) : (T < 0.08f ? 13.f + T / 0.08f * 4.f : 17.f);
		const int32 Sheer = FMath::RoundToInt(5.f * FMath::Square(2.f * T - 1.f)); // the deck line rises at bow and stern
		const int32 X = XS + I;
		for (int32 Y = CYv - int32(HW) - 1; Y <= CYv + int32(HW); ++Y)
		{
			const float AW = FMath::Abs(Y + 0.5f - CYv);
			if (AW > HW) continue;
			for (int32 Z = Z0 - 6; Z <= Deck + Sheer + 3; ++Z)
			{
				// The hull narrows toward the keel.
				const float Below = float(Deck - Z);
				if (Below > 0 && AW > HW - Below * 0.45f) continue;
				const bool bSide = AW > HW - 1.6f || I == 0;
				if (Z > Deck + Sheer)
				{
					// v0.8 pass 2: bulwarks in dark planking with a lighter wooden cap rail.
					if (bSide) { W.Set(X, Y, Z, Z == Deck + Sheer + 3 ? CMPal::Wood0 : CMPal::ChestWoodDark); }
					continue;
				}
				if (Z == Deck + Sheer) { W.Set(X, Y, Z, bSide ? CMPal::WoodDark : ((Y % 3 == 0) ? CMPal::WoodDark : CMPal::Wood0)); continue; }
				if (!bSide) { if (Z == Deck + Sheer - 1) W.Set(X, Y, Z, CMPal::Wood1); continue; }
				// Dark planked hull: strakes two voxels high, a tarred waterline, a light wale (trim) along it.
				uint8 V = Z <= Z0 ? CMPal::Black : (Z == Z0 + 1 ? CMPal::WoodDark : (Z == Z0 + 4 || Z == Deck + Sheer - 1 ? CMPal::Wood0 : ((Z / 2) % 2 ? CMPal::WoodDark : CMPal::ChestWoodDark)));
				if (Z == Z0 + 5 && I % 10 == 5 && I > 15 && I < L - 30) V = CMPal::Black; // gun-port-like cargo hatches
				W.Set(X, Y, Z, V);
			}
		}
	}
	// The stern castle: a raised cabin aft with windows.
	for (int32 I = 2; I < 26; ++I)
		for (int32 Y = CYv - 12; Y <= CYv + 11; ++Y)
		{
			const bool bWall = I == 2 || I == 25 || Y == CYv - 12 || Y == CYv + 11;
			for (int32 Z = Deck + 5; Z <= Deck + 14; ++Z)
			{
				if (!bWall && Z < Deck + 14) continue;
				uint8 V = Z == Deck + 14 ? (Y % 2 ? CMPal::Wood0 : CMPal::Wood1) : CMPal::Wood1;
				if (bWall && Z >= Deck + 8 && Z <= Deck + 11 && ((I + Y) % 5 == 0)) V = CMPal::WindowGlass;
				W.Set(XS + I, Y, Z, V);
			}
		}
	for (int32 Y = CYv - 12; Y <= CYv + 11; ++Y) { W.Set(XS + 2, Y, Deck + 15, CMPal::Wood0); W.Set(XS + 25, Y, Deck + 15, CMPal::WoodDark); }
	// Bowsprit.
	for (int32 K = 0; K < 22; ++K) { W.Set(XS + L - 4 + K, CYv, Deck + 4 + K / 3, CMPal::WoodDark); }
	// Masts with yards and square sails, rigging down to the rails, and a pennant.
	const int32 N = FMath::Clamp(Masts, 1, 3);
	const int32 MastX[3] = { XS + 38, XS + 70, XS + 100 };
	const int32 MastH[3] = { 58, 68, 52 };
	for (int32 M = 3 - N; M < 3; ++M)
	{
		const int32 MX = MastX[M], H = MastH[M];
		W.Box(MX, CYv - 1, Deck, MX + 1, CYv, Deck + H, CMPal::WoodDark);
		for (const int32 YardZ : { Deck + H / 3, Deck + H * 2 / 3, Deck + H - 6 })
		{
			const int32 Half = YardZ == Deck + H - 6 ? 9 : 15;
			W.Box(MX + 2, CYv - Half, YardZ, MX + 2, CYv + Half - 1, YardZ, CMPal::Wood0);
		}
		// The mizzen (aft) mast's sails are furled: a cream roll on each yard. The others are set.
		if (M == 0 && N == 3)
		{
			for (const int32 YardZ : { Deck + H / 3, Deck + H * 2 / 3, Deck + H - 6 })
			{
				const int32 Half = YardZ == Deck + H - 6 ? 8 : 13;
				W.Box(MX + 2, CYv - Half, YardZ + 1, MX + 3, CYv + Half - 1, YardZ + 2, CMPal::RugCream);
				for (int32 Y = CYv - Half + 2; Y < CYv + Half; Y += 5) { W.Box(MX + 2, Y, YardZ + 1, MX + 3, Y, YardZ + 2, CMPal::Rope); }
			}
		}
		// Sails between the yards, billowing forward (east).
		for (int32 Z = Deck + H / 3 + 1; Z < Deck + H - 6 && !(M == 0 && N == 3); ++Z)
		{
			const bool bUpper = Z > Deck + H * 2 / 3;
			const int32 Half = bUpper ? 12 : 14;
			const float ZT = bUpper ? (Z - (Deck + H * 2 / 3)) / float(H / 3 - 6) : (Z - (Deck + H / 3)) / float(H / 3);
			for (int32 Y = CYv - Half; Y < CYv + Half; ++Y)
			{
				const float YT = (Y + 0.5f - CYv) / Half;
				const int32 Belly = FMath::RoundToInt(3.f * FMath::Sin(PI * FMath::Clamp(ZT, 0.f, 1.f)) * (1.f - YT * YT));
				W.Set(MX + 3 + Belly, Y, Z, (Z % 7 == 0 || Y == CYv - Half || Y == CYv + Half - 1) ? CMPal::RugCream : CMPal::Sail);
			}
		}
		for (int32 K = 0; K < 8; ++K) for (int32 J = 0; J < 3 - K / 3; ++J) { W.Set(MX - K, CYv, Deck + H + 1 + J, CMPal::ClothRed); }
		// Shrouds: lines from the mast top to each rail.
		for (int32 S = 0; S < 40; ++S)
		{
			const float T = S / 39.f;
			const int32 Z = Deck + H - 6 - FMath::RoundToInt(T * (H - 9));
			W.Set(MX - 4 + FMath::RoundToInt(T * -6.f), CYv - 1 - FMath::RoundToInt(T * 15.f), Z, CMPal::Rope);
			W.Set(MX - 4 + FMath::RoundToInt(T * -6.f), CYv + FMath::RoundToInt(T * 15.f), Z, CMPal::Rope);
		}
	}
	// Stays: from each mast top forward to the next mast's foot, and from the foremast to the bowsprit.
	for (int32 M = 3 - N; M < 3; ++M)
	{
		const FVector A(MastX[M], CYv, Deck + MastH[M] - 2);
		const FVector Bp = M < 2 ? FVector(MastX[M + 1] - 1, CYv, Deck + 4) : FVector(XS + L + 14, CYv, Deck + 10);
		const int32 Steps = FMath::CeilToInt(FVector::Dist(A, Bp));
		for (int32 K = 0; K <= Steps; ++K)
		{
			const FVector P = FMath::Lerp(A, Bp, K / float(Steps));
			W.Set(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z), CMPal::Rope);
		}
		// Ratlines across the shrouds every few voxels.
		for (int32 Z = Deck + 6; Z < Deck + MastH[M] - 10; Z += 4)
		{
			const float T = 1.f - (Z - Deck - 3) / float(MastH[M] - 9);
			const int32 Off = FMath::RoundToInt(T * 15.f);
			W.Set(MastX[M] - 4 - FMath::RoundToInt(T * 6.f), CYv - 1 - Off, Z, CMPal::Rope);
			W.Set(MastX[M] - 4 - FMath::RoundToInt(T * 6.f), CYv + Off, Z, CMPal::Rope);
		}
	}
	// Cargo lashed on deck.
	for (int32 K = 0; K < 3; ++K) { Crate(W, XS + 46 + K * 7, CYv - 9, Deck + 1, 5); Barrel(W, XS + 78 + K * 5, CYv + 4, Deck + 1); }
}
