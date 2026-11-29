# 결과 시상과 #27 차량 복귀 통합 검증

2026-11-29 · UE 5.8 · `feature/results-recovery-integration` · 기준 `origin/main@5a4006d`

## 가져온 변경과 복제 계약

- `566d61c`에서 `fix/results-podium-recovery@fbdf9a5`와 Draft #27의 `fix/respawn-recovery@e480a79`를 병합했다. 충돌 파일은 `Source/MW/Gameplay/Vehicle/MWVehiclePawnNetwork.cpp` 한 곳이었다. 모든 창에 필요한 `CheckpointBlinkStartedAt`과 차주 전용 `CheckpointRecoveryEndServerTime`을 각각 복제한다. 종료 시각의 `OnRep_CheckpointRecoveryEndServerTime()`은 `RefreshDrivePermission()`을 호출한다.
- `181baff..28b632f`에서 최종 결과 위젯·차량 표시와 두 Environment 플러그인에 해당하는 일곱 파일의 변경을 가져왔다. 위젯의 실제 복합 충돌로 결승 카메라 가림을 판정하고, 컷신 카메라 투영으로 우승차를 배치한다. 해당 로컬 시야를 가리는 전경 장식의 표시 변환은 카메라를 떠날 때 복원한다. 시상 메달은 WBP의 순위별 시작점·지연·배율을 사용한다.
- 두 Environment 플러그인과 `MWWinnerVehicleShowcase.cpp`는 `28b632f`와 일치한다. `MWMatchResultsWidget.cpp/.h`에서는 현 브랜치의 WBP 카드 높이 바인딩만 추가로 유지한다. `57cc70d`의 거리 탈락·게이트 단체 복귀 구현은 통합하지 않았다. 체크포인트 복귀의 바닥 표시 제거도 유지했다.
- `7cedd52`는 이 브랜치의 조상이다. 집계 열과 정보행은 같은 높이를 소비하며, 현재 WBP의 바탕 높이 비율은 후속 편집값 약 0.18983이다. 이전 명세의 0.23은 해당 커밋 당시의 값이다.

## 재생 자료와 계측 방법

Cua Driver로 새 Editor의 리슨 서버 1창·클라이언트 2창에서 실행했다. 뷰포트는 1280×722와 800×484 두 창이다. 기존 A/B 재구성 파일에서 7라운드의 후보와 포트 요청을 재현하고, 차량을 실제 체크포인트·결승 트리거에 진입시켰다. 설치 확정과 점수·경기 전환은 게임의 기존 서버 경로를 사용했다. 테스트에서 후보를 지정하고 차량을 이동시킨 부분은 조건을 반복하기 위한 절차다.

복귀에는 원격 차주의 실제 주행 카메라를 사용했다. 테스트 입력은 게임 차량의 기존 `SubmitDriveInput`에 각 창에서 같은 가속 요청을 보냈다. 원시 로그는 UTC와 각 창이 참조한 서버 시계를 함께 기록한다. 코스 동일성은 과거 A/B 재현의 저장된 코스와 비교했다. 그 코스에는 원래 클래스가 불명확해 같은 포트의 대표 BP로 재현한 조각이 각각 한 개 있다.

첫 A 복귀 시도에서 코스 밖으로 옮긴 차량이 환경 바닥에 착지했다. 이 표본은 입력 잠금과 점멸 판정에서 제외했다. A 최종 시상은 7라운드에서 4,000 / 3,050 / 2,450점이었다. 역사적 A 재현과 최종 코스 조각 23개의 클래스·포트가 일치했고 위치와 회전 차이는 모두 0이었다. 세 창에서 `View=0`, `TravelScale=1.00`, `SideScale=1.00`, 최종 `WinnerVehicle=1`을 확인했다.

- A 컷신 [호스트](../../Saved/ResultsRecoveryIntegration/A/cutscene-p1.mp4), [클라이언트 1](../../Saved/ResultsRecoveryIntegration/A/cutscene-p2.mp4), [클라이언트 2](../../Saved/ResultsRecoveryIntegration/A/cutscene-p3.mp4)
- [A 원시 시각표와 MP4 인덱스](../../Saved/ResultsRecoveryIntegration/A/recordings.json), [A 코스 동일성](../../Saved/ResultsRecoveryIntegration/A/course-compare.csv), [A 이벤트](../../Saved/ResultsRecoveryIntegration/A/events.jsonl), [A PIE 로그](../../Saved/ResultsRecoveryIntegration/pie.log)

## B 코스와 복귀

원격 차주 P2의 차를 첫 체크포인트 통과 뒤 8,000cm 아래로 옮겼다. 환경 바닥 아래에서 서버의 기존 낙하 검사와 체크포인트 복귀가 실행됐다. 대상 차주는 서버 시계 25.213817초에 잠겼고 종료 예정 시각은 26.013817초였다. 서버는 26.023194초에 허용을 관측했고 차주 창은 그 창의 서버 시계 26.062073초에 실제 입력 0.18을 다시 받았다. 같은 호스트 UTC 기준 차주와 서버의 잠금 관측은 동일한 표본이었고, 잠금에서 해제 관측까지 서버 약 0.811초, 차주 약 0.812초였다. 잠긴 동안 P1·P3의 각 22개 표본 모두에서 가속 입력이 수락됐고, 다른 클라이언트인 P3에는 P2의 잠금 종료 시각이 오지 않았다.

B 최종 시상은 4,200 / 3,150 / 2,450점이었다. 이전 B 재현과 최종 코스 조각 23개의 클래스·포트·위치·회전이 일치했다. 세 창에서 `View=0`, `TravelScale=1.00`, `SideScale=1.00` 및 `WinnerVehicle=1`을 확인했다. 누적 순위 때 숨긴 가까운 장식은 A에서 호스트부터 1·1·2개, B에서 0·2·0개였다. A와 B 모두 컷신에서 결승 체크무늬와 1위 차량이 보였다.

- B 컷신 [호스트](../../Saved/ResultsRecoveryIntegration/B/cutscene-p1.mp4), [클라이언트 1](../../Saved/ResultsRecoveryIntegration/B/cutscene-p2.mp4), [클라이언트 2](../../Saved/ResultsRecoveryIntegration/B/cutscene-p3.mp4)
- [B 원시 시각표와 MP4 인덱스](../../Saved/ResultsRecoveryIntegration/B/recordings.json), [B 코스 동일성](../../Saved/ResultsRecoveryIntegration/B/course-compare.csv), [B 이벤트](../../Saved/ResultsRecoveryIntegration/B/events.jsonl), [B PIE 로그](../../Saved/ResultsRecoveryIntegration/pie-B.log)
- 컷신 접근·우승차·최종 시상 [A 세 창 이미지](../../Saved/ResultsRecoveryIntegration/A/cutscene-three-windows.jpg), [A 동작 앵커](../../Saved/ResultsRecoveryIntegration/A/cutscene-anchors.csv), [B 세 창 이미지](../../Saved/ResultsRecoveryIntegration/B/cutscene-three-windows.jpg), [B 동작 앵커](../../Saved/ResultsRecoveryIntegration/B/cutscene-anchors.csv)

## 다른 두 창에서 보이는 복귀 점멸

첫 B 실행에서는 일반 주행 시점 때문에 두 관측 창에서 차체가 화면 밖에 있었다. 두 창에 복제된 메시 가시성은 로그로 관측했다. B의 첫 체크포인트만 별도로 재실행해 두 관측 창에 고정 카메라를 적용했다. 차주 창은 평소 주행 카메라를 사용했다. 그 결과 세 창 모두 R16에서 파란 257 차량이 보였고, R20에서 이름표만 남은 뒤 R34에서 차체가 다시 보였다. 서버 복귀 관측부터 각각 약 +0.157~0.159초, +0.313~0.315초, +0.814~0.817초다. 잠금부터 입력 허용까지 서버와 차주 모두 약 0.816초였고, 다른 두 차의 각 21개 표본에서 양의 입력이 계속 수락됐다. 이 단독 낙하 재현은 복귀 후 입력 권한을 검증하며 일반 낙사 감지 시간을 재측정하는 절차와 구분한다.

- [세 창의 표시·소등·재표시 캡처](Evidence/ResultsRecoveryIntegration/recovery-three-windows.jpg), [프레임·UTC·MP4 구간](Evidence/ResultsRecoveryIntegration/verified-blink-frames.csv)
- 확인용 MP4 [서버 뷰](../../Saved/ResultsRecoveryIntegration/B-observe/recovery-p1.mp4), [원격 차주](../../Saved/ResultsRecoveryIntegration/B-observe/recovery-p2.mp4), [다른 클라이언트](../../Saved/ResultsRecoveryIntegration/B-observe/recovery-p3.mp4)
- [서버·소유 입력·복제 CSV](../../Saved/ResultsRecoveryIntegration/B-observe/recovery-samples.csv), [원시 프레임과 인코딩 시각 인덱스](../../Saved/ResultsRecoveryIntegration/B-observe/recordings.json), [재현 이벤트](../../Saved/ResultsRecoveryIntegration/B-observe/events.jsonl)
- Git에 들어간 컷신 증거 [A 세 창](Evidence/ResultsRecoveryIntegration/cutscene-A.jpg), [A 앵커](Evidence/ResultsRecoveryIntegration/cutscene-A-anchors.csv), [B 세 창](Evidence/ResultsRecoveryIntegration/cutscene-B.jpg), [B 앵커](Evidence/ResultsRecoveryIntegration/cutscene-B-anchors.csv)

## Ghidra 분석 및 7cedd52 편집 명세와 남은 차이

- 원본의 선두 게이트 도착으로 기다리던 탈락 차량이 돌아오는 규칙은 이번 변경 범위에서 제외했다. 단독 복귀 점멸과 차주 입력만 검증했다. 원본 슬롯·고리·파편과 다른 모양은 바닥 표시를 제거하라는 이전 결정에 따른다.
- 집계 바탕과 배지·점수·이름의 공통 앵커는 코드에 남아 있다. 현재 WBP의 3인·4인 기준 폭은 각각 900·1,190이다. 0/50/120점과 네 가지 고득점에서 1920×1080 기하를 독립 재측정하지 않았다. 기존 `7cedd52`의 실제 3인 표본과 지역 표시 4인 자료는 해당 브랜치의 기존 기록이다. [저점수 검증](RESULTS_LOW_SCORE_VERIFICATION.md)
- 시상 이름판 테두리가 색면보다 앞서 얇게 보이는 기존 현상이 남아 있다. 통합 전 `fbdf9a5` 시상 접근 R278에서도 같은 현상이 보인다. 테두리 두께, 2·3위 월드 차량 크기와 원본 프레임의 픽셀 일치는 이번에 판정하지 않았다. [통합 전 테두리 캡처](../../Saved/ResultsRecoveryIntegration/preintegration-plate-outline.jpg)
- 오디오는 끈 상태에서 찍었다. 원본 승리 음악 시작, Continue 이후 화면, 서든데스·팀전, 컷신에서 월드 이탈 뒤 메모리 추이는 재검증 범위에 포함하지 않았다.

MP4는 렌더 프레임 UTC 간격을 가변 프레임 시각으로 옮겼다. 마지막 정지 화면을 보존하기 위한 한 장만 반복했다. 디코드한 시각을 원시 시각과 비교했다. A 컷신은 창당 277장, 중앙 85.5ms, 최대 604ms 공백이 있었고 B는 창당 409장, 호스트 중앙 40ms, 최대 357ms 공백이 있었다. 점멸 재실행은 창당 142장, 호스트 중앙 38ms와 최대 62ms였다. 원본 60fps와 사건 타이밍이나 애니메이션 픽셀을 일대일로 검증하기에는 표본이 부족하다.

## UVCS

cs:88에서 조회한 결과 UI·트랙 관련 16개 중 15개는 로컬과 해시가 같았다. 여기에는 cs:87 시상 카드와 cs:88 선택판 메시·재질 네 개가 포함된다. 다른 한 개는 `28b632f`에서 편집한 `Content/UI/Results/WBP_MatchResults.uasset`였다. A/B에 사용한 로컬 원본의 숫자 설정을 PIE 환경에서 읽은 뒤 해당 파일 하나만 **cs:89**에 체크인했다. 서버 재다운로드와 검증본 SHA-256은 모두 `773222C9B5F8A97281694836CBEB5DA16D198CB1E3F88319036BC75ED79CEC14`이다.

- [서버·로컬 대조표](../../Saved/ResultsRecoveryIntegration/asset-comparison.csv), [WBP 실행 설정](../../Saved/ResultsRecoveryIntegration/wbp-settings.json), [cs:89 해시](../../Saved/ResultsRecoveryIntegration/uvcs-handoff.csv)

## 최종 빌드 범위

Editor용 조건 재현·녹화 C++를 제거한 뒤 최종 `MWEditor Win64 Development` 빌드를 통과했다. 테스트 중 기존 로컬 미커밋 아이템 코드에서 `GetBindings` C4996 경고가 있었으며 그 파일은 통합 커밋에 포함하지 않았다. [최종 빌드 로그](../../Saved/ResultsRecoveryIntegration/build-final.log)
