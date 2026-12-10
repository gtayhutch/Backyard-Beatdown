using UnrealBuildTool;

public class BackyardBeatdown : ModuleRules
{
    public BackyardBeatdown(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "AIModule", "Core", "CoreUObject", "DeveloperSettings", "Engine", "EngineSettings", "EnhancedInput", "InputCore",
            "Networking", "Slate", "SlateCore"
        });
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }
    }
}
