#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * cm-anim v1 clips: keyframed poses for a part rig, read from Content/Anim/<Rig>/<Clip>.cmanim.json
 * (format notes: Docs/HeroRig.md and the animation thread's CLIP_FORMAT.md).
 *
 * A clip has tracks keyed by bone name ("_root" is the rig's BodyRoot); each track has up to ten
 * channels: pitch/yaw/roll (degrees, relative to rest), x/y/z (cm at 100% scale, added to the rest
 * location in the parent's space), sx/sy/sz (absolute scale) and show (> 0.5 shown).
 */
namespace CMAnim
{
	enum class EEase : uint8 { Auto, Linear, Smooth, In, Out, Back, Step };

	enum EChannel : uint8 { Pitch, Yaw, Roll, X, Y, Z, SX, SY, SZ, Show, NumChannels };

	struct FAnimKey { float T = 0.f; float V = 0.f; EEase Ease = EEase::Auto; };
	struct FAnimEvent { float T = 0.f; FName Name; };

	struct FTrack
	{
		TArray<FAnimKey> Channels[NumChannels];
		bool Has(int32 C) const { return Channels[C].Num() > 0; }
	};

	struct FClip
	{
		FString Rig;
		FName Name;
		float Duration = 1.f;
		bool bLoop = true;
		float MoveSpeed = 0.f;   // cm/s the clip was made for (0: plays at rate 1)
		float BlendIn = 0.15f;
		TArray<FName> Mask;      // empty: every bone
		TArray<FAnimEvent> Events;
		TMap<FName, FTrack> Tracks;
		FString Path;
		FDateTime Stamp;
		bool bStudio = false;    // loaded from the Animation Studio exchange folder (dev builds only)

		float Wrap(float T) const;
		/** One channel of one track at time T (raw, before wrapping); returns false when the clip has no such channel. */
		bool Eval(FName Bone, int32 Channel, float T, float& Out) const;
		bool Affects(FName Bone) const { return Mask.Num() == 0 || Mask.Contains(Bone); }
	};

	float Ease(EEase E, float U);
	/** The reference evaluator (anim-core.js evalKeys), t already wrapped. */
	float EvalKeys(const TArray<FAnimKey>& Keys, float T, float Dur, bool bLoop);

	/** Parses one clip from JSON; unknown fields are ignored. */
	bool ParseClip(const TSharedPtr<FJsonObject>& J, FClip& Out, FString* Error = nullptr);
	bool LoadClipFile(const FString& Path, FClip& Out, FString* Error = nullptr);

	/**
	 * Checks an exchange clip before it is adopted into Content/Anim: format cm-anim, version 1, a
	 * known rig, known track and channel names, keys in time order, known eases. Returns the
	 * problems found (empty: valid).
	 */
	TArray<FString> ValidateClipFile(const FString& Path, const TMap<FString, TArray<FName>>& KnownRigs);

	/**
	 * Every clip under Content/Anim, loaded on first use; dev builds re-read changed files.
	 * Dev builds also watch the Animation Studio's exchange folder (cm.Anim.ExchangeDir,
	 * <dir>/<Rig>/<Clip>.cmanim.json): a clip there overrides the Content/Anim clip of the same
	 * rig and name while it exists. Shipping builds never read it.
	 */
	class FLibrary
	{
	public:
		static FLibrary& Get();
		const FClip* Find(const FString& Rig, FName Clip);
		/** Re-reads changed, new or removed files (at most every 0.5 s unless bForce). Returns how many changed. */
		int32 Poll(bool bForce = false);
		FString Folder() const;
		/** The exchange folder (empty in Shipping or when the setting is blank). */
		FString ExchangeFolder() const;
		int32 Num() const { return Clips.Num(); }
		int32 NumStudio() const { return Studio.Num(); }
		/** "<Rig>/<Clip>" of every clip, overrides included once. */
		TArray<FString> Keys() const;
		/** Tests only: puts a made-up clip in the library (until the next full reload of that file). */
		void AddForTest(const FString& Rig, const FClip& Clip);
		/** Tests: built-in clips (Content/Anim) with these keys ("Rig/Clip") are treated as absent. */
		TSet<FString> HiddenBuiltIn;
		/** Bumped whenever any clip changes, so players can drop stale pointers. */
		uint32 Generation = 0;
	private:
		int32 PollFolder(const FString& Dir, TMap<FString, TSharedPtr<FClip>>& Into, bool bStudioDir);
		TMap<FString, TSharedPtr<FClip>> Clips;  // key "<Rig>/<Clip>"
		TMap<FString, TSharedPtr<FClip>> Studio; // exchange-folder overrides, same keys
		double LastPoll = -1.0;
		bool bLoaded = false;
	};

	/** The evaluated pose for one bone: only the channels some clip set are flagged. */
	struct FBonePose
	{
		float V[NumChannels] = {};
		float W[NumChannels] = {}; // weight per channel (0: untouched)
	};

	/**
	 * Plays clips on one layer with crossfades. Several layers can be stacked: each one writes over
	 * the channels of the bones it touches, by its weight.
	 */
	struct FLayer
	{
		FString Rig;
		FName Current, Previous;
		float Time = 0.f, PrevTime = 0.f;
		float Fade = 1.f, FadeDur = 0.15f;
		float Rate = 1.f, PrevRate = 1.f;
		float Weight = 0.f;      // the layer's own weight (fades the whole layer in/out)
		float TargetWeight = 0.f;
		float WeightSpeed = 1.f / 0.15f;

		/** Starts (or keeps) Clip; restart=true starts it from 0 even if already playing. */
		void Play(FName Clip, bool bRestart = false);
		void Stop(float FadeOut = 0.15f) { TargetWeight = 0.f; WeightSpeed = 1.f / FMath::Max(0.01f, FadeOut); }
		/** Advances time; calls OnEvent for every event crossed by the current clip. */
		void Advance(float Dt, TFunctionRef<void(FName)> OnEvent);
		void Evaluate(TMap<FName, FBonePose>& Pose, const TArray<FName>* ExtraMask = nullptr) const;
		const FClip* CurrentClip() const;
	};
}
