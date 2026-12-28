#pragma once
// ZYNNM XT - stereo compressor, the signal path.
// Based on the mono compressor of CAPS, Copyright 2004-5 Tim Goetze <tim@quitte.de>, Steve Harris,
// GNU GPL version 2 or later (http://quitte.de/dsp/).
//
// Changes from the original:
//  - stereo: both channels have their own state (sum, amp, env, gain ... [2]) and are processed independently
//  - attack and release are limited to 1 ms or more BEFORE the exponent is calculated (0 divided by zero)
//  - no pow() or log10() in the per-sample loop: the dB maths use small polynomials (error below 0.001 dB)
//  - the envelope never falls below a small floor, input that is not a number is treated as silence
//  - no plugin wrappers (LADSPA ports, sample_func_t), just process (left, right, frames)
#include <cmath>
#include <cstring>
#include <stdint.h>

namespace zyn {

static const float kKnee     = 3.25f;     // knee radius in dB (the CAPS default)
static const float kEnvFloor = 1.0e-9f;   // the envelope never drops below this (about -180 dB)
static const float kMinGain  = 1.0e-5f;   // and neither does the gain (-100 dB)
static const float kMinTime  = 0.001f;    // attack and release are at least 1 ms

struct ZynCompDsp
{
    enum { RMS_LEN = 64 };

    // ---- the five controls ----
    float threshold;   // dB, level where the compression starts
    float ratio;       // 1:n
    float attack;      // seconds
    float release;     // seconds
    float makeup;      // dB, gain after the compression

    // ---- state of the two channels ----
    float  sum[2], amp[2], env[2], gain[2], gain_t[2];
    float  rmsbuf[2][RMS_LEN];
    double rmssum[2];
    int    rmspos[2];
    int    count;

    // ---- coefficients, calculated when a control or the sample rate changes ----
    float fs;
    bool  dirty;
    float ga, gr, ef_a, ef_ai, knee0, knee1, thr_l2, ratio_f, makeup_lin;

    ZynCompDsp()
        : threshold(-18.0f), ratio(4.0f), attack(0.01f), release(0.2f), makeup(6.0f), fs(44100.0f), dirty(true)
    {
        reset();
    }

    void reset()
    {
        for(int c = 0; c < 2; ++c) {
            sum[c] = 0.0f;
            amp[c] = 0.0f;
            env[c] = kEnvFloor;
            gain[c] = gain_t[c] = 1.0f;       // starts open (the original faded in from 0)
            std::memset(rmsbuf[c], 0, sizeof(rmsbuf[c]));
            rmssum[c] = 0.0;
            rmspos[c] = 0;
        }
        count = 0;
    }

    void setSampleRate(float sr)
    {
        fs    = sr > 1000.0f ? sr : 44100.0f;
        dirty = true;
    }

    void setParams(float thresholdDb, float ratio_, float attackSec, float releaseSec, float makeupDb)
    {
        threshold = thresholdDb;
        ratio     = ratio_;
        attack    = attackSec;
        release   = releaseSec;
        makeup    = makeupDb;
        dirty     = true;
    }

    // ---- fast maths (the original used lin2db and db2lin with log10 and pow) ----

    // log2 of a positive, normal float: exponent plus a polynomial of the mantissa (error 3e-5)
    static inline float fastLog2(float x)
    {
        union { float f; uint32_t i; } v;
        v.f = x;
        const int e = (int)((v.i >> 23) & 255u) - 127;
        v.i = (v.i & 0x007FFFFFu) | 0x3F800000u;
        const float t = v.f - 1.0f;
        const float p = ((((0.04343132f * t - 0.18773214f) * t + 0.40873417f) * t - 0.70571098f) * t
                         + 1.44126894f) * t + 0.0000318f;
        return (float)e + p;
    }

    // 2 to the power x: integer part by the exponent bits, fraction by a polynomial (error 7e-6)
    static inline float fastExp2(float x)
    {
        if(x < -100.0f) x = -100.0f;
        if(x > 60.0f)   x = 60.0f;
        int xi = (int)x;
        if(x < (float)xi) --xi;
        const float f = x - (float)xi;
        const float p = (((0.01367656f * f + 0.05166703f) * f + 0.24170999f) * f + 0.69293141f) * f + 1.0000073f;
        union { uint32_t i; float f; } s;
        s.i = (uint32_t)(xi + 127) << 23;
        return p * s.f;
    }

    // ---- once per buffer: exp(), pow() and the like ----
    void prepare()
    {
        // 0 or a negative time would divide by zero in exp (-1 / (fs * time)): 1 ms is the lowest
        // (written as "not greater or equal" so that a value that is not a number is caught too)
        const float att = !(attack  >= kMinTime) ? kMinTime : (attack  > 10.0f ? 10.0f : attack);
        const float rel = !(release >= kMinTime) ? kMinTime : (release > 10.0f ? 10.0f : release);
        const float rat = !(ratio   >= 1.0f)     ? 1.0f     : (ratio   > 100.0f ? 100.0f : ratio);
        float       thr = threshold;
        if(!(thr > -90.0f)) thr = -90.0f;     // (also catches "not a number")
        if(thr > 12.0f)     thr = 12.0f;

        ga      = (float)std::exp(-1.0 / ((double)fs * (double)att));
        gr      = (float)std::exp(-1.0 / ((double)fs * (double)rel));
        ef_a    = ga * 0.25f;
        ef_ai   = 1.0f - ef_a;
        ratio_f = (rat - 1.0f) / rat;
        knee0   = (float)std::pow(10.0, 0.05 * (double)(thr - kKnee));
        knee1   = (float)std::pow(10.0, 0.05 * (double)(thr + kKnee));
        thr_l2  = thr * (1.0f / 6.02059991f);           // log2 of the threshold as an amplitude
        float mk = makeup;
        if(!(mk > -60.0f)) mk = -60.0f;
        if(mk > 36.0f)     mk = 36.0f;
        makeup_lin = (float)std::pow(10.0, 0.05 * (double)mk);
        dirty = false;
    }

    // in place: left and right hold the input and are replaced by the compressed signal
    void process(float *left, float *right, int frames)
    {
        if(dirty)
            prepare();

        float *io[2] = {left, right};
        for(int i = 0; i < frames; ++i) {
            for(int c = 0; c < 2; ++c) {
                float x = io[c][i];
                if(!(std::fabs(x) < 1.0e6f))
                    x = 0.0f;                     // not a number, or absurdly loud: silence

                sum[c] += x * x;

                if(amp[c] > env[c])
                    env[c] = env[c] * ga + amp[c] * (1.0f - ga);
                else
                    env[c] = env[c] * gr + amp[c] * (1.0f - gr);
                if(env[c] < kEnvFloor)
                    env[c] = kEnvFloor;           // silence cannot push the envelope to 0 (log of 0)

                if((count & 3) == 3) {
                    // running RMS over 64 values, one new value every 4 samples
                    const float sq = sum[c] * 0.25f;
                    rmssum[c] -= rmsbuf[c][rmspos[c]];
                    rmssum[c] += (rmsbuf[c][rmspos[c]] = sq);
                    rmspos[c] = (rmspos[c] + 1) & (RMS_LEN - 1);
                    if(rmssum[c] < 1.0e-30)
                        rmssum[c] = 0.0;
                    amp[c] = (float)std::sqrt(rmssum[c] * (1.0 / RMS_LEN));
                    sum[c] = 0.0f;

                    float g;
                    if(env[c] < knee0)
                        g = 1.0f;
                    else if(env[c] < knee1) {
                        const float l2 = fastLog2(env[c]);                    // level in dB / 6.0206
                        const float xx = (l2 - (thr_l2 - kKnee * (1.0f / 6.02059991f))) * (6.02059991f / kKnee);
                        g = fastExp2(-kKnee * ratio_f * xx * xx * 0.25f * (1.0f / 6.02059991f));
                    } else
                        g = fastExp2((thr_l2 - fastLog2(env[c])) * ratio_f);
                    gain_t[c] = g < kMinGain ? kMinGain : g;
                }

                gain[c] = gain[c] * ef_a + gain_t[c] * ef_ai;
                io[c][i] = x * gain[c] * makeup_lin;
            }
            ++count;
        }
    }
};

}   // namespace zyn
