#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
#include "CMDayNight.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UBoxComponent;
class APostProcessVolume;

/**
 * The day: the hour (kept in the game instance, so it carries across areas and into saves)
 * moves the sun and a voxel moon across the sky, shifts the light from dawn gold to noon
 * white to dusk orange to blue moonlight, and fades in a field of voxel stars at night.
 * Voxel clouds drift high overhead and purple snow-capped mountains ring the horizon.
 * Lamps, house doors and villagers ask it whether it is night.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMDayNight : public AActor
{
	GENERATED_BODY()

public:
	/** Dev (overhead pictures): hides the drifting clouds and their shadows, or brings them back. */
	void SetCloudsHidden(bool bHide);

	ACMDayNight();

	/** One whole day (24 game hours) lasts this many real minutes. */
	static constexpr float RealMinutesPerDay = 24.f;
	/** Shops lock their doors from ShopsClose to ShopsOpen (24-hour clock). */
	static constexpr float ShopsClose = 22.f;
	static constexpr float ShopsOpen = 6.f;

	/** Hour of the day, 0..24. */
	static float GetHour(const UObject* WorldContext);
	static void SetHour(const UObject* WorldContext, float Hour);
	/** 0 in daylight, 1 in full night, easing through dusk and dawn. */
	static float GetNight(const UObject* WorldContext);
	/** Lamps burn from dusk to dawn (with a little spread per lamp from Offset). */
	static float LampAmount(const UObject* WorldContext, float Offset = 0.f);
	static bool AreShopsOpen(const UObject* WorldContext);
	/** "9:30 PM". */
	static FString FormatHour(float Hour);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void FindLights();
	void BuildSky();
	void Apply(float Hour);

	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(Transient) TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Post;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	/** Stars and the moon disc stay centered on the camera. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> SkyDome;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Stars;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> MoonDisc;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mountains;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Clouds;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MoonMID;

	FVector MapCenter = FVector::ZeroVector;
	float MapRadius = 4000.f;
	TArray<FVector> CloudVel;
	float BaseExposure = 0.6f;
	float LastSkyCapture = -100.f;
	float LastCaptureHour = -100.f;
	/** The world material parameters ("Daylight"), set every tick. */
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> WorldMPC;
};

/**
 * A house's front door, shut and locked at night (shops from 10 PM to 6 AM, homes once their
 * owners turn in). Never closes on a hero standing inside. A "Closed" board hangs on shop doors.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMHouseDoor : public AActor, public ICMInteractable
{
	GENERATED_BODY()

public:
	ACMHouseDoor();
	/** Set before spawning finishes: true for shops, the house's inside rectangle (world XY). */
	bool bShop = false;
	FBox2D Inside;
	/** Door width and height in cm (along the wall, up from the floor). */
	float Width = 100.f, Height = 250.f;

	bool IsShut() const { return bShut; }

	virtual FText GetInteractVerb() const override;
	virtual float GetInteractRange() const override { return 150.f; }
	virtual FVector GetInteractPoint() const override { return GetActorLocation() + FVector(0, 0, 120.f); }
	virtual bool CanInteract(const ACMHero* Hero) const override { return bShut; }
	virtual void Interact(ACMHero* Hero) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	bool bShut = false;
	float Swing = 0.f; // 0 open .. 1 shut
	float NextShake = 0.f;
};
