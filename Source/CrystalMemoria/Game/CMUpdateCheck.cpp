#include "Game/CMUpdateCheck.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	TArray<int32> ParseVersionParts(FString V)
	{
		V.TrimStartAndEndInline();
		if (V.StartsWith(TEXT("v"), ESearchCase::IgnoreCase)) { V.RightChopInline(1); }
		int32 Dash;
		if (V.FindChar(TEXT('-'), Dash)) { V.LeftInline(Dash); }
		TArray<FString> Bits;
		V.ParseIntoArray(Bits, TEXT("."));
		TArray<int32> Out;
		for (const FString& B : Bits) { Out.Add(FCString::Atoi(*B)); }
		return Out;
	}
}

int32 FCMUpdateCheck::CompareVersions(const FString& A, const FString& B)
{
	const TArray<int32> PA = ParseVersionParts(A), PB = ParseVersionParts(B);
	for (int32 I = 0; I < FMath::Max(PA.Num(), PB.Num()); ++I)
	{
		const int32 X = PA.IsValidIndex(I) ? PA[I] : 0, Y = PB.IsValidIndex(I) ? PB[I] : 0;
		if (X != Y) return X < Y ? -1 : 1;
	}
	return 0;
}

void FCMUpdateCheck::Start(const FString& InCurrentVersion)
{
	if (State == EState::Checking) return;
	Current = InCurrentVersion;
	Latest.Reset(); ReleaseName.Reset(); Notes.Reset(); Error.Reset();
	ReleaseUrl = ReleasesPage;
	State = EState::Checking;

	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(ReleasesApi);
	Req->SetVerb(TEXT("GET"));
	Req->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
	Req->SetHeader(TEXT("User-Agent"), TEXT("CrystalMemoria-UpdateCheck"));
	Req->SetTimeout(10.f);
	TWeakPtr<FCMUpdateCheck> WeakThis = AsShared();
	Req->OnProcessRequestComplete().BindLambda([WeakThis](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		TSharedPtr<FCMUpdateCheck> This = WeakThis.Pin();
		if (!This) return;
		if (!bOk || !Resp.IsValid())
		{
			This->Error = TEXT("Couldn't reach GitHub. Check your internet connection and try again.");
			This->State = EState::Failed;
			return;
		}
		if (Resp->GetResponseCode() != 200)
		{
			This->Error = FString::Printf(TEXT("GitHub didn't answer (error %d). Try again in a little while."), Resp->GetResponseCode());
			This->State = EState::Failed;
			return;
		}
		TArray<TSharedPtr<FJsonValue>> Releases;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Resp->GetContentAsString());
		if (!FJsonSerializer::Deserialize(Reader, Releases))
		{
			This->Error = TEXT("The update information couldn't be read. Try again later.");
			This->State = EState::Failed;
			return;
		}
		// Newest version among published releases (pre-releases count, drafts don't).
		TSharedPtr<FJsonObject> Best;
		FString BestTag;
		for (const TSharedPtr<FJsonValue>& V : Releases)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (!V.IsValid() || !V->TryGetObject(O) || !O) continue;
			bool bDraft = false;
			(*O)->TryGetBoolField(TEXT("draft"), bDraft);
			FString Tag;
			if (bDraft || !(*O)->TryGetStringField(TEXT("tag_name"), Tag)) continue;
			if (!Best || CompareVersions(Tag, BestTag) > 0) { Best = *O; BestTag = Tag; }
		}
		if (!Best || CompareVersions(BestTag, This->Current) <= 0)
		{
			This->State = EState::UpToDate;
			return;
		}
		This->Latest = BestTag.StartsWith(TEXT("v")) ? BestTag : TEXT("v") + BestTag;
		Best->TryGetStringField(TEXT("name"), This->ReleaseName);
		Best->TryGetStringField(TEXT("body"), This->Notes);
		FString Url;
		if (Best->TryGetStringField(TEXT("html_url"), Url) && Url.StartsWith(TEXT("https://github.com/labombardmaine-ops/Crystal-Memoria/")))
		{
			This->ReleaseUrl = Url; // only ever open the project's own release page
		}
		This->State = EState::Available;
	});
	if (!Req->ProcessRequest())
	{
		Error = TEXT("Couldn't start the update check.");
		State = EState::Failed;
	}
}
