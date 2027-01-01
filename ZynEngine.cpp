// ZynEngine.cpp - starts the ZynAddSubFX engine inside our own program.
// Pattern copied from src/Plugin/ZynAddSubFX/ZynAddSubFX.cpp (the DPF plugin).
// J24: integrates ZynArp (arpeggiator) and ZynSeq (32-step sequencer) on the audio thread
// with lock-free atomic parameter staging and zero audio-thread logging.
#include "ZynEngine.h"
#include "ZynArp.h"
#include "ZynSeq.h"

#include "Misc/Master.h"
#include "Misc/Part.h"
#include "Misc/MiddleWare.h"
#include "Misc/Config.h"
#include "Misc/Util.h"
#include "globals.h"
#include "Params/ADnoteParameters.h"
#include "Synth/OscilGen.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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

// Lock-free staged parameters for ZynArp & ZynSeq (UI thread writes, audio thread reads).
struct SeqArpAtomics
{
    // Arpeggiator
    std::atomic<int> arpEnabled  { 0 };
    std::atomic<int> arpMode     { 0 };   // 0=Up(1), 1=Down(-1), 2=PingPong(0)
    std::atomic<int> arpRate     { 6 };   // 0..9 (1/1 .. 1/64), default 1/16
    std::atomic<int> arpOctaves  { 1 };   // 1..4
    std::atomic<int> arpChannel  { 0 };   // 0..15

    // Sequencer
    std::atomic<int> seqEnabled   { 0 };
    std::atomic<int> seqRate      { 6 };  // 0..9 (1/1 .. 1/64)
    std::atomic<int> seqSync      { 0 };  // 0=Tempo, 1=Free Hz
    std::atomic<int> seqFreqTenths{ 40 }; // 1..200 => 0.1..20.0 Hz
    std::atomic<int> seqRetrigger { 1 };  // 0=Off, 1=Note On, 2=Loop
    std::atomic<int> seqSteps     { 16 }; // 1..32
    std::atomic<int> seqSlide     { 0 };  // 0..127
    std::atomic<int> seqScale     { 0 };  // 0..5
    std::atomic<int> seqChannel   { 0 };  // 0..15

    std::array<std::atomic<int>, ZynSeq::kMaxSteps> seqSemi;
    std::array<std::atomic<int>, ZynSeq::kMaxSteps> seqOct;
    std::array<std::atomic<int>, ZynSeq::kMaxSteps> seqGate;

    std::atomic<bool> dirty { true };

    SeqArpAtomics()
    {
        for (int i = 0; i < ZynSeq::kMaxSteps; ++i)
        {
            seqSemi[(size_t) i].store (0, std::memory_order_relaxed);
            seqOct[(size_t) i].store  (0, std::memory_order_relaxed);
            seqGate[(size_t) i].store ((i % 2 == 0) ? 100 : 80, std::memory_order_relaxed);
        }
    }

    // Returns true if `path` was a Pseq_* / Parp_* parameter and was handled here.
    bool trySet (const char* path, int value)
    {
        if (! path) return false;
        // Accept optional leading '/' (e.g. "/Pseq_enabled" or "Pseq_enabled")
        if (path[0] == '/') ++path;

        if (std::strncmp (path, "Parp_", 5) == 0)
        {
            const char* k = path + 5;
            if (std::strcmp (k, "enabled") == 0)      arpEnabled.store (value ? 1 : 0, std::memory_order_relaxed);
            else if (std::strcmp (k, "mode") == 0)    arpMode.store (value < 0 ? 0 : (value > 2 ? 2 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "rate") == 0)    arpRate.store (value < 0 ? 0 : (value >= ZynSeq::kNumRates ? ZynSeq::kNumRates - 1 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "octaves") == 0) arpOctaves.store (value < 1 ? 1 : (value > 4 ? 4 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "channel") == 0) arpChannel.store (value & 0x0F, std::memory_order_relaxed);
            else return false;
            dirty.store (true, std::memory_order_release);
            return true;
        }

        if (std::strncmp (path, "Pseq_", 5) == 0)
        {
            const char* k = path + 5;
            if (std::strcmp (k, "enabled") == 0)        seqEnabled.store (value ? 1 : 0, std::memory_order_relaxed);
            else if (std::strcmp (k, "rate") == 0)      seqRate.store (value < 0 ? 0 : (value >= ZynSeq::kNumRates ? ZynSeq::kNumRates - 1 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "sync") == 0)      seqSync.store (value ? 1 : 0, std::memory_order_relaxed);
            else if (std::strcmp (k, "freq") == 0)      seqFreqTenths.store (value < 1 ? 1 : (value > 200 ? 200 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "retrigger") == 0) seqRetrigger.store (value < 0 ? 0 : (value > 2 ? 2 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "steps") == 0)     seqSteps.store (value < 1 ? 1 : (value > ZynSeq::kMaxSteps ? ZynSeq::kMaxSteps : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "slide") == 0)     seqSlide.store (value < 0 ? 0 : (value > 127 ? 127 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "scale") == 0)     seqScale.store (value < 0 ? 0 : (value > 5 ? 5 : value), std::memory_order_relaxed);
            else if (std::strcmp (k, "channel") == 0)   seqChannel.store (value & 0x0F, std::memory_order_relaxed);
            else if (std::strncmp (k, "semi", 4) == 0)
            {
                const int idx = std::atoi (k + 4);
                if (idx >= 0 && idx < ZynSeq::kMaxSteps)
                    seqSemi[(size_t) idx].store (value < -12 ? -12 : (value > 12 ? 12 : value), std::memory_order_relaxed);
            }
            else if (std::strncmp (k, "oct", 3) == 0)
            {
                const int idx = std::atoi (k + 3);
                if (idx >= 0 && idx < ZynSeq::kMaxSteps)
                    seqOct[(size_t) idx].store (value < -2 ? -2 : (value > 2 ? 2 : value), std::memory_order_relaxed);
            }
            else if (std::strncmp (k, "gate", 4) == 0)
            {
                const int idx = std::atoi (k + 4);
                if (idx >= 0 && idx < ZynSeq::kMaxSteps)
                    seqGate[(size_t) idx].store (value < 0 ? 0 : (value > 100 ? 100 : value), std::memory_order_relaxed);
            }
            else if (std::strcmp (k, "cur_step") == 0)
            {
                return true; // read-only telemetry
            }
            else return false;
            dirty.store (true, std::memory_order_release);
            return true;
        }
        return false;
    }
};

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

    // J24: Arpeggiator & 32-step Sequencer (audio-thread owned)
    SeqArpAtomics             seqArpParams;
    zyn::ZynArp               arp;
    ZynSeq                    seq;
    int                       arpChannel = 0;
    std::array<bool, 128>     seqKeys {};   // keys whose note-on went to the sequencer
    std::atomic<double>       hostBpm { 120.0 };
    std::atomic<int>          curSeqStep { 0 };
    std::atomic<int>          curArpIndex { -1 };

    // Apply staged atomic parameter updates on the audio thread (zero locks, zero allocs).
    void syncSeqArp()
    {
        if (! seqArpParams.dirty.exchange (false, std::memory_order_acquire))
            return;

        // Arpeggiator
        const bool wantArp = seqArpParams.arpEnabled.load (std::memory_order_relaxed) != 0;
        if (wantArp != arp.enabled())
            arp.setEnabled (wantArp);
        const int mode = seqArpParams.arpMode.load (std::memory_order_relaxed);
        arp.setStep (mode == 0 ? 1 : (mode == 1 ? -1 : 0)); // 1=Up, -1=Down, 0=PingPong
        arp.setInterval (static_cast<zyn::ZynArp::Interval> (seqArpParams.arpRate.load (std::memory_order_relaxed)));
        arp.setOctaveRepeats (seqArpParams.arpOctaves.load (std::memory_order_relaxed));
        arpChannel = seqArpParams.arpChannel.load (std::memory_order_relaxed);
        arp.setChannel (arpChannel);

        // Sequencer
        const bool wantSeq = seqArpParams.seqEnabled.load (std::memory_order_relaxed) != 0;
        if (wantSeq != seq.enabled)
        {
            if (! wantSeq) { seq.allNotesOff(); seqKeys.fill (false); }
            seq.enabled = wantSeq;
        }
        seq.rate      = seqArpParams.seqRate.load (std::memory_order_relaxed);
        seq.sync      = seqArpParams.seqSync.load (std::memory_order_relaxed);
        seq.frequency = (double) seqArpParams.seqFreqTenths.load (std::memory_order_relaxed) * 0.1;
        seq.retrigger = seqArpParams.seqRetrigger.load (std::memory_order_relaxed);
        seq.numSteps  = seqArpParams.seqSteps.load (std::memory_order_relaxed);
        seq.slide     = seqArpParams.seqSlide.load (std::memory_order_relaxed);
        seq.scale     = seqArpParams.seqScale.load (std::memory_order_relaxed);
        seq.channel   = seqArpParams.seqChannel.load (std::memory_order_relaxed);
        for (int i = 0; i < ZynSeq::kMaxSteps; ++i)
        {
            seq.semitone[i] = seqArpParams.seqSemi[(size_t) i].load (std::memory_order_relaxed);
            seq.octave[i]   = seqArpParams.seqOct[(size_t) i].load (std::memory_order_relaxed);
            seq.gate[i]     = seqArpParams.seqGate[(size_t) i].load (std::memory_order_relaxed);
        }
    }

    // ZynArp sink -> Master noteOn/noteOff
    static void arpSink (void* user, const zyn::ZynArp::MidiEvent& ev)
    {
        auto* self = static_cast<Impl*> (user);
        zyn::Master* m = self->master.load (std::memory_order_acquire);
        if (! m) return;
        const char ch = (char) ev.channel();
        if (ev.isNoteOn() && ev.velocity > 0)
            m->noteOn (ch, (char) ev.note, (char) ev.velocity);
        else
            m->noteOff (ch, (char) ev.note);
    }

    // ZynSeq sink -> ZynArp (if enabled) or Master noteOn/noteOff
    static void seqSink (void* user, const ZynSeq::MidiEvent& ev)
    {
        auto* self = static_cast<Impl*> (user);
        const int vel = ev.isNoteOn() ? ev.velocity : 0;
        if (self->arp.enabled())
        {
            self->arp.playNote (ev.note, vel);
            return;
        }
        zyn::Master* m = self->master.load (std::memory_order_acquire);
        if (! m) return;
        const char ch = (char) ev.channel;
        if (vel > 0)
            m->noteOn (ch, (char) ev.note, (char) vel);
        else
            m->noteOff (ch, (char) ev.note);
    }

    // The middleware may replace the Master (for example when a file is loaded).
    static void masterChanged (void* self, zyn::Master* m)
    {
        static_cast<Impl*> (self)->master.store (m, std::memory_order_release);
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

    // Hook ZynArp & ZynSeq sinks
    impl->arp.setSink (&Impl::arpSink, impl);
    impl->seq.setSink (&Impl::seqSink, impl);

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
                else if (c.first.find ("Ppadenabled") != std::string::npos && c.first.rfind ("/part0/kit", 0) == 0 && c.second)
                {
                    const int kitIdx = std::atoi (c.first.c_str() + 10);
                    if (kitIdx >= 0 && kitIdx < 16) padMade |= 1 << kitIdx;
                    impl->middleware->transmitMsg (c.first.c_str(), "T");
                }
                else if (c.first.find ("/padpars/") != std::string::npos && c.first.rfind ("/part0/kit", 0) == 0)
                {
                    const int kitIdx = std::atoi (c.first.c_str() + 10);
                    if (kitIdx >= 0 && kitIdx < 16 && ! (padMade & (1 << kitIdx))
                        && impl->middleware->spawnMaster()->part[0]->kit[kitIdx].padpars == nullptr)
                        continue;   // PADsynth not created yet
                    if (c.first.find ("/prepare") != std::string::npos)
                        impl->middleware->transmitMsg (c.first.c_str(), "");
                    else
                        impl->middleware->transmitMsg (c.first.c_str(), "i", c.second);
                }
                else if (c.first.find ("/prepare") != std::string::npos)   // rebuild the waveform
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
    if (impl->seqArpParams.trySet (path, value))
        return;
    std::lock_guard<std::mutex> lock (impl->queueLock);
    impl->queue[path] = value;
}

void ZynEngine::setBpm (double bpm)
{
    if (bpm >= 20.0 && bpm <= 300.0)
        impl->hostBpm.store (bpm, std::memory_order_relaxed);
}

int ZynEngine::seqStep() const
{
    return impl->curSeqStep.load (std::memory_order_relaxed);
}

int ZynEngine::arpIndex() const
{
    return impl->curArpIndex.load (std::memory_order_relaxed);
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
    impl->syncSeqArp();

    zyn::Master* m = impl->master.load (std::memory_order_acquire);

    if (m == nullptr)
    {
        std::memset (left,  0, sizeof (float) * (size_t) numSamples);
        std::memset (right, 0, sizeof (float) * (size_t) numSamples);
        return;
    }

    if (numSamples > 0 && impl->sampleRate > 0)
    {
        const double dt  = (double) numSamples / (double) impl->sampleRate;
        const double bpm = impl->hostBpm.load (std::memory_order_relaxed);
        impl->seq.tick (dt, bpm);
        impl->arp.setBpm (bpm);
        impl->arp.tick (dt);
        impl->curSeqStep.store  (impl->seq.currentStep,    std::memory_order_relaxed);
        impl->curArpIndex.store (impl->arp.currentIndex(), std::memory_order_relaxed);
    }

    m->GetAudioOutSamples ((size_t) numSamples, impl->sampleRate, left, right);
}

void ZynEngine::midi (const unsigned char* d, int size)
{
    impl->syncSeqArp();

    zyn::Master* m = impl->master.load (std::memory_order_acquire);
    if (m == nullptr || size < 1 || d[0] < 0x80 || d[0] >= 0xF0)
        return;

    const unsigned status  = d[0] & 0xF0;
    const char     channel = (char) (d[0] & 0x0F);
    const int      d1      = size > 1 ? d[1] : 0;
    const int      d2      = size > 2 ? d[2] : 0;

    switch (status)
    {
        case 0x80:
        case 0x90:
        {
            const int key = d1 & 127;
            const bool forSeq = impl->seq.enabled && channel == impl->seq.channel;
            if (status == 0x90 && d2 > 0)
            {
                if (forSeq)
                {
                    if (impl->seqKeys[(size_t) key]) impl->seq.playNote (key, 0);   // same key twice
                    impl->seqKeys[(size_t) key] = true;
                    impl->seq.playNote (key, d2);
                }
                else if (! (channel == impl->arpChannel && impl->arp.playNote (key, d2)))
                    m->noteOn (channel, (char) key, (char) d2);
            }
            // A note-off goes to whoever got the note-on, so no note can hang.
            else if (forSeq && impl->seqKeys[(size_t) key])
            {
                impl->seqKeys[(size_t) key] = false;
                impl->seq.playNote (key, 0);
            }
            else if (! (channel == impl->arpChannel && impl->arp.playNote (key, 0)))
                m->noteOff (channel, (char) key);
            break;
        }
        case 0xA0:
            if (impl->arp.enabled() && channel == impl->arpChannel)
                impl->arp.setPressure (d1, d2);
            m->polyphonicAftertouch (channel, (char) d1, (char) d2);
            break;
        case 0xB0:
            if (d1 == 120 || d1 == 123)   // all sound off / all notes off
            {
                impl->seq.allNotesOff();
                impl->seqKeys.fill (false);
                impl->arp.allNotesOff();
            }
            m->setController (channel, d1, d2);
            break;
        case 0xC0:
            for (int i = 0; i < NUM_MIDI_PARTS; ++i)
                if (m->part[i]->Prcvchn == channel)
                    impl->middleware->pendingSetProgram (i, d1);
            break;
        case 0xE0:
            m->setController (channel, zyn::C_pitchwheel, ((d2 << 7) | d1) - 8192);
            break;
        default: break;
    }
}
