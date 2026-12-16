#include "Game/CMPup.h"

namespace CMPup
{
	// One row per ECMPupNeed, in order. Colours: warm orange, sunny yellow, green, pink.
	static const FNeedDef NeedTable[(int32)ECMPupNeed::Count] = {
		{ TEXT("Hunger"),      FLinearColor(1.f, 0.66f, 0.3f),  FLinearColor(0.88f, 0.42f, 0.12f), 80.f, 1.2f },
		{ TEXT("Playfulness"), FLinearColor(1.f, 0.9f, 0.4f),   FLinearColor(0.9f, 0.68f, 0.15f),  70.f, 1.5f },
		{ TEXT("Energy"),      FLinearColor(0.55f, 1.f, 0.55f), FLinearColor(0.2f, 0.72f, 0.3f),   90.f, 0.6f },
		{ TEXT("Love"),        FLinearColor(1.f, 0.6f, 0.78f),  FLinearColor(0.9f, 0.3f, 0.52f),   80.f, 0.8f },
	};

	const FNeedDef& NeedDef(ECMPupNeed N)
	{
		return NeedTable[FMath::Clamp((int32)N, 0, (int32)ECMPupNeed::Count - 1)];
	}
}

float FCMPupState::Need(ECMPupNeed N) const
{
	const int32 I = (int32)N;
	return Needs.IsValidIndex(I) ? FMath::Clamp(Needs[I], 0.f, 100.f) : CMPup::NeedDef(N).Default;
}

void FCMPupState::SetNeed(ECMPupNeed N, float V)
{
	const int32 I = (int32)N;
	if (I < 0 || I >= (int32)ECMPupNeed::Count) return;
	while (Needs.Num() <= I) { Needs.Add(CMPup::NeedDef((ECMPupNeed)Needs.Num()).Default); }
	Needs[I] = FMath::Clamp(V, 0.f, 100.f);
}

int32 FCMPupState::XPToNextLevel() const
{
	// A little gentler than the hero's curve (20 * L^1.6): it learns from what he does.
	return FMath::RoundToInt(16.f * FMath::Pow((float)FMath::Max(1, Level), 1.5f));
}

int32 FCMPupState::MaxHP() const { return 20 + 5 * (FMath::Max(1, Level) - 1); }
int32 FCMPupState::Attack() const { return 3 + 2 * (FMath::Max(1, Level) - 1); }
int32 FCMPupState::Defense() const { return 1 + (FMath::Max(1, Level) - 1); }

int32 FCMPupState::AddXP(int32 Amount)
{
	if (Amount <= 0) return 0;
	XP += Amount;
	int32 Ups = 0;
	while (XP >= XPToNextLevel() && Level < 99)
	{
		XP -= XPToNextLevel();
		++Level;
		++Ups;
	}
	if (Ups > 0) { HP = -1.f; }
	return Ups;
}
