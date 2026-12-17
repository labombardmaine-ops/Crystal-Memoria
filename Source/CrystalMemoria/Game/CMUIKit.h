#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "CMUIKit.generated.h"

class UCanvas;
class UTexture2D;

/**
 * Crystal Memoria's UI drawing kit, used with Canvas: frosted glass panels with a thin
 * glowing pale-cyan border, the game's own 5x8 pixel font, and pixel-art icons.
 * Sizes are in screen pixels; Scale() is the screen height / 1080.
 */
UCLASS()
class CRYSTALMEMORIA_API UCMUIKit : public UObject
{
	GENERATED_BODY()

public:
	/** Call at the start of each frame's drawing. */
	void Begin(UCanvas* InCanvas);
	UCanvas* GetCanvas() const { return Canvas; }
	float Scale() const { return S; }

	// --- Pixel font. Px = screen pixels per font pixel. ---
	float TextWidth(const FString& Text, float Px) const;
	static float LineHeight(float Px) { return 11.f * Px; }
	void Text(const FString& Text, float X, float Y, float Px, const FLinearColor& Color, bool bShadow = true);
	/** Bold: the text drawn twice, the second copy a font pixel to the right (the pixel font has no bold face). */
	void TextBold(const FString& Text, float X, float Y, float Px, const FLinearColor& Color, bool bShadow = true);
	/** TextWidth for TextBold. */
	float TextWidthBold(const FString& Text, float Px) const { return TextWidth(Text, Px) + FMath::Max(1.f, FMath::RoundToFloat(Px * 0.5f)); }
	void TextCentered(const FString& Text, float CX, float Y, float Px, const FLinearColor& Color, bool bShadow = true);
	void TextRight(const FString& Text, float RightX, float Y, float Px, const FLinearColor& Color, bool bShadow = true);
	/** Splits text into lines no wider than MaxWidth. */
	TArray<FString> Wrap(const FString& Text, float Px, float MaxWidth) const;
	/** A font pixel size that stays crisp: a whole number of screen pixels, about Base at 1080p. */
	float FontPx(float Base) const { return FMath::Max(1.f, FMath::RoundToFloat(Base * S)); }

	// --- Shapes ---
	void Rect(float X, float Y, float W, float H, const FLinearColor& Color);
	void RoundRect(float X, float Y, float W, float H, float Radius, const FLinearColor& Top, const FLinearColor& Bottom);
	void RoundOutline(float X, float Y, float W, float H, float Radius, const FLinearColor& Color, float Thickness);
	void Poly(const TArray<FVector2D>& Pts, const FLinearColor& Color);
	void Diamond(float CX, float CY, float R, const FLinearColor& Color);

	/** A frosted glass panel. Highlight brightens the fill and the glow (focused buttons). */
	void Glass(float X, float Y, float W, float H, float Alpha = 1.f, float Highlight = 0.f, float Radius = -1.f);
	/**
	 * A glass box turned 45 degrees (a diamond) around CX, CY; R is half its diagonal, so a box of
	 * side A has R = A / sqrt(2). bGold gives it a gold edge and glow
	 * twice as thick, over the usual glass (the Memoria slot).
	 */
	void GlassDiamond(float CX, float CY, float R, float Alpha = 1.f, float Highlight = 0.f, bool bGold = false);
	/** A diamond's outline, Thickness wide, inside the diamond of half-diagonal R. */
	void DiamondOutline(float CX, float CY, float R, const FLinearColor& Color, float Thickness);

	/**
	 * A controller button drawn as pixel art with a glossy plastic sheen, centered on CX, CY with
	 * radius R: A B X Y (colored faces), LB RB LT RT, R3, Start, Back, the D-pad (Up, Down, Left,
	 * Right or DPad for the whole pad), or a keyboard key (any other label, drawn as a keycap).
	 */
	void PadButton(const FString& Button, float CX, float CY, float R, float Alpha = 1.f);
	/**
	 * v0.7.8: which controller's buttons every prompt shows: 0 Xbox style (A B X Y, LB RB LT RT),
	 * 1 PlayStation style (the four shapes, L1 R1 L2 R2). Prompts are always named in the Xbox
	 * style in code and text; PadButton draws them in the chosen style.
	 */
	static int32 PromptStyle;
	/** v0.7.8: every kit drawing call is multiplied by this (the HUD fades with it). Keep at 1 otherwise. */
	static float AlphaMul;
	/** v0.7.8: the HUD's drop-shadow pass: > 0 draws everything as a dark shadow at this opacity. */
	static float ShadowA;
	/** A colour for drawing now: faded by AlphaMul, or the shadow's dark when in the shadow pass. */
	static FLinearColor Ink(const FLinearColor& C) { return ShadowA > 0.f ? FLinearColor(0.f, 0.f, 0.02f, C.A * AlphaMul * ShadowA) : FLinearColor(C.R, C.G, C.B, C.A * AlphaMul); }
	/** The label a shoulder / system button carries in the current style (LB -> L1 and so on). */
	static FString StyleLabel(const FString& Button);
	/** Width PadButton needs for a label at radius R (keycaps grow with longer labels). */
	float PadButtonWidth(const FString& Button, float R) const;
	/** Text with button glyphs: words in braces, like "Press {X} {Y} {B} or {DPad}", draw as buttons. Returns the width. */
	float TextWithButtons(const FString& Text, float X, float Y, float Px, const FLinearColor& Color, bool bDraw = true);

	/** Pixel-art icon (Sword, Bow, Fire, Potion, Tunic, Shield, Coin, Crystal) of 12x12 pixels. */
	void Icon(FName Icon, float X, float Y, float Pixel, float Alpha = 1.f);

	// Palette
	static const FLinearColor TextColor;
	static const FLinearColor TextDim;
	static const FLinearColor Accent;     // pale cyan
	static const FLinearColor GoldText;

private:
	void EnsureFont();
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FontTexture;
	UPROPERTY(Transient) TObjectPtr<UCanvas> Canvas;
	float S = 1.f;
};
