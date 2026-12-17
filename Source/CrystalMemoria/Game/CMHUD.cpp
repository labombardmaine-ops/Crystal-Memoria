#include "Game/CMHUD.h"
#include "Game/CMCinematic.h"
#include "Game/CMBossCard.h"
#include "Game/CMAnimStage.h"
#include "Game/CMPlayerController.h"
#include "Game/CMGameMode.h"
#include "Characters/CMHero.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMNPC.h"
#include "World/CMDayNight.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "World/CMArea.h"
#include "EngineUtils.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "Game/CMMenu.h"
#include "Game/CMUIKit.h"
#include "Game/CMSfx.h"
#include "Game/CMGameInstance.h"
#include "Misc/App.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"

static TAutoConsoleVariable<int32> CVarShaderMin(TEXT("cm.HUD.ShaderProgressMin"), 8, TEXT("Show the Preparing shaders panel while more than this many pipeline states are compiling (-1 always, 1000000 never)."));

namespace
{
	const FLinearColor PanelColor(0.03f, 0.05f, 0.09f, 0.72f);
	const FLinearColor EdgeColor(0.55f, 0.85f, 0.95f, 0.9f);
	const FLinearColor TextColor(0.95f, 0.96f, 0.9f, 1.f);
	const FLinearColor CrystalOn(0.55f, 0.95f, 1.f, 1.f);
	const FLinearColor CrystalOff(0.15f, 0.25f, 0.3f, 0.9f);
	const FLinearColor HPLiquid(0.7f, 0.0f, 0.03f, 1.f);
	const FLinearColor MPLiquid(0.04f, 0.28f, 0.9f, 1.f);
	const FLinearColor STLiquid(0.06f, 0.62f, 0.12f, 1.f);
	const FLinearColor ExpBlue(0.35f, 0.62f, 1.f, 1.f);

	/** Keeps the part of a convex polygon on one side of the line Axis = Value (Axis 0 = x, 1 = y). */
	TArray<FVector2D> ClipHalf(const TArray<FVector2D>& In, int32 Axis, float Value, bool bKeepGreater)
	{
		TArray<FVector2D> Out;
		const int32 N = In.Num();
		auto Inside = [&](const FVector2D& P) { return bKeepGreater ? P[Axis] >= Value : P[Axis] <= Value; };
		for (int32 I = 0; I < N; ++I)
		{
			const FVector2D& A = In[I];
			const FVector2D& B = In[(I + 1) % N];
			const bool bA = Inside(A), bB = Inside(B);
			if (bA) { Out.Add(A); }
			if (bA != bB)
			{
				const float T = (Value - A[Axis]) / (B[Axis] - A[Axis]);
				Out.Add(A + (B - A) * T);
			}
		}
		return Out;
	}

	TArray<FVector2D> ClipRange(const TArray<FVector2D>& In, int32 Axis, float Min, float Max)
	{
		return ClipHalf(ClipHalf(In, Axis, Min, true), Axis, Max, false);
	}

	FVector2D HudCentroid(const TArray<FVector2D>& P)
	{
		FVector2D C = FVector2D::ZeroVector;
		for (const FVector2D& V : P) { C += V; }
		return P.Num() ? C / P.Num() : C;
	}

	/** Keeps the part of a convex polygon inside another convex polygon (either winding). */
	TArray<FVector2D> HudClipConvex(const TArray<FVector2D>& Subject, const TArray<FVector2D>& Clip)
	{
		TArray<FVector2D> Out = Subject;
		const FVector2D In = HudCentroid(Clip);
		for (int32 E = 0; E < Clip.Num() && Out.Num() >= 3; ++E)
		{
			const FVector2D A = Clip[E], B = Clip[(E + 1) % Clip.Num()];
			FVector2D N(B.Y - A.Y, A.X - B.X);
			if (FVector2D::DotProduct(In - A, N) < 0.f) { N = -N; }
			TArray<FVector2D> Next;
			for (int32 I = 0; I < Out.Num(); ++I)
			{
				const FVector2D& C0 = Out[I];
				const FVector2D& C1 = Out[(I + 1) % Out.Num()];
				const float D0 = FVector2D::DotProduct(C0 - A, N), D1 = FVector2D::DotProduct(C1 - A, N);
				if (D0 >= 0.f) { Next.Add(C0); }
				if ((D0 >= 0.f) != (D1 >= 0.f)) { Next.Add(C0 + (C1 - C0) * (D0 / (D0 - D1))); }
			}
			Out = MoveTemp(Next);
		}
		return Out;
	}

	/** A rounded box, clockwise on screen from the top-left, with its own top and bottom corner radii. */
	TArray<FVector2D> HudRoundBox(float X, float Y, float W, float H, float RTop, float RBot, int32 Seg = 6)
	{
		RTop = FMath::Clamp(RTop, 0.f, FMath::Min(W * 0.5f, H * 0.5f));
		RBot = FMath::Clamp(RBot, 0.f, FMath::Min(W * 0.5f, H * 0.5f));
		const FVector2D Centers[4] = { FVector2D(X + RTop, Y + RTop), FVector2D(X + W - RTop, Y + RTop), FVector2D(X + W - RBot, Y + H - RBot), FVector2D(X + RBot, Y + H - RBot) };
		const float Radii[4] = { RTop, RTop, RBot, RBot };
		TArray<FVector2D> P;
		for (int32 C = 0; C < 4; ++C)
		{
			const float A0 = PI + C * HALF_PI;
			for (int32 I = 0; I <= Seg; ++I)
			{
				const float A = A0 + HALF_PI * I / Seg;
				P.Add(Centers[C] + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radii[C]);
			}
		}
		return P;
	}

	/** A convex outline pushed out by Off (in by a negative Off), keeping its edges parallel. */
	TArray<FVector2D> HudGrow(const TArray<FVector2D>& P, float Off)
	{
		const int32 N = P.Num();
		if (N < 3) return P;
		const FVector2D C = HudCentroid(P);
		auto EdgeN = [&](int32 I)
		{
			const FVector2D A = P[I], B = P[(I + 1) % N];
			FVector2D Nm = FVector2D(B.Y - A.Y, A.X - B.X).GetSafeNormal();
			if (FVector2D::DotProduct(A - C, Nm) < 0.f) { Nm = -Nm; }
			return Nm;
		};
		TArray<FVector2D> Out;
		for (int32 I = 0; I < N; ++I)
		{
			const FVector2D N0 = EdgeN((I + N - 1) % N), N1 = EdgeN(I);
			const FVector2D Avg = (N0 + N1).GetSafeNormal();
			const float Cos = FMath::Max(0.35f, FVector2D::DotProduct(Avg, N1));
			Out.Add(P[I] + Avg * (Off / Cos));
		}
		return Out;
	}

	// The Options menu's glass (UCMUIKit::Glass), for shapes the kit has no call for.
	const FLinearColor HudGlassTop(0.34f, 0.5f, 0.62f, 0.46f);
	const FLinearColor HudGlassBottom(0.06f, 0.12f, 0.2f, 0.62f);
	const FLinearColor HudGlassEdge(0.62f, 0.9f, 0.98f, 0.8f);

	/** 12x12 pixel-art icons. Each character picks a color from IconColor. */
	const TCHAR* const SwordIcon[12] = {
		TEXT("..........KK"),
		TEXT(".........KWK"),
		TEXT("........KWLK"),
		TEXT(".......KWLK."),
		TEXT("......KWLK.."),
		TEXT(".KK..KWLK..."),
		TEXT(".KGKKWLK...."),
		TEXT("..KGGLK....."),
		TEXT("..KBGGK....."),
		TEXT(".KBKKGGK...."),
		TEXT("KBK..KK....."),
		TEXT("KK.........."),
	};
	const TCHAR* const BowIcon[12] = {
		TEXT("..KK........"),
		TEXT(".KBBKS......"),
		TEXT(".KB..S......"),
		TEXT("KB...S......"),
		TEXT("KB...S...K.."),
		TEXT("KB...S...KK."),
		TEXT("FFbbbbbbbWWK"),
		TEXT("KB...S...KK."),
		TEXT("KB...S...K.."),
		TEXT(".KB..S......"),
		TEXT(".KBBKS......"),
		TEXT("..KK........"),
	};
	const TCHAR* const FireIcon[12] = {
		TEXT("......R....."),
		TEXT("....R.RR...."),
		TEXT("...RROR..R.."),
		TEXT("..RROOORR..."),
		TEXT(".RROOYOORR.."),
		TEXT(".ROOYYYOOR.."),
		TEXT("RROYYWYYORR."),
		TEXT(".ROOYYYOOR.."),
		TEXT(".RROOYOORR.."),
		TEXT("..RROOORR..."),
		TEXT("...RRRRR...."),
		TEXT("............"),
	};
	// A hand reaching out: the A button's "interact" slot.
	const TCHAR* const InteractIcon[12] = {
		TEXT("............"),
		TEXT("....K.K.K..."),
		TEXT("...KbKbKbK.."),
		TEXT("...KbKbKbK.K"),
		TEXT("...KbKbKbKKb"),
		TEXT(".K.KbbbbbKbK"),
		TEXT("KbKKbbbbbbbK"),
		TEXT("KbbKbbbbbbK."),
		TEXT(".KbbbbbbbbK."),
		TEXT("..KbbbbbbK.."),
		TEXT("...KbbbbK..."),
		TEXT("....KKKK...."),
	};
	const TCHAR* const PotionIcon[12] = {
		TEXT("....KKKK...."),
		TEXT("....BBBB...."),
		TEXT(".....SS....."),
		TEXT("....KSSK...."),
		TEXT("...KSSSSK..."),
		TEXT("..KSPPPPSK.."),
		TEXT(".KSPPPPPPSK."),
		TEXT(".KPPWPPPPPK."),
		TEXT(".KPWPPPPPPK."),
		TEXT(".KPPPPPPPPK."),
		TEXT("..KPPPPPPK.."),
		TEXT("...KKKKKK..."),
	};

	// Jumping Boots: green leather with a little white wing.
	const TCHAR* const BootsIcon[12] = {
		TEXT("............"),
		TEXT("...KKKK....."),
		TEXT("...KggK.KK.."),
		TEXT("...KggKKWWK."),
		TEXT("...KggKWWK.."),
		TEXT("...KggKKK..."),
		TEXT("...KGGGK...."),
		TEXT("...KggggK..."),
		TEXT("..KggggggKK."),
		TEXT(".KggggggggK."),
		TEXT(".KBBBBBBBBK."),
		TEXT("..KKKKKKKK.."),
	};

	bool IconColor(TCHAR C, FLinearColor& Out)
	{
		switch (C)
		{
		case 'K': Out = FLinearColor(0.05f, 0.06f, 0.09f); return true;   // outline
		case 'H': Out = FLinearColor(0.32f, 0.58f, 1.f); return true;      // herb blue
		case 'h': Out = FLinearColor(0.16f, 0.32f, 0.72f); return true;    // herb shade
		case 'J': Out = FLinearColor(0.3f, 0.6f, 0.3f); return true;       // stem
		case 'D': Out = FLinearColor(0.25f, 0.6f, 0.85f); return true;     // crystal shade
		case 'W': Out = FLinearColor(0.97f, 0.98f, 1.f); return true;      // white
		case 'L': Out = FLinearColor(0.55f, 0.9f, 1.f); return true;       // crystal blade
		case 'G': Out = FLinearColor(1.f, 0.78f, 0.22f); return true;      // gold
		case 'B': Out = FLinearColor(0.5f, 0.3f, 0.14f); return true;      // wood
		case 'b': Out = FLinearColor(0.7f, 0.5f, 0.28f); return true;      // light wood
		case 'S': Out = FLinearColor(0.82f, 0.86f, 0.9f); return true;     // string / glass
		case 'F': Out = FLinearColor(0.95f, 0.3f, 0.3f); return true;      // fletching
		case 'R': Out = FLinearColor(0.85f, 0.18f, 0.08f); return true;    // flame red
		case 'O': Out = FLinearColor(1.f, 0.5f, 0.1f); return true;        // flame orange
		case 'Y': Out = FLinearColor(1.f, 0.86f, 0.3f); return true;       // flame yellow
		case 'P': Out = FLinearColor(0.9f, 0.16f, 0.32f); return true;     // potion
		case 'g': Out = FLinearColor(0.3f, 0.66f, 0.38f); return true;     // boot green
		default: return false;
		}
	}

	const TCHAR* const HUDHerbIcon[12] = {
		TEXT("......J....."),
		TEXT("....HHJ....."),
		TEXT("...HHHJHH..."),
		TEXT("..HhHJHHhH.."),
		TEXT("..HHhJhHH..."),
		TEXT("...HHJHH...."),
		TEXT(".HH..J..HH.."),
		TEXT("HHhH.J.HhHH."),
		TEXT(".HHHhJhHHH.."),
		TEXT("...HHJHH...."),
		TEXT(".....J......"),
		TEXT("....JJJ....."),
	};
	const TCHAR* const HUDShardIcon[12] = {
		TEXT("......KK...."),
		TEXT(".....KLLK..."),
		TEXT("....KWLDK..."),
		TEXT("....KWLDK..."),
		TEXT("...KWLLDDK.."),
		TEXT("...KWLLDDK.."),
		TEXT("..KWLLLDDK.."),
		TEXT("..KLLLDDK..."),
		TEXT("...KLLDDK..."),
		TEXT("....KLDK...."),
		TEXT(".....KK....."),
		TEXT("............"),
	};
	const TCHAR* const HUDLanternIcon[12] = {
		TEXT("....KKKK...."),
		TEXT("...K....K..."),
		TEXT("....KBBK...."),
		TEXT("...KBBBBK..."),
		TEXT("..KBSYYSBK.."),
		TEXT("..KBYOOYBK.."),
		TEXT("..KBYOOYBK.."),
		TEXT("..KBSYYSBK.."),
		TEXT("..KBBBBBBK.."),
		TEXT("...KBBBBK..."),
		TEXT("....KKKK...."),
		TEXT("............"),
	};

	const TCHAR* const* IconRows(FName Icon)
	{
		if (Icon == TEXT("Herb")) return HUDHerbIcon;
		if (Icon == TEXT("Shard")) return HUDShardIcon;
		if (Icon == TEXT("Lantern")) return HUDLanternIcon;

		if (Icon == TEXT("Sword")) return SwordIcon;
		if (Icon == TEXT("Bow")) return BowIcon;
		if (Icon == TEXT("Fire")) return FireIcon;
		if (Icon == TEXT("Potion")) return PotionIcon;
		if (Icon == TEXT("Interact")) return InteractIcon;
		if (Icon == TEXT("Boots")) return BootsIcon;
		return nullptr;
	}
}

ACMHUD::ACMHUD()
{
	// Default layout from the HUD mockup: Y sword (top), X bow (left), B fire (right), A potion (bottom).
	auto Slot = [](const TCHAR* Ability, const TCHAR* Button, const FLinearColor& Color, bool bCharge = false)
	{
		FCMActionSlot S;
		S.Ability = Ability;
		S.Icon = Ability;
		S.Button = Button;
		S.ButtonColor = Color;
		S.bShowCharge = bCharge;
		return S;
	};
	ActionSlots.Add(Slot(TEXT("Sword"), TEXT("Y"), FLinearColor(1.f, 0.82f, 0.15f), true));
	ActionSlots.Add(Slot(TEXT("Bow"), TEXT("X"), FLinearColor(0.25f, 0.5f, 1.f)));
	ActionSlots.Add(Slot(TEXT("Fire"), TEXT("B"), FLinearColor(0.95f, 0.22f, 0.2f)));
	ActionSlots.Add(Slot(TEXT("Interact"), TEXT("A"), FLinearColor(0.25f, 0.8f, 0.3f)));
}

// -------------------------------------------------------------------------------------------------
// Shapes
// -------------------------------------------------------------------------------------------------

static TAutoConsoleVariable<float> CVarHudShadowOpacity(TEXT("cm.HUD.ShadowOpacity"), 0.8f, TEXT("v0.7.8: the HUD's drop shadow opacity (0 = off). v0.8.0: 0.4 -> 0.8 (Matt: stronger)."));
static TAutoConsoleVariable<float> CVarHudShadowOffset(TEXT("cm.HUD.ShadowOffset"), 3.5f, TEXT("v0.7.8: the HUD's drop shadow offset down, in 1080p pixels (right is 0.6 of it); scales with the HUD."));
static TAutoConsoleVariable<float> CVarHudShadowBlur(TEXT("cm.HUD.ShadowBlur"), 1.f, TEXT("v0.7.8: soften the HUD's drop shadow (two passes; 0 = one sharp pass)."));
FLinearColor ACMHUD::Ink(const FLinearColor& C) const { return UCMUIKit::ShadowA > 0.f ? FLinearColor(0.f, 0.f, 0.02f, C.A * HudAlpha * UCMUIKit::ShadowA) : C * FLinearColor(1, 1, 1, HudAlpha); }

void ACMHUD::DrawPoly(const TArray<FVector2D>& Pts, const FLinearColor& Color)
{
	if (Pts.Num() < 3) return;
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 1; I + 1 < Pts.Num(); ++I)
	{
		FCanvasUVTri T;
		T.V0_Pos = Pts[0]; T.V1_Pos = Pts[I]; T.V2_Pos = Pts[I + 1];
		T.V0_Color = T.V1_Color = T.V2_Color = Ink(Color);
		Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void ACMHUD::DrawOutline(const TArray<FVector2D>& Pts, const FLinearColor& Color, float Thickness)
{
	for (int32 I = 0; I < Pts.Num(); ++I)
	{
		const FVector2D& A = Pts[I];
		const FVector2D& B = Pts[(I + 1) % Pts.Num()];
		HLine(A.X, A.Y, B.X, B.Y, Color, Thickness);
	}
}

void ACMHUD::DrawDisc(const FVector2D& C, float R, const FLinearColor& Color, int32 Segments)
{
	TArray<FVector2D> Pts;
	for (int32 I = 0; I < Segments; ++I)
	{
		const float A = I * 2.f * PI / Segments;
		Pts.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
	}
	DrawPoly(Pts, Color);
}

void ACMHUD::DrawEllipse(const FVector2D& C, float RX, float RY, const FLinearColor& Color, int32 Segments)
{
	TArray<FVector2D> Pts;
	for (int32 I = 0; I < Segments; ++I)
	{
		const float A = I * 2.f * PI / Segments;
		Pts.Add(C + FVector2D(FMath::Cos(A) * RX, FMath::Sin(A) * RY));
	}
	DrawPoly(Pts, Color);
}

void ACMHUD::DrawBand(const TArray<FVector2D>& Pts, const FLinearColor& Color, float Thickness)
{
	// A smooth outline of a convex shape: a band of quads from its edge inward by Thickness.
	if (Pts.Num() < 3) return;
	const TArray<FVector2D> Q = HudGrow(Pts, -Thickness);
	const FLinearColor Col = Ink(Color);
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 0; I < Pts.Num(); ++I)
	{
		const int32 J = (I + 1) % Pts.Num();
		FCanvasUVTri A, B;
		A.V0_Pos = Pts[I]; A.V1_Pos = Pts[J]; A.V2_Pos = Q[J];
		B.V0_Pos = Pts[I]; B.V1_Pos = Q[J]; B.V2_Pos = Q[I];
		A.V0_Color = A.V1_Color = A.V2_Color = B.V0_Color = B.V1_Color = B.V2_Color = Col;
		Tris.Add(A); Tris.Add(B);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void ACMHUD::DrawGradPoly(const TArray<FVector2D>& Pts, const FLinearColor& Top, const FLinearColor& Bottom)
{
	if (Pts.Num() < 3) return;
	float Y0 = Pts[0].Y, Y1 = Pts[0].Y;
	for (const FVector2D& P : Pts) { Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y); }
	auto ColorAt = [&](const FVector2D& V) { return Ink(FMath::Lerp(Top, Bottom, Y1 > Y0 ? (V.Y - Y0) / (Y1 - Y0) : 0.f)); };
	const FVector2D C = HudCentroid(Pts);
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 0; I < Pts.Num(); ++I)
	{
		FCanvasUVTri T;
		T.V0_Pos = C; T.V1_Pos = Pts[I]; T.V2_Pos = Pts[(I + 1) % Pts.Num()];
		T.V0_Color = ColorAt(C); T.V1_Color = ColorAt(T.V1_Pos); T.V2_Color = ColorAt(T.V2_Pos);
		Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void ACMHUD::DrawGlassPoly(const TArray<FVector2D>& Pts, float UI, float Alpha, float Highlight, bool bEdge)
{
	// The menu's frosted glass: a soft pale-cyan glow, a fill light at the top and deeper below,
	// a sheen along the top and a thin glowing edge.
	const float A = FMath::Clamp(Alpha, 0.f, 1.f), Hl = FMath::Clamp(Highlight, 0.f, 1.f);
	FLinearColor Glow = UCMUIKit::Accent; Glow.A = (0.1f + 0.22f * Hl) * A;
	DrawBand(HudGrow(Pts, 5.f * UI), Glow * FLinearColor(1, 1, 1, 0.45f), 3.f * UI);
	DrawBand(HudGrow(Pts, 2.5f * UI), Glow, 2.5f * UI);
	const FLinearColor Top = FMath::Lerp(HudGlassTop, FLinearColor(0.5f, 0.72f, 0.82f, 0.58f), Hl);
	const FLinearColor Bottom = FMath::Lerp(HudGlassBottom, FLinearColor(0.12f, 0.24f, 0.34f, 0.68f), Hl);
	DrawGradPoly(Pts, Top * FLinearColor(1, 1, 1, A), Bottom * FLinearColor(1, 1, 1, A));
	float Y0 = Pts[0].Y, Y1 = Pts[0].Y;
	for (const FVector2D& P : Pts) { Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y); }
	const TArray<FVector2D> Sheen = ClipRange(HudGrow(Pts, -2.f * UI), 1, Y0, Y0 + FMath::Min((Y1 - Y0) * 0.35f, 26.f * UI));
	DrawGradPoly(Sheen, FLinearColor(1.f, 1.f, 1.f, 0.14f * A), FLinearColor(1.f, 1.f, 1.f, 0.f));
	if (bEdge) { DrawGlassEdge(Pts, UI, A, Hl); }
}

void ACMHUD::DrawGlassEdge(const TArray<FVector2D>& Pts, float UI, float Alpha, float Highlight)
{
	FLinearColor Edge = FMath::Lerp(HudGlassEdge, FLinearColor(0.85f, 1.f, 1.f, 1.f), FMath::Clamp(Highlight, 0.f, 1.f));
	Edge.A *= FMath::Clamp(Alpha, 0.f, 1.f);
	DrawBand(Pts, Edge, FMath::Max(1.f, 1.6f * UI));
}

void ACMHUD::DrawRing(const FVector2D& C, float R0, float R1, const FLinearColor& Color, int32 Segments)
{
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 0; I < Segments; ++I)
	{
		const float A0 = I * 2.f * PI / Segments, A1 = (I + 1) * 2.f * PI / Segments;
		const FVector2D D0(FMath::Cos(A0), FMath::Sin(A0)), D1(FMath::Cos(A1), FMath::Sin(A1));
		FCanvasUVTri T;
		T.V0_Color = T.V1_Color = T.V2_Color = Ink(Color);
		T.V0_Pos = C + D0 * R0; T.V1_Pos = C + D0 * R1; T.V2_Pos = C + D1 * R1; Tris.Add(T);
		T.V0_Pos = C + D0 * R0; T.V1_Pos = C + D1 * R1; T.V2_Pos = C + D1 * R0; Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void ACMHUD::DrawPixelIcon(FName Icon, float X, float Y, float Pixel, bool bGray)
{
	const TCHAR* const* Rows = IconRows(Icon);
	if (!Rows) return;
	for (int32 R = 0; R < 12; ++R)
		for (int32 C = 0; C < 12 && Rows[R][C]; ++C)
		{
			FLinearColor Col;
			if (!IconColor(Rows[R][C], Col)) continue;
			if (bGray)
			{
				const float L = 0.25f + 0.45f * Col.GetLuminance();
				Col = FLinearColor(L, L, L, 0.75f);
			}
			HRect(Col, X + C * Pixel, Y + R * Pixel, Pixel, Pixel);
		}
}

void ACMHUD::DrawPanel(float X, float Y, float W, float H)
{
	HRect(PanelColor, X, Y, W, H);
	HRect(EdgeColor, X, Y, W, 2.f);
	HRect(EdgeColor, X, Y + H - 2.f, W, 2.f);
	HRect(EdgeColor * FLinearColor(1, 1, 1, 0.5f), X, Y, 2.f, H);
	HRect(EdgeColor * FLinearColor(1, 1, 1, 0.5f), X + W - 2.f, Y, 2.f, H);
}

void ACMHUD::DrawCrystal(float CX, float CY, float Size, float Fill, bool bFull)
{
	// Pixel diamond built from stacked rects; fills from the bottom.
	const int32 Rows = 9;
	const float RowH = Size / Rows;
	for (int32 R = 0; R < Rows; ++R)
	{
		const float T = 1.f - FMath::Abs((R + 0.5f) / Rows * 2.f - 1.f);
		const float W = FMath::Max(RowH, Size * 0.6f * T);
		const float Y = CY - Size * 0.5f + R * RowH;
		const float RowFromBottom = (Rows - R - 0.5f) / Rows;
		FLinearColor C = RowFromBottom <= Fill ? CrystalOn : CrystalOff;
		if (bFull) { C = FLinearColor::LerpUsingHSV(CrystalOn, FLinearColor::White, 0.4f + 0.4f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 12.f)); }
		HRect(FLinearColor(0, 0, 0, 0.6f), CX - W * 0.5f - 1.f, Y - 0.5f, W + 2.f, RowH + 1.f);
		HRect(C, CX - W * 0.5f, Y, W, RowH);
	}
}

void ACMHUD::DrawTextShadow(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale)
{
	HText(Text, FLinearColor(0, 0, 0, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
	HText(Text, Color, X, Y, Font, Scale);
}

void ACMHUD::DrawTextBold(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale)
{
	HText(Text, FLinearColor(0, 0, 0, Color.A * 0.85f), X + 2.f, Y + 2.f, Font, Scale);
	HText(Text, Color, X, Y, Font, Scale);
	HText(Text, Color, X + 1.f, Y, Font, Scale);
}

// -------------------------------------------------------------------------------------------------
// Widgets
// -------------------------------------------------------------------------------------------------

void ACMHUD::DrawVial(int32 Index, float CX, float Top, float Bottom, float HalfW, float Target, const FLinearColor& Liquid, const FString& Label, float UI)
{
	// HUD glass redesign (Matt): a vial of the menu's glass, well rounded at the top and almost flat
	// at the bottom, standing on a glass lip that carries its label, holding a liquid that sloshes.
	const float Dt = GetWorld()->GetDeltaSeconds();
	const float Now = GetWorld()->GetRealTimeSeconds();
	Target = FMath::Clamp(Target, 0.f, 1.f);
	float& Level = VialLevel[Index];
	float& Lag = VialLag[Index];
	float& Slosh = VialSlosh[Index];
	if (Level < 0.f) { Level = Lag = Target; }
	if (!bShadowPass)
	{
		if (FMath::Abs(Target - Level) > 0.004f) { Slosh = FMath::Min(1.f, Slosh + FMath::Abs(Target - Level) * 4.f); }
		Level = FMath::FInterpTo(Level, Target, Dt, 6.f);
		Lag = Target > Lag ? Target : FMath::FInterpTo(Lag, Target, Dt, 2.f);
		Slosh = FMath::Max(0.f, Slosh - Dt * 0.7f);
	}

	const float RTop = HalfW * 0.8f, RBot = 4.f * UI;
	const TArray<FVector2D> P = HudRoundBox(CX - HalfW, Top, 2.f * HalfW, Bottom - Top, RTop, RBot, 8);
	const float Tip = RBot; // where the liquid's floor is
	// Full sits below where the dome starts to round in, with room for the waves, so the surface
	// never pokes out of the glass.
	const float FullY = Top + RTop * 0.75f + 7.f * UI;
	auto LevelY = [&](float F) { return Bottom - Tip * 0.35f - F * (Bottom - Tip * 0.35f - FullY); };

	// The empty glass: the menu's glow and frosted fill, a little darker so the liquid reads.
	DrawGlassPoly(P, UI, 0.95f, 0.f, false);
	DrawGradPoly(P, FLinearColor(0.02f, 0.04f, 0.08f, 0.25f), FLinearColor(0.02f, 0.04f, 0.08f, 0.35f));

	// Recent-loss trail: a faint pale film above the liquid.
	if (Lag > Level + 0.004f)
	{
		DrawPoly(ClipRange(P, 1, LevelY(Lag), LevelY(Level)), FLinearColor(1.f, 0.9f, 0.8f, 0.28f));
	}

	if (Level > 0.002f)
	{
		const float Amp = (1.2f + 4.f * Slosh) * UI;
		const float BaseY = LevelY(Level) + Amp; // flat body sits below the wave crests
		auto WaveY = [&](float X) { const float U = (X - CX) / HalfW; return LevelY(Level) + Amp * FMath::Sin(U * 2.6f + Now * 3.2f) * (0.6f + 0.4f * FMath::Sin(Now * 1.7f + Index)); };

		// Body: translucent, darker toward the bottom. Bands share exact edges (no overlap) so no seams show.
		const int32 Bands = 24;
		const float Span = FMath::Max(1.f, Bottom - BaseY);
		for (int32 B = 0; B < Bands; ++B)
		{
			const float Y0 = BaseY + Span * B / Bands, Y1 = BaseY + Span * (B + 1) / Bands;
			const float Depth = (B + 0.5f) / Bands;
			const FLinearColor C = FMath::Lerp(Liquid, Liquid * FLinearColor(0.35f, 0.35f, 0.35f, 1.f), Depth) * FLinearColor(1, 1, 1, 0.82f + 0.1f * Depth);
			DrawPoly(ClipRange(P, 1, Y0, Y1), C);
		}
		// Wave crest: thin columns from the wave down to the body.
		const int32 Cols = 14;
		const FLinearColor Crest = Liquid * FLinearColor(1, 1, 1, 0.82f);
		TArray<FVector2D> Surface;
		for (int32 K = 0; K <= Cols; ++K)
		{
			const float X = CX - HalfW + 2.f * HalfW * K / Cols;
			Surface.Add(FVector2D(X, WaveY(X)));
		}
		for (int32 K = 0; K < Cols; ++K)
		{
			const TArray<FVector2D> Q = { Surface[K], Surface[K + 1], FVector2D(Surface[K + 1].X, BaseY), FVector2D(Surface[K].X, BaseY) };
			// Clip to the glass (the old hand-rolled clip had its edge normals flipped and dropped every crest).
			const TArray<FVector2D> Clipped = HudClipConvex(Q, P);
			DrawPoly(Clipped, Crest);
		}
		// Bright surface line.
		const FLinearColor Shine = FLinearColor::LerpUsingHSV(Liquid, FLinearColor::White, 0.6f) * FLinearColor(1, 1, 1, 0.9f);
		for (int32 K = 0; K < Cols; ++K)
		{
			const FVector2D& A = Surface[K];
			const FVector2D& B = Surface[K + 1];
			const float Inset = FMath::Abs(A.X - CX) > HalfW * 0.88f || FMath::Abs(B.X - CX) > HalfW * 0.88f;
			if (!Inset && A.Y > FullY - 7.f * UI && B.Y > FullY - 7.f * UI) { HLine(A.X, A.Y, B.X, B.Y, Shine, 2.f * UI); }
		}

		// Rising bubbles (hearts in HP, round in MP, none in ST).
		for (int32 K = 0; K < (Index == 2 ? 0 : 6); ++K)
		{
			const float Seed = K * 12.9898f + Index * 78.233f;
			const float Rnd = FMath::Frac(FMath::Sin(Seed) * 43758.5453f);
			const float Speed = 0.18f + 0.22f * FMath::Frac(Rnd * 7.1f);
			const float Phase = FMath::Frac(Now * Speed + Rnd);
			const float Y = Bottom - Tip * 0.6f - Phase * (Bottom - Tip * 0.6f - BaseY);
			const float X = CX + (Rnd - 0.5f) * HalfW * 1.1f + FMath::Sin(Now * 3.f + Seed) * 2.f * UI;
			if (Y < BaseY + 4.f * UI) continue;
			const float R = (1.6f + 1.6f * FMath::Frac(Rnd * 3.3f)) * UI;
			if (Index == 0)
			{
				// HP: tiny heart-shaped bubbles.
				const float HR = R * 1.25f;
				const FLinearColor HC(1.f, 0.82f, 0.86f, 0.55f);
				DrawDisc(FVector2D(X - HR * 0.48f, Y - HR * 0.2f), HR * 0.55f, HC, 10);
				DrawDisc(FVector2D(X + HR * 0.48f, Y - HR * 0.2f), HR * 0.55f, HC, 10);
				DrawPoly({ FVector2D(X - HR * 1.0f, Y - HR * 0.05f), FVector2D(X + HR * 1.0f, Y - HR * 0.05f), FVector2D(X, Y + HR * 1.0f) }, HC);
				DrawDisc(FVector2D(X - HR * 0.55f, Y - HR * 0.35f), HR * 0.18f, FLinearColor(1, 1, 1, 0.75f), 6);
			}
			else
			{
				DrawDisc(FVector2D(X, Y), R, FLinearColor(1, 1, 1, 0.35f), 10);
				DrawDisc(FVector2D(X - R * 0.3f, Y - R * 0.3f), R * 0.35f, FLinearColor(1, 1, 1, 0.6f), 6);
			}
		}
	}

	// Glass over the liquid: a soft sheen down the left wall, then the glowing edge.
	DrawGradPoly(ClipRange(HudClipConvex(P, HudGrow(P, -3.f * UI)), 0, CX - HalfW + 4.f * UI, CX - HalfW * 0.45f),
		FLinearColor(1.f, 1.f, 1.f, 0.22f), FLinearColor(1.f, 1.f, 1.f, 0.04f));
	DrawGlassEdge(P, UI, 1.f, 0.15f);

	// The lip: a glass base a little wider than the vial, with the label sitting on it.
	const float LipW = 2.f * HalfW + 10.f * UI, LipH = 22.f * UI;
	const TArray<FVector2D> Lip = HudRoundBox(CX - LipW * 0.5f, Bottom - 5.f * UI, LipW, LipH, 5.f * UI, 7.f * UI, 4);
	DrawGlassPoly(Lip, UI, 1.f, 0.2f);
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	if (Kit)
	{
		const float Px = Kit->FontPx(1.75f);
		Kit->TextCentered(Label, CX, Bottom - 5.f * UI + (LipH - 8.f * Px) * 0.5f, Px, FLinearColor::White);
	}
	else
	{
		UFont* Font = GEngine->GetMediumFont();
		float TW = 0.f, TH = 0.f;
		GetTextSize(Label, TW, TH, Font, UI * 1.1f);
		DrawTextBold(Label, CX - TW * 0.5f, Bottom - 5.f * UI + (LipH - TH) * 0.5f, FLinearColor::White, Font, UI * 1.1f);
	}
}

void ACMHUD::DrawCounters(const ACMHero* Hero, float X, float Bottom, float UI)
{
	UFont* Font = GEngine->GetMediumFont();

	// HUD glass redesign (Matt): no level readout; gold and EXP sit higher with the time-of-day
	// clock underneath, its bottom in line with the vials' lips (Bottom).
	const float ClockH = 34.f * UI;
	DrawClock(X - 4.f * UI, Bottom - ClockH, UI);
	float EW = 0.f, EH = 0.f;
	GetTextSize(TEXT("EXP "), EW, EH, Font, UI * 1.45f);
	const float EY = Bottom - ClockH - 12.f * UI - EH;

	// Gold: a coin and a 4-digit count.
	const FVector2D Coin(X + 16.f * UI, EY - 10.f * UI - 15.f * UI);
	const float R = 15.f * UI;
	// HUD touch-ups: on a pickup the coin hops up spinning one turn about its upright axis, then
	// lands with a little squash. Its shadow stays put and shrinks while it is up.
	float Lift = 0.f, SX = 1.f, SY = 1.f;
	bool bBack = false;
	if (IsCoinHopping())
	{
		const float T = CoinHopT / CoinHopTime;
		if (T < 0.78f)
		{
			const float U = T / 0.78f;
			Lift = FMath::Sin(PI * U) * 16.f * UI;
			const float Spin = 2.f * PI * FMath::InterpEaseInOut(0.f, 1.f, U, 2.f);
			const float Cs = FMath::Cos(Spin);
			SX = FMath::Max(0.12f, FMath::Abs(Cs));
			bBack = Cs < 0.f;
		}
		else
		{
			const float Sq = FMath::Sin(PI * (T - 0.78f) / 0.22f) * 0.16f;
			SY = 1.f - Sq; SX = 1.f + Sq * 0.6f;
		}
	}
	const float RX = R * SX, RY = R * SY;
	const FVector2D CC = Coin + FVector2D(0.f, -Lift + R * (1.f - SY));
	const float ShadowK = 1.f - 0.35f * Lift / (16.f * UI);
	DrawEllipse(Coin + FVector2D(2.f, 2.f), R * FMath::Max(SX, 0.5f) * ShadowK, R * ShadowK, FLinearColor(0, 0, 0, 0.5f * ShadowK));
	DrawEllipse(CC, RX, RY, FLinearColor(0.62f, 0.4f, 0.06f));
	if (SX > 0.2f)
	{
		DrawEllipse(CC, RX * 0.8f, RY * 0.8f, bBack ? FLinearColor(0.93f, 0.68f, 0.16f) : FLinearColor(1.f, 0.78f, 0.2f));
		HRect(FLinearColor(0.72f, 0.48f, 0.08f), CC.X - RX * 0.16f, CC.Y - RY * 0.45f, RX * 0.32f, RY * 0.9f);
		if (!bBack) { DrawEllipse(CC + FVector2D(-RX * 0.38f, -RY * 0.38f), RX * 0.18f, RY * 0.18f, FLinearColor(1.f, 0.97f, 0.8f, 0.9f), 12); }
	}
	const FString GoldText = FString::Printf(TEXT("%04d"), FMath::Clamp(Hero->Gold, 0, 9999));
	float TW = 0.f, TH = 0.f;
	GetTextSize(GoldText, TW, TH, Font, UI * 1.7f);
	const float GX = X + 40.f * UI, GY = Coin.Y - TH * 0.5f;
	DrawTextBold(GoldText, GX, GY, FLinearColor(1.f, 0.92f, 0.6f), Font, UI * 1.7f);

	// The "+N": small, bold and green, rising out of the count's top-right corner and fading out.
	if (const int32 Pop = GetCoinPopAmount())
	{
		const float PA = FMath::Clamp(CoinPopT / 0.12f, 0.f, 1.f) * (1.f - FMath::SmoothStep(0.75f, CoinPopLife, CoinPopT));
		if (PA > 0.01f)
		{
			const FString PopText = FString::Printf(TEXT("+%d"), Pop);
			const float PS = UI * 1.2f * (1.f + 0.25f * CoinPopBump);
			float PW = 0.f, PH = 0.f;
			GetTextSize(PopText, PW, PH, Font, PS);
			const float PX = GX + TW - PW * 0.3f;
			const float PY = GY - PH * 0.55f - CoinPopRise * 22.f * UI;
			DrawTextBold(PopText, PX, PY, FLinearColor(0.38f, 1.f, 0.3f, PA), Font, PS);
		}
	}

	// Experience: "EXP" in blue and a 6-digit total.
	DrawTextBold(TEXT("EXP"), X, EY, ExpBlue, Font, UI * 1.45f);
	DrawTextBold(FString::Printf(TEXT("%06d"), FMath::Clamp(Hero->TotalXP, 0, 999999)), X + EW + 4.f * UI, EY, FLinearColor::White, Font, UI * 1.45f);
}

void ACMHUD::DrawActionWheel(const ACMHero* Hero, float UI)
{
	UFont* Font = GEngine->GetMediumFont();
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	if (!Kit) return;
	Kit->Begin(Canvas);
	const ACMPlayerController* CMPC = Cast<ACMPlayerController>(GetOwningPlayerController());
	const bool bPad = CMPC && CMPC->IsUsingGamepad();
	const float R = 58.f * UI;            // half-diagonal of a slot
	const float D = R * 1.1f;             // slot center distance from the wheel center
	const FVector2D C(Canvas->ClipX - 30.f * UI - D - R, 30.f * UI + 26.f * UI + D + R);
	// Y (top), X (left), B (right); A is the interact button and shows only as the pop-up prompt.
	static const FVector2D Dirs[3] = { FVector2D(0, -1), FVector2D(-1, 0), FVector2D(1, 0) };
	static const int32 Binds[3] = { ACMHero::BindY, ACMHero::BindX, ACMHero::BindB };

	for (int32 I = 0; I < 3; ++I)
	{
		const FName Ability = Hero->GetBinding(Binds[I]);
		const ACMHero::FAbilityStatus St = Hero->GetAbilityStatus(Ability);
		const bool bGray = !St.bKnown || !St.bUsable;
		const FVector2D S = C + Dirs[I] * D;
		SlotPos[Binds[I]] = S; SlotHalf[Binds[I]] = R * 0.75f;
		const TArray<FVector2D> Diamond = { S + FVector2D(0, -R), S + FVector2D(R, 0), S + FVector2D(0, R), S + FVector2D(-R, 0) };

		// HUD glass redesign: each slot is a pane of the menu's glass, with a darker well so the icon reads.
		DrawGlassPoly(Diamond, UI, 1.f, 0.f, false);
		DrawPoly(HudGrow(Diamond, -6.f * UI), FLinearColor(0.02f, 0.04f, 0.08f, 0.3f));
		const float Pixel = FMath::Max(2.f, FMath::RoundToFloat(R * 0.075f));
		if (!Ability.IsNone() && !IsAssigning(Binds[I]))
		{
			const FVector2D IconPos = S + Dirs[I] * R * 0.05f - FVector2D(6.f * Pixel, 6.f * Pixel);
			DrawPixelIcon(Ability, IconPos.X, IconPos.Y, Pixel, bGray);
		}
		if (St.Cooldown > 0.f)
		{
			DrawPoly(ClipHalf(Diamond, 1, S.Y - R + 2.f * R * FMath::Clamp(St.Cooldown, 0.f, 1.f), false), FLinearColor(0.f, 0.f, 0.f, 0.55f));
		}
		DrawGlassEdge(Diamond, UI, bGray ? 0.6f : 1.f, bGray ? 0.f : 0.3f);
		if (St.Count >= 0)
		{
			const FString N = FString::Printf(TEXT("%d"), St.Count);
			float TW = 0.f, TH = 0.f;
			GetTextSize(N, TW, TH, Font, UI * 1.2f);
			// Matt: the count sits in the slot's outer corner (away from the wheel's center), where the
			// button badge toward the center can't cover it: up in the top slot, left in X, right in B.
			const FVector2D B = S + Dirs[I] * R * 0.7f - FVector2D(TW * 0.5f, TH * 0.5f);
			DrawDisc(B + FVector2D(TW * 0.5f, TH * 0.5f), FMath::Max(TW, TH) * 0.62f, FLinearColor(0.04f, 0.09f, 0.15f, 0.85f), 16);
			DrawTextBold(N, B.X, B.Y, St.Count > 0 ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f), Font, UI * 1.2f);
		}
		// The button, as pixel art, toward the wheel's center.
		const FVector2D BP = C + Dirs[I] * (D - R * 0.62f);
		Kit->PadButton(ACMHero::BindButtonName(Binds[I], bPad), BP.X, BP.Y, 12.f * UI, bGray ? 0.75f : 1.f);
		// Memory Charge pips above the sword's slot while charging.
		if (Ability == TEXT("Sword") && Hero->GetChargeProgress() > 0.f)
		{
			const float Charge = Hero->GetChargeProgress();
			for (int32 K = 0; K < 3; ++K)
			{
				const float Fill = FMath::Clamp(Charge - K, 0.f, 1.f);
				DrawCrystal(S.X + (K - 1) * 22.f * UI, S.Y - R - 16.f * UI, 20.f * UI, Fill, Fill >= 1.f && Hero->IsCharging());
			}
		}
	}
	DrawDPad(Hero, C + FVector2D(0, D + R + 74.f * UI), UI);
}

void ACMHUD::DrawDPad(const ACMHero* Hero, const FVector2D& Center, float UI)
{
	// A cross of four small slots around a pixel D-pad; each shows what that direction uses.
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	const ACMPlayerController* CMPC = Cast<ACMPlayerController>(GetOwningPlayerController());
	const bool bPad = CMPC && CMPC->IsUsingGamepad();
	const float Cell = 40.f * UI, Gap = 44.f * UI;
	static const FVector2D Dirs[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
	static const int32 Binds[4] = { ACMHero::BindDUp, ACMHero::BindDRight, ACMHero::BindDDown, ACMHero::BindDLeft };
	UFont* Font = GEngine->GetMediumFont();
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector2D S = Center + Dirs[I] * Gap;
		SlotPos[Binds[I]] = S; SlotHalf[Binds[I]] = Cell * 0.5f;
		const FName Ability = Hero->GetBinding(Binds[I]);
		const ACMHero::FAbilityStatus St = Hero->GetAbilityStatus(Ability);
		const bool bGray = Ability.IsNone() || !St.bKnown || !St.bUsable;
		// HUD glass redesign: small rounded panes of the menu's glass (an empty one is fainter).
		const TArray<FVector2D> Pane = HudRoundBox(S.X - Cell * 0.5f, S.Y - Cell * 0.5f, Cell, Cell, 7.f * UI, 7.f * UI, 4);
		DrawGlassPoly(Pane, UI, Ability.IsNone() ? 0.5f : 1.f, 0.f, false);
		DrawGlassEdge(Pane, UI, Ability.IsNone() ? 0.45f : 0.95f, 0.f);
		if (!Ability.IsNone() && !IsAssigning(Binds[I]))
		{
			const float Pixel = FMath::Max(2.f, FMath::RoundToFloat(Cell / 15.f));
			DrawPixelIcon(Ability, S.X - 6.f * Pixel, S.Y - 6.f * Pixel, Pixel, bGray);
			if (St.Count >= 0)
			{
				const FString N = FString::Printf(TEXT("%d"), St.Count);
				DrawTextBold(N, S.X + Cell * 0.18f, S.Y + Cell * 0.05f, St.Count > 0 ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f), Font, UI * 0.95f);
			}
		}
		if (!bPad && Kit)
		{
			// Keyboard: the number key in the corner.
			Kit->PadButton(ACMHero::BindButtonName(Binds[I], false), S.X - Cell * 0.5f, S.Y - Cell * 0.5f, 8.f * UI, 0.9f);
		}
	}
	if (Kit) { Kit->PadButton(TEXT("DPad"), Center.X, Center.Y, 20.f * UI); }
}

namespace
{
	/** Minimap color for a tile: terrain palette, shaded by height so ledges and cliff steps read. */
	FLinearColor TileColor(TCHAR T, int32 Height, int32 X, int32 Y)
	{
		FLinearColor C;
		switch (T)
		{
		case 'G': C = FLinearColor(0.22f, 0.55f, 0.16f); break;
		case 'g': C = FLinearColor(0.26f, 0.58f, 0.2f); break;
		case 'T': C = FLinearColor(0.15f, 0.45f, 0.12f); break;
		case 'S': case 'X': C = FLinearColor(0.82f, 0.72f, 0.46f); break;
		case 'N': C = FLinearColor(0.3f, 0.24f, 0.2f); break; // the gate tunnel
		case 'D': case 'U': case 'Z': C = FLinearColor(0.55f, 0.4f, 0.24f); break;
		case 'W': C = FLinearColor(0.12f, 0.35f, 0.78f); break;
		case 'w': C = FLinearColor(0.3f, 0.6f, 0.9f); break;
		case 'B': case 'K': C = FLinearColor(0.5f, 0.33f, 0.18f); break;
		case 'E': C = FLinearColor(0.06f, 0.3f, 0.14f); break;
		case 'O': C = FLinearColor(0.55f, 0.56f, 0.58f); break;
		case 'R': C = FLinearColor(0.66f, 0.48f, 0.32f); break;
		case 'P': C = FLinearColor(0.72f, 0.74f, 0.78f); break;
		case 'F': C = FLinearColor(0.42f, 0.27f, 0.13f); break;
		case 'Q': C = FLinearColor(0.58f, 0.58f, 0.6f); break;  // v0.8: the town wall
		case 'M': C = FLinearColor(0.5f, 0.45f, 0.42f); break;  // a scenery building
		case 'V': C = FLinearColor(0.45f, 0.36f, 0.2f); break;  // vegetable plot
		case 'C': C = FLinearColor(0.08f, 0.07f, 0.07f); break;
		case 'Y': return FLinearColor(0.35f, 0.95f, 1.f);
		default: C = FLinearColor(0.3f, 0.3f, 0.3f); break;
		}
		const float Shade = (T == 'W' || T == 'w') ? 1.f : FMath::Clamp(0.72f + 0.07f * Height, 0.6f, 1.25f);
		const float Grain = 0.94f + 0.12f * FMath::Frac(FMath::Sin(X * 12.9898f + Y * 78.233f) * 43758.5453f);
		return FLinearColor(C.R * Shade * Grain, C.G * Shade * Grain, C.B * Shade * Grain, 1.f);
	}
}

FLinearColor CMMapTileColor(TCHAR T, int32 Height, int32 X, int32 Y) { return TileColor(T, Height, X, Y); }

void ACMHUD::DrawBubbles(const ACMGameMode* GM, UCMUIKit* Kit, float UI)
{
	// Small round speech bubbles with a tail, popping in over animals and the like.
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	const float Now = GetWorld()->GetTimeSeconds();
	for (const ACMGameMode::FBubble& B : GM->GetBubbles())
	{
		const AActor* A = B.Actor.Get();
		if (!A || Now > B.End) continue;
		FVector2D SP;
		if (!PC->ProjectWorldLocationToScreen(A->GetActorLocation() + FVector(0, 0, B.Height), SP, true)) continue;
		const float T = FMath::Clamp((Now - B.Start) / 0.2f, 0.f, 1.f);
		const float C1 = 1.70158f, C3 = C1 + 1.f;
		const float Pop = 1.f + C3 * FMath::Pow(T - 1.f, 3.f) + C1 * FMath::Pow(T - 1.f, 2.f);
		const float Alpha = FMath::Clamp((B.End - Now) / 0.3f, 0.f, 1.f);
		const FString S = B.Text.ToString();
		const float Px = Kit->FontPx(3.4f) * FMath::Max(0.2f, Pop);
		const float TW = Kit->TextWidth(S, Px), TH = 7.f * Px;
		const float PadX = 12.f * UI, PadY = 8.f * UI;
		const float W = TW + PadX * 2.f, H = TH + PadY * 2.f;
		const float X = SP.X - W * 0.5f, Y = SP.Y - H - 12.f * UI - (1.f - T) * 10.f * UI;
		const FLinearColor Fill(1.f, 0.98f, 0.92f, 0.95f * Alpha), Edge(0.12f, 0.1f, 0.14f, Alpha);
		Kit->RoundRect(X - 2.f * UI, Y - 2.f * UI, W + 4.f * UI, H + 4.f * UI, H * 0.5f + 2.f * UI, Edge, Edge);
		Kit->RoundRect(X, Y, W, H, H * 0.5f, Fill, Fill);
		// Tail: a little stepped triangle under the bubble.
		for (int32 K = 0; K < 3; ++K)
		{
			const float SW = (6.f - K * 2.f) * UI * 1.5f;
			DrawRect(Edge, SP.X - SW * 0.5f - 2.f * UI, Y + H + K * 3.f * UI, SW + 4.f * UI, 3.f * UI + 2.f * UI);
			DrawRect(Fill, SP.X - SW * 0.5f, Y + H - 1.f * UI + K * 3.f * UI, SW, 3.f * UI + 1.f * UI);
		}
		Kit->Text(S, X + PadX, Y + PadY, Px, FLinearColor(0.15f, 0.12f, 0.18f, Alpha), false);
	}
}

void ACMHUD::DrawTitleCard(const ACMGameMode* GM, UCMUIKit* Kit, float UI)
{
	// A boss's name, big: it bursts in letter by letter from wide spacing with a glowing rule
	// above and below, holds, then fades.
	// v0.7.8: a boss with an art card (Content/BossCards) shows that instead of the plain name.
	if (!GM->GetTitleBoss().IsNone())
	{
		const float CA = GM->GetTitleCardAlpha();
		const FCMBossCard* C = FCMBossCard::Find(GM->GetTitleBoss());
		if (CA < 0.f || !C) { FCMBossCard::WatchSkip(false); return; }
		if (FCMBossCard::WasSkipped()) { const_cast<ACMGameMode*>(GM)->SkipTitleCard(); FCMBossCard::WatchSkip(false); }
		C->Draw(this, Canvas, CA, GM->GetTitleCardExit());
		return;
	}
	const float P = GM->GetTitleCardProgress();
	if (P < 0.f) return;
	const FString Text = GM->GetTitleCard().ToString().ToUpper();
	const float In = FMath::Clamp(P / 0.18f, 0.f, 1.f), Out = FMath::Clamp((1.f - P) / 0.15f, 0.f, 1.f);
	const float A = FMath::Min(In, Out);
	const float Px = Kit->FontPx(8.f);
	const float Spread = (1.f - FMath::SmoothStep(0.f, 1.f, In)) * 40.f * UI;
	const float CW = Kit->TextWidth(TEXT("M"), Px);
	const float TotalW = Kit->TextWidth(Text, Px) + Spread * (Text.Len() - 1);
	const float Y = Canvas->ClipY * 0.38f;
	// Back glow band.
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f * A), 0, Y - 40.f * UI, Canvas->ClipX, 8.f * Px + 80.f * UI);
	const float LineW = (TotalW + 160.f * UI) * FMath::SmoothStep(0.f, 1.f, In);
	const FLinearColor Rule(0.45f, 0.9f, 1.f, 0.9f * A);
	DrawRect(Rule, (Canvas->ClipX - LineW) * 0.5f, Y - 26.f * UI, LineW, 3.f * UI);
	DrawRect(Rule, (Canvas->ClipX - LineW) * 0.5f, Y + 8.f * Px + 22.f * UI, LineW, 3.f * UI);
	float X = (Canvas->ClipX - TotalW) * 0.5f;
	for (int32 I = 0; I < Text.Len(); ++I)
	{
		const FString Ch = Text.Mid(I, 1);
		const float LetterIn = FMath::Clamp(In * 1.6f - I * 0.03f, 0.f, 1.f);
		const float LA = A * LetterIn;
		// Thick dark outline, a cyan glow edge, then the gold-white face.
		// (A thin outline: a thick one would fill the letters' counters.)
		Kit->Text(Ch, X + Px * 0.7f, Y + Px * 0.9f, Px, FLinearColor(0.f, 0.f, 0.03f, 0.8f * LA), false);
		for (int32 OY = -1; OY <= 1; ++OY)
			for (int32 OX = -1; OX <= 1; ++OX)
			{
				if (OX == 0 && OY == 0) continue;
				Kit->Text(Ch, X + OX * Px * 0.28f, Y + OY * Px * 0.28f, Px, FLinearColor(0.02f, 0.05f, 0.14f, LA), false);
			}
		Kit->Text(Ch, X, Y - Px * 0.22f, Px, FLinearColor(0.4f, 0.9f, 1.f, LA), false);
		Kit->Text(Ch, X, Y, Px, FLinearColor(1.f, 0.93f, 0.7f, LA), false);
		X += Kit->TextWidth(Ch, Px) + Spread;
	}
	(void)CW;
}

void ACMHUD::DrawCineTitle(UCMUIKit* Kit, float UI)
{
	// v0.8.0 (Matt): a region's name, large, written in letter by letter over the intro's camera
	// pan, every letter rising and brightening into place; then all of them fade together.
	const ACMCinematic* Cine = ACMCinematic::Find(this);
	const float TT = Cine ? Cine->GetTitleTime() : -1.f;
	if (TT < 0.f) return;
	const FString Text = Cine->GetTitle();
	const float FadeAt = Cine->TitleFadeAt();
	const float Out = 1.f - FMath::Clamp((TT - FadeAt) / ACMCinematic::TitleFadeLen, 0.f, 1.f);
	const float Px = Kit->FontPx(9.f);
	const float Gap = 10.f * UI; // letters set a little apart
	const float TotalW = Kit->TextWidth(Text, Px) + Gap * FMath::Max(0, Text.Len() - 1);
	const float Y = Canvas->ClipY * 0.66f;
	float X = (Canvas->ClipX - TotalW) * 0.5f;
	// A soft dark band behind, and a thin glowing rule that draws out under the letters as they come.
	const float Written = FMath::Clamp(TT * ACMCinematic::LetterRate / FMath::Max(1, Text.Len()), 0.f, 1.f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.28f * Out * FMath::Min(1.f, TT * 3.f)), 0, Y - 34.f * UI, Canvas->ClipX, 8.f * Px + 68.f * UI);
	const float RuleW = (TotalW + 120.f * UI) * FMath::SmoothStep(0.f, 1.f, Written);
	DrawRect(FLinearColor(1.f, 0.85f, 0.5f, 0.85f * Out), (Canvas->ClipX - RuleW) * 0.5f, Y + 8.f * Px + 18.f * UI, RuleW, 2.f * UI);
	for (int32 I = 0; I < Text.Len(); ++I)
	{
		const FString Ch = Text.Mid(I, 1);
		const float LetterIn = FMath::Clamp((TT - I / ACMCinematic::LetterRate) / 0.35f, 0.f, 1.f);
		const float E = FMath::SmoothStep(0.f, 1.f, LetterIn);
		const float LA = E * Out;
		const float Rise = (1.f - E) * 14.f * UI;
		if (LA > 0.f)
		{
			Kit->Text(Ch, X + Px * 0.8f, Y + Rise + Px * 1.f, Px, FLinearColor(0.f, 0.f, 0.03f, 0.75f * LA), false);
			for (int32 OY = -1; OY <= 1; ++OY)
				for (int32 OX = -1; OX <= 1; ++OX)
				{
					if (OX == 0 && OY == 0) continue;
					Kit->Text(Ch, X + OX * Px * 0.3f, Y + Rise + OY * Px * 0.3f, Px, FLinearColor(0.05f, 0.03f, 0.02f, 0.9f * LA), false);
				}
			// A warm glow edge that flares as the letter arrives, then the cream-gold face.
			const float Flare = 1.f - E;
			Kit->Text(Ch, X, Y + Rise - Px * 0.22f, Px, FLinearColor(1.f, 0.7f + 0.3f * Flare, 0.35f + 0.6f * Flare, LA), false);
			Kit->Text(Ch, X, Y + Rise, Px, FLinearColor(1.f, 0.95f, 0.82f, LA), false);
		}
		X += Kit->TextWidth(Ch, Px) + Gap;
	}
}

float ACMHUD::DrawClock(float X, float Y, float UI)
{
	// The time of day on a small glass tab, with a sun or a moon (under the gold and EXP).
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	if (!Kit) return 0.f;
	Kit->Begin(Canvas);
	const float Hour = ACMDayNight::GetHour(this);
	const FString T = ACMDayNight::FormatHour(Hour);
	const float Px = Kit->FontPx(2.25f);
	const float TW = Kit->TextWidth(T, Px);
	const float W = TW + 58.f * UI, H = 34.f * UI;
	Kit->Glass(X, Y, W, H, 0.9f, 0.f, 9.f * UI);
	const bool bNight = Hour >= 19.5f || Hour < 5.5f;
	const FVector2D IC(X + 19.f * UI, Y + H * 0.5f);
	if (bNight)
	{
		DrawDisc(IC, 9.f * UI, FLinearColor(0.92f, 0.94f, 1.f), 16);
		DrawDisc(IC + FVector2D(4.5f, -3.5f) * UI, 8.f * UI, FLinearColor(0.06f, 0.09f, 0.16f, 0.95f), 16);
	}
	else
	{
		for (int32 K = 0; K < 8; ++K)
		{
			const float A = K * PI / 4.f;
			const FVector2D D(FMath::Cos(A), FMath::Sin(A));
			HLine(IC.X + D.X * 10.f * UI, IC.Y + D.Y * 10.f * UI, IC.X + D.X * 13.f * UI, IC.Y + D.Y * 13.f * UI, FLinearColor(1.f, 0.8f, 0.3f), 2.f * UI);
		}
		DrawDisc(IC, 8.f * UI, FLinearColor(1.f, 0.85f, 0.3f), 16);
	}
	Kit->Text(T, X + 38.f * UI, Y + (H - 8.f * Px) * 0.5f, Px, UCMUIKit::TextColor);
	return H;
}

void ACMHUD::DrawMinimap(const ACMHero* Hero, float UI)
{
	// HUD glass redesign (Matt): a round map in a frame of the menu's glass. Options > Game >
	// Minimap picks Large, Small or Off. The edge tiles are cut to the circle, so its inner edge is
	// a clean line instead of a staircase of whole tiles.
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	const int32 Size = GI ? FMath::Clamp(GI->MinimapSize, 0, 2) : 1;
	if (Size == 2) return;
	const float R = (Size == 0 ? 78.f : 115.f) * UI; // the map's radius
	const float Pad = 8.f * UI;
	const FVector2D C(Canvas->ClipX - 34.f * UI - Pad - R, Canvas->ClipY - 34.f * UI - Pad - R);
	auto Circle = [&C](float Rad, int32 Seg) { TArray<FVector2D> P; for (int32 K = 0; K < Seg; ++K) { const float Ang = K * 2.f * PI / Seg; P.Add(C + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rad); } return P; };
	const TArray<FVector2D> Frame = Circle(R + Pad, 72);
	const TArray<FVector2D> Window = Circle(R, 72);
	if (bShadowPass) { DrawPoly(Frame, FLinearColor::Black); return; }
	DrawGlassPoly(Frame, UI, 0.95f, 0.f, true);
	DrawPoly(Window, FLinearColor(0.04f, 0.06f, 0.09f, 0.92f));

	Area = ACMArea::Current(this); // v0.7.9: the region the hero is in

	// The map turns with the camera: screen-up is the direction the camera looks.
	const float Yaw = FMath::DegreesToRadians(Hero->GetCameraYaw());
	const FVector2D Fwd(FMath::Cos(Yaw), FMath::Sin(Yaw)), Right(-FMath::Sin(Yaw), FMath::Cos(Yaw));
	const FVector HeroLoc = Hero->GetActorLocation();
	const float Scale = R / (MinimapWorldWidth * 0.5f);
	auto ToScreen = [&](float WX, float WY) { const FVector2D D(WX - HeroLoc.X, WY - HeroLoc.Y); return C + FVector2D(FVector2D::DotProduct(D, Right), -FVector2D::DotProduct(D, Fwd)) * Scale; };
	auto Inside = [&](const FVector2D& P, float Margin) { return FVector2D::Distance(P, C) <= R - Margin; };

	if (const ACMArea* A = Area.Get())
	{
		// One chunky block per tile.
		const FCMTileMap& Map = A->GetMap();
		const FVector Origin = A->GetActorLocation();
		const float TS = CMWorld::TileSize;
		const FIntPoint HT = A->WorldToTile(HeroLoc);
		const int32 Reach = FMath::CeilToInt(MinimapWorldWidth * 0.5f / TS) + 2;
		const TArray<CMWorld::FHouse>& Houses = A->GetHouses();
		static const FLinearColor Roofs[3] = { FLinearColor(0.7f, 0.22f, 0.17f), FLinearColor(0.16f, 0.5f, 0.55f), FLinearColor(0.38f, 0.42f, 0.52f) };
		TArray<FCanvasUVTri> Tris;
		Tris.Reserve(Reach * Reach * 8);
		const float TileHalf = TS * Scale * 0.71f; // a tile's half-diagonal on screen
		for (int32 TY = HT.Y - Reach; TY <= HT.Y + Reach; ++TY)
			for (int32 TX = HT.X - Reach; TX <= HT.X + Reach; ++TX)
			{
				const float WX = Origin.X + (TX + 0.5f) * TS, WY = Origin.Y + (TY + 0.5f) * TS;
				const FVector2D Center = ToScreen(WX, WY);
				if (FVector2D::Distance(Center, C) > R + TileHalf) continue;
				const TCHAR T = Map.TerrainAt(TX, TY);
				FLinearColor Col = A->IsHiddenSecretTile(TX, TY) ? TileColor('R', 6, TX, TY) : TileColor(T, Map.HeightAt(TX, TY), TX, TY);
				if (T == 'H')
				{
					for (const CMWorld::FHouse& Hs : Houses)
					{
						if (TX >= Hs.Min.X && TX <= Hs.Max.X && TY >= Hs.Min.Y && TY <= Hs.Max.Y)
						{
							Col = Roofs[Hs.Style % 3] * (((TX + TY) & 1) ? 0.92f : 1.f);
							Col.A = 1.f;
							break;
						}
					}
				}
				const FLinearColor Ic = Ink(Col);
				const float X0 = Origin.X + TX * TS, Y0 = Origin.Y + TY * TS;
				TArray<FVector2D> Q = { ToScreen(X0, Y0), ToScreen(X0 + TS, Y0), ToScreen(X0 + TS, Y0 + TS), ToScreen(X0, Y0 + TS) };
				// Tiles near the edge are cut to the window; the rest go in whole.
				const bool bWhole = Inside(Center, TileHalf + 1.f);
				if (!bWhole) { Q = HudClipConvex(Q, Window); }
				for (int32 I = 1; I + 1 < Q.Num(); ++I)
				{
					FCanvasUVTri Tri;
					Tri.V0_Pos = Q[0]; Tri.V1_Pos = Q[I]; Tri.V2_Pos = Q[I + 1];
					Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = Ic;
					Tris.Add(Tri);
				}
			}
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = HudAlpha < 0.999f ? SE_BLEND_Translucent : SE_BLEND_Opaque;
		Canvas->DrawItem(Item);
	}

	// Enemies as red blocks, villagers as white blocks.
	auto Block = [&](const FVector& World, const FLinearColor& Col)
	{
		const FVector2D P = ToScreen(World.X, World.Y);
		if (!Inside(P, 8.f * UI)) return;
		const float S = 4.f * UI;
		HRect(FLinearColor(0, 0, 0, 0.85f), P.X - S - 1.5f * UI, P.Y - S - 1.5f * UI, 2.f * S + 3.f * UI, 2.f * S + 3.f * UI);
		HRect(Col, P.X - S, P.Y - S, 2.f * S, 2.f * S);
	};
	for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { Block(It->GetActorLocation(), FLinearColor::White); }
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead()) { Block(It->GetActorLocation(), FLinearColor(1.f, 0.12f, 0.1f)); }
	}

	// Hero: a gold arrow pointing where he faces.
	const FVector Facing = Hero->GetFacing();
	FVector2D F(FVector2D::DotProduct(FVector2D(Facing.X, Facing.Y), Right), -FVector2D::DotProduct(FVector2D(Facing.X, Facing.Y), Fwd));
	F = F.IsNearlyZero() ? FVector2D(0, 1) : F.GetSafeNormal();
	const FVector2D Side(-F.Y, F.X);
	const TArray<FVector2D> Arrow = { C + F * 12.f * UI, C - F * 7.f * UI + Side * 8.f * UI, C - F * 3.f * UI, C - F * 7.f * UI - Side * 8.f * UI };
	TArray<FVector2D> Shadow;
	for (const FVector2D& P : Arrow) { Shadow.Add(P + FVector2D(1.5f, 1.5f) * UI); }
	DrawPoly({ Shadow[0], Shadow[1], Shadow[2] }, FLinearColor(0, 0, 0, 0.7f));
	DrawPoly({ Shadow[0], Shadow[2], Shadow[3] }, FLinearColor(0, 0, 0, 0.7f));
	DrawPoly({ Arrow[0], Arrow[1], Arrow[2] }, FLinearColor(1.f, 0.8f, 0.2f));
	DrawPoly({ Arrow[0], Arrow[2], Arrow[3] }, FLinearColor(0.9f, 0.62f, 0.1f));

	// The window's inner edge: a thin glass line over the cut tiles, and a faint inner shade.
	DrawBand(Window, FLinearColor(0.f, 0.02f, 0.05f, 0.35f), 4.f * UI);
	DrawGlassEdge(Window, UI, 0.9f, 0.f);

	// North marker rides the frame as the camera turns.
	const FVector2D North = FVector2D(FVector2D::DotProduct(FVector2D(0, -1), Right), -FVector2D::DotProduct(FVector2D(0, -1), Fwd)).GetSafeNormal();
	const FVector2D NPC = C + North * (R + Pad * 0.5f);
	const float NR = 11.f * UI;
	TArray<FVector2D> NDisc;
	for (int32 K = 0; K < 16; ++K) { const float Ang = K * 2.f * PI / 16.f; NDisc.Add(NPC + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * NR); }
	DrawGlassPoly(NDisc, UI, 1.f, 0.35f);
	DrawPoly(HudGrow(NDisc, -2.f * UI), FLinearColor(0.04f, 0.08f, 0.14f, 0.55f));
	if (UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr)
	{
		Kit->Begin(Canvas);
		const float Px = Kit->FontPx(1.75f);
		Kit->TextCentered(TEXT("N"), NPC.X + 0.5f * Px, NPC.Y - 4.f * Px, Px, FLinearColor(1.f, 0.92f, 0.65f));
	}
}

// -------------------------------------------------------------------------------------------------

void ACMHUD::BeginPlay()
{
	Super::BeginPlay();
	Menu = NewObject<UCMMenu>(this);
	Menu->Init(this);
}

void ACMHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	DrawHUDBody();
	DrawShaderProgress();
}

void ACMHUD::DrawShaderProgress()
{
	// Pipeline states the GPU still has to build: precache requests (materials meeting new meshes)
	// plus any left from the bundled pipeline cache. Until they finish, the first frames that use
	// them hitch, so show it rather than leave the player guessing.
	const int32 N = PipelineStateCache::NumActivePrecompileRequests() + (int32)FShaderPipelineCache::NumPrecompilesRemaining();
	const float Now = GetWorld()->GetRealTimeSeconds();
	if (N > CVarShaderMin.GetValueOnGameThread())
	{
		if (ShaderShownAt < 0.f) { ShaderShownAt = Now; ShaderPeak = 0; }
		ShaderPeak = FMath::Max(ShaderPeak, N);
		ShaderDoneAt = -1.f;
	}
	else if (ShaderShownAt >= 0.f && ShaderDoneAt < 0.f) { ShaderDoneAt = Now; }
	if (ShaderShownAt < 0.f) return;
	// Linger a moment at 100 % so it reads as finished, then go.
	if (ShaderDoneAt >= 0.f && Now - ShaderDoneAt > 1.2f) { ShaderShownAt = -1.f; ShaderDoneAt = -1.f; return; }
	// Don't flash up for a handful that clear in a blink.
	if (Now - ShaderShownAt < 0.4f && ShaderDoneAt < 0.f) return;
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	if (!Kit) return;
	Kit->Begin(Canvas);
	const float S = Kit->Scale();
	const float Frac = ShaderDoneAt >= 0.f ? 1.f : FMath::Clamp(1.f - (float)N / FMath::Max(1, ShaderPeak), 0.f, 1.f);
	const float Fade = ShaderDoneAt >= 0.f ? FMath::Clamp(1.f - (Now - ShaderDoneAt - 0.7f) / 0.5f, 0.f, 1.f) : 1.f;
	const float W = 340.f * S, H = 54.f * S, X = Canvas->ClipX - W - 24.f * S, Y = Canvas->ClipY - H - 24.f * S;
	Kit->RoundRect(X, Y, W, H, 10.f * S, FLinearColor(0.03f, 0.07f, 0.12f, 0.82f * Fade), FLinearColor(0.02f, 0.04f, 0.08f, 0.88f * Fade));
	const FString Label = ShaderDoneAt >= 0.f ? FString(TEXT("Shaders ready")) : FString::Printf(TEXT("Preparing shaders  %d%%"), FMath::RoundToInt(Frac * 100.f));
	Kit->Text(Label, X + 16.f * S, Y + 8.f * S, Kit->FontPx(2.f), FLinearColor(0.85f, 0.95f, 1.f, Fade));
	const float BX = X + 16.f * S, BY = Y + H - 16.f * S, BW = W - 32.f * S, BH = 6.f * S;
	Kit->Rect(BX, BY, BW, BH, FLinearColor(1.f, 1.f, 1.f, 0.12f * Fade));
	Kit->Rect(BX, BY, BW * Frac, BH, FLinearColor(0.45f, 0.85f, 1.f, 0.95f * Fade));
}

void ACMHUD::DrawHUDBody()
{
	const float UI = FMath::Clamp(Canvas->ClipY / 1080.f, 0.6f, 2.5f);

	ACMHero* MenuHero = Cast<ACMHero>(GetOwningPawn());
	if (MenuHero)
	{
		TickAssignments(MenuHero, FMath::Min((float)FApp::GetDeltaTime(), 0.05f));
		TickCoin(MenuHero, FMath::Min((float)FApp::GetDeltaTime(), 0.05f));
	}
	// Full menus draw over the game. v0.7.8: the HUD stays on screen behind them (not on the title
	// screens), a little dimmed, so assignments can be seen landing in their slots.
	if (Menu && Menu->IsOpen())
	{
		if (MenuHero && !Menu->IsTitle() && !MenuHero->bCutsceneLock) { DrawHudWidgets(MenuHero, UI, 0.9f); }
		Menu->Draw(Canvas);
		if (MenuHero && !Menu->IsTitle()) { DrawAssignments(UI); }
		return;
	}
	// The Hero Animation Stage replaces the game HUD with its own overlay.
	if (ACMAnimStage* Stage = ACMAnimStage::Get(GetWorld()))
	{
		Stage->DrawOverlay(Canvas, Menu ? Menu->GetKit() : nullptr);
		return;
	}

	ACMHero* Hero = Cast<ACMHero>(GetOwningPawn());
	// v0.8.0 lock-on: a gold ring on the ground round the locked enemy, and stagger arcs over big ones.
	if (Hero && !Hero->bCutsceneLock)
	{
		DrawLockRing(Hero);
		DrawStaggerArcs(Hero);
	}
	// Scripted scenes: black bars slide in top and bottom and the HUD steps aside.
	{
		const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f) / FMath::Max(0.05f, GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation());
		const ACMCinematic* Cine = ACMCinematic::Find(this);
		const bool bBars = (Hero && Hero->bCutsceneLock) || (Cine && Cine->WantsLetterbox());
		Letterbox = FMath::FInterpConstantTo(Letterbox, bBars ? 1.f : 0.f, Dt, 2.5f);
	}
	if (Hero && Letterbox < 0.5f)
	{
		// v0.7.8: Options > HUD display. On: always. Off: hidden (prompts, messages, dialogue and
		// menus still show). Dynamic: fades out after a few quiet seconds, back in when it matters.
		const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		const int32 Mode = GI ? GI->HudMode : 0;
		TrackActivity(Hero);
		const double NowT = GetWorld()->GetRealTimeSeconds();
		const float Want = Mode == 1 ? 0.f : Mode == 2 ? ((NowT - LastActivity) < 4.0 ? 1.f : 0.f) : 1.f;
		const float Dtr = FMath::Min((float)FApp::GetDeltaTime(), 0.05f);
		HudShown = FMath::FInterpConstantTo(HudShown, Want, Dtr, Want > HudShown ? 6.f : 1.1f); // quick in, gentle out
		if (HudShown > 0.002f) { DrawHudWidgets(Hero, UI, FMath::SmoothStep(0.f, 1.f, HudShown)); }
	}
	if (Hero) { DrawAssignments(UI); }

	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	if (Kit) { Kit->Begin(Canvas); }
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (Letterbox > 0.f)
	{
		const float BarH = Canvas->ClipY * 0.11f * FMath::SmoothStep(0.f, 1.f, Letterbox);
		DrawRect(FLinearColor::Black, 0, 0, Canvas->ClipX, BarH);
		DrawRect(FLinearColor::Black, 0, Canvas->ClipY - BarH, Canvas->ClipX, BarH);
	}
	if (GM && Kit) { DrawTitleCard(GM, Kit, UI); }
	if (Kit) { DrawCineTitle(Kit, UI); }
	if (GM)
	{
		const FLinearColor F = GM->GetScreenFlash();
		if (F.A > 0.f) { DrawRect(F, 0, 0, Canvas->ClipX, Canvas->ClipY); }
	}

	// Centered message on a small glass panel.
	if (GM && Kit)
	{
		const float A = GM->GetMessageAlpha();
		if (A > 0.f)
		{
			const FString Msg = GM->GetMessage().ToString();
			const float Px = Kit->FontPx(3.f);
			const float TW = Kit->TextWidth(Msg, Px);
			const float X = (Canvas->ClipX - TW) * 0.5f, Y = Canvas->ClipY * 0.2f;
			Kit->Glass(X - 32.f * UI, Y - 18.f * UI, TW + 64.f * UI, 8.f * Px + 36.f * UI, A);
			Kit->Text(Msg, X, Y, Px, FLinearColor(1.f, 1.f, 1.f, A));
		}
	}

	// Dialogue box (drawn by the menu in the same glass style), or the interaction prompt.
	if (GM && GM->IsDialogueOpen())
	{
		if (Menu) { Menu->Draw(Canvas); }
		return;
	}
	if (Menu) { Menu->Draw(Canvas); } // keeps the menu's per-frame state (title check, blur fade) running
	if (Hero && Kit) { DrawInteractPrompt(Hero, Kit, UI); }
	if (GM && Kit) { DrawBubbles(GM, Kit, UI); }
	// (The controls list lives in Options > Controls; nothing is printed over the game.)
}

void ACMHUD::DrawHudWidgets(ACMHero* Hero, float UI, float Alpha)
{
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	// v0.7.8 (Matt): a soft drop shadow under the whole HUD, so it reads over bright grass and water.
	// The widgets are drawn first as a dark shadow (twice, a little apart, for a soft edge), then as normal.
	const float ShA = CVarHudShadowOpacity.GetValueOnGameThread();
	if (ShA > 0.f && Kit)
	{
		const float Off = CVarHudShadowOffset.GetValueOnGameThread() * UI;
		const bool bBlur = CVarHudShadowBlur.GetValueOnGameThread() > 0.f;
		bShadowPass = true;
		// v0.8.0 (Matt: noticeably stronger): three passes, a wide soft halo, a mid pass and a tight dark core.
		static const float PassK[3] = { 1.8f, 1.15f, 0.6f };
		static const float PassA[3] = { 0.35f, 0.6f, 0.9f };
		for (int32 Pass = 0; Pass < (bBlur ? 3 : 1); ++Pass)
		{
			const float K = bBlur ? PassK[Pass] : 1.f;
			UCMUIKit::ShadowA = FMath::Min(1.f, bBlur ? ShA * PassA[Pass] : ShA);
			Canvas->Canvas->PushRelativeTransform(FTranslationMatrix(FVector(Off * 0.6f * K, Off * K, 0.f)));
			Kit->Begin(Canvas);
			DrawHudWidgetsPass(Hero, UI, Alpha);
			Canvas->Canvas->PopTransform();
		}
		UCMUIKit::ShadowA = 0.f;
		bShadowPass = false;
	}
	if (Kit) { Kit->Begin(Canvas); }
	DrawHudWidgetsPass(Hero, UI, Alpha);
}

void ACMHUD::DrawHudWidgetsPass(ACMHero* Hero, float UI, float Alpha)
{
	UCMUIKit* Kit = Menu ? Menu->GetKit() : nullptr;
	HudAlpha = Alpha;
	UCMUIKit::AlphaMul = Alpha;
	// HP, MP and ST vials, bottom left. Each vial's height follows its maximum, so a hero with
	// more HP than MP has a taller HP vial.
	const float HW = 26.f * UI;
	const float Bottom = Canvas->ClipY - 62.f * UI;
	auto VialH = [&](float Max) { return Canvas->ClipY * FMath::Clamp(0.08f + Max * 0.0035f, 0.14f, 0.38f); };
	const float X1 = 30.f * UI + HW, X2 = X1 + 2.f * HW + 18.f * UI, X3 = X2 + 2.f * HW + 18.f * UI;
	DrawVial(0, X1, Bottom - VialH(Hero->MaxHealth), Bottom, HW, Hero->GetHealthFraction(), HPLiquid, TEXT("HP"), UI);
	DrawVial(1, X2, Bottom - VialH(Hero->MaxMP), Bottom, HW, Hero->MP / FMath::Max(1.f, Hero->MaxMP), MPLiquid, TEXT("MP"), UI);
	DrawVial(2, X3, Bottom - VialH(Hero->MaxStamina), Bottom, HW, Hero->Stamina / FMath::Max(1.f, Hero->MaxStamina), STLiquid, TEXT("ST"), UI);
	DrawCounters(Hero, X3 + HW + 30.f * UI, Bottom + 17.f * UI, UI);
	DrawActionWheel(Hero, UI);
	DrawMinimap(Hero, UI);
	HudAlpha = 1.f;
	UCMUIKit::AlphaMul = 1.f;
	if (Kit) { Kit->Begin(Canvas); }
}

void ACMHUD::TrackActivity(const ACMHero* Hero)
{
	// A signature of everything the HUD shows; any change, a fight nearby, or the shield, charge or
	// lock-on in use keeps it on screen. Stamina is rounded so a full bar idling does not count.
	uint32 H = 0;
	auto Mix = [&H](int32 V) { H = HashCombineFast(H, GetTypeHash(V)); };
	Mix(FMath::RoundToInt(Hero->Health * 4.f)); Mix(FMath::RoundToInt(Hero->MP * 4.f)); Mix(FMath::RoundToInt(Hero->Stamina));
	Mix(Hero->Arrows); Mix(Hero->Potions); Mix(Hero->Herbs); Mix(Hero->Gold); Mix(Hero->Shards);
	for (int32 I = 0; I < ACMHero::NumBinds; ++I) { H = HashCombineFast(H, GetTypeHash(Hero->GetBinding(I))); }
	bool bBusy = Hero->GetLockTarget() != nullptr || Hero->GetChargeProgress() > 0.f || Hero->IsBlocking();
	if (!bBusy)
	{
		for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead() && FVector::DistSquared(It->GetActorLocation(), Hero->GetActorLocation()) < FMath::Square(1200.f)) { bBusy = true; break; }
		}
	}
	if (H != LastSignature || bBusy) { LastActivity = GetWorld()->GetRealTimeSeconds(); }
	LastSignature = H;
}

void ACMHUD::TickAssignments(const ACMHero* Hero, float Dt)
{
	for (int32 I = 0; I < ACMHero::NumBinds && I < 8; ++I)
	{
		const FName Now = Hero->GetBinding(I);
		if (ShownBind[I] != Now)
		{
			// Something new on this button: it flies in from the menu box it came from.
			if (!Now.IsNone() && Menu && Menu->IsOpen() && !Menu->IsTitle())
			{
				FAssignFX& F = Assign[I];
				F.T = 0.f;
				F.Icon = Now;
				F.Old = ShownBind[I];
				F.From = Menu->AssignSource.X >= 0.f ? Menu->AssignSource : FVector2D(Canvas ? Canvas->ClipX * 0.5f : 800.f, Canvas ? Canvas->ClipY * 0.5f : 450.f);
				LastActivity = GetWorld()->GetRealTimeSeconds();
			}
			ShownBind[I] = Now;
		}
		if (Assign[I].T >= 0.f)
		{
			const float Before = Assign[I].T;
			Assign[I].T += Dt;
			if (Before < AssignTime && Assign[I].T >= AssignTime) { CMSfx::Play(this, TEXT("UIConfirm"), 0.3f, 1.6f, 0.03f); } // a soft click as it lands
			if (Assign[I].T > AssignTime + 0.3f) { Assign[I].T = -1.f; }
		}
	}
}

void ACMHUD::TickCoin(const ACMHero* Hero, float Dt)
{
	// A new hero (a load, a respawn) or the title screen just takes the count as it is: no "+N".
	if (CoinHero.Get() != Hero || (Menu && Menu->IsTitle()))
	{
		CoinHero = Hero;
		CoinSeen = Hero->Gold;
		CoinHopT = CoinPopT = -1.f;
		return;
	}
	const int32 Gained = Hero->Gold - CoinSeen;
	CoinSeen = Hero->Gold;
	if (Gained > 0)
	{
		if (GetCoinPopAmount() > 0)
		{
			// Still up: add to it, keep it full and rising from where it is, and give it a kick.
			CoinPopAmount += Gained;
			CoinPopT = FMath::Min(CoinPopT, 0.12f);
			CoinPopBump = 1.f;
		}
		else
		{
			CoinPopAmount = Gained;
			CoinPopT = 0.f;
			CoinPopRise = 0.f;
			CoinPopBump = 0.f;
		}
		// Hop again unless it is still on the way up from the last one.
		if (CoinHopT < 0.f || CoinHopT > CoinHopTime * 0.45f) { CoinHopT = 0.f; }
	}
	if (CoinHopT >= 0.f) { CoinHopT += Dt; if (CoinHopT >= CoinHopTime) { CoinHopT = -1.f; } }
	if (CoinPopT >= 0.f)
	{
		CoinPopT += Dt;
		CoinPopRise = FMath::FInterpTo(CoinPopRise, 1.f, Dt, 3.5f);
		CoinPopBump = FMath::Max(0.f, CoinPopBump - Dt * 5.f);
		if (CoinPopT >= CoinPopLife) { CoinPopT = -1.f; CoinPopAmount = 0; }
	}
}

void ACMHUD::DrawAssignments(float UI)
{
	if (!Canvas) return;
	for (int32 I = 0; I < 8; ++I)
	{
		const FAssignFX& F = Assign[I];
		if (F.T < 0.f || SlotHalf[I] <= 0.f) continue;
		const FVector2D To = SlotPos[I];
		const float Pixel = FMath::Max(2.f, FMath::RoundToFloat(SlotHalf[I] * 0.16f));
		// The old one is pushed out: it drops and fades over the first part.
		if (!F.Old.IsNone() && F.T < 0.2f)
		{
			const float K = F.T / 0.2f;
			HudAlpha = 1.f - K;
			DrawPixelIcon(F.Old, To.X - 6.f * Pixel, To.Y - 6.f * Pixel + K * SlotHalf[I], Pixel, true);
			HudAlpha = 1.f;
		}
		auto PosAt = [&](float P) -> TPair<FVector2D, float>
		{
			P = FMath::Clamp(P, 0.f, 1.f);
			// Back-out easing: overshoots the slot a little and settles.
			const float C1 = 1.70158f, C3 = C1 + 1.f;
			const float E = 1.f + C3 * FMath::Pow(P - 1.f, 3.f) + C1 * FMath::Pow(P - 1.f, 2.f);
			const FVector2D Pos = FMath::Lerp(F.From, To, E);
			const float Scale = FMath::Lerp(2.2f, 1.f, E); // zooms in from big to the slot's size
			return TPair<FVector2D, float>(Pos, Scale);
		};
		const float P = F.T / AssignTime;
		if (P < 1.f)
		{
			// After-images trailing behind, fainter and smaller.
			for (int32 K = 4; K >= 1; --K)
			{
				const auto Q = PosAt(P - K * 0.07f);
				const float Px = Pixel * Q.Value;
				HudAlpha = 0.45f * (1.f - K / 5.f);
				DrawPixelIcon(F.Icon, Q.Key.X - 6.f * Px, Q.Key.Y - 6.f * Px, Px, false);
			}
			HudAlpha = 1.f;
		}
		const auto Q = PosAt(P);
		const float Px = Pixel * (P < 1.f ? Q.Value : 1.f);
		DrawPixelIcon(F.Icon, Q.Key.X - 6.f * Px, Q.Key.Y - 6.f * Px, Px, false);
		// Landing: a flash ring and four sparkles.
		if (P >= 1.f)
		{
			const float L = FMath::Clamp((F.T - AssignTime) / 0.3f, 0.f, 1.f);
			const float RR = SlotHalf[I] * (1.f + 0.8f * L);
			DrawRing(To, RR - 3.f * UI, RR, FLinearColor(0.85f, 1.f, 1.f, 0.8f * (1.f - L)), 32);
			for (int32 K = 0; K < 4; ++K)
			{
				const float A = K * PI * 0.5f + PI * 0.25f;
				const FVector2D SP = To + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (SlotHalf[I] * (0.9f + 0.9f * L));
				const float SR = (6.f - 4.f * L) * UI;
				DrawPoly({ SP + FVector2D(0, -SR), SP + FVector2D(SR * 0.4f, 0), SP + FVector2D(0, SR), SP + FVector2D(-SR * 0.4f, 0) }, FLinearColor(1.f, 0.95f, 0.7f, 1.f - L));
			}
		}
	}
}

void ACMHUD::DrawInteractPrompt(const ACMHero* Hero, UCMUIKit* Kit, float UI)
{
	// A small button with the action beside it, floating above whatever A / E would use. It pops
	// in with a little overshoot and fades out when you walk away.
	const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f);
	const FText Prompt = Hero->GetInteractPrompt();
	const AActor* Target = Prompt.IsEmpty() ? nullptr : Hero->GetInteractTarget();
	if (Target != PromptActor.Get())
	{
		if (Target) { PromptActor = Target; PromptPop = 0.f; PromptText = Prompt.ToString(); }
	}
	if (Target)
	{
		PromptWorld = Hero->GetInteractPromptLocation();
		PromptText = Prompt.ToString();
		PromptPop = FMath::Min(1.f, PromptPop + Dt / 0.22f);
		PromptAlpha = FMath::Min(1.f, PromptAlpha + Dt / 0.12f);
	}
	else
	{
		PromptAlpha = FMath::Max(0.f, PromptAlpha - Dt / 0.18f);
		if (PromptAlpha <= 0.f) { PromptActor = nullptr; }
	}
	if (PromptAlpha <= 0.f || PromptText.IsEmpty()) return;
	FVector2D SP;
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !PC->ProjectWorldLocationToScreen(PromptWorld, SP, true)) return;
	// Back-out ease: grows past full size, then settles.
	const float T = PromptPop, C1 = 1.70158f, C3 = C1 + 1.f;
	const float Pop = 1.f + C3 * FMath::Pow(T - 1.f, 3.f) + C1 * FMath::Pow(T - 1.f, 2.f);
	const float A = PromptAlpha;
	const float Px = Kit->FontPx(2.6f);
	const float TW = Kit->TextWidth(PromptText, Px);
	const float BR = 19.f * UI * Pop;
	const float Gap = 8.f * UI;
	const float Total = BR * 2.f + Gap + TW;
	const FVector2D BC(SP.X - Total * 0.5f + BR, SP.Y - 8.f * UI * (1.f - T));
	const ACMPlayerController* CMPC = Cast<ACMPlayerController>(PC);
	const bool bPad = CMPC && CMPC->IsUsingGamepad();
	// The button as pixel art (A on a gamepad, an E keycap on the keyboard).
	Kit->PadButton(bPad ? TEXT("A") : TEXT("E"), BC.X, BC.Y, BR, A);
	// The action, in the pixel font with a drop shadow so it reads on any background.
	Kit->Text(PromptText, BC.X + BR + Gap, BC.Y - 4.f * Px, Px, FLinearColor(1.f, 1.f, 1.f, A), true);
}

TArray<FString> ACMHUD::WrapText(const FString& Text, UFont* Font, float Scale, float MaxWidth)
{
	TArray<FString> Words, Lines;
	Text.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	for (const FString& W : Words)
	{
		const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
		float TW = 0.f, TH = 0.f;
		GetTextSize(Try, TW, TH, Font, Scale);
		if (TW > MaxWidth && !Line.IsEmpty()) { Lines.Add(Line); Line = W; }
		else { Line = Try; }
	}
	if (!Line.IsEmpty()) { Lines.Add(Line); }
	return Lines;
}

void ACMHUD::DrawDialogue(const ACMGameMode* GM, float UI)
{
	UFont* Font = GEngine->GetMediumFont();
	const float W = FMath::Min(980.f * UI, Canvas->ClipX - 80.f * UI);
	const float H = 196.f * UI;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = Canvas->ClipY - H - 40.f * UI;
	DrawPanel(X, Y, W, H);

	// Speaker name tab.
	const FString Speaker = GM->GetDialogueSpeaker().ToString();
	float SW = 0.f, SH = 0.f;
	GetTextSize(Speaker, SW, SH, Font, UI * 1.35f);
	DrawPanel(X + 24.f * UI, Y - SH - 14.f * UI, SW + 32.f * UI, SH + 14.f * UI);
	DrawTextShadow(Speaker, X + 40.f * UI, Y - SH - 7.f * UI, FLinearColor(1.f, 0.85f, 0.45f), Font, UI * 1.35f);

	// Page text with a typewriter reveal.
	const FString Page = GM->GetDialoguePage().ToString();
	const int32 Shown = FMath::Clamp(FMath::FloorToInt(GM->GetDialoguePageAge() * 60.f), 0, Page.Len());
	const TArray<FString> Lines = WrapText(Page, Font, UI * 1.45f, W - 64.f * UI);
	int32 Remaining = Shown;
	float LY = Y + 24.f * UI;
	for (const FString& L : Lines)
	{
		if (Remaining <= 0) break;
		DrawTextShadow(L.Left(Remaining), X + 32.f * UI, LY, TextColor, Font, UI * 1.45f);
		Remaining -= L.Len() + 1;
		LY += 44.f * UI;
	}

	// Advance hint, blinking once the page is fully shown.
	if (Shown >= Page.Len())
	{
		const FString Next = GM->IsLastDialoguePage() ? TEXT("E / (A)  Close") : TEXT("E / (A)  Next");
		const float A = 0.55f + 0.45f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.f);
		float NW = 0.f, NH = 0.f;
		GetTextSize(Next, NW, NH, Font, UI * 1.1f);
		DrawTextShadow(Next, X + W - NW - 24.f * UI, Y + H - NH - 14.f * UI, TextColor * FLinearColor(1, 1, 1, A), Font, UI * 1.1f);
	}
}

void ACMHUD::DrawLockRing(const ACMHero* Hero)
{
	const AActor* T = Hero->GetLockTarget();
	const float Now = GetWorld()->GetRealTimeSeconds();
	if (T != RingTarget.Get()) { RingTarget = T; RingLockedAt = Now; }
	if (!T) return;

	// Ring at the feet, sized from the body; it lands wide and snaps in tight, then breathes.
	float Radius = 60.f, FeetZ = T->GetActorLocation().Z;
	if (const ACharacter* Ch = Cast<ACharacter>(T))
	{
		Radius = Ch->GetCapsuleComponent()->GetScaledCapsuleRadius();
		FeetZ -= Ch->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	else
	{
		FVector O, E; T->GetActorBounds(true, O, E);
		Radius = FMath::Max(E.X, E.Y); FeetZ = O.Z - E.Z;
	}
	const float Age = Now - RingLockedAt;
	const float Land = FMath::Clamp(Age / 0.22f, 0.f, 1.f);
	const float Snap = 1.f - FMath::Pow(1.f - Land, 3.f);
	const float R = FMath::Max(Radius * 1.5f, 45.f) * FMath::Lerp(2.1f, 1.f, Snap) * (1.f + 0.05f * FMath::Sin(Now * 5.f) * Snap);
	const FVector C(T->GetActorLocation().X, T->GetActorLocation().Y, FeetZ + 4.f);
	const float Scale = Canvas->ClipY / 1080.f;
	const float Th = FMath::Max(2.5f, 4.f * Scale);
	const float A = FMath::Lerp(0.35f, 0.95f, Snap);
	const FLinearColor Gold(1.f, 0.72f, 0.12f, A), Shade(0.f, 0.f, 0.f, 0.55f * A);
	constexpr int32 N = 40;
	FVector2D Pts[N + 1];
	bool bOk[N + 1];
	for (int32 I = 0; I <= N; ++I)
	{
		const float Ang = 2.f * PI * I / N + Now * 0.6f;
		const FVector P = Project(C + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * R, true);
		Pts[I] = FVector2D(P.X, P.Y); bOk[I] = P.Z > 0.f;
	}
	// Four gaps make it read as a reticle rather than a shadow.
	auto Gap = [](int32 I) { return (I % (N / 4)) == 0; };
	for (int32 Pass = 0; Pass < 2; ++Pass)
		for (int32 I = 0; I < N; ++I)
		{
			if (!bOk[I] || !bOk[I + 1] || Gap(I)) continue;
			if (Pass == 0) DrawLine(Pts[I].X, Pts[I].Y + 2.f, Pts[I + 1].X, Pts[I + 1].Y + 2.f, Shade, Th + 3.f);
			else DrawLine(Pts[I].X, Pts[I].Y, Pts[I + 1].X, Pts[I + 1].Y, Gold, Th);
		}
	// A small chevron over the head while the ring is landing, so the switch is easy to follow.
	if (Age < 0.6f)
	{
		FVector O, E; T->GetActorBounds(true, O, E);
		const FVector H = Project(FVector(O.X, O.Y, O.Z + E.Z + 30.f), true);
		if (H.Z > 0.f)
		{
			const float S = 14.f * Scale, Fade = 1.f - Age / 0.6f, Drop = (1.f - Snap) * 30.f * Scale;
			const FLinearColor Ch(1.f, 0.8f, 0.2f, Fade);
			DrawLine(H.X - S, H.Y - S + -Drop, H.X, H.Y - Drop, Ch, Th);
			DrawLine(H.X + S, H.Y - S + -Drop, H.X, H.Y - Drop, Ch, Th);
		}
	}
}

void ACMHUD::DrawStaggerArcs(const ACMHero* Hero)
{
	const float Now = GetWorld()->GetRealTimeSeconds();
	const float Scale = Canvas->ClipY / 1080.f;
	const AActor* Lock = Hero->GetLockTarget();
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		const ACMEnemy* E = *It;
		if (!E->ShowsStaggerGauge()) continue;
		const bool bStag = E->IsStaggered();
		const float F = bStag ? 1.f - E->GetStaggerProgress() : E->GetStaggerFraction();
		if (F <= 0.01f && E != Lock) continue;
		if (FVector::DistSquared(E->GetActorLocation(), Hero->GetActorLocation()) > FMath::Square(2200.f)) continue;
		FVector O, Ext; E->GetActorBounds(true, O, Ext);
		const FVector H = Project(FVector(O.X, O.Y, O.Z + Ext.Z + 55.f), true);
		if (H.Z <= 0.f) continue;
		// Faint while empty, solid as it fills (per Matt); bright and pulsing while the enemy reels.
		const float Alpha = bStag ? 0.75f + 0.25f * FMath::Sin(Now * 14.f) : FMath::Lerp(0.18f, 1.f, F);
		const float R = 34.f * Scale, Th = FMath::Max(3.f, 6.f * Scale);
		const float Start = PI * 1.1f, Sweep = PI * 0.8f; // a shallow arch, open at the bottom
		const FLinearColor Track(0.f, 0.f, 0.f, 0.35f * Alpha);
		const FLinearColor Fill = bStag ? FLinearColor(1.f, 0.95f, 0.6f, Alpha) : FLinearColor(1.f, FMath::Lerp(0.75f, 0.45f, F), 0.15f, Alpha);
		constexpr int32 N = 20;
		for (int32 I = 0; I < N; ++I)
		{
			const float T0 = (float)I / N, T1 = (float)(I + 1) / N;
			const float A0 = Start + Sweep * T0, A1 = Start + Sweep * T1;
			const FVector2D P0(H.X + FMath::Cos(A0) * R, H.Y + FMath::Sin(A0) * R * 0.55f);
			const FVector2D P1(H.X + FMath::Cos(A1) * R, H.Y + FMath::Sin(A1) * R * 0.55f);
			DrawLine(P0.X, P0.Y, P1.X, P1.Y, Track, Th + 3.f);
			if (T1 <= F + 0.001f) DrawLine(P0.X, P0.Y, P1.X, P1.Y, Fill, Th);
		}
	}
}
