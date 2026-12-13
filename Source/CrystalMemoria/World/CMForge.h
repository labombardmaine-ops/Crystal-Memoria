#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMForge.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UAudioComponent;

/**
 * v0.7.1: the smith's forge, built onto the north wall of the weapon shop. Inside, a stone hearth
 * with a glowing coal bed, bellows, a quench barrel and a tool rack; outside, the forge's back and
 * a stone chimney that puffs voxel smoke. Hot while the shop is open, banked low after closing.
 * The actor sits on the outer face of the north wall at floor level, +Y pointing into the shop.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMForge : public AActor
{
	GENERATED_BODY()
public:
	ACMForge();
	/** Height of the chimney top above the floor, in voxels (set before FinishSpawning). */
	int32 ChimneyTopZ = 40;
	/** Wall thickness in voxels (the hearth stands just inside it). */
	int32 WallT = 2;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Coals;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoalMID;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> FireLoop;
	float Time = 0.f;
	float Heat = 1.f;
	float SmokeTimer = 0.f, EmberTimer = 0.f, ClinkTimer = 3.f;
	FVector ChimneyTop, CoalPoint;
};
