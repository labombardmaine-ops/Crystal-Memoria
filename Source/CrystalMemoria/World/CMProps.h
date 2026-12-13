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

