using UnrealBuildTool;

public class CrystalMemoria : ModuleRules
{
	public CrystalMemoria(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"ProceduralMeshComponent", "AIModule", "RenderCore", "RHI", "EngineSettings", "MediaAssets", "HTTP", "Json", "Slate", "SlateCore", "ApplicationCore", "ImageCore"
		});
	}
}
