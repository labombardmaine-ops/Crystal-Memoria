#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "CMGameInstance.generated.h"

/** The hero's progress, carried across level travel. */
USTRUCT()
struct FCMHeroState
{
	GENERATED_BODY()

	UPROPERTY() bool bValid = false;
	UPROPERTY() int32 Level = 1;
	UPROPERTY() int32 XP = 0;
	UPROPERTY() int32 Gold = 0;
	UPROPERTY() float Health = 0.f;
	UPROPERTY() float MaxHealth = 0.f;
	UPROPERTY() float MP = 0.f;
	UPROPERTY() float MaxMP = 0.f;
	UPROPERTY() float Attack = 0.f;
	UPROPERTY() float ChargeSpeed = 1.f;
	UPROPERTY() int32 TotalXP = 0;
	UPROPERTY() int32 Potions = 0;
};

/** Lives for the whole session: remembers where the hero came from, their stats and the last Memory Crystal. */
UCLASS()
class CRYSTALMEMORIA_API UCMGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	/** Map name of the area the hero just left (picks the "Entry_<Area>" spawn on arrival). */
	UPROPERTY() FName CameFromArea;

	UPROPERTY() FCMHeroState HeroState;

	/** Area and location of the last Memory Crystal touched (respawn point while in that area). */
	UPROPERTY() FString CrystalArea;
	UPROPERTY() FVector CrystalRespawn = FVector::ZeroVector;
};
