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
 */
UCLASS()
class CRYSTALMEMORIA_API ACMMemoryCrystal : public AActor
{
	GENERATED_BODY()

public:
	ACMMemoryCrystal();

	void Activate(ACMHero* Hero);

	/** Where the hero reappears after falling: just south of the pedestal (toward the camera). */
	FVector GetRespawnLocation() const { return GetActorLocation() + FVector(0, 220.f, 100.f); }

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
};
