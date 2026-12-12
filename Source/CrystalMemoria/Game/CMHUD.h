#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "CMHUD.generated.h"

/**
 * Crystal Memoria HUD, drawn with Canvas (no assets needed):
 * top-left panel with HP and MP bars and three Memory Charge crystals,
 * top-right level, XP and gold, plus centered area/event messages.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawPanel(float X, float Y, float W, float H);
	void DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill, const FLinearColor& Back);
	void DrawCrystal(float CX, float CY, float Size, float Fill, bool bFull);
	void DrawTextShadow(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale = 1.f);
	void DrawDialogue(const class ACMGameMode* GM, float UI);
	/** Splits text into lines that fit MaxWidth. */
	TArray<FString> WrapText(const FString& Text, UFont* Font, float Scale, float MaxWidth);
	float DisplayedHP = -1.f;
};
