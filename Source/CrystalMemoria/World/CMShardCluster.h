#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
#include "CMShardCluster.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class ACMHero;

/**
 * A little cluster of crystal spikes growing out of the meadow. Gathering it (Interact, or a sword
 * hit) breaks off one to three Crystal Shards with a chime and a sparkle; what is left is a dull
 * stub. Clusters grow back whenever the area is entered again.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMShardCluster : public AActor, public ICMInteractable
{
	GENERATED_BODY()
public:
	ACMShardCluster();
	uint32 Seed = 1;

	virtual FText GetInteractVerb() const override;
	virtual float GetInteractRange() const override { return 150.f; }
	virtual FVector GetInteractPoint() const override { return GetActorLocation() + FVector(0, 0, 40.f); }
	virtual bool CanInteract(const ACMHero* Hero) const override { return !bGathered; }
	virtual void Interact(ACMHero* Hero) override { Gather(Hero); }

	/** Breaks off the shards for the hero. Returns false when it was already gathered. */
	bool Gather(ACMHero* Hero);
	bool IsGathered() const { return bGathered; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void BuildMesh();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	bool bGathered = false;
	float Time = 0.f;
};
