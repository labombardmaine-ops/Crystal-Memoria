#include "Characters/CMSkelBody.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"

static TAutoConsoleVariable<int32> CVarSkelBodies(TEXT("cm.SkelBodies"), 1,
	TEXT("1 = draw the hero and villagers with the rounded skinned bodies, 0 = the classic voxel parts."));

UCMSkelBody::UCMSkelBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(true);
	bCastDynamicShadow = true;
}

UCMSkelBody* UCMSkelBody::Create(AActor* Owner, USceneComponent* RigRoot, const TCHAR* MeshPath, UMaterialInterface* Material)
{
	if (!Owner || !RigRoot) { return nullptr; }
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("SkelBody: %s not found, keeping the voxel parts"), MeshPath);
		return nullptr;
	}
	UCMSkelBody* Body = NewObject<UCMSkelBody>(Owner, TEXT("SkelBody"));
	Body->SetupAttachment(RigRoot);
	Body->SetSkinnedAssetAndUpdate(Mesh);
	Body->RegisterComponent();
	if (Material) { Body->SetMaterial(0, Material); }
	// Tick after the owner so the parts are already posed for this frame.
	Body->AddTickPrerequisiteActor(Owner);
	Body->Root = RigRoot;
	Body->bShown = CVarSkelBodies.GetValueOnGameThread() != 0;
	Body->SetHiddenInGame(!Body->bShown);
	return Body;
}

void UCMSkelBody::Bind(FName Bone, USceneComponent* Part)
{
	if (!Part) { return; }
	if (GetBoneIndex(Bone) == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("SkelBody: %s has no bone %s"), *GetNameSafe(GetSkinnedAsset()), *Bone.ToString());
		return;
	}
	Drivers.Add({ Bone, Part });
	Part->SetHiddenInGame(bShown);
}

void UCMSkelBody::SetShown(bool bOn)
{
	bShown = bOn;
	SetHiddenInGame(!bOn);
	for (const FDriver& D : Drivers)
	{
		if (USceneComponent* P = D.Part.Get()) { P->SetHiddenInGame(bOn); }
	}
	Sync();
}

void UCMSkelBody::Sync()
{
	USceneComponent* R = Root.Get();
	if (!bShown || !R) { return; }
	const FTransform RootT = R->GetComponentTransform();
	// The body may be scaled (the fishing boy is drawn smaller); bone offsets are in its unscaled space.
	const FVector Scale = GetRelativeScale3D();
	for (const FDriver& D : Drivers)
	{
		if (const USceneComponent* P = D.Part.Get())
		{
			FTransform T = P->GetComponentTransform().GetRelativeTransform(RootT);
			T.SetTranslation(T.GetTranslation() / Scale);
			SetBoneTransformByName(D.Bone, T, EBoneSpaces::ComponentSpace);
		}
	}
}

void UCMSkelBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Sync();
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}
