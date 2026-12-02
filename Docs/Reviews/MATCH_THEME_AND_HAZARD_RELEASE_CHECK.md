# 경기 테마 사운드·배경과 기믹 출시 점검

2026-12-02 · Git 기준 `origin/main@612fc95878cfcfb7edd35c6042912de265978497` · UVCS `cs:107` · `fix/match-theme-presentation`.

## 수정 위치

| 위치 | 변경 |
| --- | --- |
| [월드 음악 선택](../../Plugins/MWUCMFrontend/Source/MWUCMFrontend/Private/MWUCMWorldMusic.cpp) | 첫 트랙 선택인 `PreparingConstruction`에서 방의 테마 ID로 곡을 선택한다. 선택·배치에는 차량이 없으므로 로컬 컨트롤러까지만 기다린다. 출발 대기·주행·결과·다음 라운드에서 같은 테마를 요청하면 기존 게임 인스턴스 재생 서비스가 곡을 이어 간다. |
| [배포 설정](../../Config/DefaultGame.ini) | 세 경기 테마곡은 월드 음악 설정의 소프트 경로로만 참조된다. 각 음원의 패키지 참조자가 레지스트리에 0건임을 확인하고 기존 `DirectoriesToAlwaysCook`에 테마 폴더를 추가했다. |

음원 선택은 기존 `ThemeTracks` 설정이 소유한다. 하늘과 바닥 재질, 환경 배치는 각 `DA_Environment_*`가 소유한다. 세 테마의 하늘·바닥과 기존 반복 재생 음원이 에디터에서 모두 열렸다. 테마별 환경 구성 수는 설원 5개, 장난감 4개, 열대 2개다. 일반 목록에 숨겨진 `DriveDefault`는 세 테마가 공유하는 기반 맵이다. [에셋 레지스트리 결과](../../Saved/MWFinalAudit/audit.json)

선택판 가림 수정은 별도 브랜치 `fix/track-selection-occlusion@39b47b3`에 있다. 플레이어의 선택 카메라 앞 장식만 일시적으로 숨기고 배치 전환 때 복구하는 변경이다. 이번 음악 변경은 해당 브랜치 없이도 동작한다. [가림 검증 기록](../../Saved/TrackSelectionOcclusion/clearance-masks.jsonl)

## 수정 전 cs:107에서 발견한 기믹 누락

| 대상 | cs:107에서 확인한 실행 연결과 남은 검증 |
| --- | --- |
| `WoodBridge_Sponge`, `WoodBridge_Split` | 둘 다 일반 추첨 활성이다. 프로펠러 렌더러는 각 3개지만 모션과 트리거가 0개다. 충돌 형상 8개에도 움직이는 부품 연결이 없다. `Sponge`에서 주행이 막힌 이력이 있다. 회전 축·속도와 통과에 필요한 발판 동작을 함께 검증해야 한다. |
| `WoodBridge_SeeSaw`, `WoodBridge_BeepBlock` | 일반 추첨 활성이다. 시소는 축·발판 충돌·탑승 연동이 비어 있고, BeepBlock은 문과 켜짐·꺼짐 외형이 있지만 단계 전환과 효과음 참조가 없다. `DropBlock`은 별개 트랙이며 현재 추첨 비활성이다. |
| 롤러·리프트·열차·교통·부스트 | 카탈로그에 모션 또는 주행 트리거가 있다. 열차는 경고음을 연결한다. 이번 테마 시험은 코스 생성과 Racing 진입까지 확인했으며, 개별 기믹의 통과·피격·음량은 통과 판정을 내리지 않았다. |
| 독립 위협요소 | 시각 BP 10개, 효과음 10개, Niagara 5개를 찾았다. 일반 경기에는 위협요소 후보 및 선택 요청, 설치 가능 슬롯, 확정과 복제, 주행 발동이 비어 있다. `FMWTrackOffer`는 트랙 클래스만 복제하며 서버는 트랙 배치 완료 후 `PreparingRace`로 간다. 에셋을 실제 발동에 연결하고 3인에서 플레이하기 전에는 출시 확인을 할 수 없다. |

[트랙·위협요소 전수 목록](../../Saved/TrackGimmickAudit/catalog.json) · [소리와 Niagara 목록](../../Saved/MWFinalAudit/audit.json) · [카탈로그](../../Source/MW/Data/MWTrackDefinitionData.h) · [모션 및 트리거](../../Source/MW/Gameplay/Track/MWTrackRuntimeComponent.cpp) · [경기 전환](../../Source/MW/System/GameMode/MWGameplayGameMode.cpp) · [위협요소 배치 명세](../Shared/MakeWay_기획최종안.md)

이 표는 테마 음악을 검사했을 때의 기준선이다. 이후 스펀지·분할 다리, 시소·경고 발판을 복구해 서버와 두 클라이언트에서 측정했다. 최종 선택 규칙은 독립 위협요소를 제외하고 도로 여섯 개를 제시한다. 후속 검증의 범위와 한계는 [일반 경기 인계](RACE_FINAL_FOLLOWUP_VERIFICATION.md)와 [선택판 원본 대조](TRACK_SELECTION_BOARD_REFERENCE.md)에 기록했다.

## 검증

- UE 5.8 Editor Win64 Development 빌드 성공. 건설·커서·아이템·차량·경기·HUD 수명 자동화 35/35 통과. 기존 `UMovieScene::GetBindings` C4996 경고는 빌드 로그에 남아 있다. [빌드](../../Saved/MWFinalAudit/editor-build.log) · [자동화](../../Saved/MWFinalAudit/automation.log)
- 사운드를 켠 리슨 서버 3인 PIE를 테마별로 실행했다. Cua Driver로 실행하고 현장 창을 캡처했다. 로비 준비·차량 선택·트랙 선택과 배치는 테스트 스크립트가 기존 요청 경로로 진행했다. 장난감·열대는 실행 인수로 앞 순서 테마만 숨겨 로컬 PIE 기본 대상이 되도록 했다.
- 테마마다 경기 환경 생성 3회와 로비곡·테마곡 각각 3회 시작이 기록됐다. 세 창 모두 `PreparingConstruction`에서 Pawn 없이 해당 환경이 표시되고 테마곡이 시작됐다. `TrackPlacement`, `PreparingRace`, `Countdown`, `Racing` 동안 동일한 음악 컴포넌트 3개가 재생 중이었고 곡 재시작은 기록되지 않았다. 이는 엔진 이벤트와 컴포넌트 상태를 확인한 결과다. 개별 장치 청취 품질, 완주 이후와 패키지 산출물은 별도 검증 범위다.

| 테마 | 선택 화면 | Racing | 로그 |
| --- | --- | --- | --- |
| 설원 | [호스트](../../Saved/MWFinalAudit/Snow/select-host.png) · [클라 1](../../Saved/MWFinalAudit/Snow/select-client1.png) · [클라 2](../../Saved/MWFinalAudit/Snow/select-client2.png) | [호스트](../../Saved/MWFinalAudit/Snow/race-host.png) · [클라 1](../../Saved/MWFinalAudit/Snow/race-client1.png) · [클라 2](../../Saved/MWFinalAudit/Snow/race-client2.png) | [실행](../../Saved/MWFinalAudit/Snow-pie.log) · [시점](../../Saved/MWFinalAudit/Snow/events.jsonl) |
| 장난감 | [호스트](../../Saved/MWFinalAudit/Toybox/select-host.png) · [클라 1](../../Saved/MWFinalAudit/Toybox/select-client1.png) · [클라 2](../../Saved/MWFinalAudit/Toybox/select-client2.png) | [호스트](../../Saved/MWFinalAudit/Toybox/race-host.png) · [클라 1](../../Saved/MWFinalAudit/Toybox/race-client1.png) · [클라 2](../../Saved/MWFinalAudit/Toybox/race-client2.png) | [실행](../../Saved/MWFinalAudit/Toybox-pie.log) · [시점](../../Saved/MWFinalAudit/Toybox/events.jsonl) |
| 열대 | [호스트](../../Saved/MWFinalAudit/Tropic/select-host.png) · [클라 1](../../Saved/MWFinalAudit/Tropic/select-client1.png) · [클라 2](../../Saved/MWFinalAudit/Tropic/select-client2.png) | [호스트](../../Saved/MWFinalAudit/Tropic/race-host.png) · [클라 1](../../Saved/MWFinalAudit/Tropic/race-client1.png) · [클라 2](../../Saved/MWFinalAudit/Tropic/race-client2.png) | [실행](../../Saved/MWFinalAudit/Tropic-pie.log) · [시점](../../Saved/MWFinalAudit/Tropic/events.jsonl) |

종료 시 원격 main은 기준 SHA와 일치했다. UVCS는 `cs:107 - head`이며 제어 에셋 변경 목록은 비어 있다.
