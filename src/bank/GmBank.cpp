// 128 General MIDI programs built from layered synthesis. All values are original; no samples.
#include "Patch.h"

namespace fmvst {
namespace {
using T = Type;
// FM: mod ratio, index, index decay(s)
Layer fm(float lv,float ratio,float a,float d,float s,float r,float mr,float idx,float idec){ return {T::FM,lv,ratio,a,d,s,r,mr,idx,idec}; }
// Additive: harmonic rolloff, even-harmonic level, organ drawbar mode(0/1)
Layer add(float lv,float ratio,float a,float d,float s,float r,float roll,float even,float organ=0){ return {T::Additive,lv,ratio,a,d,s,r,roll,even,organ}; }
// VA: shape(0 saw,1 square), unison detune, filter envelope amount
Layer va(float lv,float ratio,float a,float d,float s,float r,float shape,float det,float fenv=0){ return {T::VA,lv,ratio,a,d,s,r,shape,det,fenv}; }
// String: decay(s), damping, pick position
Layer str(float lv,float ratio,float decay,float damp,float pick,float r=.15f){ return {T::String,lv,ratio,.001f,1,1,r,decay,damp,pick}; }
// Modal: material(0 metal bar,1 wood,2 bell,3 drum head), hardness
Layer mod(float lv,float ratio,float d,float material,float hard){ return {T::Modal,lv,ratio,.001f,d,0,d*.3f+.05f,material,hard,0}; }
// Noise: bandpass resonance Q
Layer nz(float lv,float ratio,float a,float d,float s,float r,float q){ return {T::Noise,lv,ratio,a,d,s,r,q,0,0}; }

const Patch kBank[128] = {
 // Piano
 {"Concert Grand (dark)",{str(.8f,1,7,.28f,.13f,.25f), str(.35f,1.0017f,6,.33f,.17f,.25f), fm(.12f,1,.001f,.5f,0,.1f,1,1.2f,.15f)},9000},
 {"Bright Grand",{str(.8f,1,6,.15f,.11f,.2f), str(.4f,1.0022f,5,.2f,.15f,.2f)},12000},
 {"CP-80 Electric Grand",{str(.6f,1,6,.25f,.12f), fm(.4f,1,.002f,3,0,.3f,1,1.4f,.8f)},9000,0,.3f},
 {"Honky-tonk",{str(.6f,.996f,5,.25f,.13f), str(.6f,1.006f,5,.25f,.15f)},9000},
 {"E.Piano 1",{fm(.8f,1,.002f,3.5f,0,.3f,1,1.8f,1.2f), fm(.2f,1,.001f,.6f,0,.1f,14,.8f,.05f)},8000,0,.4f},
 {"E.Piano 2",{fm(.7f,1,.002f,3,0,.3f,1,2.6f,.9f), fm(.35f,1.003f,.002f,2,0,.3f,7,1,.2f)},11000,0,.5f},
 {"Harpsichord",{str(.7f,1,3,.05f,.08f,.08f), str(.4f,2,2,.05f,.1f,.08f)},12000},
 {"Clavinet",{str(.8f,1,2.5f,.1f,.07f,.05f), va(.15f,1,.001f,.4f,0,.05f,1,0,1)},8000},
 // Chromatic percussion
 {"Celesta",{mod(.7f,1,2,0,.3f), fm(.25f,2,.001f,1,0,.2f,3,.5f,.2f)},12000,0,0,.35f},
 {"Glockenspiel",{mod(.8f,2,3,0,.8f)},16000,0,0,.35f},
 {"Music Box",{mod(.6f,2,2.5f,0,.2f), fm(.3f,1,.001f,2,0,.3f,5,.6f,.1f)},14000,0,0,.4f},
 {"Vibraphone",{mod(.8f,1,5,0,.4f)},12000,0,.3f,.3f},
 {"Marimba",{mod(.9f,1,1.2f,1,.5f)},8000},
 {"Xylophone",{mod(.8f,2,.6f,1,.9f)},12000},
 {"Tubular Bells",{mod(.6f,1,7,2,.7f)},12000,0,0,.45f},
 {"Dulcimer",{str(.6f,1,4,.1f,.1f,.6f), str(.5f,1.003f,4,.1f,.2f,.6f)},11000},
 // Organ
 {"Drawbar Organ",{add(.7f,1,.005f,.1f,1,.06f,.3f,1,1)},8000,.001f,.5f},
 {"Percussive Organ",{add(.6f,1,.004f,.1f,1,.06f,1,.6f,1), add(.4f,3,.001f,.25f,0,.05f,3,0)},8000,0,.3f},
 {"Rock Organ",{add(.7f,1,.004f,.1f,1,.07f,.2f,1,1), va(.15f,2,.004f,.1f,1,.07f,1,.003f)},6000,.004f,.6f},
 {"Church Organ",{add(.5f,1,.06f,.1f,1,.3f,.8f,.9f), add(.3f,2,.08f,.1f,1,.35f,1,.8f), add(.2f,.5f,.08f,.1f,1,.35f,1.5f,.5f)},9000,0,.2f,.6f},
 {"Reed Organ",{add(.6f,1,.05f,.1f,1,.12f,1.1f,.2f), va(.2f,1,.05f,.1f,1,.12f,1,.002f)},4000},
 {"Accordion",{va(.4f,1,.04f,.1f,1,.1f,1,.006f), va(.3f,2,.04f,.1f,1,.1f,0,.004f)},4500,0,.2f},
 {"Harmonica",{fm(.6f,1,.04f,.2f,.9f,.1f,2,1.6f,.4f), nz(.05f,2,.04f,.2f,1,.1f,2)},5000,.005f},
 {"Tango Accordion",{va(.4f,1,.03f,.1f,1,.1f,1,.011f), va(.35f,1,.03f,.1f,1,.1f,0,.008f)},4000},
 // Guitar
 {"Nylon Guitar",{str(.9f,1,5,.45f,.2f), nz(.1f,4,.001f,.02f,0,.02f,1)},6000},
 {"Steel Guitar",{str(.8f,1,6,.18f,.12f), str(.2f,1.002f,5,.2f,.2f)},10000},
 {"Jazz Guitar",{str(.8f,1,4,.6f,.3f), fm(.15f,1,.002f,1,0,.1f,1,.8f,.3f)},3500},
 {"Clean Guitar",{str(.9f,1,5,.2f,.15f)},7000,0,.5f},
 {"Muted Guitar",{str(1,1,.3f,.55f,.1f,.04f)},4000},
 {"Overdrive Guitar",{str(.5f,1,8,.2f,.1f), va(.35f,1,.005f,3,.6f,.12f,1,.003f,.5f), va(.15f,1.498f,.01f,2,.4f,.12f,0,.002f)},4200,.003f},
 {"Distortion Guitar",{va(.45f,1,.004f,3,.8f,.12f,1,.005f,.3f), va(.35f,1.498f,.004f,3,.7f,.12f,0,.004f), str(.3f,2,6,.1f,.1f)},3800,.004f},
 {"Guitar Harmonics",{str(.6f,2,4,.3f,.5f,.4f), mod(.2f,2,2,0,.1f)},9000},
 // Bass
 {"Acoustic Bass",{str(1,1,3,.65f,.25f), nz(.08f,3,.001f,.04f,0,.03f,1)},2000},
 {"Finger Bass",{str(1,1,4,.6f,.28f,.1f), add(.25f,1,.002f,2,.3f,.1f,2,.5f)},2500,0,0,.08f},
 {"Picked Bass",{str(1,1,4,.3f,.1f,.1f), add(.2f,1,.002f,1,.2f,.1f,2,.5f)},4500,0,0,.08f},
 {"Fretless Bass",{fm(.7f,1,.02f,2,.5f,.12f,1,1.4f,.4f), add(.3f,1,.02f,2,.6f,.12f,2.5f,.3f)},2000,.004f,.4f,.1f},
 {"Slap Bass 1",{str(1,1,3,.15f,.08f,.08f), fm(.3f,1,.001f,.25f,0,.05f,3,4,.06f)},6000,0,0,.08f},
 {"Slap Bass 2",{str(.9f,1,2.5f,.08f,.05f,.08f), fm(.35f,1,.001f,.3f,0,.05f,7,3,.05f)},8000,0,.3f,.08f},
 {"Synth Bass 1",{va(.8f,1,.002f,.6f,.4f,.08f,0,.003f,1), va(.3f,.5f,.002f,.6f,.5f,.08f,1,0)},1200,0,0,.05f},
 {"Synth Bass 2",{fm(.8f,1,.002f,.8f,.5f,.08f,1,3,.2f), va(.25f,1,.002f,.5f,.3f,.08f,1,0,1)},2500,0,0,.05f},
 // Strings
 {"Violin",{va(.7f,1,.09f,.3f,.9f,.18f,0,.0015f), nz(.04f,3,.05f,.3f,.6f,.1f,1)},6500,.007f},
 {"Viola",{va(.7f,1,.11f,.3f,.9f,.2f,0,.0018f), nz(.04f,3,.06f,.3f,.6f,.1f,1)},4500,.006f},
 {"Cello",{va(.7f,1,.12f,.3f,.9f,.22f,0,.0015f), add(.2f,1,.12f,.3f,.9f,.22f,1.5f,.7f)},3000,.006f},
 {"Contrabass",{va(.7f,1,.14f,.3f,.9f,.22f,0,.0015f), add(.3f,1,.14f,.3f,.9f,.22f,1.8f,.7f)},1600,.004f},
 {"Tremolo Strings",{va(.5f,1,.1f,.3f,.85f,.3f,0,.01f), nz(.15f,2,.05f,.3f,.7f,.2f,1)},4500,.014f,.4f,.35f},
 {"Pizzicato Strings",{str(.9f,1,.5f,.4f,.3f,.1f), str(.4f,1.004f,.4f,.4f,.2f,.1f)},5000,0,0,.3f},
 {"Orchestral Harp",{str(.9f,1,4,.35f,.45f,.6f)},7000,0,0,.35f},
 {"Timpani",{mod(.9f,1,2,3,.5f), nz(.1f,1,.001f,.08f,0,.05f,.7f)},2500,0,0,.4f},
 // Ensemble
 {"String Ensemble 1",{va(.45f,1,.18f,.5f,.85f,.4f,0,.008f), va(.25f,2,.22f,.5f,.8f,.4f,0,.006f)},4200,.003f,.5f,.4f},
 {"String Ensemble 2",{va(.5f,1,.45f,.5f,.85f,.7f,0,.009f), va(.2f,.5f,.45f,.5f,.85f,.7f,0,.005f)},3000,.002f,.6f,.45f},
 {"Synth Strings 1",{va(.6f,1,.1f,.5f,.9f,.5f,0,.012f)},5500,0,.7f,.35f},
 {"Synth Strings 2",{va(.4f,1,.3f,.5f,.9f,.8f,0,.014f), va(.3f,1,.3f,.5f,.9f,.8f,1,.009f)},3200,0,.7f,.4f},
 {"Choir Aahs",{add(.6f,1,.15f,.3f,.9f,.35f,1,.8f), nz(.12f,3,.15f,.3f,.8f,.3f,5), add(.25f,1.004f,.2f,.3f,.9f,.35f,1.2f,.8f)},3200,.007f,.6f,.45f},
 {"Voice Oohs",{add(.7f,1,.1f,.3f,.9f,.3f,2.2f,.5f), nz(.07f,2,.1f,.3f,.8f,.25f,5)},2200,.007f,.4f,.4f},
 {"Synth Voice",{va(.4f,1,.12f,.3f,.9f,.35f,1,.006f), add(.4f,1,.1f,.3f,.9f,.35f,1.5f,.6f)},2600,.005f,.6f,.4f},
 {"Orchestra Hit",{va(.4f,1,.003f,.5f,0,.25f,0,.01f), va(.3f,.5f,.003f,.5f,0,.25f,0,.008f), va(.3f,1.498f,.003f,.4f,0,.2f,0,.008f), nz(.3f,2,.001f,.12f,0,.1f,.5f)},5000,0,.2f,.45f},
 // Brass
 {"Trumpet",{fm(.8f,1,.04f,.3f,.85f,.12f,1,3.2f,.12f), nz(.03f,4,.01f,.08f,0,.05f,2)},7500,.004f},
 {"Trombone",{fm(.8f,1,.06f,.3f,.85f,.15f,1,2.8f,.18f)},4000,.003f},
 {"Tuba",{fm(.8f,1,.07f,.3f,.85f,.18f,1,2,.2f), add(.3f,1,.07f,.3f,.9f,.18f,2,.8f)},1600},
 {"Muted Trumpet",{fm(.7f,1,.03f,.3f,.8f,.1f,3,2.2f,.2f)},3500,.005f},
 {"French Horn",{fm(.6f,1,.09f,.3f,.85f,.25f,1,1.8f,.3f), va(.2f,1,.1f,.3f,.9f,.25f,0,.003f)},2600,.002f,.2f,.4f},
 {"Brass Section",{fm(.5f,1,.05f,.3f,.85f,.18f,1,3,.15f), va(.3f,1,.06f,.4f,.8f,.18f,0,.008f,.6f), va(.2f,.5f,.06f,.4f,.8f,.18f,0,.005f)},5000,0,.3f,.35f},
 {"Synth Brass 1",{va(.6f,1,.03f,.6f,.7f,.2f,0,.009f,1.2f), va(.3f,1,.03f,.6f,.7f,.2f,1,.004f,.8f)},2800,0,.4f},
 {"Synth Brass 2",{va(.6f,1,.07f,.9f,.6f,.3f,0,.012f,.8f), fm(.25f,1,.05f,.5f,.6f,.3f,1,2,.4f)},2200,0,.5f},
 // Reed
 {"Soprano Sax",{fm(.8f,1,.03f,.3f,.85f,.1f,1,2,.3f), nz(.05f,3,.02f,.2f,.5f,.1f,1)},6500,.006f},
 {"Alto Sax",{fm(.8f,1,.035f,.3f,.85f,.12f,1,2.4f,.3f), nz(.07f,3,.02f,.2f,.5f,.1f,1)},4800,.006f},
 {"Tenor Sax",{fm(.8f,1,.045f,.3f,.85f,.14f,1,2.9f,.3f), nz(.09f,2,.03f,.2f,.5f,.1f,1)},3600,.006f},
 {"Baritone Sax",{fm(.8f,1,.05f,.3f,.85f,.15f,1,3.4f,.3f), nz(.09f,2,.03f,.2f,.5f,.1f,1)},2500,.004f},
 {"Oboe",{fm(.7f,1,.04f,.3f,.9f,.1f,3,1.5f,.5f)},6000,.005f},
 {"English Horn",{fm(.7f,1,.05f,.3f,.9f,.12f,3,1.1f,.5f), add(.2f,1,.05f,.3f,.9f,.12f,1.5f,.6f)},3200,.005f},
 {"Bassoon",{fm(.8f,1,.05f,.3f,.9f,.12f,5,1.2f,.5f)},2200,.003f},
 {"Clarinet",{add(.8f,1,.04f,.2f,.9f,.12f,1.1f,.05f), nz(.02f,3,.02f,.2f,.5f,.1f,1)},4500,.002f},
 // Pipe
 {"Piccolo",{add(.7f,2,.04f,.2f,.9f,.1f,2.8f,.5f), nz(.07f,4,.03f,.2f,.8f,.1f,4)},10000,.006f},
 {"Flute",{add(.8f,1,.06f,.2f,.9f,.15f,2.6f,.5f), nz(.1f,2,.03f,.2f,.7f,.1f,3)},6500,.006f},
 {"Recorder",{add(.8f,1,.03f,.2f,.95f,.1f,2.4f,.2f), nz(.04f,2,.02f,.1f,.5f,.1f,3)},7000},
 {"Pan Flute",{add(.6f,1,.05f,.3f,.8f,.2f,3,.1f), nz(.4f,1,.02f,.2f,.6f,.15f,12)},6000,.004f},
 {"Blown Bottle",{add(.4f,1,.08f,.3f,.8f,.2f,4,.1f), nz(.6f,1,.05f,.3f,.8f,.2f,20)},4000},
 {"Shakuhachi",{add(.6f,1,.07f,.3f,.8f,.2f,2,.4f), nz(.35f,2,.01f,.25f,.5f,.2f,5)},5000,.011f},
 {"Whistle",{add(.7f,2,.06f,.2f,.95f,.12f,6,0), nz(.06f,2,.04f,.2f,.8f,.1f,20)},12000,.008f},
 {"Ocarina",{add(.8f,1,.03f,.2f,.95f,.1f,4,.1f)},6000,.004f},
 // Synth lead
 {"Square Lead",{va(.6f,1,.005f,.3f,.8f,.1f,1,.002f,.3f)},6500,.003f},
 {"Saw Lead",{va(.7f,1,.005f,.3f,.8f,.12f,0,.006f,.5f)},5500,.003f},
 {"Calliope",{add(.6f,1,.03f,.2f,.9f,.12f,3,.2f), nz(.25f,2,.01f,.1f,.4f,.1f,8)},7000,.004f},
 {"Chiff Lead",{va(.4f,1,.01f,.3f,.8f,.12f,1,.003f), nz(.6f,2,.001f,.08f,0,.05f,4)},5000,.003f},
 {"Charang",{va(.45f,1,.003f,1,.7f,.1f,0,.006f,1), fm(.3f,1,.003f,.8f,.6f,.1f,2,4,.3f)},6000,.003f},
 {"Voice Lead",{add(.5f,1,.04f,.3f,.9f,.2f,1.2f,.7f), va(.25f,1,.04f,.3f,.9f,.2f,0,.004f)},2500,.008f,.3f},
 {"Fifths Lead",{va(.45f,1,.005f,.3f,.8f,.15f,0,.004f,.4f), va(.35f,1.4983f,.005f,.3f,.8f,.15f,0,.004f,.4f)},5000},
 {"Bass + Lead",{va(.5f,1,.004f,.5f,.7f,.12f,0,.006f,.8f), va(.4f,.5f,.004f,.5f,.7f,.12f,1,.002f)},3500},
 // Synth pad
 {"New Age Pad",{fm(.4f,1,.01f,3,.3f,1.2f,3.5f,1.5f,1), va(.4f,1,.6f,1,.8f,1.4f,0,.01f)},3500,.002f,.6f,.5f},
 {"Warm Pad",{va(.7f,1,.6f,1,.8f,1.2f,0,.012f,.2f)},1600,.002f,.6f,.4f},
 {"Polysynth Pad",{va(.5f,1,.02f,1.5f,.6f,.5f,0,.012f,1), va(.3f,.5f,.02f,1.5f,.6f,.5f,1,.004f)},2800,0,.6f},
 {"Choir Pad",{add(.5f,1,.5f,1,.9f,1.2f,1,.8f), nz(.12f,3,.5f,1,.8f,1,6), va(.2f,1,.6f,1,.8f,1.2f,0,.01f)},2400,.005f,.7f,.55f},
 {"Bowed Pad",{fm(.4f,1,.7f,1,.8f,1.2f,3.01f,1.2f,2), va(.35f,1,.8f,1,.8f,1.3f,0,.008f)},3000,.002f,.6f,.5f},
 {"Metallic Pad",{fm(.45f,1,.4f,2,.7f,1.2f,1.41f,2.5f,3), va(.3f,1,.4f,1,.8f,1.2f,1,.01f)},4000,0,.6f,.45f},
 {"Halo Pad",{add(.5f,2,.8f,1,.9f,1.8f,2,.6f), va(.35f,1,.9f,1,.8f,1.8f,0,.013f)},3200,.003f,.7f,.6f},
 {"Sweep Pad",{va(.6f,1,1.5f,4,.6f,1.5f,0,.014f,2.5f)},900,0,.7f,.45f},
 // Synth FX
 {"Rain",{mod(.35f,2,1.5f,0,.5f), nz(.3f,8,.2f,3,.4f,1,2)},8000,0,.5f,.6f},
 {"Soundtrack",{va(.45f,1,.9f,2,.7f,1.5f,0,.01f), va(.3f,1.5f,1.2f,2,.6f,1.5f,0,.008f)},2000,.002f,.6f,.55f},
 {"Crystal",{mod(.5f,1,3,2,.8f), fm(.3f,2,.002f,2,0,.6f,3.5f,1.2f,.5f)},12000,0,.4f,.55f},
 {"Atmosphere",{str(.4f,1,5,.3f,.3f,1), va(.35f,1,.5f,2,.6f,1.5f,0,.012f)},3000,0,.6f,.55f},
 {"Brightness",{fm(.4f,1,.02f,3,.4f,1,7,1.5f,1.5f), va(.35f,1,.1f,2,.6f,1,0,.01f)},8000,0,.6f,.5f},
 {"Goblins",{fm(.5f,1,1,3,.6f,1.5f,.51f,4,4), nz(.2f,3,1.5f,3,.5f,1.5f,10)},2500,.015f,.5f,.6f},
 {"Echoes",{fm(.6f,1,.01f,1.5f,.2f,1.5f,2,1.5f,.5f), add(.3f,2,.4f,2,.3f,1.5f,2,.3f)},5000,.004f,.5f,.7f},
 {"Sci-Fi",{fm(.45f,1,.2f,2,.7f,1,1.73f,3,2), va(.35f,1,.3f,2,.6f,1,1,.015f,1.5f)},3000,.012f,.6f,.5f},
 // Ethnic
 {"Sitar",{str(.8f,1,5,.05f,.05f,.4f), fm(.2f,1,.002f,2,0,.2f,7,3,1)},9000,.003f},
 {"Banjo",{str(.9f,1,1.5f,.12f,.07f), mod(.15f,1,.2f,3,.8f)},9000},
 {"Shamisen",{str(.9f,1,1,.1f,.1f,.1f), nz(.3f,3,.001f,.04f,0,.03f,1)},7000},
 {"Koto",{str(.9f,1,3,.2f,.12f,.5f), str(.2f,2,2,.2f,.2f,.5f)},8000},
 {"Kalimba",{mod(.7f,1,1,1,.3f), fm(.2f,1,.001f,.5f,0,.1f,5,1,.05f)},7000},
 {"Bagpipe",{va(.4f,1,.05f,.1f,1,.1f,1,.002f), va(.25f,.5f,.05f,.1f,1,.1f,0,.002f), fm(.25f,1,.05f,.1f,1,.1f,3,2,1)},4500},
 {"Fiddle",{va(.7f,1,.05f,.3f,.9f,.12f,0,.002f), nz(.07f,3,.02f,.2f,.6f,.1f,1)},8000,.008f},
 {"Shanai",{fm(.7f,1,.04f,.3f,.9f,.12f,3,2.8f,.5f)},8000,.009f},
 // Percussive
 {"Tinkle Bell",{mod(.6f,4,1.5f,2,.9f)},16000,0,0,.4f},
 {"Agogo",{mod(.7f,2,.5f,2,.7f)},10000},
 {"Steel Drums",{fm(.5f,1,.002f,1.2f,0,.3f,2,1.5f,.4f), mod(.4f,1,1.2f,0,.6f)},8000},
 {"Woodblock",{mod(.9f,2,.15f,1,.9f)},7000},
 {"Taiko",{mod(.8f,.5f,1.2f,3,.8f), nz(.4f,2,.001f,.15f,0,.1f,.6f)},2200,0,0,.45f},
 {"Melodic Tom",{mod(.9f,1,.8f,3,.5f), nz(.1f,3,.001f,.05f,0,.04f,.7f)},3500},
 {"Synth Drum",{fm(.8f,1,.001f,.7f,0,.2f,.5f,2,.08f)},4000},
 {"Reverse Cymbal",{nz(.6f,16,1.8f,.1f,0,.08f,.6f), nz(.3f,29,1.8f,.1f,0,.08f,1)},12000,0,0,.35f},
 // Sound effects
 {"Fret Noise",{nz(.6f,8,.01f,.15f,0,.08f,3)},6000},
 {"Breath Noise",{nz(.5f,4,.12f,.5f,0,.2f,1.5f)},5000},
 {"Seashore",{nz(.6f,2,1.5f,3,.4f,2,.4f), nz(.3f,9,2.2f,3,.3f,2,.6f)},5000,0,.4f,.4f},
 {"Bird Tweet",{fm(.5f,8,.03f,.25f,0,.1f,.01f,9,.3f)},12000,.05f},
 {"Telephone",{fm(.5f,4,.002f,.1f,1,.08f,.0765f,6,10)},8000,.03f,0,.1f},
 {"Helicopter",{nz(.7f,1,.3f,1,1,.8f,.8f), fm(.3f,.25f,.3f,1,1,.8f,.11f,8,10)},1200,0,0,.2f},
 {"Applause",{nz(.5f,6,.4f,1,.9f,1,.5f), nz(.3f,11,.6f,1,.8f,1,1)},9000,0,.6f,.45f},
 {"Gunshot",{nz(.9f,2,.001f,.5f,0,.3f,.4f), mod(.4f,.25f,.3f,3,.9f)},5000,0,0,.5f},
};
} // namespace

const Patch& gmPatch(int program) { return kBank[program & 127]; }
} // namespace fmvst
