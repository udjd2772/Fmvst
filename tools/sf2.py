"""Minimal SoundFont 2/3 reader that renders single notes (enough for analysis)."""
import struct, subprocess
import numpy as np

class SoundFont:
    def __init__(self, path, sr=48000):
        data = open(path, 'rb').read()
        self.sr = sr
        chunks = {}
        def walk(start, end):
            while start + 8 <= end:
                tag, size = data[start:start+4], struct.unpack_from('<I', data, start+4)[0]
                if tag == b'LIST': walk(start + 12, start + 8 + size)
                else: chunks[tag.decode()] = (start + 8, size)
                start += 8 + size + (size & 1)
        walk(12, len(data))
        def table(tag, fmt):
            o, n = chunks[tag]; size = struct.calcsize(fmt)
            return [struct.unpack_from(fmt, data, o + i*size) for i in range(n // size)]
        self.phdr = table('phdr', '<20sHHHIII'); self.pbag = table('pbag', '<HH'); self.pgen = table('pgen', '<Hh')
        self.inst = table('inst', '<20sH'); self.ibag = table('ibag', '<HH'); self.igen = table('igen', '<Hh')
        self.shdr = table('shdr', '<20sIIIIIBbHH')
        o, n = chunks['smpl']
        self.smpl = data[o:o+n]
        self.cache = {}

    def sample(self, sid):
        if sid in self.cache: return self.cache[sid]
        name, start, end, ls, le, rate, root, corr, link, kind = self.shdr[sid]
        if kind & 0x10:   # SF3: ogg vorbis, byte offsets
            raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', '-', '-f', 'f32le', '-ac', '1', '-'],
                                 input=self.smpl[start:end], capture_output=True).stdout
            x = np.frombuffer(raw, np.float32).astype(float)
        else:
            x = np.frombuffer(self.smpl[start*2:end*2], np.int16).astype(float) / 32768
            ls, le = ls - start, le - start
        self.cache[sid] = (x, ls, le, rate, root, corr)
        return self.cache[sid]

    def _zones(self, bags, gens, first, last, terminal):
        zones, common = [], {}
        for b in range(first, last):
            g = {}
            for k in range(bags[b][0], bags[b+1][0]):
                op, amount = gens[k]; g[op] = amount
            if terminal in g: zones.append({**common, **g})
            elif not zones: common = g
        return zones

    @staticmethod
    def _matches(z, key, vel):
        for op, value in ((43, key), (44, vel)):
            if op in z:
                u = z[op] & 0xffff
                if not (u & 0xff) <= value <= (u >> 8): return False
        return True

    def preset_zones(self, bank, program):
        for i, p in enumerate(self.phdr[:-1]):
            if p[1] == program and p[2] == bank:
                return self._zones(self.pbag, self.pgen, p[3], self.phdr[i+1][3], 41)
        return []

    def note(self, bank, program, key, vel, hold, tail=0.0):
        """Mono render of one note: held for `hold` seconds."""
        sr = self.sr
        out = np.zeros(int((hold + tail) * sr))
        used = 0
        for pz in self.preset_zones(bank, program):
            if not self._matches(pz, key, vel): continue
            i = pz[41]
            for z in self._zones(self.ibag, self.igen, self.inst[i][1], self.inst[i+1][1], 53):
                if not self._matches(z, key, vel): continue
                add = lambda op, d=0: z.get(op, d) + pz.get(op, 0)
                x, ls, le, rate, root, corr = self.sample(z[53] & 0xffff)
                if len(x) < 32: continue
                if z.get(58, -1) >= 0: root = z[58]
                cents = (key - root) * add(56, 100) + add(51) * 100 + add(52) + corr
                step = 2 ** (cents / 1200) * rate / sr
                pos = np.arange(len(out)) * step + (z.get(0, 0) + z.get(4, 0) * 32768)
                loop = z.get(54, 0) & 3
                a = ls + z.get(2, 0) + z.get(45, 0) * 32768; b = le + z.get(3, 0) + z.get(50, 0) * 32768
                if loop in (1, 3) and b - a > 8:
                    pos = np.where(pos >= b, a + np.mod(pos - a, b - a), pos)
                y = np.interp(pos, np.arange(len(x)), x, right=0.0)
                sec = lambda tc: 2 ** (tc / 1200)
                attack = sec(add(34, -12000)); held = sec(add(35, -12000)); decay = sec(add(36, -12000))
                sustain = min(max(add(37, 0), 0), 1440) / 10.0      # dB below peak
                t = np.arange(len(out)) / sr
                level_db = -np.minimum(np.maximum(t - attack - held, 0) * 100.0 / max(decay, .001), sustain)
                env = np.clip(t / max(attack, .001), 0, 1) * 10 ** (level_db / 20)
                release = max(sec(add(38, -12000)), .02)
                env = np.where(t > hold, env * 10 ** (-np.maximum(t - hold, 0) * 100 / release / 20), env)
                y *= env * 10 ** (-max(add(48), 0) * .04 / 20)
                fc = add(8, 13500)
                if fc < 13000:
                    from scipy import signal
                    hz = min(8.176 * 2 ** (fc / 1200), sr * .45)
                    y = signal.sosfilt(signal.butter(2, max(hz, 40), fs=sr, output='sos'), y)
                out += y
                used += 1
        return out if used else None
