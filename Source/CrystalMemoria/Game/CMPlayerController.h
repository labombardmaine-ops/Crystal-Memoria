#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "CMPlayerController.generated.h"

class UCMMenu;

/**
 * Routes keys to the menus and dialogue boxes while they are open (keyboard, mouse and gamepad),
 * and otherwise lets them through to the hero's Enhanced Input bindings.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ACMPlayerController();
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	UCMMenu* GetMenu() const;
	bool IsTitleOpen() const;
	/** True when the last button pressed was on a gamepad (prompts then show A instead of E). */
	bool IsUsingGamepad() const { return bUsingGamepad; }

	// --- Developer console commands for test runs (also usable via -ExecCmds="...") ---
	/** Opens the pause menu on a tab: 0 Equipment, 1 Map, 2 Files, 3 Options. */
	UFUNCTION(Exec) void CMMenu(int32 Tab = 0);
	/** v0.7.8 (dev): re-read the Town Layout Editor's file and rebuild this area, keeping the hero where he is. */
	UFUNCTION(Exec) void CMLayoutReload();
	/** v0.7.8 (dev): list what the layout file changed in this area. */
	UFUNCTION(Exec) void CMLayoutInfo();
	/** Sends a key press to the open menu, e.g. CMMenuKey Down. */
	UFUNCTION(Exec) void CMMenuKey(FName Key);
	UFUNCTION(Exec) void CMUpdates(int32 View = 0);
	/** Dev: open Options and focus a row, e.g. CMOptions OptWindow (then CMMenuKey Left/Right). */
	UFUNCTION(Exec) void CMOptions(FName FocusId);
	/** Dev: focus a widget in the open menu by id, e.g. CMFocus Abil4. */
	UFUNCTION(Exec) void CMFocus(FName FocusId);
	/** Dev: renders the whole area from straight above (orthographic, daylight, no fog or blur) to
	 *  Saved/Overhead/<Area>_overhead.png, LongPx on the long side, MarginTiles around the map, and logs
	 *  the map size and every house so the picture can be labelled. */
	UFUNCTION(Exec) void CMOverhead(int32 LongPx = 4800, float MarginTiles = 3.f, float ExposureBias = -99.f, float PitchDeg = -90.f);
	/** Picks a dialogue choice (0 = first). */
	UFUNCTION(Exec) void CMChoose(int32 Index);
	/** Saves straight to a file (1..3) as if picked at the crystal. */
	UFUNCTION(Exec) void CMSaveFile(int32 File);
	/** Loads a file (1..3). */
	UFUNCTION(Exec) void CMLoadFile(int32 File);
	UFUNCTION(Exec) void CMTitle();
	UFUNCTION(Exec) void CMCloseMenu();
	/** Opens the "save at the crystal" file picker. */
	UFUNCTION(Exec) void CMSavePicker();
	/** Dev: pretend the last input was a gamepad (1) or keyboard (0). */
	UFUNCTION(Exec) void CMGamepad(int32 bOn) { bUsingGamepad = bOn != 0; }
private:
	bool bUsingGamepad = false;
public:
	/** Runs a console command after a delay in real seconds (works while paused), for scripted test runs. */
	UFUNCTION(Exec) void CMAfter(float Seconds, const FString& Command);
	/** Dev: measures frames for Seconds and logs "CMPerf <Tag>: ..." (fps, game/render/GPU ms, draw calls, primitives, mesh counts). */
	UFUNCTION(Exec) void CMPerf(float Seconds, const FString& Tag);
};
