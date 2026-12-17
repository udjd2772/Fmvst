# 노이즈 점검

`tools/noise_scan.cpp`(음색 128개를 C2·C3·C4·C5 중 48·60·72번 건반으로 2초씩 렌더링)와 `tools/noise_scan.py`(분석)로 만듭니다.
각 음에서 하모닉 주변(±4%)을 뺀 나머지, 즉 "하모닉 사이 에너지"가 150~9000 Hz 전체에서 차지하는 비율을 재서 큰 순서로 보여 줍니다. GM 1~112번만 봅니다.

주의할 점
- 종·글로켄·팀파니처럼 원래 하모닉이 아닌 악기는 비율이 높은 게 정상입니다.
- 이 수치는 "쉬익" 소리를 직접 재는 것이 아니라 후보를 좁히는 용도입니다. 귀로 확인한 것은 아닙니다.
- SF 표시는 사운드폰트만 쓴 음색입니다(실제 녹음 없음).

현재 빌드(v1.16)의 결과:

```
GM  이름                         하모닉 사이 에너지 비율(클수록 쉬익)  SF전용
 15 Tubular bells                   94%   
 56 Orchestra hit                   91%   SF
 48 Timpani                         49%   
 80 Ocarina                         48%   
 19 Rock organ with rotary          45%   SF
 98 ?                               44%   
 10 Glockenspiel                    41%   
 18 Percussive organ                41%   SF
 29 Palm muted guitar               38%   
 87 Fifths lead                     36%   
106 ?                               35%   
109 Kenyan kalimba                  35%   
 45 Tremolo strings                 34%   
 32 Guitar harmonics                34%   SF
 17 Hammond drawbar organ           33%   SF
  9 Celesta                         31%   
 79 Human whistle                   30%   SF
104 ?                               29%   
 53 Choir aahs                      28%   
 42 Viola                           22%   
102 ?                               22%   
 88 ?                               21%   
 94 ?                               21%   
 97 Rain (synth FX)                 18%   
 14 Xylophone                       17%   
 13 Marimba                         17%   
 22 Accordion                       14%   
 86 ?                               11%   
 16 Hammered dulcimer               11%   SF
 41 Solo violin                     11%   
 24 Bandoneon                       10%   
 66 Alto saxophone                  10%   
```

합창(53번)은 원본 녹음(Sonatina Chorus)과 같은 방법으로 비교했습니다.
3~9 kHz의 에너지 비율은 수정 전 렌더링 2.3 / 1.7 / 1.1 %(C3 / C4 / C5), 수정 후 1.5 / 1.0 / 0.8 %, 녹음 0.3~2.2 %입니다.
