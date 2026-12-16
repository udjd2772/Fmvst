# Fmvst 피아노 합성 엔진 (단독 패키지)

Fmvst의 1번 Concert Grand, 2번 Bright Grand, 3번 CP80 피아노 엔진만 따로 묶은 것입니다.
녹음된 오디오는 들어 있지 않고, 실제 피아노 녹음에서 측정한 수치(배음, 비조화성, 2단계 감쇠, 타건 소음)로 실행 중에 합성합니다.

## 들어 있는 것
- `src/piano/Piano.h` : 엔진 본체. `PianoVoice`(건반 하나), `Sympathetic`(열린 현의 공명), `PianoTone`(밝기·따뜻함·공명·공간)
- `src/piano/*Data.h` : 측정 수치. Salamander, VCSL, Greg Sullivan CP80에서 뽑은 값이며 오디오는 없습니다
- `src/dsp/Simd.h`, `src/dsp/Effects.h` : SIMD 보조와 홀 리버브
- `tools/` : 측정 수치를 만든 분석 스크립트(Python). 원본 녹음은 직접 받아야 합니다
- `demo.cpp`, `CMakeLists.txt` : 예제. 짧은 곡을 `piano.wav`로 만듭니다

## 써 보기
    cmake -B build && cmake --build build
    ./build/piano_demo 0      # 0 Concert, 1 Bright, 2 CP80

## 코드에서 쓰기
    PianoVoice v; v.prepare(48000);
    v.start(/*채널*/0, /*노트*/60, /*벨로시티*/90, tone, /*시퀀스*/1, /*0 콘서트·1 브라이트·2 CP80*/0);
    float l[32] = {}, r[32] = {}; v.render(l, r, 32);   // 32샘플 이하씩 더함
    v.release();                                          // 건반을 뗌
`Sympathetic::process`와 `Reverb`(홀)를 뒤에 걸면 본 프로그램과 같은 소리 구성이 됩니다(demo.cpp 참고).

## 출처 표기
Salamander Grand Piano v3, Alexander Holm, CC BY 3.0. VCSL. Greg Sullivan E-Pianos, CC BY 3.0. 자세한 목록은 본 저장소 `tools/SOURCES.md`.
귀로 검수한 결과가 아니라 녹음과의 수치 비교로 맞춘 것입니다.
