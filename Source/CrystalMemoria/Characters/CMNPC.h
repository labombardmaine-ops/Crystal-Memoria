#pragma once

#include "CoreMinimal.h"
#include "Characters/CMCombatCharacter.h"
#include "CMNPC.generated.h"

/**
 * A friendly villager built from voxel parts. Never hostile and can't be hurt. Bobs while idle,
 * turns to face the hero when they come close, and talks when the hero interacts.
 * NPCRole picks the look and the lines: Elder, Guard, Shopkeeper, Smith, Innkeeper or Villager.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMNPC : public ACMCombatCharacter
{
	GENERATED_BODY()

public:
	ACMNPC();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	FName NPCRole = TEXT("Villager");

	/** Varies villagers' looks and lines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	int32 Variant = 0;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Rod;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Line;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Bobber;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Ripple;
	/** The fishing line as a sagging run of short segments from the rod tip to the bobber. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UProceduralMeshComponent>> LineSegs;
	/** The fishing boy's lantern on the dock, lit when he fishes late. */
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> DockLantern;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> DockLight;

	FText GetSpeakerName() const;
	TArray<FText> GetLines() const;
	/** "Item" or "Weapon" for shop keepers, otherwise none. */
	FName GetShopKind() const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void BuildBody() override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override { return false; }

private:
	UPROPERTY(Transient) TObjectPtr<class UCMSkelBody> SkelBody;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Torso;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> ArmR;

	float HomeYaw = 90.f;
	float Phase = 0.f;
};
