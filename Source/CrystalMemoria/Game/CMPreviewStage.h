#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMPreviewStage.generated.h"

class ACMHero;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UProceduralMeshComponent;
class UPointLightComponent;
class ACMPuppy;

/**
 * A small lit stage far from the play area, filmed by a scene capture for the character window on
 * the Equipment and Items tabs. It only renders while shown.
 *
 * v0.8.0 (Matt): a full stone floor (no pedestal). Hiro stands on the left turned toward the camera
 * and his pet; the active pet stands beside him; every other pet sits further back in the shade. All
 * of them play their idles (the pets in the back their Sit). Picking another pet (SetActivePet) walks
 * the active one away to its left and round to the back, and the new one walks forward to his side.
 * The character window's pages pick who the camera frames (SetSubject).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMPreviewStage : public AActor
{
	GENERATED_BODY()

public:
	ACMPreviewStage();

	/** Moves everyone along and renders one frame into the render target. */
	void CaptureFrame(float DeltaRealSeconds);
	UTextureRenderTarget2D* GetTarget() const { return Target; }
	/** Who the portrait is of: 0 the hero and his pets (wide), 1 the pets (close, the hero out of shot). */
	void SetSubject(int32 InSubject) { Subject = InSubject; }
	int32 GetSubject() const { return Subject; }
	/** Hides the pet copies (no pet in this world yet). */
	void SetPuppyShown(bool bShown);
	/** The pet beside him (ECMPet). The first call places everyone; later ones walk the swap. */
	void SetActivePet(int32 Pet);
	int32 GetActivePet() const { return ActivePet; }
	/** A swap is still walking (tests). */
	bool IsPetSwapping() const;
	/** Tests: where a pet copy stands, in stage space, and whether it is in the front spot. */
	FVector PetSpotForTest(int32 Pet) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Stage;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> KeyLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> RimLight;
	/** v0.8.0 (Matt): the only light the back row gets besides the sky (lighting channel 1: no sun). */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> ShadeLight;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Target;
	UPROPERTY(Transient) TObjectPtr<ACMHero> Model;
	/** One copy of every pet, by ECMPet. */
	UPROPERTY(Transient) TArray<TObjectPtr<ACMPuppy>> PetModels;

	struct FStagePet
	{
		FVector Pos = FVector::ZeroVector;   // stage space, feet
		float Yaw = 200.f;
		TArray<FVector> Path;                // waypoints still to walk
		FName Clip;                          // what it plays now
		float Bright = 0.1f;
		int32 Shaded = -1;                   // -1 not set yet, 0 lit, 1 in the shade
	};
	TArray<FStagePet> Pets;
	int32 ActivePet = -1;
	bool bPetsShown = true;
	/** Back-row slot of a pet that is not active (0 nearest). */
	int32 BackSlotOf(int32 Pet) const;
	static FVector FrontSpot();
	static FVector BackSpot(int32 Slot);
	void TickPets(float Dt);

	/** Which way Hiro faces, as his own BodyYaw (world yaw with his actor at 0, as in play: 180 faces
	 *  the camera). 145 is three-quarters toward it, turned in toward his pet on the right. (Turning
	 *  the actor instead added his BodyYaw of 90 on top: the PC's pictures showed his back.) */
	float Yaw = 145.f;
	int32 Subject = 0;
	/** 0 framing the hero .. 1 framing the pets (eased). */
	float Blend = 0.f;
	bool bFirstFrame = true;
};
