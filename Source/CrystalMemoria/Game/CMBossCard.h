#pragma once

#include "CoreMinimal.h"

class UTexture2D;
class AHUD;
class UCanvas;

/**
 * v0.7.8: a boss's title card, drawn from Matt's art instead of the plain boss name.
 * Data: Content/BossCards/BossCards.json, one entry per boss:
 *   { "boss": "BehemothSnapper", "image": "boss_title_behemoth.png", "mode": "overlay", "holdSeconds": 2.0, "frames": true }
 * mode "overlay": title-only art over the live fight; its corner frames are pinned to the screen's
 *   corners ("frames": true) and the lockup keeps its place low centre, at any aspect, never stretched.
 * mode "splash": art that includes the creature, letterboxed whole over a dark veil.
 * Entries under "alternates" are not used; move one up into "cards" to swap.
 * No art file: the game falls back to the plain boss name. Any key or button fades the card
 * out early; it never takes the input (the game still gets the press).
 */
struct FCMBossCard
{
	FName Boss;
	FString Image;
	bool bSplash = false;
	float Hold = 2.f;
	bool bFrames = true;
	float FadeIn = 0.35f, FadeOut = 0.5f;   // FadeOut: how long the exit takes, whatever its style
	/** How it leaves ("exit"): 0 fade, 1 swipe away diagonally to the lower right, 2 fold away from the lower right corner like paper. */
	int32 Exit = 0;
	UTexture2D* Texture = nullptr;      // loaded on first use; null if the file is missing
	int32 W = 0, H = 0;
	/** In image pixels: the corner-frame boxes (TL, TR, BL, BR; empty if none) and the lockup box. */
	FBox2D Corners[4];
	FBox2D Lockup;

	float Total() const { return FadeIn + Hold + FadeOut; }

	/** The card for a boss, its art loaded, or null (no entry or no art). */
	static FCMBossCard* Find(FName Boss);
	/** Draw at Alpha (0..1) on the HUD's canvas. */
	void Draw(AHUD* Hud, UCanvas* Canvas, float Alpha, float ExitT = 0.f) const;
	/** Start / stop watching for any key or button (the skip); WasSkipped since the last Start. */
	static void WatchSkip(bool bOn);
	static bool WasSkipped();
};
