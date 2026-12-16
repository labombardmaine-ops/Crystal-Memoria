// v0.8.0: New Game asks the hero's name, then the month of birth, before the journey starts.
// Part of UCMMenu (immediate-mode glass widgets, see CMMenu.cpp). The name is typed on the
// keyboard, or picked letter by letter from an on-screen grid with the gamepad or the mouse.
#include "Game/CMMenu.h"
#include "Game/CMGameInstance.h"
#include "Game/CMHUD.h"
#include "Game/CMPlayerController.h"
#include "Game/CMSfx.h"
#include "Game/CMUIKit.h"
#include "CrystalMemoria.h"
#include "Engine/Canvas.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"

namespace
{
	/** The on-screen letters, three rows of thirteen (letters show in lower case with Caps off). */
	const TCHAR* const NameRows[3] = { TEXT("ABCDEFGHIJKLM"), TEXT("NOPQRSTUVWXYZ"), TEXT("0123456789-'.") };
	constexpr int32 NameCols = 13;

	/** The character a keyboard key types into the name (0: none). Shift and Caps Lock pick the case. */
	TCHAR NameCharForKey(const FKey& K)
	{
		static const FKey Letters[26] = {
			EKeys::A, EKeys::B, EKeys::C, EKeys::D, EKeys::E, EKeys::F, EKeys::G, EKeys::H, EKeys::I, EKeys::J, EKeys::K, EKeys::L, EKeys::M,
			EKeys::N, EKeys::O, EKeys::P, EKeys::Q, EKeys::R, EKeys::S, EKeys::T, EKeys::U, EKeys::V, EKeys::W, EKeys::X, EKeys::Y, EKeys::Z };
		static const FKey Digits[10] = { EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		static const FKey PadDigits[10] = { EKeys::NumPadZero, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour,
			EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine };
		bool bShift = false, bCaps = false;
		if (FSlateApplication::IsInitialized())
		{
			const FModifierKeysState Mods = FSlateApplication::Get().GetModifierKeys();
			bShift = Mods.IsShiftDown();
			bCaps = Mods.AreCapsLocked();
		}
		for (int32 I = 0; I < 26; ++I) { if (K == Letters[I]) { return (TCHAR)((bShift != bCaps ? TEXT('A') : TEXT('a')) + I); } }
		for (int32 I = 0; I < 10; ++I) { if ((K == Digits[I] && !bShift) || K == PadDigits[I]) { return (TCHAR)(TEXT('0') + I); } }
		if (K == EKeys::SpaceBar) return TEXT(' ');
		if ((K == EKeys::Hyphen && !bShift) || K == EKeys::Subtract) return TEXT('-');
		if (K == EKeys::Apostrophe && !bShift) return TEXT('\'');
		if ((K == EKeys::Period && !bShift) || K == EKeys::Decimal) return TEXT('.');
		return 0;
	}
}

void UCMMenu::BeginNewGame()
{
	NameEntry = UCMGameInstance::DefaultHeroName();
	NameStep = 0;
	NameMonth = 0;
	bNameCaps = true;
	bNameFresh = true;
	NameNote.Reset();
	NameNoteTime = -10.f;
	Open(ECMScreen::NewGame);
	DefaultFocus = TEXT("NK0");
	Focus = DefaultFocus;
	SoundFocus = Focus;
	UE_LOG(LogCrystal, Log, TEXT("New Game: name entry"));
}

// =================================================================================================
// Input
// =================================================================================================

bool UCMMenu::HandleNewGameKey(const FKey& Key, EInputEvent Event)
{
	const bool bPress = Event == IE_Pressed;
	if (NameStep == 1)
	{
		// Month of birth: back to the name. Everything else is the usual menu (move, Enter / (A) picks).
		if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right)
		{
			if (bPress)
			{
				PlayUI(TEXT("UIBack"));
				NameStep = 0;
				Focus = TEXT("NKOK");
			}
			return true;
		}
		return false;
	}

	if (Key == EKeys::Escape) { if (bPress) { NameBackToTitle(); } return true; }
	// Enter (keyboard) or Start (gamepad): the name is done.
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_Special_Right)
	{
		if (bPress) { PlayUI(TEXT("UIConfirm")); NameSubmit(); }
		return true;
	}
	if (Key == EKeys::BackSpace || Key == EKeys::Delete || Key == EKeys::Gamepad_FaceButton_Right)
	{
		// (B) on an empty name goes back to the title (a fresh press only: holding it just deletes).
		if (Key == EKeys::Gamepad_FaceButton_Right && NameEntry.IsEmpty())
		{
			if (bPress) { NameBackToTitle(); }
			return true;
		}
		NameDelete();
		return true;
	}
	if (Key == EKeys::Gamepad_FaceButton_Left) { NameType(TEXT(' '), true); return true; }
	if (Key == EKeys::Gamepad_FaceButton_Top)
	{
		if (bPress) { bNameCaps = !bNameCaps; PlayUI(TEXT("UIMove")); }
		return true;
	}
	// The keyboard types (W A S D and Space too; the arrows still move around the letters).
	if (const TCHAR Ch = NameCharForKey(Key))
	{
		NameType(Ch, false);
		return true;
	}
	return false;
}

void UCMMenu::NameType(TCHAR Ch, bool bFromGrid)
{
	const FString Current = bNameFresh ? FString() : NameEntry;
	// No leading or double spaces.
	if (Ch == TEXT(' ') && (Current.IsEmpty() || Current.EndsWith(TEXT(" "))))
	{
		PlayUI(TEXT("UIError"));
		return;
	}
	if (Current.Len() >= MaxNameLen)
	{
		NameNote = FString::Printf(TEXT("A name can have up to %d letters."), MaxNameLen);
		NameNoteTime = Now;
		PlayUI(TEXT("UIError"));
		return;
	}
	// The default name still showing is replaced by the first letter typed.
	NameEntry = Current;
	bNameFresh = false;
	const bool bWasEmpty = NameEntry.IsEmpty();
	NameEntry.AppendChar(Ch);
	if (!bFromGrid && HUD.IsValid()) { CMSfx::Play(HUD.Get(), TEXT("TextBlip"), 0.45f, 1.f, 0.08f); }
	// On-screen letters: a capital to start each word, then small letters.
	if (Ch == TEXT(' ')) { bNameCaps = true; }
	else if (bFromGrid && bWasEmpty && bNameCaps && FChar::IsAlpha(Ch)) { bNameCaps = false; }
}

void UCMMenu::NameDelete()
{
	bNameFresh = false;
	if (NameEntry.IsEmpty())
	{
		PlayUI(TEXT("UIError"));
		return;
	}
	NameEntry.LeftChopInline(1);
	PlayUI(TEXT("UIBack"));
	if (NameEntry.IsEmpty() || NameEntry.EndsWith(TEXT(" "))) { bNameCaps = true; }
}

void UCMMenu::NameSubmit()
{
	NameEntry.TrimStartAndEndInline();
	if (NameEntry.IsEmpty())
	{
		NameNote = TEXT("Your hero needs a name.");
		NameNoteTime = Now;
		PlayUI(TEXT("UIError"));
		return;
	}
	bNameFresh = false;
	NameStep = 1;
	Focus = FName(*FString::Printf(TEXT("NM%d"), FMath::Clamp(NameMonth, 1, 12)));
	SoundFocus = Focus;
	UE_LOG(LogCrystal, Log, TEXT("New Game: name \"%s\""), *NameEntry);
}

void UCMMenu::NameBackToTitle()
{
	PlayUI(TEXT("UIBack"));
	Open(ECMScreen::Title);
	Focus = TEXT("TNew");
}

void UCMMenu::StartJourney()
{
	if (UCMGameInstance* G = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr)
	{
		G->HeroName = NameEntry;
		G->BirthMonth = FMath::Clamp(NameMonth, 0, 12);
		G->PlayTime = 0.f;
	}
	UE_LOG(LogCrystal, Log, TEXT("New Game: %s, born in %s, sets out"), *NameEntry, *UCMGameInstance::MonthName(NameMonth));
	Close();
}

// =================================================================================================
// Drawing
// =================================================================================================

bool UCMMenu::NameKey(FName Id, float X, float Y, float W, float H, const FString& Label)
{
	const float S = Kit->Scale();
	Register(Id, X, Y, W, H);
	const float F = FocusAnim(Id);
	Kit->Glass(X, Y, W, H, Appear, F, 10.f * S);
	if (F > 0.01f)
	{
		FLinearColor Rim = UCMUIKit::Accent; Rim.A = F * Appear;
		Kit->RoundOutline(X, Y, W, H, 10.f * S, Rim, FMath::Max(1.f, 2.f * S));
	}
	const float Px = Kit->FontPx(3.f);
	Kit->TextCentered(Label, X + W * 0.5f, Y + (H - 8.f * Px) * 0.5f, Px, Fade(FMath::Lerp(UCMUIKit::TextColor, FLinearColor::White, F)));
	const bool bHit = !bBlockWidgets && Activated == Id;
	if (bHit) { Activated = NAME_None; }
	return bHit;
}

void UCMMenu::DrawNewGame()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float PW = FMath::Min(1180.f * S, C->ClipX - 40.f * S), PH = FMath::Min(800.f * S, C->ClipY - 40.f * S);
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	if (NameStep == 0) { DrawNameStep(PX, PY, PW, PH); }
	else { DrawMonthStep(PX, PY, PW, PH); }
}

void UCMMenu::DrawNameStep(float PX, float PY, float PW, float PH)
{
	const float S = Kit->Scale();
	const float Px2 = Kit->FontPx(2.f), Px4 = Kit->FontPx(4.f), Px5 = Kit->FontPx(5.f);
	DefaultFocus = TEXT("NK0");
	Kit->TextCentered(TEXT("WHAT IS YOUR NAME?"), PX + PW * 0.5f, PY + 34.f * S, Px4, Fade(UCMUIKit::TextColor));

	// The name field: the default name shows highlighted (typing replaces it), then a blinking caret.
	const float FW = 640.f * S, FH = 96.f * S;
	const float FX = PX + (PW - FW) * 0.5f, FY = PY + 96.f * S;
	Kit->Glass(FX, FY, FW, FH, Appear, 0.35f, 12.f * S);
	const float TW = Kit->TextWidth(NameEntry, Px5);
	const float TX = FMath::RoundToFloat(FX + (FW - TW) * 0.5f), TY = FMath::RoundToFloat(FY + (FH - 8.f * Px5) * 0.5f);
	if (bNameFresh && !NameEntry.IsEmpty())
	{
		const FLinearColor Sel(0.4f, 0.85f, 1.f, 0.22f * Appear);
		Kit->RoundRect(TX - 10.f * S, TY - 8.f * S, TW + 20.f * S, 8.f * Px5 + 16.f * S, 6.f * S, Sel, Sel);
	}
	Kit->Text(NameEntry, TX, TY, Px5, Fade(UCMUIKit::GoldText));
	if (!bNameFresh && NameEntry.Len() < MaxNameLen && FMath::Frac(Now * 1.6f) < 0.6f)
	{
		Kit->Rect(TX + TW + 3.f * S, TY - Px5, Px5, 9.f * Px5, Fade(UCMUIKit::Accent));
	}
	Kit->TextRight(FString::Printf(TEXT("%d/%d"), bNameFresh ? 0 : NameEntry.Len(), MaxNameLen), FX + FW - 18.f * S, FY + FH - 8.f * Px2 - 12.f * S, Px2, Fade(UCMUIKit::TextDim));

	// Under the field: a note (too long, empty) for a moment, otherwise how to type.
	{
		const float HY = FY + FH + 20.f * S;
		if (Now - NameNoteTime < 2.5f)
		{
			Kit->TextCentered(NameNote, PX + PW * 0.5f, HY, Px2, Fade(UCMUIKit::GoldText));
		}
		else
		{
			const ACMPlayerController* PC = Cast<ACMPlayerController>(HUD->GetOwningPlayerController());
			const FString Hint = PC && PC->IsUsingGamepad()
				? FString(TEXT("{A} Letter    {B} Delete    {X} Space    {Y} Caps    {Start} OK"))
				: FString(TEXT("Type your name, then press Enter. Backspace deletes."));
			const float HW = Kit->TextWithButtons(Hint, 0, 0, Px2, FLinearColor::White, false);
			Kit->TextWithButtons(Hint, PX + (PW - HW) * 0.5f, HY, Px2, Fade(UCMUIKit::TextDim));
		}
	}

	// The letter grid, then Caps, Space, Delete and OK.
	const float CW = 64.f * S, CH = 60.f * S, G = 10.f * S;
	const float GW = NameCols * CW + (NameCols - 1) * G;
	const float GX = PX + (PW - GW) * 0.5f, GY = FY + FH + 70.f * S;
	for (int32 R = 0; R < 3; ++R)
	{
		for (int32 Col = 0; Col < NameCols; ++Col)
		{
			TCHAR Ch = NameRows[R][Col];
			if (!bNameCaps && FChar::IsAlpha(Ch)) { Ch = FChar::ToLower(Ch); }
			const FName Id(*FString::Printf(TEXT("NK%d"), R * NameCols + Col));
			if (NameKey(Id, GX + Col * (CW + G), GY + R * (CH + G), CW, CH, FString::Chr(Ch))) { NameType(Ch, true); }
		}
	}
	const float RY = GY + 3.f * (CH + G);
	const float Widths[4] = { 200.f * S, 240.f * S, 200.f * S, GW - 640.f * S - 3.f * G };
	float KX = GX;
	if (NameKey(TEXT("NKCaps"), KX, RY, Widths[0], CH, bNameCaps ? TEXT("abc") : TEXT("ABC"))) { bNameCaps = !bNameCaps; }
	KX += Widths[0] + G;
	if (NameKey(TEXT("NKSpace"), KX, RY, Widths[1], CH, TEXT("Space"))) { NameType(TEXT(' '), true); }
	KX += Widths[1] + G;
	if (NameKey(TEXT("NKDel"), KX, RY, Widths[2], CH, TEXT("Delete"))) { NameDelete(); }
	KX += Widths[2] + G;
	if (NameKey(TEXT("NKOK"), KX, RY, Widths[3], CH, TEXT("OK"))) { NameSubmit(); return; }

	if (Button(TEXT("NGBack"), PX + PW * 0.5f - 150.f * S, PY + PH - 92.f * S, 300.f * S, 60.f * S, TEXT("Back"))) { NameBackToTitle(); return; }
}

void UCMMenu::DrawMonthStep(float PX, float PY, float PW, float PH)
{
	const float S = Kit->Scale();
	const float Px3 = Kit->FontPx(3.f), Px4 = Kit->FontPx(4.f);
	DefaultFocus = TEXT("NM1");
	Kit->TextCentered(TEXT("WHEN WERE YOU BORN?"), PX + PW * 0.5f, PY + 34.f * S, Px4, Fade(UCMUIKit::TextColor));
	Kit->TextCentered(FString::Printf(TEXT("%s, choose the month of your birth."), *NameEntry), PX + PW * 0.5f, PY + 100.f * S, Px3, Fade(UCMUIKit::GoldText));

	// Twelve months, four to a row.
	const float BW = 250.f * S, BH = 72.f * S, G = 18.f * S;
	const float GW = 4.f * BW + 3.f * G;
	const float GX = PX + (PW - GW) * 0.5f, GY = PY + 170.f * S;
	for (int32 M = 1; M <= 12; ++M)
	{
		const int32 I = M - 1;
		const FName Id(*FString::Printf(TEXT("NM%d"), M));
		if (Button(Id, GX + (I % 4) * (BW + G), GY + (I / 4) * (BH + G), BW, BH, UCMGameInstance::MonthName(M)))
		{
			NameMonth = M;
			Ask(FString::Printf(TEXT("Begin your journey as %s, born in %s?"), *NameEntry, *UCMGameInstance::MonthName(M)), [this](bool bYes)
			{
				if (bYes) { StartJourney(); }
			});
			Focus = TEXT("ConfirmYes");
			SoundFocus = Focus;
			return;
		}
	}

	if (Button(TEXT("NGBack"), PX + PW * 0.5f - 150.f * S, PY + PH - 92.f * S, 300.f * S, 60.f * S, TEXT("Back")))
	{
		NameStep = 0;
		Focus = TEXT("NKOK");
		return;
	}
}
