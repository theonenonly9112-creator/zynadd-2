/*
  ZYNNM XT - ZynComp.cpp - stereo compressor effect
  Based on the mono compressor of CAPS, Copyright 2004-5 Tim Goetze <tim@quitte.de>, Steve Harris (GNU GPL v2 or later).
  Adapted as an effect of ZynAddSubFX (GNU GPL v2 or later).
*/

#include "ZynComp.h"
#include <cmath>
#include <cstring>
#include <rtosc/ports.h>
#include <rtosc/port-sugar.h>

namespace zyn {

#define rObject ZynComp
#define rBegin [](const char *msg, rtosc::RtData &d) {
#define rEnd }

rtosc::Ports ZynComp::ports = {
    {"preset::i", rProp(parameter)
                  rOptions(Gentle, Punchy, Limiter, Squash)
                  rDoc("Instrument Presets"), 0,
                  rBegin;
                  rObject *o = (rObject*)d.obj;
                  if(rtosc_narguments(msg))
                      o->setpreset(rtosc_argument(msg, 0).i);
                  else
                      d.reply(d.loc, "i", o->Ppreset);
                  rEnd},
    rEffParVol(rDefault(127)),
    rEffPar(Pthreshold, 1, rShort("thresh"), rLinear(0, 127), rDefault(89),
            "Threshold: -60 to 0 dB"),
    rEffPar(Pratio,     2, rShort("ratio"),  rLinear(0, 127), rDefault(20),
            "Ratio: 1:1 to 20:1"),
    rEffPar(Pattack,    3, rShort("attack"), rLinear(0, 127), rDefault(47),
            "Attack time: 1 ms to 0.5 s"),
    rEffPar(Prelease,   4, rShort("release"), rLinear(0, 127), rDefault(78),
            "Release time: 5 ms to 2 s"),
    rEffPar(Pmakeup,    5, rShort("makeup"), rLinear(0, 127), rDefault(32),
            "Makeup gain: 0 to 24 dB"),
};
#undef rBegin
#undef rEnd
#undef rObject

ZynComp::ZynComp(EffectParams pars)
    :Effect(pars),
      threshold(-18.0f), ratio(4.0f), attack(0.01f), release(0.2f), makeup(6.0f),
      Pvolume(127),
      Pthreshold(89),
      Pratio(20),
      Pattack(47),
      Prelease(78),
      Pmakeup(32)
{
    dsp.setSampleRate(samplerate_f);
    setpreset(Ppreset);
    cleanup();
}

//Cleanup the effect
void ZynComp::cleanup(void)
{
    dsp.reset();
}

//Stored values 0..127 -> real units -> the compressor
void ZynComp::apply(void)
{
    threshold = thresholdOf(Pthreshold);
    ratio     = ratioOf(Pratio);
    attack    = attackOf(Pattack);
    release   = releaseOf(Prelease);
    makeup    = makeupOf(Pmakeup);
    dsp.setParams(threshold, ratio, attack, release, makeup);
}

//Compress a buffer in place
void ZynComp::process(float *left, float *right, int frames)
{
    dsp.process(left, right, frames);
}

//Effect output
void ZynComp::out(const Stereo<float *> &smp)
{
    memcpy(efxoutl, smp.l, bufferbytes);
    memcpy(efxoutr, smp.r, bufferbytes);
    process(efxoutl, efxoutr, buffersize);
}

//Parameter control
void ZynComp::setvolume(unsigned char _Pvolume)
{
    Pvolume = _Pvolume;

    if(insertion == 0) {
        outvolume = powf(0.01f, (1.0f - Pvolume / 127.0f)) * 4.0f;
        volume    = 1.0f;
    }
    else
        volume = outvolume = Pvolume / 127.0f;
    if(Pvolume == 0)
        cleanup();
}

void ZynComp::setpreset(unsigned char npreset)
{
    const int     PRESET_SIZE = 6;
    const int     NUM_PRESETS = 4;
    unsigned char presets[NUM_PRESETS][PRESET_SIZE] = {
        //Gentle
        {127, 89,  10, 61, 87, 21},
        //Punchy
        {127, 76,  33, 33, 67, 42},
        //Limiter
        {127, 114, 127, 0, 64, 11},
        //Squash
        {127, 64,  60, 22, 59, 64}
    };

    if(npreset >= NUM_PRESETS)
        npreset = NUM_PRESETS - 1;
    for(int n = 0; n < PRESET_SIZE; ++n)
        changepar(n, presets[npreset][n]);
    Ppreset = npreset;
    cleanup();
}

void ZynComp::changepar(int npar, unsigned char value)
{
    if(value > 127)
        value = 127;
    switch(npar) {
        case 0:
            setvolume(value);
            break;
        case 1:
            Pthreshold = value;
            apply();
            break;
        case 2:
            Pratio = value;
            apply();
            break;
        case 3:
            Pattack = value;
            apply();
            break;
        case 4:
            Prelease = value;
            apply();
            break;
        case 5:
            Pmakeup = value;
            apply();
            break;
    }
}

unsigned char ZynComp::getpar(int npar) const
{
    switch(npar) {
        case 0:  return Pvolume;
        case 1:  return Pthreshold;
        case 2:  return Pratio;
        case 3:  return Pattack;
        case 4:  return Prelease;
        case 5:  return Pmakeup;
        default: return 0; //in case of bogus parameter number
    }
}

}
