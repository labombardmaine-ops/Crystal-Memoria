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
	// v0.7.5: the Hero Test 3 tunic: rose with a leather strap across it and a buckled belt.
	const TCHAR* const KitTunicIcon[12] = {
		TEXT("..KKK..KKK.."), TEXT(".KCCKccKBBK."), TEXT("KCCCKccKBCCK"), TEXT("KCCCCCBBCCCK"),
		TEXT("KKKCCBBCCKKK"), TEXT("..KCBBCCCK.."), TEXT("..KBBSSBBK.."), TEXT("..KCCCCCCK.."),
		TEXT("..KCCCCCCK.."), TEXT("..KcCCCCcK.."), TEXT("..KccccccK.."), TEXT("..KKKKKKKK.."),
	};
	// Leather Armor: a laced boiled-leather vest over the rose sleeves.
	const TCHAR* const KitVestIcon[12] = {
		TEXT("..KKK..KKK.."), TEXT(".KCCKKKKCCK."), TEXT("KCCKbBGBbKCK"), TEXT("KCCKbBGBbKCK"),
		TEXT("KKKKbBGBbKKK"), TEXT("...KbBGBbK.."), TEXT("...KBBSBBK.."), TEXT("...KbBGBbK.."),
		TEXT("...KbBGBbK.."), TEXT("...KBBBBBK.."), TEXT("...KcCCCcK.."), TEXT("...KKKKKKK.."),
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
		case 'm': Out = FLinearColor(0.2f, 0.2f, 0.22f); return true;      // Felix's dark fur
		case 'H': Out = FLinearColor(0.32f, 0.58f, 1.f); return true;      // herb blue
		case 'h': Out = FLinearColor(0.16f, 0.32f, 0.72f); return true;    // herb shade
		case 'J': Out = FLinearColor(0.3f, 0.6f, 0.3f); return true;       // stem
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
		case 'e': Out = FLinearColor(0.3f, 0.66f, 0.38f); return true;     // boot green
		case 'k': Out = FLinearColor(1.f, 0.8f, 0.64f); return true;       // skin
		default: return false;
		}
	}

	// Jumping Boots: green leather with a little white wing (same art as the HUD's).
	const TCHAR* const KitBootsIcon[12] = {
		TEXT("............"),
		TEXT("...KKKK....."),
		TEXT("...KeeK.KK.."),
		TEXT("...KeeKKWWK."),
		TEXT("...KeeKWWK.."),
		TEXT("...KeeKKK..."),
		TEXT("...KGGGK...."),
		TEXT("...KeeeeK..."),
		TEXT("..KeeeeeeKK."),
		TEXT(".KeeeeeeeeK."),
		TEXT(".KBBBBBBBBK."),
		TEXT("..KKKKKKKK.."),
	};

	const TCHAR* const KitHerbIcon[12] = {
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
	const TCHAR* const KitShardIcon[12] = {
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
	const TCHAR* const KitLanternIcon[12] = {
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

	// v0.8.0 puppy wheel and treats.
	const TCHAR* const KitBoneIcon[12] = {
		TEXT("............"), TEXT("............"), TEXT(".KK......KK."), TEXT("KWWK....KWWK"),
		TEXT("KWWWKKKKWWWK"), TEXT(".KWWWWWWWWK."), TEXT(".KWWSSSSWWK."), TEXT("KWWWKKKKWWWK"),
		TEXT("KWSK....KSWK"), TEXT(".KK......KK."), TEXT("............"), TEXT("............"),
	};
	const TCHAR* const KitFoodIcon[12] = {
		TEXT("............"), TEXT("............"), TEXT("............"), TEXT("....bBb....."),
		TEXT("..bBbBbBb..."), TEXT(".KKKKKKKKKK."), TEXT(".KRRRRRRRRK."), TEXT(".KRWRRRRRRK."),
		TEXT("..KRRRRRRK.."), TEXT("...KKKKKK..."), TEXT("............"), TEXT("............"),
	};
	const TCHAR* const KitPawIcon[12] = {
		TEXT("....KK.KK..."), TEXT("...KBBKBBK.."), TEXT(".KKKBBKBBKK."), TEXT("KBBKKKKKKBBK"),
		TEXT("KBBK....KBBK"), TEXT(".KK.KKKK.KK."), TEXT("...KBBBBK..."), TEXT("..KBBBBBBK.."),
		TEXT(".KBBBBBBBBK."), TEXT(".KBBBBBBBBK."), TEXT("..KBBKKBBK.."), TEXT("...KK..KK..."),
	};
	const TCHAR* const KitPalmIcon[12] = {
		TEXT("..K.KK.K...."), TEXT(".KkKkkKkK..."), TEXT(".KkKkkKkK.K."), TEXT(".KkKkkKkKKkK"),
		TEXT(".KkkkkkkKkK."), TEXT(".KkkkkkkkkK."), TEXT(".KkkkkkkkK.."), TEXT("..KkkkkkkK.."),
		TEXT("..KkkkkkK..."), TEXT("...KkkkkK..."), TEXT("...KCCCCK..."), TEXT("...KKKKKK..."),
	};
	const TCHAR* const KitHomeIcon[12] = {
		TEXT(".....KK....."), TEXT("....KRRK...."), TEXT("...KRRRRK..."), TEXT("..KRRRRRRK.."),
		TEXT(".KRRRRRRRRK."), TEXT("KKKKKKKKKKKK"), TEXT(".KbbbbbbbbK."), TEXT(".KbLLbbBBbK."),
		TEXT(".KbLLbbBBbK."), TEXT(".KbbbbbBBbK."), TEXT(".KbbbbbBBbK."), TEXT(".KKKKKKKKKK."),
	};
	const TCHAR* const KitHeartIcon[12] = {
		TEXT("............"), TEXT("..KK....KK.."), TEXT(".KPPK..KPPK."), TEXT("KPWPPKKPPPPK"),
		TEXT("KPWPPPPPPPPK"), TEXT("KPPPPPPPPPPK"), TEXT(".KPPPPPPPPK."), TEXT("..KPPPPPPK.."),
		TEXT("...KPPPPK..."), TEXT("....KPPK...."), TEXT(".....KK....."), TEXT("............"),
	};
	const TCHAR* const KitBallIcon[12] = {
		TEXT("............"), TEXT("....KKKK...."), TEXT("..KKRRRRKK.."), TEXT(".KRWRRRRRRK."),
		TEXT(".KRRRRRRRRK."), TEXT("KWWWWWWWWWWK"), TEXT("KWWWWWWWWWWK"), TEXT(".KRRRRRRRRK."),
		TEXT(".KRRRRRRRRK."), TEXT("..KKRRRRKK.."), TEXT("....KKKK...."), TEXT("............"),
	};

	// v0.8.0 (Matt): the puppy's head, for the call-the-puppy button (D-pad down by default).
	const TCHAR* const KitPupHeadIcon[12] = {
		TEXT(".K........K."), TEXT("KOK......KOK"), TEXT("KOOK....KOOK"), TEXT("KOOOKKKKOOOK"),
		TEXT("KOOOOOOOOOOK"), TEXT("KOKOOWWOOKOK"), TEXT("KOOOWWWWOOOK"), TEXT(".KOWWKKWWOK."),
		TEXT(".KOWWWWWWOK."), TEXT("..KWWPPWWK.."), TEXT("...KKWWKK..."), TEXT(".....KK....."),
	};

	// v0.8.0 (Matt): Felix's head (dark fur, white muzzle, his blue bandana).
	const TCHAR* const KitFelixHeadIcon[12] = {
		TEXT(".K........K."), TEXT("KmK......KmK"), TEXT("KmmK....KmmK"), TEXT("KmmmKKKKmmmK"),
		TEXT("KmmmmmmmmmmK"), TEXT("KmWmmmmmmWmK"), TEXT("KmmmWWWWmmmK"), TEXT(".KmWWKKWWmK."),
		TEXT(".KmWWWWWWmK."), TEXT(".KhhhhhhhhK."), TEXT("..KhhhhhhK.."), TEXT("....KhhK...."),
	};

	const TCHAR* const* KitIconRows(FName Icon)
	{
		if (Icon == TEXT("CallPup")) return KitPupHeadIcon;
		if (Icon == TEXT("CallFelix")) return KitFelixHeadIcon;
		if (Icon == TEXT("Bone")) return KitBoneIcon;
		if (Icon == TEXT("PuppyFood")) return KitFoodIcon;
		if (Icon == TEXT("Paw")) return KitPawIcon;
		if (Icon == TEXT("Palm")) return KitPalmIcon;
		if (Icon == TEXT("Home")) return KitHomeIcon;
		if (Icon == TEXT("Heart")) return KitHeartIcon;
		if (Icon == TEXT("Ball")) return KitBallIcon;
		if (Icon == TEXT("Herb")) return KitHerbIcon;
		if (Icon == TEXT("Shard")) return KitShardIcon;
		if (Icon == TEXT("Lantern")) return KitLanternIcon;

		if (Icon == TEXT("Boots")) return KitBootsIcon;
		if (Icon == TEXT("Sword")) return KitSwordIcon;
		if (Icon == TEXT("Bow")) return KitBowIcon;
		if (Icon == TEXT("Fire")) return KitFireIcon;
		if (Icon == TEXT("Potion")) return KitPotionIcon;
		if (Icon == TEXT("Tunic")) return KitTunicIcon;
		if (Icon == TEXT("Vest")) return KitVestIcon;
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

void UCMUIKit::TextBold(const FString& Str, float X, float Y, float Px, const FLinearColor& Color, bool bShadow)
{
	const float D = FMath::Max(1.f, FMath::RoundToFloat(Px * 0.5f));
	if (bShadow) { Text(Str, X + D, Y, Px, Color, true); } // the second copy's shadow first, so it sits under both
	Text(Str, X, Y, Px, Color, bShadow);
	Text(Str, X + D, Y, Px, Color, false);
}

void UCMUIKit::Text(const FString& Str, float X, float Y, float Px, const FLinearColor& InColor, bool bShadow)
{
	const FLinearColor Color = Ink(InColor);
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

void UCMUIKit::Rect(float X, float Y, float W, float H, const FLinearColor& InColor)
{
	const FLinearColor Color = Ink(InColor);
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

void UCMUIKit::RoundRect(float X, float Y, float W, float H, float Radius, const FLinearColor& InTop, const FLinearColor& InBottom)
{
	const FLinearColor Top = Ink(InTop), Bottom = Ink(InBottom);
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

void UCMUIKit::RoundOutline(float X, float Y, float W, float H, float Radius, const FLinearColor& InColor, float Thickness)
{
	const FLinearColor Color = Ink(InColor);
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

void UCMUIKit::Poly(const TArray<FVector2D>& Pts, const FLinearColor& InColor)
{
	const FLinearColor Color = Ink(InColor);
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

void UCMUIKit::DiamondOutline(float CX, float CY, float R, const FLinearColor& Color, float Thickness)
{
	// Each side as a quad between the outer diamond and one pulled in by the thickness.
	const float Ri = FMath::Max(0.f, R - Thickness * UE_SQRT_2);
	const FVector2D C(CX, CY);
	const FVector2D Dirs[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector2D& A = Dirs[I];
		const FVector2D& B = Dirs[(I + 1) % 4];
		Poly({ C + A * R, C + B * R, C + B * Ri, C + A * Ri }, Color);
	}
}

void UCMUIKit::GlassDiamond(float CX, float CY, float R, float Alpha, float Highlight, bool bGold)
{
	if (!Canvas) return;
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	const float Hl = FMath::Clamp(Highlight, 0.f, 1.f);
	// The same recipe as Glass (glow, frosted fill light at the top, sheen, thin bright edge), in a
	// cool cyan or, for gold, warm amber glass.
	const FLinearColor GlowBase = bGold ? FLinearColor(1.f, 0.8f, 0.35f, 1.f) : Accent;
	FLinearColor Glow = GlowBase; Glow.A = (0.14f + 0.26f * Hl) * A;
	DiamondOutline(CX, CY, R + 7.f * S, Glow * FLinearColor(1, 1, 1, 0.45f), 3.f * S);
	DiamondOutline(CX, CY, R + 3.5f * S, Glow, 2.5f * S);
	const FLinearColor Top = bGold
		? FMath::Lerp(FLinearColor(0.95f, 0.78f, 0.36f, 0.55f), FLinearColor(1.f, 0.9f, 0.55f, 0.68f), Hl)
		: FMath::Lerp(FLinearColor(0.34f, 0.5f, 0.62f, 0.46f), FLinearColor(0.5f, 0.72f, 0.82f, 0.58f), Hl);
	const FLinearColor Bottom = bGold
		? FMath::Lerp(FLinearColor(0.3f, 0.18f, 0.03f, 0.7f), FLinearColor(0.42f, 0.27f, 0.06f, 0.75f), Hl)
		: FMath::Lerp(FLinearColor(0.06f, 0.12f, 0.2f, 0.62f), FLinearColor(0.12f, 0.24f, 0.34f, 0.68f), Hl);
	const FLinearColor Mid = FMath::Lerp(Top, Bottom, 0.5f);
	auto Tri = [](const FVector2D& P0, const FVector2D& P1, const FVector2D& P2, const FLinearColor& C0, const FLinearColor& C1, const FLinearColor& C2)
	{
		FCanvasUVTri T;
		T.V0_Pos = P0; T.V1_Pos = P1; T.V2_Pos = P2;
		T.V0_Color = UCMUIKit::Ink(C0); T.V1_Color = UCMUIKit::Ink(C1); T.V2_Color = UCMUIKit::Ink(C2);
		return T;
	};
	const FVector2D Up(CX, CY - R), Rt(CX + R, CY), Dn(CX, CY + R), Lf(CX - R, CY);
	const FLinearColor Am(1, 1, 1, A);
	TArray<FCanvasUVTri> Tris;
	Tris.Add(Tri(Up, Rt, Lf, Top * Am, Mid * Am, Mid * Am));
	Tris.Add(Tri(Lf, Rt, Dn, Mid * Am, Mid * Am, Bottom * Am));
	// Sheen: a soft lighter cap over the top corner.
	const float Sh = R * 0.55f;
	const FVector2D SUp(CX, CY - R + 3.f * S), SRt(CX + Sh, CY - R + Sh + 3.f * S), SLf(CX - Sh, CY - R + Sh + 3.f * S);
	Tris.Add(Tri(SUp, SRt, SLf, FLinearColor(1, 1, 1, 0.2f * A), FLinearColor(1, 1, 1, 0.f), FLinearColor(1, 1, 1, 0.f)));
	FCanvasTriangleItem Item(Tris, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
	FLinearColor Edge = bGold
		? FMath::Lerp(FLinearColor(1.f, 0.86f, 0.48f, 0.85f), FLinearColor(1.f, 0.95f, 0.75f, 1.f), Hl)
		: FMath::Lerp(FLinearColor(0.62f, 0.9f, 0.98f, 0.75f), FLinearColor(0.85f, 1.f, 1.f, 1.f), Hl);
	Edge.A *= A;
	DiamondOutline(CX, CY, R, Edge, FMath::Max(1.f, 1.6f * S));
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

void UCMUIKit::Icon(FName IconName, float X, float Y, float Pixel, float InAlpha)
{
	const float Alpha = InAlpha * AlphaMul;
	const TCHAR* const* Rows = KitIconRows(IconName);
	if (!Rows || !Canvas) return;
	TArray<FCanvasUVTri> Tris;
	for (int32 R = 0; R < 12; ++R)
		for (int32 C = 0; C < 12; ++C)
		{
			FLinearColor Col;
			if (!KitIconColor(Rows[R][C], Col)) continue;
			Col.A = InAlpha; Col = Ink(Col);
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


// -------------------------------------------------------------------------------------------------
// Controller buttons (pixel art with a plastic sheen)
// -------------------------------------------------------------------------------------------------

namespace
{
	bool IsFaceButton(const FString& B) { return B == TEXT("A") || B == TEXT("B") || B == TEXT("X") || B == TEXT("Y"); }
	bool IsDPad(const FString& B) { return B == TEXT("Up") || B == TEXT("Down") || B == TEXT("Left") || B == TEXT("Right") || B == TEXT("DPad"); }
	bool IsPadWord(const FString& B)
	{
		return IsFaceButton(B) || IsDPad(B) || B == TEXT("LB") || B == TEXT("RB") || B == TEXT("LT") || B == TEXT("RT") || B == TEXT("R3") || B == TEXT("L3") || B == TEXT("Start") || B == TEXT("Back") || B == TEXT("LS") || B == TEXT("RS");
	}
	// The PlayStation-style face glyphs on the 12 x 12 button grid: A cross, B circle, X square, Y triangle.
	bool FaceGlyph(const FString& B, int32 I, int32 J)
	{
		const float X = I + 0.5f - 6.f, Y = J + 0.5f - 6.f;
		if (B == TEXT("A")) { return FMath::Abs(X) <= 3.f && FMath::Abs(Y) <= 3.f && (FMath::Abs(X - Y) < 1.f || FMath::Abs(X + Y) < 1.f); }
		if (B == TEXT("B")) { const float D = FMath::Sqrt(X * X + Y * Y); return D > 1.9f && D < 3.4f; }
		if (B == TEXT("X")) { return FMath::Max(FMath::Abs(X), FMath::Abs(Y)) <= 3.f && FMath::Max(FMath::Abs(X), FMath::Abs(Y)) > 2.f; }
		if (B == TEXT("Y"))
		{
			// An outlined triangle, apex up.
			if (Y < -3.f || Y > 2.5f) return false;
			const float Half = (Y + 3.f) * 0.62f;
			return (FMath::Abs(X) <= Half && FMath::Abs(X) > Half - 1.2f) || (Y > 1.5f && FMath::Abs(X) <= Half);
		}
		return false;
	}
	FLinearColor FaceColor(const FString& B)
	{
		if (B == TEXT("A")) return FLinearColor(0.16f, 0.7f, 0.22f);
		if (B == TEXT("B")) return FLinearColor(0.86f, 0.16f, 0.14f);
		if (B == TEXT("X")) return FLinearColor(0.14f, 0.4f, 0.92f);
		if (B == TEXT("Y")) return FLinearColor(0.98f, 0.74f, 0.08f);
		return FLinearColor(0.3f, 0.32f, 0.36f);
	}
}

int32 UCMUIKit::PromptStyle = 0;
float UCMUIKit::AlphaMul = 1.f;
float UCMUIKit::ShadowA = 0.f;

FString UCMUIKit::StyleLabel(const FString& B)
{
	if (PromptStyle != 1) return B;
	if (B == TEXT("LB")) return TEXT("L1");
	if (B == TEXT("RB")) return TEXT("R1");
	if (B == TEXT("LT")) return TEXT("L2");
	if (B == TEXT("RT")) return TEXT("R2");
	if (B == TEXT("Start")) return TEXT("Options");
	if (B == TEXT("Back")) return TEXT("Share");
	return B;
}

float UCMUIKit::PadButtonWidth(const FString& InB, float R) const
{
	const FString B = IsFaceButton(InB) ? InB : StyleLabel(InB);
	if (IsFaceButton(B) || IsDPad(B) || B == TEXT("R3") || B == TEXT("L3") || B == TEXT("LS") || B == TEXT("RS")) return 2.f * R;
	const float PxCell = FMath::Max(1.f, FMath::RoundToFloat(2.f * R / 12.f));
	const float Px = FMath::Max(1.f, FMath::RoundToFloat(PxCell * 0.9f));
	return FMath::Max(2.f * R, TextWidth(B, Px) + 6.f * PxCell);
}

void UCMUIKit::PadButton(const FString& InB, float CX, float CY, float R, float Alpha)
{
	if (!Canvas) return;
	const bool bPS = PromptStyle == 1;
	const FString B = IsFaceButton(InB) ? InB : StyleLabel(InB);
	const bool bPadWord = IsPadWord(InB);
	// A 12 x 12 grid of chunky pixels.
	const float PxCell = FMath::Max(1.f, FMath::RoundToFloat(2.f * R / 12.f));
	const float Size = PxCell * 12.f;
	const float X0 = FMath::RoundToFloat(CX - Size * 0.5f), Y0 = FMath::RoundToFloat(CY - Size * 0.5f);
	auto Px = [&](int32 I, int32 J, const FLinearColor& C) { Rect(X0 + I * PxCell, Y0 + J * PxCell, PxCell, PxCell, C * FLinearColor(1, 1, 1, Alpha)); };
	const FLinearColor InkLine(0.03f, 0.03f, 0.05f, 1.f);
	const FLinearColor White(1.f, 1.f, 1.f, 1.f);
	auto Shade = [](const FLinearColor& C, float K) { return FLinearColor(C.R * K, C.G * K, C.B * K, 1.f); };
	auto Light = [](const FLinearColor& C, float K) { return FLinearColor(FMath::Lerp(C.R, 1.f, K), FMath::Lerp(C.G, 1.f, K), FMath::Lerp(C.B, 1.f, K), 1.f); };
	const float FontPxSize = FMath::Max(1.f, FMath::RoundToFloat(PxCell * 0.9f));

	if (IsDPad(B))
	{
		// A plus-shaped pad; the named arm is lit.
		const FLinearColor Base(0.26f, 0.28f, 0.32f, 1.f), Lit(0.92f, 0.94f, 1.f, 1.f);
		for (int32 J = 0; J < 12; ++J)
			for (int32 I = 0; I < 12; ++I)
			{
				const bool bV = I >= 4 && I <= 7, bH = J >= 4 && J <= 7;
				if (!bV && !bH) continue;
				const bool bEdge = (bV && (I == 4 || I == 7) && !bH) || (bH && (J == 4 || J == 7) && !bV) || I == 0 || I == 11 || J == 0 || J == 11;
				bool bArm = false;
				if (B == TEXT("Up")) bArm = bV && J < 4;
				else if (B == TEXT("Down")) bArm = bV && J > 7;
				else if (B == TEXT("Left")) bArm = bH && I < 4;
				else if (B == TEXT("Right")) bArm = bH && I > 7;
				FLinearColor C = bEdge ? InkLine : (bArm ? Lit : Base);
				if (!bEdge && !bArm && (I + J) < 9) { C = Light(Base, 0.18f); } // plastic sheen, top left
				if (!bEdge && !bArm && (I + J) > 15) { C = Shade(Base, 0.7f); }
				Px(I, J, C);
			}
		Px(5, 5, Shade(Base, 0.6f)); Px(6, 6, Shade(Base, 0.6f));
		return;
	}

	if (IsFaceButton(B) || B == TEXT("R3") || B == TEXT("L3") || B == TEXT("LS") || B == TEXT("RS"))
	{
		// A round button: dark rim, the colored face, a bright sheen band at the top left, a
		// specular highlight, and a shadowed lower right.
		// PlayStation style: a dark button carrying a pale shape instead of a coloured letter.
		const bool bShape = bPS && IsFaceButton(B);
		const FLinearColor Face = bShape ? FLinearColor(0.2f, 0.21f, 0.24f) : FaceColor(B);
		for (int32 J = 0; J < 12; ++J)
			for (int32 I = 0; I < 12; ++I)
			{
				const float DX = I - 5.5f, DY = J - 5.5f;
				const float D = FMath::Sqrt(DX * DX + DY * DY);
				if (D > 6.1f) continue;
				FLinearColor C;
				if (D > 5.1f) { C = InkLine; }
				else if (D > 4.3f) { C = Shade(Face, DY > 0 ? 0.55f : 0.75f); } // bevel
				else
				{
					C = Face;
					if (DX + DY < -3.5f) { C = Light(Face, 0.45f); }
					else if (DX + DY > 3.5f) { C = Shade(Face, 0.78f); }
				}
				Px(I, J, C);
			}
		Px(3, 2, White); Px(2, 3, White); Px(3, 3, Light(Face, 0.75f)); // specular
		if (bShape)
		{
			const FLinearColor Ink(0.9f, 0.93f, 0.97f, 1.f);
			for (int32 J = 0; J < 12; ++J)
				for (int32 I = 0; I < 12; ++I)
				{
					if (!FaceGlyph(B, I, J)) continue;
					Px(I, J + 1, FLinearColor(0.04f, 0.04f, 0.06f, 0.8f)); // a dark drop shadow
					Px(I, J, Ink);
				}
			return;
		}
		// The letter in dark ink, with a light emboss under it.
		const FString L = B.Left(1);
		const float TW = TextWidth(L, FontPxSize);
		const float TX = FMath::RoundToFloat(CX - TW * 0.5f + FontPxSize * 0.5f), TY = FMath::RoundToFloat(CY - 4.f * FontPxSize);
		Text(L, TX, TY + FontPxSize, FontPxSize, Light(Face, 0.5f) * FLinearColor(1, 1, 1, Alpha * 0.7f), false);
		Text(L, TX, TY, FontPxSize, FLinearColor(0.05f, 0.05f, 0.08f, Alpha), false);
		return;
	}

	// Shoulder buttons, Start / Back and keyboard keys: a rounded pixel keycap with a sheen.
	const bool bPad = bPadWord;
	const FLinearColor Face = bPad ? FLinearColor(0.3f, 0.32f, 0.36f, 1.f) : FLinearColor(0.88f, 0.9f, 0.93f, 1.f);
	const float W = PadButtonWidth(B, R);
	const int32 Cols = FMath::Max(12, FMath::RoundToInt(W / PxCell));
	const float KX0 = FMath::RoundToFloat(CX - Cols * PxCell * 0.5f);
	for (int32 J = 0; J < 12; ++J)
		for (int32 I = 0; I < Cols; ++I)
		{
			const bool bCorner = (I == 0 || I == Cols - 1) && (J == 0 || J == 11);
			if (bCorner) continue;
			const bool bEdge = I == 0 || I == Cols - 1 || J == 0 || J == 11;
			FLinearColor C = bEdge ? InkLine : Face;
			if (!bEdge && J >= 9) { C = Shade(Face, 0.6f); }        // the key's front edge
			else if (!bEdge && J <= 2) { C = Light(Face, 0.35f); }  // sheen
			Rect(KX0 + I * PxCell, Y0 + J * PxCell, PxCell, PxCell, C * FLinearColor(1, 1, 1, Alpha));
		}
	Rect(KX0 + 2 * PxCell, Y0 + 2 * PxCell, PxCell, PxCell, FLinearColor(1, 1, 1, Alpha));
	const float TW = TextWidth(B, FontPxSize);
	Text(B, FMath::RoundToFloat(CX - TW * 0.5f + FontPxSize * 0.5f), FMath::RoundToFloat(Y0 + 2.f * PxCell), FontPxSize, bPad ? FLinearColor(0.95f, 0.96f, 1.f, Alpha) : FLinearColor(0.08f, 0.08f, 0.12f, Alpha), false);
}

float UCMUIKit::TextWithButtons(const FString& Str, float X, float Y, float Px, const FLinearColor& Color, bool bDraw)
{
	// Words in braces are buttons, drawn a little taller than the text and centered on its line.
	const float R = 6.f * Px;
	float CX = X;
	int32 I = 0;
	while (I < Str.Len())
	{
		const int32 Open = Str.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, I);
		const FString Plain = Open < 0 ? Str.Mid(I) : Str.Mid(I, Open - I);
		if (!Plain.IsEmpty())
		{
			if (bDraw) { Text(Plain, CX, Y, Px, Color); }
			CX += TextWidth(Plain, Px);
		}
		if (Open < 0) break;
		const int32 Close = Str.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
		if (Close < 0) break;
		const FString Btn = Str.Mid(Open + 1, Close - Open - 1);
		const float BW = PadButtonWidth(Btn, R);
		if (bDraw) { PadButton(Btn, CX + BW * 0.5f, Y + 3.5f * Px, R, Color.A); }
		CX += BW + Px;
		I = Close + 1;
	}
	return CX - X;
}
