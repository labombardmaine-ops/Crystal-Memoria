#include "Characters/CMSkelBody.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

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
	Body->SetBodyMaterial(Material);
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

void UCMSkelBody::AddSpring(FName Bone, USceneComponent* Parent, float Reach, float Freq, float Damp, float MaxDeg)
{
	const int32 I = GetBoneIndex(Bone);
	if (!Parent || I == INDEX_NONE || !GetSkinnedAsset()) { return; }
	FSpring S;
	S.Index = I; S.Bone = Bone; S.Parent = Parent; S.Ref = GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose()[I];
	S.Reach = Reach; S.Freq = Freq; S.Damp = Damp; S.MaxDeg = MaxDeg;
	Springs.Add(S);
}

void UCMSkelBody::AddSpringFollower(FName Bone, FName Spring, float Frac)
{
	const int32 I = GetBoneIndex(Bone);
	if (I == INDEX_NONE) { return; }
	Followers.Add({ I, Spring, Frac });
}

float UCMSkelBody::SpringTiltDegForTest(FName Bone) const
{
	for (const FSpring& S : Springs) { if (S.Bone == Bone) { return FMath::RadiansToDegrees(S.Tilt.GetAngle()); } }
	return 0.f;
}

void UCMSkelBody::SetSpringOffset(FName Bone, const FRotator& Offset)
{
	for (FSpring& S : Springs) { if (S.Bone == Bone) { S.Extra = Offset.Quaternion(); } }
}

void UCMSkelBody::StepSprings(float Dt)
{
	if (Springs.Num() == 0 || Dt <= 0.f) { return; }
	Dt = FMath::Min(Dt, 1.f / 20.f);
	for (FSpring& S : Springs)
	{
		const USceneComponent* Par = S.Parent.Get();
		if (!Par || !BoneSpaceTransforms.IsValidIndex(S.Index)) { continue; }
		const FQuat PQ = Par->GetComponentQuat();
		// Where the tip would be if the bone were rigid with its parent.
		const FVector Target = Par->GetComponentLocation() + PQ.GetUpVector() * S.Reach * GetComponentScale().Z;
		if (!S.bInit) { S.P = Target; S.V = FVector::ZeroVector; S.bInit = true; }
		const float W = 2.f * PI * S.Freq;
		// v0.7.8: in small steps (1/240 s). One step a frame at a low frame rate (W * Dt near 1)
		// overshot back and forth every frame: the crown hair shook like jelly.
		const int32 NSub = FMath::Clamp(FMath::CeilToInt(Dt * 240.f), 1, 16);
		const float H = Dt / NSub;
		for (int32 K = 0; K < NSub; ++K)
		{
			const FVector Acc = (Target - S.P) * W * W - S.V * 2.f * S.Damp * W;
			S.V += Acc * H;
			S.P += S.V * H;
		}
		// Lag in the parent's frame becomes a tilt that swings the tip toward where it trails.
		FVector D = PQ.UnrotateVector(S.P - Target);
		D.Z = 0.f;
		const float Len = D.Size();
		FQuat Tilt = FQuat::Identity;
		if (Len > 0.01f)
		{
			const float Ang = FMath::Min(FMath::Atan2(Len, FMath::Abs(S.Reach)), FMath::DegreesToRadians(S.MaxDeg));
			const FVector Axis = FVector::CrossProduct(FVector::UpVector * FMath::Sign(S.Reach), D / Len);
			Tilt = FQuat(Axis.GetSafeNormal(), Ang);
		}
		BoneSpaceTransforms[S.Index] = FTransform(Tilt * S.Ref.GetRotation() * S.Extra, S.Ref.GetTranslation(), S.Ref.GetScale3D());
		S.Tilt = Tilt;
	}
	for (const FFollower& F : Followers)
	{
		const FSpring* S = Springs.FindByPredicate([&F](const FSpring& X) { return X.Bone == F.Spring; });
		if (!S || !BoneSpaceTransforms.IsValidIndex(F.Index)) { continue; }
		const FQuat T = FQuat::Slerp(FQuat::Identity, S->Tilt, F.Frac);
		FTransform& L = BoneSpaceTransforms[F.Index];
		const FVector P = S->Ref.GetTranslation();
		L.SetTranslation(P + T.RotateVector(L.GetTranslation() - P));
		L.SetRotation(T * L.GetRotation());
	}
	MarkRefreshTransformDirty();
}

bool UCMSkelBody::SwapMesh(const TCHAR* MeshPath)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("SkelBody: %s not found, keeping %s"), MeshPath, *GetNameSafe(GetSkinnedAsset()));
		return false;
	}
	if (Mesh == GetSkinnedAsset()) { return true; }
	UMaterialInterface* Mat = GetMaterial(0);
	SetSkinnedAssetAndUpdate(Mesh);
	if (Mat) { SetMaterial(0, Mat); }   // (our own instance, see SetBodyMaterial)
	// The variants come from the same generator, so the bones and their order match; refresh
	// the springs' rest poses from the new mesh all the same.
	for (FSpring& S : Springs)
	{
		const TArray<FTransform>& Ref = Mesh->GetRefSkeleton().GetRefBonePose();
		if (Ref.IsValidIndex(S.Index)) { S.Ref = Ref[S.Index]; }
	}
	Sync();
	return true;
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

void UCMSkelBody::SetBodyMaterial(UMaterialInterface* Material)
{
	Source = Cast<UMaterialInstanceDynamic>(Material);
	Own = nullptr;
	if (!Material) { return; }
	// v0.8.0 voxel look: M_Voxel reads the greedy mesher's extra UV channels (quad size, edge bits,
	// glow, shine, metal). This skinned mesh has only one UV channel, which the engine hands back for
	// the missing ones, so the body came out as grey, metallic and gridded. Our own instance turns
	// that data off (VoxelData 0: the plain vertex-colour look); the actor's flash and brightness
	// parameters, set on its shared body material, are copied across every tick.
	UMaterialInterface* Parent = Source.IsValid() ? Source->Parent.Get() : Material;
	Own = UMaterialInstanceDynamic::Create(Parent ? Parent : Material, this);
	if (!Own) { SetMaterial(0, Material); return; }
	Own->SetScalarParameterValue(TEXT("VoxelData"), 0.f);
	CopyFlash();
	SetMaterial(0, Own);
}

void UCMSkelBody::CopyFlash()
{
	if (!Own || !Source.IsValid()) { return; }
	static const FName Scalars[] = { TEXT("Flash"), TEXT("BodyBrightness"), TEXT("GlowShape") };
	for (const FName& N : Scalars)
	{
		float V = 0.f;
		if (Source->GetScalarParameterValue(FHashedMaterialParameterInfo(N), V))
		{
			float Mine = 0.f;
			if (!Own->GetScalarParameterValue(FHashedMaterialParameterInfo(N), Mine) || Mine != V) { Own->SetScalarParameterValue(N, V); }
		}
	}
	FLinearColor C;
	if (Source->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("FlashColor")), C))
	{
		FLinearColor Mine;
		if (!Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("FlashColor")), Mine) || Mine != C) { Own->SetVectorParameterValue(TEXT("FlashColor"), C); }
	}
}

void UCMSkelBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	CopyFlash();
	Sync();
	if (bShown) { StepSprings(DeltaTime); }
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}
