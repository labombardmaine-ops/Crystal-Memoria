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
	void DrawClock(float UI);
	void DrawTitleCard(const class ACMGameMode* GM, class UCMUIKit* Kit, float UI);
	void DrawBubbles(const class ACMGameMode* GM, class UCMUIKit* Kit, float UI);
	float Letterbox = 0.f;
};
