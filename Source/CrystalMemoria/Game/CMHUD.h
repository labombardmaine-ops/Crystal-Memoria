#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "CMHUD.generated.h"

class ACMArea;
class UCMMenu;

/** One slot of the action wheel: which ability it shows and which button triggers it. */
USTRUCT(BlueprintType)
struct FCMActionSlot
{
	GENERATED_BODY()

	/** Ability name asked of the hero (Sword, Bow, Fire, Potion, Heal, Dodge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") FName Ability;
	/** Pixel-art icon: Sword, Bow, Fire, Potion. Defaults to the ability name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") FName Icon;
	/** Button letter shown at the wheel's center. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") FString Button;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") FLinearColor ButtonColor = FLinearColor::White;
	/** Shows the Memory Charge pips beside this slot while charging. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD") bool bShowCharge = false;
};

/**
 * Crystal Memoria HUD, drawn with Canvas (no texture assets needed):
 * HP and MP crystal vials and the gold/EXP counters (bottom left), the four-slot action wheel
 * (top right), a circular voxel minimap drawn from the area's tile map (bottom right),
 * plus centered messages, the interaction prompt and the dialogue box.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMHUD : public AHUD
{
	GENERATED_BODY()

public:
	ACMHUD();
	virtual void DrawHUD() override;
	/** The HUD proper (DrawHUD adds overlays that sit above everything, menus included). */
	void DrawHUDBody();
	/** v0.8.0: "Preparing shaders" with a bar while pipeline states compile in the background. */
	void DrawShaderProgress();
	int32 ShaderPeak = 0;
	float ShaderShownAt = -1.f, ShaderDoneAt = -1.f;
	virtual void BeginPlay() override;
	UCMMenu* GetMenu() const { return Menu; }

	/** Wheel slots in order: top, left, right, bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	TArray<FCMActionSlot> ActionSlots;

	/** The A / E prompt above the thing you can use. */
	void DrawInteractPrompt(const class ACMHero* Hero, class UCMUIKit* Kit, float UI);
	TWeakObjectPtr<const AActor> PromptActor;
	FVector PromptWorld = FVector::ZeroVector;
	FString PromptText;
	float PromptPop = 0.f, PromptAlpha = 0.f;

	/** World width shown by the minimap, in cm. */
	UPROPERTY(EditAnywhere, Category = "HUD")
	float MinimapWorldWidth = 3000.f;

private:
	// Shapes
	void DrawPoly(const TArray<FVector2D>& Pts, const FLinearColor& Color);
	void DrawOutline(const TArray<FVector2D>& Pts, const FLinearColor& Color, float Thickness);
	void DrawDisc(const FVector2D& C, float R, const FLinearColor& Color, int32 Segments = 32);
	void DrawRing(const FVector2D& C, float R0, float R1, const FLinearColor& Color, int32 Segments = 48);
	/** HUD glass redesign: the Options menu's frosted glass on any convex shape, and its parts. */
	void DrawGlassPoly(const TArray<FVector2D>& Pts, float UI, float Alpha = 1.f, float Highlight = 0.f, bool bEdge = true);
	void DrawGlassEdge(const TArray<FVector2D>& Pts, float UI, float Alpha = 1.f, float Highlight = 0.f);
	void DrawGradPoly(const TArray<FVector2D>& Pts, const FLinearColor& Top, const FLinearColor& Bottom);
	void DrawBand(const TArray<FVector2D>& Pts, const FLinearColor& Color, float Thickness);
	void DrawPixelIcon(FName Icon, float X, float Y, float Pixel, bool bGray);
	void DrawPanel(float X, float Y, float W, float H);
	void DrawCrystal(float CX, float CY, float Size, float Fill, bool bFull);
	void DrawTextShadow(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale = 1.f);
	void DrawTextBold(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale);

	// Widgets
	/** Index 0 = HP, 1 = MP (each vial keeps its own animated level and slosh). */
	void DrawVial(int32 Index, float CX, float Top, float Bottom, float HalfW, float Target, const FLinearColor& Liquid, const FString& Label, float UI);
	void DrawCounters(const class ACMHero* Hero, float X, float Bottom, float UI);
	void DrawActionWheel(const class ACMHero* Hero, float UI);
	void DrawMinimap(const class ACMHero* Hero, float UI);
	void DrawDialogue(const class ACMGameMode* GM, float UI);

	/** Splits text into lines that fit MaxWidth. */
	TArray<FString> WrapText(const FString& Text, UFont* Font, float Scale, float MaxWidth);

	UPROPERTY(Transient) TObjectPtr<UCMMenu> Menu;
	/** World time when play first started (after the title screen); the controls hint shows from then. */
	float HintStart = -1.f;
	TWeakObjectPtr<ACMArea> Area;
	float VialLevel[3] = { -1.f, -1.f, -1.f };
	float VialLag[3] = { -1.f, -1.f, -1.f };
	float VialSlosh[3] = { 0.f, 0.f, 0.f };
	/** The D-pad under the action wheel, with the items put on its four directions. */
	void DrawDPad(const class ACMHero* Hero, const FVector2D& Center, float UI);
	/** The time of day on a small glass tab with its top-left at X, Y; returns its height. */
	float DrawClock(float X, float Y, float UI);
	/** v0.8.0: the area intro's big title (ACMCinematic). */
	void DrawCineTitle(class UCMUIKit* Kit, float UI);
	/** v0.8.0 targeting: a ground ring under the locked enemy, and stagger arcs over big ones. */
	void DrawLockRing(const class ACMHero* Hero);
	void DrawStaggerArcs(const class ACMHero* Hero);
	TWeakObjectPtr<const AActor> RingTarget;
	float RingLockedAt = -10.f;
	void DrawTitleCard(const class ACMGameMode* GM, class UCMUIKit* Kit, float UI);
	void DrawBubbles(const class ACMGameMode* GM, class UCMUIKit* Kit, float UI);
	float Letterbox = 0.f;

	// v0.7.8: HUD display option (On / Off / Dynamic), the HUD behind menus, and assignments
	// flying into their slots.
	/** Everything the HUD widgets draw is multiplied by this. */
	float HudAlpha = 1.f;
	/** v0.7.8: the drop-shadow pass is drawing (no state changes, the minimap as one disc). */
	bool bShadowPass = false;
	FLinearColor Ink(const FLinearColor& C) const;
	/** The faded-in amount (0..1) the HUD widgets are drawn at in play. */
	float HudShown = 1.f;
	double LastActivity = -100.0;
	uint32 LastSignature = 0;
	/** Draws the vials, counters, wheel, minimap and clock at an alpha. */
	void DrawHudWidgets(ACMHero* Hero, float UI, float Alpha);
	void DrawHudWidgetsPass(class ACMHero* Hero, float UI, float Alpha);
	/** Whether something worth seeing just happened (Dynamic mode). */
	void TrackActivity(const ACMHero* Hero);
	void HRect(const FLinearColor& C, float X, float Y, float W, float H) { DrawRect(Ink(C), X, Y, W, H); }
	void HLine(float X0, float Y0, float X1, float Y1, const FLinearColor& C, float T = 0.f) { DrawLine(X0, Y0, X1, Y1, Ink(C), T); }
	void HText(const FString& S, const FLinearColor& C, float X, float Y, UFont* F = nullptr, float Scale = 1.f) { DrawText(S, Ink(C), X, Y, F, Scale); }
	/** Where each binding's slot is on screen (from the last frame drawn) and its half size. */
	FVector2D SlotPos[8];
	float SlotHalf[8] = { 0 };
	FName ShownBind[8];
	struct FAssignFX { float T = -1.f; FVector2D From = FVector2D::ZeroVector; FName Icon, Old; };
	FAssignFX Assign[8];
	bool IsAssigning(int32 Slot) const { return Slot >= 0 && Slot < 8 && Assign[Slot].T >= 0.f && Assign[Slot].T < AssignTime; }
	static constexpr float AssignTime = 0.34f;
	void TickAssignments(const ACMHero* Hero, float Dt);
	void DrawAssignments(float UI);

	// HUD touch-ups (Matt): when gold is picked up the HUD coin does a spin-hop and settles, and a
	// small bold green "+N" fades up out of the gold count's top-right corner. Pickups that land
	// while the "+N" is still up merge into one rising total instead of stacking.
	void TickCoin(const ACMHero* Hero, float Dt);
	void DrawEllipse(const FVector2D& C, float RX, float RY, const FLinearColor& Color, int32 Segments = 32);
	TWeakObjectPtr<const ACMHero> CoinHero;
	int32 CoinSeen = -1;
	/** Seconds since the coin's spin-hop started (< 0: resting). */
	float CoinHopT = -1.f;
	/** The "+N" total, seconds since it last (re)started, how far it has risen (0..1) and a kick when a pickup merges in. */
	int32 CoinPopAmount = 0;
	float CoinPopT = -1.f;
	float CoinPopRise = 0.f;
	float CoinPopBump = 0.f;
	static constexpr float CoinHopTime = 0.55f;
	static constexpr float CoinPopLife = 1.25f;
public:
	/** For tests: the "+N" total on screen (0 when none) and whether the coin is mid spin-hop. */
	int32 GetCoinPopAmount() const { return CoinPopT >= 0.f && CoinPopT < CoinPopLife ? CoinPopAmount : 0; }
	bool IsCoinHopping() const { return CoinHopT >= 0.f && CoinHopT < CoinHopTime; }
	/** For tests: how many assignment animations are running, and the HUD's current alpha in play. */
	int32 NumAssigning() const { int32 N = 0; for (int32 I = 0; I < 8; ++I) { N += IsAssigning(I) ? 1 : 0; } return N; }
	float GetHudShown() const { return HudShown; }
	FName GetShownBind(int32 Slot) const { return Slot >= 0 && Slot < 8 ? ShownBind[Slot] : NAME_None; }
};
