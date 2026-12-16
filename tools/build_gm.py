#!/usr/bin/env python3
"""Generate src/data/*.cpp: GM programs and drum kit fitted to several sample sets.

  python3 -I tools/build_gm.py <lib dir> <out dir> drums|<program 1..128> ...
<lib dir> holds gugs/ fluid/ vsco/ vcsl/ vdrums/ (git clones, see tools/SOURCES.md)."""
import json, os, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fmvstlib as L
import sf2

LIB = OUT = None
FONTS = {}
def font(name):
    if name not in FONTS:
        FONTS[name] = sf2.SoundFont(os.path.join(LIB, {'gugs': 'gugs/GeneralUser-GS.sf2', 'fluid': 'fluid/SF3/FluidR3.sf3'}[name]))
    return FONTS[name]

# ---------------------------------------------------------------- programs
# program: (instrument analysed, kind S=sustained D=decaying O=one shot, partials H=harmonic I=modes,
#           release s, stereo width, low key, high key, real recordings [(library, folder)])
def P(name, kind='S', mode='H', rel=.25, width=.15, lo=36, hi=96, real=(), fx=None, share=None):
    return dict(name=name, kind=kind, mode=mode, release=rel, width=width, lo=lo, hi=hi, real=list(real), fx=fx, share=share,
                only=False, shots=[], detect=[])
V, C = 'vsco', 'vcsl'
S = 'sso'              # Sonatina Symphonic Orchestra
PROGRAMS = {
 4: P('Honky-tonk upright', 'D', lo=28, hi=96, real=[(C, 'Upright Piano, Knight/Sustains')]),
 5: P('Rhodes electric piano', 'D', lo=28, hi=96, real=[('jr', 'jRhodes3d-mono/'), ('gs', 'Wurlitzer EP200/')], share=.3),
 6: P('FM electric piano (DX)', 'D', lo=28, hi=96, real=[(C, 'TX81Z/FM Piano')]),
 7: P('French harpsichord', 'D', rel=.12, lo=36, hi=88, real=[(C, 'Harpsichord, French/Sustains')]),
 8: P('Hohner Clavinet', 'D', rel=.08, lo=28, hi=88),
 9: P('Celesta', 'O', 'I', .5, lo=60, hi=100),
 10: P('Glockenspiel', 'O', 'I', 1.0, lo=72, hi=108, real=[(C, 'Struck Idiophones/Glockenspiel'), (V, 'Percussion/Glock')]),
 11: P('Music box', 'O', 'I', 1.0, lo=60, hi=96),
 12: P('Vibraphone', 'D', 'I', .5, .3, 48, 92, real=[(C, 'Vibraphone/Hard Mallets'), (C, 'Vibraphone/Soft Mallets')]),
 13: P('Marimba', 'O', 'I', .3, lo=40, hi=92, real=[(C, 'Struck Idiophones/Marimba'), (V, 'Percussion/Marimba')]),
 14: P('Xylophone', 'O', 'I', .2, lo=60, hi=100, real=[(V, 'Percussion/Xylo'), (C, 'Xylophone/Medium Mallets'), (C, 'Xylophone/Hard Mallets')]),
 15: P('Tubular bells', 'O', 'I', 1.5, lo=55, hi=80, real=[(C, 'Tubular Bells 1'), (C, 'Tubular Bells 2')]),
 16: P('Hammered dulcimer', 'D', rel=.6, lo=48, hi=92),
 17: P('Hammond drawbar organ', rel=.08, lo=36, hi=96),
 18: P('Percussive organ', rel=.08, lo=36, hi=96),
 19: P('Rock organ with rotary', rel=.12, width=.5, lo=36, hi=96),
 20: P('Pipe church organ', rel=.6, width=.6, lo=36, hi=96, real=[(C, 'Pipe Organ/Loud')]),
 21: P('Reed organ / harmonium', rel=.2, lo=36, hi=92),
 22: P('Accordion', rel=.12, width=.3, lo=48, hi=92),
 23: P('Hohner harmonica', rel=.12, lo=48, hi=92, real=[(C, 'Harmonica-Hohner-Special20-C/Sustains/Normal')]),
 24: P('Bandoneon', rel=.12, width=.3, lo=48, hi=92),
 25: P('Nylon classical guitar', 'D', rel=.2, lo=40, hi=84, real=[('meta', 'meta-nylon-guitar/ogg/'), ('spanish', 'samples/')]),
 26: P('Steel acoustic guitar', 'D', rel=.2, lo=40, hi=84, real=[('meta', 'meta-steel-guitar/ogg/')]),
 27: P('Jazz archtop guitar', 'D', rel=.12, lo=40, hi=84, real=[('shiny', 'Samples/electric/'), ('emily', 'notes/'), ('fsbsj', 'samples/bridge/')]),
 28: P('Clean electric guitar', 'D', rel=.12, lo=40, hi=88, real=[('emily', 'notes/'), ('shiny', 'Samples/electric/'), ('fsbsc', 'samples/bridge/')]),
 29: P('Palm muted guitar', 'D', rel=.06, lo=40, hi=80, real=[('emily', 'notes/'), ('shiny', 'Samples/electric/')], fx='mute'),
 30: P('Overdriven guitar', 'S', rel=.12, lo=40, hi=84, real=[('emily', 'notes/'), ('shiny', 'Samples/electric/')], fx='drive'),
 31: P('Distortion guitar', 'S', rel=.12, lo=40, hi=84, real=[('emily', 'notes/'), ('shiny', 'Samples/electric/')], fx='distortion'),
 32: P('Guitar harmonics', 'D', rel=.5, lo=52, hi=92),
 33: P('Upright acoustic bass', 'D', rel=.15, lo=28, hi=64, real=[('meat', 'Samples/pizz/'), (V, 'Solo Contrabass/Pizz')]),
 34: P('Fingered electric bass', 'D', rel=.1, lo=28, hi=64, real=[('yr', 'samples/finger'), ('pasta', 'samples/fetuccine/'), ('growly', 'sustain/'), ('bb', 'darkblack/reg/')]),
 35: P('Picked electric bass', 'D', rel=.1, lo=28, hi=64, real=[('yr', 'samples/pick'), ('pasta', 'samples/linguine/')]),
 36: P('Fretless bass', 'D', rel=.12, lo=28, hi=64, real=[('swag', 'notes/')]),
 37: P('Slap bass (thumb)', 'D', rel=.08, lo=28, hi=64, real=[('fashion', 'notes/')]),
 38: P('Slap bass (pop)', 'D', rel=.08, lo=28, hi=64, real=[('bb', 'babyblue/reg/')]),
 39: P('Synth bass 1 (analog)', 'D', rel=.08, lo=24, hi=64),
 40: P('Synth bass 2', 'D', rel=.08, lo=24, hi=64),
 41: P('Solo violin', rel=.2, lo=55, hi=96, real=[(V, 'Solo Violin/Arco Vib')]),
 42: P('Viola', rel=.22, lo=48, hi=88, real=[(V, 'Viola Section/susvib')]),
 43: P('Cello', rel=.25, lo=36, hi=76, real=[(V, 'Cello Section/susvib')]),
 44: P('Contrabass', rel=.25, lo=28, hi=60, real=[(V, 'Solo Contrabass/SusVib')]),
 45: P('Tremolo strings', rel=.3, width=.7, lo=36, hi=92, real=[(V, 'Violin Section/Trem'), (V, 'Viola Section/trem'), (V, 'Cello Section/trem'), (V, 'Solo Violin/Trem')]),
 46: P('Pizzicato strings', 'O', rel=.15, width=.6, lo=40, hi=88, real=[(V, 'Violin Section/Pizz'), (V, 'Viola Section/pizz'), (V, 'Cello Section/pizzT'), (V, 'Solo Violin/Pizz')]),
 47: P('Concert harp', 'O', rel=1.0, width=.4, lo=36, hi=96, real=[(C, 'Concert Harp'), (V, 'Strings/Harp')]),
 48: P('Timpani', 'O', 'I', .6, .3, 36, 57, real=[(C, 'Timpani 1/Hit'), (V, 'Percussion/Timpani/'), (C, 'Timpani 2/Hit')]),
 49: P('String ensemble', rel=.45, width=.75, lo=36, hi=96, real=[(V, 'Violin Section/susVib'), (V, 'Viola Section/susvib'), (V, 'Cello Section/susvib')]),
 50: P('Slow string ensemble', rel=.8, width=.75, lo=36, hi=92, real=[(V, 'Violin Section/susVib'), (V, 'Viola Section/susvib'), (V, 'Cello Section/susvib')]),
 51: P('Synth strings 1', rel=.6, width=.8, lo=36, hi=96),
 52: P('Synth strings 2', rel=.9, width=.8, lo=36, hi=96),
 53: P('Choir aahs', rel=.45, width=.7, lo=43, hi=84),
 54: P('Voice oohs', rel=.35, width=.4, lo=43, hi=84),
 55: P('Synth voice', rel=.45, width=.6, lo=43, hi=84),
 56: P('Orchestra hit', 'O', 'I', .4, .7, 48, 72),
 57: P('Trumpet', rel=.12, lo=54, hi=86, real=[(V, 'Brass/Trumpet/sus')]),
 58: P('Tenor trombone', rel=.15, lo=40, hi=72, real=[(V, 'Tenor Trombone/sus')]),
 59: P('Tuba', rel=.18, lo=28, hi=58, real=[(V, 'Brass/Tuba/sus')]),
 60: P('Harmon muted trumpet', rel=.1, lo=54, hi=84, real=[(V, 'Trumpet/harmonM-sus')]),
 61: P('French horn', rel=.25, width=.3, lo=40, hi=77, real=[(V, 'F Horn/sus')]),
 62: P('Brass section', rel=.2, width=.7, lo=40, hi=84),
 63: P('Synth brass 1', rel=.2, width=.6, lo=36, hi=92),
 64: P('Synth brass 2', rel=.3, width=.6, lo=36, hi=92),
 65: P('Soprano saxophone', rel=.1, lo=56, hi=87, real=[(C, 'Saxello/Non-Vibrato')]),
 66: P('Alto saxophone', rel=.12, lo=49, hi=81, real=[('weresax', 'Samples/alto/')]),
 67: P('Tenor saxophone', rel=.14, lo=44, hi=76, real=[(C, 'Tenor Saxophone/Non-Vibrato')]),
 68: P('Baritone saxophone', rel=.15, lo=36, hi=69, real=[('bear', 'Samples/')]),
 69: P('Oboe', rel=.1, lo=58, hi=88, real=[(V, 'Woodwinds/Oboe/Sus')]),
 70: P('English horn', rel=.12, lo=52, hi=81),
 71: P('Bassoon', rel=.12, lo=34, hi=72, real=[(V, 'Bassoon/sus')]),
 72: P('Bb clarinet', rel=.12, lo=50, hi=88, real=[(V, 'Clarinet/susLong')]),
 73: P('Piccolo', rel=.1, lo=74, hi=103, real=[(V, 'Piccolo/Sus')]),
 74: P('Concert flute', rel=.15, lo=60, hi=96, real=[(V, 'Flute/susNV')]),
 75: P('Alto recorder', rel=.1, lo=65, hi=91, real=[(C, 'Baroque Alto Recorder/Sustain')]),
 76: P('Pan flute', rel=.2, lo=60, hi=91),
 77: P('Blown bottle', rel=.2, lo=48, hi=84),
 78: P('Shakuhachi', rel=.2, lo=55, hi=84),
 79: P('Human whistle', rel=.12, lo=60, hi=96),
 80: P('Ocarina', rel=.1, lo=60, hi=91, real=[(C, 'Ocarina, Typical/Sustains/Sus')]),
 81: P('Square lead synth', rel=.1, lo=36, hi=96), 82: P('Saw lead synth', rel=.12, width=.3, lo=36, hi=96),
 83: P('Calliope lead', rel=.12, lo=48, hi=96), 84: P('Chiff lead', rel=.12, lo=48, hi=96),
 85: P('Charang lead', rel=.1, lo=36, hi=92), 86: P('Voice lead', rel=.2, width=.4, lo=43, hi=88),
 87: P('Fifths lead', rel=.15, width=.4, lo=36, hi=92), 88: P('Bass and lead', rel=.12, lo=28, hi=92),
 89: P('New age pad', rel=1.3, width=.8, lo=36, hi=92), 90: P('Warm pad', rel=1.2, width=.8, lo=36, hi=92),
 91: P('Polysynth pad', rel=.5, width=.8, lo=36, hi=92), 92: P('Choir pad', rel=1.2, width=.8, lo=36, hi=88),
 93: P('Bowed glass pad', rel=1.2, width=.8, lo=36, hi=92), 94: P('Metallic pad', rel=1.2, width=.8, lo=36, hi=92),
 95: P('Halo pad', rel=1.8, width=.85, lo=36, hi=92), 96: P('Sweep pad', rel=1.5, width=.85, lo=36, hi=88),
 97: P('Rain (synth FX)', 'D', 'I', 1.0, .8, 36, 84), 98: P('Soundtrack (synth FX)', rel=1.5, width=.8, lo=36, hi=84),
 99: P('Crystal (synth FX)', 'D', 'I', 1.0, .7, 48, 96), 100: P('Atmosphere (synth FX)', 'D', rel=1.2, width=.7, lo=36, hi=88),
 101: P('Brightness (synth FX)', 'D', rel=1.0, width=.7, lo=36, hi=88), 102: P('Goblins (synth FX)', rel=1.5, width=.8, lo=36, hi=84),
 103: P('Echoes (synth FX)', 'D', rel=1.5, width=.8, lo=36, hi=88), 104: P('Sci-fi (synth FX)', rel=1.0, width=.7, lo=36, hi=88),
 105: P('Sitar', 'D', rel=.4, lo=48, hi=84), 106: P('Banjo', 'D', rel=.12, lo=48, hi=88),
 107: P('Shamisen', 'D', rel=.1, lo=48, hi=84), 108: P('Koto', 'D', rel=.5, lo=48, hi=92),
 109: P('Kenyan kalimba', 'O', 'I', .4, lo=55, hi=91, real=[(C, 'Kalimba, Kenya')]),
 110: P('Highland bagpipe', rel=.1, lo=48, hi=86), 111: P('Fiddle', rel=.12, lo=55, hi=93),
 112: P('Shehnai', rel=.1, lo=55, hi=88),
 113: P('Tinkle bell', 'O', 'I', .8, lo=72, hi=100), 114: P('Agogo bells', 'O', 'I', .4, lo=55, hi=84),
 115: P('Steel drum', 'O', 'I', .4, lo=52, hi=88), 116: P('Woodblock', 'O', 'I', .1, lo=55, hi=89),
 117: P('Taiko drum', 'O', 'I', .6, .3, 36, 72), 118: P('Melodic tom', 'O', 'I', .4, lo=36, hi=76),
 119: P('Synth drum', 'O', 'I', .4, lo=36, hi=76), 120: P('Reverse cymbal', 'S', 'I', .1, .6, 48, 72),
 121: P('Guitar fret noise', 'O', 'I', .1, lo=48, hi=72), 122: P('Breath noise', 'O', 'I', .2, lo=48, hi=72),
 123: P('Seashore', 'S', 'I', 1.5, .8, 48, 72), 124: P('Bird tweet', 'O', 'I', .3, .5, 60, 84),
 125: P('Telephone ring', 'S', 'I', .1, lo=60, hi=72), 126: P('Helicopter', 'S', 'I', .8, .5, 48, 72),
 127: P('Applause', 'S', 'I', 1.0, .9, 48, 72), 128: P('Gunshot', 'O', 'I', .5, .3, 48, 72),
}
# VSCO 2 CE / VCSL recordings added to a program (merged with what it already had) ...
ADD = {
 4: [(V, 'Keys/Upright Nr1')],
 7: [(C, 'Harpsichord, Italian/Sustains'), (C, 'Harpsichord, English/Sustains/Normal')],
 20: [(C, 'Renaissance Organ/Full'), (S, 'Samples/Organ/great-opendiapason8ft')],
 47: [(S, 'Samples/Harp/')],
 23: [(C, 'Harmonica-Hohner-Super64/Sustains/Normal')],
 44: [(V, 'Solo Contrabass/SusNV')],
 58: [(V, 'OldTrombone/Sustain')],
 60: [(V, 'Trumpet/straightM-sus')],
 69: [(V, 'Oboe/Vib')],
 74: [(V, 'Flute/susvib')],
 109: [(C, 'Kalimba, Tanzania')],
}
# ... and programs that had only GM sets before: the recording takes their place
REPLACE = {
 8: [(C, 'TX81Z/Clavisynth')],
 9: [(S, 'Samples/Celeste/')],
 21: [(S, 'Organ/swell-gedact8ft')],
 53: [(S, 'Samples/Chorus/')],
 54: [(S, 'chorus-female')],
 70: [(S, 'Cor Anglais/')],
 62: [(V, 'Brass/Trumpet/sus'), (V, 'OldTrombone/Sustain'), (V, 'F Horn/sus'), (V, 'Brass/Tuba/sus')],
 108: [(C, 'Dan Tranh/Normal')],
 111: [(V, 'Solo Violin/Arco Vib')],
}
# sound font only tones before: now other recordings (FreePats, Discord GM bank, jlearman, ganjo, VCSL, Meta, a CC0 sfx library)
FP = {
 22: [('acc', 'Button Accordion HN ')],
 39: [('sb1', 'samples/')], 40: [('sb2', 'samples/')],
 51: [('ss1', 'samples/')], 52: [('ss2', 'samples/')],
 63: [('br1', 'samples/')], 64: [('br2', 'samples/')],
 106: [('ganjo', 'Common/Banjo_Common')],
 110: [('bag', 'samples/'), ('disc', '110-Bagpipe/bagpipes_2reed')],
 113: [(C, 'Hand Chimes/sus_')],
 115: [('steel', 'flac/SteelDrum_')],
}
# a recording mixed with the sound font: no other instrument is as close
FP_ADD = {24: [('acc', 'Button Accordion HN ')]}
FP_SHOTS = {
 121: [('emily', 'noises/fingering', 60)],
 122: [('meta', 'HMNBrth_', 60)],
 124: [('meta', 'AMBForst_ForestBirds', 72)],
 128: [('wpn', 'ppsh_P_22P', 60)],
}
# unpitched or unnumbered recordings: (library, path regex, key at which the recording plays as recorded)
SHOTS = {
 114: [(C, 'Agogo Bells/Agogo_Low', 64), (C, 'Agogo Bells/Agogo_High', 72)],
 116: [(C, 'Woodblock/wood_click_', 74)],
 117: [(V, 'giant/sticks/EthnicLargeSticks_hit', 48)],
 118: [(C, 'Tom 2/Stick/TomL_HitS', 48), (C, 'Tom 1/Stick/TomH_HitS', 60)],
 120: [(C, 'Suspended Cymbal 1/susCymb1_hit_f|Suspended Cymbal 1/susCymb1_hit_mp|Suspended Cymbal 1/susCymb1_hit_pp', 60)],
 123: [(C, 'Ocean Drum/OceanDrum_Sus', 60)],
}
DETECT = {20: [(V, 'Keys/Organ/Loud/Rode_Man3Open')],      # pitched files without a note name
          105: [('disc', 'Sitar/Str\\d')], 112: [('disc', 'Shanai/Shn\\d')]}
# articulations (bank 3 of the variations): the same instrument played another way, from other recordings
ALT = {
 41: ('Solo violin, spiccato', 'D', [(V, 'Solo Violin/spic')]),
 42: ('Viola, spiccato', 'D', [(V, 'Viola Section/spic')]),
 43: ('Cello, spiccato', 'D', [(V, 'Cello Section/spic')]),
 44: ('Contrabass, spiccato', 'D', [(V, 'Solo Contrabass/Spic')]),
 57: ('Muted trumpet', 'S', [(V, 'Trumpet/straightM-sus')]),
 58: ('Trombone, staccato', 'D', [(V, 'Tenor Trombone/stac')]),
 61: ('Muted horn', 'S', [(V, 'F Horn/mute')]),
 62: ('Brass, staccato', 'D', [(V, 'Trumpet/stac'), (V, 'Tenor Trombone/stac'), (V, 'F Horn/stac')]),
 69: ('Oboe, staccato', 'D', [(V, 'Oboe/Stacc')]),
 71: ('Bassoon, staccato', 'D', [(V, 'Bassoon/stac')]),
 72: ('Clarinet, staccato', 'D', [(V, 'Clarinet/stac')]),
 73: ('Piccolo, staccato', 'D', [(V, 'Piccolo/Stac')]),
 74: ('Flute, staccato', 'D', [(V, 'Flute/stac')]),
 20: ('Church organ, quiet', 'S', [(C, 'Pipe Organ/Quiet'), (S, 'Samples/Organ/swell-gedact8ft')]),
}
for n, (title, kind, real) in ALT.items():
    PROGRAMS[200 + n] = dict(PROGRAMS[n], name=title, kind=kind, real=real, only=True, shots=[], detect=[], release=.12 if kind == 'D' else PROGRAMS[n]['release'])
for n, extra in ADD.items(): PROGRAMS[n]['real'] += extra
for n, extra in REPLACE.items(): PROGRAMS[n].update(real=extra, only=True)
for n, extra in SHOTS.items(): PROGRAMS[n].update(shots=extra, only=True)
for n, extra in FP.items(): PROGRAMS[n].update(real=extra, only=True)
for n, extra in FP_ADD.items(): PROGRAMS[n]['real'] += extra
for n, extra in FP_SHOTS.items(): PROGRAMS[n].update(shots=extra, only=True)
for n in (105, 112): PROGRAMS[n]['only'] = True
for n, extra in DETECT.items(): PROGRAMS[n]['detect'] = extra
PROGRAMS[120].update(kind='O', fx='reverse')
for n in (36, 37, 38): PROGRAMS[n]['only'] = True    # a median with the GM sets blunted the articulation
PRIMARY_ONLY = set(range(97, 105)) | set(range(120, 129)) | {56}   # effects: averaging would blur them

# ---------------------------------------------------------------- recorded libraries
def listing(lib):
    return subprocess.run(['git', '-C', os.path.join(LIB, lib), 'ls-tree', '-r', '--name-only', 'HEAD'],
                          capture_output=True, text=True, check=True).stdout.splitlines()

def fetch(lib, files):
    root = os.path.join(LIB, lib)
    missing = [f for f in files if not os.path.exists(os.path.join(root, f))]
    for i in range(0, len(missing), 40):
        subprocess.run(['git', '-C', root, 'checkout', '-q', 'HEAD', '--'] + missing[i:i+40], check=True)

WORDS = {'pp': 1, 'p': 2, 'soft': 2, 'hard': 5, 'mp': 3, 'med': 4, 'mf': 4, 'f': 5, 'loud': 5, 'ff': 6, 'fff': 7}
# files of a library that are not plain notes (releases, noises, second microphones)
SKIP = {'shiny': ('release', 'mute', 'perc'), 'emily': ('release', 'noise'), 'weresax': ('_dnm',),
        'bear': ('open_', 'close_', 'single_cycle', '_vl', 'subtone'),
        'acc': ('_rel',), 'bag': ('drone',), 'disc': ('drone', 'slid', 'ssld')}   # its _vl files are half second notes

def parse(name):
    """(midi by name, loudness rank, round robin) of a sample file name."""
    base = os.path.splitext(os.path.basename(name))[0]
    if re.fullmatch(r'\d{2,3}', base): return int(base), 3, 1            # FreePats: the file is named by its midi number
    j = re.match(r'A_(\d{3})__[A-G]#?-?\d_(\d)', base)                      # jRhodes: midi number, level
    if j: return int(j[1]), int(j[2]), 1
    o = re.match(r'(\d{3})-[A-G]#?$', base)                                   # Sonatina organ: midi number
    if o: return int(o[1]), 3, 1
    base = re.sub(r'(?<![A-Za-z])([A-G])s(\d)', r'\1#\2', base)            # Gs3 is G sharp
    m = None
    for m in re.finditer(r'(?<![A-Za-z])([A-G])(#|b)?(-?\d)(?![\d])', base): pass
    if not m: m = re.search(r'(?:^|[_-])([a-g])(b|#)?(\d)(?=[_-]|$)', base)      # lower case names: bb2 is B flat
    if not m:
        w = re.match(r'(?:\d+ )?([a-g])(b|#)?(\d)(pp|p|mp|mf|f|ff)$', base)     # Wurlitzer: ab4f
        if w:
            midi = 12 * (int(w[3]) + 1) + {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}[w[1]]
            return midi + (1 if w[2] == '#' else -1 if w[2] == 'b' else 0), WORDS[w[4]], 1
    if not m: return None
    midi = 12 * (int(m[3]) + 1) + {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}[m[1].upper()]
    midi += 1 if m[2] == '#' else -1 if m[2] == 'b' else 0
    v = re.search(r'_(?:[Vv]el|vl|v)(\d+)(?![\d])', base)
    if v: level = int(v[1])
    else:
        words = [WORDS[w] for w in re.split(r'[_\- ]', base.lower()) if w in WORDS]
        level = words[-1] if words else 3
    r = re.search(r'rr(\d+)|_0(\d)$', base)
    return midi, level, int(r[1] or r[2]) if r else 1

def detect_pitch(x):
    x = L.trim(x)
    if x is None or len(x) < 4096: return 0
    seg = x[int(.03 * L.SR):int(.5 * L.SR)]
    X = np.fft.rfft(seg, 1 << 16); r = np.fft.irfft(np.abs(X) ** 2)
    lo, hi = L.SR // 4500, L.SR // 25
    top = r[lo:hi].max()
    for k in range(lo + 1, hi - 1):
        if r[k] > .8 * top and r[k] >= r[k-1] and r[k] >= r[k+1]: return L.SR / k
    return 0

def unnumbered_index(lib, files):
    """Files named by note only (A#.flac): the octave comes from the audio."""
    fetch(lib, files)
    items = []
    for f in files:
        name = os.path.basename(f)
        pitch_class = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}[name[0]] + ('#' in name)
        hz = detect_pitch(L.load(os.path.join(LIB, lib, f), 2))
        if not hz: continue
        heard = 69 + 12 * np.log2(hz / 440)
        items.append((int(pitch_class + 12 * round((heard - pitch_class) / 12)), 1.0, lib, f))
    return items

def timpani_index(lib, files):
    """Timpani files carry no note: the pitch is the strongest low resonance of the hit."""
    files = [f for f in files if '_roll' not in f.lower()]
    groups = {}
    for f in files:                                   # one take of every drum, stroke strength and round
        base = os.path.basename(f)
        v = re.search(r'_v(\d+)', base)
        key = (re.sub(r'_(?:v\d+|rr\d+)', '', base), int(v[1]) if v else 3)
        if key not in groups or f < groups[key]: groups[key] = f
    fetch(lib, list(groups.values()))
    levels = sorted({v for _, v in groups})
    items = []
    for (_, v), f in groups.items():
        x = L.trim(L.load(os.path.join(LIB, lib, f), 2))
        if x is None: continue
        mag = np.abs(np.fft.rfft(x[int(.05 * L.SR):int(.8 * L.SR)], 1 << 17))
        hz_per_bin = L.SR / (1 << 17)
        lo, hi = int(60 / hz_per_bin), int(300 / hz_per_bin)
        hz = (lo + int(np.argmax(mag[lo:hi]))) * hz_per_bin
        items.append((int(round(69 + 12 * np.log2(hz / 440))), (levels.index(v) + 1) / len(levels), lib, f))
    return items

def real_index(lib, folder):
    files = [f for f in listing(lib) if folder.lower() in f.lower() and f.lower().endswith(('.wav', '.flac', '.ogg'))
             and '/release' not in f.lower() and '/rolls/' not in f.lower() and 'roll' not in os.path.basename(f).lower()
             and not any(w in os.path.basename(f).lower() for w in SKIP.get(lib, ()))]
    if lib == 'yr': return unnumbered_index(lib, files)
    if 'Timpani' in folder: return timpani_index(lib, files)
    found = {}
    for f in files:
        p = parse(f)
        if p and (p[:2] not in found or p[2] < found[p[:2]][0]): found[p[:2]] = (p[2], f)
    if not found: return []
    items = [(m, lv, f) for (m, lv), (_, f) in found.items()]
    # file names disagree about which octave is middle C: check against the audio
    probe = sorted(items)[::max(1, len(items) // 6)][:6]
    fetch(lib, [f for _, _, f in probe])
    shifts = []
    for m, _, f in probe:
        hz = detect_pitch(L.load(os.path.join(LIB, lib, f), 2))
        if hz:
            diff = 69 + 12 * np.log2(hz / 440) - m
            if abs(diff - 12 * round(diff / 12)) < 1.5: shifts.append(12 * round(diff / 12))
    shift = int(np.median(shifts)) if shifts else 0
    levels = sorted({lv for _, lv, _ in items})
    return [(m + shift, (levels.index(lv) + 1) / len(levels), lib, f) for m, lv, f in items]

def level_of(name):
    base = os.path.splitext(os.path.basename(name))[0]
    v = re.search(r'_(?:[Vv]el|vl|v)(\d+)(?![\d])', base)
    if v: return int(v[1])
    words = [WORDS[w] for w in re.split(r'[_\- ]', base.lower()) if w in WORDS]
    return words[-1] if words else 3

def matching(lib, pattern):
    return [f for f in listing(lib) if re.search(pattern, f) and f.lower().endswith(('.wav', '.flac', '.ogg'))]

def shot_index(shots):
    items = []
    for lib, pattern, key in shots:
        found = {}
        for f in matching(lib, pattern): found.setdefault(level_of(f), f)
        levels = sorted(found)
        items += [(key, (i + 1) / len(levels), lib, found[lv]) for i, lv in enumerate(levels)]
    return items

def detected_index(lib, pattern):
    files = matching(lib, pattern)
    fetch(lib, files)
    items = []
    for f in files:
        hz = detect_pitch(L.load(os.path.join(LIB, lib, f), 2))
        if hz: items.append((int(round(69 + 12 * np.log2(hz / 440))), 1.0, lib, f))
    return items

def choose(index, key, rank, reach=3):
    near = [e for e in index if abs(e[0] - key) <= reach]
    if not near: return None
    return min(near, key=lambda e: (abs(e[0] - key), abs(e[1] - rank)))

# ---------------------------------------------------------------- drum kit
# note: (name, virtuosity path regex, vcsl path regex, transpose, loudness)
def D(name, vd=None, vc=None, shift=0, loud=.14): return dict(name=name, vd=vd, vc=vc, shift=shift, loud=loud, more=[])
DRUMS = {
 27: D('High Q'), 28: D('Slap', loud=.18), 29: D('Scratch push'), 30: D('Scratch pull'), 31: D('Sticks'),
 32: D('Square click'), 33: D('Metronome click'), 34: D('Metronome bell'),
 35: D('Acoustic bass drum', r'kickmic/kick/.*_snon_', loud=.42), 36: D('Bass drum 1', r'kickmic/kick/.*_snoff_', loud=.45),
 37: D('Side stick', r'snaremic/snare/.*_crossstick_', loud=.16), 38: D('Acoustic snare', r'snaremic/snare/.*_center_', loud=.3),
 39: D('Hand clap', vc=r'Struck Idiophones/Claps/', loud=.22), 40: D('Electric snare', r'snaremic/snare/.*_rimshot_', loud=.3),
 41: D('Low floor tom', r'mid/ltom/.*_center_', shift=-3, loud=.3), 42: D('Closed hi-hat', r'oh/hh/.*_closed_', loud=.09),
 43: D('High floor tom', r'mid/ltom/.*_center_', loud=.29), 44: D('Pedal hi-hat', r'oh/hh/.*_pedal_', loud=.08),
 45: D('Low tom', r'mid/ltom/.*_center_', shift=3, loud=.28), 46: D('Open hi-hat', r'oh/hh/.*_open_', loud=.11),
 47: D('Low-mid tom', r'mid/htom/.*_center_', shift=-3, loud=.28), 48: D('Hi-mid tom', r'mid/htom/.*_center_', loud=.27),
 49: D('Crash cymbal 1', r'oh/crash/.*_crash_crash_', loud=.2), 50: D('High tom', r'mid/htom/.*_center_', shift=3, loud=.26),
 51: D('Ride cymbal 1', r'oh/ride/.*_ride_ride_', loud=.1), 52: D('Chinese cymbal', loud=.18),
 53: D('Ride bell', r'oh/ride/.*_bell_', loud=.13), 54: D('Tambourine', r'perc/close/tambourine/', r'Struck Idiophones/Tambourine 1/', loud=.13),
 55: D('Splash cymbal', r'oh/crash/.*_sizzle_', loud=.16), 56: D('Cowbell', r'perc/close/cowbell/', r'Struck Idiophones/Cowbells', loud=.16),
 57: D('Crash cymbal 2', r'oh/flatride/.*_crash_', loud=.2), 58: D('Vibraslap', r'perc/close/vibraslap/'),
 59: D('Ride cymbal 2', r'oh/flatride/.*_ride_ride_', loud=.1),
 60: D('High bongo', r'perc/close/bongoh/'), 61: D('Low bongo', r'perc/close/bongol/'),
 62: D('Mute high conga', r'perc/close/conga/.*Conga_17_HitHM'), 63: D('Open high conga', r'perc/close/conga/.*Conga_22_HitN'),
 64: D('Low conga', r'perc/close/tumba/'), 65: D('High timbale', r'perc/oh/timbales/.*timb13'), 66: D('Low timbale', r'perc/oh/timbales/.*timb14'),
 67: D('High agogo', r'perc/close/agogo/Agogo_High', r'Agogo_High'), 68: D('Low agogo', r'perc/close/agogo/Agogo_Low', r'Agogo_Low'),
 69: D('Cabasa', r'perc/close/cabasa/', r'Struck Idiophones/Cabasa/'), 70: D('Maracas', r'perc/close/shaker/.*Shake1D', r'Shaker, Small/', loud=.11),
 71: D('Short whistle', r'perc/close/whistle/.*Short', loud=.14), 72: D('Long whistle', r'perc/close/whistle/.*Long', loud=.14),
 73: D('Short guiro', r'perc/close/guiro/.*Fast', loud=.12), 74: D('Long guiro', r'perc/close/guiro/.*Med', r'Struck Idiophones/Guiro/', loud=.12),
 75: D('Claves', r'perc/close/claves/', r'Struck Idiophones/Claves/'), 76: D('High wood block', r'perc/oh/woodblock/.*woodblock_hi'),
 77: D('Low wood block', r'perc/oh/woodblock/.*woodblock_lo'), 78: D('Mute cuica', r'perc/oh/cuica/.*Long_p7'),
 79: D('Open cuica', r'perc/oh/cuica/.*Long_p2'), 80: D('Mute triangle', r'perc/close/triangle/.*HitM', loud=.1),
 81: D('Open triangle', r'perc/close/triangle/.*_Hit_', r'Struck Idiophones/Triangles/', loud=.1),
 82: D('Shaker', r'perc/close/shaker/.*Shake1U', r'Shaker, Large/', loud=.11), 83: D('Jingle bell', r'perc/close/sleighbells/', r'Sleigh Bells/', loud=.12),
 84: D('Bell tree', r'perc/close/belltree/', r'Bell Tree/Stroke', loud=.12), 85: D('Castanets'), 86: D('Mute surdo', loud=.3), 87: D('Open surdo', loud=.3),
}
DRUM_LAYERS = [(30, .2), (64, .45), (96, .75), (122, 1.0)]

# SM Drums and Karoryfer kits replace the earlier source wherever they have the sound.
# note: [(library, path regex)], semitone shift
SM, KIT = 'SMDrum Stereo \\(Samples\\)/', 'SMD Cymbals Stereo \\(Samples\\)/'
KITS = {
 35: ([('smd', SM + 'Kik_Stereo/'), ('rusty', 'kick_24_nodamp/')], 0),
 36: ([('smd', SM + 'Kik_Stereo/'), ('rusty', 'kick_24/')], 0),
 37: ([('smd', SM + 'SideStick_Stereo/')], 0),
 38: ([('smd', SM + 'Snare65_Reg_Stereo/'), ('snare', '14p_basic/top/')], 0),
 40: ([('smd', SM + 'RimShot_Stereo/'), ('snare', '14a_rimshot/top/')], 0),
 41: ([('smd', SM + 'Toms_Stereo/Tom4/'), ('swirly', 'Samples/tom_floor/')], -2),
 42: ([('smd', KIT + '.*01 Hat Tight 1/'), ('rusty', 'hihat_14/cl/oh/')], 0),
 43: ([('smd', SM + 'Toms_Stereo/Tom4/'), ('swirly', 'Samples/tom_floor/')], 0),
 44: ([('smd', KIT + '.*05 Hat, Foot/'), ('rusty', 'hihat_14/chik/oh/')], 0),
 45: ([('smd', SM + 'Toms_Stereo/Tom3/'), ('swirly', 'Samples/tom_xmed/')], 0),
 46: ([('smd', KIT + '.*03 Hat, Open/'), ('swirly', 'Samples/hat_open/')], 0),
 47: ([('smd', SM + 'Toms_Stereo/Tom2/'), ('swirly', 'Samples/tom_mlow/')], 0),
 48: ([('smd', SM + 'Toms_Stereo/Tom2/'), ('swirly', 'Samples/tom_mhi/')], 2),
 49: ([('smd', KIT + 'Crash.*Crash 16 '), ('rusty', 'crash_17/cr/oh/')], 0),
 50: ([('smd', SM + 'Toms_Stereo/Tom1/'), ('swirly', 'Samples/tom_vhi/')], 0),
 51: ([('smd', KIT + 'Ride.*Ride 20 \\(Samples\\)/'), ('swirly', 'Samples/ride/')], 0),
 52: ([('smd', KIT + 'Crash.*China'), ('rusty', 'china_18/cn/oh/')], 0),
 53: ([('smd', KIT + 'Ride.*Ride 20 Bell')], 0),
 55: ([('swirly', 'Samples/splash/')], 0),
 56: ([('swirly', 'Samples/cowbell/')], 0),
 57: ([('smd', KIT + 'Crash.*Crash 17 '), ('swirly', 'Samples/crash/')], 0),
 59: ([('smd', KIT + 'Ride.*Ride 17 \\(Samples\\)/'), ('rusty', 'ride_22/')], 0),
 60: ([('swirly', 'Samples/hbongo/')], 0),
 61: ([('swirly', 'Samples/lbongo/')], 0),
}

# VSCO / VCSL takes added to a drum note: they refine what the note already had
EXTRA = {
 35: [(V, 'VSCO 1 Percussion/drums/bass/bdrum')], 36: [(C, 'Bass Drum 2/bassdrum_hit')],
 38: [(C, 'Snare2_HitSN_')], 41: [(C, 'Tom 2/Stick/')], 43: [(C, 'Tom 2/Stick/')], 45: [(C, 'Tom 2/Stick/')],
 47: [(C, 'Tom 1/Stick/')], 48: [(C, 'Tom 1/Stick/')], 50: [(C, 'Tom 1/Stick/')],
 42: [(C, 'HiHat_HitC_')], 44: [(C, 'HiHat_Close_')], 46: [(C, 'HiHat_HitO_')],
 49: [(C, 'Clash Cymbals 1/cymbal_crash1_(?!short)')], 57: [(C, 'Clash Cymbals 2/')],
 51: [(C, 'susCymb1_hit_stick')], 53: [(C, 'susCymb1_hit_bell')], 59: [(C, 'susCymb2_hit')],
 56: [(C, 'Cowbells/Cowbell1_Normal')], 58: [(C, 'Vibraslap/')],
 60: [(C, 'Bongos/BongoH_Hit1')], 61: [(C, 'Bongos/BongoL_Hit1')],
 62: [(C, 'Conga/Quinto_HitFM')], 63: [(C, 'Conga/Quinto_HitN')], 64: [(C, 'Conga/Tumba_HitN')],
 70: [(V, 'varWood/maraca[1-5]')], 73: [(C, 'Guiro/Guiro_Fast')],
 76: [(C, 'Woodblock/wood_click_')], 77: [(C, 'Woodblock/wood_click3')], 80: [(C, 'Triangles/Triangle1_HitM_')],
}
# notes that only had GM sets and now use the recording alone
ONLY_DRUMS = {28: [(C, 'Slapstick/')]}

def drum_index(lib, pattern):
    """[(loudness 0..1, library, file, take)]: every take of every dynamic level."""
    files = [f for f in listing(lib) if re.search(pattern, f) and f.lower().endswith(('.wav', '.flac'))]
    found = {}
    for f in sorted(files):
        base = os.path.splitext(os.path.basename(f))[0]
        span = re.search(r'_(\d+)_(\d+)(?:_|$)', base)
        v = re.search(r'_(?:[Vv]el|vl|v)(\d+)(?![\d])', base)
        r = re.search(r'[Rr][Rr](\d+)|-(\d+)$|_(\d+)$', base)
        level = int(v[1]) if v else int(span[2]) if span and int(span[2]) > 20 else 1
        if lib in (V, C) and not v: level = level_of(f)
        if lib == 'smd': level = int(re.match(r'(\d+)', base)[1])              # SM Drums: 01_... is the softest
        take = int(next(g for g in r.groups() if g)) if r else 1
        found.setdefault(level, {}).setdefault(take, f)
    levels = sorted(found)
    return [((i + 1) / len(levels), lib, f, t) for i, lv in enumerate(levels) for t, f in sorted(found[lv].items())]

ROUNDS = 3

def pick_take(index, rank, turn):
    """The turn-th recording of a strike of this strength: its takes first, then the neighbouring levels."""
    order = sorted(index, key=lambda e: (abs(e[0] - rank), e[3]))
    close = [e for e in order if abs(e[0] - rank) <= abs(order[0][0] - rank) + .12]
    return close[turn % len(close)]

def analyse_drum(job):
    note, spec, velocity, chosen, _ = job
    results, raw = [], None
    ratio = 2 ** (spec['shift'] / 12)
    for _, lib, f, _ in chosen:
        x = L.load(os.path.join(LIB, lib, f))
        if spec['shift'] and lib not in (V, C): x = np.interp(np.arange(0, len(x) - 1, ratio), np.arange(len(x)), x)
        r = L.analyse(x, 0, False, True, False)
        if r:
            results.append(r)
            if raw is None: raw = x
    recorded = len([r for r in results if r])
    for name in ('gugs', 'fluid') if recorded < 2 and not (note in ONLY_DRUMS and results) else ():
        x = font(name).note(128, 0, note, velocity, 6.0)
        if x is None: continue
        r = L.analyse(x, 0, False, True, False)
        if r:
            results.append(r)
            if raw is None: raw = x
    merged = L.combine(results, True)
    if merged is None: return None
    return note, velocity, L.normalise(merged, spec['loud']), len(results), L.trim(raw)[:int(1.5 * L.SR)].astype(np.float32), bool(chosen)

def build_drums(pool):
    jobs = []
    for note, spec in DRUMS.items():
        if note in KITS:
            sources, spec['shift'] = KITS[note]
            indexes = [drum_index(lib, pattern) for lib, pattern in sources]
        else:
            indexes = [drum_index(lib, spec[k]) for k, lib in (('vd', 'vdrums'), ('vc', 'vcsl')) if spec[k]]
        indexes += [drum_index(lib, pattern) for lib, pattern in EXTRA.get(note, []) + ONLY_DRUMS.get(note, [])]
        for velocity, rank in DRUM_LAYERS:
            seen = []
            for turn in range(ROUNDS):
                chosen = [pick_take(ix, rank, turn) for ix in indexes if ix]
                files = [c[2] for c in chosen]
                if files in seen: break
                seen.append(files)
                for c in chosen: fetch(c[1], [c[2]])
                jobs.append((note, spec, velocity, chosen, turn))
    done = {(r[0], r[1], turn): r for (_, _, _, _, turn), r in zip(jobs, pool.map(analyse_drum, jobs)) if r}
    have = []
    with open(f'{OUT}/Drums.cpp', 'w') as f:
        f.write('// GENERATED by tools/build_gm.py: GM/GS percussion. See tools/SOURCES.md.\n')
        f.write('#include "../spectral/Spectral.h"\nnamespace fmvst {\n')
        for note in DRUMS:
            base = [done[note, v, 0] for v, _ in DRUM_LAYERS if (note, v, 0) in done]
            if not base: continue
            while len(base) < len(DRUM_LAYERS): base.append(base[-1])
            rounds = [base]
            for turn in range(1, ROUNDS):
                if not any((note, v, turn) in done for v, _ in DRUM_LAYERS): break
                rounds.append([done.get((note, v, turn), base[i]) for i, (v, _) in enumerate(DRUM_LAYERS)])
            rows = [(note, v, take[i][2]) for take in rounds for i, (v, _) in enumerate(DRUM_LAYERS)]
            write_notes(f, f'd{note}', rows, True)
            f.write(f'static const SpecNote notes{note}[] = {{\n' + ''.join(note_row(f'd{note}', i, k, v, r, True) for i, (k, v, r) in enumerate(rows)) + '};\n')
            f.write(f'extern const SpecPatch kDrum{note} = {{false, true, true, 0.1f, 0.f, 0.f, 0.35f, {len(rounds)}, {len(DRUM_LAYERS)}, notes{note}}};\n')
            have.append(note)
            base[-1][4].tofile(f'{OUT}/refd{note}.f32')
        f.write('}\n')
    missing = [n for n in DRUMS if n not in have]
    real = sum(1 for n in have if done.get((n, 122, 0)) and done[n, 122, 0][5])
    json.dump(dict(notes=have, real=real, missing=missing), open(f'{OUT}/Drums.json', 'w'))
    print(f'drums: {len(have)} sounds, {real} from real recordings, missing {missing}', flush=True)

# ---------------------------------------------------------------- playing noises
# name: (library, path regex, keep the tonal part, loudness)
NOISES = {
 'GuitarRelease': ('emily', 'release/', False, .05),
 'GuitarSlide':   ('emily', 'noises/', True, .045),
 'BassRelease':   ('bb', 'darkblack/rel/', False, .06),
 'BassSlide':     ('swag', 'noises/.*fingering', True, .05),
 'KeyRelease':    (C, 'Harpsichord, French/Releases/', False, .045),
}

def build_noises(pool):
    with open(f'{OUT}/Noises.cpp', 'w') as f:
        f.write('// GENERATED by tools/build_gm.py: playing noises. See tools/SOURCES.md.\n')
        f.write('#include "../spectral/Spectral.h"\nnamespace fmvst {\n')
        for name, (lib, pattern, tonal, loud) in NOISES.items():
            files = sorted(x for x in matching(lib, pattern))
            files = files[::max(1, len(files) // 4)][:4]
            fetch(lib, files)
            takes = []
            for path in files:
                r = L.analyse(L.load(os.path.join(LIB, lib, path)), 0, False, True, False)
                if not r: continue
                if not tonal: r['amp'][:] = L.FLOOR      # a release must not sound a pitch of its own
                takes.append(L.normalise(r, loud))
            rows = [(60, 100, r) for r in takes]
            write_notes(f, name, rows, True)
            f.write(f'static const SpecNote notes{name}[] = {{\n' + ''.join(note_row(name, i, k, v, r, True) for i, (k, v, r) in enumerate(rows)) + '};\n')
            f.write(f'extern const SpecPatch k{name} = {{false, true, true, 0.1f, 0.f, 0.f, 0.3f, {len(takes)}, 1, notes{name}}};\n')
            print(f'noise {name}: {len(takes)} takes from {lib} {pattern}', flush=True)
        f.write('}\n')

# ---------------------------------------------------------------- melodic programs
LAYERS = [(32, .15), (64, .4), (96, .7), (120, 1.0)]      # velocity, loudness rank of the recording

FADE_OUT = {121: 9, 122: 2.5, 124: 2.2, 128: 9}    # program: seconds of the recording that are used      # noisy one-shots: the recording's own noise floor must not be read as a held tail

def fade_out(x, seconds=9):
    """A short fade and a second of silence, so that the analysis sees the sound end."""
    x = x[:int(seconds * L.SR)]
    n = min(len(x), int(.04 * L.SR))
    x = x * (.5 / (np.abs(x).max() + 1e-12))          # quiet recordings would hide their end under the analysis noise floor
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    return np.concatenate([x, np.zeros(int(1.0 * L.SR), dtype=x.dtype)])

def effect(x, kind):
    """What the libraries do not record is made from their direct signal before the analysis."""
    peak = np.abs(x).max() + 1e-12
    lowpass = lambda y, hz: signal.sosfilt(signal.butter(2, hz, 'lowpass', fs=L.SR, output='sos'), y)
    if kind == 'reverse':                    # the last second of a swell: a cymbal hit played backwards
        return L.trim(x)[:int(.95 * L.SR)][::-1].copy()
    if kind == 'mute':                       # palm on the bridge: dull and short
        return lowpass(x, 2200) * np.exp(-6.9 * np.arange(len(x)) / (0.45 * L.SR))
    drive = 6 if kind == 'drive' else 28     # guitar amplifier: cut the lows, clip, cabinet roll off
    y = signal.sosfilt(signal.butter(2, 120, 'highpass', fs=L.SR, output='sos'), x) / peak
    y = np.tanh(drive * y + .15) - np.tanh(.15)
    return lowpass(lowpass(y, 4500), 6000) * min(peak, .5)

def analyse_note(job):
    program, spec, key, velocity, chosen = job
    sustained = spec['kind'] == 'S'
    harmonic = spec['mode'] == 'H'
    hold = 4.5 if sustained else 9.0
    results, raw = [], None
    raw_key = chosen[0][0] if chosen else key                        # pitch of the reference audio
    for midi, _, lib, f in chosen:                                   # real recordings first
        x = L.load(os.path.join(LIB, lib, f))
        if spec['fx']: x = effect(x, spec['fx'])
        if program in FADE_OUT: x = fade_out(x, FADE_OUT[program])
        results.append(L.analyse(x, 440 * 2 ** ((midi - 69) / 12), harmonic, False, sustained))
        if raw is None: raw = x
    recorded = len([r for r in results if r])
    for name in ('gugs', 'fluid') if recorded < 2 and not (spec['only'] and results) else ():
        if program in PRIMARY_ONLY and name == 'fluid' and results: continue
        x = font(name).note(0, program - 1, key, velocity, hold)
        if x is None: continue
        results.append(L.analyse(x, 440 * 2 ** ((key - 69) / 12), harmonic, False, sustained))
        if raw is None: raw = x
    merged = L.combine(results, not harmonic or program in PRIMARY_ONLY)
    if merged is None: return None
    if spec['share'] is not None and len(results) == 2 and all(results):     # first instrument leads
        a, b = results
        n = min(len(a['amp']), len(b['amp']))
        merged['amp'] = a['amp'].copy()
        merged['amp'][:n] = (1 - spec['share']) * a['amp'][:n] + spec['share'] * b['amp'][:n]
        merged['noise'] = (1 - spec['share']) * a['noise'] + spec['share'] * b['noise']
    return key, velocity, L.normalise(merged, .25), len([r for r in results if r]), raw[:int(1.5 * L.SR)].astype(np.float32), raw_key

# guitars, basses, strings and saxophones: a key every two semitones and six dynamic steps
FINE = [*range(25, 39), *range(41, 45), 49, 50, *range(65, 69)]
FINE_LAYERS = [(20, .08), (36, .25), (56, .45), (78, .62), (100, .82), (122, 1.0)]
for n in FINE: PROGRAMS[n].update(step=2, layers=FINE_LAYERS)

def keys_of(spec):
    step = spec.get('step') or (4 if spec['hi'] - spec['lo'] > 30 else 3)
    keys = list(range(spec['lo'], spec['hi'] + 1, step))
    if keys[-1] < spec['hi'] - 1: keys.append(spec['hi'])
    return keys

def write_notes(f, prefix, notes, drum):
    for i, (key, velocity, r) in enumerate(notes):
        n = len(r['freqs'])
        ref = r['hz'] if r['hz'] > 0 else 1.0
        freq = np.clip(np.round(r['freqs'] * (1 if drum else 512 / ref)), 1, 65535).astype(int)
        f.write(f'static const uint16_t {prefix}f{i}[] = {{{",".join(map(str, freq))}}};\n')
        f.write(f'static const uint8_t {prefix}a{i}[] = {{{",".join(map(str, L.code(r["amp"][:n]).ravel()))}}};\n')
        f.write(f'static const uint8_t {prefix}n{i}[] = {{{",".join(map(str, L.code(r["noise"]).ravel()))}}};\n')
        track = np.clip(np.round(r['pitch'] / 10), -127, 127).astype(int)
        f.write(f'static const int8_t {prefix}p{i}[] = {{{",".join(map(str, track))}}};\n')

def note_row(prefix, i, key, velocity, r, drum):
    hz = 0.0 if drum else r['hz']
    return f' {{{key},{velocity},{len(r["freqs"])},{hz:.3f}f,{prefix}f{i},{prefix}a{i},{prefix}n{i},{prefix}p{i}}},\n'

def build_program(program, pool):
    spec = PROGRAMS[program]
    indexes = [real_index(lib, folder) for lib, folder in spec['real']]
    indexes += [detected_index(lib, pattern) for lib, pattern in spec['detect']]
    if spec['shots']: indexes.append(shot_index(spec['shots']))
    jobs = []
    for key in keys_of(spec):
        for velocity, rank in spec.get('layers', LAYERS):
            chosen = [c for c in (choose(ix, key, rank) for ix in indexes) if c]
            if spec['only'] and not chosen:           # no recording near this key: transpose the nearest one
                chosen = [c for c in (choose([e for ix in indexes for e in ix], key, rank, 128),) if c]
            for c in chosen: fetch(c[2], [c[3]])
            jobs.append((program, spec, key, velocity, chosen))
    done = {(r[0], r[1]): r for r in pool.map(analyse_note, jobs) if r}
    layers = spec.get('layers', LAYERS)
    keys = [k for k in keys_of(spec) if all((k, v) in done for v, _ in layers)]
    if not keys: raise RuntimeError(f'program {program}: nothing analysed')
    notes = [(k, v, done[k, v][2]) for k in keys for v, _ in layers]
    rates = [r['vibrato'] for _, _, r in notes if r['vibrato'][0] > 0]
    vib = (float(np.median([a for a, _ in rates])), float(np.median([b for _, b in rates]))) if len(rates) > len(notes) / 3 else (0, 0)
    with open(f'{OUT}/P{program:03d}.cpp', 'w') as f:
        f.write(f'// GENERATED by tools/build_gm.py: GM {program} "{spec["name"]}". See tools/SOURCES.md.\n')
        f.write('#include "../spectral/Spectral.h"\nnamespace fmvst {\n')
        write_notes(f, 'n', notes, False)
        f.write('static const SpecNote notes[] = {\n' + ''.join(note_row('n', i, k, v, r, False) for i, (k, v, r) in enumerate(notes)) + '};\n')
        f.write(f'extern const SpecPatch kProgram{program:03d} = {{{str(spec["kind"] == "S").lower()}, {str(spec["kind"] == "O").lower()}, false, '
                f'{spec["release"]}f, {vib[0]:.2f}f, {vib[1]:.1f}f, {spec["width"]}f, {len(keys)}, {len(layers)}, notes}};\n}}\n')
    # reference audio for the automatic check
    mid = keys[len(keys) // 2]
    top = layers[-1][0]
    done[mid, top][4].tofile(f'{OUT}/ref{program:03d}.f32')
    info = dict(program=program, name=spec['name'], key=done[mid, top][5], velocity=top, keys=len(keys), real=[f'{e[0]}: {e[1]}' for e, ix in zip(spec['real'] + spec['detect'], indexes) if ix] + [f'{l}: {d}' for l, d, _ in spec['shots']],
                sources=int(np.median([r[3] for r in done.values()])))
    json.dump(info, open(f'{OUT}/P{program:03d}.json', 'w'))
    print(f'GM {program:3d} {spec["name"]}: {len(keys)} keys, {info["sources"]} sources per note, vibrato {vib}', flush=True)

def main():
    global LIB, OUT
    LIB, OUT = sys.argv[1], sys.argv[2]
    os.makedirs(OUT, exist_ok=True)
    with ProcessPoolExecutor(2) as pool:
        for arg in sys.argv[3:]:
            if arg == 'noises':
                build_noises(pool)
                continue
            if arg == 'drums':
                build_drums(pool)
                continue
            if os.path.exists(f'{OUT}/P{int(arg):03d}.json'): continue
            try: build_program(int(arg), pool)
            except Exception as e: print(f'GM {arg} FAILED: {type(e).__name__}: {e}', flush=True)

def init_worker(lib):
    global LIB
    LIB = lib

if __name__ == '__main__':
    main()
