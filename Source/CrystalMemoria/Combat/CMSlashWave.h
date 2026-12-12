#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMSlashWave.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

/** Memory Charge release: a crystal crescent that flies forward and cuts through enemies. */
UCLASS()
class CRYSTALMEMORIA_API ACMSlashWave : public AActor
{
	GENERATED_BODY()

public:
	ACMSlashWave();
	void Setup(int32 InStage, float InAttack);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;

	int32 Stage = 1;
	float AttackPower = 6.f;
	float Speed = 1500.f;
	float Range = 600.f;
	float HalfWidth = 60.f;
	float Traveled = 0.f;
	TSet<TWeakObjectPtr<AActor>> Victims;
};
