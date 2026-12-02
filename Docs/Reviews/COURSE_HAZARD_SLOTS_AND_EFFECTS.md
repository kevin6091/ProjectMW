# 독립 설치물 원본 대응과 종료된 선택 실험

2026-12-02 · 실험 커밋 `c3f0a78` · UVCS 기준 `cs:107`

일반 경기에서는 도로를 고른다. 사용자 결정에 따라 범퍼·바리게이트·측면 선풍기 등 독립 설치물을 고르거나 도로에 추가하는 경로를 걷어냈다. 교차로 차단봉·열차·발판처럼 도로에 딸린 기믹은 각 도로의 현재 동작이다. 아래 자료는 독립 설치물 실험의 원본 ID·좌표·관측 기록을 보존한다. [현재 경기 인계](RACE_FINAL_FOLLOWUP_VERIFICATION.md) · [현재 선택판과 원본 근거](TRACK_SELECTION_BOARD_REFERENCE.md)

## 원본과 UE 좌표 대조


원본 `pieces/core` 번들의 GameObject ID와 UE BP의 `MWTrackRenderer`·`MWItemNode` 태그를 대조했다. 추첨 대상 33종과 위협요소 외형 10종이 각각 원본 프리팹 1개에 대응했다. 원본 프리팹 전체의 설치 마커 272개와 위협요소 부착점 18개에서 부모 변환, 좌표, 회전 및 종류 마스크를 확인했다. 추첨 대상 도로 30종에는 총 108개 마커가 있었다. 나머지 세 도로인 `Exit Corner Flat 90 Left`, `Exit Corner Up 90 Left`, `Wooden Loop De Loop Right`의 원본에는 허용 마커가 없었다. [원본 마커·부착점](../../Saved/RaceFinalFollowup/hazard-attachment-source.json)

정적 소형 설치물 두 종류는 원본에서 모두 `Generic_Small` 마스크 2를 요구한다. `Wooden Straight`는 중앙 슬롯 1개와 좌우 슬롯 4개, `Wooden Straight Short`는 중앙 슬롯 1개다. UE 실제 모델과 두 연결점의 기준점을 읽어 수치로 대조했다. 비교 표본이 최소 두 개이고 모든 표본의 위치 오차가 1cm 이내인 도로에서 정지 슬롯만 사용했다. 두 설치물에 대해 19종·61개 슬롯이 이 조건과 마스크 검사를 통과했다. 선행 실험 서버에서 주행 연결점·복귀 영역·기존 설치물의 간섭도 검사했다. [UE 실측](../../Saved/RaceFinalFollowup/hazard-ue-landmarks.json) · [도로별 표본 수·잔차](../../Saved/RaceFinalFollowup/hazard-coordinate-audit.json)

## 외형 열 종류의 원본 기능


| 원본 프리팹 | 허용 종류 | 원본에서 확인한 기능 | 종료 시점의 실험 상태 |
| --- | ---: | --- | --- |
| Static Bumper | 2 | 차량 반발, 피격 시 부품 수축, 3종 타격음 | 서버 반발, 외형·시퀀스·음원 연결 |
| Static Barrier Small | 2 | 고정 박스가 차량 진행을 막음 | 양쪽 주행 충돌과 실물 외형 연결 |
| Side Fan | 16 | 바람 구역에 머무는 차량에 지속 횡력, 날개 회전과 바람 리본 | 원본 고정 슬롯 30개·도로 18종, 횡력·날개·리본·음원 연결. 전체 카탈로그는 `WoodStraight_Hole`의 전용 슬롯을 포함해 20종·62개 |
| Frozen Drop | 1 | `FreezeTrack.Freeze`가 도로 목록을 얼리고 냉각 VFX와 설치 애니메이션을 발동 | 원본 식별 |
| Moving Bumper | 4 | 경로를 왕복하면서 충돌·반발, 타격 애니메이션 | 원본 식별 |
| Moving Crusher | 1 | 흔들림 → 하강·압착 → 정지·상승, 압착 구역 판정과 음원 | 원본 식별 |
| Moving Tesla Rod | 4 | 이동 경로, 전기 반발, 피격 차량 효과, 유휴·발동 VFX | 원본 식별 |
| Rising Barrier Small | 4 | 매립 상태 대기 0.5–2초, 상승 상태 대기 1.5초, 기둥 반발 | 원본 식별 |
| Static Tesla Rod | 2 | 접촉 시 반발, 1.5–2초 지터, 유휴·대상 차량·방전 VFX | 원본 식별 |
| Swinging Hammer | 1 | 진자 시간에 따라 회전, 망치 접촉 반발과 스윙음 | 원본 식별 |

원본 스크립트 필드와 프리팹 ID를 대조했다. 로컬 원본 대비 자료에는 아홉 종류의 동작 컴포넌트와 고정 바리게이트의 충돌 형상이 각각 보존돼 있다. [원본 동작 필드](../../Saved/RaceFinalFollowup/hazard-original-behaviours.json) · [원본 충돌 형상](../../Saved/RaceFinalFollowup/hazard-core-shapes.json) · [종료된 선풍기 실험](SIDE_FAN_VERIFICATION.md)

## 선행 실험의 관측

12:35 KST에 호스트는 도로만, 원격 참가자는 Cua Driver로 각각 범퍼와 바리게이트를 골랐다. 서버가 설치를 확정한 입력은 P1 시험 스크립트, P2·P3 각 소유 창의 직접 클릭이었다. 세 창이 Racing에 진입했고 범퍼·바리게이트 위치의 최대 서버 차이는 각각 0.01cm·0.0361cm였다. 서버가 정지 차량을 범퍼 트리거에 옮긴 접촉 시험의 속력은 0에서 1,199.995cm/s가 됐다. 세 창의 수축 재생과 수동 주행 피격은 이 실행에서 측정하지 못했다. [설치 기록·창별 좌표·접촉 방법](Evidence/RaceFinal/hazard-installation.json)

선행 실험의 중복 축소 이미지 `Evidence/RaceFinal/hazard-selection-before.jpg`와 `hazard-racing.jpg`는 정리했다. 생성에 사용한 세 창 스크린샷 `board-1~3.png`·`race-1~3.png`와 요청 시각 원본은 로컬 `Saved/RaceFinalFollowup/hazard-pie/`에 있다. 설치·좌표·입력 증거는 위 JSON에, 현재 선택판 영상 비교는 트랙 선택판 원본 대조 문서에 남겼다.
