#pragma once
// Value_Smoothing_Filter.h - minimal 1-pole exponential parameter smoother
// Compatibility shim for CombFilterBank in ZynAddSubFX 3.0.3 (not bundled in 3.0.3 tarball).

#include <cmath>

namespace zyn {

class Value_Smoothing_Filter
{
public:
    Value_Smoothing_Filter()
        : sr_(44100.0f), cutoff_(1.0f), thresh_(0.001f), coeff_(0.0f), state_(0.0f)
    {
        recalc();
    }

    void sample_rate(float sr)
    {
        sr_ = (sr > 1.0f) ? sr : 1.0f;
        recalc();
    }

    void cutoff(float hz)
    {
        cutoff_ = (hz > 0.0f) ? hz : 0.01f;
        recalc();
    }

    void thresh(float t)
    {
        thresh_ = (t > 0.0f) ? t : 1.0e-5f;
    }

    void reset(float val)
    {
        state_ = val;
    }

    // Returns false when already settled at target (caller may fill buffer with constant target).
    bool apply(float *out, unsigned int n, float target)
    {
        if(n == 0 || !out)
            return false;
        if(std::fabs(state_ - target) <= thresh_) {
            state_ = target;
            return false;
        }
        const float c = coeff_;
        float s = state_;
        for(unsigned int i = 0; i < n; ++i) {
            s += c * (target - s);
            out[i] = s;
        }
        state_ = s;
        return true;
    }

private:
    void recalc()
    {
        constexpr float kTwoPi = 6.283185307179586f;
        coeff_ = 1.0f - std::exp(-kTwoPi * cutoff_ / sr_);
        if(coeff_ < 0.0f) coeff_ = 0.0f;
        if(coeff_ > 1.0f) coeff_ = 1.0f;
    }

    float sr_;
    float cutoff_;
    float thresh_;
    float coeff_;
    float state_;
};

} // namespace zyn
