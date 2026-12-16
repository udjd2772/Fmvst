# 분석에 쓴 음원
플러그인에는 오디오가 들어 있지 않고, 아래 자료를 분석한 수치만 들어 있습니다.

| 자료 | 용도 | 라이선스 |
|---|---|---|
| [Salamander Grand Piano v3](https://github.com/sfzinstruments/SalamanderGrandPiano), Alexander Holm | 1·2번 | CC BY 3.0 |
| [Splendid Grand Piano](https://github.com/sfzinstruments/SplendidGrandPiano), AKAI | 1번 (Salamander와 혼합) | 퍼블릭 도메인 |
| [CP80](https://github.com/sfzinstruments/GregSullivan.E-Pianos), Greg Sullivan | 3번 | CC BY 3.0 |
| [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS), S. Christian Collins | 4번~, 드럼 | GeneralUser GS License v2.0 |
| [FluidR3 GM](https://github.com/Jacalz/fluid-soundfont), Frank Wen | 4번~, 드럼 | MIT |
| [VSCO 2 CE](https://github.com/sgossner/VSCO-2-CE) | 관현악기 | CC0 |
| [VCSL](https://github.com/sgossner/VCSL) | 각종 악기·타악기 | CC0 |
| [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums) | 드럼·타악기 | CC0 |
| [Meta Open Sound](https://github.com/facebookincubator/Meta-open-sound) | 25·26번 | CC0 |
| [FreePats](https://freepats.zenvoid.org/): Spanish Classical Guitar, FSBS Electric Guitar, YR Bass | 25·27·28·34·35번 | CC0 |
| [Karoryfer](https://github.com/sfzinstruments): Shinyguitar, Emilyguitar, Meatbass, Pastabass, Growlybass, Weresax, Bear Sax | 27·28·33~35·66·68번 | CC0 |
| [VCSL](https://github.com/sgossner/VCSL) Steinway B·Kawai 그랜드 | 1·2번 (70% 혼합) | CC0 |
| [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d), J. Learman | 5번 | 샘플 CC BY |
| [Wurlitzer EP200](https://github.com/sfzinstruments/GregSullivan.E-Pianos), Greg Sullivan | 5번 | CC BY 3.0 |
| Karoryfer [Black and Blue Basses](https://github.com/sfzinstruments/karoryfer.black-and-blue-basses), [Fashionbass](https://github.com/sfzinstruments/karoryfer.fashionbass), [Swagbass](https://github.com/sfzinstruments/karoryfer.swagbass) | 34·36~38번 | 각 저장소의 LICENSE |
| [SM Drums](https://github.com/sfzinstruments/SMDrums) | 드럼 | 저장소에 라이선스 파일이 없음 (재배포 전 확인 필요) |
| Karoryfer [Big Rusty Drums](https://github.com/sfzinstruments/karoryfer.big-rusty-drums), [Swirly Drums](https://github.com/sfzinstruments/karoryfer.swirly-drums), [Frankensnare](https://github.com/sfzinstruments/karoryfer.frankensnare) | 드럼 | 각 저장소의 LICENSE |
| [Sonatina Symphonic Orchestra](https://github.com/peastman/sso), Peter Eastman 편집 (원 제작 Mattias Westlund 외) | 9·20·21·47·53·54·70번과 연주법 변형(20) | Creative Commons Sampling Plus 1.0 (저장소 LICENSE 참조) |

GeneralUser GS의 라이선스 문서는 일부 샘플의 원출처를 확신할 수 없다고 밝히고 있습니다. 상업 배포 전에 확인하세요.

VSCO 2 CE·VCSL을 음색별로 어디에 썼는지는 `tools/build_gm.py`의 `PROGRAMS`, `ADD`, `REPLACE`, `SHOTS`, `DETECT`, `EXTRA`에 있습니다.

## v1.11에서 사운드폰트를 대신한 음원
| 자료 | 용도 | 라이선스 |
|---|---|---|
| [FreePats](https://github.com/freepats) Synth Bass 1·2, Synth Strings 1·2, Synth Brass 1·2 | 39·40·51·52·63·64번 (ZynAddSubFX·Yoshimi로 만든 신스 소리를 분석) | CC0 |
| [FreePats Button Accordion HN](https://github.com/freepats/button-accordion-HN), Jeff Stauffer 녹음 | 22번, 24번(사운드폰트와 혼합) | CC0 |
| [FreePats Bagpipe](https://github.com/freepats/bagpipe), Gilles Sadowski 녹음 | 110번 | CC0 |
| [Discord GM Bank](https://github.com/sfzinstruments/Discord-SFZ-GM-Bank): Sitar, Shanai (Dr. Narayan Bhagawan Raikar), 2-reed bagpipe | 105·112·110번 | CC0 (각 파일 설명 참고) |
| [ganjo](https://github.com/sfzinstruments/ganjo) | 106번 | CC0 |
| [jSteelDrum](https://github.com/sfzinstruments/jlearman.SteelDrum), Jeff Learman | 115번 | 저장소 LICENSE 참고 |
| VCSL Hand Chimes | 113번 | CC0 |
| Karoryfer Emilyguitar 연주 잡음 | 121번 | CC0 |
| [Meta Open Sound](https://github.com/facebookincubator/Meta-open-sound) 호흡·숲속 새소리 | 122·124번 | CC0 |
| [sound-effects-library-weapons](https://github.com/PanderMusubi/sound-effects-library-weapons) (Still North Media), PPSh 녹음 | 128번 | CC0 |

`Robj1925/free-sfx-library`의 applause.wav는 AI로 생성한 소리라서 쓰지 않았습니다. 127번 Applause는 사운드폰트 그대로입니다.
