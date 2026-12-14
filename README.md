# Fmvst

샘플을 재생하지 않고 합성으로 GM 음색을 내는 멀티팀버 VST3 신시사이저입니다.

- GM 128음색 + 드럼(노트 27~87), 16파트, 256보이스, 코러스·리버브, 피크 리미터
- 1~3번은 전용 피아노 엔진, 4~128번과 드럼은 녹음을 분석해 배음·노이즈를 합성하는 엔진(`src/spectral`, 데이터 `src/data`)
- 4번 이후와 드럼은 세기 4단계. 1번 피아노는 그랜드 2세트(Salamander, Splendid)를 분석
- 지속음(현악·관악·오르간·신스·패드)은 음을 누를 때 측정한 배음값으로 한 주기 파형을 계산해 반복합니다(녹음 없음). 연산이 가볍고 배음 수 제한이 없습니다.
- 분석 음원과 라이선스: [tools/SOURCES.md](tools/SOURCES.md) · 음색별 비교값: [docs/GM_STATUS.md](docs/GM_STATUS.md)

## 받기와 실행 (Windows 64비트)
[Releases](https://github.com/udjd2772/Fmvst/releases/latest)에서 `Fmvst-…-windows.zip`을 받아 **압축을 모두 푼 뒤** 사용합니다.
(`source.zip`과 GitHub가 자동으로 붙이는 "Source code"는 소스만 있고 exe가 없습니다.)

- 단독 실행: `Standalone\Fmvst.exe`. 왼쪽 위 Options → Audio/MIDI Settings에서 오디오 장치와 MIDI 입력을 고릅니다.
  코드 서명이 없어 "Windows의 PC 보호" 창이 뜨면 "추가 정보" → "실행"을 누릅니다.
- DAW: `VST3\Fmvst.vst3` 폴더 전체를 `C:\Program Files\Common Files\VST3\`에 복사합니다.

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

## 직접 빌드
    cmake -B build
    cmake --build build --config Release
    ctest --test-dir build -C Release

## MIDI
Program Change, CC1/7/10/11/64/91/93/120/121/123, 피치벤드(RPN 0으로 범위 설정). 채널 10은 드럼.

## 남은 일
청취 기반 음색 조정, 뱅크 셀렉트와 변형 음색(목표 약 1,000), 편집 화면

## 라이선스
JUCE는 AGPLv3 또는 상용 라이선스를 따릅니다. 배포 전에 확인하세요.
