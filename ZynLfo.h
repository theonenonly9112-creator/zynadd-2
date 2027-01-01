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
    struct Point { float x, y, curve; };   // x, y: 0..1; curve -1..1 bends the line to the next point
    struct Lfo
    {
        int shape = 0, rate = 2;
        double phase = 0.0;
        float held = 0.0f;
        std::vector<Point> points;
    };
    struct Route { std::string path; int lfo = 0, base = 0, depth = 25, last = -1, oneWay = 0; };
    static constexpr int kMaxPoints = 32;

    LfoBank() { for (auto& l : lfo) setShape (l, 0); }

    // Ready-made shapes: 0 sine, 1 triangle, 2 saw up, 3 saw down, 4 square. 5 = random.
    static void setShape (Lfo& l, int shape)
    {
        l.shape = shape;
        if (shape == 5) return;
        auto& p = l.points;
        p.clear();
        if (shape == 1)      p = { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } };
        else if (shape == 2) p = { { 0, 0, 0 }, { 1, 1, 0 } };
        else if (shape == 3) p = { { 0, 1, 0 }, { 1, 0, 0 } };
        else if (shape == 4) p = { { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } };
        else for (int i = 0; i <= 16; ++i) p.push_back ({ i / 16.0f, 0.5f + 0.5f * std::sin (6.2831853f * i / 16.0f), 0 });
    }

    static float level (const Lfo& l, float x)   // height of the drawn shape, 0..1
    {
        const auto& p = l.points;
        for (size_t i = 0; i + 1 < p.size(); ++i)
        {
            if (x > p[i + 1].x) continue;
            const float w = p[i + 1].x - p[i].x;
            if (w <= 0.0f) continue;
            const float t = std::pow ((x - p[i].x) / w, std::exp (p[i].curve * 2.5f));
            return p[i].y + (p[i + 1].y - p[i].y) * t;
        }
        return p.empty() ? 0.5f : p.back().y;
    }

    // How far a link moves its knob, before limiting to 0..127.
    static int offset (const Route& r, float w)
    {
        return (int) std::lround (r.oneWay ? (w + 1.0f) * 0.5f * r.depth * 1.27f : w * r.depth * 0.64f);
    }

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
        return l.shape == 5 ? l.held : level (l, (float) l.phase) * 2.0f - 1.0f;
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
            int v = r.base + offset (r, wave (lfo[r.lfo]));
            v = v < 0 ? 0 : (v > 127 ? 127 : v);
            if (v != r.last) { r.last = v; send (r.path.c_str(), v); }
        }
    }

    std::string toText() const
    {
        std::ostringstream o;
        o << "v2 ";
        for (const auto& l : lfo)
        {
            o << l.shape << ' ' << l.rate << ' ' << l.points.size() << ' ';
            for (const auto& p : l.points) o << p.x << ' ' << p.y << ' ' << p.curve << ' ';
        }
        for (const auto& r : routes) o << r.path << ' ' << r.lfo << ' ' << r.base << ' ' << r.depth << ' ' << r.oneWay << ' ';
        return o.str();
    }

    void fromText (const std::string& text)   // also reads the first LFO version
    {
        routes.clear();
        assigning = -1;
        std::istringstream in (text);
        const bool v2 = text.compare (0, 3, "v2 ") == 0;
        std::string tag;
        if (v2) in >> tag;
        for (auto& l : lfo)
        {
            int shape = 0, rate = 2, count = 0;
            in >> shape >> rate;
            l.rate = rate;
            setShape (l, shape);
            if (! v2 || ! (in >> count) || count < 0 || count > kMaxPoints) continue;
            l.points.assign ((size_t) count, Point { 0, 0, 0 });
            for (auto& p : l.points) in >> p.x >> p.y >> p.curve;
        }
        Route r;
        while ((int) routes.size() < kMaxRoutes && in >> r.path >> r.lfo >> r.base >> r.depth)
        {
            r.oneWay = 0;
            if (v2) in >> r.oneWay;
            if (r.lfo >= 0 && r.lfo < kLfos) routes.push_back (r);
        }
    }
};

}
