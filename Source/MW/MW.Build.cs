// 저작권은 Epic Games, Inc.에 있으며, 모든 권리를 보유합니다.

using UnrealBuildTool;

// MW 게임 모듈을 컴파일할 때 필요한 헤더 경로와 다른 모듈을 정합니다.
public class MW : ModuleRules
{
	public MW(ReadOnlyTargetRules Target) : base(Target)
	{
		// 자주 쓰는 헤더를 미리 처리해 두는 공통 헤더 사용 방식을 정합니다.
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		// Data/..., System/...처럼 모듈 폴더를 기준으로 헤더를 포함할 수 있게 합니다.
		PublicIncludePaths.Add(ModuleDirectory);
		// 공개 헤더에서 필요한 기본 엔진 기능, 향상된 입력 처리, 게임플레이 태그 모듈을 연결합니다.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayTags",
			"UMG", "SlateCore"
		});

		// 이 모듈 내부에서만 사용할 추가 모듈을 등록하는 자리입니다.
		// 첫 공개 전후 프레임을 파일로 저장하는 검증용 의존성은 에디터 빌드에만 필요하다.
		if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] { "MovieSceneCapture", "ImageCore" });

		PrivateDependencyModuleNames.AddRange(new string[] 
		{
            "Slate", 
			"SlateCore",
			"AssetRegistry", "Renderer", "RenderCore", "RHI", "ApplicationCore",
			"DeveloperSettings",
			"LevelSequence", "MovieScene",
			"NetCore", // 차량 스냅샷의 위치·속도 압축 직렬화
            "EngineSettings",
            "MWConnection", "Niagara", "Chaos", "GeometryCore"
        });
		
		// 온라인 서비스 구현은 MWConnection 내부에 둡니다.
	}
}
