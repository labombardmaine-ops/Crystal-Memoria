#include "Game/CMPlayerController.h"
#include "Game/CMHUD.h"
#include "Game/CMMenu.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameMode.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "InputKeyEventArgs.h"
#include "Containers/Ticker.h"

ACMPlayerController::ACMPlayerController()
{
	bShowMouseCursor = false;
}

UCMMenu* ACMPlayerController::GetMenu() const
{
	const ACMHUD* H = Cast<ACMHUD>(MyHUD);
	return H ? H->GetMenu() : nullptr;
}

bool ACMPlayerController::IsTitleOpen() const
{
	const UCMMenu* M = GetMenu();
	return M && M->IsTitle();
}

bool ACMPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Key.IsGamepadKey())
	{
		if (Params.Event == IE_Pressed || (Params.Event == IE_Axis && FMath::Abs(Params.AmountDepressed) > 0.5f)) { bUsingGamepad = true; }
	}
	else if (Params.Event == IE_Pressed) { bUsingGamepad = false; }
	if (UCMMenu* M = GetMenu())
	{
		if (M->HandleKey(Params.Key, Params.Event))
		{
			// Releases always reach the game too, so no key is left "held" behind a menu.
			if (Params.Event == IE_Released) { return Super::InputKey(Params); }
			return true;
		}
	}
	return Super::InputKey(Params);
}

void ACMPlayerController::CMMenu(int32 Tab) { if (UCMMenu* M = GetMenu()) { M->OpenPause(Tab); } }

void ACMPlayerController::CMMenuKey(FName Key)
{
	if (UCMMenu* M = GetMenu())
	{
		M->HandleKey(FKey(Key), IE_Pressed);
		M->HandleKey(FKey(Key), IE_Released);
	}
}

void ACMPlayerController::CMOptions(FName FocusId)
{
	if (UCMMenu* M = GetMenu()) { M->DevOptions(FocusId); }
}

void ACMPlayerController::CMFocus(FName FocusId)
{
	if (UCMMenu* M = GetMenu()) { M->DevFocus = FocusId; }
}

void ACMPlayerController::CMUpdates(int32 View)
{
	if (UCMMenu* M = GetMenu()) { M->DevUpdateView(View); }
}

void ACMPlayerController::CMChoose(int32 Index)
{
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		// Finish the typewriter first so the choice is live.
		if (!GM->IsDialogueChoosing()) { GM->AdvanceDialogue(); }
		GM->ChooseDialogue(Index);
	}
}

void ACMPlayerController::CMSaveFile(int32 File)
{
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	const ACMHero* Hero = Cast<ACMHero>(GetPawn());
	if (GI && GM && GM->GetArea() && Hero)
	{
		GI->SaveToSlot(File - 1, Hero, GM->GetArea()->MapName, GM->GetArea()->DisplayName.ToString());
	}
}

void ACMPlayerController::CMLoadFile(int32 File)
{
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->LoadFromSlot(File - 1); }
}

void ACMPlayerController::CMTitle() { if (UCMMenu* M = GetMenu()) { M->OpenTitle(); } }
void ACMPlayerController::CMCloseMenu() { if (UCMMenu* M = GetMenu()) { M->Close(); } }
void ACMPlayerController::CMSavePicker() { if (UCMMenu* M = GetMenu()) { M->OpenSavePicker(); } }

void ACMPlayerController::CMAfter(float Seconds, const FString& Command)
{
	TWeakObjectPtr<ACMPlayerController> Self(this);
	const FString Cmd = Command.Replace(TEXT("+"), TEXT(" ")); // "+" stands for a space inside -ExecCmds
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self, Cmd](float) -> bool
	{
		if (Self.IsValid()) { Self->ConsoleCommand(Cmd); }
		return false;
	}), FMath::Max(0.f, Seconds));
}
