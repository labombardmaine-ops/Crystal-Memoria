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

	/**
	 * A spring bone (hair tufts, a hem): it trails behind when Parent moves or turns and settles.
	 * Reach is how far from the pivot the tracked tip sits (cm, negative for something that hangs).
	 */
	void AddSpring(FName Bone, USceneComponent* Parent, float Reach, float Freq = 4.f, float Damp = 0.35f, float MaxDeg = 22.f);
	/** Bone (already driven by a part) also takes Frac of the spring bone Spring's sway, about the
	 *  spring's pivot (the fringe locks ride the soft hair they sit in). Both share a parent bone. */
	void AddSpringFollower(FName Bone, FName Spring, float Frac);
	/** Tests: how far a spring bone is tilted off its parent right now, in degrees. */
	float SpringTiltDegForTest(FName Bone) const;
	/** An extra turn for a spring bone (from an animation clip); the spring sways on top of it. */
	void SetSpringOffset(FName Bone, const FRotator& Offset);

	/** Swaps in another skinned mesh built on the same bones (an armor variant). */
	bool SwapMesh(const TCHAR* MeshPath);

	/** Show the skinned body (true) or the classic voxel parts (false). */
	void SetShown(bool bOn);
	bool IsBodyShown() const { return bShown; }

	/** Copy the parts onto the bones now. */
	void Sync();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Puts the actor's body material on this mesh through an instance of its own with the voxel-look
	 *  mesher data turned off (VoxelData 0), mirroring the actor's Flash / FlashColor / BodyBrightness. */
	void SetBodyMaterial(UMaterialInterface* Material);

private:
	void CopyFlash();
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Own;
	TWeakObjectPtr<class UMaterialInstanceDynamic> Source;
	struct FDriver { FName Bone; TWeakObjectPtr<USceneComponent> Part; };
	TArray<FDriver> Drivers;
	struct FSpring
	{
		int32 Index = INDEX_NONE; TWeakObjectPtr<USceneComponent> Parent; FTransform Ref;
		float Reach = 20.f, Freq = 4.f, Damp = 0.35f, MaxDeg = 22.f;
		FVector P = FVector::ZeroVector, V = FVector::ZeroVector; bool bInit = false;
		FName Bone; FQuat Extra = FQuat::Identity; FQuat Tilt = FQuat::Identity;
	};
	struct FFollower { int32 Index = INDEX_NONE; FName Spring; float Frac = 0.f; };
	TArray<FFollower> Followers;
	TArray<FSpring> Springs;
	void StepSprings(float Dt);
	TWeakObjectPtr<USceneComponent> Root;
	bool bShown = true;
};
