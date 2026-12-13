#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMThicket.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UBoxComponent;

/**
 * v0.7.1: foliage that hides a secret: a big leafy tree (Kind 0) or a bush (Kind 1). It blocks
 * the view, not the way (only a tree's trunk is solid), and it fades out of the way while the
 * hero is right next to it.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMThicket : public AActor
{
	GENERATED_BODY()
public:
	ACMThicket();
	int32 Kind = 0;
	uint32 Seed = 1;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> VoxelMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FadeMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FadeMID;
	float Fade = 0.f;
	float Reach = 200.f;
};
