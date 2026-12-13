#pragma once

#include "CoreMinimal.h"

/**
 * Title screen "Check for Updates": asks GitHub's public releases API (no sign-in, no tokens)
 * for the newest release of Crystal Memoria, pre-releases included, and compares its version
 * with this build's. All state is read by the menu on the game thread.
 */
class FCMUpdateCheck : public TSharedFromThis<FCMUpdateCheck>
{
public:
	enum class EState : uint8 { Idle, Checking, UpToDate, Available, Failed };

	void Start(const FString& InCurrentVersion);
	EState GetState() const { return State; }
	const FString& GetCurrent() const { return Current; }
	const FString& GetLatest() const { return Latest; }
	const FString& GetReleaseName() const { return ReleaseName; }
	const FString& GetNotes() const { return Notes; }
	const FString& GetReleaseUrl() const { return ReleaseUrl; }
	const FString& GetError() const { return Error; }
	void Reset() { State = EState::Idle; }

	/** Compares dotted versions ("v0.5.0", "0.10.1-beta"): <0, 0 or >0. */
	static int32 CompareVersions(const FString& A, const FString& B);

	static constexpr const TCHAR* ReleasesApi = TEXT("https://api.github.com/repos/labombardmaine-ops/Crystal-Memoria/releases?per_page=20");
	static constexpr const TCHAR* ReleasesPage = TEXT("https://github.com/labombardmaine-ops/Crystal-Memoria/releases");

private:
	EState State = EState::Idle;
	FString Current, Latest, ReleaseName, Notes, ReleaseUrl, Error;
};
