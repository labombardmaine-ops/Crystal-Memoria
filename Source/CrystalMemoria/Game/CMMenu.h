#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "InputCoreTypes.h"
#include "Engine/EngineBaseTypes.h"
#include "Game/CMGameInstance.h"
#include "World/CMTileMap.h"
#include "CMMenu.generated.h"

class ACMHUD;
class UCMUIKit;
class UCanvas;
class ACMPreviewStage;
class APostProcessVolume;
class UMaterialInstanceDynamic;
class UTexture2D;
class UTexture;
class UMediaPlayer;

enum class ECMScreen : uint8 { None, Title, TitleLoad, TitleOptions, Pause, SavePicker, Shop, LevelUp, PupWheel };

/**
 * All menus and text boxes, drawn with the glass UI kit in immediate mode: each frame a screen
 * draws its widgets and registers their rectangles; keys, the mouse and the gamepad move focus
 * between those rectangles and activate them.
 *
 * Screens: the title screen (New Game, Continue, Load, Options, Quit), the pause menu (tabs
 * Equipment, Map, Files, Options), the crystal's save-file picker, confirm boxes and the
 * NPC dialogue box. The game behind full menus is blurred (and paused, except on the title).
 */
UCLASS()
class CRYSTALMEMORIA_API UCMMenu : public UObject
{
	GENERATED_BODY()

public:
	void Init(ACMHUD* InHUD);
	/** Draws the open menu and the dialogue box. */
	void Draw(UCanvas* Canvas);
	/** True when the key was used by the UI (it then does not reach the hero). */
	bool HandleKey(const FKey& Key, EInputEvent Event);
	/** v0.8.0: analog stick values (the Map tab's cursor and panning). */
	void HandleAxis(const FKey& Key, float Value);

	bool HasCheckedTitle() const { return bTitleChecked; }
	bool IsOpen() const { return Screen != ECMScreen::None; }
	bool IsTitle() const { return Screen == ECMScreen::Title || Screen == ECMScreen::TitleLoad || Screen == ECMScreen::TitleOptions; }
	UCMUIKit* GetKit() const { return Kit; }
	FName GetFocusForTest() const { return Focus; }

	void OpenTitle();
	void OpenPause(int32 Tab = 0);
	void OpenSavePicker();
	/** A shop's wares ("Item" or "Weapon"), bought with gold; ShopName titles the panel. */
	void OpenShop(FName ShopKind, const FText& ShopName);
	/** Level up (or the ancient statue): choose an attribute to raise. Stays until every raise is chosen. */
	void OpenLevelUp(const FString& Heading = FString());
	void Close();
	/** v0.8.0: the puppy wheel (game keeps running, no blur). */
	void OpenPupWheel(class ACMPuppy* Pup);
	bool IsPupWheelOpen() const { return Screen == ECMScreen::PupWheel; }
	/** Tests: the wedge focused (0 Follow .. 6 Play), and the reason shown for a greyed one. */
	int32 DevWheelFocus() const;
	FString DevWheelNote() const { return WheelNote; }
	/** Dev: 0 opens Check for Updates, 1 its release notes, 2 the notes scrolled to the end. */
	void DevUpdateView(int32 View);
	/** Dev: open Options (title screen or pause menu, whichever applies) and focus a widget by id. */
	void DevOptions(FName FocusId);
	void DrawControllerPicture(float X, float Y, float W, float H);
	FName DevFocus;
	/** Dev/test: fill every bag row to ten boxes with repeats; read the focus and the shop's note. */
	int32 DevBagFill = 0;
	FName DevGetFocus() const { return Focus; }
	int32 DevGetTab() const { return Tab; }
	FString DevGetShopNote() const { return ShopNote; }

	/**
	 * Area change: the game blurs while a soft-edged wipe sweeps across the screen in the
	 * direction of travel (screen space, a unit axis), then OnCovered runs (it opens the next level).
	 * The next level starts covered and the wipe carries on across, revealing it.
	 */
	void StartTransitionOut(FVector2D ScreenDir, TFunction<void()> OnCovered);
	bool IsTransitioning() const { return TransOut >= 0.f || TransIn >= 0.f; }
	static constexpr float TransTime = 0.6f;

	enum ETab { TabEquipment, TabItems, TabMap, TabFiles, TabOptions, TabCount };

private:
	enum class EAction : uint8 { None, Up, Down, Left, Right, Confirm, Back, PrevTab, NextTab, Menu, MapKey };
	EAction ActionFor(const FKey& Key) const;
	void OnAction(EAction A);
	void Open(ECMScreen NewScreen);
	void SetPaused(bool bPause);
	void UpdateBlur(float Target, float Dt);
	void RefreshSlots();

	// --- Immediate-mode widgets ---
	struct FItem { FName Id; FBox2D Box; bool bAdjust = false; };
	bool Register(FName Id, float X, float Y, float W, float H, bool bAdjust = false);
	bool IsFocused(FName Id) const { return Focus == Id; }
	float FocusAnim(FName Id);
	bool Button(FName Id, float X, float Y, float W, float H, const FString& Label, bool bEnabled = true);
	/** A labelled row with a value changed by left/right (returns -1, 0 or +1; activating gives +1). */
	int32 OptionRow(FName Id, float X, float Y, float W, float H, const FString& Label, const FString& Value);
	/** A labelled 0..1 slider; returns the new value. */
	float Slider(FName Id, float X, float Y, float W, float H, const FString& Label, float Value);
	void Navigate(int32 DX, int32 DY);
	FLinearColor Fade(FLinearColor C) const { C.A *= Appear; return C; }

	// --- Screens ---
	void DrawTitle();
	void DrawTitleLoad();
	/** Check for Updates: the result panel over the title, and the release notes reader. */
	void DrawUpdatePanel();
	enum class EUpdateView : uint8 { None, Panel, Notes };
	EUpdateView UpdateView = EUpdateView::None;
	float NotesScroll = 0.f, NotesMaxScroll = 0.f;
	TSharedPtr<class FCMUpdateCheck> Updater;
	void DrawShop();
	void DrawLevelUp();
	void DrawPupWheel();
	/** Points the wheel at the wedge nearest the held direction keys (or the left stick). */
	void PointWheel();
	TWeakObjectPtr<class ACMPuppy> WheelPup;
	float WheelHP = 0.f;
	FString WheelNote;
	float WheelNoteTime = -10.f;
	bool bWheelStickArmed = true;
	/** Direction keys held while the wheel is open (the menu eats them, so the player input never sees them). */
	TSet<FKey> WheelHeld;
	FString LevelUpHeading;
	/** Equipment tab: the skill or item waiting for a button (after Confirm on it). */
	FName BindPick;
public:
	/** v0.7.8: the screen point an equipment assignment flies from (the picked or focused box). */
	FVector2D AssignSource = FVector2D(-1.f, -1.f);
private:
	FVector2D PickCenter = FVector2D(-1.f, -1.f), FocusCellCenter = FVector2D(-1.f, -1.f);
	/** With BindPick == Sword: the blade picked in the Swords row. */
	FName BindPickBlade;
	/** Bag cells drawn this frame: what each puts on a button, and which blade (Swords row). */
	TMap<FName, FName> CellAbility, CellBlade;
	/** Button index (Y X B, D-pad up right down left) a key stands for on the Equipment tab, or -1. */
	int32 BindSlotForKey(const FKey& Key, bool bPickMode) const;
	FName ShopKind;
	FText ShopTitle;
	FString ShopNote;
	float ShopNoteTime = -10.f;
	void DrawTitleOptions();
	void DrawPause();
	void DrawSavePicker();
	void DrawEquipment(float X, float Y, float W, float H);
	void DrawMap(float X, float Y, float W, float H);
	void DrawFiles(float X, float Y, float W, float H, bool bSave);
	void DrawOptions(float X, float Y, float W, float H);
	/** The full list of keyboard / mouse and gamepad bindings (Options > Controls). */
	void DrawControls(float X, float Y, float W, float H);
	bool bShowControls = false;
	/** v0.7.8: the options list scrolls; the first row in view. */
	int32 OptFirstRow = 0;
	/** v0.7.8: the Controls screen shows the controller picture (true) or the full list. */
	bool bControlsPad = true;
	/** v0.8.0: the controller illustrations for the Controls page (0 Xbox style, 1 PlayStation style). */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> PadTex[2];
	bool bPadTried[2] = { false, false };
	UTexture2D* GetPadTexture(bool bPS);
	void DrawConfirm();
	/** Asks to confirm, then fades out and reloads the start town with the title screen open. */
	void ReturnToTitle();
	void DrawDialogue();
	void DrawHint(const FString& Text);
	/** One save-file card; returns true when activated. */
	bool SlotCard(int32 Slot, float X, float Y, float W, float H);
	void ActivateSlot(int32 Slot, bool bSave);
	void Ask(const FString& Text, TFunction<void(bool)> OnResult);

	// --- World map ---
	struct FRegion
	{
		FName Map; FString Label; FIntPoint Offset; bool bStartRevealed = false; FCMTileMap Tiles; TArray<FIntPoint> Crystals;
		/** v0.8.0: the region's box in map units (tiles, or pixels of the painted map). Its tiles are stretched to fill it. */
		FVector2D BoxMin = FVector2D::ZeroVector, BoxSize = FVector2D(1, 1);
		/** A tile position (fractional) in map units. */
		FVector2D ToMap(float TX, float TY) const { return BoxMin + FVector2D(TX / FMath::Max(1, Tiles.Width) * BoxSize.X, TY / FMath::Max(1, Tiles.Height) * BoxSize.Y); }
	};
	void LoadWorld();
	bool bWorldLoaded = false;
	FIntPoint WorldSize = FIntPoint(260, 180);
	TArray<FRegion> Regions;
	/** v0.8.0 (Matt): the painted overworld under the clouds (Content/MapData/WorldMap.jpg, see World.txt [painted]).
	 *  When it is loaded, map units are pixels of the original painting (MapSize); otherwise tiles (WorldSize). */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> MapArt;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> MapArtSmall;
	FVector2D MapSize = FVector2D(260, 180);
	/** v0.8.0 (Matt): map zoom levels. 0 = area around the hero, 1 = his region, 2 = half the world, 3 = the whole world. */
	int32 MapZoom = 1;
	float MapSpanAnim = -1.f;          // eased map units per screen pixel
	FVector2D MapCenterAnim = FVector2D(-1.f, -1.f);
	float MapLastNow = 0.f;
	/** v0.8.0 (Matt): left stick / mouse cursor (map units), right stick / right-drag / arrow keys pan the view.
	 *  Once panned, the view stays where it was put (bMapFree) until R3 / H brings it back to the hero. */
	FVector2D MapCursor = FVector2D(-1.f, -1.f);
	FVector2D MapViewC = FVector2D::ZeroVector;
	bool bMapFree = false;
	FVector2D MapStickL = FVector2D::ZeroVector, MapStickR = FVector2D::ZeroVector;
	FVector2D MapKeyPan = FVector2D::ZeroVector;      // arrow keys, one step per press
	bool bMapDrag = false;
	FVector2D MapDragLast = FVector2D(-1.f, -1.f), MapMouseLast = FVector2D(-1.f, -1.f);
	FBox2D MapBox = FBox2D(ForceInit);                // the map's clip box on screen, last frame
	float MapLastTPP = 1.f;                           // map units per pixel, last frame
	FVector2D MapLastO = FVector2D::ZeroVector;       // screen position of map (0,0), last frame
	/** Pins: 5 colours, one pin each. The one A / left click puts down next. */
	int32 MapPinColor = 0;
	/** Legend: categories that can be shown or hidden, gamepad focus on the legend (Y) and its row. */
	enum EMapCat : uint8 { MapCatTown, MapCatCave, MapCatDungeon, MapCatSave, MapCatPOI, MapCatCount };
	struct FMapMarker { uint8 Cat = MapCatPOI; FName Region; FVector2D Tile = FVector2D::ZeroVector; FString Label; };
	TArray<FMapMarker> MapMarkers;
	bool bMapLegend = false;
	int32 MapLegendRow = 0;
	FString MapToast; float MapToastAt = -10.f;
	void MapPinAtCursor();
	void MapToggleCat(int32 Cat);
	void DrawMapIcon(int32 Cat, float CX, float CY, float R, float Alpha);

	UPROPERTY(Transient) TObjectPtr<UCMUIKit> Kit;
	UPROPERTY(Transient) TObjectPtr<ACMPreviewStage> Preview;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> BlurVolume;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BlurMID;
	/** Game logo for the title screen (/Game/UI/T_Logo); a pixel-font title is drawn if it is missing. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Logo;
	/** Looping title video (/Game/UI/Title); the live town scene shows instead while it is missing. */
	UPROPERTY(Transient) TObjectPtr<UMediaPlayer> TitlePlayer;
	UPROPERTY(Transient) TObjectPtr<UTexture> TitleVideo;
	void StartTitleVideo();
	void DrawTitleBackground();
	TWeakObjectPtr<ACMHUD> HUD;

	ECMScreen Screen = ECMScreen::None;
	int32 Tab = TabEquipment;
	float OpenTime = 0.f;
	float Appear = 1.f;
	float Blur = 0.f;
	float Now = 0.f, Dt = 0.f;
	/** >= 0 while fading to black before returning to the title screen. */
	float ReturnFade = -1.f;
	float TransOut = -1.f, TransIn = -1.f;
	FVector2D TransDir = FVector2D(1, 0);
	TFunction<void()> TransOnCovered;
	void DrawWipe(float Edge, bool bCoverBehind);
	bool bTitleChecked = false;

	TArray<FItem> Items, LastItems;
	FName Focus, Activated, Hovered, Dragging, DefaultFocus;
	int32 Adjust = 0;
	bool bBlockWidgets = false;
	TMap<FName, float> FocusAnims;
	FVector2D Mouse = FVector2D::ZeroVector, LastMouse = FVector2D(-1, -1);
	/** Hover only moves the focus once the mouse has moved since the menu opened. */
	bool bHoverArmed = false;
	FVector2D HoverAnchor = FVector2D(-1, -1);
	FName SoundFocus;
	int32 BlipChars = 0;
	void PlayUI(FName Id) const;
	bool bMouseDown = false;

	FCMSlotInfo Slots[UCMGameInstance::NumSlots];

	struct FConfirm { bool bOpen = false; FString Text; TFunction<void(bool)> OnResult; FName ReturnFocus; };
	FConfirm Confirm;

	TArray<FIntPoint> Resolutions;
	/**
	 * Window mode / resolution picked in Options, applied on the next engine tick. Applying them
	 * right away happened in the middle of drawing the menu (inside the HUD's canvas pass):
	 * switching to fullscreen rebuilds the viewport's back buffer under the canvas that is still
	 * being drawn into, which crashed the game.
	 */
	int32 PendingWindowMode = -1;
	FIntPoint PendingResolution = FIntPoint(0, 0);
	bool bDisplayApplyQueued = false;
	void QueueDisplayApply();
};
