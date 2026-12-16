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
 * A small lit stage far from the play area with a copy of the hero on a crystal pedestal,
 * filmed by a scene capture for the Equipment tab. It only renders while shown.
 * v0.8.0 (Matt): his puppy sits beside him; the character window's pages pick who the camera
 * frames and who turns (SetSubject).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMPreviewStage : public AActor
{
	GENERATED_BODY()

public:
	ACMPreviewStage();

	/** Turns the hero and renders one frame into the render target. */
	void CaptureFrame(float DeltaRealSeconds);
	UTextureRenderTarget2D* GetTarget() const { return Target; }
	/** Who the portrait is of: 0 the hero (the puppy at his feet), 1 the puppy (close up, the hero behind). */
	void SetSubject(int32 InSubject) { Subject = InSubject; }
	int32 GetSubject() const { return Subject; }
	/** Hides the puppy copy (no puppy in this world yet). */
	void SetPuppyShown(bool bShown);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Stage;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> KeyLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> RimLight;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Target;
	UPROPERTY(Transient) TObjectPtr<ACMHero> Model;
	UPROPERTY(Transient) TObjectPtr<ACMPuppy> PupModel;
	/** Fixed facings (180 faces the camera): a three-quarter view each. */
	float Yaw = 200.f;
	float PupYaw = 215.f;
	int32 Subject = 0;
	/** 0 framing the hero .. 1 framing the puppy (eased). */
	float Blend = 0.f;
	bool bFirstFrame = true;
};
