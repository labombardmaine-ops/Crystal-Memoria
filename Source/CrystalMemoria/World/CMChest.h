#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMChest.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;
class UPointLightComponent;
class ACMHero;

/**
 * A wooden treasure chest with gold bands. Opening it (E / A) swings the lid up with a burst of
 * golden sparkles and gives gold and potions. Opened chests are remembered per journey and in
 * save files, so they stay open.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMChest : public AActor
{
	GENERATED_BODY()

public:
	ACMChest();

	/** Unique id ("Meadow_12_30"); set before BeginPlay. */
	FName ChestId;
	int32 GoldReward = 40;
	int32 PotionReward = 1;

	bool IsOpened() const { return bOpened; }
	void Open(ACMHero* Hero);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Base;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> LidPivot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Lid;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	bool bOpened = false;
	float OpenTime = -1.f;
	float SparkleTimer = 0.f;
};
