#include "Game/CMMenu.h"
#include "World/CMLayout.h"
#include "Game/CMPlayerController.h"
#include "Game/CMSfx.h"
#include "Game/CMMusic.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/CMUpdateCheck.h"
#include "HAL/PlatformProcess.h"
#include "Game/CMUIKit.h"
#include "Game/CMHUD.h"
#include "Game/CMGameMode.h"
#include "Game/CMItems.h"
#include "Game/CMPreviewStage.h"
#include "Characters/CMHero.h"
#include "World/CMArea.h"
#include "World/CMDayNight.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/CheatManager.h"
#include "CrystalMemoria.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/GameUserSettings.h"
#include "GeneralProjectSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Containers/Ticker.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MediaPlayer.h"
#include "MediaSource.h"
#include "MediaTexture.h"
#include "CanvasItem.h"
#include "TextureResource.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "HAL/PlatformApplicationMisc.h"

static TAutoConsoleVariable<int32> CVarMenuMouseHover(TEXT("cm.Menu.MouseHover"), 1, TEXT("1: the mouse pointer moves the menu focus (only while the game window is in front). 0: off (automated test runs)."));

/** Minimap tile colors (CMHUD.cpp), shared with the world map. */
FLinearColor CMMapTileColor(TCHAR T, int32 Height, int32 X, int32 Y);

namespace
{
	const FName MenuTitleItems[5] = { TEXT("TNew"), TEXT("TContinue"), TEXT("TLoad"), TEXT("TOptions"), TEXT("TQuit") };

	FString MenuFormatPlayTime(float Seconds)
	{
		const int32 T = FMath::FloorToInt(Seconds);
		return FString::Printf(TEXT("%d:%02d:%02d"), T / 3600, (T / 60) % 60, T % 60);
	}

	float MenuSmoothStep01(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

	float MenuHash2(int32 X, int32 Y)
	{
		uint32 H = (uint32)X * 374761393u + (uint32)Y * 668265263u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return ((H ^ (H >> 16)) & 0xFFFF) / 65535.f;
	}

	/** Smooth value noise in 0..1. */
	float MenuNoise(float X, float Y)
	{
		const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
		const float FX = MenuSmoothStep01(X - X0), FY = MenuSmoothStep01(Y - Y0);
		const float A = FMath::Lerp(MenuHash2(X0, Y0), MenuHash2(X0 + 1, Y0), FX);
		const float B = FMath::Lerp(MenuHash2(X0, Y0 + 1), MenuHash2(X0 + 1, Y0 + 1), FX);
		return FMath::Lerp(A, B, FY);
	}

	void MenuDrawTexture(UCanvas* C, UTexture* Tex, float X, float Y, float W, float H, const FLinearColor& Color,
		FVector2D UV0 = FVector2D(0, 0), FVector2D UV1 = FVector2D(1, 1), ESimpleElementBlendMode Blend = SE_BLEND_Translucent)
	{
		if (!C || !Tex || !Tex->GetResource()) return;
		FCanvasTileItem Item(FVector2D(X, Y), Tex->GetResource(), FVector2D(W, H), UV0, UV1, Color);
		Item.BlendMode = Blend;
		C->DrawItem(Item);
	}
}

// =================================================================================================
// Setup, opening and closing
// =================================================================================================

void UCMMenu::Init(ACMHUD* InHUD)
{
	HUD = InHUD;
	Kit = NewObject<UCMUIKit>(this);
	UWorld* World = InHUD ? InHUD->GetWorld() : nullptr;
	if (!World) return;

	// Full-screen blur behind menus: an unbound post-process volume with the blur material.
	if (UMaterialInterface* BlurMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/M_MenuBlur.M_MenuBlur")))
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		BlurVolume = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, P);
		if (BlurVolume)
		{
			BlurVolume->bUnbound = true;
			BlurVolume->Priority = 100.f;
			BlurVolume->bEnabled = false;
			BlurMID = UMaterialInstanceDynamic::Create(BlurMat, this);
			BlurVolume->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, BlurMID));
		}
	}
	else
	{
		UE_LOG(LogCrystal, Warning, TEXT("Menu: /Game/UI/M_MenuBlur is missing, menus will dim instead of blur."));
	}
	Logo = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_Logo.T_Logo"));
}

void UCMMenu::StartTitleVideo()
{
	if (TitlePlayer) return;
	UMediaPlayer* Player = LoadObject<UMediaPlayer>(nullptr, TEXT("/Game/UI/Title/MP_TitleLoop.MP_TitleLoop"));
	UMediaSource* Source = LoadObject<UMediaSource>(nullptr, TEXT("/Game/UI/Title/MS_TitleLoop.MS_TitleLoop"));
	UMediaTexture* Tex = LoadObject<UMediaTexture>(nullptr, TEXT("/Game/UI/Title/MT_TitleLoop.MT_TitleLoop"));
	if (!Player || !Source || !Tex) return;
	TitlePlayer = Player;
	TitleVideo = Tex;
	Player->SetLooping(true);
	Player->PlayOnOpen = true;
	Player->OpenSource(Source);
}

void UCMMenu::Open(ECMScreen NewScreen)
{
	const bool bWasOpen = IsOpen();
	Screen = NewScreen;
	bShowControls = false;
	bShowCredits = false;
	UpdateView = EUpdateView::None;
	Popup = FPopup();
	DiscardGfx();
	OpenTime = HUD.IsValid() ? HUD->GetWorld()->GetRealTimeSeconds() : 0.f;
	Focus = NAME_None;
	SoundFocus = NAME_None;
	// A cursor resting where it was must not pick a button: hover counts only after it moves.
	bHoverArmed = false;
	HoverAnchor = FVector2D(-1, -1);
	DefaultFocus = NAME_None;
	Confirm = FConfirm();
	if (IsTitle()) { StartTitleVideo(); }
	APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr;
	if (!PC) return;
	if (!bWasOpen)
	{
		if (PC->PlayerInput) { PC->PlayerInput->FlushPressedKeys(); }
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	SetPaused(Screen == ECMScreen::Pause || Screen == ECMScreen::SavePicker || Screen == ECMScreen::Shop || Screen == ECMScreen::LevelUp);
	BindPick = NAME_None;
	RefreshSlots();
}

void UCMMenu::OpenTitle() { Open(ECMScreen::Title); }

void UCMMenu::OpenPause(int32 InTab)
{
	if (const APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr)
	{
		const ACMHero* Hero = Cast<ACMHero>(PC->GetPawn());
		if (Hero && Hero->IsDead()) return;
	}
	Tab = FMath::Clamp(InTab, 0, TabCount - 1);
	PlayUI(TEXT("UIOpen"));
	Open(ECMScreen::Pause);
}

void UCMMenu::OpenSavePicker() { Open(ECMScreen::SavePicker); }

void UCMMenu::OpenShop(FName InKind, const FText& InName)
{
	ShopKind = InKind;
	ShopTitle = InName;
	ShopNote.Reset();
	Open(ECMScreen::Shop);
}

void UCMMenu::OpenLevelUp(const FString& Heading)
{
	LevelUpHeading = Heading.IsEmpty() ? FString(TEXT("LEVEL UP!")) : Heading;
	PlayUI(TEXT("UIOpen"));
	Open(ECMScreen::LevelUp);
	Focus = TEXT("Lv0");
}

int32 UCMMenu::BindSlotForKey(const FKey& K, bool bPickMode) const
{
	// Y and X (J, K) bind straight from a focused skill; the others only after picking it, since
	// B and the D-pad also move around the menu.
	if (K == EKeys::Gamepad_FaceButton_Top || K == EKeys::J) return ACMHero::BindY;
	if (K == EKeys::Gamepad_FaceButton_Left || K == EKeys::K) return ACMHero::BindX;
	if (K == EKeys::L) return ACMHero::BindB;
	if (K == EKeys::One) return ACMHero::BindDUp;
	if (K == EKeys::Two) return ACMHero::BindDRight;
	if (K == EKeys::Three) return ACMHero::BindDDown;
	if (K == EKeys::Four) return ACMHero::BindDLeft;
	if (!bPickMode) return -1;
	if (K == EKeys::Gamepad_FaceButton_Right) return ACMHero::BindB;
	if (K == EKeys::Gamepad_DPad_Up || K == EKeys::Up) return ACMHero::BindDUp;
	if (K == EKeys::Gamepad_DPad_Right || K == EKeys::Right) return ACMHero::BindDRight;
	if (K == EKeys::Gamepad_DPad_Down || K == EKeys::Down) return ACMHero::BindDDown;
	if (K == EKeys::Gamepad_DPad_Left || K == EKeys::Left) return ACMHero::BindDLeft;
	return -1;
}

void UCMMenu::Close()
{
	if (!IsOpen()) return;
	if (!IsTitle()) { PlayUI(TEXT("UIClose")); }
	Popup = FPopup();
	DiscardGfx(); // unapplied display / graphics changes don't outlive the menu
	Screen = ECMScreen::None;
	Confirm = FConfirm();
	SetPaused(false);
	if (TitlePlayer) { TitlePlayer->Close(); TitlePlayer = nullptr; TitleVideo = nullptr; }
	if (APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr)
	{
		if (PC->PlayerInput) { PC->PlayerInput->FlushPressedKeys(); }
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void UCMMenu::SetPaused(bool bPause)
{
	if (HUD.IsValid()) { UGameplayStatics::SetGamePaused(HUD.Get(), bPause); }
}

void UCMMenu::RefreshSlots()
{
	const UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr;
	for (int32 I = 0; I < UCMGameInstance::NumSlots; ++I) { Slots[I] = GI ? GI->GetSlotInfo(I) : FCMSlotInfo(); }
}

void UCMMenu::UpdateBlur(float Target, float InDt)
{
	Blur = FMath::FInterpConstantTo(Blur, Target, InDt, 5.f);
	if (BlurVolume) { BlurVolume->bEnabled = Blur > 0.001f; }
	if (BlurMID) { BlurMID->SetScalarParameterValue(TEXT("Amount"), MenuSmoothStep01(Blur)); }
}

void UCMMenu::Ask(const FString& Text, TFunction<void(bool)> OnResult)
{
	Confirm.bOpen = true;
	Confirm.Text = Text;
	Confirm.OnResult = MoveTemp(OnResult);
	Confirm.ReturnFocus = Focus;
	Focus = TEXT("ConfirmNo");
	SoundFocus = Focus;
	bHoverArmed = false;
	HoverAnchor = FVector2D(-1, -1);
	PlayUI(TEXT("UIOpen"));
}

void UCMMenu::PlayUI(FName Id) const
{
	if (HUD.IsValid()) { CMSfx::Play(HUD.Get(), Id, 0.6f, 1.f, 0.02f); }
}

// =================================================================================================
// Input
// =================================================================================================

UCMMenu::EAction UCMMenu::ActionFor(const FKey& K) const
{
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up) return EAction::Up;
	if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down) return EAction::Down;
	if (K == EKeys::Left || K == EKeys::A || K == EKeys::Gamepad_DPad_Left || K == EKeys::Gamepad_LeftStick_Left) return EAction::Left;
	if (K == EKeys::Right || K == EKeys::D || K == EKeys::Gamepad_DPad_Right || K == EKeys::Gamepad_LeftStick_Right) return EAction::Right;
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom) return EAction::Confirm;
	if (K == EKeys::Escape || K == EKeys::BackSpace || K == EKeys::Gamepad_FaceButton_Right) return EAction::Back;
	if (K == EKeys::Q || K == EKeys::Gamepad_LeftShoulder) return EAction::PrevTab;
	if (K == EKeys::E) return Screen == ECMScreen::Pause ? EAction::NextTab : EAction::Confirm;
	if (K == EKeys::Gamepad_RightShoulder) return EAction::NextTab;
	if (K == EKeys::Tab || K == EKeys::Gamepad_Special_Right) return EAction::Menu;
	if (K == EKeys::M || K == EKeys::Gamepad_Special_Left) return EAction::MapKey;
	return EAction::None;
}

bool UCMMenu::HandleKey(const FKey& Key, EInputEvent Event)
{
	ACMGameMode* GM = HUD.IsValid() ? HUD->GetWorld()->GetAuthGameMode<ACMGameMode>() : nullptr;
	const bool bDialogue = !IsOpen() && GM && GM->IsDialogueOpen();
	if (Screen == ECMScreen::PupWheel && Event != IE_Axis)
	{
		const EAction DA = ActionFor(Key);
		if (DA == EAction::Up || DA == EAction::Down || DA == EAction::Left || DA == EAction::Right)
		{
			if (Event == IE_Released) { WheelHeld.Remove(Key); return true; }
			if (Event == IE_Pressed || Event == IE_Repeat) { WheelHeld.Add(Key); PointWheel(); }
			return true;
		}
	}
	const bool bModal = IsOpen() || bDialogue;

	if (Key == EKeys::LeftMouseButton)
	{
		if (Event == IE_Released) { bMouseDown = false; Dragging = NAME_None; return bModal; }
		if (Event != IE_Pressed || !bModal) return false;
		bMouseDown = true;
		if (Popup.bOpen && !Confirm.bOpen)
		{
			const int32 Hit = Popup.Rects.IndexOfByPredicate([this](const FBox2D& R) { return R.IsInside(Mouse); });
			PopupPick(Hit >= 0 ? Popup.First + Hit : -1); // a click outside closes it
			return true;
		}
		if (!Hovered.IsNone())
		{
			bHoverArmed = true;
			Focus = Hovered;
			SoundFocus = Focus;
			Activated = Hovered;
			PlayUI(TEXT("UIConfirm"));
			const FItem* It = LastItems.FindByPredicate([this](const FItem& I) { return I.Id == Hovered; });
			if (It && It->bAdjust) { Dragging = Hovered; }
		}
		else if (bDialogue && !GM->IsDialogueChoosing())
		{
			GM->AdvanceDialogue();
		}
		return true;
	}
	if ((Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown) && Popup.bOpen && Event == IE_Pressed)
	{
		Popup.Hi = FMath::Clamp(Popup.Hi + (Key == EKeys::MouseScrollUp ? -1 : 1), 0, FMath::Max(0, Popup.Names.Num() - 1));
		return true;
	}
	if ((Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown) && IsUpdateOpen() && UpdateView == EUpdateView::Notes)
	{
		NotesScroll += (Key == EKeys::MouseScrollUp ? -80.f : 80.f) * (Kit ? Kit->Scale() : 1.f);
		return true;
	}
	if (Event == IE_Released) return bModal;
	if (Event == IE_Axis) return IsOpen();
	if (Event != IE_Pressed && Event != IE_Repeat) return false;

	const EAction A = ActionFor(Key);
	if (bDialogue)
	{
		const bool bChoosing = GM->IsDialogueChoosing();
		switch (A)
		{
		case EAction::Confirm:
			if (bChoosing) { Activated = Focus; }
			else { GM->AdvanceDialogue(); }
			break;
		case EAction::Back:
			if (bChoosing) { GM->ChooseDialogue(GM->GetDialogueChoices().Num() - 1); }
			break;
		case EAction::Up: Navigate(0, -1); break;
		case EAction::Down: Navigate(0, 1); break;
		case EAction::Left: Navigate(-1, 0); break;
		case EAction::Right: Navigate(1, 0); break;
		default: break;
		}
		return true;
	}
	if (!IsOpen())
	{
		if (Event != IE_Pressed) return false;
		if (Key == EKeys::Escape || A == EAction::Menu) { OpenPause(TabEquipment); return IsOpen(); }
		if (A == EAction::MapKey) { OpenPause(TabMap); return IsOpen(); }
		return false;
	}
	if (Screen == ECMScreen::Pause && (Tab == TabEquipment || Tab == TabItems) && !Confirm.bOpen && Event == IE_Pressed)
	{
		// Putting a skill or item on a button: focus it and press the button (or Confirm, then the button).
		const FName* CellAb = CellAbility.Find(Focus);
		const FName* CellBl = CellBlade.Find(Focus);
		const int32 SlotIdx = BindSlotForKey(Key, !BindPick.IsNone());
		APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr;
		ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
		const FName Ability = !BindPick.IsNone() ? BindPick : (CellAb ? *CellAb : NAME_None);
		const FName Blade = !BindPick.IsNone() ? BindPickBlade : (CellBl ? *CellBl : NAME_None);
		if (Hero && !Ability.IsNone() && SlotIdx >= 0)
		{
			// A blade goes on the button as the sword, and is the one you wield.
			if (!Blade.IsNone() && Hero->GetEquipped(ECMEquipSlot::Weapon) != Blade) { Hero->Equip(Blade); if (Hero->FindBinding(Ability) == SlotIdx) { PlayUI(TEXT("UIConfirm")); BindPick = NAME_None; return true; } }
			if (!Hero->OwnsAbility(Ability)) { PlayUI(TEXT("UIError")); }
			else if (Hero->FindBinding(Ability) == SlotIdx) { Hero->ClearBinding(SlotIdx); PlayUI(TEXT("UIBack")); } // same button again: take it off
			else { Hero->BindAbility(Ability, SlotIdx); PlayUI(TEXT("UIConfirm")); }
			BindPick = NAME_None;
			return true;
		}
		if (!BindPick.IsNone() && (A == EAction::Back || A == EAction::Menu || A == EAction::Confirm))
		{
			BindPick = NAME_None;
			BindPickBlade = NAME_None;
			PlayUI(TEXT("UIBack"));
			return true;
		}
	}
	if (Screen == ECMScreen::LevelUp && (A == EAction::Back || A == EAction::Menu)) return true; // must choose
	if (Screen == ECMScreen::PupWheel)
	{
		if (A == EAction::Up || A == EAction::Down || A == EAction::Left || A == EAction::Right) { PointWheel(); return true; }
		if (A == EAction::Back || A == EAction::Menu) { Close(); return true; }
		if (A == EAction::Confirm) { Activated = Focus; return true; }
		return true;
	}
	if (Screen == ECMScreen::Pause && Tab == TabMap && !Confirm.bOpen)
	{
		// v0.8.0 (Matt): zoom the map from the area around you out to the region, half the world and the whole world.
		const bool bIn = A == EAction::Up || Key == EKeys::MouseScrollUp || Key == EKeys::Gamepad_RightTrigger || Key == EKeys::Add || Key == EKeys::Equals;
		const bool bOut = A == EAction::Down || Key == EKeys::MouseScrollDown || Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Subtract || Key == EKeys::Hyphen;
		if (bIn || bOut)
		{
			const int32 Z = FMath::Clamp(MapZoom + (bOut ? 1 : -1), 0, 3);
			if (Z != MapZoom) { MapZoom = Z; PlayUI(TEXT("UIMove")); }
			return true;
		}
	}
	OnAction(A);
	return true;
}

void UCMMenu::OnAction(EAction A)
{
	if (Popup.bOpen && !Confirm.bOpen)
	{
		const int32 N = Popup.Names.Num();
		switch (A)
		{
		case EAction::Up: Popup.Hi = (Popup.Hi + N - 1) % FMath::Max(N, 1); PlayUI(TEXT("UIMove")); break;
		case EAction::Down: Popup.Hi = (Popup.Hi + 1) % FMath::Max(N, 1); PlayUI(TEXT("UIMove")); break;
		case EAction::Confirm: PopupPick(Popup.Hi); break;
		case EAction::Back: case EAction::Menu: PopupPick(-1); break;
		default: break;
		}
		return;
	}
	const FItem* Cur = LastItems.FindByPredicate([this](const FItem& I) { return I.Id == Focus; });
	const bool bAdjustable = Cur && Cur->bAdjust && !Confirm.bOpen;
	switch (A)
	{
	case EAction::Up: if (UpdateView == EUpdateView::Notes && IsUpdateOpen()) { NotesScroll -= 60.f * Kit->Scale(); } else { Navigate(0, -1); } break;
	case EAction::Down: if (UpdateView == EUpdateView::Notes && IsUpdateOpen()) { NotesScroll += 60.f * Kit->Scale(); } else { Navigate(0, 1); } break;
	case EAction::Left: if (bAdjustable) { Adjust = -1; } else { Navigate(-1, 0); } break;
	case EAction::Right: if (bAdjustable) { Adjust = 1; } else { Navigate(1, 0); } break;
	case EAction::Confirm: Activated = Focus; if (!Focus.IsNone()) { PlayUI(TEXT("UIConfirm")); } break;
	case EAction::Back:
		PlayUI(TEXT("UIBack"));
		if (Confirm.bOpen)
		{
			TFunction<void(bool)> Cb = MoveTemp(Confirm.OnResult);
			Focus = Confirm.ReturnFocus;
			Confirm = FConfirm();
			if (Cb) { Cb(false); }
		}
		else if (IsUpdateOpen())
		{
			const bool bNotes = UpdateView == EUpdateView::Notes;
			UpdateView = bNotes ? EUpdateView::Panel : EUpdateView::None;
			Focus = bNotes ? FName(TEXT("UpdNotes")) : UpdateReturnFocus();
		}
		else if (bShowControls && IsOptionsOpen())
		{
			bShowControls = false;
			Focus = TEXT("OptControls");
		}
		else if (bShowCredits && IsOptionsOpen())
		{
			bShowCredits = false;
			Focus = TEXT("SysCredits");
		}
		else if (IsOptionsOpen() && !Focus.IsNone() && !Focus.ToString().StartsWith(TEXT("OptSec")) && Focus != TEXT("Back"))
		{
			// In a submenu's panel: back to the submenu list first.
			Focus = FName(*FString::Printf(TEXT("OptSec%d"), OptSection));
		}
		else if (Screen == ECMScreen::TitleOptions && GfxLeaveGuard([this]() { Open(ECMScreen::Title); Focus = MenuTitleItems[3]; })) {}
		else if (Screen == ECMScreen::Pause && Tab == TabOptions && GfxLeaveGuard([this]() { Close(); })) {}
		else if (Screen == ECMScreen::TitleLoad || Screen == ECMScreen::TitleOptions)
		{
			const FName Back = Screen == ECMScreen::TitleLoad ? MenuTitleItems[2] : MenuTitleItems[3];
			Open(ECMScreen::Title);
			Focus = Back;
		}
		else if (Screen == ECMScreen::Pause || Screen == ECMScreen::SavePicker || Screen == ECMScreen::Shop) { Close(); }
		break;
	case EAction::PrevTab:
	case EAction::NextTab:
		if (Screen == ECMScreen::Pause && !Confirm.bOpen && Tab == TabOptions && GfxLeaveGuard([this, A]() { Tab = (Tab + (A == EAction::NextTab ? 1 : TabCount - 1)) % TabCount; Focus = NAME_None; })) {}
		else if (Screen == ECMScreen::Pause && !Confirm.bOpen)
		{
			Tab = (Tab + (A == EAction::NextTab ? 1 : TabCount - 1)) % TabCount;
			Focus = NAME_None;
			bShowControls = bShowCredits = false;
			UpdateView = EUpdateView::None;
		}
		else if (Screen == ECMScreen::TitleOptions && !Confirm.bOpen && !IsUpdateOpen())
		{
			SetOptSection((OptSection + (A == EAction::NextTab ? 1 : NumOptSections() - 1)) % NumOptSections());
			Focus = FName(*FString::Printf(TEXT("OptSec%d"), OptSection));
		}
		break;
	case EAction::Menu:
		if (Screen == ECMScreen::Pause && Tab == TabOptions && !Confirm.bOpen && GfxLeaveGuard([this]() { Close(); })) { break; }
		if (Screen == ECMScreen::Pause || Screen == ECMScreen::SavePicker || Screen == ECMScreen::Shop) { Close(); }
		break;
	case EAction::MapKey:
		if (Screen == ECMScreen::Pause) { Tab = TabMap; Focus = NAME_None; }
		break;
	default: break;
	}
}

void UCMMenu::Navigate(int32 DX, int32 DY)
{
	const FItem* Cur = LastItems.FindByPredicate([this](const FItem& I) { return I.Id == Focus; });
	if (!Cur)
	{
		if (LastItems.Num()) { Focus = LastItems[0].Id; }
		return;
	}
	const FVector2D From = Cur->Box.GetCenter();
	const FVector2D Dir(DX, DY);
	float Best = TNumericLimits<float>::Max();
	FName BestId;
	// Options: up / down stays in its column (the submenu list, or the open panel), so stepping off
	// the top of a panel doesn't open another submenu.
	const bool bOpts = IsOptionsOpen() && DY != 0;
	auto InList = [this](FName Id) { return Id.ToString().StartsWith(TEXT("OptSec")) || (Screen == ECMScreen::TitleOptions && Id == TEXT("Back")); };
	const bool bFromList = bOpts && InList(Focus);
	for (const FItem& It : LastItems)
	{
		if (It.Id == Focus) continue;
		if (bOpts && InList(It.Id) != bFromList) continue;
		const FVector2D D = It.Box.GetCenter() - From;
		const float Along = FVector2D::DotProduct(D, Dir);
		if (Along <= 1.f) continue;
		const float Across = FMath::Abs(DX != 0 ? D.Y : D.X);
		const float Score = Along + Across * 2.5f;
		if (Score < Best) { Best = Score; BestId = It.Id; }
	}
	// v0.7.1: left/right past the end of a bag row wraps to its other end.
	if (BestId.IsNone() && DX != 0 && DY == 0 && Focus.ToString().StartsWith(TEXT("Bag")))
	{
		const FString Row = Focus.ToString().Left(Focus.ToString().Find(TEXT("_")) + 1);
		float Far = 0.f;
		for (const FItem& It : LastItems)
		{
			if (It.Id == Focus || !It.Id.ToString().StartsWith(Row)) continue;
			const float Back = -(It.Box.GetCenter().X - From.X) * DX;
			if (Back > Far) { Far = Back; BestId = It.Id; }
		}
	}
	if (!BestId.IsNone()) { Focus = BestId; bFocusByHover = false; }
}

// =================================================================================================
// Widgets
// =================================================================================================

bool UCMMenu::Register(FName Id, float X, float Y, float W, float H, bool bAdjust)
{
	if (bBlockWidgets) return false;
	FItem It;
	It.Id = Id;
	It.Box = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	It.bAdjust = bAdjust;
	Items.Add(It);
	return true;
}

float UCMMenu::FocusAnim(FName Id)
{
	float& V = FocusAnims.FindOrAdd(Id);
	V = FMath::FInterpConstantTo(V, IsFocused(Id) && !bBlockWidgets ? 1.f : 0.f, Dt, 7.f);
	return V;
}

bool UCMMenu::Button(FName Id, float X, float Y, float W, float H, const FString& Label, bool bEnabled)
{
	const float S = Kit->Scale();
	Register(Id, X, Y, W, H);
	const float F = FocusAnim(Id);
	Kit->Glass(X, Y, W, H, Appear * (bEnabled ? 1.f : 0.6f), F, 12.f * S);
	const float Px = Kit->FontPx(3.f);
	const FLinearColor Col = bEnabled ? FMath::Lerp(UCMUIKit::TextColor, FLinearColor::White, F) : UCMUIKit::TextDim * FLinearColor(1, 1, 1, 0.7f);
	Kit->TextCentered(Label, X + W * 0.5f, Y + (H - 8.f * Px) * 0.5f, Px, Fade(Col));
	if (F > 0.01f)
	{
		// Crystal cursor bobbing at the left edge.
		const float Bob = FMath::Sin(Now * 6.f) * 3.f * S;
		FLinearColor C = UCMUIKit::Accent; C.A = F * Appear;
		Kit->Diamond(X + 22.f * S + Bob, Y + H * 0.5f, 7.f * S, C);
		Kit->Diamond(X + 22.f * S + Bob, Y + H * 0.5f, 3.f * S, FLinearColor(1, 1, 1, F * Appear));
	}
	const bool bHit = !bBlockWidgets && Activated == Id;
	if (bHit) { Activated = NAME_None; }
	return bHit && bEnabled;
}

void UCMMenu::QueueDisplayApply()
{
	if (bDisplayApplyQueued) return;
	bDisplayApplyQueued = true;
	TWeakObjectPtr<UCMMenu> Self(this);
	// Next engine tick: outside any canvas/HUD drawing, so the viewport can be rebuilt safely.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float) -> bool
	{
		UCMMenu* M = Self.Get();
		if (!M) return false;
		M->bDisplayApplyQueued = false;
		if (UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			const bool bDisplay = M->PendingWindowMode >= 0 || M->PendingResolution.X > 0;
			if (M->PendingWindowMode >= 0) { G->SetFullscreenMode((EWindowMode::Type)M->PendingWindowMode); }
			if (M->PendingResolution.X > 0) { G->SetScreenResolution(M->PendingResolution); }
			M->PendingWindowMode = -1;
			M->PendingResolution = FIntPoint(0, 0);
			if (bDisplay)
			{
				G->ApplySettings(false); // also applies (and saves) the graphics settings
				UE_LOG(LogCrystal, Log, TEXT("Display settings applied: mode %d, %d x %d"), (int32)G->GetFullscreenMode(), G->GetScreenResolution().X, G->GetScreenResolution().Y);
			}
			else if (M->bGraphicsPending)
			{
				// v0.8.0 Graphics / Display options: scalability groups, VSync, frame cap, render resolution.
				G->ApplyNonResolutionSettings();
				G->SaveSettings();
				UE_LOG(LogCrystal, Log, TEXT("Graphics settings applied: preset %d, GI %d, shadows %d, reflections %d, vsync %d, cap %.0f"),
					G->GetOverallScalabilityLevel(), G->GetGlobalIlluminationQuality(), G->GetShadowQuality(), G->GetReflectionQuality(), G->IsVSyncEnabled() ? 1 : 0, G->GetFrameRateLimit());
			}
			M->bGraphicsPending = false;
		}
		return false;
	}), 0.f);
}

int32 UCMMenu::OptionRow(FName Id, float X, float Y, float W, float H, const FString& Label, const FString& Value)
{
	const float S = Kit->Scale();
	Register(Id, X, Y, W, H, true);
	const float F = FocusAnim(Id);
	Kit->Glass(X, Y, W, H, Appear, F * 0.8f, 12.f * S);
	const float Px = Kit->FontPx(3.f);
	const float TY = Y + (H - 8.f * Px) * 0.5f;
	Kit->Text(Label, X + 28.f * S, TY, Px, Fade(UCMUIKit::TextColor));
	const float VX = X + W - 40.f * S;
	FLinearColor Arrow = UCMUIKit::Accent; Arrow.A = (0.35f + 0.65f * F) * Appear;
	const float VW = Kit->TextWidth(Value, Px);
	Kit->Text(TEXT(">"), VX, TY, Px, Arrow);
	Kit->TextRight(Value, VX - 24.f * S, TY, Px, Fade(UCMUIKit::GoldText));
	Kit->TextRight(TEXT("<"), VX - 48.f * S - VW, TY, Px, Arrow);
	int32 Delta = 0;
	if (!bBlockWidgets)
	{
		if (IsFocused(Id) && Adjust != 0) { Delta = Adjust; Adjust = 0; }
		if (Activated == Id) { Delta = 1; Activated = NAME_None; }
	}
	return Delta;
}

float UCMMenu::Slider(FName Id, float X, float Y, float W, float H, const FString& Label, float Value)
{
	const float S = Kit->Scale();
	Register(Id, X, Y, W, H, true);
	const float F = FocusAnim(Id);
	Kit->Glass(X, Y, W, H, Appear, F * 0.8f, 12.f * S);
	const float Px = Kit->FontPx(3.f);
	Kit->Text(Label, X + 28.f * S, Y + (H - 8.f * Px) * 0.5f, Px, Fade(UCMUIKit::TextColor));

	const float BX = X + W * 0.46f, BW = W * 0.54f - 130.f * S, BH = 10.f * S, BY = Y + H * 0.5f - BH * 0.5f;
	if (!bBlockWidgets)
	{
		if (IsFocused(Id) && Adjust != 0) { Value = FMath::Clamp(Value + Adjust * 0.05f, 0.f, 1.f); Adjust = 0; }
		if (Dragging == Id && bMouseDown) { Value = FMath::Clamp((Mouse.X - BX) / BW, 0.f, 1.f); }
		if (Activated == Id) { Activated = NAME_None; }
	}
	Value = FMath::RoundToFloat(Value * 100.f) / 100.f;
	const FLinearColor Track(0.02f, 0.05f, 0.09f, 0.7f);
	Kit->RoundRect(BX, BY, BW, BH, BH * 0.5f, Fade(Track), Fade(Track));
	Kit->RoundRect(BX, BY, FMath::Max(BH, BW * Value), BH, BH * 0.5f, Fade(FLinearColor(0.75f, 0.97f, 1.f, 0.95f)), Fade(FLinearColor(0.3f, 0.7f, 0.9f, 0.95f)));
	const float KX = BX + BW * Value;
	Kit->Diamond(KX, Y + H * 0.5f, (10.f + 3.f * F) * S, Fade(FLinearColor(0.04f, 0.1f, 0.16f, 0.9f)));
	Kit->Diamond(KX, Y + H * 0.5f, (7.f + 3.f * F) * S, Fade(FLinearColor(0.85f, 1.f, 1.f, 1.f)));
	Kit->TextRight(FString::FromInt(FMath::RoundToInt(Value * 100.f)), X + W - 30.f * S, Y + (H - 8.f * Px) * 0.5f, Px, Fade(UCMUIKit::GoldText));
	return Value;
}

void UCMMenu::DrawHint(const FString& Text)
{
	// Key hints are no longer printed on screen; the full list is in Options > Controls.
}

// =================================================================================================
// Frame
// =================================================================================================

void UCMMenu::Draw(UCanvas* Canvas)
{
	if (!Canvas || !Kit || !HUD.IsValid()) return;
	UWorld* World = HUD->GetWorld();
	Kit->Begin(Canvas);
	Now = World->GetRealTimeSeconds();
	Dt = FMath::Clamp((float)FApp::GetDeltaTime(), 0.f, 0.1f);
	UCMGameInstance* GI = HUD->GetGameInstance<UCMGameInstance>();
	ACMGameMode* GM = World->GetAuthGameMode<ACMGameMode>();
	APlayerController* PC = HUD->GetOwningPlayerController();

	// The title screen opens once, on the first frame of the session.
	if (!bTitleChecked)
	{
		bTitleChecked = true;
		if (GI) { GI->AutoDetectGraphics(); } // first run only: picks a preset for this PC
		if (GI && (!GI->bTitleDone || GI->bForceTitle))
		{
			GI->bTitleDone = true;
			if (GI->bForceTitle || !FParse::Param(FCommandLine::Get(), TEXT("NoTitle"))) { OpenTitle(); }
			GI->bForceTitle = false;
		}
	}

	// Mouse hover moves the focus.
	float MX = 0.f, MY = 0.f;
	const bool bMouseValid = PC && PC->GetMousePosition(MX, MY);
	if (bMouseValid) { Mouse = FVector2D(MX, MY); }
	const bool bMoved = !Mouse.Equals(LastMouse, 0.5f);
	LastMouse = Mouse;
	LastItems = MoveTemp(Items);
	Items.Reset();
	Hovered = NAME_None;
	for (const FItem& It : LastItems) { if (It.Box.IsInside(Mouse)) { Hovered = It.Id; } }
	// The resting point is the first real cursor position seen after the menu opens; hover counts
	// only once the cursor has moved a few pixels away from it.
	// Measured on the desktop, not in the window, so the window opening, moving or resizing under a
	// still cursor doesn't count as movement.
	if (FSlateApplication::IsInitialized())
	{
		const FVector2D Desk = FSlateApplication::Get().GetCursorPos();
		if (HoverAnchor.X < 0.f) { HoverAnchor = Desk; }
		else if (!bHoverArmed && FVector2D::Distance(Desk, HoverAnchor) > 4.f)
		{
			bHoverArmed = true;
			UE_LOG(LogCrystal, Log, TEXT("Menu: mouse moved, hover on"));
		}
	}
	else if (bMouseValid) { bHoverArmed = true; }
	// v0.7.8: only while the game is the window in front (with "Controller in background" on, a
	// mouse moving over other windows no longer moves the menu's focus), and not in automated runs.
	const bool bHoverOk = CVarMenuMouseHover.GetValueOnGameThread() != 0 && FPlatformApplicationMisc::IsThisApplicationForeground();
	if (!bHoverOk) { Hovered = NAME_None; }
	if (bHoverArmed && bMoved && !Hovered.IsNone() && PC && PC->bShowMouseCursor && !Popup.bOpen && Focus != Hovered) { Focus = Hovered; bFocusByHover = true; }
	if (!DevFocus.IsNone() && LastItems.ContainsByPredicate([this](const FItem& I) { return I.Id == DevFocus; })) { Focus = DevFocus; DevFocus = NAME_None; }
	// A widget that moved the focus to something drawn only from the next frame on (a page that
	// opens, or the button it came from on closing) gets it once it shows up.
	if (!RestoreFocus.IsNone() && Now - RestoreFocusTime > 0.3f) { RestoreFocus = NAME_None; }
	if (!RestoreFocus.IsNone() && LastItems.ContainsByPredicate([this](const FItem& I) { return I.Id == RestoreFocus; })) { Focus = RestoreFocus; RestoreFocus = NAME_None; }
	if (LastItems.Num() && !LastItems.ContainsByPredicate([this](const FItem& I) { return I.Id == Focus; }))
	{
		if (!Focus.IsNone() && RestoreFocus.IsNone()) { RestoreFocus = Focus; RestoreFocusTime = Now; }
		Focus = LastItems.ContainsByPredicate([this](const FItem& I) { return I.Id == DefaultFocus; }) ? DefaultFocus : LastItems[0].Id;
	}

	// A soft tick when the highlighted button changes.
	if (Focus != SoundFocus)
	{
		if (!SoundFocus.IsNone() && !Focus.IsNone() && (IsOpen() || (GM && GM->IsDialogueChoosing()))) { PlayUI(TEXT("UIMove")); }
		SoundFocus = Focus;
	}

	// Area transition: start covered on arrival, then reveal.
	if (GI && GI->bTransitionIn && TransIn < 0.f && TransOut < 0.f)
	{
		GI->bTransitionIn = false;
		TransIn = 0.f;
		UE_LOG(LogCrystal, Log, TEXT("Transition: reveal starts"));
		TransDir = GI->TransitionDir;
		Blur = 1.f;
	}
	UpdateBlur(IsOpen() && Screen != ECMScreen::PupWheel ? 1.f : 0.f, Dt);
	float WipeEdge = -1.f;
	bool bWipeCoverBehind = true;
	if (TransOut >= 0.f)
	{
		TransOut += FMath::Min(Dt, 1.f / 30.f); // level-load hitches must not skip the wipe
		const float T = FMath::Clamp(TransOut / TransTime, 0.f, 1.f);
		Blur = FMath::Max(Blur, T);
		if (BlurMID) { BlurMID->SetScalarParameterValue(TEXT("Amount"), MenuSmoothStep01(Blur)); }
		if (BlurVolume) { BlurVolume->bEnabled = true; }
		WipeEdge = MenuSmoothStep01(T);
		if (TransOut >= TransTime + 0.06f && TransOnCovered)
		{
			TFunction<void()> Cb = MoveTemp(TransOnCovered);
			TransOnCovered = nullptr;
			Cb();
		}
	}
	else if (TransIn >= 0.f)
	{
		TransIn += FMath::Min(Dt, 1.f / 30.f);
		const float T = FMath::Clamp((TransIn - 0.15f) / TransTime, 0.f, 1.f); // a beat for the level to settle
		Blur = FMath::Min(Blur, 1.f - T);
		if (BlurMID) { BlurMID->SetScalarParameterValue(TEXT("Amount"), MenuSmoothStep01(Blur)); }
		if (BlurVolume) { BlurVolume->bEnabled = Blur > 0.001f; }
		WipeEdge = MenuSmoothStep01(T);
		bWipeCoverBehind = false;
		if (T >= 1.f) { TransIn = -1.f; UE_LOG(LogCrystal, Log, TEXT("Transition: reveal done")); }
	}
	Appear = MenuSmoothStep01((Now - OpenTime) / 0.22f);
	if (IsTitle()) { DrawTitleBackground(); }
	if (Blur > 0.f)
	{
		// A cool tint over the blurred game so glass panels read clearly (also the fallback if the blur material is missing).
		Kit->Rect(0, 0, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.02f, 0.05f, 0.1f, (BlurMID ? 0.22f : 0.5f) * MenuSmoothStep01(Blur)));
	}

	bBlockWidgets = Confirm.bOpen;
	switch (Screen)
	{
	case ECMScreen::Title: DrawTitle(); break;
	case ECMScreen::TitleLoad: DrawTitleLoad(); break;
	case ECMScreen::TitleOptions: DrawTitleOptions(); break;
	case ECMScreen::Pause: DrawPause(); break;
	case ECMScreen::SavePicker: DrawSavePicker(); break;
	case ECMScreen::Shop: DrawShop(); break;
	case ECMScreen::LevelUp: DrawLevelUp(); break;
	case ECMScreen::PupWheel: DrawPupWheel(); break;
	default: break;
	}
	bBlockWidgets = false;
	if (Confirm.bOpen) { DrawConfirm(); }
	if (Screen == ECMScreen::None && GM && GM->IsDialogueOpen()) { DrawDialogue(); }

	if (WipeEdge >= 0.f) { DrawWipe(WipeEdge, bWipeCoverBehind); }

	// Return to Title: fade to black, then reload the start town with a fresh journey. The old
	// world (hero, enemies, HUD, music) is torn down by the level change, so nothing doubles up.
	if (ReturnFade >= 0.f)
	{
		ReturnFade += Dt;
		Kit->Rect(0, 0, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(ReturnFade / 0.6f, 0.f, 1.f)));
		if (ReturnFade >= 0.7f && GI)
		{
			ReturnFade = -1.f;
			GI->ResetJourney();
			GI->bForceTitle = true;
			UGameplayStatics::OpenLevel(World, FName(TEXT("L_Tidewell")));
		}
	}

	if (GI && GI->bShowFps) { DrawFps(); }
#if !UE_BUILD_SHIPPING
	// Options > Dev > Camera positioner: the numbers to send back, top centre.
	if (GI && GI->bDevCamPositioner && Screen == ECMScreen::None)
	{
		if (const ACMHero* CamHero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr)
		{
			const float S = Kit->Scale(), Px = Kit->FontPx(2.f);
			const FString L1 = CamHero->DevCameraReadout();
			const FString L2 = CamHero->IsDevCamHeld() ? TEXT("ADJUSTING: right stick / PgUp PgDn tilt   left stick / W S distance   A D FOV")
				: TEXT("CAMERA POSITIONER: hold R1 or P to adjust   (zoom with R3 / V for the other levels)");
			const float W1 = Kit->TextWidth(L1, Px), W2 = Kit->TextWidth(L2, Px);
			const float BW = FMath::Max(W1, W2) + 40.f * S, BX = (Canvas->ClipX - BW) * 0.5f, BY = 70.f * S;
			Kit->Rect(BX, BY, BW, 70.f * S, FLinearColor(0.f, 0.03f, 0.06f, 0.6f));
			Kit->Text(L2, (Canvas->ClipX - W2) * 0.5f, BY + 10.f * S, Px, CamHero->IsDevCamHeld() ? FLinearColor(1.f, 0.85f, 0.4f) : UCMUIKit::TextDim);
			Kit->Text(L1, (Canvas->ClipX - W1) * 0.5f, BY + 40.f * S, Px, FLinearColor::White);
		}
	}
#endif

	Activated = NAME_None;
	Adjust = 0;
}

void UCMMenu::ReturnToTitle()
{
	Ask(TEXT("Return to the title screen? Unsaved progress since your last crystal save will be lost."), [this](bool bYes)
	{
		if (bYes && ReturnFade < 0.f)
		{
			ReturnFade = 0.f;
			// The music fades with the screen and starts afresh on the title.
			if (UCMGameInstance* G = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr) { if (G->Music) { G->Music->Stop(0.6f); } }
		}
	});
}

// =================================================================================================
// Title
// =================================================================================================

void UCMMenu::DrawTitleBackground()
{
	// The looping title video when it exists; otherwise the blurred town shows through.
	UCanvas* C = Kit->GetCanvas();
	if (TitleVideo && TitlePlayer && TitlePlayer->IsPlaying())
	{
		MenuDrawTexture(C, TitleVideo, 0, 0, C->ClipX, C->ClipY, FLinearColor(1, 1, 1, 1), FVector2D(0, 0), FVector2D(1, 1), SE_BLEND_Opaque);
	}
	// Soft dark vignette top and bottom keeps the logo and menu readable.
	Kit->RoundRect(-20.f, -20.f, C->ClipX + 40.f, C->ClipY * 0.5f, 0.f, FLinearColor(0.01f, 0.02f, 0.05f, 0.45f), FLinearColor(0.01f, 0.02f, 0.05f, 0.f));
	Kit->RoundRect(-20.f, C->ClipY * 0.55f, C->ClipX + 40.f, C->ClipY * 0.5f, 0.f, FLinearColor(0.01f, 0.02f, 0.05f, 0.f), FLinearColor(0.01f, 0.02f, 0.05f, 0.55f));
}

void UCMMenu::DrawTitle()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale(), W = C->ClipX, H = C->ClipY;
	const bool bHasSave = Slots[0].bUsed || Slots[1].bUsed || Slots[2].bUsed;
	DefaultFocus = bHasSave ? MenuTitleItems[1] : MenuTitleItems[0];

	// Logo: the game's logo image with a soft glow pulse and drifting crystal sparkles,
	// or the name in pixel letters if the image is not imported.
	float LogoBottom = H * 0.36f;
	if (Logo)
	{
		const float LH = H * 0.34f, LW = LH * Logo->GetSizeX() / FMath::Max(1, Logo->GetSizeY());
		const float LX = (W - LW) * 0.5f, LY = H * 0.03f - (1.f - Appear) * 20.f * S;
		const float Pulse = 0.5f + 0.5f * FMath::Sin(Now * 1.6f);
		Kit->RoundRect(LX + LW * 0.15f, LY + LH * 0.2f, LW * 0.7f, LH * 0.6f, LH * 0.3f,
			FLinearColor(0.4f, 0.85f, 1.f, (0.05f + 0.07f * Pulse) * Appear), FLinearColor(0.4f, 0.85f, 1.f, (0.05f + 0.07f * Pulse) * Appear));
		MenuDrawTexture(C, Logo, LX, LY, LW, LH, FLinearColor(1.f, 1.f, 1.f, Appear), FVector2D(0, 0), FVector2D(1, 1), SE_BLEND_Translucent);
		for (int32 I = 0; I < 14; ++I)
		{
			const float Seed = MenuHash2(I, 7);
			const float T = FMath::Frac(Now * (0.05f + 0.05f * Seed) + Seed);
			const float SX = LX + LW * (0.1f + 0.8f * MenuHash2(I, 3)) + FMath::Sin(Now * 0.7f + I) * 12.f * S;
			const float SY = LY + LH * (0.95f - 0.9f * T);
			const float A = FMath::Sin(T * PI) * Appear;
			Kit->Diamond(SX, SY, (3.f + 3.f * Seed) * S, FLinearColor(0.75f, 0.97f, 1.f, 0.8f * A));
		}
		LogoBottom = LY + LH;
	}
	else
	{
		const FString Name = TEXT("CRYSTAL MEMORIA");
		const float LPx = Kit->FontPx(9.f);
		const float LY = H * 0.17f - (1.f - Appear) * 20.f * S;
		const float LW = Kit->TextWidth(Name, LPx);
		FLinearColor Glow = UCMUIKit::Accent; Glow.A = 0.13f * Appear;
		for (int32 I = 0; I < 8; ++I)
		{
			const float A = I * PI / 4.f;
			Kit->Text(Name, (W - LW) * 0.5f + FMath::Cos(A) * 4.f * S, LY + FMath::Sin(A) * 4.f * S, LPx, Glow, false);
		}
		Kit->Text(Name, (W - LW) * 0.5f, LY, LPx, Fade(FLinearColor(0.88f, 0.98f, 1.f, 1.f)));
		LogoBottom = LY + 10.f * LPx;
	}

	if (UpdateView != EUpdateView::None)
	{
		DrawUpdatePanel();
		return;
	}

	// Buttons on a glass panel.
	const float BW = 440.f * S, BH = 60.f * S, Gap = 14.f * S;
	const float PW = BW + 80.f * S, PH = 5.f * BH + 4.f * Gap + 70.f * S;
	const float PX = (W - PW) * 0.5f, PY = FMath::Max(LogoBottom + 20.f * S, H * 0.42f) + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	const float BX = PX + 40.f * S;
	float BY = PY + 35.f * S;
	if (Button(MenuTitleItems[0], BX, BY, BW, BH, TEXT("New Game")))
	{
		if (UCMGameInstance* G = HUD->GetGameInstance<UCMGameInstance>()) { G->PlayTime = 0.f; }
		Close();
		return;
	}
	BY += BH + Gap;
	if (Button(MenuTitleItems[1], BX, BY, BW, BH, TEXT("Continue"), bHasSave))
	{
		if (UCMGameInstance* G = HUD->GetGameInstance<UCMGameInstance>()) { G->LoadFromSlot(G->MostRecentSlot()); }
		return;
	}
	BY += BH + Gap;
	if (Button(MenuTitleItems[2], BX, BY, BW, BH, TEXT("Load Game"), bHasSave)) { Open(ECMScreen::TitleLoad); return; }
	BY += BH + Gap;
	if (Button(MenuTitleItems[3], BX, BY, BW, BH, TEXT("Options"))) { Open(ECMScreen::TitleOptions); return; }
	BY += BH + Gap;
	if (Button(MenuTitleItems[4], BX, BY, BW, BH, TEXT("Quit")))
	{
		UKismetSystemLibrary::QuitGame(HUD.Get(), HUD->GetOwningPlayerController(), EQuitPreference::Quit, false);
		return;
	}

	const FString Version = FString(TEXT("v")) + GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	Kit->TextRight(Version, W - 30.f * S, H - 40.f * S, Kit->FontPx(2.f), Fade(UCMUIKit::TextDim));

	// Check for Updates, tucked into the bottom-left corner.
	if (Button(TEXT("TUpdate"), 30.f * S, H - 100.f * S, 330.f * S, 52.f * S, TEXT("Check for Updates")))
	{
		StartUpdateCheck();
		return;
	}
	DrawHint(TEXT("Arrows / stick  Choose      Enter / (A)  Select"));
}

namespace
{
	/** Release notes are Markdown: drop images, HTML and tables; keep link text, headings and bullets. */
	FString StripLinks(const FString& In)
	{
		FString Out;
		for (int32 I = 0; I < In.Len(); ++I)
		{
			const bool bImage = In[I] == TEXT('!') && I + 1 < In.Len() && In[I + 1] == TEXT('[');
			if (In[I] == TEXT('[') || bImage)
			{
				const int32 Open = bImage ? I + 1 : I;
				const int32 Close = In.Find(TEXT("]("), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
				const int32 End = Close >= 0 ? In.Find(TEXT(")"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Close) : -1;
				if (Close >= 0 && End >= 0)
				{
					if (!bImage) { Out += In.Mid(Open + 1, Close - Open - 1); }
					I = End;
					continue;
				}
			}
			Out.AppendChar(In[I]);
		}
		return Out;
	}

	TArray<FString> NotesToLines(const FString& Body)
	{
		TArray<FString> Raw, Out;
		Body.Replace(TEXT("\r"), TEXT("")).ParseIntoArray(Raw, TEXT("\n"), false);
		for (const FString& L : Raw)
		{
			FString T = L.TrimStartAndEnd();
			if (T.StartsWith(TEXT("<")) || T.StartsWith(TEXT("|"))) continue; // HTML and tables
			const bool bIndent = L.StartsWith(TEXT("  "));
			while (T.StartsWith(TEXT("#"))) { T.RightChopInline(1); }
			if (T.StartsWith(TEXT("- ")) || T.StartsWith(TEXT("* "))) { T = (bIndent ? TEXT("    - ") : TEXT("- ")) + T.RightChop(2); }
			T = StripLinks(T);
			T.ReplaceInline(TEXT("**"), TEXT(""));
			T.ReplaceInline(TEXT("*"), TEXT(""));
			T.ReplaceInline(TEXT("`"), TEXT(""));
			T.TrimEndInline();
			if (T.TrimStart().IsEmpty() && Out.Num() && Out.Last().IsEmpty()) continue;
			Out.Add(bIndent ? T : T.TrimStart());
		}
		return Out;
	}
}

void UCMMenu::DevOptions(FName FocusId)
{
	if (Screen == ECMScreen::Title) { Open(ECMScreen::TitleOptions); }
	else if (Screen != ECMScreen::TitleOptions && !(Screen == ECMScreen::Pause && Tab == TabOptions)) { OpenPause(TabOptions); }
	bShowControls = bShowCredits = false;
	DevFocus = FocusId; // taken once the Options rows have been laid out (its submenu opens first)
}

void UCMMenu::DevUpdateView(int32 View)
{
	if (Screen != ECMScreen::Title) return;
	if (View == 0 || !Updater)
	{
		if (!Updater) { Updater = MakeShared<FCMUpdateCheck>(); }
		Updater->Start(GetDefault<UGeneralProjectSettings>()->ProjectVersion);
		UpdateView = EUpdateView::Panel;
	}
	else
	{
		UpdateView = EUpdateView::Notes;
		NotesScroll = View > 1 ? 100000.f : 0.f;
	}
	Focus = NAME_None;
}

void UCMMenu::DrawUpdatePanel()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale(), W = C->ClipX, H = C->ClipY;
	if (!Updater) { UpdateView = EUpdateView::None; return; }
	const FCMUpdateCheck::EState St = Updater->GetState();
	const FString Cur = TEXT("v") + Updater->GetCurrent();
	const float Px = Kit->FontPx(3.f), SmallPx = Kit->FontPx(2.f);

	if (UpdateView == EUpdateView::Notes)
	{
		// Scrollable release notes on glass.
		const float PW = FMath::Min(1100.f * S, W - 80.f * S), PH = FMath::Min(760.f * S, H - 120.f * S);
		const float PX = (W - PW) * 0.5f, PY = (H - PH) * 0.5f;
		Kit->Glass(PX, PY, PW, PH, Appear);
		const FString Head = Updater->GetReleaseName().IsEmpty() ? (TEXT("What's new in ") + Updater->GetLatest()) : Updater->GetReleaseName();
		Kit->TextCentered(Head, PX + PW * 0.5f, PY + 28.f * S, Kit->FontPx(3.5f), Fade(UCMUIKit::TextColor));
		const float TX = PX + 44.f * S, TW = PW - 100.f * S, TY0 = PY + 90.f * S, TH = PH - 200.f * S;
		const float LineH = 8.f * SmallPx + 8.f * S;
		TArray<FString> Lines;
		for (const FString& L : NotesToLines(Updater->GetNotes()))
		{
			if (L.IsEmpty()) { Lines.Add(FString()); continue; }
			Lines.Append(Kit->Wrap(L, SmallPx, TW));
		}
		NotesMaxScroll = FMath::Max(0.f, Lines.Num() * LineH - TH);
		NotesScroll = FMath::Clamp(NotesScroll, 0.f, NotesMaxScroll);
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			const float Y = TY0 + I * LineH - NotesScroll;
			if (Y < TY0 - 1.f || Y + LineH > TY0 + TH + 1.f) continue; // only whole lines inside the window
			Kit->Text(Lines[I], TX, Y, SmallPx, Fade(UCMUIKit::TextColor));
		}
		// Scroll bar.
		if (NotesMaxScroll > 0.f)
		{
			const float BarX = PX + PW - 36.f * S, Frac = TH / (TH + NotesMaxScroll);
			Kit->Rect(BarX, TY0, 6.f * S, TH, FLinearColor(1, 1, 1, 0.12f * Appear));
			Kit->Rect(BarX, TY0 + (TH - TH * Frac) * (NotesScroll / NotesMaxScroll), 6.f * S, TH * Frac, Fade(UCMUIKit::Accent));
		}
		const float BW = 260.f * S, BH = 56.f * S, BY = PY + PH - BH - 28.f * S;
		if (Button(TEXT("UpdGet"), PX + PW * 0.5f - BW - 10.f * S, BY, BW, BH, TEXT("Update")))
		{
			FPlatformProcess::LaunchURL(*Updater->GetReleaseUrl(), nullptr, nullptr);
		}
		if (Button(TEXT("UpdBack"), PX + PW * 0.5f + 10.f * S, BY, BW, BH, TEXT("Back")))
		{
			UpdateView = EUpdateView::Panel;
			Focus = TEXT("UpdNotes");
		}
		if (Focus.IsNone()) { Focus = TEXT("UpdBack"); }
		DrawHint(TEXT("Up / Down or wheel  Scroll      Esc / (B)  Back"));
		return;
	}

	const float PW = 940.f * S, PH = 300.f * S;
	const float PX = (W - PW) * 0.5f, PY = H * 0.5f - PH * 0.3f;
	Kit->Glass(PX, PY, PW, PH, Appear);
	Kit->TextCentered(TEXT("CHECK FOR UPDATES"), PX + PW * 0.5f, PY + 28.f * S, Kit->FontPx(3.5f), Fade(UCMUIKit::TextColor));
	const float MsgY = PY + 100.f * S;
	const float BW = 270.f * S, BH = 56.f * S, BY = PY + PH - BH - 30.f * S;
	auto CloseButton = [&](float X, const TCHAR* Label)
	{
		if (Button(TEXT("UpdClose"), X, BY, BW, BH, Label))
		{
			UpdateView = EUpdateView::None;
			Focus = UpdateReturnFocus();
			return true;
		}
		return false;
	};
	switch (St)
	{
	case FCMUpdateCheck::EState::Checking:
	{
		const int32 Dots = 1 + (int32)(Now * 3.f) % 3;
		Kit->TextCentered(TEXT("Checking for a newer version") + FString::ChrN(Dots, TEXT('.')), PX + PW * 0.5f, MsgY, Px, Fade(UCMUIKit::TextColor));
		CloseButton(PX + (PW - BW) * 0.5f, TEXT("Cancel"));
		if (Focus.IsNone()) { Focus = TEXT("UpdClose"); }
		break;
	}
	case FCMUpdateCheck::EState::UpToDate:
		Kit->TextCentered(FString::Printf(TEXT("You're up to date (%s)"), *Cur), PX + PW * 0.5f, MsgY, Px, Fade(UCMUIKit::TextColor));
		CloseButton(PX + (PW - BW) * 0.5f, TEXT("OK"));
		if (Focus.IsNone()) { Focus = TEXT("UpdClose"); }
		break;
	case FCMUpdateCheck::EState::Failed:
	{
		const TArray<FString> Lines = Kit->Wrap(Updater->GetError(), SmallPx, PW - 80.f * S);
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			Kit->TextCentered(Lines[I], PX + PW * 0.5f, MsgY - 10.f * S + I * (8.f * SmallPx + 8.f * S), SmallPx, Fade(UCMUIKit::TextColor));
		}
		CloseButton(PX + (PW - BW) * 0.5f, TEXT("OK"));
		if (Focus.IsNone()) { Focus = TEXT("UpdClose"); }
		break;
	}
	case FCMUpdateCheck::EState::Available:
	{
		Kit->TextCentered(FString::Printf(TEXT("Version %s is available!"), *Updater->GetLatest()), PX + PW * 0.5f, MsgY - 12.f * S, Px, Fade(FLinearColor(0.75f, 0.97f, 1.f)));
		Kit->TextCentered(FString::Printf(TEXT("You have %s"), *Cur), PX + PW * 0.5f, MsgY + 40.f * S, SmallPx, Fade(UCMUIKit::TextDim));
		const float X0 = PX + (PW - 3.f * BW - 2.f * 14.f * S) * 0.5f;
		if (Button(TEXT("UpdNotes"), X0, BY, BW, BH, TEXT("See Changes")))
		{
			UpdateView = EUpdateView::Notes;
			NotesScroll = 0.f;
			Focus = NAME_None;
			return;
		}
		if (Button(TEXT("UpdGet"), X0 + BW + 14.f * S, BY, BW, BH, TEXT("Update")))
		{
			FPlatformProcess::LaunchURL(*Updater->GetReleaseUrl(), nullptr, nullptr);
		}
		CloseButton(X0 + 2.f * (BW + 14.f * S), TEXT("Later"));
		if (Focus.IsNone()) { Focus = TEXT("UpdGet"); }
		break;
	}
	default:
		UpdateView = EUpdateView::None;
		break;
	}
	DrawHint(TEXT("Arrows / stick  Choose      Enter / (A)  Select      Esc / (B)  Close"));
}

void UCMMenu::DrawTitleLoad()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float PW = 1000.f * S, PH = 700.f * S;
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	Kit->TextCentered(TEXT("LOAD A JOURNEY"), PX + PW * 0.5f, PY + 34.f * S, Kit->FontPx(4.f), Fade(UCMUIKit::TextColor));
	DrawFiles(PX + 40.f * S, PY + 100.f * S, PW - 80.f * S, PH - 220.f * S, false);
	if (Screen != ECMScreen::TitleLoad) return;
	if (Button(TEXT("Back"), PX + PW * 0.5f - 150.f * S, PY + PH - 96.f * S, 300.f * S, 60.f * S, TEXT("Back")))
	{
		Open(ECMScreen::Title);
		Focus = MenuTitleItems[2];
		return;
	}
	DrawHint(TEXT("Enter / (A)  Load      Esc / (B)  Back"));
}

void UCMMenu::DrawTitleOptions()
{
	if (IsUpdateOpen()) { DrawUpdatePanel(); return; }
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float PW = FMath::Min(1560.f * S, C->ClipX - 60.f * S), PH = FMath::Min(900.f * S, C->ClipY - 40.f * S);
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	Kit->TextCentered(TEXT("OPTIONS"), PX + PW * 0.5f, PY + 30.f * S, Kit->FontPx(4.f), Fade(UCMUIKit::TextColor));
	DrawOptions(PX + 40.f * S, PY + 100.f * S, PW - 80.f * S, PH - 140.f * S);
	if (Screen != ECMScreen::TitleOptions) return;
	DrawHint(TEXT("Arrows / stick  Choose      Left / Right  Change      {LB} / {RB}  Submenu      Esc / (B)  Back"));
}

// =================================================================================================
// Pause menu
// =================================================================================================

void UCMMenu::DrawPause()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float PW = FMath::Min(1560.f * S, C->ClipX - 60.f * S), PH = FMath::Min(880.f * S, C->ClipY - 60.f * S);
	const float X = (C->ClipX - PW) * 0.5f, Y = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	if (Tab == TabOptions && IsUpdateOpen()) { DrawUpdatePanel(); return; }
	Kit->Glass(X, Y, PW, PH, Appear, 0.f, 20.f * S);

	// Content first, so its first widget takes the focus when a tab opens.
	const float CX = X + 40.f * S, CY = Y + 112.f * S, CW = PW - 80.f * S, CH = PH - 176.f * S;
	switch (Tab)
	{
	case TabEquipment:
	case TabItems: DrawEquipment(CX, CY, CW, CH); break;
	case TabMap: DrawMap(CX, CY, CW, CH); break;
	default: DrawOptions(CX, CY + 10.f * S, CW, CH - 10.f * S); break; // Options (Save / Load is one of its submenus)
	}
	if (Screen != ECMScreen::Pause) return; // a widget closed the menu

	static const TCHAR* Names[TabCount] = { TEXT("Equipment"), TEXT("Items"), TEXT("Map"), TEXT("Options") };
	const float TW = 250.f * S, TH = 54.f * S, TG = 16.f * S;
	const float Total = (float)TabCount * TW + (float)(TabCount - 1) * TG;
	const float TX = X + (PW - Total) * 0.5f, TY = Y + 28.f * S;
	const float Px = Kit->FontPx(3.f);
	for (int32 I = 0; I < TabCount; ++I)
	{
		const FName Id(*FString::Printf(TEXT("Tab%d"), I));
		const float BX = TX + I * (TW + TG);
		Register(Id, BX, TY, TW, TH);
		const float F = FocusAnim(Id);
		const bool bSel = I == Tab;
		Kit->Glass(BX, TY, TW, TH, Appear * (bSel ? 1.f : 0.75f), bSel ? 1.f : F * 0.5f, 12.f * S);
		Kit->TextCentered(Names[I], BX + TW * 0.5f, TY + (TH - 8.f * Px) * 0.5f, Px, Fade(bSel ? FLinearColor::White : UCMUIKit::TextDim));
		if (!bBlockWidgets && Activated == Id)
		{
			Activated = NAME_None;
			auto Go = [this, I]() { Tab = I; Focus = NAME_None; bShowControls = bShowCredits = false; UpdateView = EUpdateView::None; };
			if (!(Tab == TabOptions && I != Tab && GfxLeaveGuard(Go))) { Go(); }
		}
	}
	Kit->Rect(X + 40.f * S, Y + 96.f * S, PW - 80.f * S, FMath::Max(1.f, 1.5f * S), Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.3f)));
}

void UCMMenu::DrawEquipment(float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	APlayerController* PC = HUD->GetOwningPlayerController();
	ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	if (!Hero) return;

	// v0.8 layout: the hero and his status on the left; on the right the worn gear in a strip,
	// then the bag at full-size boxes (ten to a row), then the description. The Equipment tab
	// holds swords, armor, shields and a separate line of tools; the Items tab holds the
	// consumables and the key items.
	const bool bItemsTab = Tab == TabItems;
	const float Px3 = Kit->FontPx(3.f), Px2 = Kit->FontPx(2.f);

	// --- Live 3D portrait, level and status ---
	const float PW = 470.f * S, PH = H;
	Kit->Glass(X, Y, PW, PH, Appear);
	if (!Preview)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Preview = HUD->GetWorld()->SpawnActor<ACMPreviewStage>(FVector(400000.f, 400000.f, 20000.f), FRotator::ZeroRotator, P);
	}
	const float IW = PW - 24.f * S, IH = FMath::Min(IW * 1.25f, PH - 236.f * S);
	if (Preview && Preview->GetTarget())
	{
		Preview->CaptureFrame(Dt);
		const float UVH = IH / (IW * 1.25f);
		MenuDrawTexture(Kit->GetCanvas(), Preview->GetTarget(), X + 12.f * S, Y + 12.f * S, IW, IH, FLinearColor(1, 1, 1, Appear),
			FVector2D(0.f, (1.f - UVH) * 0.5f), FVector2D(1.f, (1.f + UVH) * 0.5f));
		Kit->RoundOutline(X + 12.f * S, Y + 12.f * S, IW, IH, 4.f * S, Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.5f)), FMath::Max(1.f, S));
	}
	const float LY = Y + 26.f * S + IH;
	Kit->Text(FString::Printf(TEXT("LV %d"), Hero->Level), X + 24.f * S, LY, Kit->FontPx(4.f), Fade(UCMUIKit::GoldText));
	const float XPFrac = Hero->XP / (float)FMath::Max(1, Hero->XPToNextLevel());
	const float BX = X + 150.f * S, BW = PW - 174.f * S, BYb = LY + 6.f * S;
	const FLinearColor Track(0.02f, 0.05f, 0.09f, 0.7f);
	Kit->RoundRect(BX, BYb, BW, 12.f * S, 6.f * S, Fade(Track), Fade(Track));
	Kit->RoundRect(BX, BYb, FMath::Max(12.f * S, BW * XPFrac), 12.f * S, 6.f * S, Fade(FLinearColor(0.55f, 0.8f, 1.f, 1.f)), Fade(FLinearColor(0.25f, 0.5f, 0.95f, 1.f)));
	Kit->Text(FString::Printf(TEXT("EXP %d / %d"), Hero->XP, Hero->XPToNextLevel()), BX, BYb + 22.f * S, Px2, Fade(UCMUIKit::TextDim));
	{
		const int32 Bonus = FMath::RoundToInt(Hero->GetAttackPower() - Hero->Attack);
		const TPair<FString, FString> Rows[] = {
			{ TEXT("HP"), FString::Printf(TEXT("%d/%d"), FMath::CeilToInt(Hero->GetHealthFraction() * Hero->MaxHealth), FMath::RoundToInt(Hero->MaxHealth)) },
			{ TEXT("Attack"), Bonus ? FString::Printf(TEXT("%d (+%d)"), FMath::RoundToInt(Hero->GetAttackPower()), Bonus) : FString::FromInt(FMath::RoundToInt(Hero->Attack)) },
			{ TEXT("MP"), FString::Printf(TEXT("%d/%d"), FMath::FloorToInt(Hero->MP), FMath::RoundToInt(Hero->MaxMP)) },
			{ TEXT("Defense"), FString::FromInt(Hero->GetDefense()) },
			{ TEXT("ST"), FString::Printf(TEXT("%d/%d"), FMath::FloorToInt(Hero->Stamina), FMath::RoundToInt(Hero->MaxStamina)) },
			{ TEXT("Gold"), FString::FromInt(Hero->Gold) },
		};
		const float StY = BYb + 62.f * S;
		Kit->Rect(X + 24.f * S, StY - 12.f * S, PW - 48.f * S, FMath::Max(1.f, S), Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.25f)));
		const float ColW = (PW - 48.f * S - 28.f * S) * 0.5f;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Rows); ++I)
		{
			const float CX0 = X + 24.f * S + (I % 2) * (ColW + 28.f * S);
			const float RY = StY + (I / 2) * 34.f * S;
			Kit->Text(Rows[I].Key, CX0, RY, Px2, Fade(UCMUIKit::TextDim));
			Kit->TextRight(Rows[I].Value, CX0 + ColW, RY, Px2, Fade(UCMUIKit::TextColor));
		}
		if (Hero->PendingLevelUps > 0)
		{
			Kit->TextRight(FString::Printf(TEXT("%d raise%s to choose"), Hero->PendingLevelUps, Hero->PendingLevelUps > 1 ? TEXT("s") : TEXT("")), X + PW - 24.f * S, LY + 4.f * S, Px2, Fade(UCMUIKit::GoldText));
		}
	}

	// --- Worn gear: three cards in a strip ---
	const float RX = X + PW + 30.f * S, RW = X + W - RX;
	const float SG = 16.f * S, SH = 100.f * S, SW = (RW - 2.f * SG) / 3.f;
	const FCMItemDef* FocusedItem = nullptr;
	const float PxName = Kit->FontPx(2.4f);
	for (int32 I = 0; I < 3; ++I)
	{
		const FName Id(*FString::Printf(TEXT("Equip%d"), I));
		const float SX = RX + I * (SW + SG);
		Register(Id, SX, Y, SW, SH);
		const float F = FocusAnim(Id);
		Kit->Glass(SX, Y, SW, SH, Appear, F * 0.8f);
		const FCMItemDef* Def = CMItems::Find(Hero->GetEquipped((ECMEquipSlot)I));
		if (IsFocused(Id)) { FocusedItem = Def; }
		const float Box = SH - 24.f * S;
		Kit->Glass(SX + 12.f * S, Y + 12.f * S, Box, Box, Appear * 0.8f, 0.f, 8.f * S);
		if (Def) { Kit->Icon(Def->Icon, SX + 12.f * S + (Box - 60.f * S) * 0.5f, Y + 12.f * S + (Box - 60.f * S) * 0.5f, 5.f * S, Appear); }
		const float TX = SX + Box + 26.f * S;
		Kit->Text(CMItems::SlotName((ECMEquipSlot)I).ToString().ToUpper(), TX, Y + 14.f * S, Px2, Fade(UCMUIKit::Accent));
		Kit->Text(Def ? Def->Name.ToString() : TEXT("(none)"), TX, Y + 38.f * S, PxName, Fade(UCMUIKit::TextColor));
		if (Def)
		{
			// The stat line shrinks to fit the card (a shield's block share makes it long).
			const FString Stat = CMItems::StatLine(*Def);
			const float Room = SX + SW - 12.f * S - TX;
			float PxStat = Px2;
			while (PxStat > Kit->FontPx(1.4f) && Kit->TextWidth(Stat, PxStat) > Room) { PxStat *= 0.92f; }
			Kit->Text(Stat, TX, Y + 70.f * S, PxStat, Fade(UCMUIKit::GoldText));
		}
		if (!bBlockWidgets && Activated == Id) { Activated = NAME_None; }
	}

	// --- Bag ---
	const float BagY = Y + SH + SG;
	const float Cell = 72.f * S, CG = 10.f * S, RowGap = 10.f * S;
	const float SepH = 40.f * S;                       // the divider and label before the second group
	// v0.7.8: the Items tab always shows three full lines of item boxes and two of key items, so
	// it is one line taller than the Equipment tab (the description panel below gives way).
	const int32 BagLines = bItemsTab ? 5 : 4;
	const float BagH = 54.f * S + BagLines * (Cell + RowGap) + SepH + 6.f * S;
	Kit->Glass(RX, BagY, RW, BagH, Appear);
	Kit->Text(bItemsTab ? TEXT("ITEMS") : TEXT("EQUIPMENT"), RX + 24.f * S, BagY + 20.f * S, Px2, Fade(UCMUIKit::Accent));
	const bool bPadUI = Cast<ACMPlayerController>(PC) && Cast<ACMPlayerController>(PC)->IsUsingGamepad();
	{
		const FString Note = !BindPick.IsNone()
			? (bPadUI ? FString(TEXT("Now press {X} {Y} {B} or {DPad}")) : FString(TEXT("Now press {K} {J} {L} or {1}-{4}")))
			: (bPadUI ? FString(TEXT("Press {X}{Y}{B} {DPad} to equip")) : FString(TEXT("Press {K}{J}{L} {1}-{4} to equip")));
		const float NW = Kit->TextWithButtons(Note, 0, 0, Px2, FLinearColor::White, false);
		Kit->TextWithButtons(Note, RX + RW - 24.f * S - NW, BagY + 20.f * S, Px2, Fade(BindPick.IsNone() ? UCMUIKit::TextDim : UCMUIKit::GoldText));
	}
	CellAbility.Reset();
	CellBlade.Reset();
	FName FocusedSkill;
	const float LabelW = 104.f * S;
	const float RowsTop = BagY + 54.f * S;
	const int32 Cols = 10;
	const float GX = RX + 24.f * S + LabelW;
	const float IconPx = FMath::Max(2.f, FMath::RoundToFloat(Cell / 15.f));
	const float IconSz = IconPx * 12.f;
	const TArray<FName>& Inv = Hero->GetInventory();
	const int32 SwordBind = Hero->FindBinding(TEXT("Sword"));
	struct FCellEntry { FName Item; FName Ability; };
	// Row ids: 0 swords, 1 armor, 2 shields, 3 tools (Equipment tab); 4, 6, 7 items and 5, 8 key
	// items (Items tab: three lines of items, two of key items).
	auto DrawRow = [&](int32 Row, float RY, const TCHAR* Label, const TArray<FCellEntry>& Entries)
	{
		Kit->Text(Label, RX + 24.f * S, RY + (Cell - 8.f * Px2) * 0.5f, Px2, Fade(UCMUIKit::TextDim));
		for (int32 C = 0; C < Cols; ++C)
		{
			const float CXp = GX + C * (Cell + CG);
			if (!Entries.IsValidIndex(C))
			{
				// An empty box outline for a slot still to fill.
				Kit->RoundOutline(CXp, RY, Cell, Cell, 8.f * S, Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.18f)), FMath::Max(1.f, S));
				continue;
			}
			const FCellEntry& E = Entries[C];
			const FName Id(*FString::Printf(TEXT("Bag%d_%d"), Row, C));
			Register(Id, CXp, RY, Cell, Cell);
			const float F = FocusAnim(Id);
			const bool bPicked = !E.Ability.IsNone() && BindPick == E.Ability && (Row != 0 || BindPickBlade == E.Item);
			Kit->Glass(CXp, RY, Cell, Cell, Appear * 0.88f, bPicked ? 1.f : F, 8.f * S);
			const FCMItemDef* Def = E.Item.IsNone() ? nullptr : CMItems::Find(E.Item);
			const bool bKey = Row == 5 || Row == 8;
			if (!E.Ability.IsNone() && !bKey) { CellAbility.Add(Id, E.Ability); }
			if (Row == 0 && Def) { CellBlade.Add(Id, E.Item); }
			const FName IconName = Def ? Def->Icon : E.Ability;
			Kit->Icon(IconName, CXp + (Cell - IconSz) * 0.5f, RY + (Cell - IconSz) * 0.5f, IconPx, Appear);
			// Worn: a gold E in the corner.
			const bool bWorn = Def && Hero->GetEquipped(Def->Slot) == Def->Id;
			if (bWorn)
			{
				Kit->Diamond(CXp + 12.f * S, RY + 12.f * S, 9.f * S, Fade(FLinearColor(0.1f, 0.08f, 0.02f, 0.9f)));
				Kit->Text(TEXT("E"), CXp + 8.f * S, RY + 5.f * S, Kit->FontPx(1.8f), Fade(UCMUIKit::GoldText), false);
			}
			// On a button: the button's badge. The worn blade carries the sword's button.
			const int32 B = Row == 0 ? (bWorn ? SwordBind : -1) : (!E.Ability.IsNone() && !bKey ? Hero->FindBinding(E.Ability) : -1);
			if (B >= 0) { Kit->PadButton(ACMHero::BindButtonName(B, bPadUI), CXp + Cell - 11.f * S, RY + 11.f * S, 10.f * S, Appear); }
			const int32 Count = E.Ability == TEXT("Potion") ? Hero->Potions : E.Ability == TEXT("Herb") ? Hero->Herbs : E.Ability == TEXT("Shard") ? Hero->Shards
				: E.Ability == TEXT("Bone") ? Hero->Bones : E.Ability == TEXT("PuppyFood") ? Hero->PuppyFood : -1;
			if (Count >= 0) { Kit->TextRight(FString::Printf(TEXT("x%d"), Count), CXp + Cell - 5.f * S, RY + Cell - 20.f * S, Kit->FontPx(2.f), Fade(UCMUIKit::TextColor)); }
			if (IsFocused(Id))
			{
				FocusCellCenter = FVector2D(CXp + Cell * 0.5f, RY + Cell * 0.5f);
				if (Def) { FocusedItem = Def; }
				if (Row >= 3) { FocusedSkill = E.Ability; }
			}
			if (!bBlockWidgets && Activated == Id)
			{
				Activated = NAME_None;
				if (Row <= 2 && Def) { Hero->Equip(Def->Id); PlayUI(TEXT("UIConfirm")); } // swords, armor, shields: confirm wears it
				else if (bKey) { PlayUI(TEXT("UIError")); } // key items: nothing to bind
				else if (!E.Ability.IsNone()) { BindPick = E.Ability; BindPickBlade = NAME_None; PickCenter = FVector2D(CXp + Cell * 0.5f, RY + Cell * 0.5f); }
			}
		}
	};
	auto Divider = [&](float DY, const TCHAR* Label)
	{
		// A thin line with the group's name on it, setting the second group apart.
		const float LW = Kit->TextWidth(Label, Px2);
		const float MidY = DY + SepH * 0.5f;
		Kit->Text(Label, RX + 24.f * S, MidY - 4.f * Px2, Px2, Fade(UCMUIKit::Accent));
		Kit->Rect(RX + 36.f * S + LW, MidY, RW - 60.f * S - LW, FMath::Max(1.f, 1.5f * S), Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.3f)));
	};
	TArray<FCellEntry> Swords, Armors, Shields, Tools, Consumables, KeyItems;
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		TArray<FCellEntry>& Out = Slot == 0 ? Swords : Slot == 1 ? Armors : Shields;
		// A fixed order (the game's item list), so a box keeps its place when you change what you wear.
		const FName Worn = Hero->GetEquipped((ECMEquipSlot)Slot);
		for (const FCMItemDef& D : CMItems::All())
		{
			if ((int32)D.Slot == Slot && (D.Id == Worn || Inv.Contains(D.Id))) { Out.Add({ D.Id, Slot == 0 ? FName(TEXT("Sword")) : NAME_None }); }
		}
	}
	for (const FName Ab : { FName(TEXT("Bow")), FName(TEXT("Fire")), FName(TEXT("Boots")) }) { if (Hero->OwnsAbility(Ab)) { Tools.Add({ NAME_None, Ab }); } }
	Consumables.Add({ NAME_None, TEXT("Potion") });
	Consumables.Add({ NAME_None, TEXT("Herb") });
	if (Hero->HasLantern()) { KeyItems.Add({ NAME_None, TEXT("Lantern") }); }
	if (Hero->Shards > 0 || Hero->LanternStage == 1) { KeyItems.Add({ NAME_None, TEXT("Shard") }); }
	if (Hero->Bones > 0) { KeyItems.Add({ NAME_None, TEXT("Bone") }); }
	if (Hero->PuppyFood > 0) { KeyItems.Add({ NAME_None, TEXT("PuppyFood") }); }
#if !UE_BUILD_SHIPPING
	if (DevBagFill) // test aid: repeat what each row holds so all ten boxes are in use
	{
		for (TArray<FCellEntry>* R : { &Swords, &Armors, &Shields, &Tools, &Consumables, &KeyItems })
		{
			const int32 N = R->Num();
			for (int32 I = N; N > 0 && I < Cols; ++I) { const FCellEntry Copy = (*R)[I % N]; R->Add(Copy); }
		}
	}
#endif
	if (!bItemsTab)
	{
		DrawRow(0, RowsTop, TEXT("Swords"), Swords);
		DrawRow(1, RowsTop + (Cell + RowGap), TEXT("Armor"), Armors);
		DrawRow(2, RowsTop + 2.f * (Cell + RowGap), TEXT("Shields"), Shields);
		Divider(RowsTop + 3.f * (Cell + RowGap) - RowGap, TEXT("TOOLS"));
		DrawRow(3, RowsTop + 3.f * (Cell + RowGap) - RowGap + SepH, TEXT(""), Tools);
	}
	else
	{
		// Each group fills its lines left to right; boxes past what he carries are drawn empty.
		auto Line = [&](const TArray<FCellEntry>& All, int32 L) { TArray<FCellEntry> Out; for (int32 I = L * Cols; I < FMath::Min(All.Num(), (L + 1) * Cols); ++I) { Out.Add(All[I]); } return Out; };
		const float LH = Cell + RowGap;
		DrawRow(4, RowsTop, TEXT("Use"), Line(Consumables, 0));
		DrawRow(6, RowsTop + LH, TEXT(""), Line(Consumables, 1));
		DrawRow(7, RowsTop + 2.f * LH, TEXT(""), Line(Consumables, 2));
		Divider(RowsTop + 3.f * LH - RowGap, TEXT("KEY ITEMS"));
		DrawRow(5, RowsTop + 3.f * LH - RowGap + SepH, TEXT(""), Line(KeyItems, 0));
		DrawRow(8, RowsTop + 4.f * LH - RowGap + SepH, TEXT(""), Line(KeyItems, 1));
	}

	AssignSource = !BindPick.IsNone() ? PickCenter : FocusCellCenter;

	// --- Description of the focused item ---
	const float DY = BagY + BagH + SG, DH = Y + H - DY;
	Kit->Glass(RX, DY, RW, DH, Appear);
	FString Title, Desc, Foot;
	FLinearColor FootCol = UCMUIKit::Accent;
	if ((!FocusedSkill.IsNone() || !BindPick.IsNone()) && !(BindPick == TEXT("Sword") && FocusedItem))
	{
		const FName Sk = !BindPick.IsNone() ? BindPick : FocusedSkill;
		static const TMap<FName, TPair<FString, FString>> SkillText = {
			{ TEXT("Sword"), { TEXT("Sword"), TEXT("Swing your sword. Hold the button to gather a Memory Charge and let go for a spinning slash that reaches further the longer you charge.") } },
			{ TEXT("Bow"), { TEXT("Bow"), TEXT("Loose a wooden arrow. It sticks where it lands for a few seconds.") } },
			{ TEXT("Fire"), { TEXT("Fire Spell"), TEXT("Hurl a ball of flame that bursts on impact. Costs MP.") } },
			{ TEXT("Potion"), { TEXT("Potion"), TEXT("Restores half your HP. Monsters sometimes drop them.") } },
			{ TEXT("Herb"), { TEXT("Blue Herb"), TEXT("Restores 40% of your MP. Sold at the item shop.") } },
			{ TEXT("Lantern"), { TEXT("Lantern"), TEXT("Hangs on your belt and lights itself from dusk to dawn.") } },
			{ TEXT("Shard"), { TEXT("Crystal Shards"), TEXT("Broken off the little crystal clusters in the meadow. They hum faintly in your pack.") } },
			{ TEXT("Bone"), { TEXT("Bone"), TEXT("A meaty treat. Give it to your puppy (Interact by the puppy) and it shows you a trick first. Sold at the item shop; meadow monsters sometimes drop one.") } },
			{ TEXT("PuppyFood"), { TEXT("Puppy Food"), TEXT("A tin of puppy food. Feed your puppy from its wheel (Interact by the puppy). Sold at the item shop.") } },
			{ TEXT("Boots"), { TEXT("Jumping Boots"), TEXT("Lets you jump up ledges. Equip to a button. With a keyboard, Space jumps whenever you own them.") } },
		};
		if (const TPair<FString, FString>* T = SkillText.Find(Sk)) { Title = T->Key; Desc = T->Value; }
		const int32 B = Hero->FindBinding(Sk);
		Foot = !BindPick.IsNone() ? (B >= 0 ? FString(TEXT("Press a button (its own one takes it off)")) : FString(TEXT("Press a button to put it there")))
			: (B >= 0 ? FString::Printf(TEXT("On %s  -  %s again takes it off"), *ACMHero::BindButtonName(B, bPadUI), *ACMHero::BindButtonName(B, bPadUI)) : FString(TEXT("Not on a button  -  press one to equip")));
		FootCol = UCMUIKit::GoldText;
		if (Sk == TEXT("Bone") || Sk == TEXT("PuppyFood")) { Foot = FString::Printf(TEXT("Puppy treat  -  %d carried"), Sk == TEXT("Bone") ? Hero->Bones : Hero->PuppyFood); FootCol = UCMUIKit::Accent; }
		else if (Sk == TEXT("Shard") || Sk == TEXT("Lantern")) { Foot = Sk == TEXT("Lantern") ? TEXT("Key item  -  always with you") : FString::Printf(TEXT("Key item  -  %d carried"), Hero->Shards); FootCol = UCMUIKit::Accent; }
	}
	else
	{
		if (!FocusedItem && !bItemsTab) { FocusedItem = CMItems::Find(Hero->GetEquipped(ECMEquipSlot::Weapon)); }
		if (FocusedItem)
		{
			Title = FocusedItem->Name.ToString();
			Desc = FocusedItem->Description.ToString();
			const bool bWorn = Hero->GetEquipped(FocusedItem->Slot) == FocusedItem->Id;
			Foot = bWorn ? TEXT("Equipped") : TEXT("Select to equip");
			FootCol = bWorn ? UCMUIKit::Accent : UCMUIKit::GoldText;
		}
	}
	Kit->Text(Title, RX + 24.f * S, DY + 18.f * S, Px3, Fade(UCMUIKit::TextColor));
	if (!Foot.IsEmpty())
	{
		const float FW = Kit->TextWidth(Foot, Px2);
		Kit->Text(Foot, RX + RW - 24.f * S - FW, DY + 24.f * S, Px2, Fade(FootCol));
	}
	float TY = DY + 58.f * S;
	for (const FString& L : Kit->Wrap(Desc, Px2, RW - 48.f * S))
	{
		if (TY > DY + DH - 30.f * S) break;
		Kit->Text(L, RX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim));
		TY += 26.f * S;
	}
}

void UCMMenu::DrawLevelUp()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const APlayerController* PC = HUD->GetOwningPlayerController();
	ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	if (!Hero || Hero->PendingLevelUps <= 0) { Close(); return; }
	const float PW = FMath::Min(900.f * S, C->ClipX - 60.f), PH = 640.f * S;
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->RoundRect(PX, PY, PW, PH, 14.f * S, Fade(FLinearColor(0.04f, 0.09f, 0.15f, 0.9f)), Fade(FLinearColor(0.02f, 0.05f, 0.09f, 0.94f)));
	Kit->Glass(PX, PY, PW, PH, Appear, 0.15f);
	// A gold heading that pulses gently, with crystal sparks either side.
	const float Pulse = 0.85f + 0.15f * FMath::Sin(Now * 4.f);
	const FLinearColor Gold(1.f, 0.84f * Pulse + 0.1f, 0.35f, 1.f);
	Kit->TextCentered(LevelUpHeading, PX + PW * 0.5f, PY + 30.f * S, Kit->FontPx(6.f), Fade(Gold));
	for (int32 K = 0; K < 2; ++K)
	{
		const float SX = PX + PW * 0.5f + (K ? 1.f : -1.f) * (Kit->TextWidth(LevelUpHeading, Kit->FontPx(6.f)) * 0.5f + 40.f * S);
		Kit->Diamond(SX, PY + 52.f * S, (10.f + 3.f * FMath::Sin(Now * 6.f + K)) * S, Fade(UCMUIKit::Accent));
	}
	const FString Sub = Hero->PendingLevelUps > 1 ? FString::Printf(TEXT("Choose an attribute to raise  (%d to choose)"), Hero->PendingLevelUps) : FString(TEXT("Choose an attribute to raise"));
	Kit->TextCentered(Sub, PX + PW * 0.5f, PY + 112.f * S, Kit->FontPx(2.5f), Fade(UCMUIKit::TextDim));
	struct FOpt { const TCHAR* Name; FString Now; FString Next; };
	const int32 Atk = FMath::RoundToInt(Hero->Attack);
	const FOpt Opts[5] = {
		{ TEXT("Attack"), FString::FromInt(Atk), FString::FromInt(Atk + 2) },
		{ TEXT("Defense"), FString::FromInt(Hero->GetDefense()), FString::FromInt(Hero->GetDefense() + 1) },
		{ TEXT("HP"), FString::FromInt(FMath::RoundToInt(Hero->MaxHealth)), FString::FromInt(FMath::RoundToInt(Hero->MaxHealth) + 10) },
		{ TEXT("MP"), FString::FromInt(FMath::RoundToInt(Hero->MaxMP)), FString::FromInt(FMath::RoundToInt(Hero->MaxMP) + 6) },
		{ TEXT("ST"), FString::FromInt(FMath::RoundToInt(Hero->MaxStamina)), FString::FromInt(FMath::RoundToInt(Hero->MaxStamina) + 6) },
	};
	static const FLinearColor OptCol[5] = { FLinearColor(1.f, 0.6f, 0.35f), FLinearColor(0.7f, 0.8f, 0.95f), FLinearColor(1.f, 0.35f, 0.4f), FLinearColor(0.4f, 0.6f, 1.f), FLinearColor(0.45f, 0.95f, 0.45f) };
	const float BX = PX + 60.f * S, BW = PW - 120.f * S, BH = 72.f * S, BG = 10.f * S;
	float BY = PY + 160.f * S;
	const float Px3 = Kit->FontPx(3.f);
	for (int32 I = 0; I < 5; ++I)
	{
		const FName Id(*FString::Printf(TEXT("Lv%d"), I));
		Register(Id, BX, BY, BW, BH);
		const float F = FocusAnim(Id);
		Kit->Glass(BX, BY, BW, BH, Appear, F, 10.f * S);
		Kit->Diamond(BX + 34.f * S, BY + BH * 0.5f, (9.f + 3.f * F) * S, Fade(OptCol[I]));
		Kit->Text(Opts[I].Name, BX + 64.f * S, BY + (BH - 8.f * Px3) * 0.5f, Px3, Fade(FMath::Lerp(UCMUIKit::TextColor, FLinearColor::White, F)));
		const FString Change = Opts[I].Now + TEXT("  >  ");
		const float NW = Kit->TextWidth(Opts[I].Next, Px3);
		Kit->TextRight(Change, BX + BW - 30.f * S - NW, BY + (BH - 8.f * Px3) * 0.5f, Px3, Fade(UCMUIKit::TextDim));
		Kit->TextRight(Opts[I].Next, BX + BW - 30.f * S, BY + (BH - 8.f * Px3) * 0.5f, Px3, Fade(UCMUIKit::GoldText));
		if (!bBlockWidgets && Activated == Id)
		{
			Activated = NAME_None;
			Hero->ApplyLevelChoice(I);
			if (Hero->PendingLevelUps <= 0) { Close(); return; }
			LevelUpHeading = TEXT("LEVEL UP!");
		}
		BY += BH + BG;
	}
}

// =================================================================================================
// World map
// =================================================================================================

void UCMMenu::LoadWorld()
{
	bWorldLoaded = true;
	Regions.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(TEXT("World"))))
	{
		UE_LOG(LogCrystal, Warning, TEXT("Menu: World.txt not found, the map shows only clouds."));
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	FString Section;
	for (FString L : Lines)
	{
		L.TrimStartAndEndInline();
		if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
		if (L.StartsWith(TEXT("["))) { Section = L; continue; }
		TArray<FString> P;
		L.ParseIntoArrayWS(P);
		if (Section == TEXT("[world]") && P.Num() >= 2)
		{
			WorldSize = FIntPoint(FCString::Atoi(*P[0]), FCString::Atoi(*P[1]));
		}
		else if (Section == TEXT("[regions]") && P.Num() >= 5)
		{
			FRegion R;
			R.Map = FName(*P[0]);
			R.Offset = FIntPoint(FCString::Atoi(*P[1]), FCString::Atoi(*P[2]));
			R.bStartRevealed = P[3] == TEXT("1");
			TArray<FString> LabelWords;
			for (int32 I = 4; I < P.Num(); ++I) { LabelWords.Add(P[I]); }
			R.Label = FString::Join(LabelWords, TEXT(" "));
			FString Err;
			if (!R.Tiles.LoadFromFile(FCMTileMap::MapDataPath(P[0]), Err))
			{
				UE_LOG(LogCrystal, Warning, TEXT("Menu: world region %s: %s"), *P[0], *Err);
				continue;
			}
			CMLayout::Apply(R.Tiles, P[0], nullptr, false); // the map shows the layout editor's town too
			// Memory Crystals: one marker per cluster of 'Y' tiles.
			for (int32 TY = 0; TY < R.Tiles.Height; ++TY)
				for (int32 TX = 0; TX < R.Tiles.Width; ++TX)
				{
					if (R.Tiles.TerrainAt(TX, TY) != 'Y') continue;
					if (!R.Crystals.ContainsByPredicate([&](const FIntPoint& Cr) { return FMath::Abs(Cr.X - TX) < 4 && FMath::Abs(Cr.Y - TY) < 4; }))
					{
						R.Crystals.Add(FIntPoint(TX, TY));
					}
				}
			Regions.Add(MoveTemp(R));
		}
	}
}

void UCMMenu::DrawMap(float X, float Y, float W, float H)
{
	if (!bWorldLoaded) { LoadWorld(); }
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	Kit->Glass(X, Y, W, H, Appear);
	const float IX = X + 16.f * S, IY = Y + 16.f * S, IW = W - 32.f * S, IH = H - 32.f * S;
	const UCMGameInstance* GI = HUD->GetGameInstance<UCMGameInstance>();
	auto Revealed = [GI](const FRegion& R) { return R.bStartRevealed || (GI && GI->RevealedRegions.Contains(R.Map)); };

	// Where the hero is, in world tiles (the map centres on him when zoomed in).
	const APlayerController* PC = HUD->GetOwningPlayerController();
	const ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	const ACMGameMode* GM = HUD->GetWorld()->GetAuthGameMode<ACMGameMode>();
	const ACMArea* Area = GM ? GM->GetArea() : nullptr;
	const FRegion* HereR = nullptr;
	FVector2D HeroT(WorldSize.X * 0.5f, WorldSize.Y * 0.5f);
	if (Hero && Area)
	{
		for (const FRegion& R : Regions)
		{
			if (R.Map.ToString() != Area->MapName) continue;
			HereR = &R;
			const FVector Local = Hero->GetActorLocation() - Area->GetActorLocation(); // the area sits at its region's place (v0.7.9)
			HeroT = FVector2D(R.Offset.X + Local.X / CMWorld::TileSize, R.Offset.Y + Local.Y / CMWorld::TileSize);
			break;
		}
	}

	// v0.8.0 (Matt): four zoom levels, eased: area (about 40 tiles), region, half the world, the whole world.
	const float WorldSpan = FMath::Max(WorldSize.X / IW, WorldSize.Y / IH); // tiles per pixel at "whole world"
	float TargetTPP = WorldSpan;
	FVector2D TargetC(WorldSize.X * 0.5f, WorldSize.Y * 0.5f);
	switch (MapZoom)
	{
	case 0: TargetTPP = 40.f / FMath::Min(IW, IH); TargetC = HeroT; break;
	case 1:
		if (HereR) { TargetTPP = FMath::Max((HereR->Tiles.Width + 12.f) / IW, (HereR->Tiles.Height + 12.f) / IH); TargetC = HeroT; }
		else { TargetTPP = WorldSpan * 0.35f; TargetC = HeroT; }
		break;
	case 2: TargetTPP = WorldSpan * 0.5f; TargetC = HeroT; break;
	default: break;
	}
	TargetTPP = FMath::Min(TargetTPP, WorldSpan);
	// Keep the view inside the world when it is smaller than the world.
	{
		const float HalfX = IW * TargetTPP * 0.5f, HalfY = IH * TargetTPP * 0.5f;
		TargetC.X = WorldSize.X <= 2.f * HalfX ? WorldSize.X * 0.5f : FMath::Clamp(TargetC.X, HalfX, WorldSize.X - HalfX);
		TargetC.Y = WorldSize.Y <= 2.f * HalfY ? WorldSize.Y * 0.5f : FMath::Clamp(TargetC.Y, HalfY, WorldSize.Y - HalfY);
	}
	const float MapDt = FMath::Clamp(Now - MapLastNow, 0.f, 0.1f);
	MapLastNow = Now;
	if (MapSpanAnim <= 0.f || MapDt <= 0.f || Appear < 0.05f) { MapSpanAnim = TargetTPP; MapCenterAnim = TargetC; }
	else
	{
		const float K = 1.f - FMath::Exp(-10.f * MapDt);
		MapSpanAnim = FMath::Exp(FMath::Lerp(FMath::Loge(MapSpanAnim), FMath::Loge(TargetTPP), K)); // ease in log space so each step feels the same
		MapCenterAnim = FMath::Lerp(MapCenterAnim, TargetC, K);
	}
	const float Sc = 1.f / MapSpanAnim;
	const float OX = IX + IW * 0.5f - MapCenterAnim.X * Sc, OY = IY + IH * 0.5f - MapCenterAnim.Y * Sc;
	const float CX0 = IX, CY0 = IY, CX1 = IX + IW, CY1 = IY + IH; // the map's clip box
	auto Inside = [&](float PX, float PY, float M) { return PX >= CX0 - M && PX <= CX1 + M && PY >= CY0 - M && PY <= CY1 + M; };

	// Sea under everything (shows at cloud gaps along the coast).
	{
		const float SX0 = FMath::Max(OX, CX0), SY0 = FMath::Max(OY, CY0), SX1 = FMath::Min(OX + WorldSize.X * Sc, CX1), SY1 = FMath::Min(OY + WorldSize.Y * Sc, CY1);
		Kit->RoundRect(SX0, SY0, SX1 - SX0, SY1 - SY0, 8.f * S, Fade(FLinearColor(0.08f, 0.24f, 0.45f, 0.9f)), Fade(FLinearColor(0.05f, 0.16f, 0.34f, 0.9f)));
	}

	TArray<FCanvasUVTri> Tris;
	auto Quad = [&](float X0, float Y0, float X1, float Y1, const FLinearColor& Col)
	{
		X0 = FMath::Max(X0, CX0); Y0 = FMath::Max(Y0, CY0); X1 = FMath::Min(X1, CX1); Y1 = FMath::Min(Y1, CY1);
		if (X1 <= X0 || Y1 <= Y0) return; // clipped away (zoomed in)
		FCanvasUVTri A, B;
		A.V0_Pos = FVector2D(X0, Y0); A.V1_Pos = FVector2D(X1, Y0); A.V2_Pos = FVector2D(X1, Y1);
		B.V0_Pos = FVector2D(X0, Y0); B.V1_Pos = FVector2D(X1, Y1); B.V2_Pos = FVector2D(X0, Y1);
		A.V0_Color = A.V1_Color = A.V2_Color = B.V0_Color = B.V1_Color = B.V2_Color = Col;
		Tris.Add(A); Tris.Add(B);
	};

	// Uncovered regions, one chunky block per tile.
	for (const FRegion& R : Regions)
	{
		if (!Revealed(R)) continue;
		// Secret shelves not yet found are drawn as rock.
		TArray<FIntPoint> Hidden;
		for (const FCMSpawnEntry& E : R.Tiles.Spawns)
		{
			if (E.Type == TEXT("Secret") && !(GI && GI->WorldFlags.Contains(FName(*FString::Printf(TEXT("Secret_%s_%d_%d"), *R.Map.ToString(), E.Tile.X, E.Tile.Y))))) { Hidden.Add(E.Tile); }
		}
		// Only the tiles in view (zoomed in, most of the world is off the map).
		const int32 TX0 = FMath::Max(0, FMath::FloorToInt((CX0 - OX) / Sc) - R.Offset.X - 1), TX1 = FMath::Min(R.Tiles.Width - 1, FMath::CeilToInt((CX1 - OX) / Sc) - R.Offset.X + 1);
		const int32 TY0 = FMath::Max(0, FMath::FloorToInt((CY0 - OY) / Sc) - R.Offset.Y - 1), TY1 = FMath::Min(R.Tiles.Height - 1, FMath::CeilToInt((CY1 - OY) / Sc) - R.Offset.Y + 1);
		for (int32 TY = TY0; TY <= TY1; ++TY)
			for (int32 TX = TX0; TX <= TX1; ++TX)
			{
				TCHAR T = R.Tiles.TerrainAt(TX, TY);
				for (const FIntPoint& HS : Hidden) { if (FMath::Abs(TX - HS.X) <= 3 && FMath::Abs(TY - HS.Y) <= 3) { T = 'R'; } }
				FLinearColor Col = T == 'H' ? FLinearColor(0.68f, 0.24f, 0.18f) * (((TX + TY) & 1) ? 0.92f : 1.f) : CMMapTileColor(T, R.Tiles.HeightAt(TX, TY), TX, TY);
				if (T == 'R') { Col = Col * FLinearColor(0.62f, 0.62f, 0.66f); } // cliffs read as rock, not sand
				Col.A = Appear;
				const float X0 = OX + (R.Offset.X + TX) * Sc, Y0 = OY + (R.Offset.Y + TY) * Sc;
				Quad(X0, Y0, X0 + Sc + 0.5f, Y0 + Sc + 0.5f, Col);
			}
	}

	// Clouds over everything not yet uncovered: chunky voxel puffs, slowly drifting.
	const int32 CellT = 4;
	const float CellPx = CellT * Sc;
	for (int32 CY = 0; CY * CellT < WorldSize.Y; ++CY)
		for (int32 CX = 0; CX * CellT < WorldSize.X; ++CX)
		{
			const FVector2D Center((CX + 0.5f) * CellT, (CY + 0.5f) * CellT);
			float D = 1e6f;
			for (const FRegion& R : Regions)
			{
				if (!Revealed(R)) continue;
				const float DX = FMath::Max3((float)(R.Offset.X - Center.X), 0.f, (float)(Center.X - (R.Offset.X + R.Tiles.Width)));
				const float DY = FMath::Max3((float)(R.Offset.Y - Center.Y), 0.f, (float)(Center.Y - (R.Offset.Y + R.Tiles.Height)));
				D = FMath::Min(D, FMath::Sqrt(DX * DX + DY * DY));
			}
			// Two layers of drifting noise: big billows and small puffs, shaded in 4 voxel steps.
			const float Big = MenuNoise(CX * 0.16f + Now * 0.06f, CY * 0.16f + Now * 0.02f);
			const float Small = MenuNoise(CX * 0.55f - Now * 0.15f + 40.f, CY * 0.55f + 17.f);
			const float N = Big * 0.65f + Small * 0.35f;
			const float Edge = D / CellT - 0.4f + (Small - 0.5f) * 1.6f;
			const float Alpha = Edge <= 0.f ? 0.f : (Edge < 0.6f ? 0.6f : 0.97f);
			if (Alpha <= 0.f) continue;
			const float Step = FMath::FloorToFloat(FMath::Clamp((N - 0.25f) * 2.f, 0.f, 0.999f) * 4.f) / 3.f;
			const FLinearColor Shadow(0.52f, 0.6f, 0.76f), Lit(0.98f, 0.99f, 1.f);
			FLinearColor Col = FMath::Lerp(Shadow, Lit, Step);
			Col.A = Alpha * Appear;
			const float X0 = OX + CX * CellPx, Y0 = OY + CY * CellPx;
			const float X1 = FMath::Min(X0 + CellPx, OX + WorldSize.X * Sc), Y1 = FMath::Min(Y0 + CellPx, OY + WorldSize.Y * Sc);
			Quad(X0, Y0, X1, Y1, Col);
		}
	if (Tris.Num())
	{
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		C->DrawItem(Item);
	}

	// Labels and Memory Crystals.
	const float Px2 = Kit->FontPx(2.f), Px3 = Kit->FontPx(3.f);
	for (const FRegion& R : Regions)
	{
		if (!Revealed(R)) continue;
		for (const FIntPoint& Cr : R.Crystals)
		{
			const float CXp = OX + (R.Offset.X + Cr.X + 0.5f) * Sc, CYp = OY + (R.Offset.Y + Cr.Y + 0.5f) * Sc;
			if (!Inside(CXp, CYp, -6.f * S)) continue;
			const float Pulse = 1.f + 0.15f * FMath::Sin(Now * 3.f);
			Kit->Diamond(CXp, CYp, 11.f * S * Pulse, Fade(FLinearColor(0.02f, 0.08f, 0.14f, 0.85f)));
			Kit->Diamond(CXp, CYp, 8.f * S * Pulse, Fade(FLinearColor(0.4f, 0.92f, 1.f, 1.f)));
			Kit->Diamond(CXp, CYp - 2.f * S, 3.f * S, Fade(FLinearColor::White));
		}
		float LX = OX + (R.Offset.X + R.Tiles.Width * 0.5f) * Sc, LY = OY + R.Offset.Y * Sc - 34.f * S;
		// Zoomed in, the label rides along the top of the view while its region is on screen.
		const float RX0 = OX + R.Offset.X * Sc, RX1 = RX0 + R.Tiles.Width * Sc, RY0 = OY + R.Offset.Y * Sc, RY1 = RY0 + R.Tiles.Height * Sc;
		if (RX1 < CX0 || RX0 > CX1 || RY1 < CY0 || RY0 > CY1) continue;
		LX = FMath::Clamp(LX, FMath::Max(RX0, CX0) + 120.f * S, FMath::Min(RX1, CX1) - 120.f * S);
		LY = FMath::Clamp(LY, CY0 + 70.f * S, CY1 - 110.f * S);
		const float LW = Kit->TextWidth(R.Label, Px2) + 32.f * S;
		Kit->Glass(LX - LW * 0.5f, LY, LW, 28.f * S, Appear, 0.3f, 8.f * S);
		Kit->TextCentered(R.Label, LX, LY + 14.f * S - 4.f * Px2, Px2, Fade(UCMUIKit::TextColor));
	}

	// The hero.
	FString Here;
	if (HereR)
	{
		{
			Here = HereR->Label;
			const float HX = OX + HeroT.X * Sc, HY = OY + HeroT.Y * Sc;
			FVector2D F(Hero->GetFacing().X, Hero->GetFacing().Y);
			F = F.IsNearlyZero() ? FVector2D(0, 1) : F.GetSafeNormal();
			const FVector2D Side(-F.Y, F.X), P(HX, HY);
			const float Ring = FMath::Frac(Now * 0.8f);
			FLinearColor RingCol = UCMUIKit::GoldText; RingCol.A = (1.f - Ring) * 0.8f * Appear;
			const float RR = (8.f + 18.f * Ring) * S;
			Kit->RoundOutline(HX - RR, HY - RR, 2.f * RR, 2.f * RR, RR, RingCol, 2.f * S);
			const float A = 12.f * S;
			const FVector2D Sh(1.5f * S, 1.5f * S);
			Kit->Poly({ P + F * A * 1.3f + Sh, P - F * A * 0.7f + Side * A + Sh, P - F * A * 0.7f - Side * A + Sh }, Fade(FLinearColor(0, 0, 0, 0.7f)));
			Kit->Poly({ P + F * A * 1.3f, P - F * A * 0.7f + Side * A, P - F * A * 0.3f }, Fade(FLinearColor(1.f, 0.82f, 0.25f)));
			Kit->Poly({ P + F * A * 1.3f, P - F * A * 0.3f, P - F * A * 0.7f - Side * A }, Fade(FLinearColor(0.9f, 0.6f, 0.1f)));
		}
	}

	// Zoom level, top centre, with the keys.
	{
		static const TCHAR* ZoomNames[4] = { TEXT("AREA"), TEXT("REGION"), TEXT("HALF MAP"), TEXT("WORLD") };
		const FString ZT = FString::Printf(TEXT("%s   %s"), ZoomNames[MapZoom], (PC && Cast<const ACMPlayerController>(PC) && Cast<const ACMPlayerController>(PC)->IsUsingGamepad()) ? TEXT("LT / RT  zoom") : TEXT("W / S or wheel  zoom"));
		const float ZW = Kit->TextWidth(ZT, Px2) + 44.f * S;
		Kit->Glass(X + (W - ZW) * 0.5f, Y + 26.f * S, ZW, 50.f * S, Appear, 0.f, 10.f * S);
		Kit->TextCentered(ZT, X + W * 0.5f, Y + 51.f * S - 4.f * Px2, Px2, Fade(UCMUIKit::TextColor));
		for (int32 i = 0; i < 4; ++i)
		{
			const float DX = X + W * 0.5f + (i - 1.5f) * 18.f * S;
			Kit->Diamond(DX, Y + 90.f * S, (i == MapZoom ? 6.f : 4.f) * S, Fade(i == MapZoom ? UCMUIKit::GoldText : UCMUIKit::TextDim));
		}
	}

	// Title and legend.
	Kit->Glass(X + 28.f * S, Y + 26.f * S, 300.f * S, 50.f * S, Appear, 0.f, 10.f * S);
	Kit->Text(TEXT("WORLD MAP"), X + 50.f * S, Y + 51.f * S - 4.f * Px3, Px3, Fade(UCMUIKit::TextColor));
	if (!Here.IsEmpty())
	{
		const FString T = FString(TEXT("Now in ")) + Here;
		const float TW = Kit->TextWidth(T, Px2) + 44.f * S;
		Kit->Glass(X + W - 28.f * S - TW, Y + 26.f * S, TW, 50.f * S, Appear, 0.f, 10.f * S);
		Kit->Text(T, X + W - 6.f * S - TW, Y + 51.f * S - 4.f * Px2, Px2, Fade(UCMUIKit::GoldText));
	}
	const float LgY = Y + H - 72.f * S;
	Kit->Glass(X + 28.f * S, LgY, 420.f * S, 46.f * S, Appear, 0.f, 10.f * S);
	Kit->Diamond(X + 56.f * S, LgY + 23.f * S, 9.f * S, Fade(FLinearColor(0.4f, 0.92f, 1.f, 1.f)));
	Kit->Text(TEXT("Memory Crystal"), X + 76.f * S, LgY + 23.f * S - 4.f * Px2, Px2, Fade(UCMUIKit::TextColor));
	const FVector2D L(X + 316.f * S, LgY + 23.f * S);
	Kit->Poly({ L + FVector2D(0, -11.f * S), L + FVector2D(9.f * S, 8.f * S), L + FVector2D(-9.f * S, 8.f * S) }, Fade(FLinearColor(1.f, 0.82f, 0.25f)));
	Kit->Text(TEXT("You"), X + 336.f * S, LgY + 23.f * S - 4.f * Px2, Px2, Fade(UCMUIKit::TextColor));
	Kit->Text(TEXT("Clouds lift as you explore"), X + 28.f * S, LgY - 32.f * S, Px2, Fade(UCMUIKit::TextDim));
}

// =================================================================================================
// Files
// =================================================================================================

bool UCMMenu::SlotCard(int32 Slot, float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	const FName Id(*FString::Printf(TEXT("Slot%d"), Slot));
	Register(Id, X, Y, W, H);
	const float F = FocusAnim(Id);
	Kit->Glass(X, Y, W, H, Appear, F * 0.9f);
	const FCMSlotInfo& Info = Slots[Slot];
	const float Px4 = Kit->FontPx(4.f), Px3 = Kit->FontPx(3.f), Px2 = Kit->FontPx(2.f);
	Kit->Icon(TEXT("Crystal"), X + 26.f * S, Y + (H - 60.f * S) * 0.5f, 5.f * S, Appear * (Info.bUsed ? 1.f : 0.4f));
	Kit->Text(FString::Printf(TEXT("FILE %d"), Slot + 1), X + 104.f * S, Y + (H - 8.f * Px4) * 0.5f, Px4, Fade(Info.bUsed ? UCMUIKit::GoldText : UCMUIKit::TextDim));
	const float TX = X + 330.f * S;
	if (Info.bUsed)
	{
		Kit->Text(Info.AreaName, TX, Y + 26.f * S, Px3, Fade(UCMUIKit::TextColor));
		Kit->Text(FString::Printf(TEXT("LV %d      Time %s"), Info.Level, *MenuFormatPlayTime(Info.PlayTime)), TX, Y + 70.f * S, Px2, Fade(UCMUIKit::TextDim));
		Kit->Icon(TEXT("Coin"), X + W - 200.f * S, Y + 20.f * S, 3.f * S, Appear);
		Kit->Text(FString::FromInt(Info.Gold), X + W - 156.f * S, Y + 26.f * S, Px3, Fade(UCMUIKit::GoldText));
		Kit->TextRight(Info.SavedAt.ToString(TEXT("%Y-%m-%d  %H:%M")), X + W - 26.f * S, Y + 70.f * S, Px2, Fade(UCMUIKit::TextDim));
		const UCMGameInstance* GI = HUD->GetGameInstance<UCMGameInstance>();
		if (GI && GI->CurrentSlot == Slot && !IsTitle())
		{
			Kit->Text(TEXT("This journey"), TX, Y + H - 34.f * S, Px2, Fade(UCMUIKit::Accent));
		}
	}
	else
	{
		Kit->Text(TEXT("Empty"), TX, Y + (H - 8.f * Px3) * 0.5f, Px3, Fade(UCMUIKit::TextDim));
	}
	const bool bHit = !bBlockWidgets && Activated == Id;
	if (bHit) { Activated = NAME_None; }
	return bHit;
}

void UCMMenu::DrawFiles(float X, float Y, float W, float H, bool bSave)
{
	const float S = Kit->Scale();
	Kit->TextCentered(bSave ? TEXT("Choose a file for this journey.") : TEXT("Choose a file to load. Journeys are saved at a Memory Crystal."),
		X + W * 0.5f, Y, Kit->FontPx(2.f), Fade(UCMUIKit::TextDim));
	const float CH = FMath::Min(140.f * S, (H - 40.f * S - 2.f * 18.f * S) / 3.f);
	for (int32 I = 0; I < UCMGameInstance::NumSlots; ++I)
	{
		if (SlotCard(I, X, Y + 40.f * S + I * (CH + 18.f * S), W, CH)) { ActivateSlot(I, bSave); return; }
	}
}

void UCMMenu::ActivateSlot(int32 Slot, bool bSave)
{
	UCMGameInstance* GI = HUD->GetGameInstance<UCMGameInstance>();
	if (!GI) return;
	const int32 File = Slot + 1;
	if (bSave)
	{
		TWeakObjectPtr<UCMMenu> Self(this);
		auto DoSave = [Self, Slot, File]()
		{
			if (!Self.IsValid() || !Self->HUD.IsValid()) return;
			UCMGameInstance* G = Self->HUD->GetGameInstance<UCMGameInstance>();
			ACMGameMode* GM = Self->HUD->GetWorld()->GetAuthGameMode<ACMGameMode>();
			const APlayerController* PC = Self->HUD->GetOwningPlayerController();
			const ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
			const ACMArea* Area = GM ? GM->GetArea() : nullptr;
			const bool bOk = G && Hero && Area && G->SaveToSlot(Slot, Hero, Area->MapName, Area->DisplayName.ToString());
			Self->Close();
			if (GM)
			{
				GM->ShowMessage(bOk ? FText::Format(NSLOCTEXT("CM", "SavedTo", "Your journey is saved to File {0}."), File)
					: NSLOCTEXT("CM", "SaveFailed", "The crystal could not remember. (Save failed)"), 3.f);
			}
		};
		if (Slots[Slot].bUsed) { Ask(FString::Printf(TEXT("Overwrite File %d with this journey?"), File), [DoSave](bool bYes) { if (bYes) { DoSave(); } }); }
		else { DoSave(); }
		return;
	}
	if (!Slots[Slot].bUsed) return;
	if (IsTitle()) { GI->LoadFromSlot(Slot); return; }
	TWeakObjectPtr<UCMGameInstance> WeakGI(GI);
	Ask(FString::Printf(TEXT("Load File %d? Progress since your last save will be lost."), File), [WeakGI, Slot](bool bYes)
	{
		if (bYes && WeakGI.IsValid()) { WeakGI->LoadFromSlot(Slot); }
	});
}

void UCMMenu::DrawSavePicker()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float PW = 1040.f * S, PH = 720.f * S;
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	Kit->Icon(TEXT("Crystal"), PX + PW * 0.5f - 24.f * S, PY + 22.f * S, 4.f * S, Appear);
	Kit->TextCentered(TEXT("SAVE YOUR JOURNEY"), PX + PW * 0.5f, PY + 80.f * S, Kit->FontPx(4.f), Fade(UCMUIKit::TextColor));
	DrawFiles(PX + 40.f * S, PY + 140.f * S, PW - 80.f * S, PH - 250.f * S, true);
	if (Screen != ECMScreen::SavePicker) return;
	if (Button(TEXT("Cancel"), PX + PW * 0.5f - 150.f * S, PY + PH - 92.f * S, 300.f * S, 60.f * S, TEXT("Cancel"))) { Close(); return; }
	DrawHint(TEXT("Enter / (A)  Save here      Esc / (B)  Cancel"));
}

// =================================================================================================
// Shop
// =================================================================================================

void UCMMenu::DrawShop()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const APlayerController* PC = HUD->GetOwningPlayerController();
	ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	if (!Hero) { Close(); return; }
	const float PW = FMath::Min(1280.f * S, C->ClipX - 60.f), PH = FMath::Min(780.f * S, C->ClipY - 60.f);
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f + (1.f - Appear) * 30.f * S;
	Kit->Glass(PX, PY, PW, PH, Appear);
	const float Px2 = Kit->FontPx(2.f), Px3 = Kit->FontPx(3.f);
	Kit->Text(ShopTitle.ToString().ToUpper(), PX + 40.f * S, PY + 30.f * S, Kit->FontPx(4.f), Fade(UCMUIKit::TextColor));
	// Gold in the top right.
	Kit->Icon(TEXT("Coin"), PX + PW - 230.f * S, PY + 30.f * S, 3.f * S, Appear);
	Kit->TextRight(FString::Printf(TEXT("%d"), Hero->Gold), PX + PW - 40.f * S, PY + 34.f * S, Px3, Fade(UCMUIKit::GoldText));

	// Wares on the left, details on the right.
	const TArray<FName> Stock = CMItems::ShopStock(ShopKind);
	const float LX = PX + 40.f * S, LY = PY + 100.f * S, LW = PW * 0.55f - 60.f * S, RowH = (Stock.Num() > 4 ? 78.f : 96.f) * S, RowG = (Stock.Num() > 4 ? 9.f : 12.f) * S;
	FName FocusedId;
	for (int32 I = 0; I < Stock.Num(); ++I)
	{
		const FName ItemId = Stock[I];
		const bool bPotion = ItemId == TEXT("Potion");
		const bool bHerb = ItemId == TEXT("Herb");
		const bool bLantern = ItemId == TEXT("Lantern");
		const bool bArrows = ItemId == TEXT("Arrows");
		const bool bBone = ItemId == TEXT("Bone");
		const bool bFood = ItemId == TEXT("PuppyFood");
		const bool bConsumable = bPotion || bHerb || bArrows || bBone || bFood;
		const FCMItemDef* Def = (bConsumable || bLantern) ? nullptr : CMItems::Find(ItemId);
		if (!bConsumable && !bLantern && !Def) continue;
		const FName Id(*FString::Printf(TEXT("Ware%d"), I));
		const float RY = LY + I * (RowH + RowG);
		Register(Id, LX, RY, LW, RowH);
		const float F = FocusAnim(Id);
		Kit->Glass(LX, RY, LW, RowH, Appear * 0.9f, F * 0.8f, 10.f * S);
		if (IsFocused(Id)) { FocusedId = ItemId; }
		const int32 Price = bPotion ? CMItems::PotionPrice : bHerb ? CMItems::HerbPrice : bArrows ? CMItems::ArrowBundlePrice : bBone ? CMItems::BonePrice : bFood ? CMItems::PuppyFoodPrice : bLantern ? 0 : Def->Price;
		const bool bOwned = bLantern ? Hero->HasLantern() : (!bConsumable && Hero->HasItem(ItemId));
		const bool bOut = bLantern && !Hero->HasLantern();
		const bool bFull = (bPotion && Hero->Potions >= ACMHero::MaxPotions) || (bHerb && Hero->Herbs >= ACMHero::MaxHerbs) || (bArrows && Hero->Arrows >= ACMHero::MaxArrows)
			|| (bBone && Hero->Bones >= ACMHero::MaxBones) || (bFood && Hero->PuppyFood >= ACMHero::MaxPuppyFood);
		const bool bAfford = Hero->Gold >= Price;
		const float Dim = bOut ? 0.5f : 1.f;
		const FName Icon = bArrows ? FName(TEXT("Bow")) : bConsumable || bLantern ? ItemId : Def->Icon;
		Kit->Icon(Icon, LX + 16.f * S, RY + (RowH - 60.f * S) * 0.5f, 5.f * S, Appear * Dim);
		const FString Name = bPotion ? FString(TEXT("Potion")) : bHerb ? FString(TEXT("Blue Herb")) : bArrows ? FString(TEXT("Arrows (10)")) : bBone ? FString(TEXT("Bone")) : bFood ? FString(TEXT("Puppy Food")) : bLantern ? FString(TEXT("Lantern")) : Def->Name.ToString();
		const FString Sub = bPotion ? FString(TEXT("Restores half your HP")) : bHerb ? FString(TEXT("Restores 40% of your MP")) : bArrows ? FString(TEXT("A bundle of wooden arrows"))
			: bBone ? FString::Printf(TEXT("A treat for a trick (%d / %d)"), Hero->Bones, ACMHero::MaxBones) : bFood ? FString::Printf(TEXT("A meal for your puppy (%d / %d)"), Hero->PuppyFood, ACMHero::MaxPuppyFood)
			: bLantern ? FString(TEXT("Lights your way after dark")) : CMItems::StatLine(*Def);
		Kit->Text(Name, LX + 96.f * S, RY + 18.f * S, Px3, Fade(UCMUIKit::TextColor * FLinearColor(Dim, Dim, Dim, 1.f)));
		Kit->Text(Sub, LX + 96.f * S, RY + 56.f * S, Px2, Fade(UCMUIKit::TextDim * FLinearColor(Dim, Dim, Dim, 1.f)));
		const FString PriceText = bOwned ? FString(bLantern ? TEXT("Yours") : TEXT("Owned")) : bOut ? FString(TEXT("Out of stock"))
			: (bFull ? FString(TEXT("Bag full")) : FString::Printf(TEXT("%d G"), Price));
		const FLinearColor PriceCol = bOut ? UCMUIKit::TextDim : (bOwned || bFull) ? UCMUIKit::Accent : (bAfford ? UCMUIKit::GoldText : FLinearColor(0.95f, 0.45f, 0.45f, 1.f));
		Kit->TextRight(PriceText, LX + LW - 24.f * S, RY + (RowH - 8.f * Px3) * 0.5f, Px3, Fade(PriceCol));
		if (!bBlockWidgets && Activated == Id)
		{
			Activated = NAME_None;
			if (bLantern)
			{
				PlayUI(TEXT("UIError"));
				if (Hero->HasLantern()) { ShopNote = TEXT("\"Take good care of it!\""); }
				else
				{
					if (Hero->LanternStage == 0) { Hero->LanternStage = 1; }
					if (Hero->TryLanternTurnIn())
					{
						PlayUI(TEXT("UIConfirm"));
						ShopNote = TEXT("\"Fifteen Crystal Shards! *tink* *tink* ... There! A crystal lantern, just for you.\"");
					}
					else ShopNote = FString::Printf(TEXT("\"Sold out! Bring me %d Crystal Shards from the meadow crystals and I'll make you one.\" (%d / %d)"),
						ACMHero::ShardsForLantern, Hero->Shards, ACMHero::ShardsForLantern);
				}
				ShopNoteTime = Now;
				continue;
			}
			if (bOwned || bFull || !bAfford) { PlayUI(TEXT("UIError")); }
			if (bOwned) { ShopNote = TEXT("You already have that."); }
			else if (bFull) { ShopNote = bArrows ? TEXT("Your quiver is full.") : (bBone || bFood) ? TEXT("Your puppy's bag is full.") : bHerb ? TEXT("You can't carry more herbs.") : TEXT("You can't carry more potions."); }
			else if (!bAfford) { ShopNote = FString::Printf(TEXT("You need %d more gold."), Price - Hero->Gold); }
			else
			{
				Hero->AddGold(-Price);
				PlayUI(TEXT("Buy"));
				if (bPotion) { Hero->Potions = FMath::Min(ACMHero::MaxPotions, Hero->Potions + 1); ShopNote = TEXT("Bought a potion."); }
				else if (bHerb) { Hero->Herbs = FMath::Min(ACMHero::MaxHerbs, Hero->Herbs + 1); ShopNote = TEXT("Bought a Blue Herb."); }
				else if (bBone) { Hero->Bones = FMath::Min(ACMHero::MaxBones, Hero->Bones + 1); ShopNote = TEXT("Bought a bone."); }
				else if (bFood) { Hero->PuppyFood = FMath::Min(ACMHero::MaxPuppyFood, Hero->PuppyFood + 1); ShopNote = TEXT("Bought puppy food."); }
				else if (bArrows) { const int32 Got = Hero->AddArrows(CMItems::ArrowBundle); ShopNote = FString::Printf(TEXT("Bought arrows: +%d (%d / %d)."), Got, Hero->Arrows, ACMHero::MaxArrows); }
				else
				{
					// Wear it if it is better than (or fills) its slot.
					const FCMItemDef* Worn = CMItems::Find(Hero->GetEquipped(Def->Slot));
					const bool bBetter = !Worn || (Def->Attack + Def->Defense + Def->BlockPct * 10.f) > (Worn->Attack + Worn->Defense + Worn->BlockPct * 10.f);
					Hero->AddItem(ItemId, bBetter);
					ShopNote = FString::Printf(TEXT("Bought the %s%s"), *Def->Name.ToString(), bBetter ? TEXT(" and put it on!") : TEXT(". It's in your bag."));
				}
			}
			ShopNoteTime = Now;
		}
	}

	// Details: the focused ware's description and how it compares with what you wear.
	const float DX = PX + PW * 0.55f, DW = PW * 0.45f - 40.f * S, DY = LY, DH = PH - 290.f * S;
	Kit->Glass(DX, DY, DW, DH, Appear * 0.85f, 0.f, 10.f * S);
	if (FocusedId.IsNone() && Stock.Num()) { FocusedId = Stock[0]; }
	float TY = DY + 24.f * S;
	if (FocusedId == TEXT("Bone") || FocusedId == TEXT("PuppyFood"))
	{
		const bool bB = FocusedId == TEXT("Bone");
		Kit->Text(bB ? TEXT("Bone") : TEXT("Puppy Food"), DX + 24.f * S, TY, Px3, Fade(UCMUIKit::TextColor)); TY += 48.f * S;
		const TCHAR* Desc = bB ? TEXT("A meaty bone. Give it to your puppy from its wheel and it shows you a trick for it, then chews it happily.")
			: TEXT("A tin of puppy food. Feed your puppy from its wheel; it stays well fed for a few minutes.");
		for (const FString& L : Kit->Wrap(Desc, Px2, DW - 48.f * S)) { Kit->Text(L, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim)); TY += 28.f * S; }
		TY += 16.f * S;
		Kit->Text(FString::Printf(TEXT("Carrying %d / %d"), bB ? Hero->Bones : Hero->PuppyFood, bB ? ACMHero::MaxBones : ACMHero::MaxPuppyFood), DX + 24.f * S, TY, Px2, Fade(UCMUIKit::Accent));
	}
	else if (FocusedId == TEXT("Herb") || FocusedId == TEXT("Lantern"))
	{
		const bool bH = FocusedId == TEXT("Herb");
		Kit->Text(bH ? TEXT("Blue Herb") : TEXT("Lantern"), DX + 24.f * S, TY, Px3, Fade(UCMUIKit::TextColor)); TY += 48.f * S;
		const TCHAR* Desc = bH ? TEXT("A cool blue leaf from the riverbanks. Chew it to restore 40% of your MP.")
			: TEXT("A crystal lantern that hangs on your belt and lights itself when the sun goes down.");
		for (const FString& L : Kit->Wrap(Desc, Px2, DW - 48.f * S))
		{
			Kit->Text(L, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim)); TY += 28.f * S;
		}
		TY += 16.f * S;
		const FString Info = bH ? FString::Printf(TEXT("Carrying %d / %d"), Hero->Herbs, ACMHero::MaxHerbs)
			: Hero->HasLantern() ? FString(TEXT("You have it."))
			: Hero->LanternStage == 0 ? FString(TEXT("Out of stock")) // v0.7.1: the shards come up only once you try to buy it
			: FString::Printf(TEXT("Crystal Shards: %d / %d"), Hero->Shards, ACMHero::ShardsForLantern);
		Kit->Text(Info, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::Accent));
	}
	else if (FocusedId == TEXT("Arrows"))
	{
		Kit->Text(TEXT("Arrows (10)"), DX + 24.f * S, TY, Px3, Fade(UCMUIKit::TextColor)); TY += 48.f * S;
		for (const FString& L : Kit->Wrap(TEXT("Ten wooden arrows with iron tips. Arrows that miss can be picked up again for a while."), Px2, DW - 48.f * S))
		{
			Kit->Text(L, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim)); TY += 28.f * S;
		}
		TY += 16.f * S;
		Kit->Text(FString::Printf(TEXT("Quiver %d / %d"), Hero->Arrows, ACMHero::MaxArrows), DX + 24.f * S, TY, Px2, Fade(UCMUIKit::Accent));
	}
	else if (FocusedId == TEXT("Potion"))
	{
		Kit->Text(TEXT("Potion"), DX + 24.f * S, TY, Px3, Fade(UCMUIKit::TextColor)); TY += 48.f * S;
		for (const FString& L : Kit->Wrap(TEXT("A red tonic brewed from meadow herbs. Drink it to restore half your HP."), Px2, DW - 48.f * S))
		{
			Kit->Text(L, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim)); TY += 28.f * S;
		}
		TY += 16.f * S;
		Kit->Text(FString::Printf(TEXT("Carrying %d / %d"), Hero->Potions, ACMHero::MaxPotions), DX + 24.f * S, TY, Px2, Fade(UCMUIKit::Accent));
	}
	else if (const FCMItemDef* Def = CMItems::Find(FocusedId))
	{
		Kit->Text(Def->Name.ToString(), DX + 24.f * S, TY, Px3, Fade(UCMUIKit::TextColor)); TY += 48.f * S;
		for (const FString& L : Kit->Wrap(Def->Description.ToString(), Px2, DW - 48.f * S))
		{
			Kit->Text(L, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim)); TY += 28.f * S;
		}
		TY += 20.f * S;
		const FCMItemDef* Worn = CMItems::Find(Hero->GetEquipped(Def->Slot));
		Kit->Text(FString::Printf(TEXT("Now: %s"), Worn ? *Worn->Name.ToString() : TEXT("nothing")), DX + 24.f * S, TY, Px2, Fade(UCMUIKit::Accent));
		TY += 40.f * S;
		auto CompareRow = [&](const TCHAR* Label, int32 Cur, int32 New, const TCHAR* Suffix)
		{
			const int32 D = New - Cur;
			Kit->Text(Label, DX + 24.f * S, TY, Px2, Fade(UCMUIKit::TextDim));
			const FString V = FString::Printf(TEXT("%d%s  >  %d%s"), Cur, Suffix, New, Suffix);
			Kit->Text(V, DX + DW * 0.42f, TY, Px2, Fade(UCMUIKit::TextColor));
			const FLinearColor DC = D > 0 ? FLinearColor(0.5f, 1.f, 0.55f, 1.f) : (D < 0 ? FLinearColor(1.f, 0.5f, 0.5f, 1.f) : UCMUIKit::TextDim);
			Kit->TextRight(D > 0 ? FString::Printf(TEXT("+%d"), D) : FString::FromInt(D), DX + DW - 24.f * S, TY, Px2, Fade(DC));
			TY += 36.f * S;
		};
		const int32 BaseAtk = FMath::RoundToInt(Hero->Attack);
		if (Def->Slot == ECMEquipSlot::Weapon)
		{
			CompareRow(TEXT("Attack"), BaseAtk + (Worn ? Worn->Attack : 0), BaseAtk + Def->Attack, TEXT(""));
			CompareRow(TEXT("Reach"), FMath::RoundToInt((Worn ? Worn->ReachScale : 1.f) * 100.f), FMath::RoundToInt(Def->ReachScale * 100.f), TEXT("%"));
		}
		else
		{
			const int32 Def0 = Hero->GetDefense();
			CompareRow(TEXT("Defense"), Def0, Def0 - (Worn ? Worn->Defense : 0) + Def->Defense, TEXT(""));
			if (Def->Slot == ECMEquipSlot::Shield)
			{
				CompareRow(TEXT("Block"), FMath::RoundToInt((Worn ? Worn->BlockPct : 0.f) * 100.f), FMath::RoundToInt(Def->BlockPct * 100.f), TEXT("%"));
			}
		}
	}
	// A short note after buying (or failing to).
	if (!ShopNote.IsEmpty() && Now - ShopNoteTime < 3.f)
	{
		const float A = FMath::Clamp((3.f - (Now - ShopNoteTime)) / 0.5f, 0.f, 1.f);
		Kit->TextCentered(ShopNote, DX + DW * 0.5f, DY + DH + 18.f * S, Px2, FLinearColor(UCMUIKit::GoldText.R, UCMUIKit::GoldText.G, UCMUIKit::GoldText.B, A * Appear));
	}
	if (Button(TEXT("ShopLeave"), PX + PW - 300.f * S, PY + PH - 92.f * S, 260.f * S, 60.f * S, TEXT("Leave"))) { Close(); return; }
}

// =================================================================================================
// Options
// =================================================================================================

namespace
{
	const TCHAR* OptSectionNames[UCMMenu::OptSectionCount] = {
		TEXT("Game"), TEXT("Display"), TEXT("Graphics"), TEXT("Audio"), TEXT("Controls"), TEXT("Accessibility"), TEXT("Save / Load"), TEXT("System"), TEXT("Dev") };
	FName OptSecId(int32 I) { return FName(*FString::Printf(TEXT("OptSec%d"), I)); }
	const int32 FrameCaps[] = { 0, 30, 60, 90, 120, 144, 165, 240 };
	const int32 RenderScales[] = { 50, 60, 67, 75, 85, 100 };

	/**
	 * About / Credits. Matt: put what you want shown about you in CreditsAuthor, and fill in the
	 * store links when the pages exist (an empty link shows as "coming soon" and can't be picked).
	 */
	const TCHAR* CreditsAuthor = TEXT("A game by Matt LaBombard \"Big Buck\"");
	/** Contact email for the credits; shown once it is filled in. */
	const TCHAR* CreditsEmail = TEXT("");
	struct FCreditLink { const TCHAR* Id; const TCHAR* Label; const TCHAR* Url; };
	const FCreditLink CreditLinks[] = {
		{ TEXT("CredGitHub"), TEXT("GitHub"), TEXT("https://github.com/labombardmaine-ops/crystal-memoria") },
		{ TEXT("CredClaude"), TEXT("Made with Claude"), TEXT("https://claude.ai") },
		{ TEXT("CredSteam"), TEXT("Steam"), TEXT("") },
		{ TEXT("CredPatreon"), TEXT("Patreon"), TEXT("") },
		{ TEXT("CredItch"), TEXT("itch.io"), TEXT("") },
	};
}

static TAutoConsoleVariable<int32> CVarDevMenu(TEXT("cm.DevMenu"), 1, TEXT("1: Options shows the Dev submenu (development builds only; Shipping never has it). 0: hidden."));

int32 UCMMenu::NumOptSections()
{
#if UE_BUILD_SHIPPING
	return SecDev;
#else
	return CVarDevMenu.GetValueOnGameThread() != 0 ? OptSectionCount : SecDev;
#endif
}

void UCMMenu::DevScreenshot()
{
	Close();
	bShotHide = true; // the HUD (bars, minimap, prompts) stays off until the picture is taken
	// The HUD (which runs the blur's fade) is off meanwhile, so clear the menu blur now.
	Blur = 0.f;
	if (BlurMID) { BlurMID->SetScalarParameterValue(TEXT("Amount"), 0.f); }
	if (BlurVolume) { BlurVolume->bEnabled = false; }
	TWeakObjectPtr<UCMMenu> Self(this);
	// A moment later, once the menu and its blur are gone.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float) -> bool
	{
		UCMMenu* M = Self.Get();
		APlayerController* PC = M && M->HUD.IsValid() ? M->HUD->GetOwningPlayerController() : nullptr;
		if (PC) { PC->ConsoleCommand(TEXT("HighResShot 1")); }
		// Then the HUD comes back and says where the picture went.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Self](float) -> bool
		{
			UCMMenu* M2 = Self.Get();
			if (!M2) return false;
			M2->bShotHide = false;
			APlayerController* PC2 = M2->HUD.IsValid() ? M2->HUD->GetOwningPlayerController() : nullptr;
			if (ACMGameMode* GM = PC2 ? PC2->GetWorld()->GetAuthGameMode<ACMGameMode>() : nullptr)
			{
				GM->ShowMessage(FText::FromString(TEXT("Screenshot saved in Saved/Screenshots")), 2.f);
			}
			return false;
		}), 0.4f);
		return false;
	}), 0.5f);
}

void UCMMenu::DevTeleport(int32 RegionIndex)
{
	if (!bWorldLoaded) { LoadWorld(); }
	if (!Regions.IsValidIndex(RegionIndex) || !HUD.IsValid()) return;
	const FRegion& R = Regions[RegionIndex];
	ACMGameMode* GM = HUD->GetWorld()->GetAuthGameMode<ACMGameMode>();
	APlayerController* PC = HUD->GetOwningPlayerController();
	ACMHero* Hr = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	if (!GM || !Hr) return;
	// Its Memory Crystal (two tiles south of it), or the middle of the region.
	const FIntPoint Tile = R.Crystals.Num() ? R.Crystals[0] + FIntPoint(0, 2) : FIntPoint(R.Tiles.Width / 2, R.Tiles.Height / 2);
	const ACMArea* Target = nullptr;
	for (const ACMArea* A : GM->GetAreas()) { if (A && A->MapName == R.Map.ToString()) { Target = A; break; } }
	Close();
	if (Target)
	{
		// Open world: every region is loaded, so just move there.
		Hr->SetActorLocation(Target->TileToWorld(Tile) + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Mv = Hr->GetCharacterMovement()) { Mv->Velocity = FVector::ZeroVector; }
		GM->ShowMessage(FText::FromString(FString::Printf(TEXT("Teleported to %s"), *R.Label)), 2.f);
		UE_LOG(LogCrystal, Log, TEXT("Dev: teleport to %s tile %d,%d"), *R.Map.ToString(), Tile.X, Tile.Y);
	}
	else
	{
		GM->TravelToArea(R.Map); // one area per level: load it
	}
}

void UCMMenu::SetOptSection(int32 Section)
{
	OptSection = FMath::Clamp(Section, 0, NumOptSections() - 1);
	Popup = FPopup();
	OptFirstRow = 0;
	bShowControls = false;
	bShowCredits = false;
}

void UCMMenu::StartUpdateCheck()
{
	if (!Updater) { Updater = MakeShared<FCMUpdateCheck>(); }
	Updater->Start(GetDefault<UGeneralProjectSettings>()->ProjectVersion);
	UpdateView = EUpdateView::Panel;
	Focus = NAME_None;
}

UCMMenu::FGfxState UCMMenu::TakeGfxState() const
{
	FGfxState St;
	const UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings();
	const UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr;
	if (GUS)
	{
		St.Q = GUS->ScalabilityQuality;
		St.bVSync = GUS->IsVSyncEnabled();
		St.FrameCap = GUS->GetFrameRateLimit();
		St.Mode = PendingWindowMode >= 0 ? PendingWindowMode : (int32)GUS->GetFullscreenMode();
		St.Res = PendingResolution.X > 0 ? PendingResolution : GUS->GetScreenResolution();
	}
	if (GI)
	{
		St.bRT = GI->bRayTracing; St.bVSM = GI->bVirtualShadows; St.bDOF = GI->bDepthOfField; St.bMBlur = GI->bMotionBlur;
		St.AA = GI->AAMethod; St.Vox = GI->VoxelMaterialQuality; St.Bright = GI->Brightness;
	}
	return St;
}

void UCMMenu::SetGfxState(const FGfxState& St, bool bApply)
{
	UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings();
	UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr;
	if (!GUS || !GI) return;
	const int32 CurMode = (int32)GUS->GetFullscreenMode();
	const FIntPoint CurRes = GUS->GetScreenResolution();
	GUS->ScalabilityQuality = St.Q;
	GUS->SetVSyncEnabled(St.bVSync);
	GUS->SetFrameRateLimit(St.FrameCap);
	GI->bRayTracing = St.bRT; GI->bVirtualShadows = St.bVSM; GI->bDepthOfField = St.bDOF; GI->bMotionBlur = St.bMBlur;
	GI->AAMethod = St.AA; GI->VoxelMaterialQuality = St.Vox; GI->Brightness = St.Bright;
	PendingWindowMode = -1;
	PendingResolution = FIntPoint(0, 0);
	if (!bApply) return;
	if (St.Mode != CurMode) { PendingWindowMode = St.Mode; }
	if (St.Res != CurRes) { PendingResolution = St.Res; }
	bGraphicsPending = true;
	QueueDisplayApply();
	GI->ApplyGraphics();
	GI->SaveSettings();
	if (APlayerController* PC = HUD->GetOwningPlayerController()) { if (ACMHero* Hr = Cast<ACMHero>(PC->GetPawn())) { Hr->ApplyDepthOfField(); } }
}

void UCMMenu::ApplyGfx()
{
	UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr;
	if (!GI || !bGfxDirty) return;
	const FGfxState Before = GfxBefore;
	bGfxDirty = false;
	bGraphicsPending = true;
	QueueDisplayApply(); // window mode, resolution and the GameUserSettings groups, next tick
	GI->ApplyGraphics();
	GI->SaveSettings();
	if (APlayerController* PC = HUD->GetOwningPlayerController()) { if (ACMHero* Hr = Cast<ACMHero>(PC->GetPawn())) { Hr->ApplyDepthOfField(); } }
	UE_LOG(LogCrystal, Log, TEXT("Options: display and graphics applied, asking to keep them"));
	TWeakObjectPtr<UCMMenu> Self(this);
	AskTimed(TEXT("Keep these settings?"), 15.f, TEXT("Keep"), TEXT("Revert"), [Self, Before](bool bKeep)
	{
		if (!bKeep && Self.IsValid())
		{
			Self->SetGfxState(Before, true);
			UE_LOG(LogCrystal, Log, TEXT("Options: display and graphics reverted"));
		}
	});
}

void UCMMenu::DiscardGfx()
{
	if (!bGfxDirty) return;
	bGfxDirty = false;
	SetGfxState(GfxBefore, false);
	if (UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr) { GI->SaveSettings(); } // in case another page saved meanwhile
}

bool UCMMenu::GfxLeaveGuard(TFunction<void()> Then)
{
	if (!bGfxDirty) return false;
	Ask(TEXT("Discard the display and graphics changes you haven't applied?"), [this, Then](bool bYes)
	{
		if (!bYes) return;
		DiscardGfx();
		if (Then) { Then(); }
	});
	return true;
}

void UCMMenu::AskTimed(const FString& Text, float Seconds, const FString& YesLabel, const FString& NoLabel, TFunction<void(bool)> OnResult)
{
	Ask(Text, MoveTemp(OnResult));
	Confirm.Deadline = Now + Seconds;
	Confirm.YesLabel = YesLabel;
	Confirm.NoLabel = NoLabel;
	Focus = TEXT("ConfirmYes");
	SoundFocus = Focus;
}

void UCMMenu::PopupPick(int32 Index)
{
	if (!Popup.bOpen) return;
	TFunction<void(int32)> Set = Popup.Set;
	const FName Row = Popup.Row;
	Popup = FPopup();
	if (Set && Index >= 0) { Set(Index); PlayUI(TEXT("UIConfirm")); }
	else { PlayUI(TEXT("UIBack")); }
	Focus = Row;
}

void UCMMenu::DrawPopup()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const int32 N = Popup.Names.Num();
	if (N == 0) { Popup = FPopup(); return; }
	Popup.Hi = FMath::Clamp(Popup.Hi, 0, N - 1);
	const float IH = 46.f * S, Pad = 10.f * S;
	const int32 Vis = FMath::Min(N, 9);
	if (Popup.Hi < Popup.First) { Popup.First = Popup.Hi; }
	if (Popup.Hi >= Popup.First + Vis) { Popup.First = Popup.Hi - Vis + 1; }
	Popup.First = FMath::Clamp(Popup.First, 0, N - Vis);
	const float Px = Kit->FontPx(3.f);
	float LW = 0.f;
	for (const FString& Nm : Popup.Names) { LW = FMath::Max(LW, Kit->TextWidth(Nm, Px)); }
	const FBox2D& A = Popup.Anchor;
	const float PW = FMath::Min(LW + 90.f * S, A.GetSize().X * 0.6f + 60.f * S);
	const float PH = Vis * IH + 2.f * Pad;
	const float PX = A.Max.X - PW - 20.f * S;
	float PY = A.Max.Y + 4.f * S;
	if (PY + PH > C->ClipY - 20.f * S) { PY = FMath::Max(20.f * S, A.Min.Y - PH - 4.f * S); } // no room below: open upwards
	Kit->RoundRect(PX, PY, PW, PH, 12.f * S, FLinearColor(0.04f, 0.09f, 0.15f, 0.96f), FLinearColor(0.02f, 0.05f, 0.09f, 0.97f));
	Kit->Glass(PX, PY, PW, PH, 1.f, 0.3f, 12.f * S);
	Popup.Rects.Reset();
	for (int32 I = 0; I < Vis; ++I)
	{
		const int32 K = Popup.First + I;
		const FBox2D R(FVector2D(PX + Pad, PY + Pad + I * IH), FVector2D(PX + PW - Pad, PY + Pad + (I + 1) * IH));
		Popup.Rects.Add(R);
		if (bHoverArmed && R.IsInside(Mouse)) { Popup.Hi = K; }
		const bool bHi = K == Popup.Hi;
		if (bHi) { Kit->Glass(R.Min.X, R.Min.Y, R.GetSize().X, R.GetSize().Y, 1.f, 1.f, 10.f * S); }
		Kit->Text(Popup.Names[K], R.Min.X + 34.f * S, R.Min.Y + (IH - 8.f * Px) * 0.5f, Px, bHi ? FLinearColor::White : UCMUIKit::TextColor);
		if (bHi)
		{
			FLinearColor Cc = UCMUIKit::Accent;
			Kit->Diamond(R.Min.X + 16.f * S, R.Min.Y + IH * 0.5f, 6.f * S, Cc);
		}
	}
	FLinearColor More = UCMUIKit::Accent; More.A = 0.8f;
	if (Popup.First > 0) { Kit->Diamond(PX + PW * 0.5f, PY + 4.f * S, 5.f * S, More); }
	if (Popup.First + Vis < N) { Kit->Diamond(PX + PW * 0.5f, PY + PH - 4.f * S, 5.f * S, More); }
}

void UCMMenu::DrawOptions(float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	UCMGameInstance* GI = HUD->GetGameInstance<UCMGameInstance>();
	UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings();
	if (!GI || !GUS) return;
	const bool bTitleOpts = Screen == ECMScreen::TitleOptions;
	const float Px = Kit->FontPx(3.f);

	// --- Left: the submenus. Moving onto one with the keys or the pad opens it; a click or Confirm
	// opens it and steps into its panel. ---
	const float LW = FMath::Min(330.f * S, W * 0.27f), LG = 36.f * S, SecGap = 10.f * S;
	const float BackH = bTitleOpts ? 60.f * S : 0.f;
	const float SecH = FMath::Min(62.f * S, (H - (BackH > 0.f ? BackH + 24.f * S : 0.f) - SecGap * (float)(NumOptSections() - 1)) / (float)NumOptSections());
	DefaultFocus = OptSecId(OptSection);
	bool bJumpIn = false;
	if (OptSection >= NumOptSections()) { SetOptSection(0); }
	for (int32 I = 0; I < NumOptSections(); ++I)
	{
		const FName Id = OptSecId(I);
		const float BY = Y + I * (SecH + SecGap);
		Register(Id, X, BY, LW, SecH);
		const float F = FocusAnim(Id);
		const bool bSel = I == OptSection;
		Kit->Glass(X, BY, LW, SecH, Appear * (bSel ? 1.f : 0.75f), bSel ? 1.f : F * 0.6f, 12.f * S);
		Kit->Text(OptSectionNames[I], X + 28.f * S, BY + (SecH - 8.f * Px) * 0.5f, Px, Fade(bSel ? FLinearColor::White : FMath::Lerp(UCMUIKit::TextDim, UCMUIKit::TextColor, F)));
		if (bSel)
		{
			FLinearColor C = UCMUIKit::Accent; C.A = Appear;
			Kit->Diamond(X + LW - 24.f * S, BY + SecH * 0.5f, 6.f * S, C);
		}
		if (bBlockWidgets) continue;
		if (Activated == Id) { Activated = NAME_None; bJumpIn = true; if (OptSection != I) { SetOptSection(I); } }
		else if (Focus == Id && !bFocusByHover && OptSection != I) { SetOptSection(I); } // keys / pad, not the mouse passing over
	}
	if (bTitleOpts && Button(TEXT("Back"), X, Y + H - BackH, LW, BackH, TEXT("Back")))
	{
		auto Leave = [this]() { Open(ECMScreen::Title); Focus = MenuTitleItems[3]; };
		if (!GfxLeaveGuard(Leave)) { Leave(); }
		return;
	}
	Kit->Rect(X + LW + LG * 0.5f, Y, FMath::Max(1.f, 1.5f * S), H, Fade(FLinearColor(0.62f, 0.94f, 1.f, 0.25f)));

	// --- Right: the open submenu's panel. ---
	const float RX = X + LW + LG, RW = W - LW - LG;
	const int32 PanelStart = Items.Num();
	const float RG = 10.f * S;
	const float RH = FMath::Clamp((H - 60.f * S) / 9.85f - RG, 46.f * S, 66.f * S);
	struct FOptRow { FName Id; TFunction<void(float)> Draw; FString Hint; };
	TArray<FOptRow> Secs[OptSectionCount];
	auto Hero = [this]() -> ACMHero* { const APlayerController* PC = HUD->GetOwningPlayerController(); return PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr; };
	auto Save = [GI]() { GI->SaveSettings(); };
	// Display and Graphics: a change waits for Apply (the state before it is kept every frame until then).
	if (!bGfxDirty) { GfxBefore = TakeGfxState(); }
	auto Dirty = [this]() { bGfxDirty = true; };
	// An On / Off row.
	auto Toggle = [&](int32 Sec, FName Id, const TCHAR* Label, bool& Value, TFunction<void()> OnChange, const FString& Hint)
	{
		bool* V = &Value;
		Secs[Sec].Add({ Id, [&, Id, Label, V, OnChange](float RY) {
			if (OptionRow(Id, RX, RY, RW, RH, Label, *V ? TEXT("On") : TEXT("Off")) != 0) { *V = !*V; if (OnChange) { OnChange(); } }
		}, Hint });
	};
	// A row stepping through named choices (Get returns -1 for "Custom": none of them).
	auto Choice = [&](int32 Sec, FName Id, const TCHAR* Label, TArray<FString> Names, TFunction<int32()> Get, TFunction<void(int32)> Set, const FString& Hint)
	{
		Secs[Sec].Add({ Id, [&, Id, Label, Names, Get, Set](float RY) {
			const int32 N = Names.Num();
			const int32 Cur = Get();
			// Three or more choices: Confirm or a click opens the pop-up list (left / right still step).
			if (N >= 3 && !bBlockWidgets && !Popup.bOpen && Activated == Id)
			{
				Activated = NAME_None;
				Popup = FPopup();
				Popup.bOpen = true; Popup.Row = Id; Popup.Names = Names; Popup.Hi = FMath::Max(Cur, 0); Popup.Set = Set;
				Popup.Anchor = FBox2D(FVector2D(RX, RY), FVector2D(RX + RW, RY + RH));
				PlayUI(TEXT("UIOpen"));
			}
			if (const int32 D = OptionRow(Id, RX, RY, RW, RH, Label, Names.IsValidIndex(Cur) ? Names[Cur] : FString(TEXT("Custom"))))
			{
				Set(Cur < 0 ? (D > 0 ? 0 : N - 1) : (Cur + D + N) % N);
			}
		}, Hint });
	};
	auto SliderRow = [&](int32 Sec, FName Id, const TCHAR* Label, float& Value, TFunction<void()> OnChange, const FString& Hint)
	{
		float* V = &Value;
		Secs[Sec].Add({ Id, [&, Id, Label, V, OnChange](float RY) {
			const float NewV = Slider(Id, RX, RY, RW, RH, Label, *V);
			if (!FMath::IsNearlyEqual(NewV, *V)) { *V = NewV; if (OnChange) { OnChange(); } }
		}, Hint });
	};
	const TArray<FString> Quality = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
	auto QualityRow = [&](FName Id, const TCHAR* Label, TFunction<int32()> Get, TFunction<void(int32)> Set, const FString& Hint)
	{
		Choice(SecGraphics, Id, Label, Quality, Get, [Set, Dirty](int32 V) { Set(V); Dirty(); }, Hint);
	};

	// Game
	Choice(SecGame, TEXT("OptLockOn"), TEXT("Lock-on for arrows and fire"), { TEXT("Off"), TEXT("Auto"), TEXT("Hold L1 / Alt") },
		[GI]() { return FMath::Clamp(GI->LockOnMode, 0, 2); }, [GI, Save](int32 V) { GI->LockOnMode = V; Save(); },
		GI->LockOnMode == 2 ? TEXT("Shots lock on only while you hold {LB} or Left Alt.") : GI->LockOnMode == 1 ? TEXT("Arrows and fire aim at the nearest enemy ahead.") : TEXT("Arrows and fire fly straight where he faces."));
	Choice(SecGame, TEXT("OptHud"), TEXT("HUD display"), { TEXT("On"), TEXT("Off"), TEXT("Dynamic") },
		[GI]() { return FMath::Clamp(GI->HudMode, 0, 2); }, [GI, Save](int32 V) { GI->HudMode = V; Save(); },
		GI->HudMode == 2 ? TEXT("The HUD fades away when nothing is happening and comes back when it matters.") : GI->HudMode == 1 ? TEXT("No HUD in play. Prompts, messages and menus still show.") : TEXT("The HUD is always on screen."));
	Choice(SecGame, TEXT("OptTextSpeed"), TEXT("Text speed"), { TEXT("Slow"), TEXT("Normal"), TEXT("Fast"), TEXT("Instant") },
		[GI]() { return FMath::Clamp(GI->TextSpeed, 0, 3); }, [GI, Save](int32 V) { GI->TextSpeed = V; GI->ApplyGraphics(); Save(); },
		TEXT("How fast dialogue letters appear."));

	// Display
	{
		static const EWindowMode::Type Modes[3] = { EWindowMode::Fullscreen, EWindowMode::Windowed, EWindowMode::WindowedFullscreen };
		Choice(SecDisplay, TEXT("OptWindow"), TEXT("Window mode"), { TEXT("Fullscreen"), TEXT("Windowed"), TEXT("Borderless") },
			[this, GUS]() { const EWindowMode::Type Mode = PendingWindowMode >= 0 ? (EWindowMode::Type)PendingWindowMode : GUS->GetFullscreenMode(); return Mode == EWindowMode::Fullscreen ? 0 : Mode == EWindowMode::Windowed ? 1 : 2; },
			[this, Dirty](int32 V) { PendingWindowMode = (int32)Modes[V]; Dirty(); },
			TEXT("Borderless fills the screen and switches windows quickly."));
	}
	{
		// v0.8.0 (Matt): a fixed list of standard sizes (16:9, 16:10, 21:9, 32:9, 4:3) that fit the
		// desktop, plus the current size if it is something else.
		struct FRes { int32 W, H; const TCHAR* Aspect; };
		static const FRes Std[] = {
			{ 1280, 720, TEXT("16:9") }, { 1366, 768, TEXT("16:9") }, { 1600, 900, TEXT("16:9") }, { 1920, 1080, TEXT("16:9") }, { 2560, 1440, TEXT("16:9") }, { 3200, 1800, TEXT("16:9") }, { 3840, 2160, TEXT("16:9") },
			{ 1280, 800, TEXT("16:10") }, { 1440, 900, TEXT("16:10") }, { 1680, 1050, TEXT("16:10") }, { 1920, 1200, TEXT("16:10") }, { 2560, 1600, TEXT("16:10") },
			{ 2560, 1080, TEXT("21:9") }, { 3440, 1440, TEXT("21:9") }, { 3840, 1600, TEXT("21:9") }, { 5120, 2160, TEXT("21:9") },
			{ 3840, 1080, TEXT("32:9") }, { 5120, 1440, TEXT("32:9") },
			{ 1024, 768, TEXT("4:3") }, { 1280, 960, TEXT("4:3") }, { 1600, 1200, TEXT("4:3") },
		};
		const FIntPoint Desk = GUS->GetDesktopResolution();
		const FIntPoint CurRes = PendingResolution.X > 0 ? PendingResolution : GUS->GetScreenResolution();
		TArray<FIntPoint> List;
		TArray<FString> Names;
		for (const FRes& R : Std)
		{
			if (Desk.X > 0 && (R.W > Desk.X || R.H > Desk.Y)) continue;
			List.Add(FIntPoint(R.W, R.H));
			Names.Add(FString::Printf(TEXT("%d x %d  (%s)"), R.W, R.H, R.Aspect));
		}
		if (!List.Contains(CurRes) && CurRes.X > 0) { List.Add(CurRes); Names.Add(FString::Printf(TEXT("%d x %d"), CurRes.X, CurRes.Y)); }
		Resolutions = List;
		Choice(SecDisplay, TEXT("OptRes"), TEXT("Resolution"), Names,
			[this, GUS]() { return Resolutions.IndexOfByKey(PendingResolution.X > 0 ? PendingResolution : GUS->GetScreenResolution()); },
			[this, Dirty](int32 V) { if (Resolutions.IsValidIndex(V)) { PendingResolution = Resolutions[V]; Dirty(); } },
			TEXT("The size of the game window (or the screen mode in Fullscreen)."));
	}
	Choice(SecDisplay, TEXT("OptVSync"), TEXT("VSync"), { TEXT("Off"), TEXT("On") },
		[GUS]() { return GUS->IsVSyncEnabled() ? 1 : 0; }, [GUS, Dirty](int32 V) { GUS->SetVSyncEnabled(V == 1); Dirty(); },
		TEXT("Waits for the screen's refresh: no tearing, a little more input lag."));
	{
		TArray<FString> Names;
		for (const int32 C : FrameCaps) { Names.Add(C == 0 ? FString(TEXT("Unlimited")) : FString::FromInt(C)); }
		Choice(SecDisplay, TEXT("OptFpsCap"), TEXT("Frame rate limit"), Names,
			[GUS]() { const float L = GUS->GetFrameRateLimit(); int32 Best = 0; for (int32 I = 0; I < (int32)UE_ARRAY_COUNT(FrameCaps); ++I) { if (FMath::Abs(FrameCaps[I] - L) < FMath::Abs(FrameCaps[Best] - L)) { Best = I; } } return Best; },
			[GUS, Dirty](int32 V) { GUS->SetFrameRateLimit((float)FrameCaps[V]); Dirty(); },
			TEXT("A cap keeps the GPU cooler and quieter. Unlimited runs as fast as it can."));
	}
	{
		TArray<FString> Names;
		for (const int32 P : RenderScales) { Names.Add(FString::Printf(TEXT("%d%%"), P)); }
		Choice(SecDisplay, TEXT("OptResScale"), TEXT("Render resolution"), Names,
			[GUS]() { float N, Cur, Mn, Mx; GUS->GetResolutionScaleInformationEx(N, Cur, Mn, Mx); int32 Best = 0; for (int32 I = 0; I < (int32)UE_ARRAY_COUNT(RenderScales); ++I) { if (FMath::Abs(RenderScales[I] - Cur) < FMath::Abs(RenderScales[Best] - Cur)) { Best = I; } } return Best; },
			[GUS, Dirty](int32 V) { GUS->SetResolutionScaleValueEx((float)RenderScales[V]); Dirty(); },
			TEXT("Renders fewer pixels and upscales them (TSR). Lower is faster and softer."));
	}
	SliderRow(SecDisplay, TEXT("OptBright"), TEXT("Brightness"), GI->Brightness, [Dirty]() { Dirty(); },
		TEXT("50 is normal. Raise it if dark caves are hard to see."));
	Toggle(SecDisplay, TEXT("OptFps"), TEXT("Show FPS counter"), GI->bShowFps, Save, TEXT("Frames per second and frame time, in the top-right corner."));

	// Graphics
	Choice(SecGraphics, TEXT("OptPreset"), TEXT("Quality preset"), Quality,
		[GUS]()
		{
			// Every group at one level is that preset (the engine's own check also wants the preset's
			// render resolution, which the Display tab sets separately).
			const int32 L = GUS->GetShadowQuality();
			const bool bSame = GUS->GetViewDistanceQuality() == L && GUS->GetAntiAliasingQuality() == L && GUS->GetGlobalIlluminationQuality() == L
				&& GUS->GetReflectionQuality() == L && GUS->GetPostProcessingQuality() == L && GUS->GetTextureQuality() == L
				&& GUS->GetVisualEffectQuality() == L && GUS->GetFoliageQuality() == L && GUS->GetShadingQuality() == L;
			return bSame ? L : -1;
		},
		[GUS, Dirty](int32 V)
		{
			// Presets set every group below, but keep the chosen render resolution.
			float N, Cur, Mn, Mx; GUS->GetResolutionScaleInformationEx(N, Cur, Mn, Mx);
			GUS->SetOverallScalabilityLevel(V);
			GUS->SetResolutionScaleValueEx(Cur);
			Dirty();
		},
		TEXT("Sets everything below at once. Changing any one of them makes it Custom."));
	QualityRow(TEXT("OptGI"), TEXT("Global illumination"), [GUS]() { return GUS->GetGlobalIlluminationQuality(); }, [GUS](int32 V) { GUS->SetGlobalIlluminationQuality(V); },
		TEXT("Lumen bounce light. Low and Medium turn Lumen off: much faster, but flatter and darker indoors."));
	Toggle(SecGraphics, TEXT("OptRT"), TEXT("Hardware ray tracing"), GI->bRayTracing, [Dirty]() { Dirty(); },
		TEXT("Lumen uses the GPU's ray tracing cores. Off uses software Lumen and skips ray tracing work: often much faster."));
	QualityRow(TEXT("OptRefl"), TEXT("Reflections"), [GUS]() { return GUS->GetReflectionQuality(); }, [GUS](int32 V) { GUS->SetReflectionQuality(V); },
		TEXT("Water, crystal and floor reflections. Low and Medium use cheaper screen-space ones."));
	Choice(SecGraphics, TEXT("OptShadowType"), TEXT("Shadow type"), { TEXT("Classic"), TEXT("Virtual") },
		[GI]() { return GI->bVirtualShadows ? 1 : 0; }, [GI, Dirty](int32 V) { GI->bVirtualShadows = V == 1; Dirty(); },
		TEXT("Virtual shadow maps are crisp and detailed. Classic shadows are softer and much cheaper."));
	QualityRow(TEXT("OptShadow"), TEXT("Shadows"), [GUS]() { return GUS->GetShadowQuality(); }, [GUS](int32 V) { GUS->SetShadowQuality(V); },
		TEXT("Virtual shadow map detail and how far shadows reach."));
	QualityRow(TEXT("OptView"), TEXT("View distance"), [GUS]() { return GUS->GetViewDistanceQuality(); }, [GUS](int32 V) { GUS->SetViewDistanceQuality(V); },
		TEXT("How far away things keep their detail."));
	QualityRow(TEXT("OptFoliage"), TEXT("Foliage"), [GUS]() { return GUS->GetFoliageQuality(); }, [GUS](int32 V) { GUS->SetFoliageQuality(V); },
		TEXT("How much grass and small plant detail is drawn."));
	QualityRow(TEXT("OptTex"), TEXT("Textures"), [GUS]() { return GUS->GetTextureQuality(); }, [GUS](int32 V) { GUS->SetTextureQuality(V); },
		TEXT("Texture sharpness. Lower it if your GPU has little video memory."));
	QualityRow(TEXT("OptFx"), TEXT("Effects"), [GUS]() { return GUS->GetVisualEffectQuality(); }, [GUS](int32 V) { GUS->SetVisualEffectQuality(V); },
		TEXT("Particles, sparkles and spell effects."));
	QualityRow(TEXT("OptPost"), TEXT("Post-processing"), [GUS]() { return GUS->GetPostProcessingQuality(); }, [GUS](int32 V) { GUS->SetPostProcessingQuality(V); },
		TEXT("Bloom, depth of field and light shafts quality."));
	QualityRow(TEXT("OptAAQ"), TEXT("Anti-aliasing quality"), [GUS]() { return GUS->GetAntiAliasingQuality(); }, [GUS](int32 V) { GUS->SetAntiAliasingQuality(V); },
		TEXT("How hard the anti-aliasing works to smooth edges."));
	Choice(SecGraphics, TEXT("OptAA"), TEXT("Anti-aliasing method"), { TEXT("TSR"), TEXT("TAA"), TEXT("FXAA"), TEXT("Off") },
		[GI]() { return FMath::Clamp(GI->AAMethod, 0, 3); }, [GI, Dirty](int32 V) { GI->AAMethod = V; Dirty(); },
		TEXT("TSR is sharpest and upscales. FXAA is cheapest. Off shows jagged edges."));
	Choice(SecGraphics, TEXT("OptVoxMat"), TEXT("Voxel material detail"), { TEXT("Low"), TEXT("Medium"), TEXT("High") },
		[GI]() { return FMath::Clamp(GI->VoxelMaterialQuality, 0, 2); }, [GI, Dirty](int32 V) { GI->VoxelMaterialQuality = V; Dirty(); },
		TEXT("Surface detail on the voxel world's blocks."));
	Toggle(SecGraphics, TEXT("OptDOF"), TEXT("Depth of field"), GI->bDepthOfField, [Dirty]() { Dirty(); },
		TEXT("Softly blurs what is far from the hero."));
	Toggle(SecGraphics, TEXT("OptMBlur"), TEXT("Motion blur"), GI->bMotionBlur, [Dirty]() { Dirty(); },
		TEXT("Blurs fast camera moves."));
	Secs[SecGraphics].Add({ TEXT("OptUpscale"), [&](float RY) {
		OptionRow(TEXT("OptUpscale"), RX, RY, RW, RH, TEXT("DLSS / FSR / Frame generation"), TEXT("Coming soon"));
	}, TEXT("These arrive when their plugins support Unreal Engine 5.9.") });

	// Audio
	SliderRow(SecAudio, TEXT("OptMaster"), TEXT("Master volume"), GI->MasterVolume, [this, GI, Save]() { GI->ApplyAudio(HUD.Get()); Save(); }, TEXT("Everything at once."));
	SliderRow(SecAudio, TEXT("OptMusic"), TEXT("Music volume"), GI->MusicVolume, [this, GI, Save]() { GI->ApplyAudio(HUD.Get()); Save(); }, TEXT("Changes apply right away and are remembered next time."));
	SliderRow(SecAudio, TEXT("OptSound"), TEXT("Sound volume"), GI->SoundVolume, [this, GI, Save]() { GI->ApplyAudio(HUD.Get()); Save(); }, TEXT("Changes apply right away and are remembered next time."));
	Toggle(SecAudio, TEXT("OptBgAudio"), TEXT("Sound in background"), GI->bBackgroundAudio, [GI, Save]() { GI->ApplyBackground(); Save(); },
		TEXT("Music and sounds keep playing while another window is in front."));

	// Controls
	Choice(SecControls, TEXT("OptPrompts"), TEXT("Button prompts"), { TEXT("Xbox"), TEXT("PlayStation") },
		[GI]() { return GI->PromptStyle == 1 ? 1 : 0; }, [GI, Save](int32 V) { GI->PromptStyle = V; GI->ApplyPromptStyle(); Save(); },
		TEXT("Which controller's buttons the game shows: {A} {B} {X} {Y}"));
	Toggle(SecControls, TEXT("OptRumble"), TEXT("Controller rumble"), GI->bRumble, [this, GI, Save]()
		{
			Save();
			if (APlayerController* PC = HUD->GetOwningPlayerController())
			{
				PC->bForceFeedbackEnabled = GI->bRumble;
				if (GI->bRumble) { PC->PlayDynamicForceFeedback(0.5f, 0.2f, true, true, true, true); } // a short buzz to feel it
			}
		}, TEXT("Controller vibration on hits, slams and roars."));
	Toggle(SecControls, TEXT("OptBgPad"), TEXT("Controller in background"), GI->bBackgroundPad, [GI, Save]() { GI->ApplyBackground(); Save(); },
		TEXT("A gamepad still plays the game while another window is in front."));

	// Accessibility
	Toggle(SecAccess, TEXT("OptOutline"), TEXT("Show hero behind objects"), GI->bHeroOutline, [GI, Save, Hero]() { Save(); if (ACMHero* Hr = Hero()) { Hr->ApplyHeroOutline(); } },
		TEXT("A glowing outline of the hero when walls or trees hide him."));
	Choice(SecAccess, TEXT("OptShake"), TEXT("Camera shake"), { TEXT("Full"), TEXT("Reduced"), TEXT("Off") },
		[GI]() { return FMath::Clamp(GI->CameraShake, 0, 2); }, [GI, Save](int32 V) { GI->CameraShake = V; Save(); },
		TEXT("Screen shake from slams, roars and big hits."));

#if !UE_BUILD_SHIPPING
	// Dev (Matt): handy switches for testing. Development builds only; nothing here is saved.
	{
		ACMHero* DevHero = Hero();
		APlayerController* DevPC = HUD->GetOwningPlayerController();
		Toggle(SecDev, TEXT("DevGod"), TEXT("Invincible"), GI->bDevGod, nullptr, TEXT("Nothing hurts the hero, water included."));
		Toggle(SecDev, TEXT("DevMP"), TEXT("Infinite MP"), GI->bDevInfiniteMP, nullptr, TEXT("MP stays full."));
		Toggle(SecDev, TEXT("DevStamina"), TEXT("Infinite stamina"), GI->bDevInfiniteStamina, nullptr, TEXT("Stamina stays full: dodge, block and spin freely."));
		Toggle(SecDev, TEXT("DevNoClip"), TEXT("No-clip"), GI->bDevNoClip, [Hero]() { if (ACMHero* Hr = Hero()) { Hr->ApplyDevNoClip(); } },
			TEXT("Walk through walls and over water at the current height. Turn off over solid ground."));
		Choice(SecDev, TEXT("DevStats"), TEXT("Stats overlay"), { TEXT("Off"), TEXT("FPS"), TEXT("Frame times"), TEXT("GPU") },
			[this]() { return DevStats; },
			[this, DevPC](int32 V)
			{
				DevStats = V;
				if (!DevPC) return;
				DevPC->ConsoleCommand(TEXT("stat none"));
				static const TCHAR* Cmds[4] = { nullptr, TEXT("stat fps"), TEXT("stat unit"), TEXT("stat gpu") };
				if (Cmds[V]) { DevPC->ConsoleCommand(Cmds[V]); }
			}, TEXT("Engine stats in the corner: frame rate, game / draw / GPU times, or the GPU's passes."));
		Secs[SecDev].Add({ TEXT("DevHour"), [&, DevHero](float RY) {
			const float Hr = ACMDayNight::GetHour(HUD.Get());
			if (const int32 D = OptionRow(TEXT("DevHour"), RX, RY, RW, RH, TEXT("Time of day"), ACMDayNight::FormatHour(Hr)))
			{
				ACMDayNight::SetHour(HUD.Get(), FMath::Fmod(FMath::RoundToFloat(Hr) + D + 24.f, 24.f));
			} }, TEXT("Left / right moves the clock an hour.") });
		Choice(SecDev, TEXT("DevSpeed"), TEXT("Game speed"), { TEXT("x0.25"), TEXT("x0.5"), TEXT("x1"), TEXT("x2"), TEXT("x4") },
			[this]() { static const float Sp[5] = { 0.25f, 0.5f, 1.f, 2.f, 4.f }; const float Cur = UGameplayStatics::GetGlobalTimeDilation(HUD.Get()); int32 B = 2; for (int32 I = 0; I < 5; ++I) { if (FMath::IsNearlyEqual(Sp[I], Cur, 0.01f)) { B = I; } } return B; },
			[this](int32 V) { static const float Sp[5] = { 0.25f, 0.5f, 1.f, 2.f, 4.f }; UGameplayStatics::SetGlobalTimeDilation(HUD.Get(), Sp[V]); },
			TEXT("Slow motion or fast forward (after the menu closes)."));
		auto DevButton = [&](FName Id, const TCHAR* Label, TFunction<void()> Do, const FString& Hint)
		{
			Secs[SecDev].Add({ Id, [&, Id, Label, Do](float RY) { if (Button(Id, RX, RY, RW, RH, Label)) { Do(); } }, Hint });
		};
		Toggle(SecDev, TEXT("DevCamPos"), TEXT("Camera positioner"), GI->bDevCamPositioner, nullptr,
			TEXT("Hold R1 (or P): right stick tilts, left stick moves in / out and changes FOV. The numbers show at the top."));
		DevButton(TEXT("DevCamReset"), TEXT("Reset camera tweaks"), [DevHero]() { if (DevHero) { DevHero->DevResetCamera(); } }, TEXT("Back to the presets for all three zoom levels."));
		DevButton(TEXT("DevFreeCam"), TEXT("Free camera"), [this, DevPC]()
			{
				Close();
				// The HUD stops drawing under the debug camera, so the menu's blur can't fade out by
				// itself: clear it now.
				Blur = 0.f;
				if (BlurMID) { BlurMID->SetScalarParameterValue(TEXT("Amount"), 0.f); }
				if (BlurVolume) { BlurVolume->bEnabled = false; }
				if (DevPC) { DevPC->AddCheats(true); if (DevPC->CheatManager) { DevPC->CheatManager->ToggleDebugCamera(); } }
			}, TEXT("Fly the engine's debug camera (WASD, mouse, wheel for speed). Press ; to come back."));
		{
			if (!bWorldLoaded) { LoadWorld(); }
			TArray<FString> RegionNames;
			for (const FRegion& Rg : Regions) { RegionNames.Add(Rg.Label.IsEmpty() ? Rg.Map.ToString() : Rg.Label); }
			if (RegionNames.Num())
			{
				Choice(SecDev, TEXT("DevRegion"), TEXT("Teleport to"), RegionNames,
					[this]() { return FMath::Clamp(DevRegion, 0, FMath::Max(0, Regions.Num() - 1)); }, [this](int32 V) { DevRegion = V; },
					TEXT("Pick a region, then Teleport. It puts you by its Memory Crystal."));
				DevButton(TEXT("DevTeleport"), TEXT("Teleport"), [this]() { DevTeleport(DevRegion); }, TEXT("Closes the menu and moves the hero to the region picked above."));
			}
		}
		DevButton(TEXT("DevShot"), TEXT("Take screenshot"), [this]() { DevScreenshot(); }, TEXT("Closes the menu and saves a picture of the game without the HUD."));
		DevButton(TEXT("DevHeal"), TEXT("Full heal"), [DevHero]() { if (DevHero) { DevHero->Health = DevHero->MaxHealth; DevHero->RestoreMP(9999.f); DevHero->Stamina = DevHero->MaxStamina; } }, TEXT("HP, MP and stamina to full."));
		DevButton(TEXT("DevGold"), TEXT("Give 1000 gold"), [DevHero]() { if (DevHero) { DevHero->Gold += 1000; } }, TEXT("For testing shops."));
		DevButton(TEXT("DevXP"), TEXT("Give 500 XP"), [DevHero]() { if (DevHero) { DevHero->CMGiveXP(500); } }, TEXT("Level ups are chosen after the menu closes."));
		DevButton(TEXT("DevKill"), TEXT("Defeat nearby enemies"), [DevHero]() { if (DevHero) { DevHero->CMKillNear(2000.f); } }, TEXT("Every enemy within 20 m."));
	}
#endif

	// Tests (CMOptions <row>): open the submenu that holds the row.
	if (!DevFocus.IsNone())
	{
		for (int32 K = 0; K < NumOptSections(); ++K)
		{
			const bool bHere = Secs[K].ContainsByPredicate([this](const FOptRow& R) { return R.Id == DevFocus; })
				|| (K == SecControls && DevFocus == TEXT("OptControls")) || (K == SecSystem && DevFocus.ToString().StartsWith(TEXT("Sys")));
			if (bHere && OptSection != K) { SetOptSection(K); }
		}
	}

	// Heading.
	Kit->Text(FString(OptSectionNames[OptSection]).ToUpper(), RX, Y + 6.f * S, Kit->FontPx(3.5f), Fade(UCMUIKit::Accent));
	const float CY = Y + 56.f * S, CH = H - 56.f * S;

	if (OptSection == SecControls && bShowControls) { DrawControls(RX, CY, RW, CH); }
	else if (OptSection == SecFiles)
	{
		// Centred in the panel (Matt): the three cards at their natural height.
		const float CardH = FMath::Min(140.f * S, (CH - 40.f * S - 2.f * 18.f * S) / 3.f);
		const float BlockH = 40.f * S + 3.f * CardH + 2.f * 18.f * S;
		DrawFiles(RX, CY + FMath::Max(0.f, (CH - BlockH) * 0.5f), RW, BlockH, false);
	}
	else if (OptSection == SecSystem) { if (bShowCredits) { DrawCredits(RX, CY, RW, CH); } else { DrawSystem(RX, CY, RW, CH); } }
	else
	{
		TArray<FOptRow>& Rows = Secs[OptSection];
		const bool bCtlButton = OptSection == SecControls || OptSection == SecDisplay || OptSection == SecGraphics;
		const float ViewH = CH - 50.f * S - (bCtlButton ? RH * 0.85f + 14.f * S : 0.f);
		// Scroll whole rows so the focused one is in view.
		const float Pitch = RH + RG;
		const int32 Fit = FMath::Max(1, FMath::FloorToInt((ViewH + RG) / Pitch));
		const int32 FocusRow = Rows.IndexOfByPredicate([this](const FOptRow& R) { return R.Id == Focus; });
		if (FocusRow != INDEX_NONE)
		{
			if (FocusRow < OptFirstRow) { OptFirstRow = FocusRow; }
			if (FocusRow >= OptFirstRow + Fit) { OptFirstRow = FocusRow - Fit + 1; }
		}
		OptFirstRow = FMath::Clamp(OptFirstRow, 0, FMath::Max(0, Rows.Num() - Fit));
		// Matt: a list that fits is centred up and down in the panel (rows, hint and button together);
		// one that scrolls stays at the top.
		const float BlockH = Rows.Num() * Pitch + 50.f * S + (bCtlButton ? RH * 0.85f : 0.f);
		const float Y0 = Rows.Num() <= Fit ? CY + FMath::Max(0.f, (CH - BlockH) * 0.5f) : CY;
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const float RY = Y0 + (I - OptFirstRow) * Pitch;
			if (I >= OptFirstRow && I < OptFirstRow + Fit) { Rows[I].Draw(RY); }
			else { Register(Rows[I].Id, RX, RY, RW, RH, true); } // out of view: still reachable by the pad and keys
		}
		// Little arrows at the right when there is more above or below.
		{
			FLinearColor More = UCMUIKit::Accent; More.A = 0.8f * Appear;
			const float AX = RX + RW + 20.f * S;
			if (OptFirstRow > 0) { Kit->Diamond(AX, Y0 + 10.f * S + FMath::Sin(Now * 4.f) * 2.f * S, 7.f * S, More); }
			if (OptFirstRow + Fit < Rows.Num()) { Kit->Diamond(AX, Y0 + FMath::Min(Fit, Rows.Num()) * Pitch - RG - 10.f * S - FMath::Sin(Now * 4.f) * 2.f * S, 7.f * S, More); }
		}
		float RY = Y0 + FMath::Min(Fit, Rows.Num()) * Pitch;
		const FOptRow* FocusDef = Rows.FindByPredicate([this](const FOptRow& R) { return R.Id == Focus; });
		const FString Hint = FocusDef ? FocusDef->Hint
			: Focus == TEXT("OptControls") ? FString(TEXT("Every action's keys and buttons, and the controller picture."))
			: Focus == TEXT("OptApply") || Focus == TEXT("OptRevert") ? FString(TEXT("Display and graphics changes take effect when you press Apply."))
			: Focus.ToString().StartsWith(TEXT("OptSec")) ? FString(TEXT("Enter / (A) or Right to go in. Esc / (B) steps back."))
			: OptSection == SecDisplay || OptSection == SecGraphics ? FString(TEXT("Changes here take effect when you press Apply."))
			: FString(TEXT("Changes apply right away and are remembered next time."));
		{
			const float HW = Kit->TextWithButtons(Hint, 0, 0, Kit->FontPx(2.f), FLinearColor::White, false);
			Kit->TextWithButtons(Hint, RX + FMath::Max(0.f, (RW - HW) * 0.5f), RY + 10.f * S, Kit->FontPx(2.f), Fade(UCMUIKit::TextDim));
		}
		RY += 50.f * S;
		if (OptSection == SecDisplay || OptSection == SecGraphics)
		{
			const float BW2 = FMath::Min(300.f * S, RW * 0.5f - 12.f * S), BG2 = 24.f * S;
			const float BX0 = RX + (RW - 2.f * BW2 - BG2) * 0.5f;
			if (Button(TEXT("OptApply"), BX0, RY, BW2, RH * 0.85f, TEXT("Apply"), bGfxDirty)) { ApplyGfx(); return; }
			if (Button(TEXT("OptRevert"), BX0 + BW2 + BG2, RY, BW2, RH * 0.85f, TEXT("Revert"), bGfxDirty)) { DiscardGfx(); }
		}
		else if (bCtlButton)
		{
			const float BW2 = FMath::Min(420.f * S, RW);
			if (Button(TEXT("OptControls"), RX + (RW - BW2) * 0.5f, RY, BW2, RH * 0.85f, TEXT("View Controls")))
			{
				bShowControls = true;
				Focus = TEXT("CtlBack");
				return;
			}
		}
	}
	if (bJumpIn && Items.Num() > PanelStart) { Focus = Items[PanelStart].Id; }
	if (Popup.bOpen) { DrawPopup(); }
}

void UCMMenu::DrawSystem(float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	const bool bPause = Screen == ECMScreen::Pause;
	const float BW = FMath::Min(520.f * S, W), BH = 64.f * S, Gap = 16.f * S;
	const float BX = X + (W - BW) * 0.5f;
	const int32 NB = bPause ? 4 : 3;
	const float BlockH = NB * BH + (NB - 1) * Gap + Gap * 2.f + 24.f * S;
	float BY = Y + FMath::Max(10.f * S, (H - BlockH) * 0.5f); // centred in the panel
	if (bPause)
	{
		if (Button(TEXT("SysReturn"), BX, BY, BW, BH, TEXT("Return to Title"))) { ReturnToTitle(); return; }
		BY += BH + Gap;
	}
	if (Button(TEXT("SysQuit"), BX, BY, BW, BH, TEXT("Quit Game")))
	{
		TWeakObjectPtr<ACMHUD> WeakHUD = HUD;
		Ask(bPause ? TEXT("Quit the game? Unsaved progress since your last crystal save will be lost.") : TEXT("Quit the game?"), [WeakHUD](bool bYes)
		{
			if (bYes && WeakHUD.IsValid()) { UKismetSystemLibrary::QuitGame(WeakHUD.Get(), WeakHUD->GetOwningPlayerController(), EQuitPreference::Quit, false); }
		});
		return;
	}
	BY += BH + Gap;
	if (Button(TEXT("SysUpdate"), BX, BY, BW, BH, TEXT("Check for Updates"))) { StartUpdateCheck(); return; }
	BY += BH + Gap;
	if (Button(TEXT("SysCredits"), BX, BY, BW, BH, TEXT("About / Credits")))
	{
		bShowCredits = true;
		Focus = TEXT("CredBack");
		return;
	}
	BY += BH + Gap * 2.f;
	const FString Version = FString(TEXT("Crystal Memoria v")) + GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	Kit->TextCentered(Version, X + W * 0.5f, BY, Kit->FontPx(2.f), Fade(UCMUIKit::TextDim));
}

void UCMMenu::DrawCredits(float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	const float Small = Kit->FontPx(2.f), Mid = Kit->FontPx(3.f);
	const float CX = X + W * 0.5f;
	// Centred in the panel: measure the whole page first.
	const int32 NL = (int32)UE_ARRAY_COUNT(CreditLinks);
	const float LinkBH = 56.f * S, LinkG = 14.f * S;
	const float LogoH = 170.f * S;
	const float PageH = 6.f * S + (Logo ? LogoH + 8.f * S : 48.f * S) + 44.f * S + 40.f * S + (FCString::Strlen(CreditsEmail) > 0 ? 34.f * S : 0.f) + 30.f * S + 46.f * S
		+ ((NL + 1) / 2) * (LinkBH + LinkG) + 20.f * S + LinkBH;
	float TY = Y + FMath::Max(0.f, (H - PageH) * 0.5f) + 6.f * S;
	if (Logo)
	{
		// Matt's painted logo (/Game/UI/T_Logo); the name in pixel letters when it isn't imported.
		const float LW = LogoH * Logo->GetSizeX() / FMath::Max(1, Logo->GetSizeY());
		MenuDrawTexture(Kit->GetCanvas(), Logo, CX - LW * 0.5f, TY, LW, LogoH, FLinearColor(1.f, 1.f, 1.f, Appear), FVector2D(0, 0), FVector2D(1, 1), SE_BLEND_Translucent);
		TY += LogoH + 8.f * S;
	}
	else
	{
		Kit->TextCentered(TEXT("CRYSTAL MEMORIA"), CX, TY, Kit->FontPx(4.f), Fade(FLinearColor(0.88f, 0.98f, 1.f, 1.f)));
		TY += 48.f * S;
	}
	Kit->TextCentered(FString(TEXT("Version ")) + GetDefault<UGeneralProjectSettings>()->ProjectVersion, CX, TY, Small, Fade(UCMUIKit::TextDim));
	TY += 44.f * S;
	Kit->TextCentered(CreditsAuthor, CX, TY, Mid, Fade(UCMUIKit::TextColor));
	TY += 40.f * S;
	if (FCString::Strlen(CreditsEmail) > 0)
	{
		Kit->TextCentered(CreditsEmail, CX, TY, Small, Fade(UCMUIKit::TextDim));
		TY += 34.f * S;
	}
	Kit->TextCentered(TEXT("Made with Claude, Anthropic's AI"), CX, TY, Small, Fade(UCMUIKit::TextDim));
	TY += 30.f * S;
	Kit->TextCentered(TEXT("Powered by Unreal Engine 5.9"), CX, TY, Small, Fade(UCMUIKit::TextDim));
	TY += 46.f * S;
	// Links: two columns of buttons; ones without a page yet are greyed.
	const int32 N = (int32)UE_ARRAY_COUNT(CreditLinks);
	const float BW = FMath::Min(380.f * S, (W - 24.f * S) * 0.5f), BH = 56.f * S, G = 14.f * S;
	for (int32 I = 0; I < N; ++I)
	{
		const FCreditLink& L = CreditLinks[I];
		const bool bLive = FCString::Strlen(L.Url) > 0;
		const float BX = CX + (I % 2 == 0 ? -BW - G * 0.5f : G * 0.5f);
		const float BY = TY + (I / 2) * (BH + G);
		if (Button(L.Id, BX, BY, BW, BH, bLive ? FString(L.Label) : FString(L.Label) + TEXT(" (soon)"), bLive))
		{
			FPlatformProcess::LaunchURL(L.Url, nullptr, nullptr);
		}
	}
	const float BackY = FMath::Min(Y + H - BH, TY + ((N + 1) / 2) * (BH + G) + 20.f * S);
	if (Button(TEXT("CredBack"), CX - 150.f * S, BackY, 300.f * S, BH, TEXT("Back")))
	{
		bShowCredits = false;
		Focus = TEXT("SysCredits");
	}
}

void UCMMenu::DrawFps()
{
	const float D = FMath::Max((float)FApp::GetDeltaTime(), 0.0001f);
	FpsSmooth = FpsSmooth <= 0.f ? 1.f / D : FMath::Lerp(FpsSmooth, 1.f / D, 0.05f);
	const float S = Kit->Scale();
	const FString T = FString::Printf(TEXT("%d FPS  %.1f ms"), FMath::RoundToInt(FpsSmooth), 1000.f / FMath::Max(FpsSmooth, 1.f));
	const FLinearColor C = FpsSmooth >= 55.f ? FLinearColor(0.6f, 1.f, 0.7f) : FpsSmooth >= 30.f ? FLinearColor(1.f, 0.9f, 0.5f) : FLinearColor(1.f, 0.5f, 0.45f);
	Kit->TextRight(T, Kit->GetCanvas()->ClipX - 20.f * S, 14.f * S, Kit->FontPx(2.f), C);
}

void UCMMenu::DrawControls(float X, float Y, float W, float H)
{
	const float S = Kit->Scale();
	struct FRow { const TCHAR* Action; const TCHAR* Keys; const TCHAR* Pad; };
	// Gamepad buttons in braces draw as pixel buttons.
	static const FRow Rows[] = {
		{ TEXT("Move"), TEXT("WASD / arrow keys"), TEXT("{LS}") },
		{ TEXT("Sword (hold to charge a spin)"), TEXT("J / Left mouse"), TEXT("{Y}") },
		{ TEXT("Block with the shield"), TEXT("Left Ctrl / mouse thumb"), TEXT("{LT}") },
		{ TEXT("Hold to lock on (Lock-on: Hold)"), TEXT("Left Alt / mouse thumb 2"), TEXT("{LB}") },
		{ TEXT("Bow"), TEXT("K / Right mouse"), TEXT("{X}") },
		{ TEXT("Fire spell"), TEXT("L"), TEXT("{B}") },
		{ TEXT("Potion (and other D-pad items)"), TEXT("1-4 (Q = 1)"), TEXT("{DPad}") },
		{ TEXT("Jump (once you have the Jumping Boots)"), TEXT("Space, or its button"), TEXT("the button you put them on") },
		{ TEXT("Interact: talk, open, read, buy"), TEXT("E"), TEXT("{A}") },
		{ TEXT("Dodge"), TEXT("Shift"), TEXT("{RT}") },
		{ TEXT("Run (press again, or let go, to walk)"), TEXT("R"), TEXT("{L3}") },
		{ TEXT("Turn the camera"), TEXT("Z / C, middle-mouse drag"), TEXT("{RS}") },
		{ TEXT("Zoom (3 levels)"), TEXT("V / mouse wheel"), TEXT("{R3}") },
		{ TEXT("Menu"), TEXT("Esc / Tab"), TEXT("{Start}") },
		{ TEXT("World map"), TEXT("M"), TEXT("{Back}") },
		{ TEXT("Menu tabs"), TEXT("Q / E"), TEXT("{LB} / {RB}") },
		{ TEXT("Change buttons"), TEXT("Menu > Equipment"), TEXT("Menu > Equipment") },
	};
	const int32 N = UE_ARRAY_COUNT(Rows);
	const float Px = Kit->FontPx(2.f);
	// v0.7.8: two pages, the controller picture (in the chosen button style) and the full list.
	const float BtnY = Y + H - 70.f * S;
	auto Buttons = [&]()
	{
		if (Button(TEXT("CtlPage"), X + W * 0.5f - 316.f * S, BtnY, 300.f * S, 56.f * S, bControlsPad ? TEXT("Full list") : TEXT("Controller")))
		{
			bControlsPad = !bControlsPad;
		}
		if (Button(TEXT("CtlBack"), X + W * 0.5f + 16.f * S, BtnY, 300.f * S, 56.f * S, TEXT("Back")))
		{
			bShowControls = false;
			Focus = TEXT("OptControls");
		}
	};
	if (bControlsPad)
	{
		DrawControllerPicture(X, Y, W, BtnY - Y - 16.f * S);
		Buttons();
		return;
	}
	const float LineH = FMath::Min(36.f * S, (BtnY - Y - 10.f * S) / (N + 1));
	const float C0 = X + 20.f * S, C1 = X + W * 0.45f, C2 = X + W * 0.76f;
	Kit->Text(TEXT("ACTION"), C0, Y, Px, Fade(UCMUIKit::Accent));
	Kit->Text(TEXT("KEYBOARD / MOUSE"), C1, Y, Px, Fade(UCMUIKit::Accent));
	Kit->Text(TEXT("GAMEPAD"), C2, Y, Px, Fade(UCMUIKit::Accent));
	float RY = Y + LineH;
	for (int32 I = 0; I < N; ++I)
	{
		if (I % 2 == 0) { Kit->Rect(X, RY - 6.f * S, W, LineH, Fade(FLinearColor(1.f, 1.f, 1.f, 0.04f))); }
		Kit->Text(Rows[I].Action, C0, RY, Px, Fade(UCMUIKit::TextColor));
		Kit->Text(Rows[I].Keys, C1, RY, Px, Fade(UCMUIKit::TextDim));
		Kit->TextWithButtons(Rows[I].Pad, C2, RY, Px, Fade(UCMUIKit::TextDim));
		RY += LineH;
	}
	Buttons();
}

UTexture2D* UCMMenu::GetPadTexture(bool bPS)
{
	const int32 I = bPS ? 1 : 0;
	if (!PadTex[I] && !bPadTried[I])
	{
		bPadTried[I] = true;
		const FString Path = FPaths::ProjectContentDir() / TEXT("UI/Controllers") / (bPS ? TEXT("PadPS.png") : TEXT("PadXbox.png"));
		FImage Img;
		if (FPaths::FileExists(Path) && FImageUtils::LoadImage(*Path, Img))
		{
			Img.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			if (UTexture2D* T = FImageUtils::CreateTexture2DFromImage(Img))
			{
				T->Filter = TF_Trilinear; T->SRGB = true; T->LODGroup = TEXTUREGROUP_UI; T->UpdateResource();
				PadTex[I] = T;
			}
		}
		if (!PadTex[I]) { UE_LOG(LogCrystal, Log, TEXT("Controls: no controller picture at %s, drawing the pad"), *Path); }
	}
	return PadTex[I];
}

void UCMMenu::DrawControllerPicture(float X, float Y, float W, float H)
{
	// An original, generic pad drawn from shapes in the menu's glass style, with every button
	// labelled by what it does. The layout follows the chosen prompt style: Xbox style has the
	// left stick above the D-pad, PlayStation style the D-pad above two low sticks.
	const float S = Kit->Scale();
	const bool bPS = UCMUIKit::PromptStyle == 1;
	const float Px = Kit->FontPx(2.f);
	Kit->TextCentered(bPS ? TEXT("CONTROLLER  (PlayStation-style buttons)") : TEXT("CONTROLLER  (Xbox-style buttons)"), X + W * 0.5f, Y, Px, Fade(UCMUIKit::Accent));
	const float CX = X + W * 0.5f, CY = Y + H * 0.55f;
	float BW = 0.f;
	auto Circle = [&](float X0, float Y0, float R, const FLinearColor& C, int32 Seg = 28)
	{
		TArray<FVector2D> P;
		for (int32 I = 0; I < Seg; ++I) { const float A = I * 2.f * PI / Seg; P.Add(FVector2D(X0 + FMath::Cos(A) * R, Y0 + FMath::Sin(A) * R)); }
		Kit->Poly(P, C);
	};
	static const TCHAR* FaceNames[4] = { TEXT("A"), TEXT("B"), TEXT("X"), TEXT("Y") };
	FVector2D LStick, RStick, DPad, FacePos[4], BackP, StartP, LB, RB, LT, RT;
	const float Rb = 19.f * S;
	// v0.8.0: the controller illustration (Content/UI/Controllers, no maker logos) when it loads,
	// with the labels pinned to its buttons; the drawn pad below is the fallback.
	if (UTexture2D* Tex = GetPadTexture(bPS))
	{
		const float Aspect = Tex->GetSizeY() / FMath::Max(1.f, (float)Tex->GetSizeX());
		BW = FMath::Min(W * 0.52f, (H - 70.f * S) / Aspect);
		const float BH = BW * Aspect;
		const float IX = CX - BW * 0.5f, IY = CY - BH * 0.42f;
		// A soft pale glow so the dark shell reads on the dark glass.
		Kit->RoundRect(IX - BW * 0.04f, IY - BH * 0.06f, BW * 1.08f, BH * 1.1f, BH * 0.3f,
			FLinearColor(0.55f, 0.8f, 0.95f, 0.10f * Appear), FLinearColor(0.55f, 0.8f, 0.95f, 0.03f * Appear));
		MenuDrawTexture(Kit->GetCanvas(), Tex, IX, IY, BW, BH, FLinearColor(1.f, 1.f, 1.f, Appear), FVector2D(0, 0), FVector2D(1, 1), SE_BLEND_Translucent);
		// Button centres as fractions of the picture (measured on the 1280 px originals).
		auto At = [&](float U, float V) { return FVector2D(IX + BW * U, IY + BH * V); };
		if (bPS)
		{
			const float SX = 1.f / 1280.f, SY = 1.f / 799.f;
			DPad = At(232 * SX, 220 * SY); LStick = At(435 * SX, 395 * SY); RStick = At(845 * SX, 395 * SY);
			FacePos[0] = At(1047 * SX, 316 * SY); FacePos[1] = At(1139 * SX, 219 * SY); FacePos[2] = At(951 * SX, 219 * SY); FacePos[3] = At(1043 * SX, 127 * SY);
			BackP = At(383 * SX, 97 * SY); StartP = At(908 * SX, 93 * SY);
		}
		else
		{
			const float SX = 1.f / 1280.f, SY = 1.f / 888.f;
			DPad = At(467 * SX, 452 * SY); LStick = At(308 * SX, 243 * SY); RStick = At(809 * SX, 438 * SY);
			FacePos[0] = At(971 * SX, 331 * SY); FacePos[1] = At(1066 * SX, 242 * SY); FacePos[2] = At(882 * SX, 242 * SY); FacePos[3] = At(971 * SX, 153 * SY);
			BackP = At(545 * SX, 241 * SY); StartP = At(735 * SX, 241 * SY);
		}
		// The shoulders aren't visible from the front: pixel badges float above each corner.
		LB = At(0.22f, -0.04f); RB = At(0.78f, -0.04f);
		LT = At(0.12f, -0.16f); RT = At(0.88f, -0.16f);
		Kit->PadButton(TEXT("LB"), LB.X, LB.Y, Rb * 0.85f, Appear); Kit->PadButton(TEXT("RB"), RB.X, RB.Y, Rb * 0.85f, Appear);
		Kit->PadButton(TEXT("LT"), LT.X, LT.Y, Rb * 0.85f, Appear); Kit->PadButton(TEXT("RT"), RT.X, RT.Y, Rb * 0.85f, Appear);
		BW *= 0.92f; // labels sit a little closer to a picture than to the drawn pad
	}
	else
	{
		BW = FMath::Min(W * 0.46f, H * 1.15f);
		const float BH = BW * 0.5f;
		// Body: two round grips under a rounded top bar.
		const FLinearColor Shell(0.012f, 0.018f, 0.03f, 0.97f * Appear), ShellHi(0.04f, 0.06f, 0.09f, 0.97f * Appear), Edge(0.62f, 0.9f, 0.98f, 0.8f * Appear);
		for (const float Sx : { -1.f, 1.f })
		{
			const FVector2D G(CX + Sx * BW * 0.31f, CY + BH * 0.5f);
			Kit->Poly({ FVector2D(CX + Sx * BW * 0.12f, CY), FVector2D(CX + Sx * BW * 0.46f, CY), FVector2D(G.X + Sx * BW * 0.13f, G.Y), FVector2D(G.X - Sx * BW * 0.13f, G.Y) }, Shell);
			Circle(G.X, G.Y, BW * 0.13f, Shell, 32);
		}
		Kit->RoundRect(CX - BW * 0.5f, CY - BH * 0.5f, BW, BH * 0.95f, BH * 0.38f, ShellHi, Shell);
		Kit->RoundOutline(CX - BW * 0.5f, CY - BH * 0.5f, BW, BH * 0.95f, BH * 0.38f, Edge, 2.f * S);
		// Shoulder buttons along the top edge.
		Kit->RoundRect(CX - BW * 0.46f, CY - BH * 0.62f, BW * 0.24f, BH * 0.12f, BH * 0.05f, Shell, Shell);
		Kit->RoundRect(CX + BW * 0.22f, CY - BH * 0.62f, BW * 0.24f, BH * 0.12f, BH * 0.05f, Shell, Shell);
			// Where everything sits.
		LStick = bPS ? FVector2D(CX - BW * 0.17f, CY + BH * 0.22f) : FVector2D(CX - BW * 0.32f, CY - BH * 0.08f);
		RStick = bPS ? FVector2D(CX + BW * 0.17f, CY + BH * 0.22f) : FVector2D(CX + BW * 0.15f, CY + BH * 0.22f);
		DPad = bPS ? FVector2D(CX - BW * 0.33f, CY - BH * 0.06f) : FVector2D(CX - BW * 0.15f, CY + BH * 0.22f);
		const FVector2D Face(CX + BW * 0.32f, CY - BH * 0.06f);
		const float FG = BW * 0.068f;
		for (const FVector2D& St : { LStick, RStick })
		{
			Circle(St.X, St.Y, BW * 0.075f, FLinearColor(0.05f, 0.07f, 0.1f, Appear));
			Circle(St.X, St.Y, BW * 0.055f, FLinearColor(0.09f, 0.12f, 0.17f, Appear));
		}
		Kit->PadButton(TEXT("DPad"), DPad.X, DPad.Y, BW * 0.07f, Appear);
		FacePos[0] = Face + FVector2D(0, FG); FacePos[1] = Face + FVector2D(FG, 0); FacePos[2] = Face + FVector2D(-FG, 0); FacePos[3] = Face + FVector2D(0, -FG);
		for (int32 I = 0; I < 4; ++I) { Kit->PadButton(FaceNames[I], FacePos[I].X, FacePos[I].Y, Rb, Appear); }
		BackP = FVector2D(CX - BW * 0.11f, CY - BH * 0.24f); StartP = FVector2D(CX + BW * 0.11f, CY - BH * 0.24f);
		Kit->PadButton(TEXT("Back"), BackP.X, BackP.Y, Rb * 0.6f, Appear);
		Kit->PadButton(TEXT("Start"), StartP.X, StartP.Y, Rb * 0.6f, Appear);
		LB = FVector2D(CX - BW * 0.34f, CY - BH * 0.56f); RB = FVector2D(CX + BW * 0.34f, CY - BH * 0.56f);
		LT = FVector2D(CX - BW * 0.34f, CY - BH * 0.82f); RT = FVector2D(CX + BW * 0.34f, CY - BH * 0.82f);
		Kit->PadButton(TEXT("LB"), LB.X, LB.Y, Rb * 0.85f, Appear); Kit->PadButton(TEXT("RB"), RB.X, RB.Y, Rb * 0.85f, Appear);
		Kit->PadButton(TEXT("LT"), LT.X, LT.Y, Rb * 0.85f, Appear); Kit->PadButton(TEXT("RT"), RT.X, RT.Y, Rb * 0.85f, Appear);
	}
	// Labels: a line from each button out to its text at the side.
	struct FLabel { FVector2D At; const TCHAR* Text; bool bRight; };
	const TArray<FLabel> Labels = {
		{ LT, TEXT("Block with the shield"), false }, { LB, TEXT("Hold to lock on"), false },
		{ LStick, TEXT("Move  (press: run)"), false }, { DPad, TEXT("Potion and D-pad items"), false }, { BackP, TEXT("World map"), false },
		{ RT, TEXT("Dodge"), true }, { RB, TEXT("Menu tabs"), true }, { StartP, TEXT("Menu"), true },
		{ FacePos[3], TEXT("Sword (hold: spin)"), true }, { FacePos[2], TEXT("Bow"), true }, { FacePos[1], TEXT("Fire spell"), true },
		{ FacePos[0], TEXT("Interact"), true }, { RStick, TEXT("Camera  (press: zoom)"), true },
	};
	// Spread each side's labels evenly in the order of their buttons' heights.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<const FLabel*> L;
		for (const FLabel& Lb : Labels) { if (Lb.bRight == (Side == 1)) { L.Add(&Lb); } }
		L.Sort([](const FLabel& A, const FLabel& B) { return A.At.Y < B.At.Y; });
		const float Top = Y + 40.f * S, Bot = Y + H - 10.f * S;
		for (int32 I = 0; I < L.Num(); ++I)
		{
			const float TY = Top + (Bot - Top) * (L.Num() == 1 ? 0.5f : I / float(L.Num() - 1));
			const float TX = Side == 1 ? CX + BW * 0.62f : CX - BW * 0.62f;
			const FLinearColor LineC(0.62f, 0.9f, 0.98f, 0.55f * Appear);
			// One straight leader from the button to its label.
			const FVector2D A0 = L[I]->At, A1(Side == 1 ? TX - 10.f * S : TX + 10.f * S, TY + Px * 3.5f);
			const FVector2D N = FVector2D(-(A1.Y - A0.Y), A1.X - A0.X).GetSafeNormal() * S;
			Kit->Poly({ A0 - N, A1 - N, A1 + N, A0 + N }, LineC);
			Circle(L[I]->At.X, L[I]->At.Y, 3.f * S, FLinearColor(0.85f, 1.f, 1.f, 0.9f * Appear), 10);
			if (Side == 1) { Kit->Text(L[I]->Text, TX, TY, Px, Fade(UCMUIKit::TextColor)); }
			else { Kit->TextRight(L[I]->Text, TX, TY, Px, Fade(UCMUIKit::TextColor)); }
		}
	}
	Kit->TextCentered(TEXT("Jumping Boots go on any button you choose in Menu > Equipment."), CX, Y + H - 2.f * S, Kit->FontPx(1.6f), Fade(UCMUIKit::TextDim));
}

// =================================================================================================
// Confirm box and dialogue
// =================================================================================================

void UCMMenu::DrawConfirm()
{
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	Kit->Rect(0, 0, C->ClipX, C->ClipY, FLinearColor(0.01f, 0.03f, 0.06f, 0.55f));
	const float PW = 920.f * S, PH = 300.f * S;
	const float PX = (C->ClipX - PW) * 0.5f, PY = (C->ClipY - PH) * 0.5f;
	// A solid backing so the cards behind do not show through the glass.
	Kit->RoundRect(PX, PY, PW, PH, 14.f * S, FLinearColor(0.04f, 0.09f, 0.15f, 0.92f), FLinearColor(0.02f, 0.05f, 0.09f, 0.95f));
	Kit->Glass(PX, PY, PW, PH, 1.f, 0.2f);
	const float Px3 = Kit->FontPx(3.f);
	float TY = PY + 40.f * S;
	FString Shown = Confirm.Text;
	if (Confirm.Deadline >= 0.f)
	{
		const int32 Left = FMath::Max(0, FMath::CeilToInt(Confirm.Deadline - Now));
		Shown += FString::Printf(TEXT(" Going back in %d s."), Left);
	}
	for (const FString& L : Kit->Wrap(Shown, Px3, PW - 80.f * S))
	{
		Kit->TextCentered(L, PX + PW * 0.5f, TY, Px3, UCMUIKit::TextColor);
		TY += 40.f * S;
	}
	const float BW = 240.f * S, BH = 60.f * S, BY = PY + PH - BH - 34.f * S;
	const float SaveAppear = Appear;
	Appear = 1.f;
	bool bResult = false, bDone = false;
	if (Button(TEXT("ConfirmYes"), PX + PW * 0.5f - BW - 20.f * S, BY, BW, BH, Confirm.YesLabel.IsEmpty() ? FString(TEXT("Yes")) : Confirm.YesLabel)) { bResult = true; bDone = true; }
	if (Button(TEXT("ConfirmNo"), PX + PW * 0.5f + 20.f * S, BY, BW, BH, Confirm.NoLabel.IsEmpty() ? FString(TEXT("No")) : Confirm.NoLabel)) { bDone = true; }
	if (!bDone && Confirm.Deadline >= 0.f && Now >= Confirm.Deadline) { bDone = true; } // timed out: No
	Appear = SaveAppear;
	if (bDone)
	{
		TFunction<void(bool)> Cb = MoveTemp(Confirm.OnResult);
		Focus = Confirm.ReturnFocus;
		Confirm = FConfirm();
		if (Cb) { Cb(bResult); }
	}
}

void UCMMenu::DrawDialogue()
{
	ACMGameMode* GM = HUD->GetWorld()->GetAuthGameMode<ACMGameMode>();
	UCanvas* C = Kit->GetCanvas();
	const float S = Kit->Scale();
	const float SaveAppear = Appear;
	Appear = 1.f;

	// Speech bubble floating above whoever is talking, with a tail pointing at them.
	const float Px3 = Kit->FontPx(3.f);
	const FString Speaker = GM->GetDialogueSpeaker().ToString();
	const FString Page = GM->GetDialoguePage().ToString();
	const float MaxTextW = FMath::Min(620.f * S, C->ClipX * 0.6f);
	const TArray<FString> Lines = Kit->Wrap(Page, Px3, MaxTextW);
	float TextW = Speaker.IsEmpty() ? 0.f : Kit->TextWidth(Speaker, Kit->FontPx(2.f));
	for (const FString& L : Lines) { TextW = FMath::Max(TextW, Kit->TextWidth(L, Px3)); }
	const float PadX = 30.f * S, PadY = 22.f * S, LineH = 40.f * S;
	const float NameH = Speaker.IsEmpty() ? 0.f : 30.f * S;
	const float BW = FMath::Max(TextW + PadX * 2.f, 220.f * S);
	const float BH = PadY * 2.f + NameH + Lines.Num() * LineH - (LineH - 8.f * Px3);

	// Anchor: the top of the speaker (or the hero) on screen.
	FVector2D Anchor(C->ClipX * 0.5f, C->ClipY * 0.4f);
	AActor* Who = GM->GetDialogueActor();
	if (!Who) { Who = HUD->GetOwningPawn(); }
	if (Who)
	{
		FVector Origin, Extent;
		Who->GetActorBounds(true, Origin, Extent);
		const FVector Top(Who->GetActorLocation().X, Who->GetActorLocation().Y, Origin.Z + FMath::Min(Extent.Z, 160.f) + 20.f);
		const FVector P = C->Project(Top);
		if (P.Z > 0.f) { Anchor = FVector2D(P.X, P.Y); }
	}
	const float TailH = 26.f * S;
	const float Margin = 24.f * S;
	float BX = FMath::Clamp(Anchor.X - BW * 0.5f, Margin, C->ClipX - BW - Margin);
	float BY = Anchor.Y - TailH - BH;
	bool bBelow = false;
	if (BY < Margin) { BY = FMath::Min(Anchor.Y + TailH + 60.f * S, C->ClipY - BH - Margin); bBelow = true; }
	BY = FMath::Clamp(BY, Margin, C->ClipY - BH - Margin);

	// Pop in on each new page.
	const float Pop = FMath::Clamp(GM->GetDialoguePageAge() / 0.12f, 0.f, 1.f);
	const float Grow = 0.85f + 0.15f * Pop;
	const float CXb = BX + BW * 0.5f, CYb = BY + BH * 0.5f;
	const float DW = BW * Grow, DH = BH * Grow;
	const float DX = CXb - DW * 0.5f, DY = CYb - DH * 0.5f;

	// Tail: a triangle from the bubble edge toward the speaker.
	const float TX = FMath::Clamp(Anchor.X, DX + 30.f * S, DX + DW - 30.f * S);
	const FLinearColor Fill(0.05f, 0.09f, 0.16f, 0.9f * Pop);
	const FLinearColor Rim(0.62f, 0.9f, 1.f, 0.85f * Pop);
	if (bBelow)
	{
		Kit->Poly({ FVector2D(TX - 18.f * S, DY + 2.f), FVector2D(TX + 18.f * S, DY + 2.f), FVector2D(Anchor.X, DY - TailH) }, Rim);
		Kit->Poly({ FVector2D(TX - 14.f * S, DY + 4.f), FVector2D(TX + 14.f * S, DY + 4.f), FVector2D(Anchor.X, DY - TailH + 4.f * S) }, Fill);
	}
	else
	{
		Kit->Poly({ FVector2D(TX - 18.f * S, DY + DH - 2.f), FVector2D(TX + 18.f * S, DY + DH - 2.f), FVector2D(Anchor.X, DY + DH + TailH) }, Rim);
		Kit->Poly({ FVector2D(TX - 14.f * S, DY + DH - 4.f), FVector2D(TX + 14.f * S, DY + DH - 4.f), FVector2D(Anchor.X, DY + DH + TailH - 4.f * S) }, Fill);
	}
	const float R = 22.f * S;
	Kit->RoundRect(DX, DY, DW, DH, R, Fill, Fill * FLinearColor(0.8f, 0.85f, 0.95f, 1.f));
	Kit->RoundOutline(DX, DY, DW, DH, R, Rim, 2.f * S);
	if (Pop < 1.f) { Appear = SaveAppear; return; }

	// Speaker name, then the typewriter text.
	if (!Speaker.IsEmpty()) { Kit->Text(Speaker, BX + PadX, BY + PadY - 4.f * S, Kit->FontPx(2.f), UCMUIKit::GoldText); }
	const int32 Shown = FMath::Clamp(FMath::FloorToInt(GM->GetDialoguePageAge() * ACMGameMode::TypeSpeed), 0, Page.Len());
	// A soft blip as the letters type out (every third letter, skipping spaces).
	if (Shown < BlipChars) { BlipChars = 0; }
	if (Shown >= BlipChars + 3)
	{
		BlipChars = Shown;
		if (Shown > 0 && Shown <= Page.Len() && !FChar::IsWhitespace(Page[Shown - 1])) { CMSfx::Play(HUD.Get(), TEXT("TextBlip"), 0.35f, 1.f, 0.08f); }
	}
	int32 Remaining = Shown;
	float LY = BY + PadY + NameH;
	for (const FString& L : Lines)
	{
		if (Remaining <= 0) break;
		Kit->Text(L.Left(Remaining), BX + PadX, LY, Px3, UCMUIKit::TextColor);
		Remaining -= L.Len() + 1;
		LY += LineH;
	}

	if (GM->IsDialogueChoosing())
	{
		const TArray<FText>& Choices = GM->GetDialogueChoices();
		const float CW = 200.f * S, CH = 52.f * S, CG = 10.f * S;
		float CX = BX + BW + 16.f * S;
		if (CX + CW > C->ClipX - Margin) { CX = BX - CW - 16.f * S; }
		float CY = FMath::Clamp(BY + (BH - Choices.Num() * (CH + CG) + CG) * 0.5f, Margin, C->ClipY - Choices.Num() * (CH + CG) - Margin);
		DefaultFocus = TEXT("Choice0");
		for (int32 I = 0; I < Choices.Num(); ++I)
		{
			if (Button(FName(*FString::Printf(TEXT("Choice%d"), I)), CX, CY, CW, CH, Choices[I].ToString()))
			{
				Appear = SaveAppear;
				GM->ChooseDialogue(I);
				return;
			}
			CY += CH + CG;
		}
	}
	else if (Shown >= Page.Len())
	{
		// Blinking, bobbing advance arrow in the bubble's corner.
		const float A = 0.55f + 0.45f * FMath::Sin(Now * 5.f);
		const float AX = BX + BW - 26.f * S, AY = BY + BH - 20.f * S + FMath::Sin(Now * 4.f) * 3.f * S;
		FLinearColor Col = UCMUIKit::Accent; Col.A = A;
		Kit->Poly({ FVector2D(AX - 9.f * S, AY - 5.f * S), FVector2D(AX + 9.f * S, AY - 5.f * S), FVector2D(AX, AY + 7.f * S) }, Col);
	}
	Appear = SaveAppear;
}

void UCMMenu::StartTransitionOut(FVector2D ScreenDir, TFunction<void()> OnCovered)
{
	if (IsTransitioning()) return;
	TransDir = ScreenDir;
	TransOut = 0.f;
	PlayUI(TEXT("Wipe"));
	TransOnCovered = MoveTemp(OnCovered);
	if (UCMGameInstance* GI = HUD.IsValid() ? HUD->GetGameInstance<UCMGameInstance>() : nullptr)
	{
		GI->bTransitionIn = true;
		GI->TransitionDir = ScreenDir;
	}
}

void UCMMenu::DrawWipe(float Edge, bool bCoverBehind)
{
	// Coordinates along the wipe: U runs 0..1 across the screen in TransDir. The covered side is a
	// deep blue; a wide soft band of fading strips leads the edge, with a pale streak on the edge.
	UCanvas* C = Kit->GetCanvas();
	const bool bHorizontal = FMath::Abs(TransDir.X) >= FMath::Abs(TransDir.Y);
	const bool bReverse = bHorizontal ? TransDir.X < 0.f : TransDir.Y < 0.f;
	const float Len = bHorizontal ? C->ClipX : C->ClipY;
	const float Band = 0.35f;
	// Edge travels from -Band to 1 + Band so the soft band fully enters and leaves.
	const float E = -Band + Edge * (1.f + 2.f * Band);
	auto Span = [&](float U0, float U1, const FLinearColor& Col)
	{
		U0 = FMath::Clamp(U0, 0.f, 1.f); U1 = FMath::Clamp(U1, 0.f, 1.f);
		if (U1 <= U0) return;
		float A = U0 * Len, B = U1 * Len;
		if (bReverse) { const float T = Len - B; B = Len - A; A = T; }
		if (bHorizontal) { Kit->Rect(A, 0, B - A, C->ClipY, Col); }
		else { Kit->Rect(0, A, C->ClipX, B - A, Col); }
	};
	const FLinearColor Deep(0.03f, 0.06f, 0.13f, 1.f);
	const int32 Strips = 18;
	if (bCoverBehind)
	{
		// Covered behind the edge (U < E); the soft band reaches ahead of it.
		Span(0.f, E, Deep);
		for (int32 I = 0; I < Strips; ++I)
		{
			const float A0 = E + Band * I / Strips, A1 = E + Band * (I + 1) / Strips;
			const float K = 1.f - (I + 0.5f) / Strips;
			Span(A0, A1, FLinearColor(Deep.R, Deep.G, Deep.B, K * K));
		}
	}
	else
	{
		// Covered ahead of the edge (U > E); the soft band trails behind it.
		Span(E, 1.f, Deep);
		for (int32 I = 0; I < Strips; ++I)
		{
			const float A1 = E - Band * I / Strips, A0 = E - Band * (I + 1) / Strips;
			const float K = 1.f - (I + 0.5f) / Strips;
			Span(A0, A1, FLinearColor(Deep.R, Deep.G, Deep.B, K * K));
		}
	}
	// The streak: a thin pale-cyan glow right on the edge.
	const float W = 0.006f;
	Span(E - W, E + W, FLinearColor(0.7f, 0.95f, 1.f, 0.35f));
	Span(E - W * 4.f, E + W * 4.f, FLinearColor(0.5f, 0.85f, 1.f, 0.08f));
}

