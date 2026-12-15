#include "Game/CMSfx.h"
#include "Game/CMGameInstance.h"
#include "Game/CMMusic.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformTime.h"

namespace
{
	/** Loaded sounds per id (kept rooted for the life of the game). */
	TMap<FName, TArray<USoundBase*>>& Bank()
	{
		static TMap<FName, TArray<USoundBase*>> B;
		return B;
	}

	const TArray<USoundBase*>& Variants(FName Id)
	{
		TArray<USoundBase*>* Found = Bank().Find(Id);
		if (Found) return *Found;
		TArray<USoundBase*>& List = Bank().Add(Id);
		const double LoadStart = FPlatformTime::Seconds();
		ON_SCOPE_EXIT { const double Ms = (FPlatformTime::Seconds() - LoadStart) * 1000.0; if (Ms > 4.0) { UE_LOG(LogTemp, Log, TEXT("CMSfx: loading %s took %.0f ms"), *Id.ToString(), Ms); } };
		const FString Base = FString::Printf(TEXT("/Game/Audio/SFX/SFX_%s"), *Id.ToString());
		// A sound is either one asset (SFX_Name) or numbered variants (SFX_Name_1, _2, ...). Only
		// ask for packages that exist: loading a missing one logs a "SkipPackage" warning in
		// packaged builds (v0.7.8: that is what the yellow warnings about missing sounds were).
		for (int32 I = 1; I <= 8; ++I)
		{
			const FString Pkg = FString::Printf(TEXT("%s_%d"), *Base, I);
			if (!FPackageName::DoesPackageExist(Pkg)) break;
			USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.SFX_%s_%d"), *Pkg, *Id.ToString(), I), nullptr, LOAD_Quiet | LOAD_NoWarn);
			if (!S) break;
			S->AddToRoot();
			List.Add(S);
		}
		if (List.Num() == 0 && FPackageName::DoesPackageExist(Base))
		{
			if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.SFX_%s"), *Base, *Id.ToString()), nullptr, LOAD_Quiet | LOAD_NoWarn))
			{
				S->AddToRoot();
				List.Add(S);
			}
		}
		// A sound the game asks for that was never made: say so once, plainly, by its id.
		if (List.Num() == 0) { UE_LOG(LogTemp, Warning, TEXT("CMSfx: no sound '%s' (expected %s or %s_1)"), *Id.ToString(), *Base, *Base); }
		return List;
	}

	USoundBase* Pick(FName Id)
	{
		const TArray<USoundBase*>& L = Variants(Id);
		return L.Num() ? L[FMath::RandRange(0, L.Num() - 1)] : nullptr;
	}

	USoundAttenuation* MakeAttenuation(float Inner, float Falloff)
	{
		USoundAttenuation* A = NewObject<USoundAttenuation>();
		A->AddToRoot();
		A->Attenuation.bAttenuate = true;
		A->Attenuation.bSpatialize = true;
		A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		A->Attenuation.AttenuationShapeExtents = FVector(Inner, 0, 0);
		A->Attenuation.FalloffDistance = Falloff;
		A->Attenuation.SpatializationAlgorithm = ESoundSpatializationAlgorithm::SPATIALIZATION_Default;
		A->Attenuation.NonSpatializedRadiusStart = 300.f;
		A->Attenuation.NonSpatializedRadiusEnd = 100.f;
		return A;
	}

	USoundAttenuation* WorldAttenuation()
	{
		// The camera sits ~10 m from the hero, so most of the visible screen stays near full volume.
		static USoundAttenuation* A = MakeAttenuation(1400.f, 2200.f);
		return A;
	}
}

namespace CMSfx
{
	void Play(const UObject* Context, FName Id, float Volume, float Pitch, float PitchJitter)
	{
		if (!Context || !Context->GetWorld()) return;
		if (USoundBase* S = Pick(Id))
		{
			UGameplayStatics::PlaySound2D(Context, S, Volume * FMath::FRandRange(0.88f, 1.f), Pitch * FMath::FRandRange(1.f - PitchJitter, 1.f + PitchJitter), 0.f, nullptr, nullptr, true);
		}
	}

	void PlayAt(const UObject* Context, FName Id, const FVector& Location, float Volume, float Pitch, float PitchJitter)
	{
		if (!Context || !Context->GetWorld()) return;
		if (USoundBase* S = Pick(Id))
		{
			UGameplayStatics::PlaySoundAtLocation(Context, S, Location, FRotator::ZeroRotator, Volume * FMath::FRandRange(0.88f, 1.f), Pitch * FMath::FRandRange(1.f - PitchJitter, 1.f + PitchJitter), 0.f, WorldAttenuation());
		}
	}

	UAudioComponent* Loop(USceneComponent* AttachTo, FName Id, float Volume, float Radius)
	{
		if (!AttachTo) return nullptr;
		USoundBase* S = Pick(Id);
		if (!S) return nullptr;
		static TMap<int32, USoundAttenuation*> ByRadius;
		USoundAttenuation*& A = ByRadius.FindOrAdd(FMath::RoundToInt(Radius));
		if (!A) { A = MakeAttenuation(Radius * 0.35f, Radius * 0.65f); }
		UAudioComponent* C = UGameplayStatics::SpawnSoundAttached(S, AttachTo, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, Volume, FMath::FRandRange(0.95f, 1.05f), FMath::FRandRange(0.f, 3.f), A);
		return C;
	}

	void Preload(const TArray<FName>& Ids)
	{
		for (const FName& Id : Ids) { Variants(Id); }
	}

	void DuckMusic(const UObject* Context, float Amount, float Seconds)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		if (UCMGameInstance* GI = World ? World->GetGameInstance<UCMGameInstance>() : nullptr)
		{
			if (GI->Music) { GI->Music->DuckFor(Amount, Seconds); }
		}
	}
}
