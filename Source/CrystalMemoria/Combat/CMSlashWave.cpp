#include "Combat/CMSlashWave.h"
#include "Characters/CMEnemy.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"

ACMSlashWave::ACMSlashWave()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
}

void ACMSlashWave::Setup(int32 InStage, float InAttack)
{
	Stage = FMath::Clamp(InStage, 1, 3);
	AttackPower = InAttack;
	static const float Ranges[4] = { 0.f, 600.f, 900.f, 1200.f };
	static const float Widths[4] = { 0.f, 60.f, 100.f, 150.f };
	Range = Ranges[Stage];
	HalfWidth = Widths[Stage];
	Speed = 1400.f + Stage * 200.f;
}

void ACMSlashWave::BeginPlay()
{
	Super::BeginPlay();
	// Crescent: arc of voxels bulging forward (+X), spanning Y.
	const float VS = 8.f;
	const int32 HalfSpan = FMath::CeilToInt(HalfWidth / VS) + 1;
	FCMVoxelGrid G(8, HalfSpan * 2 + 1, 3);
	for (int32 Y = -HalfSpan; Y <= HalfSpan; ++Y)
	{
		const float T = Y / (float)HalfSpan;
		const int32 X = FMath::RoundToInt((1.f - T * T) * 5.f);
		G.Box(X, Y + HalfSpan, 0, FMath::Max(0, X - 1), Y + HalfSpan, 2, CMPal::Slash);
		G.Set(X, Y + HalfSpan, 1, CMPal::SlashCore);
	}
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")))
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetScalarParameterValue(TEXT("Flash"), 1.f);
		Material->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.4f, 0.95f, 1.f));
	}
	CMVoxelMesher::BuildSection(Mesh, 0, G, VS, FVector(-4 * VS, -(HalfSpan + 0.5f) * VS, -1.5f * VS), false, Material);
}

void ACMSlashWave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FVector Fwd = GetActorForwardVector();
	const float Step = Speed * DeltaSeconds;
	SetActorLocation(GetActorLocation() + Fwd * Step);
	Traveled += Step;

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SlashWave), false, GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), GetActorQuat(), FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeBox(FVector(40.f, HalfWidth, 80.f)), Params);
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || Victims.Contains(Enemy)) continue;
		Victims.Add(Enemy);
		FCMHit Hit;
		Hit.Damage = AttackPower * (1.f + Stage * 0.9f);
		Hit.Source = GetOwner();
		Hit.Direction = Fwd;
		Hit.Knockback = 500.f + Stage * 200.f;
		Hit.ChargeLevel = Stage;
		Enemy->ReceiveHit(Hit);
	}

	const float Life = Traveled / Range;
	SetActorScale3D(FVector(1.f, 1.f + Life * 0.3f, 1.f - Life * 0.5f));
	if (Traveled >= Range) { Destroy(); }
}
