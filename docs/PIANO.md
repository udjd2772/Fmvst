# 피아노 합성 문서
- 단독 소스: 저장소의 `piano-synth/` 폴더. 릴리스 페이지의 `piano-synth-v1`에서 zip으로 내려받을 수 있습니다.
- 본 프로그램 안의 같은 코드: `src/piano/`, 분석 스크립트: `tools/analyze_piano.py`, `tools/blend_*.py`
- 구성: 배음마다 회전 페이저 발진기 + 2단계 감쇠 + 비조화성 + 타건 소음 + 열린 현 공명(Sympathetic) + 홀 리버브
- 갱신: 본 프로그램의 `src/piano`를 바꾸면 `piano-synth/src/piano`로 다시 복사해야 합니다(자동 동기화는 없음).
