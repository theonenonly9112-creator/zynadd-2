/*
  ZYNNM XT - ZynComp.h - stereo compressor effect
  Based on the mono compressor of CAPS, Copyright 2004-5 Tim Goetze <tim@quitte.de>, Steve Harris (GNU GPL v2 or later).
  Adapted as an effect of ZynAddSubFX (GNU GPL v2 or later).
*/
#ifndef ZYNCOMP_H
#define ZYNCOMP_H

#include "Effect.h"
#include "ZynCompDsp.h"

namespace zyn {

/**Stereo compressor (the two channels are compressed independently)*/
class ZynComp:public Effect
{
    public:
        ZynComp(EffectParams pars);
        ~ZynComp() {}
        void out(const Stereo<float *> &smp);
        void setpreset(unsigned char npreset);
        void changepar(int npar, unsigned char value);
        unsigned char getpar(int npar) const;
        void cleanup(void);

        /**Compress a buffer in place (left and right are replaced by the result)*/
        void process(float *left, float *right, int frames);

        static rtosc::Ports ports;

        //The five controls in real units, ready to be shown by a user interface
        float threshold;   //dB       (-60 .. 0)
        float ratio;       //1:n      (1 .. 20)
        float attack;      //seconds  (0.001 .. 0.5)
        float release;     //seconds  (0.005 .. 2)
        float makeup;      //dB       (0 .. 24)

        //How the stored values 0..127 become real units (also used by the user interface)
        static float thresholdOf(unsigned char p) { return -60.0f + p * (60.0f / 127.0f); }
        static float ratioOf(unsigned char p)     { return 1.0f + p * (19.0f / 127.0f); }
        static float attackOf(unsigned char p)    { return 0.001f * powf(500.0f, p / 127.0f); }
        static float releaseOf(unsigned char p)   { return 0.005f * powf(400.0f, p / 127.0f); }
        static float makeupOf(unsigned char p)    { return p * (24.0f / 127.0f); }

    private:
        //Parameters (0..127)
        unsigned char Pvolume;     //Volume or D/W
        unsigned char Pthreshold;
        unsigned char Pratio;
        unsigned char Pattack;
        unsigned char Prelease;
        unsigned char Pmakeup;

        void setvolume(unsigned char _Pvolume);
        void apply(void);          //stored values -> real units -> compressor

        ZynCompDsp dsp;
};

}

#endif
