#pragma once
// ZYNNM XT - stereo widening, the signal path.
// Based on stereo_widening.h v1.0 by Mattias Gustavsson (2025), MIT license / public domain:
// a short Haas delay on each channel (10 and 15 ms), four allpass filters in a row on each channel,
// and the result is added to the original signal with a "width" amount.
//
// Changes from the original: the delay and allpass lengths follow the sample rate (the original is fixed to
// 44.1 kHz), the two modulo operations per filter are plain counter wraps, and the same code serves
// an insert effect (dry + widened) and a send effect (only the added part).
#include <string.h>

namespace zyn {

struct StereoWidenCore
{
    enum { kScaleMax = 96000, kDelayL = 960, kDelayR = 1440, kAllpass = 1056 };   // room for up to 96 kHz

    float delayL[kDelayL], delayR[kDelayR];
    float apL[4][kAllpass], apR[4][kAllpass];
    int   lenDelayL, lenDelayR, lenAp[4];
    int   idxDelayL, idxDelayR, idxApL[4], idxApR[4];

    StereoWidenCore() { setSampleRate(44100.0f); }

    void clear()
    {
        memset(delayL, 0, sizeof(delayL));
        memset(delayR, 0, sizeof(delayR));
        memset(apL, 0, sizeof(apL));
        memset(apR, 0, sizeof(apR));
        idxDelayL = idxDelayR = 0;
        for(int i = 0; i < 4; ++i)
            idxApL[i] = idxApR[i] = 0;
    }

    // lengths in samples: 441 and 661 for the delays, 220 + 88 * i for the allpass filters, at 44.1 kHz
    void setSampleRate(float sr)
    {
        const float scale = (sr > 8000.0f ? sr : 44100.0f) / 44100.0f;
        lenDelayL = fit((int)(441.0f * scale + 0.5f), kDelayL);
        lenDelayR = fit((int)(661.0f * scale + 0.5f), kDelayR);
        for(int i = 0; i < 4; ++i)
            lenAp[i] = fit((int)((220.0f + 88.0f * (float)i) * scale + 0.5f), kAllpass);
        clear();
    }

    // dry: true = in + widened (insert effect), false = only the widened part (send effect)
    inline void process(float inL, float inR, float width, bool dry, float &outL, float &outR)
    {
        // haas delay
        float wl = delayL[idxDelayL];
        delayL[idxDelayL] = inL;
        if(++idxDelayL >= lenDelayL)
            idxDelayL = 0;
        float wr = delayR[idxDelayR];
        delayR[idxDelayR] = inR;
        if(++idxDelayR >= lenDelayR)
            idxDelayR = 0;

        // four allpass filters in a row on each side
        for(int i = 0; i < 4; ++i) {
            const float dl = apL[i][idxApL[i]];
            const float ol = -0.6f * wl + dl;
            apL[i][idxApL[i]] = wl + 0.6f * ol;
            if(++idxApL[i] >= lenAp[i])
                idxApL[i] = 0;
            wl = ol;

            const float dr = apR[i][idxApR[i]];
            const float orr = -0.6f * wr + dr;
            apR[i][idxApR[i]] = wr + 0.6f * orr;
            if(++idxApR[i] >= lenAp[i])
                idxApR[i] = 0;
            wr = orr;
        }

        outL = (dry ? inL : 0.0f) + width * wl;
        outR = (dry ? inR : 0.0f) + width * wr;
    }

private:
    static int fit(int n, int cap) { return n < 1 ? 1 : (n > cap ? cap : n); }
};

}   // namespace zyn
