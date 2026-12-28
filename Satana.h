/*
  ZYNNM XT - Satana.h - saturation effect
  Based on the LADSPA plugin "Satana" by Jean Zundel <jzu@free.fr> (2012), GNU GPL version 3 or later.
  Adapted as an effect of ZynAddSubFX (GNU GPL version 2 or later).
*/
#ifndef SATANA_H
#define SATANA_H

#include "Effect.h"
#include "SatanaCore.h"

namespace zyn {

/**Satana saturation effect*/
class Satana:public Effect
{
    public:
        Satana(EffectParams pars);
        ~Satana() {}
        void out(const Stereo<float *> &smp);
        void setpreset(unsigned char npreset);
        void changepar(int npar, unsigned char value);
        unsigned char getpar(int npar) const;
        void cleanup(void);

        static rtosc::Ports ports;

    private:
        //Parameters
        unsigned char Pvolume;    //Volume or D/W
        unsigned char Pcompress;  //how many times the sine is applied   (0..127 -> 0..10)
        unsigned char Pselect;    //selectivity of the filtering          (0..127 -> 0..10)
        unsigned char Pefficiency;//size of the filter, 5 to 25 taps     (0..127 -> 5..25)
        unsigned char Plevel;     //output level                          (0..127 -> 0..1)

        void setvolume(unsigned char _Pvolume);

        SatanaCore chl, chr;
};

}

#endif
