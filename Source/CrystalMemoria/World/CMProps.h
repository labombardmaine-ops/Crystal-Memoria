#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMProps.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;

/**
 * A village lamp post: a stone foot, a dark wooden post and an iron lantern hanging from a
 * crossbar, with emissive flame voxels inside and a warm, gently flickering light (small radius,
 * no shadows, so it stays cheap).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMLampPost : public AActor
{
	GENERATED_BODY()
public:
	ACMLampPost();
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Post;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Flame;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlameMaterial;
	float Time = 0.f;
};

/** A wooden shop sign hanging from an iron bracket, painted with a symbol (Potion or SwordShield). */
UCLASS()
class CRYSTALMEMORIA_API ACMShopSign : public AActor
{
	GENERATED_BODY()
public:
	ACMShopSign();
	/** "Item" (potion) or "Weapon" (sword and shield); set before BeginPlay. */
	FName Kind = TEXT("Item");
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Bracket;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> SwingPivot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Board;
	float Time = 0.f;
};
