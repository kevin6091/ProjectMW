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

## 에셋 인계 상태

카탈로그 서버본 `cs:106` SHA-256은 `1E0172BE8A37E415657004881919E1A953CC0B76E7A660F0AD24BD4667229226`이며, 검증한 로컬 수정본은 `4439C0AAECDB2B54E066E75CA9E9D559A93717410D5BB5E5855B412F1D4027D5`다. 새 모션 형식은 대응 Git 코드와 함께 인계해야 하므로 현재 카탈로그는 로컬에 두었다. 검증본 사본은 `Saved/LiftBoardingCheck/tested-DA_TrackRuntime.uasset`에 보존하고 UVCS 작업 잠금을 해제했다. 현재 프로젝트에는 카탈로그 1개가 체크인 대기 상태다.
