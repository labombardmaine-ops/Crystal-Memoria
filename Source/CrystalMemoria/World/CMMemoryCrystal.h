#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMMemoryCrystal.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UBoxComponent;
class ACMHero;

/**
 * A tall glowing crystal on a stone pedestal, spawned on 'Y' tiles. Touching it fully restores
 * the hero and makes it the respawn point while in this area.
 *
 * v0.8.0 waystation (bWaystation, map spawn "Waystation X Y"): a smaller one out in the wild. It
 * stands dim and still until the hero first touches it; from then on (its Flag is kept in the
 * save's world flags) it glows and spins like the town's, and works the same way.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMMemoryCrystal : public AActor
{
	GENERATED_BODY()

public:
	ACMMemoryCrystal();

	void Activate(ACMHero* Hero);

	/** Where the hero reappears after falling: just south of the pedestal (toward the camera). */
	FVector GetRespawnLocation() const { return GetActorLocation() + RespawnOffset(bWaystation); }
	/** The respawn spot relative to a crystal's base (ACMArea::GetRestSpots uses it too). */
	static FVector RespawnOffset(bool bSmall) { return bSmall ? FVector(0, 150.f, 100.f) : FVector(0, 220.f, 100.f); }

	/** v0.8.0: a small waystation crystal (set before spawning), and its world flag once woken. */
	UPROPERTY(EditAnywhere) bool bWaystation = false;
	UPROPERTY(EditAnywhere) FName Flag;
	/** A waystation that has been found and touched (the town crystal is always awake). */
	bool IsAwake() const { return bAwake; }
	/** The crystal's turn so far, degrees (tests). */
	float GetSpin() const { return Spin; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> CrystalPivot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Pedestal;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Crystal;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;

	float Time = 0.f;
	float Burst = 0.f;
	bool bAwake = true;
	float Wake = 1.f;      // 0 dormant .. 1 fully awake (eases up after the first touch)
	float Spin = 0.f;      // current yaw of the crystal
	void BuildCrystal(bool bLit);
};
