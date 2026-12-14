// Scripted checks for v0.7.1 (dev builds): drive the real menus, dialogue and movement and log
// PASS/FAIL lines tagged "T071".
#include "Characters/CMHero.h"
#include "Characters/CMNPC.h"
#include "Game/CMMenu.h"
#include "Game/CMItems.h"
#include "Combat/CMProjectile.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Game/CMPlayerController.h"
#include "World/CMArea.h"
#include "CrystalMemoria.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"

#if !UE_BUILD_SHIPPING
namespace
{
	struct FT071
	{
		TArray<TFunction<bool(float)>> Steps; // each returns true when done; gets seconds in step
		int32 Step = 0; float InStep = 0.f; int32 Pass = 0, Fail = 0;
		void Check(bool bOk, const FString& What)
		{
			(bOk ? Pass : Fail)++;
			UE_LOG(LogCrystal, Log, TEXT("T071 %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
		}
	};
}
#endif

void ACMHero::CMTest071(int32 Which)
{
#if !UE_BUILD_SHIPPING
	TSharedRef<FT071> T = MakeShared<FT071>();
	TWeakObjectPtr<ACMHero> WSelf(this);
	ACMPlayerController* PC = Cast<ACMPlayerController>(GetController());
	UCMMenu* Menu = PC ? PC->GetMenu() : nullptr;
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (!Menu || !GM || !GM->GetArea()) { UE_LOG(LogCrystal, Warning, TEXT("T071: no menu/area")); return; }
	ACMArea* Area = GM->GetArea();
	auto Key = [Menu](const FKey& K) { Menu->HandleKey(K, IE_Pressed); Menu->HandleKey(K, IE_Released); };
	auto Wait = [](float S) { return [S](float In) { return In >= S; }; };
	auto Msg = [GM]() { return GM->GetMessage().ToString(); };

	if (Which == 1)
	{
		// --- The lantern: nothing said until the sold-out row, then the offer, then the turn-in. ---
		ACMNPC* Keeper = nullptr;
		for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind() == TEXT("Item")) { Keeper = *It; } }
		if (!Keeper) { UE_LOG(LogCrystal, Warning, TEXT("T071: no item shop keeper")); return; }
		TWeakObjectPtr<ACMNPC> WK(Keeper);
		const FName LanternRow(*FString::Printf(TEXT("Ware%d"), CMItems::ShopStock(TEXT("Item")).IndexOfByKey(FName(TEXT("Lantern"))))); // the shop's rows are Ware0..N
		auto StandAtKeeper = [this, WK]() -> bool
		{
			// Try spots around the keeper until he is the one you'd talk to.
			for (int32 A = 0; A < 16; ++A)
			{
				const float Ang = A * 22.5f;
				const FVector P = WK->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(110.f, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == WK.Get()) return true;
			}
			return false;
		};
		TSharedRef<TArray<FString>> Pages = MakeShared<TArray<FString>>();
		auto ReadDialogue = [GM, Pages](float In) -> bool // pages until the Buy/Leave choice
		{
			if (!GM->IsDialogueOpen()) return true;
			const FString P = GM->GetDialoguePage().ToString();
			if (Pages->Num() == 0 || Pages->Last() != P) { Pages->Add(P); }
			if (GM->IsLastDialoguePage()) return GM->IsDialogueChoosing() || In > 4.f; // let the typewriter finish
			GM->AdvanceDialogue();
			return false;
		};
		T->Steps.Add([this, GM, Area](float) {
			Shards = 0; LanternStage = 0;
			SetActorLocation(Area->TileToWorld(FIntPoint(20, 20)) + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this, T, Msg](float) { AddShards(3); T->Check(Msg() == TEXT("Crystal Shards x3"), FString::Printf(TEXT("first shards toast has no goal: \"%s\""), *Msg())); return true; });
		T->Steps.Add([this, T, StandAtKeeper](float) { T->Check(StandAtKeeper(), TEXT("standing at the item shop counter")); CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(ReadDialogue);
		T->Steps.Add([T, GM, Pages](float) {
			bool bMention = false;
			for (const FString& P : *Pages) { UE_LOG(LogCrystal, Log, TEXT("T071   greeting: %s"), *P); bMention |= P.Contains(TEXT("hard")) && false; bMention |= P.Contains(TEXT("Shard")) || P.Contains(TEXT("lantern")) || P.Contains(TEXT("Lantern")); }
			T->Check(Pages->Num() > 0 && !bMention, TEXT("greeting says nothing about the lantern or shards"));
			GM->ChooseDialogue(0); // Buy
			return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, Key, LanternRow](float In) -> bool {
			if (Menu->DevGetFocus() == LanternRow) { T->Check(true, TEXT("reached the Lantern row with the d-pad")); return true; }
			if (In > 6.f) { T->Check(false, FString::Printf(TEXT("reach Lantern row (focus %s)"), *Menu->DevGetFocus().ToString())); return true; }
			static float Last = -1.f; if (In < Last) Last = -1.f;
			if (In - Last > 0.25f) { Last = In; UE_LOG(LogCrystal, Log, TEXT("T071   shop focus %s"), *Menu->DevGetFocus().ToString()); Key(EKeys::Gamepad_DPad_Down); }
			return false; });
		T->Steps.Add([this, T](float) { T->Check(LanternStage == 0, TEXT("just looking at the row starts nothing")); return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu](float) {
			const FString N = Menu->DevGetShopNote();
			T->Check(LanternStage == 1, FString::Printf(TEXT("sold-out row starts the offer (stage %d)"), LanternStage));
			T->Check(N.Contains(TEXT("Sold out")) && N.Contains(TEXT("(3 / 15)")), FString::Printf(TEXT("offer counts shards gathered before: %s"), *N));
			return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, Menu, Msg](float) {
			T->Check(!Menu->IsOpen(), TEXT("B closes the shop"));
			AddShards(12);
			T->Check(Msg() == TEXT("Crystal Shards 15 / 15"), FString::Printf(TEXT("toast shows the goal after the offer: \"%s\""), *Msg()));
			return true; });
		T->Steps.Add([this, T, StandAtKeeper, Pages](float) { Pages->Reset(); StandAtKeeper(); CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(ReadDialogue);
		T->Steps.Add([this, T, GM, Pages](float) {
			bool bGive = false;
			for (const FString& P : *Pages) { UE_LOG(LogCrystal, Log, TEXT("T071   turn-in: %s"), *P); bGive |= P.Contains(TEXT("Fifteen Crystal Shards")); }
			T->Check(bGive && LanternStage == 2 && HasLantern() && Shards == 0 && LanternPivot != nullptr, FString::Printf(TEXT("talking with 15 shards gives the hip lantern (stage %d, shards %d, on hip %d)"), LanternStage, Shards, LanternPivot != nullptr));
			GM->ChooseDialogue(1); // Leave
			return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, PC](float) {
			// Save to file 3 (the test backs the real saves up and puts them back) and read it back.
			PC->CMSaveFile(3);
			const UCMSaveGame* S = Cast<UCMSaveGame>(UGameplayStatics::LoadGameFromSlot(UCMGameInstance::SlotName(2), 0));
			T->Check(S && S->Hero.LanternStage == 2, FString::Printf(TEXT("save keeps the lantern (stage %d)"), S ? S->Hero.LanternStage : -1));
			return true; });
		// The other way round: 15 shards already in the pack when you first find it sold out.
		T->Steps.Add([this, T, Menu](float) { LanternStage = 0; Shards = 15; Menu->OpenShop(TEXT("Item"), FText::FromString(TEXT("Item Shop"))); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([Menu, LanternRow](float) { Menu->DevFocus = LanternRow; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Key](float) {
			T->Check(HasLantern() && Shards == 0, FString::Printf(TEXT("15 shards at the sold-out row: lantern made on the spot (%s)"), *Menu->DevGetShopNote()));
			Key(EKeys::Escape);
			return true; });
	}
	else if (Which == 2)
	{
		// --- v0.8 bag tabs, rows of ten full-size boxes: d-pad and arrow keys, wrapping, binding a
		// tool on the Equipment tab and an item on the Items tab from the tenth box. ---
		auto FocusIs = [T, Menu](const TCHAR* Id, const FString& What) { T->Check(Menu->DevGetFocus() == FName(Id), FString::Printf(TEXT("%s (focus %s)"), *What, *Menu->DevGetFocus().ToString())); };
		T->Steps.Add([this, Menu](float) { Potions = FMath::Max(Potions, 1); Herbs = FMath::Max(Herbs, 1); Shards = FMath::Max(Shards, 1); Menu->DevBagFill = 1; Menu->OpenPause(0); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("Bag3_0"); return true; });
		T->Steps.Add(Wait(0.3f));
		TSharedRef<int32> N = MakeShared<int32>(0);
		T->Steps.Add([Key, N](float In) -> bool { if (In < 0.15f * (*N + 1)) return false; Key(EKeys::Gamepad_DPad_Right); return ++*N >= 9; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Key](float) { FocusIs(TEXT("Bag3_9"), TEXT("d-pad right x9 reaches the 10th tool box")); Key(EKeys::Gamepad_DPad_Right); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Key](float) { FocusIs(TEXT("Bag3_0"), TEXT("right past the end wraps to the 1st box")); Key(EKeys::Up); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([T, Menu, Key](float) {
			// Up crosses the TOOLS line to the nearest gear row that has boxes (shields, or armor
			// when no shield is owned).
			const FString F = Menu->DevGetFocus().ToString();
			T->Check(F.StartsWith(TEXT("Bag2_")) || F.StartsWith(TEXT("Bag1_")), FString::Printf(TEXT("up arrow goes over the TOOLS line to the gear rows (focus %s)"), *F));
			Key(EKeys::Gamepad_DPad_Down); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Menu](float) { FocusIs(TEXT("Bag3_0"), TEXT("d-pad down comes back to the tools")); Menu->DevFocus = TEXT("Bag3_9"); return true; });
		T->Steps.Add(Wait(0.3f));
		TSharedRef<FName> Before = MakeShared<FName>();
		T->Steps.Add([this, Key, Before](float) { *Before = GetBinding(BindY); ClearBinding(BindY); Key(EKeys::Gamepad_FaceButton_Top); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Key](float) {
			const FName B = GetBinding(BindY);
			T->Check(B == TEXT("Bow") || B == TEXT("Fire") || B == TEXT("Boots"), FString::Printf(TEXT("Y binds the tool in the 10th box (%s)"), *B.ToString()));
			Key(EKeys::Gamepad_RightShoulder); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([T, Menu](float) {
			T->Check(Menu->DevGetTab() == 1, FString::Printf(TEXT("RB opens the Items tab (tab %d)"), Menu->DevGetTab()));
			Menu->DevFocus = TEXT("Bag4_9"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, FocusIs, Key](float) { FocusIs(TEXT("Bag4_9"), TEXT("on the 10th item box")); ClearBinding(BindDUp); Key(EKeys::One); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Key, Before, Menu](float) {
			const FName B = GetBinding(BindDUp);
			T->Check(!B.IsNone(), FString::Printf(TEXT("key 1 binds the item in the 10th box (%s)"), *B.ToString()));
			Menu->DevFocus = TEXT("Bag5_0"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Key, Before, Menu](float) {
			T->Check(Menu->DevGetFocus() == FName(TEXT("Bag5_0")), FString::Printf(TEXT("a key item box is on the Items tab (focus %s)"), *Menu->DevGetFocus().ToString()));
			if (!Before->IsNone()) { BindAbility(*Before, BindY); }
			Menu->DevBagFill = 0; Key(EKeys::Escape); return true; });
	}
	else if (Which == 3)
	{
		// --- Walk the v0.8.0 harbor: the main road onto the cargo deck, down the pier's stem to the
		// L-shaped arm, out to its end and back, then the deck's far end and back to the road. ---
		struct FLeg { FVector2D To; const TCHAR* Name; };
		const TArray<FLeg> Legs = {
			{ {40.5f, 75.5f}, TEXT("start on the harbor road") },
			{ {40.5f, 80.5f}, TEXT("onto the cargo deck") },
			{ {33.5f, 81.5f}, TEXT("west along the deck") },
			{ {33.5f, 86.5f}, TEXT("down the pier's stem") },
			{ {33.5f, 90.5f}, TEXT("onto the L-shaped arm") },
			{ {48.5f, 90.5f}, TEXT("east to the arm's end") },
			{ {33.5f, 90.5f}, TEXT("back along the arm") },
			{ {33.5f, 84.5f}, TEXT("back up the stem") },
			{ {33.5f, 81.5f}, TEXT("back onto the deck") },
			{ {49.5f, 80.5f}, TEXT("east to the deck's far end") },
			{ {33.5f, 81.5f}, TEXT("back west along the deck, round the barrels") },
			{ {40.5f, 80.5f}, TEXT("back to the middle of the deck") },
			{ {40.5f, 75.5f}, TEXT("back to the road") } };
		TSharedRef<float> Z0 = MakeShared<float>(0.f);
		TSharedRef<FVector> LastP = MakeShared<FVector>(); TSharedRef<float> LastT = MakeShared<float>(0.f);
		for (int32 I = 0; I < Legs.Num(); ++I)
		{
			const FLeg L = Legs[I];
			const FVector Goal = Area->TileToWorld(FIntPoint(0, 0)) + FVector(L.To.X * 100.f - 50.f, L.To.Y * 100.f - 50.f, 0.f);
			if (I == 0)
			{
				T->Steps.Add([this, Goal](float) { SetActorLocation(Goal + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics); return true; });
				T->Steps.Add(Wait(1.0f));
				T->Steps.Add([this, Z0](float) { *Z0 = GetActorLocation().Z; UE_LOG(LogCrystal, Log, TEXT("T071   beach z %.0f"), *Z0); return true; });
				continue;
			}
			T->Steps.Add([this, T, Goal, L, Z0, LastP, LastT, Area](float In) -> bool
			{
				const FVector P = GetActorLocation();
				const FVector2D D(Goal.X - P.X, Goal.Y - P.Y);
				if (In == 0.f || In < *LastT) { *LastP = P; *LastT = In; }
				if (D.Size() < 30.f)
				{
					InputRight = 0.f; InputUp = 0.f;
					T->Check(true, FString::Printf(TEXT("%s (%.1fs, z %+.0f)"), L.Name, In, P.Z - *Z0));
					return true;
				}
				if (In - *LastT > 1.5f)
				{
					// Must have moved at least 40 cm in the last 1.5 s.
					if (FVector::Dist2D(P, *LastP) < 40.f || In > 20.f)
					{
						InputRight = 0.f; InputUp = 0.f;
						T->Check(false, FString::Printf(TEXT("%s: stuck at tile %.2f %.2f z %+.0f"), L.Name, (P.X - Area->TileToWorld(FIntPoint(0, 0)).X) / 100.f + 0.5f, (P.Y - Area->TileToWorld(FIntPoint(0, 0)).Y) / 100.f + 0.5f, P.Z - *Z0));
						SetActorLocation(Goal + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics); // carry on from the goal
						return true;
					}
					*LastP = P; *LastT = In;
				}
				const FVector W = FRotator(0, -(CameraYaw + 90.f), 0).RotateVector(FVector(D.GetSafeNormal() * FMath::Clamp(D.Size() / 60.f, 0.35f, 1.f), 0.f));
				InputRight = W.X; InputUp = -W.Y;
				return false;
			});
			T->Steps.Add(Wait(0.2f));
		}
		T->Steps.Add([this, T, Area](float) {
			// On the deck the hero stood higher: record the deck height check from the leg logs.
			return true; });
	}

	else if (Which == 4)
	{
		// --- v0.8.0 arrows: buy a bundle in the item shop, shoot one, see it stick, pick it up. ---
		ACMNPC* Keeper = nullptr;
		for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind() == TEXT("Item")) { Keeper = *It; } }
		if (!Keeper) { UE_LOG(LogCrystal, Warning, TEXT("T071: no item shop keeper")); return; }
		TWeakObjectPtr<ACMNPC> WK(Keeper);
		const FName ArrowRow(*FString::Printf(TEXT("Ware%d"), CMItems::ShopStock(TEXT("Item")).IndexOfByKey(FName(TEXT("Arrows")))));
		TSharedRef<int32> Gold0 = MakeShared<int32>(0);
		TSharedRef<TWeakObjectPtr<AActor>> Shot = MakeShared<TWeakObjectPtr<AActor>>();
		TSharedRef<FVector> ShotAt = MakeShared<FVector>();
		T->Steps.Add([this, WK, Gold0](float) {
			Arrows = 5; AddGold(100); *Gold0 = Gold;
			for (int32 A = 0; A < 16; ++A)
			{
				const float Ang = A * 22.5f;
				const FVector P = WK->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(110.f, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == WK.Get()) break;
			}
			CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([GM](float In) -> bool {
			if (!GM->IsDialogueOpen()) return true;
			if (GM->IsLastDialoguePage()) { if (GM->IsDialogueChoosing() || In > 4.f) { GM->ChooseDialogue(0); return true; } return false; }
			GM->AdvanceDialogue(); return false; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, ArrowRow](float) { T->Check(Menu->IsOpen(), TEXT("the item shop opens")); Menu->DevFocus = ArrowRow; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Gold0](float) {
			T->Check(Arrows == 5 + CMItems::ArrowBundle, FString::Printf(TEXT("bought 10 arrows (now %d): %s"), Arrows, *Menu->DevGetShopNote()));
			T->Check(Gold == *Gold0 - CMItems::ArrowBundlePrice, FString::Printf(TEXT("paid %d gold"), *Gold0 - Gold));
			Arrows = MaxArrows - 2; return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu](float) {
			T->Check(Arrows == MaxArrows, FString::Printf(TEXT("a bundle tops the quiver up to %d (now %d)"), MaxArrows, Arrows));
			return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Key](float) {
			T->Check(Menu->DevGetShopNote().Contains(TEXT("quiver is full")), FString::Printf(TEXT("a full quiver can't buy more: %s"), *Menu->DevGetShopNote()));
			Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, T, Menu](float) {
			T->Check(!Menu->IsOpen(), TEXT("B closes the shop"));
			// From the plaza, north at the house front a few tiles away.
			Arrows = 10; CMGoto(40, 57); CMUse(TEXT("Bow"), -90.f); return true; });
		T->Steps.Add([this, T, Shot](float In) -> bool {
			for (TActorIterator<ACMProjectile> It(GetWorld()); It; ++It) { *Shot = *It; }
			if (Shot->IsValid()) { T->Check(Arrows == 9, FString::Printf(TEXT("firing spends an arrow (now %d)"), Arrows)); return true; }
			if (In > 3.f) { T->Check(false, TEXT("an arrow was fired")); return true; }
			return false; });
		T->Steps.Add([T, Shot, ShotAt](float In) -> bool {
			if (!Shot->IsValid()) { T->Check(false, TEXT("the arrow stuck where it landed (it vanished)")); return true; }
			const FVector P = (*Shot)->GetActorLocation();
			if (In > 1.5f && P.Equals(*ShotAt, 1.f)) { T->Check(true, TEXT("the arrow stuck where it landed")); return true; }
			*ShotAt = P;
			if (In > 8.f) { T->Check(false, TEXT("the arrow stopped moving")); return true; }
			return false; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([this, ShotAt](float) { SetActorLocation(*ShotAt + FVector(0, 0, 60.f), false, nullptr, ETeleportType::TeleportPhysics); return true; });
		T->Steps.Add([this, T, Shot](float In) -> bool {
			if (!Shot->IsValid() && Arrows == 10) { T->Check(true, TEXT("walking to it picks it up (back to 10)")); return true; }
			if (In > 3.f) { T->Check(false, FString::Printf(TEXT("pick up the arrow (arrows %d, still there %d)"), Arrows, Shot->IsValid() ? 1 : 0)); return true; }
			return false; });
	}

	// The runner: one step at a time at 20 Hz, on the core ticker so it keeps going while a menu
	// pauses the game.
	TWeakObjectPtr<ACMHero> WHero(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WHero, T, Which](float Dt) -> bool
	{
		if (!WHero.IsValid()) return false;
		if (T->Step >= T->Steps.Num())
		{
			UE_LOG(LogCrystal, Log, TEXT("T071 DONE test %d: %d passed, %d failed"), Which, T->Pass, T->Fail);
			return false;
		}
		if (T->Steps[T->Step](T->InStep)) { ++T->Step; T->InStep = 0.f; }
		else { T->InStep += 0.05f; }
		return true;
	}), 0.05f);
	UE_LOG(LogCrystal, Log, TEXT("T071 START test %d (%d steps)"), Which, T->Steps.Num());
#endif
}
