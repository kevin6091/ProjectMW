# 측면 선풍기 원본 대응과 종료된 주행 실험

2026-12-02 · `fix/race-final-followup` · UVCS 기반 `cs:107`

일반 경기의 도로 선택에서 독립 설치물을 제외했다. 아래 수치와 풍역 실험은 측면 선풍기 원본 대응 기록이다. 트랙 발판 아래의 프로펠러는 별도의 도로 기믹이다. [현재 경기 인계](RACE_FINAL_FOLLOWUP_VERIFICATION.md) · [독립 설치물 원본 대응](COURSE_HAZARD_SLOTS_AND_EFFECTS.md)

## 원본 대조

원본 `pieces/core`의 Side Fan과 UE 외형 BP를 같은 GameObject ID로 대조했다. 대응되는 14개 노드의 최대 위치 오차는 0.000054cm였다. 원본의 기능점은 루트에서 아래로 50cm에 있으므로 도로 마커에 그 기능점을 맞춘다.

| 항목 | 원본 측정·호출 | 종료된 실험의 설정값 |
| --- | --- | --- |
| 설치 슬롯 | `SnapFeaturePoint.featureType=16`. 원본과 좌표가 일치하며 움직이는 부모가 없는 마커 선택 | 18개 도로의 30개 슬롯. 기존 인덱스를 유지하고 `WoodStraight_Hole`에 원본 전용 슬롯 하나 추가 |
| 풍역 | `Fan Push Trigger`의 BoxCollider `6126982954240087423`. 크기 35×20×20m | UE 루트 좌표 중심 (−250, 0, 1000)cm, 반크기 (1750, 1000, 1000)cm. 차량만 감지 |
| 본체 | 원본 캡슐 `−7931427363526165953`와 부모의 크기·기울기 | 중심 (−2183.95, 0, 1069.22)cm. 본체에 닿으면 차량을 막고, 바람 구역은 통과 가능 |
| 횡력 | `FanForce.FixedUpdate`가 설정값 65와 `FanMovement.blowForce=18`을 곱해 `PhysicsMovement.PushForce(Feature)`에 전달. 이후 `Rigidbody.AddForce`가 질량을 반영 | 원본 로컬 −X에 해당하는 UE 로컬 +X로 1,170N. 원본이 면제하는 대형화 차량은 제외 |
| 날개 | `FanMovement.FixedUpdate`가 물리 틱당 로컬 X축 18° 회전. 원본의 고정 틱 0.0167초 | 초당 1,077.84°. 시각 부품만 회전. 직렬화된 12.55초 속도 곡선은 이 원본 호출 경로에서 사용되지 않음 |
| 바람·소리 | 원본의 `Blow VFX` 위치와 `Fan Blowing` 루프. `OnEnable → SoundController.Play` 재생 경로 | 기존 리본 Niagara를 원본 노드 위치에 연결. UE는 기본 피치 1.0을 사용. 원본은 재생 시점에 기본값 주변 ±0.025 내에서 피치를 선택 |

선행 구현은 차주 입력 재생과 서버 이동에서 `힘(N) × 100 × 스텝 시간(s) / 차량 질량(kg)`으로 횡속도를 적분했다. 일반 경기에서 이 전용 결합을 제거했다.

## 선행 관측 한계

첫 실행에서 호스트의 `WoodStraight_Split` 소켓 0 설치 요청을 서버가 받았다. 별도 측정에서 서버·차주·관전자 각각 92표본을 수집했다. 리본은 세 창 모두에서 활성 상태였다. 풍역 내부 표본은 서버 12, 차주 13, 관전자 0개였다. 서로 다른 날개 회전값이 관측된 창은 서버뿐이었고 재생 중으로 기록된 음원 표본은 세 창 모두 0이었다. 시험 결과의 `complete`는 `false`다. 소스 원음의 길이는 18.861248초이고 로컬 SoundWave의 반복 플래그를 별도로 점검했다. [로컬 세 창 표본](../../Saved/RaceFinalFollowup/sidefan-pie/measurement.json) · [로컬 음원 플래그 검사](../../Saved/RaceFinalFollowup/sidefan-wave-authored.json)
