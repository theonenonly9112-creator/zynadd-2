/*
  ZYNNM XT - StereoWide.h - stereo widening effect
  Based on stereo_widening.h v1.0 by Mattias Gustavsson (2025), MIT license / public domain.
  Adapted as an effect of ZynAddSubFX (GNU GPL version 2 or later).
*/
#ifndef STEREOWIDE_H
#define STEREOWIDE_H

#include "Effect.h"
#include "StereoWidenCore.h"

namespace zyn {

/**Stereo widening: Haas delay and allpass filters added to the original signal*/
class StereoWide:public Effect
{
    public:
        StereoWide(EffectParams pars);
        ~StereoWide() {}
        void out(const Stereo<float *> &smp);
        void setpreset(unsigned char npreset);
        void changepar(int npar, unsigned char value);
        unsigned char getpar(int npar) const;
        void cleanup(void);

        static rtosc::Ports ports;

    private:
        //Parameters
        unsigned char Pvolume;   //Volume or D/W
        unsigned char Pwidth;    //amount of widening (0..127 -> 0..1.5)

        void setvolume(unsigned char _Pvolume);

        StereoWidenCore core;
};

}

#endif
