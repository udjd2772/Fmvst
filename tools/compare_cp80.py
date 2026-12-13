#!/usr/bin/env python3
"""Compare rendered CP80 notes with the recordings.
Usage: python3 -I tools/compare_cp80.py <probe dir> <CP80 dir> [plot.png]"""
import glob, os, subprocess, sys
import numpy as np
SR = 48000

def trim(x):
    return x[max(0, int(np.argmax(np.abs(x) > .04 * np.abs(x[:SR]).max())) - 48):]

def bands(x):
    seg = x[:SR]; P = np.abs(np.fft.rfft(seg)) ** 2; f = np.fft.rfftfreq(len(seg), 1/SR)
    edges = 25 * 2 ** (np.arange(29) / 3)
    e = np.array([P[(f >= a) & (f < b)].sum() for a, b in zip(edges[:-1], edges[1:])])
    return 10*np.log10(e / e.sum() + 1e-12), e / e.sum()

def env(x, n):
    hop = SR // 50
    return np.array([20*np.log10(np.sqrt(np.mean(x[i:i+hop]**2)) + 1e-6) for i in range(0, n - hop, hop)])

def main(probe, folder, plot=None):
    spec, envelope, corr, pairs = [], [], [], []
    for note in (27, 42, 50, 60, 68, 76, 85, 91):
        for vel, layer in ((66, 'MP'), (116, 'FF')):
            paths = glob.glob(f'{folder}/Samples/{note:03d}-*-{layer}.flac')
            if not paths: continue
            raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', paths[0], '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'],
                                 capture_output=True, check=True).stdout
            x = trim(np.frombuffer(raw, np.float32).astype(float))
            y = trim(np.fromfile(f'{probe}/cp{note}v{vel}.f32', np.float32).astype(float))
            n = min(len(x), len(y), 3*SR)
            (dx, wx), (dy, wy) = bands(x), bands(y)
            w = (wx + wy) / 2
            s = float(np.sum(w * np.abs(dx - dy)) / w.sum())
            ex, ey = env(x, n), env(y, n)
            e = float(np.mean(np.abs((ex - ex.max()) - (ey - ey.max()))))
            # waveform match of the first 100 ms, allowing a few ms of offset
            a, b = x[:SR//10], y[:SR//10]
            c = np.fft.irfft(np.fft.rfft(a, 1 << 14) * np.conj(np.fft.rfft(b, 1 << 14)))
            c = float(np.concatenate([c[:200], c[-200:]]).max() / (np.linalg.norm(a) * np.linalg.norm(b)))
            spec.append(s); envelope.append(e); corr.append(c)
            print(f'{note:3d} {layer:>2}: spectrum {s:4.1f} dB  envelope {e:4.1f} dB  attack waveform correlation {c:.2f}')
            if layer == 'FF' and note in (42, 60, 76): pairs.append((note, x[:n], y[:n]))
    print(f'MEAN spectrum {np.mean(spec):.2f} dB, envelope {np.mean(envelope):.2f} dB, waveform correlation {np.mean(corr):.2f}')
    if plot:
        import matplotlib; matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(len(pairs), 3, figsize=(15, 9))
        for row, (note, x, y) in enumerate(pairs):
            for col, (name, sig) in enumerate((('recording', x), ('Fmvst', y))):
                ax[row, col].specgram(sig / np.abs(sig).max(), NFFT=2048, Fs=SR, noverlap=1536, vmin=-130, vmax=-30)
                ax[row, col].set_ylim(0, 8000); ax[row, col].set_title(f'{note} {name}')
            t = np.arange(int(.03*SR)) / SR * 1000
            ax[row, 2].plot(t, x[:len(t)] / np.abs(x[:len(t)]).max(), lw=.8, label='recording')
            ax[row, 2].plot(t, y[:len(t)] / np.abs(y[:len(t)]).max(), lw=.8, label='Fmvst')
            ax[row, 2].set_title('first 30 ms'); ax[row, 2].legend()
        plt.tight_layout(); plt.savefig(plot, dpi=80)

if __name__ == '__main__':
    main(*sys.argv[1:])
