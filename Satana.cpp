/*
  ZYNNM XT - Satana.cpp - saturation effect
  Based on the LADSPA plugin "Satana" by Jean Zundel <jzu@free.fr> (2012), GNU GPL version 3 or later.
  Adapted as an effect of ZynAddSubFX (GNU GPL version 2 or later).
*/

#include "Satana.h"
#include <cmath>
#include <rtosc/ports.h>
#include <rtosc/port-sugar.h>

namespace zyn {

#define rObject Satana
#define rBegin [](const char *msg, rtosc::RtData &d) {
#define rEnd }

rtosc::Ports Satana::ports = {
    {"preset::i", rProp(parameter)
                  rOptions(Warm, Crunch, Fire, Subtle)
                  rDoc("Instrument Presets"), 0,
                  rBegin;
                  rObject *o = (rObject*)d.obj;
                  if(rtosc_narguments(msg))
                      o->setpreset(rtosc_argument(msg, 0).i);
                  else
                      d.reply(d.loc, "i", o->Ppreset);
                  rEnd},
    rEffParVol(rDefault(127)),
    rEffParPan(),
    rEffPar(Pcompress,   2, rShort("comp"), rLinear(0, 127), rDefault(13),
            "Compression (how many times the sine is applied)"),
    rEffPar(Pselect,     3, rShort("sel"),  rLinear(0, 127), rDefault(64),
            "Selectivity (all harmonics ... only a few)"),
    rEffPar(Pefficiency, 4, rShort("eff"),  rLinear(0, 127), rDefault(64),
            "Efficiency (size of the filter: 5 to 25 taps)"),
    rEffPar(Plevel,      5, rShort("level"), rLinear(0, 127), rDefault(110),
            "Output level"),
};
#undef rBegin
#undef rEnd
#undef rObject

Satana::Satana(EffectParams pars)
    :Effect(pars),
      Pvolume(127),
      Pcompress(13),
      Pselect(64),
      Pefficiency(64),
      Plevel(110)
{
    setpreset(Ppreset);
    cleanup();
}

//Cleanup the effect
void Satana::cleanup(void)
{
    chl.clear();
    chr.clear();
}

//Effect output
void Satana::out(const Stereo<float *> &smp)
{
    const int   compr = (Pcompress * 10 + 63) / 127;                 // 0..10
    const float selec = Pselect * 10.0f / 127.0f;                    // 0..10
    const int   effic = (Pefficiency * 10 + 63) / 127;               // 0..10 (5, 7 ... 25 taps)
    const float gain  = Plevel / 127.0f;                             // 0..1

    for(int i = 0; i < buffersize; ++i) {
        efxoutl[i] = chl.process(smp.l[i] * pangainL * 1.4142136f, compr, selec, effic, gain);
        efxoutr[i] = chr.process(smp.r[i] * pangainR * 1.4142136f, compr, selec, effic, gain);
    }
}

//Parameter control
void Satana::setvolume(unsigned char _Pvolume)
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

void Satana::setpreset(unsigned char npreset)
{
    const int     PRESET_SIZE = 6;
    const int     NUM_PRESETS = 4;
    unsigned char presets[NUM_PRESETS][PRESET_SIZE] = {
        //Warm
        {127, 64, 13, 64, 64, 110},
        //Crunch
        {127, 64, 38, 51, 76, 100},
        //Fire
        {127, 64, 89, 38, 102, 90},
        //Subtle
        {64,  64, 6,  64, 38, 127}
    };

    if(npreset >= NUM_PRESETS)
        npreset = NUM_PRESETS - 1;
    for(int n = 0; n < PRESET_SIZE; ++n)
        changepar(n, presets[npreset][n]);
    if(!insertion) //lower the volume if this is system effect
        changepar(0, (int) (presets[npreset][0] / 1.5f));
    Ppreset = npreset;
    cleanup();
}

void Satana::changepar(int npar, unsigned char value)
{
    switch(npar) {
        case 0:
            setvolume(value);
            break;
        case 1:
            setpanning(value);
            break;
        case 2:
            Pcompress = value;
            break;
        case 3:
            Pselect = value;
            break;
        case 4:
            Pefficiency = value;
            break;
        case 5:
            Plevel = value;
            break;
    }
}

unsigned char Satana::getpar(int npar) const
{
    switch(npar) {
        case 0:  return Pvolume;
        case 1:  return Ppanning;
        case 2:  return Pcompress;
        case 3:  return Pselect;
        case 4:  return Pefficiency;
        case 5:  return Plevel;
        default: return 0; //in case of bogus parameter number
    }
}

}
