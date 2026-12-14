"""Analyse recordings into the model of src/spectral/Spectral.h and combine several sources."""
import subprocess
import numpy as np
from scipy import signal

SR = 48000
NF, NB, NP = 24, 20, 48
TIMES = np.array([0, .004, .009, .016, .026, .040, .060, .090, .13, .19, .27, .38,
                  .52, .70, .95, 1.3, 1.75, 2.3, 3.0, 3.9, 5.0, 6.2, 7.5, 9.0])
RATIO = (15000 / 45) ** (1 / (NB - 1))
CENTRES = 45 * RATIO ** np.arange(NB)
EDGES = np.concatenate([CENTRES / RATIO ** .5, [CENTRES[-1] * RATIO ** .5]])
FLOOR = -120.0

def load(path, seconds=10):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-t', str(seconds), '-f', 'f32le', '-ac', '1',
                          '-ar', str(SR), '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(float)

def trim(x):
    if x is None or len(x) < 256 or np.abs(x).max() < 1e-5: return None
    env = np.abs(x)
    start = max(0, int(np.argmax(env > .02 * env.max())) - 24)
    x = x[start:]
    quiet = np.nonzero(np.abs(x) > 2e-4 * np.abs(x).max())[0]
    return x[:quiet[-1] + 1] if len(quiet) else None

def db(a):
    return 20 * np.log10(np.maximum(a, 1e-6))

def window_length(t, f0):
    n = 512 if t < .012 else 2048 if t < .1 else 4096
    if f0 > 0:
        while n < 3.5 * SR / f0 and n < 8192: n *= 2
    return n

def peak_near(mag, hz_per_bin, f, half):
    lo, hi = max(1, int((f - half) / hz_per_bin)), min(len(mag) - 2, int(np.ceil((f + half) / hz_per_bin)))
    if hi < lo: return 0.0, f
    k = lo + int(np.argmax(mag[lo:hi+1]))
    a, b, c = mag[k-1], mag[k], mag[k+1]
    d = 0.5 * (a - c) / (a - 2*b + c) if abs(a - 2*b + c) > 1e-20 else 0.0
    d = float(np.clip(d, -.5, .5))
    return b - .25 * (a - c) * d, (k + d) * hz_per_bin

def harmonic_partials(x, f_nom):
    """f0 and partial frequencies (slightly stretched harmonics)."""
    seg = x[int(min(.08, len(x) / SR / 4) * SR):][:1 << 15]
    mag = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18)); df = SR / (1 << 18)
    f0, B = f_nom, 0.0
    ns, fs, ws = [], [], []
    for n in range(1, NP + 1):
        pred = n * f0 * np.sqrt(1 + B*n*n)
        if pred > 12000: break
        a, f = peak_near(mag, df, pred, min(.25 * f0, .012 * pred + 1.5))
        local = np.median(mag[int(max(1, (pred - f0/2)/df)):int((pred + f0/2)/df) + 2])
        if a < 6 * local: continue
        ns.append(n); fs.append(f); ws.append(np.sqrt(a))
        if len(ns) >= 3:
            m = np.array(ns, float); y = (np.array(fs) / m) ** 2
            slope, icpt = np.polyfit(m*m, y, 1, w=np.array(ws))
            if icpt > 0: f0, B = np.sqrt(icpt), float(np.clip(slope / icpt, 0, .002))
        else:
            f0 = fs[-1] / ns[-1]
    if abs(1200 * np.log2(f0 / f_nom)) > 80: f0, B = f_nom, 0.0
    freqs = [n * f0 * np.sqrt(1 + B*n*n) for n in range(1, NP + 1)]
    return f0, np.array([f for f in freqs if f < 16000])

def mode_partials(x, count):
    """Strongest resonances of an inharmonic sound."""
    seg = x[:SR // 2]
    mag = np.abs(np.fft.rfft(seg * np.hanning(2 * len(seg))[len(seg):], 1 << 17)); df = SR / (1 << 17)
    idx, _ = signal.find_peaks(mag, distance=max(1, int(18 / df)))
    idx = [i for i in idx if 30 < i * df < 15000]
    # keep resonances that stand out from their surroundings
    smooth = signal.medfilt(mag, 301)
    idx = [i for i in idx if mag[i] > 3 * smooth[i] and mag[i] > .004 * mag.max()]
    idx = sorted(idx, key=lambda i: -mag[i])[:count]
    return np.sort(np.array([i * df for i in idx]))

def envelopes(x, freqs, f0, drum):
    """Amplitude of every partial and RMS of the remaining noise per band, on the common time grid."""
    np_, amp, noise = len(freqs), np.zeros((len(freqs), NF)), np.zeros((NB, NF))
    track = np.zeros(NF)
    dur = len(x) / SR
    hop_rms = lambda a, b: np.sqrt(np.mean(x[a:b] ** 2)) if b > a else 0.0
    last = 0
    for k, t in enumerate(TIMES):
        if t > dur - .008 and k > 2: break
        last = k
        N = window_length(t, f0)
        start = max(0, int(t * SR) - N // 2)
        seg = x[start:start + N]
        w = np.hanning(N)[:len(seg)] if start > 0 else np.hanning(N)
        if start == 0:
            seg = np.pad(x[:N], (0, max(0, N - len(x))))
            w = np.ones(N); w[-N // 4:] = np.hanning(N // 2)[-N // 4:]; w[:8] = np.linspace(0, 1, 8)
        elif len(seg) < N:
            seg = np.pad(seg, (0, N - len(seg))); w = np.hanning(N)
        nfft = max(8192, 2 * N)
        X = np.fft.rfft(seg * w, nfft); mag = np.abs(X); df = SR / nfft
        wsum = w.sum()
        # short windows localise the attack; correct the level with the local loudness
        fix = 1.0
        if t < .2:
            local = hop_rms(int(t * SR), min(len(x), int((t + max(.006, TIMES[k+1] - t)) * SR)))
            whole = np.sqrt(np.sum((seg * w) ** 2) / np.sum(w ** 2))
            fix = float(np.clip(local / (whole + 1e-12), .2, 2.0))
        mask = np.ones(len(mag), bool)
        lobe = (1.2 if drum else 2.0) * SR / N
        best = (0, 0)
        picked = [peak_near(mag, df, f, max(.7 * SR / N, .006 * f)) for f in freqs]
        shared = {}
        for _, fp in picked: shared[round(fp)] = shared.get(round(fp), 0) + 1
        for n, f in enumerate(freqs):
            a, fp = picked[n]
            amp[n, k] = 2 * a / wsum * fix / np.sqrt(shared[round(fp)])
            mask[max(0, int((f - lobe) / df)):int((f + lobe) / df) + 1] = False
            if n < 4 and a > best[0]: best = (a, fp / f)
        power = mag ** 2
        for b in range(NB):
            lo, hi = int(EDGES[b] / df), max(int(EDGES[b+1] / df), int(EDGES[b] / df) + 1)
            hi = min(hi, len(mag))
            if hi <= lo: continue
            free = mask[lo:hi]
            if free.mean() < .12: continue
            var = 2 * power[lo:hi][free].sum() / (nfft * np.sum(w ** 2)) * (hi - lo) / free.sum()
            noise[b, k] = np.sqrt(var) * fix
        track[k] = 1200 * np.log2(best[1]) if best[0] > 0 and best[1] > 0 else (track[k-1] if k else 0)
    return amp, noise, np.clip(track, -1270, 1270), last

def analyse(x, f_nom, harmonic, drum, sustained):
    """f_nom is the expected pitch in Hz (ignored for drums)."""
    x = trim(x)
    if x is None: return None
    if harmonic:
        hz, freqs = harmonic_partials(x, f_nom)
    else:
        hz = 0.0 if drum else f_nom
        freqs = mode_partials(x, 24 if drum else NP)
        if len(freqs) == 0: freqs = np.array([200.0 if drum else f_nom])
    amp, noise, track, last = envelopes(x, freqs, hz if harmonic else 0, drum)
    dur = len(x) / SR
    adb, ndb = db(amp), db(noise)
    if sustained:   # steady state: one representative value, held by the engine
        usable = [k for k in range(NF) if .45 <= TIMES[k] <= max(.5, min(len(x) / SR - .25, 3.9)) and k <= last]
        if usable:
            start = min(usable) + 3 if len(usable) > 4 else max(usable)
            for arr in (adb, ndb):
                arr[:, start:] = np.median(arr[:, usable], axis=1)[:, None]
            track[start:] = 0
            last = NF - 1
    if last < NF - 1:   # extrapolate the decay beyond the end of the recording
        for arr in (adb, ndb):
            ref = max(0, last - 4)
            slope = np.clip((arr[:, last] - arr[:, ref]) / max(TIMES[last] - TIMES[ref], .02), -200, -15)
            if dur < 1.0: slope = np.full_like(slope, -200.0)   # a short sound is over when its recording is
            for k in range(last + 1, NF):
                arr[:, k] = np.maximum(arr[:, last] + slope * (TIMES[k] - TIMES[last]), FLOOR)
        track[last+1:] = track[last]
    loud = np.sqrt(((10 ** (adb / 20)) ** 2).sum(0) / 2 + ((10 ** (ndb / 20)) ** 2).sum(0))
    scale = db(loud.max())
    if scale < -90: return None
    return {'hz': hz, 'freqs': freqs, 'amp': np.maximum(adb - scale, FLOOR), 'noise': np.maximum(ndb - scale, FLOOR),
            'pitch': track, 'vibrato': vibrato(x, hz) if harmonic and sustained else (0.0, 0.0)}

def vibrato(x, f0):
    """Rate (Hz) and depth (cents) of the pitch modulation of a sustained note."""
    if len(x) < int(1.2 * SR): return (0.0, 0.0)
    seg = x[int(.35 * SR):int(3.0 * SR)]
    n = int(min(5, max(1, 2500 // f0)))
    f = n * f0
    sos = signal.butter(4, [f * .93, min(f * 1.07, SR * .45)], 'bandpass', fs=SR, output='sos')
    y = signal.sosfiltfilt(sos, seg)
    phase = np.unwrap(np.angle(signal.hilbert(y)))
    inst = np.diff(phase) * SR / (2 * np.pi)
    inst = signal.resample_poly(inst[2000:-2000], 1, 240)   # 200 Hz
    if len(inst) < 100: return (0.0, 0.0)
    cents = 1200 * np.log2(np.clip(inst, f * .9, f * 1.1) / f)
    cents -= np.polyval(np.polyfit(np.arange(len(cents)), cents, 1), np.arange(len(cents)))
    S = np.abs(np.fft.rfft(cents * np.hanning(len(cents)), 4096)); fr = np.fft.rfftfreq(4096, 1/200)
    band = (fr > 3.5) & (fr < 8)
    k = np.argmax(S[band]); rate = float(fr[band][k]); depth = float(4 * S[band][k] / len(cents))
    total = np.std(cents)
    if depth < 3 or depth < .6 * total: return (0.0, 0.0)
    return (rate, min(depth, 45.0))

def combine(results, inharmonic):
    """Merge analyses of the same note from several instruments; the first one is the reference."""
    results = [r for r in results if r is not None]
    if not results: return None
    main = results[0]
    out = dict(main)
    if len(results) == 1: return out
    others = results[1:]
    noise = np.stack([r['noise'] for r in results])
    if inharmonic:
        out['noise'] = .7 * main['noise'] + .3 * np.mean([r['noise'] for r in others], axis=0)
        return out
    n = len(main['freqs'])
    amp = np.full((len(results), n, NF), np.nan)
    for i, r in enumerate(results):
        m = min(n, len(r['freqs']))
        amp[i, :m] = r['amp'][:m]
    amp = np.nanmedian(amp, axis=0)
    med_noise = np.median(noise, axis=0)
    attack = TIMES < .1
    amp[:, attack] = .6 * main['amp'][:, attack] + .4 * amp[:, attack]
    med_noise[:, attack] = .6 * main['noise'][:, attack] + .4 * med_noise[:, attack]
    out['amp'], out['noise'] = amp, med_noise
    rates = [r['vibrato'] for r in results if r['vibrato'][0] > 0]
    out['vibrato'] = main['vibrato'] if main['vibrato'][0] > 0 else (rates[0] if rates else (0.0, 0.0))
    return out

def normalise(r, target):
    a, n = 10 ** (r['amp'] / 20), 10 ** (r['noise'] / 20)
    loud = np.sqrt((a ** 2).sum(0) / 2 + (n ** 2).sum(0)).max()
    shift = db(target / (loud + 1e-12))
    r['amp'] = np.where(r['amp'] <= FLOOR + .5, FLOOR, r['amp'] + shift)
    r['noise'] = np.where(r['noise'] <= FLOOR + .5, FLOOR, r['noise'] + shift)
    return r

def code(a):
    return np.clip(np.round(2 * (a + 120)), 0, 255).astype(int)
