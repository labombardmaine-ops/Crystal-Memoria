#include "Game/CMHUD.h"
#include "Game/CMGameMode.h"
#include "Characters/CMHero.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "CanvasItem.h"

namespace
{
	const FLinearColor PanelColor(0.03f, 0.05f, 0.09f, 0.72f);
	const FLinearColor EdgeColor(0.55f, 0.85f, 0.95f, 0.9f);
	const FLinearColor HPColor(0.92f, 0.28f, 0.32f, 1.f);
	const FLinearColor HPLagColor(1.f, 0.85f, 0.6f, 1.f);
	const FLinearColor MPColor(0.32f, 0.62f, 1.f, 1.f);
	const FLinearColor BarBack(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor TextColor(0.95f, 0.96f, 0.9f, 1.f);
	const FLinearColor CrystalOn(0.55f, 0.95f, 1.f, 1.f);
	const FLinearColor CrystalOff(0.15f, 0.25f, 0.3f, 0.9f);
}

void ACMHUD::DrawPanel(float X, float Y, float W, float H)
{
	DrawRect(PanelColor, X, Y, W, H);
	DrawRect(EdgeColor, X, Y, W, 2.f);
	DrawRect(EdgeColor, X, Y + H - 2.f, W, 2.f);
	DrawRect(EdgeColor * FLinearColor(1, 1, 1, 0.5f), X, Y, 2.f, H);
	DrawRect(EdgeColor * FLinearColor(1, 1, 1, 0.5f), X + W - 2.f, Y, 2.f, H);
}

void ACMHUD::DrawBar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill, const FLinearColor& Back)
{
	DrawRect(Back, X, Y, W, H);
	DrawRect(Fill, X, Y, W * FMath::Clamp(Fraction, 0.f, 1.f), H);
	DrawRect(FLinearColor(1, 1, 1, 0.18f), X, Y, W * FMath::Clamp(Fraction, 0.f, 1.f), H * 0.35f); // shine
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
		DrawRect(FLinearColor(0, 0, 0, 0.6f), CX - W * 0.5f - 1.f, Y - 0.5f, W + 2.f, RowH + 1.f);
		DrawRect(C, CX - W * 0.5f, Y, W, RowH);
	}
}

void ACMHUD::DrawTextShadow(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale)
{
	DrawText(Text, FLinearColor(0, 0, 0, Color.A * 0.8f), X + 2.f, Y + 2.f, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void ACMHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const float UI = FMath::Clamp(Canvas->ClipY / 1080.f, 0.6f, 2.5f);
	UFont* Font = GEngine->GetMediumFont();
	UFont* Large = GEngine->GetLargeFont();

	ACMHero* Hero = Cast<ACMHero>(GetOwningPawn());
	if (Hero)
	{
		const float PX = 24.f * UI, PY = 24.f * UI, PW = 380.f * UI, PH = 112.f * UI;
		DrawPanel(PX, PY, PW, PH);

		// HP with a lagging "damage" segment.
		const float HPFrac = Hero->GetHealthFraction();
		if (DisplayedHP < 0.f || DisplayedHP < HPFrac) { DisplayedHP = HPFrac; }
		DisplayedHP = FMath::FInterpTo(DisplayedHP, HPFrac, GetWorld()->GetDeltaSeconds(), 3.f);
		const float BX = PX + 110.f * UI, BW = PW - 130.f * UI;
		DrawTextShadow(TEXT("HP"), PX + 16.f * UI, PY + 14.f * UI, TextColor, Font, UI);
		DrawBar(BX, PY + 16.f * UI, BW, 16.f * UI, DisplayedHP, HPLagColor, BarBack);
		DrawRect(HPColor, BX, PY + 16.f * UI, BW * HPFrac, 16.f * UI);
		DrawTextShadow(FString::Printf(TEXT("%d/%d"), FMath::CeilToInt(Hero->Health), FMath::RoundToInt(Hero->MaxHealth)),
			BX + BW - 90.f * UI, PY + 34.f * UI, TextColor * FLinearColor(1, 1, 1, 0.8f), Font, UI * 0.8f);

		DrawTextShadow(TEXT("MP"), PX + 16.f * UI, PY + 50.f * UI, TextColor, Font, UI);
		DrawBar(BX, PY + 54.f * UI, BW, 10.f * UI, Hero->MP / FMath::Max(1.f, Hero->MaxMP), MPColor, BarBack);

		// Memory Charge crystals.
		DrawTextShadow(TEXT("MEMORY"), PX + 16.f * UI, PY + 78.f * UI, TextColor * FLinearColor(1, 1, 1, 0.75f), Font, UI * 0.8f);
		const float Charge = Hero->GetChargeProgress();
		for (int32 I = 0; I < 3; ++I)
		{
			const float Fill = FMath::Clamp(Charge - I, 0.f, 1.f);
			DrawCrystal(BX + 14.f * UI + I * 34.f * UI, PY + 88.f * UI, 26.f * UI, Fill, Fill >= 1.f && Hero->IsCharging());
		}

		// Level, XP, gold (top right).
		const float RW = 250.f * UI, RX = Canvas->ClipX - RW - 24.f * UI;
		DrawPanel(RX, PY, RW, 84.f * UI);
		DrawTextShadow(FString::Printf(TEXT("LV %d"), Hero->Level), RX + 16.f * UI, PY + 10.f * UI, TextColor, Large, UI * 0.75f);
		DrawTextShadow(FString::Printf(TEXT("%d G"), Hero->Gold), RX + RW - 100.f * UI, PY + 14.f * UI, FLinearColor(1.f, 0.85f, 0.35f), Font, UI);
		DrawTextShadow(FString::Printf(TEXT("XP %d / %d"), Hero->XP, Hero->XPToNextLevel()), RX + 16.f * UI, PY + 46.f * UI, TextColor * FLinearColor(1, 1, 1, 0.8f), Font, UI * 0.85f);
		DrawBar(RX + 16.f * UI, PY + 68.f * UI, RW - 32.f * UI, 5.f * UI, Hero->XP / (float)FMath::Max(1, Hero->XPToNextLevel()), FLinearColor(0.75f, 0.95f, 0.5f), BarBack);
	}

	// Centered message.
	if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		const float A = GM->GetMessageAlpha();
		if (A > 0.f)
		{
			const FString Msg = GM->GetMessage().ToString();
			float TW = 0.f, TH = 0.f;
			GetTextSize(Msg, TW, TH, Large, UI * 0.9f);
			const float X = (Canvas->ClipX - TW) * 0.5f, Y = Canvas->ClipY * 0.2f;
			DrawRect(FLinearColor(0.03f, 0.05f, 0.09f, 0.6f * A), X - 24.f * UI, Y - 10.f * UI, TW + 48.f * UI, TH + 20.f * UI);
			DrawTextShadow(Msg, X, Y, FLinearColor(1.f, 1.f, 1.f, A), Large, UI * 0.9f);
		}
	}

	// Dialogue box, or the interaction prompt.
	if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		if (GM->IsDialogueOpen())
		{
			DrawDialogue(GM, UI);
			return;
		}
	}
	if (Hero)
	{
		const FText Prompt = Hero->GetInteractPrompt();
		if (!Prompt.IsEmpty())
		{
			const FString P = Prompt.ToString();
			float TW = 0.f, TH = 0.f;
			GetTextSize(P, TW, TH, Font, UI);
			const float X = (Canvas->ClipX - TW) * 0.5f, Y = Canvas->ClipY * 0.68f;
			DrawRect(PanelColor, X - 16.f * UI, Y - 8.f * UI, TW + 32.f * UI, TH + 16.f * UI);
			DrawRect(EdgeColor, X - 16.f * UI, Y + TH + 6.f * UI, TW + 32.f * UI, 2.f);
			DrawTextShadow(P, X, Y, TextColor, Font, UI);
		}
	}

	// Controls hint for the first seconds.
	if (GetWorld()->GetTimeSeconds() < 12.f)
	{
		const FString Hint = TEXT("Move: WASD / stick   Attack: J / Space / LMB (hold to charge)   Dodge: K / Shift / RMB   Heal: Q   Talk: E   Zoom: wheel");
		float TW = 0.f, TH = 0.f;
		GetTextSize(Hint, TW, TH, Font, UI * 0.85f);
		DrawTextShadow(Hint, (Canvas->ClipX - TW) * 0.5f, Canvas->ClipY - 60.f * UI, TextColor * FLinearColor(1, 1, 1, 0.85f), Font, UI * 0.85f);
	}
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
	UFont* Large = GEngine->GetLargeFont();
	const float W = FMath::Min(1100.f * UI, Canvas->ClipX - 80.f * UI);
	const float H = 150.f * UI;
	const float X = (Canvas->ClipX - W) * 0.5f, Y = Canvas->ClipY - H - 40.f * UI;
	DrawPanel(X, Y, W, H);

	// Speaker name tab.
	const FString Speaker = GM->GetDialogueSpeaker().ToString();
	float SW = 0.f, SH = 0.f;
	GetTextSize(Speaker, SW, SH, Large, UI * 0.7f);
	DrawPanel(X + 24.f * UI, Y - SH - 14.f * UI, SW + 32.f * UI, SH + 14.f * UI);
	DrawTextShadow(Speaker, X + 40.f * UI, Y - SH - 7.f * UI, FLinearColor(1.f, 0.85f, 0.45f), Large, UI * 0.7f);

	// Page text with a typewriter reveal.
	const FString Page = GM->GetDialoguePage().ToString();
	const int32 Shown = FMath::Clamp(FMath::FloorToInt(GM->GetDialoguePageAge() * 60.f), 0, Page.Len());
	const TArray<FString> Lines = WrapText(Page, Font, UI * 1.1f, W - 64.f * UI);
	int32 Remaining = Shown;
	float LY = Y + 26.f * UI;
	for (const FString& L : Lines)
	{
		if (Remaining <= 0) break;
		DrawTextShadow(L.Left(Remaining), X + 32.f * UI, LY, TextColor, Font, UI * 1.1f);
		Remaining -= L.Len() + 1;
		LY += 34.f * UI;
	}

	// Advance hint, blinking once the page is fully shown.
	if (Shown >= Page.Len())
	{
		const FString Next = GM->IsLastDialoguePage() ? TEXT("E / (B)  Close") : TEXT("E / (B)  Next");
		const float A = 0.55f + 0.45f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 5.f);
		float NW = 0.f, NH = 0.f;
		GetTextSize(Next, NW, NH, Font, UI * 0.85f);
		DrawTextShadow(Next, X + W - NW - 24.f * UI, Y + H - NH - 14.f * UI, TextColor * FLinearColor(1, 1, 1, A), Font, UI * 0.85f);
	}
}
