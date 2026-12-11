#include "FighterInputBridge.h"

#include "../SimCore/Types/SimTypes.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

bool UFighterInputBridge::Install(APlayerController& Controller)
{
    if (InputController == &Controller)
    {
        return true;
    }
    UEnhancedInputLocalPlayerSubsystem* Subsystem =
        ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller.GetLocalPlayer());
    if (!Subsystem || !Cast<UEnhancedPlayerInput>(Controller.PlayerInput))
    {
        return false;
    }

    const FKey Keyboard[FighterCount][ActionsPerFighter] = {
        {EKeys::W, EKeys::S, EKeys::A, EKeys::D, EKeys::U, EKeys::I, EKeys::J, EKeys::K},
        {EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadOne, EKeys::NumPadTwo}};
    const FKey Pad[ActionsPerFighter] = {
        EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right,
        EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right};
    const TCHAR* Names[ActionsPerFighter] = {
        TEXT("IA_MoveUp"), TEXT("IA_MoveDown"), TEXT("IA_MoveLeft"), TEXT("IA_MoveRight"),
        TEXT("IA_LP_1"), TEXT("IA_RP_2"), TEXT("IA_LK_3"), TEXT("IA_RK_4")};

    if (InputController)
    {
        return false;
    }
    ValueBindings = NewObject<UEnhancedInputComponent>(&Controller);
    ValueBindings->RegisterComponent();
    Controller.PushInputComponent(ValueBindings);
    FModifyContextOptions Options;
    Options.bForceImmediately = true;
    for (int32 Fighter = 0; Fighter < FighterCount; ++Fighter)
    {
        const FName ContextName(Fighter == 0 ? TEXT("IMC_P1_Keyboard") : TEXT("IMC_P2_Keyboard"));
        UInputMappingContext* Context = NewObject<UInputMappingContext>(this, ContextName);
        Contexts.Add(Context);
        for (int32 Index = 0; Index < ActionsPerFighter; ++Index)
        {
            const FString ObjectName = FString::Printf(TEXT("%s_P%d"), Names[Index], Fighter + 1);
            UInputAction* Action = NewObject<UInputAction>(Context, FName(*ObjectName));
            Action->ValueType = EInputActionValueType::Boolean;
            Actions.Add(Action);
            ValueBindings->BindActionValue(Action);
            Context->MapKey(Action, Keyboard[Fighter][Index]);
            if (Fighter == 1)
            {
                Context->MapKey(Action, Pad[Index]);
            }
        }
        Subsystem->AddMappingContext(Context, 0, Options);
    }
    InputController = &Controller;
    return true;
}

FFrameInputPair UFighterInputBridge::ReadInput() const
{
    FFrameInputPair Inputs{};
    Inputs.bScreenRelative = true;
    if (ValueBindings)
    {
        for (int32 Fighter = 0; Fighter < FighterCount; ++Fighter)
        {
            for (int32 Action = 0; Action < ActionsPerFighter; ++Action)
            {
                if (ValueBindings->GetBoundActionValue(GetAction(Fighter, Action)).Get<bool>())
                {
                    Inputs.PlayerInput[Fighter] |= static_cast<uint16>(1u << Action);
                }
            }
        }
    }
    return Inputs;
}

const UInputAction* UFighterInputBridge::GetAction(int32 FighterIndex, int32 ActionIndex) const
{
    if (FighterIndex < 0 || FighterIndex >= FighterCount || ActionIndex < 0 || ActionIndex >= ActionsPerFighter)
    {
        return nullptr;
    }
    const int32 Index = FighterIndex * ActionsPerFighter + ActionIndex;
    return Actions.IsValidIndex(Index) ? Actions[Index].Get() : nullptr;
}

void UFighterInputBridge::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (IsValid(InputController))
    {
        if (IsValid(ValueBindings))
        {
            InputController->PopInputComponent(ValueBindings);
        }
        if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
            ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(InputController->GetLocalPlayer()))
        {
            for (UInputMappingContext* Context : Contexts)
            {
                if (IsValid(Context))
                {
                    Subsystem->RemoveMappingContext(Context);
                }
            }
        }
    }
    if (IsValid(ValueBindings))
    {
        ValueBindings->DestroyComponent();
    }
    InputController = nullptr;
    ValueBindings = nullptr;
    Contexts.Reset();
    Actions.Reset();
    Super::EndPlay(EndPlayReason);
}
