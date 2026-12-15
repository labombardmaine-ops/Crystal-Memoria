#include "Game/CMBossCard.h"
#include "Engine/Texture2D.h"
#include "Engine/Canvas.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TArray<FCMBossCard>& Cards() { static TArray<FCMBossCard> C; return C; }
	TArray<TStrongObjectPtr<UTexture2D>>& Keep() { static TArray<TStrongObjectPtr<UTexture2D>> K; return K; }
	bool GLoaded = false;
	bool GSkipped = false;

	TAutoConsoleVariable<FString> CVarDir(TEXT("cm.BossCard.Dir"), TEXT(""), TEXT("Tests: read the boss cards' art from this folder instead of Content/BossCards (BossCards.json is still read from Content)."));
	TAutoConsoleVariable<int32> CVarExit(TEXT("cm.BossCard.Exit"), -1, TEXT("Tests: the card exit, 0 fade, 1 swipe, 2 fold (-1 = as in BossCards.json). Read at the first card."));
	TAutoConsoleVariable<int32> CVarAlt(TEXT("cm.BossCard.Alternates"), 0, TEXT("Tests: use BossCards.json's 'alternates' (the splash card) instead of 'cards'. Read once, at the first card."));
	FString Dir() { return FPaths::ProjectContentDir() / TEXT("BossCards"); }
	FString ArtDir() { const FString D = CVarDir.GetValueOnGameThread(); return D.IsEmpty() ? Dir() : D; }

	void LoadData()
	{
		if (GLoaded) return;
		GLoaded = true;
		FString Txt;
		if (!FFileHelper::LoadFileToString(Txt, *(Dir() / TEXT("BossCards.json")))) { UE_LOG(LogTemp, Log, TEXT("BossCard: no BossCards.json")); return; }
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Txt), Root) || !Root) { UE_LOG(LogTemp, Warning, TEXT("BossCard: BossCards.json does not parse")); return; }
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Root->TryGetArrayField(CVarAlt.GetValueOnGameThread() ? TEXT("alternates") : TEXT("cards"), Arr)) return;
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject(); if (!O) continue;
			FCMBossCard C;
			C.Boss = FName(*O->GetStringField(TEXT("boss")));
			C.Image = O->GetStringField(TEXT("image"));
			C.bSplash = O->GetStringField(TEXT("mode")).Equals(TEXT("splash"), ESearchCase::IgnoreCase);
			double D = 0; if (O->TryGetNumberField(TEXT("holdSeconds"), D)) { C.Hold = FMath::Clamp((float)D, 0.5f, 10.f); }
			if (O->TryGetNumberField(TEXT("fadeInSeconds"), D)) { C.FadeIn = FMath::Clamp((float)D, 0.05f, 3.f); }
			if (O->TryGetNumberField(TEXT("fadeOutSeconds"), D)) { C.FadeOut = FMath::Clamp((float)D, 0.05f, 3.f); }
			FString Ex; if (O->TryGetStringField(TEXT("exit"), Ex)) { C.Exit = Ex.Equals(TEXT("swipe"), ESearchCase::IgnoreCase) ? 1 : Ex.Equals(TEXT("fold"), ESearchCase::IgnoreCase) ? 2 : 0; }
			if (O->TryGetNumberField(TEXT("exitSeconds"), D)) { C.FadeOut = FMath::Clamp((float)D, 0.05f, 3.f); }
			bool B = true; if (O->TryGetBoolField(TEXT("frames"), B)) { C.bFrames = B && !C.bSplash; } else { C.bFrames = !C.bSplash; }
			if (CVarExit.GetValueOnGameThread() >= 0) { C.Exit = FMath::Clamp(CVarExit.GetValueOnGameThread(), 0, 2); }
			Cards().Add(C);
		}
	}

	/** Find the corner frames: opaque pieces that hug the image's edges in a corner, plus every
	 *  piece inside the box they make. The rest is the lockup. Works on a quarter-size alpha grid. */
	void Analyse(FCMBossCard& C, const FImage& Img)
	{
		const int32 W = Img.SizeX, H = Img.SizeY, S = 4, GW = W / S, GH = H / S;
		TArray<uint8> A; A.SetNumZeroed(GW * GH);
		const TArrayView64<const FColor> Px = Img.AsBGRA8();
		for (int32 Y = 0; Y < GH; ++Y) for (int32 X = 0; X < GW; ++X)
		{
			int32 M = 0;
			for (int32 j = 0; j < S; ++j) for (int32 i = 0; i < S; ++i) { M = FMath::Max<int32>(M, Px[(int64)(Y * S + j) * W + X * S + i].A); }
			A[Y * GW + X] = M > 40 ? 1 : 0;
		}
		TArray<int32> Lab; Lab.Init(-1, GW * GH);
		TArray<FBox2D> Box; TArray<int32> Stack;
		for (int32 I = 0; I < GW * GH; ++I)
		{
			if (!A[I] || Lab[I] >= 0) continue;
			const int32 L = Box.Num(); FBox2D B(ForceInit); Stack.Reset(); Stack.Add(I); Lab[I] = L;
			while (Stack.Num())
			{
				const int32 P = Stack.Pop(); const int32 X = P % GW, Y = P / GW;
				B += FVector2D(X, Y); B += FVector2D(X + 1, Y + 1);
				for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx)
				{
					const int32 NX = X + dx, NY = Y + dy; if (NX < 0 || NY < 0 || NX >= GW || NY >= GH) continue;
					const int32 N = NY * GW + NX; if (A[N] && Lab[N] < 0) { Lab[N] = L; Stack.Add(N); }
				}
			}
			Box.Add(B);
		}
		const float EX = GW * 0.07f, EY = GH * 0.09f;
		TArray<int32> Which; Which.Init(-1, Box.Num());
		for (int32 K = 0; K < 4; ++K)
		{
			const bool bR = K & 1, bB = K >= 2;
			FBox2D CB(ForceInit);
			for (int32 L = 0; L < Box.Num(); ++L)
			{
				const FBox2D& B = Box[L];
				const bool bInQuad = (bR ? B.Min.X >= GW * 0.5f : B.Max.X <= GW * 0.5f) && (bB ? B.Min.Y >= GH * 0.5f : B.Max.Y <= GH * 0.5f);
				const bool bHugX = bR ? B.Max.X >= GW - EX : B.Min.X <= EX;
				const bool bHugY = bB ? B.Max.Y >= GH - EY : B.Min.Y <= EY;
				if (bInQuad && (bHugX || bHugY)) { Which[L] = K; CB += B; }
			}
			if (!CB.bIsValid) { C.Corners[K] = FBox2D(ForceInit); continue; }
			for (int32 L = 0; L < Box.Num(); ++L) { if (Which[L] < 0 && CB.IsInside(Box[L].GetCenter()) && CB.ExpandBy(1).IsInside(Box[L])) { Which[L] = K; } }
			C.Corners[K] = FBox2D(CB.Min * S, CB.Max * S);
		}
		FBox2D LB(ForceInit);
		for (int32 L = 0; L < Box.Num(); ++L) { if (Which[L] < 0) { LB += Box[L]; } }
		C.Lockup = LB.bIsValid ? FBox2D(LB.Min * S, LB.Max * S) : FBox2D(FVector2D(0, 0), FVector2D(W, H));
		UE_LOG(LogTemp, Log, TEXT("BossCard %s: %dx%d, %d pieces; lockup %s; corners %s | %s | %s | %s"), *C.Image, W, H, Box.Num(), *C.Lockup.ToString(),
			*C.Corners[0].ToString(), *C.Corners[1].ToString(), *C.Corners[2].ToString(), *C.Corners[3].ToString());
	}

	class FSkipWatch : public IInputProcessor
	{
	public:
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		// Note the press and let it through: the card never takes the player's input.
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& E) override { if (!E.IsRepeat()) { GSkipped = true; } return false; }
		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { GSkipped = true; return false; }
		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& E) override { if (FMath::Abs(E.GetAnalogValue()) > 0.6f && E.GetKey().IsGamepadKey() && !E.GetKey().IsAnalog()) { GSkipped = true; } return false; }
		virtual const TCHAR* GetDebugName() const override { return TEXT("CMBossCardSkip"); }
	};
	TSharedPtr<FSkipWatch> GWatch;
}

FCMBossCard* FCMBossCard::Find(FName Boss)
{
	LoadData();
	for (FCMBossCard& C : Cards())
	{
		if (C.Boss != Boss) continue;
		if (!C.Texture && C.W == 0)
		{
			C.W = -1; // tried
			FImage Img;
			const FString Path = ArtDir() / C.Image;
			if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Img)) { UE_LOG(LogTemp, Log, TEXT("BossCard %s: no art at %s, using the plain name"), *Boss.ToString(), *Path); return nullptr; }
			Img.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			C.W = Img.SizeX; C.H = Img.SizeY;
			Analyse(C, Img);
			UTexture2D* T = FImageUtils::CreateTexture2DFromImage(Img);
			if (!T) return nullptr;
			T->Filter = TF_Bilinear; T->SRGB = true; T->LODGroup = TEXTUREGROUP_UI; T->UpdateResource();
			Keep().Emplace(T);
			C.Texture = T;
		}
		return C.Texture ? &C : nullptr;
	}
	return nullptr;
}

namespace
{
	/** Keep the part of a polygon on the side where P . N <= S. */
	TArray<FVector2D> ClipHalf(const TArray<FVector2D>& In, const FVector2D& N, float S)
	{
		TArray<FVector2D> Out;
		for (int32 I = 0; I < In.Num(); ++I)
		{
			const FVector2D A = In[I], B = In[(I + 1) % In.Num()];
			const float DA = FVector2D::DotProduct(A, N) - S, DB = FVector2D::DotProduct(B, N) - S;
			if (DA <= 0.f) { Out.Add(A); }
			if ((DA < 0.f) != (DB < 0.f) && DA != DB) { Out.Add(A + (B - A) * (DA / (DA - DB))); }
		}
		return Out;
	}
	void Fan(UCanvas* Canvas, const TArray<FVector2D>& P, const FTexture* Tex, TFunctionRef<FVector2D(const FVector2D&)> UV, TFunctionRef<FLinearColor(const FVector2D&)> Col)
	{
		if (P.Num() < 3) return;
		TArray<FCanvasUVTri> Tris;
		for (int32 I = 1; I + 1 < P.Num(); ++I)
		{
			FCanvasUVTri T;
			T.V0_Pos = P[0]; T.V1_Pos = P[I]; T.V2_Pos = P[I + 1];
			T.V0_UV = UV(P[0]); T.V1_UV = UV(P[I]); T.V2_UV = UV(P[I + 1]);
			T.V0_Color = Col(P[0]); T.V1_Color = Col(P[I]); T.V2_Color = Col(P[I + 1]);
			Tris.Add(T);
		}
		FCanvasTriangleItem Item(Tris, Tex);
		Item.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Item);
	}
}

void FCMBossCard::Draw(AHUD* Hud, UCanvas* Canvas, float Alpha, float ExitT) const
{
	if (!Texture || !Hud || !Canvas || Alpha <= 0.f) return;
	const float CX = Canvas->ClipX, CY = Canvas->ClipY;
	const FLinearColor Tint(1.f, 1.f, 1.f, Alpha);
	auto Piece = [&](const FBox2D& Src, float X, float Y, float Sc)
	{
		const FVector2D Sz = Src.GetSize();
		Hud->DrawTexture(Texture, X, Y, Sz.X * Sc, Sz.Y * Sc, Src.Min.X / W, Src.Min.Y / H, Sz.X / W, Sz.Y / H, Tint, BLEND_Translucent);
	};
	if (bSplash)
	{
		// The whole art, as large as fits, never stretched, over a dark veil.
		Hud->DrawRect(FLinearColor(0.f, 0.f, 0.02f, 0.6f * Alpha * (1.f - FMath::SmoothStep(0.f, 1.f, ExitT))), 0, 0, CX, CY);
		const float Sc = FMath::Min(CX / W, CY / H);
		float X0 = (CX - W * Sc) * 0.5f, Y0 = (CY - H * Sc) * 0.5f;
		const float DW = W * Sc, DH = H * Sc;
		if (ExitT > 0.f && Exit == 1)
		{
			// Swipe: slides off along the diagonal to the lower right, speeding up as it goes.
			const float E = ExitT * ExitT * (1.6f - 0.6f * ExitT);
			const float K = FMath::Max((CX - X0) / CX, (CY - Y0) / CY) * 1.02f;
			X0 += E * K * CX; Y0 += E * K * CY;
		}
		else if (ExitT > 0.f && Exit == 2)
		{
			// Fold: a line across the diagonal moves from the lower right corner to the upper left; the
			// card beyond it is folded over onto the card, showing its plain back with a lit crease edge,
			// and the fight shows where it was.
			const FTexture* Res = Texture->GetResource();
			const FVector2D N = FVector2D(DW, DH).GetSafeNormal();
			const FVector2D O(X0, Y0);
			const TArray<FVector2D> Rect = { O, O + FVector2D(DW, 0), O + FVector2D(DW, DH), O + FVector2D(0, DH) };
			const float SMin = FVector2D::DotProduct(O, N), SMax = FVector2D::DotProduct(O + FVector2D(DW, DH), N);
			const float E = FMath::SmoothStep(0.f, 1.f, ExitT);
			const float S = SMax - E * (SMax - SMin) * 1.05f;
			const float A = Alpha * (1.f - FMath::Clamp((ExitT - 0.85f) / 0.15f, 0.f, 1.f));
			auto UV = [&](const FVector2D& P) { return FVector2D((P.X - X0) / DW, (P.Y - Y0) / DH); };
			Fan(Canvas, ClipHalf(Rect, N, S), Res, UV, [&](const FVector2D&) { return FLinearColor(1, 1, 1, A); });
			// The folded flap: the part beyond the line, mirrored across it.
			TArray<FVector2D> Flap = ClipHalf(Rect, -N, -S);
			for (FVector2D& P : Flap) { P -= 2.f * (FVector2D::DotProduct(P, N) - S) * N; }
			const float Span = FMath::Max(1.f, SMax - SMin);
			Fan(Canvas, Flap, GWhiteTexture, UV, [&](const FVector2D& P)
			{
				// Darker away from the crease; a bright lit edge right at it.
				const float D = (S - FVector2D::DotProduct(P, N)) / Span;
				const float L = FMath::Lerp(0.62f, 0.3f, FMath::Clamp(D * 2.5f, 0.f, 1.f));
				return FLinearColor(L * 0.85f, L * 0.9f, L, A);
			});
			const float EdgeW = FMath::Max(2.f, CY * 0.006f);
			TArray<FVector2D> Edge = ClipHalf(ClipHalf(Rect, N, S), -N, -(S - EdgeW));
			Fan(Canvas, Edge, GWhiteTexture, UV, [&](const FVector2D&) { return FLinearColor(0.75f, 0.95f, 1.f, 0.7f * A); });
			return;
		}
		Piece(FBox2D(FVector2D(0, 0), FVector2D(W, H)), X0, Y0, Sc);
		return;
	}
	// Overlay: sized to the screen's height (the art is 16:9); a soft dark band behind the lockup
	// keeps it readable over a bright meadow.
	const float Sc = CY / H;
	if (bFrames)
	{
		for (int32 K = 0; K < 4; ++K)
		{
			const FBox2D& B = Corners[K]; if (!B.bIsValid) continue;
			const bool bR = K & 1, bB = K >= 2;
			const float X = bR ? CX - (W - B.Min.X) * Sc : B.Min.X * Sc;
			const float Y = bB ? CY - (H - B.Min.Y) * Sc : B.Min.Y * Sc;
			Piece(B, X, Y, Sc);
		}
	}
	const FVector2D LS = Lockup.GetSize();
	const float LSc = FMath::Min(Sc, CX * 0.9f / FMath::Max(1.f, (float)LS.X));
	const float LX = (CX - LS.X * LSc) * 0.5f + (Lockup.GetCenter().X - W * 0.5f) * LSc;
	const float LY = CY - (H - Lockup.Max.Y) * Sc - LS.Y * LSc;
	const float Pad = 30.f * Sc;
	Hud->DrawRect(FLinearColor(0.f, 0.f, 0.03f, 0.35f * Alpha), 0, LY - Pad, CX, LS.Y * LSc + 2.f * Pad);
	Piece(Lockup, LX, LY, LSc);
}

void FCMBossCard::WatchSkip(bool bOn)
{
	if (!FSlateApplication::IsInitialized()) return;
	if (bOn)
	{
		GSkipped = false;
		if (!GWatch) { GWatch = MakeShared<FSkipWatch>(); FSlateApplication::Get().RegisterInputPreProcessor(GWatch); }
	}
	else if (GWatch) { FSlateApplication::Get().UnregisterInputPreProcessor(GWatch); GWatch.Reset(); GSkipped = false; }
}

bool FCMBossCard::WasSkipped() { return GSkipped; }
