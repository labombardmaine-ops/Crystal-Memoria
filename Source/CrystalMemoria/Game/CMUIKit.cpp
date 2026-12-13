#include "Game/CMUIKit.h"
#include "Game/CMPixelFontData.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "CanvasItem.h"
#include "RenderUtils.h"
#include "TextureResource.h"

const FLinearColor UCMUIKit::TextColor(0.96f, 0.98f, 1.f, 1.f);
const FLinearColor UCMUIKit::TextDim(0.66f, 0.78f, 0.84f, 1.f);
const FLinearColor UCMUIKit::Accent(0.62f, 0.94f, 1.f, 1.f);
const FLinearColor UCMUIKit::GoldText(1.f, 0.86f, 0.42f, 1.f);

namespace
{
	constexpr int32 AtlasW = 128, AtlasH = 48, Cell = 8;

	/** 12x12 pixel-art icons. Each character picks a color from KitIconColor. */
	const TCHAR* const KitSwordIcon[12] = {
		TEXT("..........KK"), TEXT(".........KWK"), TEXT("........KWLK"), TEXT(".......KWLK."),
		TEXT("......KWLK.."), TEXT(".KK..KWLK..."), TEXT(".KGKKWLK...."), TEXT("..KGGLK....."),
		TEXT("..KBGGK....."), TEXT(".KBKKGGK...."), TEXT("KBK..KK....."), TEXT("KK.........."),
	};
	const TCHAR* const KitBowIcon[12] = {
		TEXT("..KK........"), TEXT(".KBBKS......"), TEXT(".KB..S......"), TEXT("KB...S......"),
		TEXT("KB...S...K.."), TEXT("KB...S...KK."), TEXT("FFbbbbbbbWWK"), TEXT("KB...S...KK."),
		TEXT("KB...S...K.."), TEXT(".KB..S......"), TEXT(".KBBKS......"), TEXT("..KK........"),
	};
	const TCHAR* const KitFireIcon[12] = {
		TEXT("......R....."), TEXT("....R.RR...."), TEXT("...RROR..R.."), TEXT("..RROOORR..."),
		TEXT(".RROOYOORR.."), TEXT(".ROOYYYOOR.."), TEXT("RROYYWYYORR."), TEXT(".ROOYYYOOR.."),
		TEXT(".RROOYOORR.."), TEXT("..RROOORR..."), TEXT("...RRRRR...."), TEXT("............"),
	};
	const TCHAR* const KitPotionIcon[12] = {
		TEXT("....KKKK...."), TEXT("....BBBB...."), TEXT(".....SS....."), TEXT("....KSSK...."),
		TEXT("...KSSSSK..."), TEXT("..KSPPPPSK.."), TEXT(".KSPPPPPPSK."), TEXT(".KPPWPPPPPK."),
		TEXT(".KPWPPPPPPK."), TEXT(".KPPPPPPPPK."), TEXT("..KPPPPPPK.."), TEXT("...KKKKKK..."),
	};
	const TCHAR* const KitTunicIcon[12] = {
		TEXT("..KKK..KKK.."), TEXT(".KMMKrrKMMK."), TEXT("KMMCKrrKCMMK"), TEXT("KMCCCrrCCCMK"),
		TEXT("KKKCCCCCCKKK"), TEXT("..KCCCCCCK.."), TEXT("..KBBGGBBK.."), TEXT("..KCCCCCCK.."),
		TEXT("..KCCCCCCK.."), TEXT("..KcCCCCcK.."), TEXT("..KccccccK.."), TEXT("..KKKKKKKK.."),
	};
	const TCHAR* const KitShieldIcon[12] = {
		TEXT("...KKKKKK..."), TEXT(".KKbbbbbbKK."), TEXT(".KbBbbbbBbK."), TEXT("KbbBbbbbBbbK"),
		TEXT("KbbBbLLbBbbK"), TEXT("KbbBLWLLBbbK"), TEXT("KbbBLLLLBbbK"), TEXT("KbbBbLLbBbbK"),
		TEXT("KbbBbbbbBbbK"), TEXT(".KbBbbbbBbK."), TEXT(".KKbbbbbbKK."), TEXT("...KKKKKK..."),
	};
	const TCHAR* const KitCoinIcon[12] = {
		TEXT("............"), TEXT("....KKKK...."), TEXT("..KKGGGGKK.."), TEXT("..KGYYGGgK.."),
		TEXT(".KGYGGGGGgK."), TEXT(".KGYGgggGgK."), TEXT(".KGYGgGGGgK."), TEXT(".KGGGGGGggK."),
		TEXT("..KGGGGggK.."), TEXT("..KKgggggK.."), TEXT("....KKKK...."), TEXT("............"),
	};
	const TCHAR* const KitCrystalIcon[12] = {
		TEXT(".....KK....."), TEXT("....KWLK...."), TEXT("....KWLK...."), TEXT("...KWLLDK..."),
		TEXT("...KWLLDK..."), TEXT("..KWLLLDDK.."), TEXT("..KWLLLDDK.."), TEXT("...KWLLDK..."),
		TEXT("...KLLDDK..."), TEXT("....KLDK...."), TEXT("....KLDK...."), TEXT(".....KK....."),
	};

	bool KitIconColor(TCHAR C, FLinearColor& Out)
	{
		switch (C)
		{
		case 'K': Out = FLinearColor(0.05f, 0.06f, 0.09f); return true;   // outline
		case 'W': Out = FLinearColor(0.97f, 0.98f, 1.f); return true;      // white
		case 'L': Out = FLinearColor(0.55f, 0.9f, 1.f); return true;       // crystal
		case 'D': Out = FLinearColor(0.25f, 0.6f, 0.85f); return true;     // crystal shade
		case 'G': Out = FLinearColor(1.f, 0.78f, 0.22f); return true;      // gold
		case 'g': Out = FLinearColor(0.78f, 0.52f, 0.1f); return true;     // gold shade
		case 'Y': Out = FLinearColor(1.f, 0.95f, 0.6f); return true;       // gold shine
		case 'B': Out = FLinearColor(0.5f, 0.3f, 0.14f); return true;      // wood / leather
		case 'b': Out = FLinearColor(0.7f, 0.5f, 0.28f); return true;      // light wood
		case 'S': Out = FLinearColor(0.82f, 0.86f, 0.9f); return true;     // string / glass
		case 'F': Out = FLinearColor(0.95f, 0.3f, 0.3f); return true;      // fletching
		case 'R': Out = FLinearColor(0.85f, 0.18f, 0.08f); return true;    // flame red
		case 'O': Out = FLinearColor(1.f, 0.5f, 0.1f); return true;        // flame orange
		case 'P': Out = FLinearColor(0.9f, 0.16f, 0.32f); return true;     // potion
		case 'C': Out = FLinearColor(0.87f, 0.26f, 0.54f); return true;    // tunic rose
		case 'c': Out = FLinearColor(0.69f, 0.18f, 0.42f); return true;    // tunic shade
		case 'M': Out = FLinearColor(0.71f, 0.57f, 0.87f); return true;    // lavender shoulders
		case 'r': Out = FLinearColor(0.71f, 0.57f, 0.87f); return true;    // lavender collar
		default: return false;
		}
	}

	const TCHAR* const* KitIconRows(FName Icon)
	{
		if (Icon == TEXT("Sword")) return KitSwordIcon;
		if (Icon == TEXT("Bow")) return KitBowIcon;
		if (Icon == TEXT("Fire")) return KitFireIcon;
		if (Icon == TEXT("Potion")) return KitPotionIcon;
		if (Icon == TEXT("Tunic")) return KitTunicIcon;
		if (Icon == TEXT("Shield")) return KitShieldIcon;
		if (Icon == TEXT("Coin")) return KitCoinIcon;
		if (Icon == TEXT("Crystal")) return KitCrystalIcon;
		return nullptr;
	}

	int32 GlyphIndex(TCHAR C)
	{
		if (C < 32 || C > 126) { C = '?'; }
		return C - 32;
	}
}

void UCMUIKit::EnsureFont()
{
	if (FontTexture) return;
	UTexture2D* T = UTexture2D::CreateTransient(AtlasW, AtlasH, PF_B8G8R8A8, TEXT("CMPixelFont"));
	T->Filter = TF_Nearest;
	T->LODGroup = TEXTUREGROUP_Pixels2D;
	T->SRGB = false;
	T->AddressX = T->AddressY = TA_Clamp;
	FColor* Pixels = static_cast<FColor*>(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
	for (int32 I = 0; I < AtlasW * AtlasH; ++I) { Pixels[I] = FColor(255, 255, 255, 0); }
	for (int32 G = 0; G < 95; ++G)
	{
		const int32 CX = (G % 16) * Cell, CY = (G / 16) * Cell;
		for (int32 Row = 0; Row < 8; ++Row)
			for (int32 Col = 0; Col < 5; ++Col)
			{
				if (CMPixelFontData::Rows[G][Row] & (1 << (4 - Col)))
				{
					Pixels[(CY + Row) * AtlasW + CX + Col] = FColor(255, 255, 255, 255);
				}
			}
	}
	T->GetPlatformData()->Mips[0].BulkData.Unlock();
	T->UpdateResource();
	FontTexture = T;
}

void UCMUIKit::Begin(UCanvas* InCanvas)
{
	Canvas = InCanvas;
	S = Canvas ? FMath::Clamp(Canvas->ClipY / 1080.f, 0.5f, 3.f) : 1.f;
	EnsureFont();
}

float UCMUIKit::TextWidth(const FString& Text, float Px) const
{
	float W = 0.f;
	for (TCHAR C : Text) { W += CMPixelFontData::Advance[GlyphIndex(C)] * Px; }
	return FMath::Max(0.f, W - Px);
}

void UCMUIKit::Text(const FString& Str, float X, float Y, float Px, const FLinearColor& Color, bool bShadow)
{
	if (!Canvas || !FontTexture) return;
	FTextureResource* Res = FontTexture->GetResource();
	if (!Res) return;
	X = FMath::RoundToFloat(X); Y = FMath::RoundToFloat(Y);
	auto Pass = [&](float OX, float OY, const FLinearColor& Col)
	{
		float CX = X + OX;
		for (TCHAR C : Str)
		{
			const int32 G = GlyphIndex(C);
			const int32 Adv = CMPixelFontData::Advance[G];
			if (C != ' ')
			{
				const int32 First = CMPixelFontData::FirstCol[G];
				const float U0 = ((G % 16) * Cell + First) / float(AtlasW), V0 = ((G / 16) * Cell) / float(AtlasH);
				const float U1 = U0 + (Adv - 1) / float(AtlasW), V1 = V0 + 8.f / AtlasH;
				FCanvasTileItem Item(FVector2D(CX, Y + OY), Res, FVector2D((Adv - 1) * Px, 8.f * Px), FVector2D(U0, V0), FVector2D(U1, V1), Col);
				Item.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Item);
			}
			CX += Adv * Px;
		}
	};
	// Drop shadow: a dark copy one font pixel down-right, plus a softer one further out.
	if (bShadow)
	{
		const float D = FMath::Max(1.f, FMath::RoundToFloat(Px * 0.5f));
		Pass(Px + D, Px + D, FLinearColor(0.f, 0.01f, 0.03f, 0.35f * Color.A));
		Pass(Px, Px, FLinearColor(0.f, 0.02f, 0.05f, 0.92f * Color.A));
	}
	Pass(0.f, 0.f, Color);
}

void UCMUIKit::TextCentered(const FString& Str, float CX, float Y, float Px, const FLinearColor& Color, bool bShadow)
{
	Text(Str, CX - TextWidth(Str, Px) * 0.5f, Y, Px, Color, bShadow);
}

void UCMUIKit::TextRight(const FString& Str, float RightX, float Y, float Px, const FLinearColor& Color, bool bShadow)
{
	Text(Str, RightX - TextWidth(Str, Px), Y, Px, Color, bShadow);
}

TArray<FString> UCMUIKit::Wrap(const FString& Str, float Px, float MaxWidth) const
{
	TArray<FString> Words, Lines;
	Str.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	for (const FString& W : Words)
	{
		const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
		if (TextWidth(Try, Px) > MaxWidth && !Line.IsEmpty()) { Lines.Add(Line); Line = W; }
		else { Line = Try; }
	}
	if (!Line.IsEmpty()) { Lines.Add(Line); }
	return Lines;
}

void UCMUIKit::Rect(float X, float Y, float W, float H, const FLinearColor& Color)
{
	if (!Canvas) return;
	FCanvasTileItem Item(FVector2D(X, Y), GWhiteTexture, FVector2D(W, H), Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

namespace
{
	TArray<FVector2D> KitRoundedPoints(float X, float Y, float W, float H, float R)
	{
		R = FMath::Clamp(R, 0.f, FMath::Min(W, H) * 0.5f);
		TArray<FVector2D> P;
		const int32 Seg = 6;
		const FVector2D Centers[4] = { FVector2D(X + W - R, Y + R), FVector2D(X + W - R, Y + H - R), FVector2D(X + R, Y + H - R), FVector2D(X + R, Y + R) };
		for (int32 C = 0; C < 4; ++C)
		{
			const float A0 = -HALF_PI + C * HALF_PI;
			for (int32 I = 0; I <= Seg; ++I)
			{
				const float A = A0 + HALF_PI * I / Seg;
				P.Add(Centers[C] + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
			}
		}
		return P;
	}
}

void UCMUIKit::RoundRect(float X, float Y, float W, float H, float Radius, const FLinearColor& Top, const FLinearColor& Bottom)
{
	if (!Canvas || W <= 0.f || H <= 0.f) return;
	const TArray<FVector2D> P = KitRoundedPoints(X, Y, W, H, Radius);
	const FVector2D C(X + W * 0.5f, Y + H * 0.5f);
	auto ColorAt = [&](const FVector2D& V) { return FMath::Lerp(Top, Bottom, FMath::Clamp((V.Y - Y) / H, 0.f, 1.f)); };
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 0; I < P.Num(); ++I)
	{
		FCanvasUVTri T;
		T.V0_Pos = C; T.V1_Pos = P[I]; T.V2_Pos = P[(I + 1) % P.Num()];
		T.V0_Color = ColorAt(C); T.V1_Color = ColorAt(T.V1_Pos); T.V2_Color = ColorAt(T.V2_Pos);
		Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void UCMUIKit::RoundOutline(float X, float Y, float W, float H, float Radius, const FLinearColor& Color, float Thickness)
{
	if (!Canvas) return;
	const TArray<FVector2D> P = KitRoundedPoints(X, Y, W, H, Radius);
	// Thick outline as a band of quads between an inner and outer contour.
	const FVector2D C(X + W * 0.5f, Y + H * 0.5f);
	const TArray<FVector2D> Q = KitRoundedPoints(X + Thickness, Y + Thickness, W - 2.f * Thickness, H - 2.f * Thickness, FMath::Max(0.f, Radius - Thickness));
	TArray<FCanvasUVTri> Tris;
	const int32 N = FMath::Min(P.Num(), Q.Num());
	for (int32 I = 0; I < N; ++I)
	{
		const int32 J = (I + 1) % N;
		FCanvasUVTri A, B;
		A.V0_Pos = P[I]; A.V1_Pos = P[J]; A.V2_Pos = Q[J];
		B.V0_Pos = P[I]; B.V1_Pos = Q[J]; B.V2_Pos = Q[I];
		A.V0_Color = A.V1_Color = A.V2_Color = B.V0_Color = B.V1_Color = B.V2_Color = Color;
		Tris.Add(A); Tris.Add(B);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void UCMUIKit::Poly(const TArray<FVector2D>& Pts, const FLinearColor& Color)
{
	if (!Canvas || Pts.Num() < 3) return;
	TArray<FCanvasUVTri> Tris;
	for (int32 I = 1; I + 1 < Pts.Num(); ++I)
	{
		FCanvasUVTri T;
		T.V0_Pos = Pts[0]; T.V1_Pos = Pts[I]; T.V2_Pos = Pts[I + 1];
		T.V0_Color = T.V1_Color = T.V2_Color = Color;
		Tris.Add(T);
	}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void UCMUIKit::Diamond(float CX, float CY, float R, const FLinearColor& Color)
{
	Poly({ FVector2D(CX, CY - R), FVector2D(CX + R, CY), FVector2D(CX, CY + R), FVector2D(CX - R, CY) }, Color);
}

void UCMUIKit::Glass(float X, float Y, float W, float H, float Alpha, float Highlight, float Radius)
{
	if (Radius < 0.f) { Radius = 14.f * S; }
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Hl = FMath::Clamp(Highlight, 0.f, 1.f);
	FLinearColor Glow = Accent; Glow.A = (0.1f + 0.22f * Hl) * A;
	// Soft outer glow.
	RoundOutline(X - 5.f * S, Y - 5.f * S, W + 10.f * S, H + 10.f * S, Radius + 5.f * S, Glow * FLinearColor(1, 1, 1, 0.45f), 3.f * S);
	RoundOutline(X - 2.5f * S, Y - 2.5f * S, W + 5.f * S, H + 5.f * S, Radius + 2.5f * S, Glow, 2.5f * S);
	// Frosted fill: light at the top, deeper toward the bottom.
	const FLinearColor Top = FMath::Lerp(FLinearColor(0.34f, 0.5f, 0.62f, 0.46f), FLinearColor(0.5f, 0.72f, 0.82f, 0.58f), Hl);
	const FLinearColor Bottom = FMath::Lerp(FLinearColor(0.06f, 0.12f, 0.2f, 0.62f), FLinearColor(0.12f, 0.24f, 0.34f, 0.68f), Hl);
	RoundRect(X, Y, W, H, Radius, Top * FLinearColor(1, 1, 1, A), Bottom * FLinearColor(1, 1, 1, A));
	// Sheen along the top edge.
	RoundRect(X + Radius * 0.6f, Y + 2.f * S, W - Radius * 1.2f, FMath::Min(H * 0.35f, 26.f * S), 10.f * S,
		FLinearColor(1.f, 1.f, 1.f, 0.14f * A), FLinearColor(1.f, 1.f, 1.f, 0.f));
	// Thin glowing border.
	FLinearColor Edge = FMath::Lerp(FLinearColor(0.62f, 0.9f, 0.98f, 0.75f), FLinearColor(0.85f, 1.f, 1.f, 1.f), Hl);
	Edge.A *= A;
	RoundOutline(X, Y, W, H, Radius, Edge, FMath::Max(1.f, 1.6f * S));
}

void UCMUIKit::Icon(FName IconName, float X, float Y, float Pixel, float Alpha)
{
	const TCHAR* const* Rows = KitIconRows(IconName);
	if (!Rows || !Canvas) return;
	TArray<FCanvasUVTri> Tris;
	for (int32 R = 0; R < 12; ++R)
		for (int32 C = 0; C < 12; ++C)
		{
			FLinearColor Col;
			if (!KitIconColor(Rows[R][C], Col)) continue;
			Col.A = Alpha;
			const FVector2D P0(X + C * Pixel, Y + R * Pixel), P1 = P0 + FVector2D(Pixel, Pixel);
			FCanvasUVTri A, B;
			A.V0_Pos = P0; A.V1_Pos = FVector2D(P1.X, P0.Y); A.V2_Pos = P1;
			B.V0_Pos = P0; B.V1_Pos = P1; B.V2_Pos = FVector2D(P0.X, P1.Y);
			A.V0_Color = A.V1_Color = A.V2_Color = B.V0_Color = B.V1_Color = B.V2_Color = Col;
			Tris.Add(A); Tris.Add(B);
		}
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}
