#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CMSlippery.generated.h"

/**
 * Marks a patch of ground as slippery (v0.8.0): a disc of Radius around the component, HalfHeight
 * up and down. Put it on anything (a puddle, a decal, an icy floor, a volume). The hero may slip
 * when he walks or runs into one: SlipChance per patch entered, then no slip for Cooldown seconds.
 * The puppy never slips. Patches register themselves, so finding them costs no actor search.
 */
UCLASS(ClassGroup = (CrystalMemoria), meta = (BlueprintSpawnableComponent))
class CRYSTALMEMORIA_API UCMSlipperyComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Slippery") float Radius = 40.f;
	UPROPERTY(EditAnywhere, Category = "Slippery") float HalfHeight = 30.f;
	UPROPERTY(EditAnywhere, Category = "Slippery") float SlipChance = 0.25f;
	UPROPERTY(EditAnywhere, Category = "Slippery") float Cooldown = 6.f;
	UPROPERTY(EditAnywhere, Category = "Slippery") bool bSlippery = true;

	bool Contains(const FVector& Feet) const;
	static const TArray<TWeakObjectPtr<UCMSlipperyComponent>>& All();

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
};
