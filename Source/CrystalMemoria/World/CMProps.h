#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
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

/** A lantern hanging from a house's ceiling: lit after dark until bedtime (homes) or closing (shops). */
UCLASS()
class CRYSTALMEMORIA_API ACMHouseLamp : public AActor
{
	GENERATED_BODY()
public:
	ACMHouseLamp();
	bool bShop = false;
	/** Window glow panels (corner location and yaw), lit with the lamp so the windows shine at night. */
	TArray<FTransform> Windows;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Flame;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlameMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Glows;
	float Time = 0.f, On = 0.f;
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

/**
 * A carved wooden signpost: a post with a pointed arrow board, a little hanging lantern, vines
 * and flowers at its foot. Reading it (A / E) shows its directions in a speech bubble.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMSignpost : public AActor, public ICMInteractable
{
	GENERATED_BODY()
public:
	ACMSignpost();
	/** Pages of text shown when read; set before BeginPlay. */
	TArray<FText> Lines;
	/** Which way the arrow board points (degrees, world yaw). */
	float ArrowYaw = 0.f;

	virtual FText GetInteractVerb() const override { return NSLOCTEXT("CM", "VerbRead", "Read"); }
	virtual FVector GetInteractPoint() const override { return GetActorLocation(); }
	virtual void Interact(ACMHero* Hero) override;
	/** Height of the top of the board above the ground (for the prompt). */
	static constexpr float TopHeight = 175.f;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Board;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Lantern;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPointLightComponent> Light;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UBoxComponent> Blocker;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> FlameMID;
	float Phase = 0.f;
};


/**
 * The crystal guardian: a weathered stone knight studded with glowing crystals, kneeling on a
 * mossy plinth in a hidden corner. Praying at it (once per journey) grants one extra attribute
 * raise, chosen on the level-up panel; afterwards its crystals dim to a faint glow.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMGuardianStatue : public AActor, public ICMInteractable
{
	GENERATED_BODY()
public:
	ACMGuardianStatue();
	/** Save flag ("Statue_Meadow_9_67"); set before BeginPlay. */
	FName Flag;

	virtual FText GetInteractVerb() const override { return NSLOCTEXT("CM", "VerbPray", "Pray"); }
	virtual FVector GetInteractPoint() const override { return GetActorLocation() + GetActorForwardVector() * 90.f + FVector(0, 0, 60.f); }
	virtual float GetInteractRange() const override { return 200.f; }
	virtual bool CanInteract(const ACMHero* Hero) const override { return !bUsed; }
	virtual void Interact(ACMHero* Hero) override;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Stone;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Crystals;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPointLightComponent> Light;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UBoxComponent> Blocker;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> GlowMID;
	bool bUsed = false;
	float Glow = 1.f;
	float BlessTime = -1.f;
	float Phase = 0.f;
	float SparkTimer = 0.f;
	TWeakObjectPtr<ACMHero> Blessed;
};
