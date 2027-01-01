// ZynLfo.h - LFO modulation for ZYNNM XT. Plain C++ (no JUCE, no engine headers).
// The caller holds `lock` around every call.
#pragma once
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace zyn {

struct LfoBank
{
    static constexpr int kLfos = 3, kMaxRoutes = 8;
    struct Lfo   { int shape = 0, rate = 2; double phase = 0.0; float held = 0.0f; };
    struct Route { std::string path; int lfo = 0, base = 0, depth = 25, last = -1; };

    std::mutex lock;
    Lfo lfo[kLfos];
    std::vector<Route> routes;
    int assigning = -1;   // LFO waiting for a knob to be turned

    // Oscillator section, switches and menus can't be modulated.
    static bool allowed (const std::string& path, int value)
    {
        static const char* no[] = { "Oscil", "oscil", "FMSmp", "Phmag", "Phphase", "Parp_", "Pseq_", "nabled", "Pmuted", "Pstereo",
            "PStereo", "receive", "portamento.portamento", "Ppolymode", "Plegatomode", "Pprotect", "Pcontinous", "Pforcedrelease",
            "Plinearenvelope", "Hrandgrouping", "Preson", "efftype", "preset", "type", "Pmode", "prepare", "Prcvchn", "stages", "category" };
        if (value < 0 || value > 127) return false;
        for (const char* n : no) if (path.find (n) != std::string::npos) return false;
        return true;
    }

    void knobMoved (const std::string& path, int value)
    {
        for (auto& r : routes)
            if (r.path == path) { r.base = value; r.last = -1; assigning = -1; return; }
        if (assigning < 0 || (int) routes.size() >= kMaxRoutes || ! allowed (path, value)) return;
        Route r;
        r.path = path;  r.lfo = assigning;  r.base = value;
        routes.push_back (r);
        assigning = -1;
    }

    static float wave (const Lfo& l)   // -1..+1
    {
        const float p = (float) l.phase;
        switch (l.shape)
        {
            case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;   // triangle
            case 2:  return 2.0f * p - 1.0f;                                // saw up
            case 3:  return 1.0f - 2.0f * p;                                // saw down
            case 4:  return p < 0.5f ? 1.0f : -1.0f;                        // square
            case 5:  return l.held;                                         // random steps
            default: return std::sin (6.2831853f * p);
        }
    }

    // Move the LFOs on and report only the values that changed.
    template <typename Send>
    void tick (double dt, double bpm, Send send)
    {
        // beats per cycle; negative = fixed Hz
        static const double rates[12] = { 16, 8, 4, 2, 1, 0.5, 0.25, -0.5, -1, -2, -4, -8 };
        for (auto& l : lfo)
        {
            const double r = rates[l.rate < 0 || l.rate > 11 ? 2 : l.rate];
            l.phase += dt * (r < 0 ? -r : bpm / 60.0 / r);
            if (l.phase >= 1.0)
            {
                l.phase -= std::floor (l.phase);
                l.held = (float) (std::rand() % 2001 - 1000) / 1000.0f;
            }
        }
        for (auto& r : routes)
        {
            int v = r.base + (int) std::lround (wave (lfo[r.lfo]) * r.depth * 0.64f);
            v = v < 0 ? 0 : (v > 127 ? 127 : v);
            if (v != r.last) { r.last = v; send (r.path.c_str(), v); }
        }
    }

    std::string toText() const
    {
        std::ostringstream o;
        for (const auto& l : lfo) o << l.shape << ' ' << l.rate << ' ';
        for (const auto& r : routes) o << r.path << ' ' << r.lfo << ' ' << r.base << ' ' << r.depth << ' ';
        return o.str();
    }

    void fromText (const std::string& text)
    {
        routes.clear();
        assigning = -1;
        std::istringstream in (text);
        for (auto& l : lfo) in >> l.shape >> l.rate;
        Route r;
        while ((int) routes.size() < kMaxRoutes && in >> r.path >> r.lfo >> r.base >> r.depth)
            if (r.lfo >= 0 && r.lfo < kLfos) routes.push_back (r);
    }
};

}
