using UnrealBuildTool;

public class CrystalMemoriaEditorTarget : TargetRules
{
	public CrystalMemoriaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("CrystalMemoria");
	}
}
