# 주행 음향과 위치 HUD

## 편집 위치

| 기능 | 적용 경로 |
|---|---|
| 충돌음 | `MWVehicleMovementComponent`의 서버 벽·차량·이동 장애물 충격 처리에서 해당 차주에게 한 번 전달한다. 음원은 `DefaultGame.ini`의 `MWVehicleEngineAudioSettings.CollisionSound`에서 지정한다. 속도 하한·최대 게인 도달 속도·반복 재생 간격은 같은 설정 클래스가 소유한다. 차량이나 도로에 계속 접촉하는 동안 낮은 속도로 미는 동작은 하한에서 걸러진다. |
| 신호음 | `MWTrackRuntimeComponent::UpdateStartSignals`의 기존 빨간불·초록불 표시 전환에 연결한다. 음원은 `MWTrackRuntimeSettings.CountdownSound`와 `GoSound`다. 한 번의 상태 갱신에 여러 행이 함께 켜져도 소리는 한 번 재생한다. |
| 주행 BGM | `MWUCMWorldMusic.RacingMusicVolume`을 0.26에서 0.48로 변경했다. 플레이리스트 또는 테마곡을 사용하는 Racing 단계에 적용한다. 같은 곡의 볼륨만 바뀌면 이어서 재생하며 게인만 조정한다. |
| 내 현재 순위 | `MWRaceHUDWidget`이 현재 라운드의 완주 상태·체크포인트를 읽고 같은 체크포인트 구간에서는 도로 조각 연결 포트에 차량 위치를 투영해 순서를 추정한다. 이 값은 실시간 HUD용 추정치다. 순위 라벨은 기존 WBP 계기판 `Panel_Speed`와 같은 부모 캔버스에 붙고 계기판의 앵커·정렬·폭을 따라간다. |
| 화면 밖 상대 | 기존 `MWRemoteCursorOverlay`와 `WBP_VehiclePlayerMarker_Dev`를 그대로 사용한다. 차주 색의 커서 끝은 화면 밖 차량 방향으로 돌리고, 배지 안에는 차량 선택과 같은 썸네일을 정방향으로 표시한다. 같은 방향에 모인 표식은 크기에 비례해 화면 안쪽으로 띄운다. 여백과 표식 크기는 `RivalIndicatorInset`과 `RivalIndicatorSize`로 조정한다. 화면 안의 기존 차량 이름 높이도 차체 경계 크기에 비례한다. |

기존 UVCS 음원과 HUD 위젯을 사용한다. 배치 좌표는 현재 뷰포트·계기판 위젯·차체 경계에서 얻는다.

## 빠른 확인

설원 경기의 호스트와 클라이언트 두 명이 Racing에 진입했다. 차량을 서로 다른 지점에 놓아 오프스크린 표식의 방향·차량 썸네일과 순위 갱신을 확인했다. 첫 점검에서 계기판과 자식 이미지의 캐시 기하가 세 창에서 모두 0이었다. 순위 라벨을 원래 계기판과 같은 캔버스 슬롯에 연결해 이 경로를 제거했다.

최종 Win64 Development Editor 빌드가 성공했다. Cua Driver 캡처에서 호스트 2위, 클라이언트 1의 3위, 클라이언트 2의 1위가 각 계기판 바로 위에 표시됐다. 클라이언트 2에서 빨간 표식에 호스트 차량, 파란 표식에 클라이언트 1 차량이 보였다. [호스트](../../Saved/RaceFeedbackSmoke/Final/RaceHUD-Host.png) · [클라이언트 1](../../Saved/RaceFeedbackSmoke/Final/RaceHUD-P2.png) · [클라이언트 2](../../Saved/RaceFeedbackSmoke/Final/RaceHUD-P3.png) · [순위·표시 로그](../../Saved/RaceFeedbackSmoke/Final/ranks.json)

충돌음과 출발 신호음에 사용하는 기존 음원 세 개가 PIE에서 로드됐고, 주행 BGM이 시작되는 로그를 세 월드에서 확인했다. 효과음의 체감 음량은 별도로 청취 비교하지 않았다.
