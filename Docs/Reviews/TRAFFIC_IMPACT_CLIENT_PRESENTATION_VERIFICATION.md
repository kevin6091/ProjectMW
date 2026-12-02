# 교통 피격 시 클라이언트 차체 보정 검증

2026-12-01 · `fix/traffic-portal-clearance` · 비교 기준 `0aed4e9` · UE 5.8

이 문서는 교통 전용 브랜치에서 처음 측정한 값이다. 팀의 현재 카탈로그에 이식한 뒤 발견한 원격 차주 피격과 바닥문 표시의 재현·조치·최종 시험은 [일반 경기 교통 통합](TRAFFIC_RACE_INTEGRATION.md)에 기록했다.

## 변경 위치

- [차량 네트워크 보정](../../Source/MW/Gameplay/Vehicle/MWVehiclePawnNetwork.cpp). 원격 차주는 서버 피격 자세에서 남은 입력을 재실행한 뒤, 현재 프레임의 새 입력까지 처리한다. 그 결과와 서버 피격 위치가 이루는 구간에 직전 표시 위치를 투영해 기존 보정 오프셋을 만든다. 피격 이전 위치로 되돌아가면서 NPC를 통과하는 경로를 미리 보기 완충에 쓰지 않도록 보정 시작점을 제한한다. 오프셋 감쇠는 기존 `SmoothDrivePresentation()`이 맡는다.
- 같은 파일의 관전자 경로는 새 피격 스냅샷에서 위치와 반동을 즉시 적용한다. 앞선 스냅샷은 폐기하고 새 스냅샷의 서버 시각부터 재생한다. 패킷 지연 동안 반동이 이미 일어났다고 가정해 한 프레임에 여러 스텝을 앞당기던 동작을 제거했다.
- [스트림 회귀 검사](../../Source/MW/Tests/MWVehicleMovementTests.cpp). 재생 시각이 피격보다 앞서 있어도 수신 프레임에 피격 위치·속도를 적용하고, 다음 스냅샷부터 정상 버퍼를 이어가는지 검사한다.

## 3인 PIE 결과

`L_VehicleTrackIssues_Test`의 `DualCarriageway_Right` 트럭 차선에서 교통 2.5배로 실행했다. Cua Driver로 리슨 서버와 두 클라이언트의 PIE를 열었다. 실제 소유 차량에 주행 입력을 넣어 15m, 35m, 54m에서 정면 충돌시켰다. 일반 측정은 호스트와 Client 1이 각각 3회씩, 상세 로그 측정은 각각 1회씩 실행했다. 최종 8회 모두 충돌했다. 수치는 동일 피격 차량의 `DrivePresentation`이 서버 충돌 감지 표본과 직전 표본 사이에 이동한 월드 거리다.

| 차주와 접근 거리 | 서버 창 전 → 후 | Client 1 전 → 후 | Client 2 전 → 후 |
| --- | --- | --- | --- |
| 호스트 15m | 1.62 → 1.95m | 4.16 → 1.45m | 4.16 → 1.45m |
| Client 1 15m | 0.95 → 1.48m | 4.39 → 2.19m | 4.24 → 1.48m |
| 호스트 35m | 1.64 → 1.99m | 3.99 → 1.13m | 3.99 → 1.13m |
| Client 1 35m | 0.52 → 0.58m | 3.60 → 1.08m | 2.74 → 0.59m |
| 호스트 54m | 1.98 → 1.87m | 4.15 → 0.91m | 4.15 → 0.91m |
| Client 1 54m | 0.32 → 0.86m | 3.22 → 2.55m | 3.54 → 0.83m |

충돌 첫 100ms 내 화면 한 번의 최대 이동량도 모든 원격 관측에서 줄었다. 일반 측정의 충돌 틱은 기준 16.1~21.4ms, 수정본 21.4~24.7ms였다. 별도 프로세스·외부 회선 조건은 측정 범위에 포함되지 않는다. 캡처는 최종 PIE 창 상태이며 표의 충돌 프레임은 원시 좌표 기록으로 확인했다.

기준에도 수직 속도가 다시 상승하는 시도가 있었다. 최종 상세 로그 7번은 한 서버 차량에 상향 반동이 처음 피격 후 약 217ms, 364ms에 다시 적용된 것을 기록했다. 일반 시도 3·5에서도 추가 수직 속도를 관측했다. 정확한 재접촉 슬롯 ID는 로그에 포함되지 않는다. 이 문서의 차체 보정은 피격 응답을 표시하는 부분에 해당한다.

## 인계

UVCS cs:95의 `DA_TrackRuntime.uasset` 해시는 `723DB3491471ACD284E33ED451ACB9932F196759DA3D87D2D4DD7B5D1A00ACF4`다. 로컬 검증본 `D6541E68B65DEE7BFBE2A6ADE9EB40BC7EA38112C94DCF1FCE1921886BEABEAD`과 다르고, 해당 경로는 현재 팀원의 잠금 상태다. 이번 C++ 표시 보정 자체에서 변경한 UVCS 에셋은 없다. 교통 브랜치 전 범위를 수신하는 경우에는 기존 교통 BP와 카탈로그 인계도 확인해야 한다.

- [전후 프레임 비교 CSV](../../Saved/TrafficPortalReview/head-on-presentation-comparison.csv) · [수정본 원시 기록](../../Saved/TrafficPortalReview/head-on-2p5-presentation-final.json)
- [Editor 빌드](../../Saved/TrafficPortalReview/head-on-presentation-final-build.log) · [최종 3인 PIE 로그](../../Saved/TrafficPortalReview/head-on-presentation-final-3pie.log)
- [서버 캡처](../../Saved/TrafficPortalReview/head-on-presentation-cua/p1.png) · [Client 1 캡처](../../Saved/TrafficPortalReview/head-on-presentation-cua/p2.png) · [Client 2 캡처](../../Saved/TrafficPortalReview/head-on-presentation-cua/p3.png)
