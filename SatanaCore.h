#pragma once
// ZYNNM XT - Satana saturation, the signal path.
// Based on the LADSPA plugin "Satana" by Jean Zundel <jzu@free.fr> (2012), GNU GPL version 3 or later.
// The original works on whole buffers; here every sample is handled as it arrives (a few samples of delay)
// so it works with the small blocks of the synth.
#include <cmath>

namespace zyn {

struct SatanaCore
{
    enum { HLF = 12, LEN = 25, MASK = 31 };   // 25 filter taps, history of 32 samples

    float    hist[32];
    unsigned w;

    SatanaCore() { clear(); }

    void clear()
    {
        for(int i = 0; i < 32; ++i)
            hist[i] = 0.0f;
        w = 0;
    }

    // compr 0..10 (how many times the sine is applied), selec 0..10 (how selective the filtering is),
    // effic 0..10 (a row of the filter table: 5 to 25 taps), gain 0..1
    inline float process(float x, int compr, float selec, int effic, float gain)
    {
        static const float matrix[11][25] = {
#include "SatanaMatrix.inc"
        };
        const float halfpi = 1.57079632679489661923f;
        const float clip   = (float)compr / 5.0f;

        // clipping: the positive half is rounded, the negative half is cut (like a triode), then the compression
        float v = x;
        if(v > 0.0f)
            v = sinf(sinf(v * halfpi) * halfpi) / (1.0f + clip) * clip + v * (1.0f - clip);
        else if(v < -(1.0f - clip / 2.0f))
            v = -(1.0f - clip / 2.0f);
        for(int c = 0; c < compr; ++c)
            v = sinf(v * halfpi);

        hist[w & MASK] = v;
        ++w;

        // the sample in the middle of the last 25, filtered with the chosen row of the table
        const float *row = matrix[effic < 0 ? 0 : (effic > 10 ? 10 : effic)];
        float        sum = 0.0f;
        for(int k = 0; k < LEN; ++k)
            sum += hist[(w - LEN + k) & MASK] * row[k];
        const float xc   = hist[(w - LEN + HLF) & MASK];
        const float ax   = fabsf(xc);
        const float f    = powf(ax, selec);
        const float sign = (xc < 0.0f) ? -1.0f : 1.0f;
        return (f * fabsf(sum) + (1.0f - f) * ax) * gain * sign;
    }
};

}   // namespace zyn
