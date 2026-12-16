#!/usr/bin/env python3
"""Compare tests/piano_probe output with the reference recordings.
Usage: python3 -I tools/compare_piano.py <probe dir> <Samples dir> [plot.png]"""
import subprocess, sys
import numpy as np

SR = 48000
NOTES = {24: 'C1', 36: 'C2', 48: 'C3', 60: 'C4', 63: 'D#4', 72: 'C5', 84: 'C6', 96: 'C7'}
VEL = {30: 4, 94: 12, 126: 16}

def trim(x):
    env = np.abs(x).max(axis=1)
    return x[max(0, int(np.argmax(env > .05 * env[:SR].max())) - 96):]

def ref(folder, note, layer):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', f'{folder}/{NOTES[note]}v{layer}.flac', '-t', '8',
                          '-f', 'f32le', '-ac', '2', '-ar', str(SR), '-'], capture_output=True, check=True).stdout
    return trim(np.frombuffer(raw, np.float32).reshape(-1, 2))

def bands(x):
    seg = x[:SR].mean(axis=1)
    P = np.abs(np.fft.rfft(seg)) ** 2; f = np.fft.rfftfreq(len(seg), 1/SR)
    edges = 25 * 2 ** (np.arange(29) / 3)
    e = np.array([P[(f >= a) & (f < b)].sum() for a, b in zip(edges[:-1], edges[1:])])
    return 10*np.log10(e / e.sum() + 1e-12), e / e.sum()

def decay(x):
    out = []
    for t in (.02, .25, 1, 2, 4, 6):
        s = x[int(t*SR):int((t+.1)*SR)]
        out.append(20*np.log10(np.sqrt(np.mean(s**2)) + 1e-9))
    return np.array(out) - out[0]

def main(probe, folder, plot=None):
    spec_err, early, level, pairs = [], [], [], {}
    for note in NOTES:
        for vel, layer in VEL.items():
            y = trim(np.fromfile(f'{probe}/n{note}v{vel}.f32', np.float32).reshape(-1, 2))
            x = ref(folder, note, layer)
            (dx, wx), (dy, wy) = bands(x), bands(y)
            w = (wx + wy) / 2
            s = float(np.sum(w * np.abs(dx - dy)) / w.sum())
            d = decay(y) - decay(x)
            lv = 20*np.log10(np.abs(y[:SR]).max() / np.abs(x[:SR]).max())
            spec_err.append(s); early.append(np.abs(d[1:4]).mean()); level.append(lv)
            print(f'{NOTES[note]:>3} v{vel:<3} spectrum {s:5.1f} dB  decay diff ' + ' '.join(f'{v:+5.1f}' for v in d[1:]) + f'  level {lv:+5.1f}')
            if vel == 94: pairs[note] = (x, y)
    print(f'MEAN spectrum error {np.mean(spec_err):.2f} dB, decay error up to 2 s {np.mean(early):.2f} dB, level spread {np.std(level):.1f} dB')
    if plot:
        import matplotlib; matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(3, 2, figsize=(13, 10))
        for row, note in enumerate((36, 60, 84)):
            for col, (name, sig) in enumerate(zip(('recording', 'Fmvst'), pairs[note])):
                ax[row, col].specgram(sig[:4*SR].mean(axis=1) / np.abs(sig).max(), NFFT=4096, Fs=SR, noverlap=3072, vmin=-140, vmax=-30)
                ax[row, col].set_ylim(0, 8000 if note < 84 else 14000); ax[row, col].set_title(f'{NOTES[note]} {name}')
        plt.tight_layout(); plt.savefig(plot, dpi=90)

if __name__ == '__main__':
    main(*sys.argv[1:])
