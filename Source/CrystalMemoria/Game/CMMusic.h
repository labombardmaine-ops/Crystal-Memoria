#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Containers/Ticker.h"
#include "CMMusic.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * Background music, owned by the game instance so it carries on across level loads.
 * Each area names a track; changing area crossfades to the new track (or keeps playing when it is
 * the same one). Tracks loop by starting the next pass a little before the end so the last notes
 * ring out over the restart. The music ducks while the pause menu is open. Volume follows the
 * Music slider through the SC_Music sound class.
 */
UCLASS()
class CRYSTALMEMORIA_API UCMMusic : public UObject
{
	GENERATED_BODY()

public:
	void Start(UGameInstance* InOwner);
	void Shutdown();

	/** Plays a track ("Town", "Field"); crossfades from whatever is playing. No-op if it is already playing. */
	void Play(FName Track, float Fade = 1.5f);
	/** Load a track now (behind a loading screen), so starting it later doesn't stall a frame. */
	void Preload(FName Track);
	/** Fades everything out. */
	void Stop(float Fade = 1.f);
	/** Track for an area's map name. */
	static FName TrackForArea(const FString& MapName);
	FName GetTrack() const { return Track; }
	/** Dips the music to Amount for a moment (big hits). */
	void DuckFor(float Amount, float Seconds) { HitDuck = FMath::Min(HitDuck, Amount); HitDuckTime = FMath::Max(HitDuckTime, Seconds); }
	/** A volume the area sets for where the hero stands (the music fades on the path to the boss). */
	void SetAreaFade(float F) { AreaFadeTarget = FMath::Clamp(F, 0.f, 1.f); }

private:
	struct FVoice
	{
		TObjectPtr<UAudioComponent> Comp;
		FName Track;
		float Time = 0.f;      // seconds since it started
		float Gain = 0.f;
		float Target = 1.f;
		float Rate = 1.f;      // gain change per second
		bool bLooped = false;  // the next pass has been started
	};
	struct FTrackInfo { const TCHAR* Path; float Length; float Overlap; float Volume; };
	static const FTrackInfo* Info(FName Track);

	bool Tick(float Dt);
	void StartVoice(FName InTrack, float FadeIn);
	void Retire(FVoice& V, float Fade);

	TWeakObjectPtr<UGameInstance> Owner;
	FTSTicker::FDelegateHandle TickHandle;
	TArray<FVoice> Voices;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Comps; // keeps the voices' components alive
	UPROPERTY() TMap<FName, TObjectPtr<USoundBase>> Sounds;
	FName Track;
	float Duck = 1.f;
	float HitDuck = 1.f, HitDuckTime = 0.f;
	float AreaFade = 1.f, AreaFadeTarget = 1.f;
	float DayCheck = 0.f, NightSoft = 1.f, NightGain = 1.f;
	bool IsNightNow() const;
};
