#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMChimneySmoke.generated.h"

/**
 * v0.8 pass 2: lazy voxel smoke from the town's house chimneys (the ones Matt's map shows
 * smoking). One actor drives every chimney: soft grey puffs rise, drift with the breeze and fade.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMChimneySmoke : public AActor
{
	GENERATED_BODY()
public:
	ACMChimneySmoke();
	/** World positions of the chimney tops (set before BeginPlay). */
	TArray<FVector> Tops;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	TArray<float> Timers;
};
