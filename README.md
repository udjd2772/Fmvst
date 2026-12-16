# Fmvst

샘플을 재생하지 않고 합성으로 GM 음색을 내는 멀티팀버 VST3 신시사이저입니다.

- GM 128음색 + 드럼(노트 27~87), 16파트, 256보이스, 코러스·리버브, 피크 리미터
- 1~3번은 전용 피아노 엔진, 4~80·105~128번과 드럼은 녹음을 분석해 배음·노이즈를 합성하는 엔진(`src/spectral`, 데이터 `src/data`)
- 81~104번(신스 리드·패드·FX)은 녹음 없이 직접 설계한 신스 음색(`src/dsp/Designs.h`)
- GS 방식 변형 음색: 128음색 × 8종 = 1,024개 (`src/bank/Variations.h`)
- 드럼은 타음마다 녹음 최대 3개를 번갈아 내고, 기타·베이스·하프시코드는 손 떼는 소리와 줄 긁는 소리가 납니다.
- 4번 이후와 드럼은 세기 4단계(기타·베이스·현·색소폰 24음색은 6단계). 1번 피아노는 그랜드 2세트(Salamander, Splendid)를 분석
- 지속음(현악·관악·오르간)은 음을 누를 때 측정한 배음값으로 파형 두 개(음 시작의 색, 안정된 색)를 계산해 천천히 오가며 반복합니다(녹음 없음).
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
채널 16개, 채널 10은 기본 드럼. 모든 이벤트는 샘플 단위 위치에서 처리합니다. 범위를 벗어난 값은 잘라 쓰고, 깨진 메시지는 무시합니다(무작위 입력 6만 건 테스트 통과).

| 메시지 | 동작 |
|---|---|
| Note On/Off, 벨로시티 0 | 키 범위·벨로시티 보정 |
| Program Change | 128 음색 |
| CC0 / CC32 | 뱅크(변형 선택), 뱅크 120·127은 타악기 파트 |
| CC1, 채널 프레셔, 폴리 프레셔 | 비브라토. 폴리 프레셔는 그 건반 하나의 비브라토만 엽니다 |
| CC5 / 65 / 84 | 포르타멘토 시간 / 켜기 / 다음 음이 미끄러져 올 건반(피아노 포함) |
| CC7 / 10 / 11 | 볼륨 / 팬 / 익스프레션, 연주 중에는 조금씩 움직여 클릭이 없음 |
| CC64 / 66 / 67 | 댐퍼, 소스테누토, 소프트 페달 |
| CC71–75, 77 | 밝기(74), 릴리스(72), 어택(73), 디케이(75), 비브라토 깊이(77) |
| CC91 / 93 / 94 | 리버브 / 코러스 / 딜레이 센드 |
| CC6 / 38 / 96 / 97 / 98–101 | 데이터 엔트리, RPN, NRPN |
| RPN 0 / 1 / 2 | 피치벤드 범위(반음+센트), 파인 튜닝, 코스 튜닝 |
| NRPN (GS) | 비브라토 깊이, 컷오프, 어택·디케이·릴리스, 드럼 음별 피치·레벨 |
| CC120 / 121 / 123–127 | 올 사운드 오프, 컨트롤러 리셋, 올 노트 오프(페달 중이면 페달 뒤에) |
| 피치벤드 | 14비트, 피아노 포함 모든 음색 |
| SysEx | GM 켜기·끄기, GM2 켜기, GS 리셋(체크섬 확인), XG 켜기, 마스터 볼륨, 마스터 파인·코스 튜닝, 옥타브 튜닝 표, GS 파트별 드럼 지정·키 시프트·마스터 트랜스포즈, GS 이펙트(리버브·코러스·딜레이 종류·시간·레벨·피드백), GM2 글로벌 파라미터(리버브·코러스 종류·시간) |
| 시스템 리셋(FF) | 전체 초기화 |

MPE(하위 존, RPN 6으로 켜기): 채널 1이 마스터, 2번부터가 멤버. 멤버 채널마다 피치벤드(±48)·채널 프레셔·CC74가 따로 적용되고 마스터 벤드가 더해집니다. CC74는 음이 시작될 때만 반영됩니다. 상위 존, 멤버 채널 수 협상(MCM 응답)은 없습니다.

만들지 않은 것: 글리산도·보잉 방향(표준 MIDI 메시지가 없음), MIDI 2.0, 파트별 EQ. GS 이펙트의 종류 번호는 Roland 목록을 따르지만 소리 설정값은 이 신스가 정한 근사치입니다. 주소는 기억에 의존했고 공식 문서와 대조하지 못했습니다. GS NRPN 값 해석은 Roland 문서에서 읽은 대로이며 실제 기기와 비교하지 않았습니다.

| CC0 | 0 | 1 | 2 | 8 | 9 | 16 | 24 | 32 |
|---|---|---|---|---|---|---|---|---|
| 변형 | 기본 | Bright | Mellow | Wide | Octave | Soft | Long | Ambient |

CC0 = 3은 "연주법" 변형입니다. 현악은 스피카토, 목관·금관은 스타카토, 트럼펫·호른은 약음기, 오르간은 약한 스톱 녹음으로 바뀝니다(해당 악기만, 나머지는 기본음).

없는 번호는 기본 음색으로 납니다. 화면에서는 음색 목록 옆에서 고릅니다.
드럼 키트(채널 10의 Program Change): 0 Standard, 8 Room, 16 Power, 32 Jazz, 48 Orchestra. 기본 키트를 가공한 변형입니다.

## 출력 단계와 MIDI 파일 재생
- 화면의 EQ LO / EQ HI(±12 dB 셸빙), DRIVE(포화), COMP(컴프레서)는 최종 출력에 걸립니다. 모두 0이면 처리하지 않습니다. 파트별 EQ는 없습니다.
- REVERB / CHORUS / DELAY 상자로 이펙트 종류를 고릅니다(GS 매크로 번호와 같은 순서).
- BRI / ATK / REL / DEC / VIB 슬라이더는 고른 파트의 CC74·73·72·75·77입니다.
- OPEN MIDI로 .mid 파일을 열어 PLAY / PAUSE / STOP / LOOP으로 재생합니다. 처음부터 재생할 때 GM 리셋을 먼저 보냅니다. 템포 변화는 파일의 템포 맵을 따릅니다.

## 믹서, 저장, CPU 안전장치
- 화면 아래 줄: 고른 파트의 VOL / PAN / REV / CHO / DLY 슬라이더(더블클릭하면 기본값), SAVE / LOAD로 16파트 전체와 노브를 `.fmvst` 파일로 저장·불러오기. 호스트 프로젝트에도 16파트 전체가 저장됩니다(이전 버전 프로젝트는 1번 파트만 복원).
- 오디오 블록 처리 시간이 제한의 78%를 계속 넘으면 최대 동시 발음수를 3/4로 줄이고(최소 32), 여유가 오래 이어지면 16씩 되돌립니다. 평소 부하에서는 256 그대로이고, LCD의 VOICES 오른쪽 숫자와 CPU 줄에 상태가 보입니다.

## 화면의 LCD와 버튼
- LCD는 고른 파트에 머뭅니다. 연주가 다른 파트로 넘어가도 따라가지 않습니다. FOLLOW를 켜면 마지막에 소리 낸 파트를 따라갑니다.
- 버튼: PAGE(메인 / 16파트 목록 / 이벤트 목록 전환), FOLLOW, PART -/+, SND -/+, VAR -/+, MUTE, SOLO. LCD의 파트 번호나 목록 줄을 눌러도 파트가 선택됩니다.
- 아래 음색·변형 선택 상자와 SND, VAR 버튼은 고른 파트에 적용됩니다. 드럼 파트에서는 키트를 고릅니다.
- 사운드폰트 기반 음색 목록: tools/SOUNDFONT_TONES.md

## 연주 표현과 편집
- 레가토: 현악·관악에서 앞 음이 눌린 채 다음 음이 시작되면 음 시작의 소리를 다시 내지 않습니다.
- 해머온·풀오프: 기타에서 가까운 음이 빠르게 이어지면 피킹 소리를 줄입니다.
- 화면 오른쪽 노브 Tone/Attack/Release는 피아노 이외 모든 음색에 적용됩니다. 위의 Volume은 전체 음량, MIDI RESET은 올노트오프와 GM 리셋입니다.

## 남은 일
청취 기반 음색 조정, 편집 화면

## 라이선스
JUCE는 AGPLv3 또는 상용 라이선스를 따릅니다. 배포 전에 확인하세요.
