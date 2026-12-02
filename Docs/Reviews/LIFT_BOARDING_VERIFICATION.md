# 2026-12-01 리프트 버튼과 단독 탑승 검증

기준은 Git `origin/main@612fc95`, UVCS `cs:106`이다. 작업 브랜치는 `fix/lift-boarding`이다.

## 재현과 변경

`BP_Track_WoodLift_Button`의 버튼 중심은 트랙 로컬 Y 1,120cm, 탑승 구역 중심은 3,750cm다. 기존 서버는 버튼의 겹침 후 0.1초부터 발판을 올렸다. 혼자 버튼에서 발판으로 주행할 시간을 주지 않았다. 버튼 메시에는 충돌이 꺼져 있고 겹침은 별도 박스만 감지해 눌리는 동작이 없었다.

- `MWTrackRuntimeComponent.cpp`에서 버튼 접촉으로 서버의 탑승 대기를 건다. 차체가 발판의 탑승 상자 안에 들어와 접지한 뒤 0.1초 후 출발한다. 기존 서버 시각으로 상승·복귀 위치를 계산한다.
- 같은 컴포넌트에서 버튼 눌림 상태를 복제한다. `MWTrackRuntimeTypes.h`의 `LiftButton` 모션에 연결한 기존 캡만 움직인다. 완전히 눌린 캡의 윗면에 맞춘 접지면을 사용하고, 발판 복귀 후 버튼을 비웠을 때 초기 자세로 돌아간다.
- `Content/Gameplay/Tracks/Data/DA_TrackRuntime.uasset`의 `BP_Track_WoodLift_Button` 행에서 캡 판면 기준 누름 범위, 누름 거리 157.05cm와 속도, 노면 위 8cm의 눌린 접지면을 편집한다. 정상 도로로 빠져나갈 시간은 기존 `LiftReturnDelay`를 1초에서 2.5초로 조정했다. 트랙 BP와 원본 메시 파일은 기존 버전을 사용한다.

## 실제 주행

Cua Driver로 리슨 서버와 두 원격 창을 열었다. 개발자 주행 맵에 기존 리프트 BP를 테스트용으로 생성하고, 나머지 두 차량이 멀리 있는 상태로 한 명씩 버튼 접촉·정지·재출발·탑승·상단 도로 진입을 수행했다. 차량 이동에는 기존 가속·제동 경로를 사용했다. 시작 위치 세팅만 테스트에서 이동시켰다.

| 운전자 | 버튼 위에서 대기 | 대기 중 발판 최고 상승량 | 세 창의 발판 정상 높이 | 서버·차주 상단 도로 진입 |
| --- | ---: | ---: | ---: | --- |
| 호스트 | 2.529초 | 0cm | 1,500cm | Y 5,322cm |
| 클라이언트 1 | 2.518초 | 0cm | 1,500cm | Y 5,293cm |
| 클라이언트 2 | 2.506초 | 0cm | 1,500cm | Y 5,286cm |

세 경우에서 눌림 거리는 모든 창에 157.052cm였고, 발판과 버튼이 내려오기 전·후의 높이를 기록했다. 관전자 창의 차량 자체는 정상 높이 시점에 차주보다 약 1,319~1,332cm 낮게 표시됐다. 버튼·발판 복제와 조종 가능한 차량의 탑승은 통과했고, 관전자 차량의 월드 위치 보간은 추가 확인 대상이다.

- [버튼을 밟고 기다리는 화면](../../Saved/LiftBoardingCheck/solo-0-pressed-client-1.png) · [클라이언트 1 탑승](../../Saved/LiftBoardingCheck/solo-1-top-client-1.png) · [클라이언트 2 탑승](../../Saved/LiftBoardingCheck/solo-2-top-client-2.png)
- 상세 상태와 세 창 캡처는 `Saved/LiftBoardingCheck/solo-result.json`, `solo-trace.json`, `solo-*.png`에 있다. `pie.log`의 `MW_LIFT_SOLO_` 구간은 최종 재현이다.
- Win64 Development Editor 빌드가 성공했다. 이동 예측, 접지·충돌, 벽 접지, 트랙 정의 조회 자동화 4건이 통과했다. `Saved/LiftBoardingCheck/{build,automation}.log` 참조.

## 원격 차량 표시 재검증

`MWVehiclePawnNetwork.cpp`의 원격 위치 보간은 발판의 상승량을 일반 위치 오차로 취급해 제한 속도로 따라갔다. 차량의 월드 위치·속도는 그대로 보내고, 리프트에 탔을 때만 발판 액터와 샘플 시점의 이동량을 함께 보내도록 `MWVehicleMovementComponent.cpp`와 `MWVehicleNetworkTypes.*`를 바꿨다. 원격 표시는 샘플에 포함된 발판 이동량을 현재 창의 이동량으로 교체하고, 프레임 간 발판 이동은 보간 오차로 취급하지 않는다. 탑승 전·하차 후 샘플과 아직 발판 참조가 없는 경우에는 월드 좌표를 그대로 쓴다. 서버의 충돌·주행 판정과 차주 입력 재실행 경로는 기존 월드 좌표를 사용한다.

`MWTrackRuntimeComponent.cpp`는 기존 탑승 차량 이동을 `AMWVehiclePawn::ApplyTrackLiftDelta`에 연결한다. 차량을 옮긴 거리만큼 `MWVehiclePawn.cpp`의 차체 표시 이력도 옮겨, 노면 완충이 발판을 따라 올라가는 차체를 다시 아래로 끌어당기지 않게 했다.

Cua Driver로 같은 주행 맵을 다시 확인했다. 테스트 세션의 기본 차량만 메모리에서 `DOUG`로 바꿔 차체를 확인했다. 각 역할이 버튼 위에서 멈춘 뒤 혼자 탑승했고, 모두 상단 도로에 진입했다. 아래는 상승 중 79개 샘플에서 각 창의 발판 높이를 빼고 호스트와 대조한 최대 차이다.

| 운전자 | 상승 샘플 수 | 충돌 루트 높이 차이 | 화면 차체 기준점 높이 차이 | 상단 도로 진입 Y |
| --- | ---: | ---: | ---: | ---: |
| 호스트 | 27 | 0.04cm | 5.11cm | 5,314.23cm |
| 클라이언트 1 | 25 | 19.54cm | 11.71cm | 5,424.77cm |
| 클라이언트 2 | 27 | 13.51cm | 8.18cm | 5,289.91cm |

이전에는 정점에서 다른 플레이어 화면의 차량이 발판보다 약 13m 뒤처졌다. 최종 시험에서는 같은 현상이 없었다. 3인 검증은 로컬 리슨 서버 PIE의 한 프로세스에서 실행했다. 인위적인 지연·손실, 실제 WAN과 패키지는 검사 범위에 포함하지 않았다.

- 상단 도로 진입 화면 [호스트](../../Saved/LiftBoardingCheck/proxy-final-top-server.png) · [클라이언트 1](../../Saved/LiftBoardingCheck/proxy-final-top-client-1.png) · [클라이언트 2](../../Saved/LiftBoardingCheck/proxy-final-top-client-2.png)
- 기록 [최종 PIE 로그](../../Saved/LiftBoardingCheck/proxy-final-pie.log) · [역할별 결과](../../Saved/LiftBoardingCheck/proxy-final-result.json) · [상승 구간 시계열](../../Saved/LiftBoardingCheck/proxy-final-trace.json) · [Editor 빌드](../../Saved/LiftBoardingCheck/proxy-final-build.log)
- [최종 자동화 로그](../../Saved/LiftBoardingCheck/proxy-final-automation.log)에서 스냅샷 직렬화, 이동 스트림·예측, 차량 접촉, 근접 탈출, 전복 복구, 접지·충돌, 벽 접지 7건 통과를 확인했다.

## 에셋 인계 상태

`cs:107`에 `Content/Gameplay/Tracks/Data/DA_TrackRuntime.uasset` 한 파일을 체크인했다. 서버에서 다시 받은 `cs:107` SHA-256 `4439C0AAECDB2B54E066E75CA9E9D559A93717410D5BB5E5855B412F1D4027D5`는 최종 PIE 검증본과 일치한다. 이전 `cs:106` SHA-256은 `1E0172BE8A37E415657004881919E1A953CC0B76E7A660F0AD24BD4667229226`다. `cs:107`의 모션 정의는 대응 Git 코드와 함께 인계한다. 차량 스냅샷의 직렬화 형식도 바뀌므로 참여자 전원이 같은 Git 빌드를 사용한다.
