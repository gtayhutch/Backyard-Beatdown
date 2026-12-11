#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "BackyardMatch.generated.h"

class ABackyardFighter;

UENUM()
enum class EBackyardPhase : uint8
{
    Waiting,
    Countdown,
    Fight,
    Result
};

enum class EBackyardPracticeBehavior : uint8
{
    Sparring,
    Stationary,
    Guarding
};

USTRUCT()
struct FBackyardRound
{
    GENERATED_BODY()

    UPROPERTY()
    EBackyardPhase Phase = EBackyardPhase::Waiting;

    UPROPERTY()
    double EndsAt = 0;

    UPROPERTY()
    int32 Number = 0;

    UPROPERTY()
    int32 Winner = INDEX_NONE;
};

UCLASS()
class ABackyardGameState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ABackyardGameState();
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    EBackyardPhase GetPhase() const { return Round.Phase; }
    const FBackyardRound& GetRound() const { return Round; }
    bool IsSoloPractice() const { return bSoloPractice; }
    bool IsFightActive() const
    {
        return GetPhase() == EBackyardPhase::Fight && GetServerWorldTimeSeconds() < Round.EndsAt;
    }
    ABackyardFighter* FindFighter(int32 Slot) const;
    void UpdateRound(EBackyardPhase Phase, double Duration = 0, int32 Winner = INDEX_NONE);

private:
    friend class ABackyardGameMode;

    UPROPERTY(Replicated)
    FBackyardRound Round;

    bool bSoloPractice = false;
};

UCLASS()
class ABackyardPracticeOpponent : public AAIController
{
    GENERATED_BODY()

public:
    ABackyardPracticeOpponent();
    void Tick(float DeltaSeconds) override;
    EBackyardPracticeBehavior GetBehavior() const { return Behavior; }
    void SetBehavior(EBackyardPracticeBehavior NewBehavior);

private:
    EBackyardPracticeBehavior Behavior = EBackyardPracticeBehavior::Sparring;
    int32 CurrentRound = 0;
    int32 NextMove = 0;
    double NextMoveAt = 0;
    double ReleaseGuardAt = 0;
    double ReleaseCrouchAt = 0;
};

UCLASS()
class ABackyardGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ABackyardGameMode();
    void Tick(float DeltaSeconds) override;
    void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    void PostLogin(APlayerController* NewPlayer) override;
    void Logout(AController* Exiting) override;
    void FinishRound(int32 Winner);
    bool StartSoloPractice(APlayerController* Player, int32 FighterIndex, int32 PartnerIndex);
    bool IsSoloPracticeRequested() const;
    bool ConfirmFighter(APlayerController* Player, int32 FighterIndex);

private:
    FTransform StartingTransform(int32 Slot) const;
    void PrepareRound();

    TWeakObjectPtr<AController> Players[2];
    bool bReady[2] = {};
};
