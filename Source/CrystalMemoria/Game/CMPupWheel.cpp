// v0.8.0: the puppy wheel, a ring of seven wedges over the running game (no pause, no blur).
#include "Game/CMMenu.h"
#include "Game/CMUIKit.h"
#include "Game/CMHUD.h"
#include "Game/CMGameMode.h"
#include "Characters/CMHero.h"
#include "Characters/CMPuppy.h"
#include "CrystalMemoria.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"

namespace
{
	struct FWedge { const TCHAR* Label; FName Icon; ACMPuppy::ECmd Cmd; };
	const FWedge Wedges[7] = {
		{ TEXT("Follow"), TEXT("Paw"), ACMPuppy::ECmd::Follow },
		{ TEXT("Stay"), TEXT("Palm"), ACMPuppy::ECmd::Stay },
		{ TEXT("Go Home"), TEXT("Home"), ACMPuppy::ECmd::Home },
		{ TEXT("Feed"), TEXT("PuppyFood"), ACMPuppy::ECmd::Feed },
		{ TEXT("Give Bone"), TEXT("Bone"), ACMPuppy::ECmd::Bone },
		{ TEXT("Pet"), TEXT("Heart"), ACMPuppy::ECmd::Pet },
		{ TEXT("Play"), TEXT("Ball"), ACMPuppy::ECmd::Play },
	};
	/** Wedge I's direction on screen, degrees counter-clockwise from right; Follow at the top, clockwise. */
	float WedgeAngle(int32 I) { return 90.f - I * (360.f / 7.f); }
	FName WedgeId(int32 I) { return FName(*FString::Printf(TEXT("Wedge%d"), I)); }
}

void UCMMenu::OpenPupWheel(ACMPuppy* Pup)
{
	if (!Pup || IsOpen()) return;
	APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr;
	const ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	if (!Hero || Hero->IsDead()) return;
	WheelPup = Pup;
	WheelHP = Hero->Health;
	WheelNote.Reset();
	WheelHeld.Reset();
	bWheelStickArmed = true;
	PlayUI(TEXT("UIOpen"));
	Open(ECMScreen::PupWheel);
	// The wedge of what it is doing now, else Pet.
	const ACMPuppy::EOrder O = Pup->GetOrder();
	DefaultFocus = WedgeId(O == ACMPuppy::EOrder::Stay ? 1 : O == ACMPuppy::EOrder::Home ? 2 : 5);
	Focus = DefaultFocus;
	UE_LOG(LogCrystal, Log, TEXT("Puppy wheel: open"));
}

int32 UCMMenu::DevWheelFocus() const
{
	for (int32 I = 0; I < 7; ++I) { if (Focus == WedgeId(I)) return I; }
	return -1;
}

void UCMMenu::PointWheel()
{
	// Every held direction counts, so diagonals reach the wedges between the four arrows.
	FVector2D D(0, 0);
	for (const FKey& K : WheelHeld)
	{
		switch (ActionFor(K))
		{
		case EAction::Up: D.Y += 1.f; break;
		case EAction::Down: D.Y -= 1.f; break;
		case EAction::Right: D.X += 1.f; break;
		case EAction::Left: D.X -= 1.f; break;
		default: break;
		}
	}
	if (D.IsNearlyZero()) return;
	const float Ang = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	int32 Best = 0; float BestD = 999.f;
	for (int32 I = 0; I < 7; ++I)
	{
		const float Dd = FMath::Abs(FMath::FindDeltaAngleDegrees(Ang, WedgeAngle(I)));
		if (Dd < BestD - 0.5f) { BestD = Dd; Best = I; } // straight down sits between two wedges: the first (clockwise) wins
	}
	Focus = WedgeId(Best);
}

void UCMMenu::DrawPupWheel()
{
	APlayerController* PC = HUD.IsValid() ? HUD->GetOwningPlayerController() : nullptr;
	ACMHero* Hero = PC ? Cast<ACMHero>(PC->GetPawn()) : nullptr;
	ACMPuppy* Pup = WheelPup.Get();
	const ACMGameMode* GM = HUD.IsValid() ? HUD->GetWorld()->GetAuthGameMode<ACMGameMode>() : nullptr;
	// It closes itself: he is hit, a fight starts, he dies, the puppy goes, a dialogue opens.
	FString CloseWhy;
	if (!Hero || !Pup) CloseWhy = TEXT("gone");
	else if (Hero->IsDead()) CloseWhy = TEXT("hero down");
	else if (Hero->Health < WheelHP - 0.01f) CloseWhy = TEXT("hero hit");
	else if (Pup->IsFightNear()) CloseWhy = TEXT("fight");
	else if (FVector::Dist2D(Pup->GetActorLocation(), Hero->GetActorLocation()) > 500.f) CloseWhy = TEXT("too far");
	else if (GM && GM->IsDialogueOpen()) CloseWhy = TEXT("dialogue");
	if (!CloseWhy.IsEmpty())
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy wheel: closes (%s)"), *CloseWhy);
		Close();
		return;
	}
	WheelHP = FMath::Max(WheelHP, Hero->Health);

	const float S = Kit->Scale();
	const float CW = Kit->GetCanvas()->ClipX, CH = Kit->GetCanvas()->ClipY;
	const FVector2D C(CW * 0.5f, CH * 0.5f);
	const float R0 = 92.f * S, R1 = 270.f * S;
	const float Px2 = Kit->FontPx(2.f), Px3 = Kit->FontPx(2.6f);
	const ACMPuppy::EOrder Order = Pup->GetOrder();
	// A soft dark disc behind the ring.
	{
		TArray<FVector2D> Disc;
		for (int32 K = 0; K < 48; ++K) { const float A = K * 2.f * PI / 48.f; Disc.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R1 + 18.f * S)); }
		Kit->Poly(Disc, Fade(FLinearColor(0.02f, 0.05f, 0.1f, 0.42f)));
	}
	FString FocusNote;
	for (int32 I = 0; I < 7; ++I)
	{
		const FWedge& W = Wedges[I];
		const FName Id = WedgeId(I);
		const float Mid = WedgeAngle(I), Half = 360.f / 7.f * 0.5f - 1.6f;
		const FString Why = Pup->CmdBlocked(Hero, W.Cmd);
		const bool bOff = !Why.IsEmpty();
		const bool bCurrent = (W.Cmd == ACMPuppy::ECmd::Follow && Order == ACMPuppy::EOrder::Follow)
			|| (W.Cmd == ACMPuppy::ECmd::Stay && Order == ACMPuppy::EOrder::Stay) || (W.Cmd == ACMPuppy::ECmd::Home && Order == ACMPuppy::EOrder::Home);
		// The wedge: an annulus segment (screen Y points down, so the angle flips).
		TArray<FVector2D> Pts;
		const int32 Steps = 10;
		for (int32 K = 0; K <= Steps; ++K) { const float A = FMath::DegreesToRadians(Mid - Half + 2.f * Half * K / Steps); Pts.Add(C + FVector2D(FMath::Cos(A), -FMath::Sin(A)) * R1); }
		for (int32 K = Steps; K >= 0; --K) { const float A = FMath::DegreesToRadians(Mid - Half + 2.f * Half * K / Steps); Pts.Add(C + FVector2D(FMath::Cos(A), -FMath::Sin(A)) * R0); }
		const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(Mid)), -FMath::Sin(FMath::DegreesToRadians(Mid)));
		const FVector2D Ctr = C + Dir * (R0 + R1) * 0.5f;
		const float BoxW = 130.f * S, BoxH = 120.f * S;
		Register(Id, Ctr.X - BoxW * 0.5f, Ctr.Y - BoxH * 0.5f, BoxW, BoxH);
		const float F = FocusAnim(Id);
		FLinearColor Fill = FMath::Lerp(FLinearColor(0.1f, 0.2f, 0.3f, 0.62f), FLinearColor(0.26f, 0.55f, 0.7f, 0.85f), F);
		if (bOff) { Fill = FMath::Lerp(FLinearColor(0.08f, 0.1f, 0.13f, 0.6f), FLinearColor(0.18f, 0.22f, 0.27f, 0.75f), F); }
		Kit->Poly(Pts, Fade(Fill));
		// A thin glowing rim, brighter when focused.
		FLinearColor Edge = FMath::Lerp(FLinearColor(0.62f, 0.9f, 0.98f, 0.45f), FLinearColor(0.85f, 1.f, 1.f, 1.f), F);
		for (int32 K = 0; K + 1 < Pts.Num(); ++K)
		{
			const FVector2D A = Pts[K], B = Pts[K + 1];
			const FVector2D N = FVector2D(-(B - A).Y, (B - A).X).GetSafeNormal() * FMath::Max(1.f, 1.4f * S) * 0.5f;
			Kit->Poly({ A - N, B - N, B + N, A + N }, Fade(Edge));
		}
		const float IconPx = FMath::RoundToFloat(4.f * S);
		const float Dim = bOff ? 0.45f : 1.f;
		Kit->Icon(W.Icon, Ctr.X - IconPx * 6.f, Ctr.Y - IconPx * 6.f - 14.f * S, IconPx, Appear * Dim);
		const FLinearColor TextCol = bOff ? UCMUIKit::TextDim * FLinearColor(1, 1, 1, 0.8f) : FMath::Lerp(UCMUIKit::TextColor, FLinearColor::White, F);
		Kit->TextCentered(W.Label, Ctr.X, Ctr.Y + 30.f * S, Px2, Fade(TextCol));
		if (bCurrent)
		{
			// What it is doing now: a crystal marker at the outer edge.
			FLinearColor Ac = UCMUIKit::Accent; Ac.A = Appear;
			const FVector2D M = C + Dir * (R1 - 14.f * S);
			Kit->Diamond(M.X, M.Y, 8.f * S, Ac);
			Kit->Diamond(M.X, M.Y, 3.f * S, FLinearColor(1, 1, 1, Appear));
		}
		if (IsFocused(Id)) { FocusNote = bOff ? Why : (bCurrent ? FString(TEXT("Now")) : FString()); }
		if (!bBlockWidgets && Activated == Id)
		{
			Activated = NAME_None;
			if (bOff)
			{
				PlayUI(TEXT("UIError"));
				WheelNote = Why;
				WheelNoteTime = Now;
				UE_LOG(LogCrystal, Log, TEXT("Puppy wheel: %s greyed (%s)"), W.Label, *Why);
			}
			else
			{
				PlayUI(TEXT("UIConfirm"));
				TWeakObjectPtr<ACMPuppy> WP(Pup);
				Close();
				if (WP.IsValid()) { WP->Command(Hero, W.Cmd); }
				return;
			}
		}
	}
	// The hub: the puppy, and why the focused wedge is greyed.
	{
		TArray<FVector2D> Hub;
		for (int32 K = 0; K < 32; ++K) { const float A = K * 2.f * PI / 32.f; Hub.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R0 - 10.f * S)); }
		Kit->Poly(Hub, Fade(FLinearColor(0.06f, 0.12f, 0.2f, 0.8f)));
		Kit->TextCentered(Pup ? FString(Pup->PetName()) : FString(TEXT("Puppy")), C.X, C.Y - 26.f * S, Px3, Fade(UCMUIKit::TextColor));
		const FString Note = (Now - WheelNoteTime < 1.6f && !WheelNote.IsEmpty()) ? WheelNote : FocusNote;
		if (!Note.IsEmpty()) { Kit->TextCentered(Note, C.X, C.Y + 10.f * S, Px2, Fade(Note == TEXT("Now") ? UCMUIKit::Accent : UCMUIKit::GoldText)); }
		const FString Counts = FString::Printf(TEXT("Bones %d  Food %d"), Hero->Bones, Hero->PuppyFood);
		Kit->TextCentered(Counts, C.X, C.Y + R1 + 34.f * S, Px2, Fade(UCMUIKit::TextDim));
	}
}
