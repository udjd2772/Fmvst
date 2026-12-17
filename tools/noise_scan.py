import numpy as np, re
SR=48000
names={}
for line in open('/home/claude/fmvst/tools/build_gm.py'):
    m=re.match(r"\s*(\d+): P\('([^']+)'",line)
    if m: names[int(m.group(1))]=m.group(2)
sf={11,16,17,18,19,32,55,56,76,77,78,79,107,119,125,126,127}
def hz(n): return 440*2**((n-69)/12)
rows=[]
for prog in range(112):          # pitched families (GM 1-112); percussion/effects judged separately
    res=[]
    for note in (48,60,72):
        x=np.fromfile(f'scanout/p{prog}_{note}.f32',dtype=np.float32)
        seg=x[int(.3*SR):int(1.3*SR)]
        if np.sqrt(np.mean(seg**2))<1e-4: continue
        N=1<<15; seg=seg[:N]*np.hanning(min(len(seg[:N]),N))
        sp=np.abs(np.fft.rfft(seg,N))**2; f=np.fft.rfftfreq(N,1/SR)
        f0=hz(note); band=(f>150)&(f<9000)
        tonal=np.zeros_like(f,bool)
        for k in range(1,int(9000/f0)+1):
            tonal|=np.abs(f-k*f0)<f0*.04
        res.append(sp[band&~tonal].sum()/sp[band].sum())
    if res: rows.append((prog+1,names.get(prog+1,'?'),np.mean(res)))
print('GM  이름                         하모닉 사이 에너지 비율(클수록 쉬익)  SF전용')
for r in sorted(rows,key=lambda r:-r[2])[:32]:
    print('%3d %-28s %5.0f%%   %s'%(r[0],r[1][:28],r[2]*100,'SF' if r[0] in sf else ''))
