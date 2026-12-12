using UnrealBuildTool;

public class CrystalMemoriaTarget : TargetRules
{
	public CrystalMemoriaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("CrystalMemoria");
	}
}
