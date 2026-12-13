# Fmvst

샘플을 재생하지 않고 합성으로 GM 음색을 내는 멀티팀버 VST3 신시사이저 (개발 중, 0.1).

- 엔진: FM · 가산 · 가상 아날로그 · 현 물리모델 · 모달 · 노이즈 (음색당 최대 4레이어)
- GM 128음색 + GM 드럼(노트 35~81), 16파트, 256보이스, 코러스·리버브, 피크 리미터
- 음색 데이터(`src/bank`)와 DSP(`src/dsp`), 플러그인(`src/plugin`) 분리

## 3번 CP-80
Yamaha CP-80 녹음의 배음별 주파수·감쇠·위상을 맞춘 합성입니다(`tools/analyze_cp80.py`).
측정 원본: **Greg Sullivan의 CP80 샘플, CC BY 3.0** ([sfzinstruments/GregSullivan.E-Pianos](https://github.com/sfzinstruments/GregSullivan.E-Pianos)). 오디오는 포함하지 않습니다.
Yamaha와 관련 없는 프로젝트이며, CP-80은 Yamaha의 제품명입니다.

## 1번·2번 피아노
1번 Concert Grand는 어둡고 묵직하며 공명·잔향이 긴 음색, 2번 Bright Grand는 밝은 음색입니다.
실제 그랜드 피아노 녹음에서 배음·비조화성·2단계 감쇠·타건 소음을 측정해(`tools/analyze_piano.py`), 그 수치로 합성합니다.
댐퍼, 서스테인 페달, 현 공명, 룸 잔향을 포함합니다. 화면의 Brightness / Warmth / Resonance / Space로 조절합니다.

측정 원본: **Salamander Grand Piano v3, Alexander Holm, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)**
([sfzinstruments/SalamanderGrandPiano](https://github.com/sfzinstruments/SalamanderGrandPiano)).
오디오는 포함하지 않으며 측정값(`src/piano/PianoData.h`)만 사용합니다. 배포할 때 이 출처 표기를 유지하세요.

## 받기 (설치 도구 불필요)
GitHub의 **Actions** 탭 → 최신 build 실행 → Artifacts에서 Windows 또는 macOS 파일을 받습니다.
- Windows: `Fmvst.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사
- macOS: `~/Library/Audio/Plug-Ins/VST3/`에 복사 (서명되지 않아 차단되면 `xattr -dr com.apple.quarantine Fmvst.vst3`)

## 직접 빌드
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release

## MIDI
Program Change, CC1/7/10/11/64/91/93/120/121/123, 피치벤드(RPN 0으로 범위 설정). 채널 10은 드럼.

## 남은 일
청취 기반 음색 조정, 뱅크 셀렉트와 변형 음색(목표 약 1,000), 편집 화면, GS/GM SysEx

## 라이선스
JUCE는 AGPLv3 또는 상용 라이선스를 따릅니다. 배포 전에 확인하세요.
