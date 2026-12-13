#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMPreviewStage.generated.h"

class ACMHero;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UProceduralMeshComponent;
class UPointLightComponent;

/**
 * A small lit stage far from the play area with a copy of the hero on a crystal pedestal,
 * filmed by a scene capture for the Equipment tab. It turns slowly and only renders while shown.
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
	float Yaw = 200.f;
};
