# 사운드폰트 기반 음색

사운드폰트는 [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS)와 [FluidR3 GM](https://github.com/Jacalz/fluid-soundfont) 두 개입니다. 플러그인에는 파형이 들어 있지 않고, 이 음원을 분석한 수치로 합성합니다.
`tools/build_gm.py`의 설정에서 뽑은 목록입니다. 번호는 GM 1~128번.

## 1. 사운드폰트만 쓴 음색 (실제 녹음 없음), v1.11 이후
| 번호 | 이름 | 못 찾은 이유 |
|---|---|---|
| 11 | Music box | GitHub에서 쓸 만한 녹음을 찾지 못함 |
| 16 | Hammered dulcimer | 같음 |
| 17 | Hammond drawbar organ | zynthian-b3-sfz는 드로바 단일 파형 모음이라 멀티샘플 분석에 맞지 않음 |
| 18 | Percussive organ | 같음 |
| 19 | Rock organ with rotary | 같음 |
| 32 | Guitar harmonics | 하모닉스 녹음 없음 |
| 55 | Synth voice | 없음 |
| 56 | Orchestra hit | 없음 |
| 76 | Pan flute | 없음 |
| 77 | Blown bottle | 없음 |
| 78 | Shakuhachi | 단음 1개뿐 |
| 79 | Human whistle | 없음 |
| 107 | Shamisen | 없음 |
| 119 | Synth drum | 없음 |
| 125 | Telephone ring | 없음 |
| 126 | Helicopter | 실제 녹음 없음(레트로 게임 효과음뿐) |
| 127 | Applause | 실제 녹음 없음(AI 생성물뿐) |

드럼 키(GM 번호): 27 High Q, 29 Scratch push, 30 Scratch pull, 31 Sticks, 32 Square click, 33 Metronome click, 34 Metronome bell, 52 Chinese cymbal, 85 Castanets, 86 Mute surdo, 87 Open surdo.

v1.11에서 실제 녹음으로 바꾼 음색: 22 Accordion, 39 Synth bass 1, 40 Synth bass 2, 51 Synth strings 1, 52 Synth strings 2, 63 Synth brass 1, 64 Synth brass 2, 105 Sitar, 106 Banjo, 110 Bagpipe, 112 Shehnai, 113 Tinkle bell, 115 Steel drum, 121 Fret noise, 122 Breath noise, 124 Bird tweet, 128 Gunshot. 24 Bandoneon은 아코디언 녹음과 사운드폰트의 혼합입니다.
39·40·51·52·63·64번은 FreePats가 소프트웨어 신스로 만든 소리를 분석한 것이라, 신스 악기의 실제 녹음은 아닙니다.

## 2. 실제 녹음과 사운드폰트를 섞은 음색
실제 녹음이 가까이 있는 음에서는 녹음을 쓰고, 근처 녹음이 2개 미만인 음에서만 사운드폰트가 보충합니다. 음역 끝이나 녹음이 드문 건반이 해당합니다.

4 Honky-tonk upright, 5 Rhodes electric piano, 6 FM electric piano, 7 French harpsichord, 10 Glockenspiel, 12 Vibraphone, 13 Marimba, 14 Xylophone, 15 Tubular bells, 20 Pipe church organ, 23 Hohner harmonica, 25 Nylon guitar, 26 Steel guitar, 27 Jazz guitar, 28 Clean electric guitar, 29 Palm muted guitar, 30 Overdriven guitar, 31 Distortion guitar, 33 Upright bass, 34 Fingered bass, 35 Picked bass, 41 Solo violin, 42 Viola, 43 Cello, 44 Contrabass, 45 Tremolo strings, 46 Pizzicato strings, 47 Concert harp, 48 Timpani, 49 String ensemble, 50 Slow string ensemble, 57 Trumpet, 58 Tenor trombone, 59 Tuba, 60 Harmon muted trumpet, 61 French horn, 65 Soprano sax, 66 Alto sax, 67 Tenor sax, 68 Baritone sax, 69 Oboe, 71 Bassoon, 72 Bb clarinet, 73 Piccolo, 74 Concert flute, 75 Alto recorder, 80 Ocarina, 109 Kenyan kalimba

드럼은 거의 모두 Virtuosity Drums·VCSL·SM Drums 녹음이고, 녹음이 부족한 키만 사운드폰트가 보충합니다.

## 3. 사운드폰트를 쓰지 않은 음색
- 1·2·3번 피아노: 전용 엔진(Salamander, Splendid, VCSL 그랜드, CP80)
- 8, 9, 21, 36, 37, 38, 53, 54, 62, 70, 108, 111번: 실제 녹음만(녹음이 하나라도 있으면 사운드폰트 안 씀)
- 81~104번: 합성 설계(분석 자료 없음)
- 114, 116, 117, 118, 120, 123번: 실제 녹음(VCSL·VSCO)

주의: 2번 목록의 "보충"은 설정에서 읽은 규칙입니다. 음마다 실제로 몇 개가 쓰였는지는 데이터에 기록하지 않았습니다.
