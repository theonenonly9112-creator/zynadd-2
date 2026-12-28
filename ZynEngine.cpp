// ZynEngine.cpp - starts the ZynAddSubFX engine inside our own program.
// Pattern copied from src/Plugin/ZynAddSubFX/ZynAddSubFX.cpp (the DPF plugin).
#include "ZynEngine.h"

#include "Misc/Master.h"
#include "Misc/Part.h"
#include "Misc/MiddleWare.h"
#include "Misc/Config.h"
#include "Misc/Util.h"
#include "globals.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <array>
#include <vector>
#include <mutex>
#include <string>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <atomic>
#include <vector>
#include "Params/ADnoteParameters.h"
#include "Synth/OscilGen.h"
#include <ctime>
#include <thread>
#include <utility>

// ---- diary file ----
static char g_logPath[1024] = "zynnm-j5-log.txt";

void zynLogInit (const char* path)
{
    std::snprintf (g_logPath, sizeof (g_logPath), "%s", path);
    if (FILE* f = std::fopen (g_logPath, "a")) std::fclose (f);
}

void zynLog (const char* message)
{
    if (FILE* f = std::fopen (g_logPath, "a"))
    {
        std::fprintf (f, "%s\n", message);
        std::fflush (f);
        std::fclose (f);
    }
}

// The engine's Nio library (InMgr.cpp) expects the program to provide this global,
// exactly like the original main.cpp does.
zyn::MiddleWare* middleware = nullptr;

struct ZynEngine::Impl
{
    zyn::Config               config;
    zyn::SYNTH_T              synth;
    zyn::MiddleWare*          middleware = nullptr;
    std::atomic<zyn::Master*> master { nullptr };
    std::atomic<bool>         running { false };
    std::thread               worker;
    unsigned                  sampleRate = 44100;
    std::mutex                 queueLock;
    std::map<std::string, int> queue;   // only the newest value of each setting is kept
    std::mutex jobLock;
    std::string toLoad, toSave, toQuery, answer;
    std::atomic<int> saved { 0 };   // 1 = written, -1 = failed
    std::atomic<int> wanted { -1 };
    std::mutex waveLock;
    float picture[256] = {};
    int pictureSlot = -1;

    // The middleware may replace the Master (for example when a file is loaded).
    static void masterChanged (void* self, zyn::Master* m)
    {
        static_cast<Impl*> (self)->master.store (m);
        m->setMasterChangedCallback (masterChanged, self);
    }
};

namespace
{
struct Catch : public rtosc::RtData   // collects the answer to one question
{
    char type = 0;
    int i = 0;
    float f = 0;
    void reply (const char*, const char* args, ...) override
    {
        va_list va;
        va_start (va, args);
        type = args[0];
        if (type == 'i' || type == 'c') i = va_arg (va, int);
        if (type == 'f') f = (float) va_arg (va, double);
        va_end (va);
    }
    void reply (const char* msg) override
    {
        type = rtosc_type (msg, 0);
        if (type == 'i' || type == 'c') i = rtosc_argument (msg, 0).i;
        if (type == 'f') f = rtosc_argument (msg, 0).f;
    }
};
}

template <typename T>
static void runPresetJobs (T* impl)
{
    std::string load, save, ask;
    {
        std::lock_guard<std::mutex> lock (impl->jobLock);
        load.swap (impl->toLoad);
        save.swap (impl->toSave);
        ask.swap (impl->toQuery);
    }
    if (! load.empty())
    {
        zynLog (("preset: loading " + load).c_str());
        const std::string end = load.size() > 4 ? load.substr (load.size() - 4) : std::string();
        if (end == ".xiz" || end == ".XIZ") impl->middleware->transmitMsg ("/load_xiz", "is", 0, load.c_str());
        else                                impl->middleware->transmitMsg ("/load_xmz", "s", load.c_str());
        zynLog ("preset: load sent");
    }
    if (! save.empty())
        impl->saved = impl->middleware->spawnMaster()->saveXML (save.c_str()) >= 0 ? 1 : -1;
    if (ask.empty()) return;

    std::string out;
    size_t from = 0;
    while (from < ask.size())
    {
        size_t to = ask.find ('\n', from);
        if (to == std::string::npos) to = ask.size();
        const std::string path = ask.substr (from, to - from);
        from = to + 1;
        char msg[1024], loc[1024] = {};
        if (path.empty() || rtosc_message (msg, sizeof (msg), path.c_str(), "") == 0) continue;
        Catch d;
        d.loc = loc;
        d.loc_size = sizeof (loc);
        d.obj = impl->middleware->spawnMaster();
        zyn::Master::ports.dispatch (msg, d, true);
        int v;
        if (d.type == 'i' || d.type == 'c') v = d.i;
        else if (d.type == 'T') v = 1;
        else if (d.type == 'F') v = 0;
        else if (d.type == 'f') v = (int) std::lround (path.find ("Lfo/Pfreq") != std::string::npos ? d.f * 127.0f : d.f);
        else continue;
        out += path + " " + std::to_string (v) + "\n";
    }
    std::lock_guard<std::mutex> lock (impl->jobLock);
    impl->answer = out.empty() ? std::string ("\n") : out;
}
ZynEngine::ZynEngine (int sampleRate, int bufferSize)
    : impl (new Impl)
{
    zynLog ("ZynEngine: Config and SYNTH_T created");
    impl->sampleRate        = (unsigned) sampleRate;
    impl->synth.samplerate  = (unsigned) sampleRate;
    impl->synth.buffersize  = bufferSize;
    impl->synth.alias();

    zyn::sprng ((zyn::prng_t) std::time (nullptr));

    // No UDP port is opened (patched out of MiddleWare.cpp), so no firewall prompt.
    zynLog ("ZynEngine: creating MiddleWare");
    impl->middleware = new zyn::MiddleWare (std::move (impl->synth), &impl->config);
    zynLog ("ZynEngine: MiddleWare created");
    ::middleware = impl->middleware;
    Impl::masterChanged (impl, impl->middleware->spawnMaster());
    zynLog ("ZynEngine: Master created");

    impl->running = true;
    zynLog ("ZynEngine: starting middleware thread");
    impl->worker  = std::thread ([this]
    {
        int padMade = 0;   // one bit per kit layer
        while (impl->running)
        {
            std::map<std::string, int> changes;
            {
                std::lock_guard<std::mutex> lock (impl->queueLock);
                changes.swap (impl->queue);
            }
            const int slot = impl->wanted.exchange (-1);
            if (slot >= 0)
            {
                zyn::Master* m = impl->middleware->spawnMaster();
                auto& v = m->part[0]->kit[0].adpars->VoicePar[slot % 8];
                zyn::OscilGen* o = slot < 8 ? v.OscilSmp : v.FMSmp;
                std::vector<float> s (m->synth.oscilsize, 0.0f);
                o->get (s.data(), -1.0f);
                std::lock_guard<std::mutex> lock (impl->waveLock);
                for (int i = 0; i < 256; ++i) impl->picture[i] = s[i * s.size() / 256];
                impl->pictureSlot = slot;
            }
            runPresetJobs (impl);
            for (int pass = 0; pass < 4; ++pass)   // order: effect type, settings, effect knobs, rebuilds
            for (const auto& c : changes)
                if (pass != (c.first.find ("/prepare") != std::string::npos ? 3 : c.first.find ("/parameter") != std::string::npos ? 2
                             : c.first.find ("/efftype") != std::string::npos ? 0 : 1)) continue;
                else if (c.first.find ("Ppadenabled") != std::string::npos && c.second) { padMade |= 1 << std::atoi (c.first.c_str() + 10); impl->middleware->transmitMsg (c.first.c_str(), "T"); }
                else if (c.first.find ("/padpars/") != std::string::npos && ! (padMade & (1 << std::atoi (c.first.c_str() + 10)))
               && impl->middleware->spawnMaster()->part[0]->kit[std::atoi (c.first.c_str() + 10)].padpars == nullptr) continue;   // PADsynth not created yet
                else
                if (c.first.find ("/prepare") != std::string::npos)   // rebuild the waveform
                    impl->middleware->transmitMsg (c.first.c_str(), "");
                else if (c.first.find ("PFMEnabled") != std::string::npos)   // a list, not an on/off switch
                    impl->middleware->transmitMsg (c.first.c_str(), "i", c.second);
                else if (c.first.find ("PStereo") != std::string::npos || c.first.find ("Pmuted") != std::string::npos
                || c.first.find (".receive") != std::string::npos || c.first.find ("portamento.portamento") != std::string::npos
                || c.first.find ("Ppolymode") != std::string::npos || c.first.find ("Plegatomode") != std::string::npos || c.first.find ("Penabled") != std::string::npos
                || c.first.find ("Pprotectthefundamental") != std::string::npos || c.first.find ("Pcontinous") != std::string::npos
                || c.first.find ("Pforcedrelease") != std::string::npos || c.first.find ("Plinearenvelope") != std::string::npos || c.first.find ("Hrandgrouping") != std::string::npos
      || c.first.find ("Enabled") != std::string::npos || c.first.find ("subenabled") != std::string::npos
                || c.first.find ("adenabled") != std::string::npos || c.first.find ("Pstereo") != std::string::npos || c.first.find ("Presonance") != std::string::npos)
                    impl->middleware->transmitMsg (c.first.c_str(), c.second ? "T" : "F");   // on/off switch
                else if (c.first.find ("Lfo/Pfreq") != std::string::npos)   // LFO speed is a decimal, 0 to 1
      impl->middleware->transmitMsg (c.first.c_str(), "f", c.second / 127.0f);
  else
      impl->middleware->transmitMsg (c.first.c_str(), "i", c.second);
            try { impl->middleware->tick(); } catch (...) {}
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    });
}

ZynEngine::~ZynEngine()
{
    zynLog ("close: stopping engine thread");
    impl->running = false;
    if (impl->worker.joinable())
        impl->worker.join();
    zynLog ("close: thread stopped, deleting engine");

    impl->master.store (nullptr);
    ::middleware = nullptr;
    delete impl->middleware;
    delete impl;
    zynLog ("close: engine deleted");
}

void ZynEngine::setParam (const char* path, int value)
{
    std::lock_guard<std::mutex> lock (impl->queueLock);
    impl->queue[path] = value;
}
bool ZynEngine::wave (int slot, float* out)
{
    impl->wanted = slot;   // ask for a fresh one
    std::lock_guard<std::mutex> lock (impl->waveLock);
    if (impl->pictureSlot != slot) return false;
    std::memcpy (out, impl->picture, sizeof (impl->picture));
    return true;
}
void ZynEngine::load (const char* file)
{
    std::lock_guard<std::mutex> lock (impl->jobLock);
    impl->toLoad = file;
}
void ZynEngine::query (const char* paths)
{
    std::lock_guard<std::mutex> lock (impl->jobLock);
    impl->answer.clear();
    impl->toQuery = paths;
}
int ZynEngine::result (char* out, int size)
{
    std::lock_guard<std::mutex> lock (impl->jobLock);
    if (impl->answer.empty() || (int) impl->answer.size() >= size) return 0;
    std::memcpy (out, impl->answer.c_str(), impl->answer.size() + 1);
    return (int) impl->answer.size();
}
bool ZynEngine::save (const char* file)
{
    impl->saved = 0;
    {
        std::lock_guard<std::mutex> lock (impl->jobLock);
        impl->toSave = file;
    }
    for (int i = 0; i < 1500 && impl->saved == 0; ++i)   // gives up after a few seconds
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    return impl->saved == 1;
}
void ZynEngine::render (float* left, float* right, int numSamples)
{
    static bool firstRender = true;
    if (firstRender) { firstRender = false; zynLog ("ZynEngine: first render call"); }

    zyn::Master* m = impl->master.load();

    if (m == nullptr)
    {
        std::memset (left,  0, sizeof (float) * (size_t) numSamples);
        std::memset (right, 0, sizeof (float) * (size_t) numSamples);
        return;
    }

    m->GetAudioOutSamples ((size_t) numSamples, impl->sampleRate, left, right);
}

void ZynEngine::midi (const unsigned char* d, int size)
{
    zyn::Master* m = impl->master.load();
    if (m == nullptr || size < 1 || d[0] < 0x80 || d[0] >= 0xF0)
        return;

    const unsigned status  = d[0] & 0xF0;
    const char     channel = (char) (d[0] & 0x0F);
    const int      d1      = size > 1 ? d[1] : 0;
    const int      d2      = size > 2 ? d[2] : 0;

    switch (status)
    {
        case 0x80: m->noteOff (channel, (char) d1); break;
        case 0x90: m->noteOn  (channel, (char) d1, (char) d2); break;
        case 0xA0: m->polyphonicAftertouch (channel, (char) d1, (char) d2); break;
        case 0xB0: m->setController (channel, d1, d2); break;
        case 0xC0:
            for (int i = 0; i < NUM_MIDI_PARTS; ++i)
                if (m->part[i]->Prcvchn == channel)
                    impl->middleware->pendingSetProgram (i, d1);
            break;
        case 0xE0: m->setController (channel, zyn::C_pitchwheel, ((d2 << 7) | d1) - 8192); break;
        default: break;
    }
}
