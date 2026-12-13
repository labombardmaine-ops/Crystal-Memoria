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
	/** The big boss chest: larger, royal purple and gold, opened with a little ceremony, and it
	 *  holds an item ("Boots") instead of gold. bPopIn: it has just appeared (grows in). */
	bool bBossChest = false;
	FName ItemReward;
	bool bPopIn = false;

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
	float PopTime = -1.f;
	bool bGaveItem = false, bFinished = false;
	TWeakObjectPtr<ACMHero> Opener;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> ItemMesh;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> CineCam;
	void TickBossOpen(float DeltaSeconds);
};

/**
 * The magic ring that gathers where a boss fell: glowing voxels circle in from the edge of the
 * arena to the middle, rising, then a flash of light leaves the boss chest behind.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMMagicRing : public AActor
{
	GENERATED_BODY()
public:
	ACMMagicRing();
	/** Where the chest appears and its id; set before spawning finishes. */
	FName ChestId;
	float Radius = 900.f;
protected:
	virtual void Tick(float DeltaSeconds) override;
private:
	float Age = 0.f;
	bool bFlashed = false;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPointLightComponent> Light;
};
