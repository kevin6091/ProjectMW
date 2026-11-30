# 파워업 직선 트랙의 과대 상자 외형 정리

2026-11-30 · `fix/track-pickup-decoration` · Git 기준 `cb6d7ec` · UVCS 작업 공간 cs:89.

## 재현과 수정

설원 경기 출발선에서 가까운 쪽에 실제 상자 세 개, 그 뒤에 더 큰 상자 세 개가 보였다. 호스트와 두 클라이언트의 부품을 읽어 두 묶음을 구분했다. [수정 전 호스트](../../Saved/TrackEnvironmentClearance/final/cua/pickup-course/p1.png) · [세 창 액터와 월드 변환](../../Saved/TrackEnvironmentClearance/final/pickup-runtime-all.json)

| 항목 | 일반 코스 상자 | 큰 고정 외형 |
|---|---|---|
| 소유자 | 독립 `AMWPickupBox` 액터 | `BP_Track_WoodStraight_PowerUps_C_0` |
| 부품 | 획득 액터의 본체·뚜껑·손잡이 | 트랙에 붙은 `Model_Bottom_*`, `Model_Top_*`, `Model_Handle_*` 아홉 개, 보드용 와이어프레임 여섯 개 |
| 배율 | 월드 0.37305 | 월드 1.5, 약 4.02배 |
| 본체 크기 | 약 103.9 × 113.9 × 71.2cm | 약 417.8 × 457.8 × 286.3cm |
| 기능 | 코스에서 생성되며 차량 접촉 시 아이템 획득 처리 | Blueprint 템플릿 15개 모두 `NoCollision` |

수정 소유자는 `Content/Gameplay/Tracks/BP_Track_WoodStraight_PowerUps.uasset`이다. 트랙 BP에서 중복 외형 15개의 Static Mesh 참조만 비웠다. 원본 부품 배치와 트랙 차체 메시, 선로의 와이어프레임, 연결점, 충돌 컴포넌트의 속성은 컴포넌트 덤프에서 같았다. Blueprint 컴파일·저장 후 새 Editor 프로세스에서 28개 컴포넌트를 다시 읽어 15개 참조만 변경됐는지 비교했다. 제품 코드와 공용 상자 메시 파일은 변경하지 않았다. [변경 전 템플릿](../../Saved/TrackEnvironmentClearance/pickup-decoration/apply-before.json) · [저장 후 읽기](../../Saved/TrackEnvironmentClearance/pickup-decoration/verify-before.json) · [컴파일·저장](../../Saved/TrackEnvironmentClearance/pickup-decoration/apply.log) · [새 프로세스 재확인](../../Saved/TrackEnvironmentClearance/pickup-decoration/verify.log)

## 에셋 인계

UVCS에서 이 파일의 최신 수정이 cs:55이고 작업 시작 시 잠금이 비었음을 확인했다. `ProjectMW-Young`의 `youngsowicked`가 체크아웃해 이 경로만 예약했다. UVCS 체크인은 보류 상태다. Git의 `Content/` 제외 정책에 따라 에셋은 로컬 UVCS 변경으로 남고 이 브랜치 커밋에는 검증 문서가 들어간다.

- cs:55 원본 SHA-256 `EC54C25C43B5CBAB4BE9D1BD4B16B3F9F3220FBCB172A21A1F4E7B85242FDC1A`
- 로컬 수정본 SHA-256 `39F2B2D16B9E74D1E7DE60B533197403DD45C6F21674DFCE7FB16BE562594D46`
- 원본 보존 위치 [cs:55 백업](../../Saved/TrackEnvironmentClearance/pickup-decoration/BP_Track_WoodStraight_PowerUps.cs55.uasset)

## Cua Driver 3인 PIE

검증용 카탈로그는 메모리에서만 후보를 여섯 개로 제한해 대상 파워업 직선을 확실히 노출했다. 호스트와 두 클라이언트가 일반 서버 선택·배치 요청으로 각자 한 개를 설치해 코스 리비전 5에서 설원 `Racing`에 들어갔다. 선택 단계 기록 도구의 열거형 이름 오류는 같은 PIE에서 스크립트를 다시 불러와 해결했다. 종료 뒤 임시 카탈로그를 디스크 원본에서 다시 로드했고, 카탈로그와 대상 BP의 PIE 전후 SHA-256이 일치했다.

- 세 창에 대상 파워업 직선의 노면·충돌 메시가 로드됐고 트랙에 붙었던 큰 상자는 0개였다. 다른 트랙이 이어진 두 별도 경기의 같은 출발 지점에서 비교했다. [세 창 전후와 획득 화면](../../Saved/TrackEnvironmentClearance/pickup-decoration/cua/comparison.jpg) · [설치 런타임 덤프](../../Saved/TrackEnvironmentClearance/pickup-decoration/runtime.json)
- 서버는 파워업 직선에 일반 상자 `MWPickupBox_3`~`5`를 생성했다. 세 참가자의 실제 주행 획득은 앞쪽 출발 조각의 일반 상자 세 개로 확인했고, 세 창 아이템 슬롯에 부스터가 들어왔다. 대상 트랙 위 상자는 세 창에서 생성과 표시까지 확인했다. [서버 및 PIE 로그](../../Saved/TrackEnvironmentClearance/pickup-decoration/pie.log) · [선택·조각 설치·주행 획득 기록](../../Saved/TrackEnvironmentClearance/pickup-decoration/events.jsonl)
- 이 브랜치의 UE 5.8 `MWEditor Win64 Development` 빌드가 성공했다. [빌드 로그](../../Saved/TrackEnvironmentClearance/pickup-decoration/build.log)

## 통합 전 확인

원격 main `37f759d9` 기준으로 Git에서 옮길 내용은 이 문서 한 개다. 적용할 BP는 UVCS 대상이며 Git의 시험 병합이 에셋 충돌이나 획득 동작을 검사하지 않는다. 실제 경기는 로컬 수정 BP와 `cb6d7ec` 계열에서 확인했다. 새 버전을 팀에 인계할 때는 위 SHA-256과 서버 리비전 및 파일 예약 상태를 대조한다.

## 서버 에셋 인계와 통합 경기 확인

UVCS `/main` cs:92의 변경은 `Content/Gameplay/Tracks/BP_Track_WoodStraight_PowerUps.uasset` 한 파일이다. 서버에서 `cm cat`으로 다시 읽은 SHA-256은 `39F2B2D16B9E74D1E7DE60B533197403DD45C6F21674DFCE7FB16BE562594D46`이다. 장식용 중복 외형을 제거한 버전을 사용한다.

통합 3인 PIE에서 실제 배치로 열린 코스를 차량 입력으로 주행해 세 명이 각각 지뢰·박격포·망치 아이템을 획득했다. 다음 라운드에는 호스트가 `BP_Track_WoodStraight_PowerUps` 후보를 직접 클릭했고 서버가 2번 후보를 승인했다. 증거는 `Saved/FeatureHandoff/combined/events.jsonl`, `pie-combined.log`, `combined/cua/pickup-course-p1.png`부터 `pickup-course-p3.png`, `round2-powerups-hover.png`에 있다.
