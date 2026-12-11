using UnrealBuildTool;

public class BackyardBeatdown : ModuleRules
{
    public BackyardBeatdown(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "AIModule", "AnimationCore", "AnimGraphRuntime", "Core", "CoreUObject", "DeveloperSettings", "Engine", "EngineSettings", "EnhancedInput", "InputCore",
            "Networking", "Slate", "SlateCore", "UMG"
        });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }
    }
}
