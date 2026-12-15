#include "Characters/CMAnimClip.h"
#include "CrystalMemoria.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"

namespace CMAnim
{
namespace
{
	const TCHAR* ChannelNames[NumChannels] = { TEXT("pitch"), TEXT("yaw"), TEXT("roll"), TEXT("x"), TEXT("y"), TEXT("z"), TEXT("sx"), TEXT("sy"), TEXT("sz"), TEXT("show") };

	EEase ParseEase(const FString& S)
	{
		if (S == TEXT("linear")) return EEase::Linear;
		if (S == TEXT("smooth")) return EEase::Smooth;
		if (S == TEXT("in")) return EEase::In;
		if (S == TEXT("out")) return EEase::Out;
		if (S == TEXT("back")) return EEase::Back;
		if (S == TEXT("step")) return EEase::Step;
		return EEase::Auto;
	}

	// JSON numbers may arrive as numbers or numeric strings (the reference uses +x).
	bool Num(const TSharedPtr<FJsonValue>& V, float& Out)
	{
		if (!V.IsValid()) return false;
		double D = 0.0;
		if (V->TryGetNumber(D)) { Out = (float)D; return true; }
		FString S;
		if (V->TryGetString(S) && S.IsNumeric()) { Out = FCString::Atof(*S); return true; }
		bool B = false;
		if (V->TryGetBool(B)) { Out = B ? 1.f : 0.f; return true; }
		return false;
	}
}

float Ease(EEase E, float U)
{
	switch (E)
	{
	case EEase::Linear: return U;
	case EEase::Smooth: return U * U * (3.f - 2.f * U);
	case EEase::In: return U * U;
	case EEase::Out: return 1.f - (1.f - U) * (1.f - U);
	case EEase::Back: { const float C1 = 1.70158f, C3 = C1 + 1.f, V = U - 1.f; return 1.f + C3 * V * V * V + C1 * V * V; }
	case EEase::Step: return 0.f;
	default: return U;
	}
}

float EvalKeys(const TArray<FAnimKey>& Keys, float T, float Dur, bool bLoop)
{
	const int32 N = Keys.Num();
	if (N == 0) return 0.f;
	if (N == 1) return Keys[0].V;
	int32 I = -1;
	for (int32 K = 0; K < N; ++K) { if (Keys[K].T <= T) { I = K; } }
	int32 IA, IB; float TA, TB;
	if (I == -1)
	{
		if (!bLoop) return Keys[0].V;
		IA = N - 1; IB = 0; TA = Keys[N - 1].T - Dur; TB = Keys[0].T;
	}
	else if (I == N - 1)
	{
		if (!bLoop) return Keys[N - 1].V;
		IA = N - 1; IB = 0; TA = Keys[N - 1].T; TB = Keys[0].T + Dur;
	}
	else { IA = I; IB = I + 1; TA = Keys[IA].T; TB = Keys[IB].T; }
	const float A = Keys[IA].V, B = Keys[IB].V;
	const float Span = TB - TA;
	if (Span <= 1e-6f) return B;
	const float U = FMath::Clamp((T - TA) / Span, 0.f, 1.f);
	const EEase E = Keys[IA].Ease;
	if (E != EEase::Auto) return A + (B - A) * Ease(E, U);
	// Catmull-Rom tangents; in a loop whose first and last keys sit at 0 and the duration, those
	// two are twins and the wrap skips the twin.
	const bool bDup = bLoop && N >= 3 && Keys[N - 1].T >= Dur - 1e-4f && Keys[0].T <= 1e-4f;
	auto Tan = [&](int32 K)
	{
		int32 PK, NK; float TP, TN;
		if (K > 0) { PK = K - 1; TP = Keys[PK].T; }
		else if (bLoop) { PK = bDup ? N - 2 : N - 1; TP = Keys[PK].T - Dur; }
		else { PK = K; TP = Keys[K].T; }
		if (K < N - 1) { NK = K + 1; TN = Keys[NK].T; }
		else if (bLoop) { NK = bDup ? 1 : 0; TN = Keys[NK].T + Dur; }
		else { NK = K; TN = Keys[K].T; }
		if (TN - TP <= 1e-6f) return 0.f;
		return (Keys[NK].V - Keys[PK].V) / (TN - TP);
	};
	const float M0 = Tan(IA) * Span, M1 = Tan(IB) * Span, U2 = U * U, U3 = U2 * U;
	return (2.f * U3 - 3.f * U2 + 1.f) * A + (U3 - 2.f * U2 + U) * M0 + (-2.f * U3 + 3.f * U2) * B + (U3 - U2) * M1;
}

float FClip::Wrap(float T) const
{
	const float Dur = FMath::Max(0.01f, Duration);
	if (!bLoop) return FMath::Clamp(T, 0.f, Dur);
	const float M = FMath::Fmod(T, Dur);
	return M < 0.f ? M + Dur : M;
}

bool FClip::Eval(FName Bone, int32 Channel, float T, float& Out) const
{
	const FTrack* Tr = Tracks.Find(Bone);
	if (!Tr || !Tr->Has(Channel)) return false;
	Out = EvalKeys(Tr->Channels[Channel], Wrap(T), FMath::Max(0.01f, Duration), bLoop);
	return true;
}

bool ParseClip(const TSharedPtr<FJsonObject>& J, FClip& Out, FString* Error)
{
	auto Fail = [&](const FString& Msg) { if (Error) { *Error = Msg; } return false; };
	if (!J.IsValid()) return Fail(TEXT("not a JSON object"));
	FString Format;
	if (!J->TryGetStringField(TEXT("format"), Format) || Format != TEXT("cm-anim")) return Fail(TEXT("format is not cm-anim"));
	double Ver = 0.0;
	if (J->TryGetNumberField(TEXT("version"), Ver) && (int32)Ver != 1) return Fail(FString::Printf(TEXT("version %d not supported"), (int32)Ver));
	J->TryGetStringField(TEXT("rig"), Out.Rig);
	FString Name;
	if (J->TryGetStringField(TEXT("name"), Name)) { Out.Name = FName(*Name); }
	float F = 0.f;
	if (Num(J->TryGetField(TEXT("duration")), F)) { Out.Duration = FMath::Max(0.01f, F); }
	bool bLoop = true;
	if (J->TryGetBoolField(TEXT("loop"), bLoop)) { Out.bLoop = bLoop; }
	if (Num(J->TryGetField(TEXT("moveSpeed")), F)) { Out.MoveSpeed = F; }
	if (Num(J->TryGetField(TEXT("blendIn")), F)) { Out.BlendIn = FMath::Max(0.f, F); }
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (J->TryGetArrayField(TEXT("mask"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr) { FString S; if (V->TryGetString(S)) { Out.Mask.Add(FName(*S)); } }
	}
	if (J->TryGetArrayField(TEXT("events"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject>* E = nullptr;
			if (!V->TryGetObject(E)) continue;
			FAnimEvent Ev; FString EN;
			Num((*E)->TryGetField(TEXT("t")), Ev.T);
			if ((*E)->TryGetStringField(TEXT("name"), EN)) { Ev.Name = FName(*EN); Out.Events.Add(Ev); }
		}
		Out.Events.Sort([](const FAnimEvent& A, const FAnimEvent& B) { return A.T < B.T; });
	}
	const TSharedPtr<FJsonObject>* Tracks = nullptr;
	if (J->TryGetObjectField(TEXT("tracks"), Tracks))
	{
		for (const auto& TP : (*Tracks)->Values)
		{
			const TSharedPtr<FJsonObject>* TO = nullptr;
			if (!TP.Value->TryGetObject(TO)) continue;
			FTrack Tr;
			for (int32 C = 0; C < NumChannels; ++C)
			{
				const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
				if (!(*TO)->TryGetArrayField(ChannelNames[C], Keys)) continue;
				for (const TSharedPtr<FJsonValue>& KV : *Keys)
				{
					const TArray<TSharedPtr<FJsonValue>>* KA = nullptr;
					if (!KV->TryGetArray(KA) || KA->Num() < 2) continue;
					FAnimKey K;
					if (!Num((*KA)[0], K.T) || !Num((*KA)[1], K.V)) continue;
					FString ES;
					if (KA->Num() >= 3 && (*KA)[2]->TryGetString(ES)) { K.Ease = ParseEase(ES); }
					Tr.Channels[C].Add(K);
				}
				Tr.Channels[C].StableSort([](const FAnimKey& A, const FAnimKey& B) { return A.T < B.T; });
			}
			Out.Tracks.Add(FName(*TP.Key), MoveTemp(Tr));
		}
	}
	return true;
}

bool LoadClipFile(const FString& Path, FClip& Out, FString* Error)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { if (Error) { *Error = TEXT("can't read the file"); } return false; }
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { if (Error) { *Error = TEXT("bad JSON"); } return false; }
	Out.Path = Path;
	return ParseClip(J, Out, Error);
}

FLibrary& FLibrary::Get()
{
	static FLibrary Lib;
	return Lib;
}

FString FLibrary::Folder() const
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Anim")));
}

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<FString> CVarExchangeDir(TEXT("cm.Anim.ExchangeDir"), TEXT("F:/Crystal Memoria Claude/anim"),
	TEXT("Folder the Animation Studio writes clips to (<dir>/<Rig>/<Clip>.cmanim.json). Clips there override Content/Anim ")
	TEXT("in development builds; blank turns it off. Shipping builds never read it."));
#endif

FString FLibrary::ExchangeFolder() const
{
#if UE_BUILD_SHIPPING
	return FString();
#else
	FString D = CVarExchangeDir.GetValueOnGameThread().TrimStartAndEnd();
	return D.IsEmpty() ? D : FPaths::ConvertRelativePathToFull(D);
#endif
}

TArray<FString> FLibrary::Keys() const
{
	TSet<FString> K;
	for (const auto& It : Clips) { K.Add(It.Key); }
	for (const auto& It : Studio) { K.Add(It.Key); }
	TArray<FString> Out = K.Array();
	Out.Sort();
	return Out;
}

int32 FLibrary::PollFolder(const FString& Dir, TMap<FString, TSharedPtr<FClip>>& Into, bool bStudioDir)
{
	TArray<FString> Files;
	if (!Dir.IsEmpty() && IFileManager::Get().DirectoryExists(*Dir))
	{
		IFileManager::Get().FindFilesRecursive(Files, *Dir, TEXT("*.cmanim.json"), true, false);
	}
	const TCHAR* Tag = bStudioDir ? TEXT("Studio override ") : TEXT("");
	int32 Changed = 0;
	TSet<FString> Seen;
	for (const FString& File : Files)
	{
		// Folders whose names start with "_" (the stage's _preview sheets, the _rig exports) never hold clips.
		{
			FString Rel = File.Replace(TEXT("\\"), TEXT("/"));
			const FString Base = FString(Dir).Replace(TEXT("\\"), TEXT("/"));
			if (Rel.StartsWith(Base)) { Rel.RightChopInline(Base.Len()); }
			if (Rel.StartsWith(TEXT("_")) || Rel.Contains(TEXT("/_"))) continue;
		}
		// <Dir>/<Rig>/<Clip>.cmanim.json: the folder names the rig, the file the clip.
		const FString Rig = FPaths::GetCleanFilename(FPaths::GetPath(File));
		const FString ClipName = FPaths::GetCleanFilename(File).LeftChop(FString(TEXT(".cmanim.json")).Len());
		const FString Key = Rig + TEXT("/") + ClipName;
		Seen.Add(Key);
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*File);
		if (const TSharedPtr<FClip>* Old = Into.Find(Key)) { if ((*Old)->Stamp == Stamp) continue; }
		// A bad or half-written file never blanks the pose: keep the last good version, and
		// don't retry the broken one until it changes again.
		static TMap<FString, FDateTime> BadStamps;
		if (const FDateTime* Bad = BadStamps.Find(File)) { if (*Bad == Stamp) continue; }
		TSharedPtr<FClip> C = MakeShared<FClip>();
		FString Err;
		if (!LoadClipFile(File, *C, &Err))
		{
			UE_LOG(LogCrystal, Warning, TEXT("cm-anim: %s: %s (keeping the last good version)"), *File, *Err);
			BadStamps.Add(File, Stamp);
			continue;
		}
		BadStamps.Remove(File);
		C->Stamp = Stamp;
		// The file name is the clip's name (so a renamed copy never shadows the clip it was copied from).
		if (!C->Name.IsNone() && !C->Name.ToString().Equals(ClipName, ESearchCase::CaseSensitive))
		{
			UE_LOG(LogCrystal, Warning, TEXT("cm-anim: %s says its name is \"%s\"; it plays as %s (the file name)"), *File, *C->Name.ToString(), *Key);
		}
		C->Name = FName(*ClipName);
		C->bStudio = bStudioDir;
		if (C->Rig.IsEmpty()) { C->Rig = Rig; }
		if (bStudioDir) { UE_LOG(LogCrystal, Log, TEXT("cm-anim: %s%s %s (%.2fs, %d tracks) from %s"), Tag, *Key, Into.Contains(Key) ? TEXT("reloaded") : TEXT("loaded"), C->Duration, C->Tracks.Num(), *File); }
		else if (bLoaded) { UE_LOG(LogCrystal, Log, TEXT("cm-anim: reloaded %s (%.2fs, %d tracks)"), *Key, C->Duration, C->Tracks.Num()); }
		Into.Add(Key, C);
		++Changed;
	}
	for (auto It = Into.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			UE_LOG(LogCrystal, Log, TEXT("cm-anim: %s%s removed%s"), Tag, *It.Key(), bStudioDir ? TEXT(", back to the Content/Anim clip") : TEXT(""));
			It.RemoveCurrent(); ++Changed;
		}
	}
	return Changed;
}

void FLibrary::AddForTest(const FString& Rig, const FClip& Clip)
{
	TSharedPtr<FClip> C = MakeShared<FClip>(Clip);
	C->Rig = Rig;
	Clips.Add(Rig + TEXT("/") + Clip.Name.ToString(), C);
	++Generation;
}

int32 FLibrary::Poll(bool bForce)
{
#if UE_BUILD_SHIPPING
	if (bLoaded && !bForce) return 0;
#endif
	const double Now = FPlatformTime::Seconds();
	if (bLoaded && !bForce && Now - LastPoll < 0.5) return 0;
	LastPoll = Now;
	int32 Changed = PollFolder(Folder(), Clips, false);
	const FString Ex = ExchangeFolder();
	if (!Ex.IsEmpty()) { Changed += PollFolder(Ex, Studio, true); }
	if (!bLoaded)
	{
		UE_LOG(LogCrystal, Log, TEXT("cm-anim: %d clips from %s, %d Studio overrides from %s"), Clips.Num(), *Folder(), Studio.Num(), Ex.IsEmpty() ? TEXT("(off)") : *Ex);
	}
	bLoaded = true;
	if (Changed) { ++Generation; }
	return Changed;
}

const FClip* FLibrary::Find(const FString& Rig, FName Clip)
{
	if (!bLoaded) { Poll(true); }
	if (Clip.IsNone()) return nullptr;
	const FString Key = Rig + TEXT("/") + Clip.ToString();
	if (const TSharedPtr<FClip>* S = Studio.Find(Key)) { return S->Get(); }
	if (HiddenBuiltIn.Contains(Key)) return nullptr;
	const TSharedPtr<FClip>* C = Clips.Find(Key);
	return C ? C->Get() : nullptr;
}

TArray<FString> ValidateClipFile(const FString& Path, const TMap<FString, TArray<FName>>& KnownRigs)
{
	TArray<FString> P;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { P.Add(TEXT("can't read the file")); return P; }
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { P.Add(TEXT("not valid JSON")); return P; }
	FString S;
	if (!J->TryGetStringField(TEXT("format"), S) || S != TEXT("cm-anim")) { P.Add(TEXT("format is not \"cm-anim\"")); }
	double Ver = 0.0;
	if (!J->TryGetNumberField(TEXT("version"), Ver) || Ver != 1.0) { P.Add(TEXT("version is not 1")); }
	const FString FolderRig = FPaths::GetCleanFilename(FPaths::GetPath(Path));
	FString Rig = FolderRig;
	if (J->TryGetStringField(TEXT("rig"), S) && !S.IsEmpty())
	{
		Rig = S;
		if (S != FolderRig) { P.Add(FString::Printf(TEXT("rig \"%s\" doesn't match its folder \"%s\""), *S, *FolderRig)); }
	}
	const TArray<FName>* Bones = KnownRigs.Find(Rig);
	if (!Bones) { P.Add(FString::Printf(TEXT("unknown rig \"%s\""), *Rig)); }
	double Dur = 1.0;
	if (!J->TryGetNumberField(TEXT("duration"), Dur) || Dur <= 0.0) { P.Add(TEXT("duration missing or not above 0")); Dur = 1e9; }
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Bones && J->TryGetArrayField(TEXT("mask"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr) { if (V->TryGetString(S) && !Bones->Contains(FName(*S))) { P.Add(FString::Printf(TEXT("mask names unknown part \"%s\""), *S)); } }
	}
	static const TSet<FString> Eases = { TEXT("auto"), TEXT("linear"), TEXT("smooth"), TEXT("in"), TEXT("out"), TEXT("back"), TEXT("step") };
	const TSharedPtr<FJsonObject>* Tracks = nullptr;
	if (!J->TryGetObjectField(TEXT("tracks"), Tracks)) { P.Add(TEXT("no tracks")); return P; }
	for (const auto& TP : (*Tracks)->Values)
	{
		if (Bones && !Bones->Contains(FName(*TP.Key))) { P.Add(FString::Printf(TEXT("unknown track \"%s\""), *TP.Key)); }
		const TSharedPtr<FJsonObject>* TO = nullptr;
		if (!TP.Value->TryGetObject(TO)) { P.Add(FString::Printf(TEXT("track %s is not an object"), *TP.Key)); continue; }
		for (const auto& CP : (*TO)->Values)
		{
			int32 Ch = INDEX_NONE;
			for (int32 C = 0; C < NumChannels; ++C) { if (CP.Key == ChannelNames[C]) { Ch = C; } }
			if (Ch == INDEX_NONE) { P.Add(FString::Printf(TEXT("%s: unknown channel \"%s\""), *TP.Key, *CP.Key)); continue; }
			const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
			if (!CP.Value->TryGetArray(Keys)) { P.Add(FString::Printf(TEXT("%s.%s is not a key list"), *TP.Key, *CP.Key)); continue; }
			double LastT = -1.0;
			for (const TSharedPtr<FJsonValue>& KV : *Keys)
			{
				const TArray<TSharedPtr<FJsonValue>>* KA = nullptr;
				double T = 0.0, V = 0.0;
				if (!KV->TryGetArray(KA) || KA->Num() < 2 || !(*KA)[0]->TryGetNumber(T) || !(*KA)[1]->TryGetNumber(V))
				{
					P.Add(FString::Printf(TEXT("%s.%s: a key is not [t, value, ease?]"), *TP.Key, *CP.Key)); continue;
				}
				if (T < LastT) { P.Add(FString::Printf(TEXT("%s.%s: keys not in time order at t=%.3f"), *TP.Key, *CP.Key, T)); }
				if (T < 0.0 || T > Dur + 1e-4) { P.Add(FString::Printf(TEXT("%s.%s: key at t=%.3f outside 0..duration"), *TP.Key, *CP.Key, T)); }
				LastT = T;
				FString E;
				if (KA->Num() >= 3 && (!(*KA)[2]->TryGetString(E) || !Eases.Contains(E.ToLower())))
				{
					P.Add(FString::Printf(TEXT("%s.%s: unknown ease \"%s\" at t=%.3f"), *TP.Key, *CP.Key, *E, T));
				}
			}
		}
	}
	return P;
}

const FClip* FLayer::CurrentClip() const
{
	return FLibrary::Get().Find(Rig, Current);
}

void FLayer::Play(FName Clip, bool bRestart)
{
	TargetWeight = 1.f;
	const FClip* C = FLibrary::Get().Find(Rig, Clip);
	const float In = C ? C->BlendIn : 0.15f;
	WeightSpeed = 1.f / FMath::Max(0.01f, In);
	if (Clip == Current && !bRestart) return;
	if (Weight <= 0.001f)
	{
		// Nothing showing yet: start fresh, the layer weight does the blend.
		Current = Clip; Time = 0.f; Previous = NAME_None; Fade = 1.f;
		return;
	}
	Previous = Current; PrevTime = Time; PrevRate = Rate;
	Current = Clip; Time = 0.f;
	Fade = 0.f; FadeDur = FMath::Max(0.01f, In);
}

void FLayer::Advance(float Dt, TFunctionRef<void(FName)> OnEvent)
{
	Weight = FMath::FInterpConstantTo(Weight, TargetWeight, Dt, WeightSpeed);
	if (Fade < 1.f) { Fade = FMath::Min(1.f, Fade + Dt / FadeDur); }
	if (Fade >= 1.f) { Previous = NAME_None; }
	if (!Previous.IsNone()) { PrevTime += Dt * PrevRate; }
	const FClip* C = CurrentClip();
	const float T0 = Time;
	Time += Dt * Rate;
	if (!C || C->Events.Num() == 0 || TargetWeight <= 0.f) return;
	// Events crossed in (T0, Time], wrapping for loops.
	const float Dur = FMath::Max(0.01f, C->Duration);
	if (!C->bLoop)
	{
		for (const FAnimEvent& E : C->Events) { if (E.T > T0 && E.T <= Time) { OnEvent(E.Name); } else if (T0 == 0.f && E.T == 0.f) { OnEvent(E.Name); } }
		return;
	}
	const float A = C->Wrap(T0), Span = FMath::Min(Time - T0, Dur);
	for (const FAnimEvent& E : C->Events)
	{
		float D = E.T - A;
		if (D <= 0.f) { D += Dur; }
		if (D <= Span) { OnEvent(E.Name); }
	}
}

void FLayer::Evaluate(TMap<FName, FBonePose>& Pose, const TArray<FName>* ExtraMask) const
{
	if (Weight <= 0.f) return;
	FLibrary& Lib = FLibrary::Get();
	const FClip* Cur = Lib.Find(Rig, Current);
	const FClip* Prev = Previous.IsNone() ? nullptr : Lib.Find(Rig, Previous);
	if (!Cur && !Prev) return;
	TSet<FName> Bones;
	if (Cur) { for (const auto& T : Cur->Tracks) { Bones.Add(T.Key); } }
	if (Prev) { for (const auto& T : Prev->Tracks) { Bones.Add(T.Key); } }
	const float F = Prev ? Fade : 1.f;
	for (const FName& Bone : Bones)
	{
		if (ExtraMask && ExtraMask->Num() > 0 && !ExtraMask->Contains(Bone)) continue;
		const bool bCur = Cur && Cur->Affects(Bone);
		const bool bPrev = Prev && Prev->Affects(Bone);
		for (int32 Ch = 0; Ch < NumChannels; ++Ch)
		{
			float VC = 0.f, VP = 0.f;
			const bool HC = bCur && Cur->Eval(Bone, Ch, Time, VC);
			const bool HP = bPrev && Prev->Eval(Bone, Ch, PrevTime, VP);
			if (!HC && !HP) continue;
			float V, W;
			// Angles blend the short way round between two clips (a clip that ends a full turn at
			// +-360 must not unwind backwards into the next one); inside one clip the keys play as
			// authored, so a 0 -> 360 key is still a real spin.
			const bool bAngle = Ch <= Roll;
			if (HC && HP) { if (bAngle) { VP = VC + FMath::FindDeltaAngleDegrees(VC, VP); } V = FMath::Lerp(VP, VC, F); W = 1.f; }
			else if (HC) { V = VC; W = F; }
			else { V = VP; W = 1.f - F; }
			W *= Weight;
			if (W <= 0.f) continue;
			// Stack over what the layers below wrote: lerp(lerp(p, V0, W0), V, W).
			FBonePose& P = Pose.FindOrAdd(Bone);
			const float W0 = P.W[Ch];
			const float W1 = 1.f - (1.f - W0) * (1.f - W);
			const float Below = (bAngle && W0 > 0.f) ? V + FMath::FindDeltaAngleDegrees(V, P.V[Ch]) : P.V[Ch];
			P.V[Ch] = W1 > 0.f ? (Below * W0 * (1.f - W) + V * W) / W1 : V;
			P.W[Ch] = W1;
		}
	}
}
}
