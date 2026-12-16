// v0.8.0 (Matt): the puppy's needs (Hunger, Playfulness, Energy, Love) and level, kept on the hero
// (ACMHero::PupStats). Needs wear down with play time and come back from food, games and tricks,
// petting and snuggles, and rest. Worn out, it goes home to rest on its own; the character window's
// Call brings it back once it has rested. After a fight, when it stops hiding, it brings him the
// coins (and hearts, while he is hurt) lying about.
#include "Characters/CMPuppy.h"
#include "Characters/CMHero.h"
#include "Combat/CMPickup.h"
#include "CrystalMemoria.h"
#include "Game/CMGameMode.h"
#include "Game/CMMenu.h"
#include "Game/CMPlayerController.h"
#include "Game/CMSfx.h"
#include "Effects/CMVoxelFX.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	/** Above this speed it is running (the clips' walk/run switch). */
	constexpr float CareRunFrom = 330.f, CareRunSpeed = 560.f;
	/** How far from him (and from where it hid) it will go for a coin, and how long it keeps at it. */
	constexpr float GatherReach = 1100.f, GatherTime = 16.f;

	void CareMessage(const AActor* A, const FString& Text, float Seconds = 4.f)
	{
		if (ACMGameMode* GM = A && A->GetWorld() ? A->GetWorld()->GetAuthGameMode<ACMGameMode>() : nullptr) { GM->ShowMessage(FText::FromString(Text), Seconds); }
	}
}

void ACMPuppy::AddNeed(ECMPupNeed N, float Delta)
{
	if (ACMHero* H = Hero.Get()) { H->PupStats.AddNeed(N, Delta); }
}

void ACMPuppy::GainXP(ACMHero* H, int32 Amount, const TCHAR* Why)
{
	if (!H || Amount <= 0 || bPreviewModel) return;
	const int32 Ups = H->PupStats.AddXP(Amount);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: +%d EXP (%s), level %d, %d / %d"), Amount, Why, H->PupStats.Level, H->PupStats.XP, H->PupStats.XPToNextLevel());
	if (Ups > 0)
	{
		CareMessage(this, FString::Printf(TEXT("Puppy grew to level %d!"), H->PupStats.Level));
		if (!bAway) { ResetReactions(); React(TEXT("Celebrate"), 0.f, TEXT("level up")); for (int32 I = 0; I < 3; ++I) { SpawnHeart(); } }
	}
}

FString ACMPuppy::StatusLine() const
{
	const ACMHero* H = Hero.Get();
	if (Order == EOrder::Home)
	{
		const bool bTired = H && H->PupStats.bTiredHome;
		if (Activity == EAct::GoHome) return bTired ? TEXT("Worn out, heading home") : TEXT("Heading home");
		return bTired ? TEXT("Resting at home") : TEXT("At home");
	}
	if (Order == EOrder::Stay) return TEXT("Staying put");
	switch (Activity)
	{
	case EAct::Cover: return TEXT("Hiding from the fight");
	case EAct::Gather: return TEXT("Gathering coins");
	case EAct::Fetch: case EAct::Chase: case EAct::TailShow: return TEXT("Playing");
	case EAct::Eat: case EAct::Chew: return TEXT("Eating");
	case EAct::Snuggle: return TEXT("Snuggled up");
	case EAct::Swim: return TEXT("Swimming");
	default: break;
	}
	if (Mode == EMode::Sleep) return TEXT("Napping");
	return TEXT("Following you");
}

// ---------------------------------------------------------------------------------------------
// Needs
// ---------------------------------------------------------------------------------------------

void ACMPuppy::TickNeeds(ACMHero* H, float Dt)
{
	if (!H || bPreviewModel || Dt <= 0.f) return;
	FCMPupState& S = H->PupStats;
	const float Min = Dt / 60.f;
	for (int32 I = 0; I < CMPup::NeedCount(); ++I)
	{
		const ECMPupNeed N = (ECMPupNeed)I;
		S.AddNeed(N, -CMPup::NeedDef(N).DecayPerMinute * Min);
	}
	// Energy: rest brings it back (and stops the slow drain); running costs a little more.
	float Rest = 0.f;
	if (bAway || IsAtHomeSpot()) { Rest = CMPup::HomeEnergy; }
	else if (IsSnuggling()) { Rest = CMPup::SnuggleEnergy; S.AddNeed(ECMPupNeed::Love, CMPup::SnuggleLove * Min); }
	else if (Mode == EMode::Sleep || Mode == EMode::LieDown) { Rest = CMPup::NapEnergy; }
	if (Rest > 0.f)
	{
		if (S.Need(ECMPupNeed::Hunger) < CMPup::LowBelow) { Rest *= 0.5f; } // hungry, it rests badly
		S.AddNeed(ECMPupNeed::Energy, (Rest + CMPup::NeedDef(ECMPupNeed::Energy).DecayPerMinute) * Min);
	}
	else if (Speed > CareRunFrom) { S.AddNeed(ECMPupNeed::Energy, -CMPup::RunEnergy * Min); }

	// Worn out: it goes home to rest (never in the middle of a fight, a snuggle or his arms).
	if (S.Need(ECMPupNeed::Energy) < CMPup::TiredBelow && Order != EOrder::Home && !bFightNear && !bHolding && !bAway
		&& Activity != EAct::Cover && Activity != EAct::Snuggle && Activity != EAct::Swim && !IsBeingPetted() && !H->IsDead())
	{
		GoHomeTired(H);
		return;
	}

	// Now and then, while it just follows, it lets him know what it is missing most.
	if (Activity == EAct::None && Order == EOrder::Follow && !bFightNear)
	{
		NeedNagClock += Dt;
		if (NeedNagClock >= NextNeedNag)
		{
			NeedNagClock = 0.f;
			NextNeedNag = FMath::FRandRange(50.f, 80.f);
			ECMPupNeed Low = ECMPupNeed::Count;
			float LowV = CMPup::LowBelow;
			for (int32 I = 0; I < CMPup::NeedCount(); ++I)
			{
				if (S.Need((ECMPupNeed)I) < LowV) { LowV = S.Need((ECMPupNeed)I); Low = (ECMPupNeed)I; }
			}
			if (Low != ECMPupNeed::Count)
			{
				const FName Clip = Low == ECMPupNeed::Play ? FName(TEXT("PlayBow")) : Low == ECMPupNeed::Energy ? FName(TEXT("Yawn")) : FName(TEXT("Whimper"));
				React(Clip, 30.f, *FString::Printf(TEXT("low %s"), CMPup::NeedDef(Low).Label), true);
			}
		}
	}
}

void ACMPuppy::GoHomeTired(ACMHero* H)
{
	if (Activity != EAct::None) { EndActivity(H, false); }
	if (const ACMPlayerController* PC = Cast<ACMPlayerController>(H->GetController()))
	{
		if (UCMMenu* M = PC->GetMenu(); M && M->IsPupWheelOpen()) { M->Close(); }
	}
	H->PupStats.bTiredHome = true;
	SetupHome();
	SetOrder(EOrder::Home, H);
	React(TEXT("Yawn"), 0.f, TEXT("worn out"));
	StartActivity(EAct::GoHome, H);
	CareMessage(this, TEXT("Puppy is worn out and heads home to rest."), 5.f);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: worn out (Energy %.0f), going home to rest"), H->PupStats.Need(ECMPupNeed::Energy));
}

FString ACMPuppy::CallBlocked(const ACMHero* H) const
{
	// Home, staying put, or off somewhere (a game, gathering, too far behind): a whistle brings it.
	if (!H || H->IsDead()) return TEXT("Not now");
	if (bFightNear) return TEXT("Not during a fight");
	if (Order == EOrder::Home && H->PupStats.bTiredHome && H->PupStats.Need(ECMPupNeed::Energy) < CMPup::CallFromEnergy)
	{
		return FString::Printf(TEXT("Resting - back at %d%% Energy"), FMath::RoundToInt(CMPup::CallFromEnergy));
	}
	return FString();
}

void ACMPuppy::Call(ACMHero* H)
{
	const FString Why = CallBlocked(H);
	if (!Why.IsEmpty()) { UE_LOG(LogCrystal, Log, TEXT("Puppy: Call refused (%s)"), *Why); return; }
	UE_LOG(LogCrystal, Log, TEXT("Puppy: called back (%s)"), Order == EOrder::Home ? TEXT("from home") : Order == EOrder::Stay ? TEXT("from a Stay") : *ActivityName().ToString());
	Command(H, ECmd::Follow);
}

// ---------------------------------------------------------------------------------------------
// After a fight: coins and hearts
// ---------------------------------------------------------------------------------------------

ACMPickup* ACMPuppy::FindGatherTarget(const ACMHero* H) const
{
	if (!H) return nullptr;
	const FVector HF = HeroFeet(H);
	const FVector Me = GetActorLocation();
	const bool bHurt = H->Health < H->MaxHealth - 0.5f;
	ACMPickup* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<ACMPickup> It(GetWorld()); It; ++It)
	{
		ACMPickup* P = *It;
		if (P->IsActorBeingDestroyed() || GatherSkip.Contains(P)) continue;
		if (P->Type != ECMPickupType::Gold && !(P->Type == ECMPickupType::Heart && bHurt)) continue;
		const FVector At = P->GetActorLocation();
		if (FVector::Dist2D(At, HF) > GatherReach || FVector::Dist2D(At, HF) < 140.f) continue; // right by him: it comes to him anyway
		if (FMath::Abs(At.Z - Me.Z) > 160.f) continue;
		const FVector Ground(At.X, At.Y, Me.Z);
		if (IsWaterAt(Ground) || IsDeepAt(Ground)) continue;
		const float D = FVector::Dist2D(At, Me);
		if (D < BestD) { BestD = D; Best = P; }
	}
	return Best;
}

bool ACMPuppy::StartGatherForTest(ACMHero* H)
{
	if (!H) return false;
	GatherSkip.Reset();
	ACMPickup* First = FindGatherTarget(H);
	if (!First) return false;
	if (Activity != EAct::None) { EndActivity(H, false); }
	Activity = EAct::Gather;
	Phase = 0; ActTime = PhaseTime = 0.f; StuckTime = 0.f;
	GatherTarget = First;
	return true;
}

void ACMPuppy::TickGather(ACMHero* H, float Dt)
{
	auto Done = [&](const TCHAR* Why)
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy: gathering done (%s), %d brought"), Why, GatheredForTest);
		GatherTarget.Reset();
		GatherSkip.Reset();
		EndActivity(H, true);
	};
	if (bFightNear) { Done(TEXT("another fight")); return; }
	if (ActTime > GatherTime) { Done(TEXT("time")); return; }
	ACMPickup* P = GatherTarget.Get();
	if (!P || P->IsActorBeingDestroyed())
	{
		P = FindGatherTarget(H);
		GatherTarget = P;
		StuckTime = 0.f;
		if (!P) { Done(TEXT("nothing left")); return; }
	}
	const FVector At = P->GetActorLocation();
	const FVector Ground(At.X, At.Y, GetActorLocation().Z);
	if (StepToward(Ground, CareRunSpeed, Dt, 30.f) || FVector::Dist2D(At, GetActorLocation()) < 45.f)
	{
		// Snapped up and brought to him (it counts at once: the coin is his).
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(At, 4, 25.f, 3.f, 0.3f); }
		P->CollectFor(H);
		++GatheredForTest;
		GainXP(H, 1, TEXT("brought a coin"));
		GatherTarget.Reset();
		StuckTime = 0.f;
		return;
	}
	if (StuckTime > 1.5f)
	{
		UE_LOG(LogCrystal, Log, TEXT("Puppy: can't reach a pickup, leaves it"));
		GatherSkip.Add(P);
		GatherTarget.Reset();
		StuckTime = 0.f;
	}
}
