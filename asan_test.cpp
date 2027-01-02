// Memory test for ZynEngine: does what the plugin does when Reaper reopens a project.
// Usage: zyntest <preset.xmz> <reopen|two|doubleload>
#include "ZynEngine.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

static void nap (int ms) { std::this_thread::sleep_for (std::chrono::milliseconds (ms)); }

static std::string allPaths()   // the effect and filter settings the screen reads back
{
    std::vector<std::string> roots;
    for (int i = 0; i < 3; ++i) roots.push_back ("/part0/partefx" + std::to_string (i) + "/");
    for (int i = 0; i < 8; ++i) roots.push_back ("/insefx" + std::to_string (i) + "/");
    std::string out = "/part0/Pvolume\n/part0/Ppanning\n/part0/kit0/adpars/GlobalPar/GlobalFilter/Pfreq\n";
    for (const auto& r : roots)
    {
        out += r + "efftype\n" + r + "preset\n" + r + "filterpars/Pfreq\n" + r + "filterpars/Pq\n";
        for (int p = 0; p < 16; ++p) out += r + "parameter" + std::to_string (p) + "\n";
    }
    return out;
}

struct Instance
{
    ZynEngine engine { 44100, 512 };
    std::atomic<bool> running { false };
    std::thread audio;

    void start()
    {
        running = true;
        audio = std::thread ([this]
        {
            float l[512], r[512];
            for (int n = 0; running; ++n)
            {
                if (n % 40 == 0) { unsigned char on[3]  = { 0x90, 60, 100 }; engine.midi (on, 3); }
                if (n % 40 == 20){ unsigned char off[3] = { 0x80, 60, 0 };   engine.midi (off, 3); }
                engine.render (l, r, 512);
                nap (3);
            }
        });
    }
    void readBack()
    {
        engine.query (allPaths().c_str());
        std::vector<char> text (1 << 20);
        for (int i = 0; i < 500 && engine.result (text.data(), (int) text.size()) == 0; ++i) nap (10);
    }
    void moveKnobs()   // like an LFO on cutoff and panning
    {
        for (int i = 0; i < 200; ++i)
        {
            engine.setParam ("/part0/kit0/adpars/GlobalPar/GlobalFilter/Pfreq", 40 + i % 60);
            engine.setParam ("/part0/Ppanning", 30 + i % 60);
            nap (2);
        }
    }
    ~Instance() { running = false; if (audio.joinable()) audio.join(); }
};

static void session (const char* preset, bool doubleLoad)
{
    Instance a;
    a.engine.load (preset);
    if (doubleLoad) { nap (300); a.engine.load (preset); nap (300); }
    a.start();
    nap (1200);
    a.readBack();
    a.moveKnobs();
    if (a.engine.save ("roundtrip.xmz")) { a.engine.load ("roundtrip.xmz"); nap (1200); a.readBack(); }
}

int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    zynLogInit ("zyn-asan-log.txt");
    const std::string mode = argv[2];
    for (int round = 0; round < 12; ++round)
    {
        std::printf ("round %d\n", round); std::fflush (stdout);
        if (mode == "two")
        {
            std::thread other ([&] { session (argv[1], false); });
            session (argv[1], false);
            other.join();
        }
        else session (argv[1], mode == "doubleload");
    }
    std::puts ("FINISHED WITHOUT A MEMORY ERROR");
    return 0;
}
