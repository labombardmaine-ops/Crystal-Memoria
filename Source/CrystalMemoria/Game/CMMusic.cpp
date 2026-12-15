#include "Game/CMMusic.h"
#include "Game/CMPlayerController.h"
#include "Game/CMMenu.h"
#include "CrystalMemoria.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "World/CMDayNight.h"

const UCMMusic::FTrackInfo* UCMMusic::Info(FName InTrack)
{
	// Length in seconds; Overlap: how long before the end the next pass starts (the final notes
	// fade out over it); Volume evens out the two tracks' loudness.
	static const FTrackInfo Town = { TEXT("/Game/Audio/Music/MUS_Town.MUS_Town"), 179.92f, 3.5f, 1.f };
	static const FTrackInfo Field = { TEXT("/Game/Audio/Music/MUS_Field.MUS_Field"), 159.96f, 2.5f, 0.9f };
	static const FTrackInfo FieldNight = { TEXT("/Game/Audio/Music/MUS_FieldNight.MUS_FieldNight"), 197.84f, 3.f, 0.9f };
	static const FTrackInfo Boss = { TEXT("/Game/Audio/Music/MUS_Boss.MUS_Boss"), 131.84f, 2.f, 0.95f };
	if (InTrack == TEXT("Boss")) return &Boss;
	if (InTrack == TEXT("Town")) return &Town;
	if (InTrack == TEXT("Field")) return &Field;
	if (InTrack == TEXT("FieldNight")) return &FieldNight;
	return nullptr;
}

FName UCMMusic::TrackForArea(const FString& MapName)
{
	if (MapName == TEXT("Tidewell")) return TEXT("Town");
	return TEXT("Field");
}

void UCMMusic::Start(UGameInstance* InOwner)
{
	Owner = InOwner;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UCMMusic::Tick));
}

void UCMMusic::Shutdown()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	for (FVoice& V : Voices) { if (V.Comp) { V.Comp->Stop(); } }
	Voices.Reset();
	Comps.Reset();
}

bool UCMMusic::IsNightNow() const
{
	const UGameInstance* GI = Owner.Get();
	const UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!World) { return false; }
	const float H = ACMDayNight::GetHour(World);
	return H >= 19.f || H < 5.5f; // dusk to dawn
}

void UCMMusic::Play(FName InTrack, float Fade)
{
	// The Meadow has a night version: "Field" means whichever suits the hour.
	if (InTrack == TEXT("Field") && IsNightNow()) { InTrack = TEXT("FieldNight"); }
	if (InTrack == Track && Voices.ContainsByPredicate([&](const FVoice& V) { return V.Track == InTrack && V.Target > 0.f; })) return;
	for (FVoice& V : Voices) { Retire(V, Fade); }
	Track = InTrack;
	if (Info(InTrack)) { StartVoice(InTrack, Fade); }
	UE_LOG(LogCrystal, Log, TEXT("Music: %s"), *InTrack.ToString());
}

void UCMMusic::Preload(FName InTrack)
{
	const FTrackInfo* TI = Info(InTrack);
	if (!TI) return;
	TObjectPtr<USoundBase>& Sound = Sounds.FindOrAdd(InTrack);
	if (!Sound)
	{
		const double LoadStart = FPlatformTime::Seconds();
		Sound = LoadObject<USoundBase>(nullptr, TI->Path);
		UE_LOG(LogCrystal, Log, TEXT("Music: preloaded %s in %.0f ms"), *InTrack.ToString(), (FPlatformTime::Seconds() - LoadStart) * 1000.0);
	}
}

void UCMMusic::Stop(float Fade)
{
	for (FVoice& V : Voices) { Retire(V, Fade); }
	Track = NAME_None;
}

void UCMMusic::Retire(FVoice& V, float Fade)
{
	V.Target = 0.f;
	V.Rate = 1.f / FMath::Max(0.05f, Fade);
}

void UCMMusic::StartVoice(FName InTrack, float FadeIn)
{
	const FTrackInfo* TI = Info(InTrack);
	UGameInstance* GI = Owner.Get();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!TI || !World) return;
	TObjectPtr<USoundBase>& Sound = Sounds.FindOrAdd(InTrack);
	if (!Sound)
	{
		const double LoadStart = FPlatformTime::Seconds();
		Sound = LoadObject<USoundBase>(nullptr, TI->Path);
		UE_LOG(LogCrystal, Log, TEXT("Music: loading %s took %.0f ms"), *InTrack.ToString(), (FPlatformTime::Seconds() - LoadStart) * 1000.0);
	}
	if (!Sound) { UE_LOG(LogCrystal, Warning, TEXT("Music: missing %s"), TI->Path); return; }
	// Persists across level loads; a UI sound keeps playing while the game is paused.
	UAudioComponent* C = UGameplayStatics::CreateSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr, true, false);
	if (!C) return;
	C->bIsUISound = true;
	C->bAllowSpatialization = false;
	FVoice V;
	V.Comp = C;
	V.Track = InTrack;
	V.Gain = FadeIn > 0.f ? 0.f : 1.f;
	V.Target = 1.f;
	V.Rate = 1.f / FMath::Max(0.05f, FadeIn);
	C->SetVolumeMultiplier(FMath::Max(0.001f, V.Gain * TI->Volume * Duck));
	C->Play();
	Comps.Add(C);
	Voices.Add(V);
}

bool UCMMusic::Tick(float Dt)
{
	Dt = FMath::Min(Dt, 0.1f);
	// Duck under the pause menu (not the title screen, whose music is the point).
	bool bMenu = false;
	if (UGameInstance* GI = Owner.Get())
	{
		if (UWorld* World = GI->GetWorld())
		{
			if (const ACMPlayerController* PC = Cast<ACMPlayerController>(World->GetFirstPlayerController()))
			{
				if (const UCMMenu* M = PC->GetMenu()) { bMenu = M->IsOpen() && !M->IsTitle(); }
			}
		}
	}
	Duck = FMath::FInterpConstantTo(Duck, bMenu ? 0.7f : 1.f, Dt, 1.2f);
	if (HitDuckTime > 0.f) { HitDuckTime -= Dt; } else { HitDuck = FMath::FInterpConstantTo(HitDuck, 1.f, Dt, 1.5f); }
	AreaFade = FMath::FInterpConstantTo(AreaFade, AreaFadeTarget, Dt, 0.8f);
	// Day and night in the Meadow: a slow crossfade at dusk and dawn. The town plays a little softer at night.
	DayCheck -= Dt;
	if (DayCheck <= 0.f)
	{
		DayCheck = 1.f;
		const bool bNight = IsNightNow();
		if (Track == TEXT("Field") && bNight) { Play(TEXT("FieldNight"), 5.f); }
		else if (Track == TEXT("FieldNight") && !bNight) { Play(TEXT("Field"), 5.f); }
		NightSoft = (Track == TEXT("Town") && bNight) ? 0.8f : 1.f;
	}
	NightGain = FMath::FInterpConstantTo(NightGain, NightSoft, Dt, 0.1f);
	const float Mul = Duck * HitDuck * AreaFade * NightGain;

	for (int32 I = 0; I < Voices.Num(); ++I)
	{
		FVoice& V = Voices[I];
		const FTrackInfo* TI = Info(V.Track);
		V.Time += Dt;
		V.Gain = FMath::FInterpConstantTo(V.Gain, V.Target, Dt, V.Rate);
		const bool bDone = !V.Comp || !V.Comp->IsPlaying() || (V.Target <= 0.f && V.Gain <= 0.f) || (TI && V.Time > TI->Length + 0.5f);
		if (bDone)
		{
			if (V.Comp) { V.Comp->Stop(); Comps.Remove(V.Comp); }
			Voices.RemoveAt(I--);
			continue;
		}
		V.Comp->SetVolumeMultiplier(FMath::Max(0.001f, V.Gain * (TI ? TI->Volume : 1.f) * Mul));
		// Loop: start the next pass under the last notes; this pass plays out to its end.
		if (TI && !V.bLooped && V.Target > 0.f && V.Track == Track && V.Time >= TI->Length - TI->Overlap)
		{
			V.bLooped = true;
			StartVoice(V.Track, 0.f);
		}
	}
	return true;
}
