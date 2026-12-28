/*
  ZYNNM XT - StereoWide.cpp - stereo widening effect
  Based on stereo_widening.h v1.0 by Mattias Gustavsson (2025), MIT license / public domain.
  Adapted as an effect of ZynAddSubFX (GNU GPL version 2 or later).
*/

#include "StereoWide.h"
#include <cmath>
#include <rtosc/ports.h>
#include <rtosc/port-sugar.h>

namespace zyn {

#define rObject StereoWide
#define rBegin [](const char *msg, rtosc::RtData &d) {
#define rEnd }

rtosc::Ports StereoWide::ports = {
    {"preset::i", rProp(parameter)
                  rOptions(Subtle, Wide, Huge, Extreme)
                  rDoc("Instrument Presets"), 0,
                  rBegin;
                  rObject *o = (rObject*)d.obj;
                  if(rtosc_narguments(msg))
                      o->setpreset(rtosc_argument(msg, 0).i);
                  else
                      d.reply(d.loc, "i", o->Ppreset);
                  rEnd},
    rEffParVol(rDefault(127)),
    rEffPar(Pwidth, 1, rShort("width"), rLinear(0, 127), rDefault(50),
            "Amount of widening"),
};
#undef rBegin
#undef rEnd
#undef rObject

StereoWide::StereoWide(EffectParams pars)
    :Effect(pars),
      Pvolume(127),
      Pwidth(50)
{
    core.setSampleRate(samplerate_f);
    setpreset(Ppreset);
    cleanup();
}

//Cleanup the effect
void StereoWide::cleanup(void)
{
    core.clear();
}

//Effect output
void StereoWide::out(const Stereo<float *> &smp)
{
    const float width = Pwidth * (1.5f / 127.0f);
    const bool  dry   = (insertion != 0);   //an insert effect gives dry + widened, a send effect only the widened part

    for(int i = 0; i < buffersize; ++i)
        core.process(smp.l[i], smp.r[i], width, dry, efxoutl[i], efxoutr[i]);
}

//Parameter control
void StereoWide::setvolume(unsigned char _Pvolume)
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

void StereoWide::setpreset(unsigned char npreset)
{
    const int     PRESET_SIZE = 2;
    const int     NUM_PRESETS = 4;
    unsigned char presets[NUM_PRESETS][PRESET_SIZE] = {
        //Subtle
        {127, 25},
        //Wide
        {127, 50},
        //Huge
        {127, 85},
        //Extreme
        {127, 127}
    };

    if(npreset >= NUM_PRESETS)
        npreset = NUM_PRESETS - 1;
    for(int n = 0; n < PRESET_SIZE; ++n)
        changepar(n, presets[npreset][n]);
    Ppreset = npreset;
    cleanup();
}

void StereoWide::changepar(int npar, unsigned char value)
{
    switch(npar) {
        case 0:
            setvolume(value);
            break;
        case 1:
            Pwidth = value;
            break;
    }
}

unsigned char StereoWide::getpar(int npar) const
{
    switch(npar) {
        case 0:  return Pvolume;
        case 1:  return Pwidth;
        default: return 0; //in case of bogus parameter number
    }
}

}
