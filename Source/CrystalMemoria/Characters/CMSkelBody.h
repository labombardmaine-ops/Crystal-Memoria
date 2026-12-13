#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "CMSkelBody.generated.h"

/**
 * A rounded, skinned body that follows a character's voxel part rig.
 *
 * The part rig keeps running every animation; its body parts are hidden and, after the owner has
 * ticked, each part's transform (relative to the rig's root) is copied onto the bone of the same
 * name. Props attached to the parts (swords, staffs, rods) stay visible and keep following them.
 */
UCLASS(ClassGroup = (CrystalMemoria))
class CRYSTALMEMORIA_API UCMSkelBody : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	UCMSkelBody();

	/** Creates the body on Owner under RigRoot, or returns null when the mesh asset is missing. */
	static UCMSkelBody* Create(AActor* Owner, USceneComponent* RigRoot, const TCHAR* MeshPath, UMaterialInterface* Material);

	/** Drive the bone named Bone from Part (and hide Part while the body is shown). */
	void Bind(FName Bone, USceneComponent* Part);

	/** Show the skinned body (true) or the classic voxel parts (false). */
	void SetShown(bool bOn);
	bool IsShown() const { return bShown; }

	/** Copy the parts onto the bones now. */
	void Sync();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FDriver { FName Bone; TWeakObjectPtr<USceneComponent> Part; };
	TArray<FDriver> Drivers;
	TWeakObjectPtr<USceneComponent> Root;
	bool bShown = true;
};
