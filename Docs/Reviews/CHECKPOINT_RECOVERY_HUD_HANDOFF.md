# 체크포인트 복귀 HUD 인계

시상 브랜치 `feature/race-results-showcase`의 후속 변경이다. `MWVehiclePawn`이 복귀 연출의 남은 시간을 제공하고 `MWGameplayHUDSubsystem`이 로컬 패널의 복귀 표시 상태를 갱신한다. 기존 낙사 판정과 복귀 위치는 현행대로 사용한다.

UVCS `/main` cs:95에서 `Content/UI/Race/WBP_MatchPanels.uasset`를 받는다. 서버에서 다시 읽은 SHA-256은 `4170C2CD15DE48D415037B83100258F4CC3E28AE896D18075D71D36509ADDB3F`다. cs:93~94 시상 의존 파일은 [경기 결과 화면 인계](RACE_RESULTS_SHOWCASE_HANDOFF.md)에 있다.

통합 3인 PIE 두 번째 라운드에서 2번 참가자에게 시험 낙사를 발생시켰다. `fall_recovered`가 주행 재허용을 기록했고 같은 참가자의 `WBP_MatchPanels`가 `recovery_hud_visible`에서 불투명도 `1.0`을 기록했다. `Saved/FeatureHandoff/combined/events.jsonl`과 `combined/cua/recovery-p2-before.png`, `recovery-p2-after.png`를 참조한다. 시험 도구가 낙사를 일으켰으므로 이 결과의 범위는 복귀 후 HUD 표시다.
