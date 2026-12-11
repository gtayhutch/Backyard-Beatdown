#include "BackyardMatch.h"
#include "BackyardCatalog.h"

#include "BackyardFighter.h"
#include "BackyardPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

ABackyardGameState::ABackyardGameState()
{
    SetNetUpdateFrequency(20);
}

void ABackyardGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ABackyardGameState, Round);
}

ABackyardFighter* ABackyardGameState::FindFighter(int32 Slot) const
{
    for (TActorIterator<ABackyardFighter> Fighter(GetWorld()); Fighter; ++Fighter)
    {
        if (Fighter->GetSlot() == Slot)
        {
            return *Fighter;
        }
    }
    return nullptr;
}

void ABackyardGameState::UpdateRound(EBackyardPhase Phase, double Duration, int32 Winner)
{
    Round.Phase = Phase;
    Round.EndsAt = GetServerWorldTimeSeconds() + Duration;
    Round.Winner = Winner;
    if (Phase == EBackyardPhase::Countdown)
    {
        ++Round.Number;
    }
    UE_LOG(LogTemp, Display, TEXT("Backyard Round=%d Phase=%d Winner=%d"),
        Round.Number, static_cast<int32>(Phase), Winner);
    ForceNetUpdate();
}

ABackyardGameMode::ABackyardGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = ABackyardFighter::StaticClass();
    PlayerControllerClass = ABackyardPlayerController::StaticClass();
    GameStateClass = ABackyardGameState::StaticClass();
    HUDClass = ABackyardHUD::StaticClass();
}

ABackyardPracticeOpponent::ABackyardPracticeOpponent()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ABackyardPracticeOpponent::SetBehavior(EBackyardPracticeBehavior NewBehavior)
{
    Behavior = NewBehavior;
    CurrentRound = 0;
    ReleaseGuardAt = 0;
    ReleaseCrouchAt = 0;
    if (ABackyardFighter* Fighter = Cast<ABackyardFighter>(GetPawn()))
    {
        Fighter->GuardUp();
        Fighter->SprintUp();
        Fighter->CrouchUp();
    }
}

void ABackyardPracticeOpponent::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    ABackyardFighter* Fighter = Cast<ABackyardFighter>(GetPawn());
    if (!Match || !Fighter || !Match->IsFightActive())
    {
        return;
    }
    if (Behavior != EBackyardPracticeBehavior::Sparring)
    {
        Fighter->SprintUp();
        Fighter->CrouchUp();
        if (Behavior == EBackyardPracticeBehavior::Guarding && !Fighter->IsGuardHeld())
        {
            Fighter->GuardDown();
        }
        return;
    }
    const ABackyardFighter* Opponent = Fighter->GetOpponent();
    if (!Opponent)
    {
        return;
    }

    const double Now = Match->GetServerWorldTimeSeconds();
    if (CurrentRound != Match->GetRound().Number)
    {
        CurrentRound = Match->GetRound().Number;
        NextMove = 0;
        NextMoveAt = Now + 0.65;
        ReleaseGuardAt = 0;
        ReleaseCrouchAt = 0;
        Fighter->SprintUp();
        Fighter->CrouchUp();
    }
    if (ReleaseGuardAt > 0 && Now >= ReleaseGuardAt)
    {
        Fighter->GuardUp();
        ReleaseGuardAt = 0;
    }
    if (ReleaseCrouchAt > 0 && Now >= ReleaseCrouchAt)
    {
        Fighter->CrouchUp();
        ReleaseCrouchAt = 0;
    }
    if (Fighter->GetAction().Action != EBackyardAction::Idle)
    {
        Fighter->SprintUp();
        return;
    }

    const FVector TowardOpponent = Opponent->GetActorLocation() - Fighter->GetActorLocation();
    const FVector Direction = TowardOpponent.GetSafeNormal2D();
    const float DistSq = TowardOpponent.SizeSquared2D();
    if (DistSq > FMath::Square(260.0f))
    {
        Fighter->CrouchUp();
        Fighter->SprintDown();
        Fighter->AddMovementInput(Direction, 1.0f);
        return;
    }

    Fighter->SprintUp();
    if (DistSq > FMath::Square(120.0f))
    {
        const FVector Right = Fighter->GetActorRightVector();
        const FVector WeaveDir = (Direction + Right * FMath::Sin(Now * 1.4f) * 0.55f).GetSafeNormal2D();
        Fighter->AddMovementInput(WeaveDir, 0.78f);
        return;
    }
    if (ReleaseGuardAt <= 0 && ReleaseCrouchAt <= 0 && FMath::Abs(FMath::Sin(Now * 1.1f)) > 0.65f)
    {
        Fighter->AddMovementInput(Fighter->GetActorRightVector(), FMath::Sin(Now * 1.1f) > 0.0f ? 0.55f : -0.55f);
    }
    if (Now < NextMoveAt || FVector::DotProduct(Fighter->GetActorForwardVector(), Direction) < 0.8f)
    {
        return;
    }

    switch (NextMove)
    {
        case 0: Fighter->LightStrike(); break;
        case 1:
            Fighter->GuardDown();
            ReleaseGuardAt = Now + 0.65;
            break;
        case 2: Fighter->DodgeDirection(EBackyardDodgeDirection::Left); break;
        case 3: Fighter->HeavyStrike(); break;
        case 4:
            Fighter->CrouchDown();
            ReleaseCrouchAt = Now + 0.60;
            break;
        case 5: Fighter->DodgeDirection(EBackyardDodgeDirection::Right); break;
        case 6: Fighter->Kick(); break;
        case 7: Fighter->DodgeDirection(EBackyardDodgeDirection::Back); break;
    }
    NextMove = (NextMove + 1) % 8;
    NextMoveAt = Now + 1.25;
}

FTransform ABackyardGameMode::StartingTransform(int32 Slot) const
{
    return FTransform(FRotator(0, Slot == 0 ? 0 : 180, 0),
        FVector(Slot == 0 ? -135 : 135, 0, 97));
}

void ABackyardGameMode::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (ErrorMessage.IsEmpty() && Players[0].IsValid() && Players[1].IsValid())
    {
        ErrorMessage = TEXT("This match already has two players.");
    }
}

void ABackyardGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    const int32 Slot = Players[0].IsValid() ? 1 : 0;
    if (Players[Slot].IsValid())
    {
        if (GameSession)
        {
            GameSession->KickPlayer(NewPlayer, FText::FromString(TEXT("This match already has two players.")));
        }
        return;
    }
    Players[Slot] = NewPlayer;

    if (!NewPlayer->GetPawn())
    {
        RestartPlayerAtTransform(NewPlayer, StartingTransform(Slot));
    }
    if (ABackyardFighter* Fighter = Cast<ABackyardFighter>(NewPlayer->GetPawn()))
    {
        Fighter->SetFighterIndex(Slot);
        Fighter->ResetForRound(StartingTransform(Slot), Slot);
    }
    if (Slot == 0 && IsSoloPracticeRequested())
    {
        const int32 Selected = UGameplayStatics::GetIntOption(OptionsString, TEXT("Fighter"), 0);
        const int32 Partner = UGameplayStatics::GetIntOption(OptionsString, TEXT("Partner"), 1);
        StartSoloPractice(NewPlayer, Selected, Partner);
    }
}

bool ABackyardGameMode::IsSoloPracticeRequested() const
{
    return GetNetMode() == NM_Standalone && UGameplayStatics::HasOption(OptionsString, TEXT("Practice"));
}

bool ABackyardGameMode::ConfirmFighter(APlayerController* Player, int32 FighterIndex)
{
    const ABackyardGameState* Match = GetGameState<ABackyardGameState>();
    if (!Player || FighterIndex < 0 || FighterIndex >= BackyardCatalog::FighterCount ||
        GetNetMode() == NM_Standalone || !Match || Match->GetPhase() != EBackyardPhase::Waiting)
    {
        return false;
    }
    const int32 Slot = Players[0].Get() == Player ? 0 : 1;
    ABackyardFighter* Fighter = Cast<ABackyardFighter>(Player->GetPawn());
    if (Players[Slot].Get() != Player || bReady[Slot] || !Fighter)
    {
        return false;
    }
    Fighter->SetFighterIndex(FighterIndex);
    bReady[Slot] = true;
    UE_LOG(LogTemp, Display, TEXT("Backyard fighter confirmed Slot=%d Fighter=%d"), Slot, FighterIndex);
    PrepareRound();
    return true;
}

bool ABackyardGameMode::StartSoloPractice(APlayerController* Player, int32 FighterIndex, int32 PartnerIndex)
{
    ABackyardGameState* Match = GetGameState<ABackyardGameState>();
    ABackyardFighter* Fighter = Player ? Cast<ABackyardFighter>(Player->GetPawn()) : nullptr;
    if (!Player || !Match || GetNetMode() != NM_Standalone || Players[0].Get() != Player ||
        !Fighter || Players[1].IsValid() || FighterIndex < 0 || FighterIndex >= BackyardCatalog::FighterCount ||
        PartnerIndex < 0 || PartnerIndex >= BackyardCatalog::FighterCount)
    {
        return false;
    }

    ABackyardPracticeOpponent* Partner = GetWorld()->SpawnActor<ABackyardPracticeOpponent>();
    if (!Partner)
    {
        return false;
    }
    RestartPlayerAtTransform(Partner, StartingTransform(1));
    ABackyardFighter* PartnerFighter = Cast<ABackyardFighter>(Partner->GetPawn());
    if (!PartnerFighter)
    {
        Partner->Destroy();
        return false;
    }
    Players[1] = Partner;
    Fighter->SetFighterIndex(FighterIndex);
    PartnerFighter->SetFighterIndex(PartnerIndex);
    bReady[0] = true;
    bReady[1] = true;
    Match->bSoloPractice = true;
    UE_LOG(LogTemp, Display, TEXT("Backyard solo fighters Player=%d CPU=%d Arena=%s"),
        FighterIndex, PartnerIndex, *GetWorld()->GetMapName());
    PrepareRound();
    return true;
}

void ABackyardGameMode::Logout(AController* Exiting)
{
    Super::Logout(Exiting);
    int32 ExitingSlot = INDEX_NONE;
    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        if (Players[Slot].Get() == Exiting)
        {
            ExitingSlot = Slot;
            break;
        }
    }
    if (ExitingSlot == INDEX_NONE)
    {
        return;
    }
    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        if (Slot == ExitingSlot)
        {
            Players[Slot].Reset();
            bReady[Slot] = false;
        }
        else if (Players[Slot].IsValid())
        {
            if (ABackyardFighter* Fighter = Cast<ABackyardFighter>(Players[Slot]->GetPawn()))
            {
                Fighter->ResetForRound(StartingTransform(Slot), Slot);
            }
        }
    }
    if (ABackyardGameState* Match = GetGameState<ABackyardGameState>())
    {
        Match->UpdateRound(EBackyardPhase::Waiting);
    }
}

void ABackyardGameMode::PrepareRound()
{
    if (!bReady[0] || !bReady[1] || !Players[0].IsValid() || !Players[1].IsValid())
    {
        return;
    }
    for (int32 Slot = 0; Slot < 2; ++Slot)
    {
        if (ABackyardFighter* Fighter = Cast<ABackyardFighter>(Players[Slot]->GetPawn()))
        {
            Fighter->ResetForRound(StartingTransform(Slot), Slot);
        }
        else
        {
            return;
        }
    }
    if (ABackyardGameState* Match = GetGameState<ABackyardGameState>())
    {
        Match->UpdateRound(EBackyardPhase::Countdown, 3.0);
    }
}

void ABackyardGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ABackyardGameState* Match = GetGameState<ABackyardGameState>();
    if (!Match || Match->GetServerWorldTimeSeconds() < Match->GetRound().EndsAt)
    {
        return;
    }
    switch (Match->GetPhase())
    {
        case EBackyardPhase::Countdown:
            Match->UpdateRound(EBackyardPhase::Fight, 60.0);
            break;
        case EBackyardPhase::Fight:
        {
            const ABackyardFighter* First = Match->FindFighter(0);
            const ABackyardFighter* Second = Match->FindFighter(1);
            const int32 FirstHP = First ? First->GetHealth() : 0;
            const int32 SecondHP = Second ? Second->GetHealth() : 0;
            FinishRound(FirstHP == SecondHP ? INDEX_NONE : (FirstHP > SecondHP ? 0 : 1));
            break;
        }
        case EBackyardPhase::Result:
            PrepareRound();
            break;
        case EBackyardPhase::Waiting:
            break;
    }
}

void ABackyardGameMode::FinishRound(int32 Winner)
{
    ABackyardGameState* Match = GetGameState<ABackyardGameState>();
    if (Match && Match->GetPhase() == EBackyardPhase::Fight)
    {
        Match->UpdateRound(EBackyardPhase::Result, 4.0, Winner);
    }
}
