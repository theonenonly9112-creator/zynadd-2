#pragma once

struct Engine   // the functions inside ZynEngine.dll
{
    void (*logInit) (const char*) = nullptr;
    void* (*create) (int, int) = nullptr;
    void (*destroy) (void*) = nullptr;
    void (*render) (void*, float*, float*, int) = nullptr;
    void (*set) (void*, const char*, int) = nullptr;
    void (*setBpm) (void*, double) = nullptr;
    int  (*seqStep) (void*) = nullptr;
    int  (*arpIndex) (void*) = nullptr;
    void (*midi) (void*, const unsigned char*, int) = nullptr;
    void (*load) (void*, const char*) = nullptr;
    int (*save) (void*, const char*) = nullptr;
    void (*query) (void*, const char*) = nullptr;
    int (*result) (void*, char*, int) = nullptr;
    int (*wave) (void*, int, float*) = nullptr;
    bool ok = false;

    Engine()
    {
        static auto* dll = new juce::DynamicLibrary();   // stays loaded on purpose
        const auto file = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("ZynEngine.dll");
        if (dll->getNativeHandle() == nullptr && ! dll->open (file.getFullPathName())) return;
        logInit = reinterpret_cast<decltype (logInit)> (dll->getFunction ("zyn_log_init"));
        create  = reinterpret_cast<decltype (create)>  (dll->getFunction ("zyn_create"));
        destroy = reinterpret_cast<decltype (destroy)> (dll->getFunction ("zyn_destroy"));
        render  = reinterpret_cast<decltype (render)>  (dll->getFunction ("zyn_render"));
        set     = reinterpret_cast<decltype (set)>     (dll->getFunction ("zyn_set"));
        setBpm  = reinterpret_cast<decltype (setBpm)>  (dll->getFunction ("zyn_set_bpm"));
        seqStep = reinterpret_cast<decltype (seqStep)> (dll->getFunction ("zyn_seq_step"));
        arpIndex= reinterpret_cast<decltype (arpIndex)>(dll->getFunction ("zyn_arp_index"));
        midi    = reinterpret_cast<decltype (midi)>    (dll->getFunction ("zyn_midi"));
        wave = reinterpret_cast<decltype (wave)> (dll->getFunction ("zyn_wave"));
        load = reinterpret_cast<decltype (load)> (dll->getFunction ("zyn_load"));
        save = reinterpret_cast<decltype (save)> (dll->getFunction ("zyn_save"));
        query = reinterpret_cast<decltype (query)> (dll->getFunction ("zyn_query"));
        result = reinterpret_cast<decltype (result)> (dll->getFunction ("zyn_result"));
        if (auto count = reinterpret_cast<int (*)()> (dll->getFunction ("zyn_fx_count"))) fxTypes = count();
        ok = load && save && query && result && wave && logInit && create && destroy && render && set && midi;
        if (ok) logInit (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("zynnm-j23-log.txt").getFullPathName().toRawUTF8());
    }
};

class ZynPlugin : public juce::AudioProcessor
{
public:
    ZynPlugin() : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        int i = 0;
        for (const auto& s : specs)   // every setting becomes an automatable plugin parameter
        {
            const juce::String prefix = juce::String (s.name).startsWith ("Part") ? "" : (s.row == 0 ? "Amp " : s.row == 1 ? "Freq " : "Filter ");
            auto* p = new juce::AudioParameterInt ("p" + juce::String (i++), prefix + s.name, 0, s.max, s.def);
            addParameter (p);
            params.push_back (p);
            sent.push_back (s.def);
        }
    }
    ~ZynPlugin() override { close(); }

    void prepareToPlay (double sampleRate, int) override
    {
        const int rate = (int) sampleRate;
        if (engine && rate == currentRate) return;
        if (engine)   // the host changed the sample rate: carry the sound over to the new engine
        {
            const juce::ScopedLock sl (lock);
            juce::TemporaryFile temp (".xmz");
            juce::MemoryBlock data;
            if (api.save (engine, temp.getFile().getFullPathName().toRawUTF8()) && temp.getFile().loadFileAsData (data))
                blob = data;
        }
        close();
        if (! api.ok) return;
        const juce::ScopedLock sl (lock);
        engine = api.create (rate, 128);
        if (engine) for (const auto& s : extra) api.set (engine, s.first.toRawUTF8(), s.second);
        loadBlob();
        currentRate = rate;
        for (size_t i = 0; i < params.size(); ++i) sent[i] = specs[i].def;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        keyState.processNextMidiBuffer (midi, 0, audio.getNumSamples(), true);   // on-screen keys
        audio.clear();
        if (engine == nullptr || audio.getNumChannels() < 2) return;
        if (api.setBpm != nullptr)
        {
            if (auto* ph = getPlayHead())
            {
                juce::AudioPlayHead::CurrentPositionInfo pos;
                if (ph->getCurrentPosition (pos) && pos.bpm >= 20.0)
                    api.setBpm (engine, lastBpm = pos.bpm);
            }
        }
        for (size_t i = 0; i < params.size(); ++i)   // pass on knob moves and automation
        {
            const int v = params[i]->get();
            if (v != sent[i]) { api.set (engine, specs[i].path, v); sent[i] = v; }
        }
        {
            std::unique_lock<std::mutex> l (lfos.lock, std::try_to_lock);   // never wait on the audio thread
            if (l && currentRate > 0)
            {
                for (size_t i = 0; i < params.size(); ++i)
                    for (auto& r : lfos.routes)
                        if (r.path == specs[i].path && r.base != params[i]->get()) { r.base = params[i]->get(); r.last = -1; }
                lfos.tick (audio.getNumSamples() / (double) currentRate, lastBpm,
                           [this] (const char* p, int v) { api.set (engine, p, v); });
            }
        }
        float* l = audio.getWritePointer (0);
        float* r = audio.getWritePointer (1);
        const int total = audio.getNumSamples();
        int done = 0;
        for (const auto m : midi)
        {
            const int at = juce::jlimit (done, total, m.samplePosition);
            if (at > done) api.render (engine, l + done, r + done, at - done);
            done = at;
            api.midi (engine, m.data, m.numBytes);
        }
        if (total > done) api.render (engine, l + done, r + done, total - done);
    }

    void getStateInformation (juce::MemoryBlock& out) override   // saved inside the FL project
    {
        juce::XmlElement xml ("ZYNNM");
        {
            std::lock_guard<std::mutex> l (lfos.lock);
            xml.setAttribute ("lfo", juce::String (lfos.toText()));
        }
        for (auto* p : params) xml.setAttribute (p->paramID, p->get());
        {
            const juce::ScopedLock sl (lock);   // voices, oscillator, menus and switches
            for (const auto& s : extra)
            {
                auto* e = xml.createNewChildElement ("s");
                e->setAttribute ("p", s.first);
                e->setAttribute ("v", s.second);
            }
        }
        if (engine)
        {
            juce::TemporaryFile temp (".xmz");
            juce::MemoryBlock data;
            if (api.save (engine, temp.getFile().getFullPathName().toRawUTF8()) && temp.getFile().loadFileAsData (data))
                xml.setAttribute ("engine", data.toBase64Encoding());
        }
        copyXmlToBinary (xml, out);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            for (auto* p : params) *p = xml->getIntAttribute (p->paramID, p->get());
            {
                std::lock_guard<std::mutex> l (lfos.lock);
                lfos.fromText (xml->getStringAttribute ("lfo").toStdString());
            }
            rebuild = true;
            if (xml->hasAttribute ("engine"))
            {
                blob.reset();
                blob.fromBase64Encoding (xml->getStringAttribute ("engine"));
                {
                    const juce::ScopedLock sl (lock);
                    for (auto* e : xml->getChildIterator())
                    {
                        const auto path = e->getStringAttribute ("p");
                        if (! isSeqArp (path)) continue;
                        extra[path] = e->getIntAttribute ("v");
                        if (engine) api.set (engine, path.toRawUTF8(), extra[path]);
                    }
                }
                loadBlob();
                return;
            }
            reload = true;
            const juce::ScopedLock sl (lock);
            for (auto* e : xml->getChildIterator())
            {
                const auto path = e->getStringAttribute ("p");
                extra[path] = e->getIntAttribute ("v");
                if (engine) api.set (engine, path.toRawUTF8(), extra[path]);
            }
        }
    }

    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    juce::AudioProcessorEditor* createEditor() override    { return makeEditor(); }
    bool hasEditor() const override                        { return true; }
    const juce::String getName() const override            { return JucePlugin_Name; }
    bool acceptsMidi() const override                      { return true; }
    bool producesMidi() const override                     { return false; }
    double getTailLengthSeconds() const override           { return 2.0; }
    int getNumPrograms() override                          { return 1; }
    int getCurrentProgram() override                       { return 0; }
    void setCurrentProgram (int) override                  {}
    const juce::String getProgramName (int) override       { return {}; }
    void changeProgramName (int, const juce::String&) override {}

private:
    void close() { const juce::ScopedLock sl (lock); if (engine) api.destroy (engine); engine = nullptr; }

    bool wave (int slot, float* out)
    {
        const juce::ScopedLock sl (lock);
        return engine != nullptr && api.wave (engine, slot, out) != 0;
    }
    static juce::File lfoFileFor (const juce::File& preset) { return juce::File (preset.getFullPathName() + ".lfo"); }

    void openPreset (const juce::File& file)
    {
        const juce::ScopedLock sl (lock);
        if (! engine) return;
        for (auto it = extra.begin(); it != extra.end();)   // keep arp / sequencer settings
            if (isSeqArp (it->first)) ++it; else it = extra.erase (it);
        kit = 0;
        if (file != stateFile.getFile())   // a different sound: drop its LFO links
        {
            std::lock_guard<std::mutex> l (lfos.lock);
            lfos.routes.clear();
            const auto side = lfoFileFor (file);   // LFO shapes and links saved beside the preset
            if (side.existsAsFile())
                lfos.fromText (side.loadFileAsString().toStdString());
        }
        api.load (engine, file.getFullPathName().toRawUTF8());
        waitUntil = juce::Time::getMillisecondCounter() + 1200;
        stage = 1;
    }
    void savePreset (const juce::File& file)
    {
        if (engine) api.save (engine, file.getFullPathName().toRawUTF8());
        {
            std::lock_guard<std::mutex> l (lfos.lock);
            const auto side = lfoFileFor (file);
            if (lfos.routes.empty())
                side.deleteFile();
            else
                side.replaceWithText (juce::String (lfos.toText()));
        }
    }
    void loadBlob()   // a saved project holds the whole engine
    {
        if (! engine || blob.getSize() == 0) return;
        stateFile.getFile().replaceWithData (blob.getData(), blob.getSize());
        blob.reset();
        openPreset (stateFile.getFile());
    }
    void readStep()   // called by the window's timer; never waits
    {
        if (stage == 0 || ! engine || ! screen) return;
        if (stage == 1 && juce::Time::getMillisecondCounter() >= waitUntil)
        {
            std::vector<const char*> knobPaths;
            for (size_t i = 0; i < params.size(); ++i) knobPaths.push_back (specs[i].path);
            juce::StringArray all;
            for (const auto& p : screen->addresses (knobPaths)) all.add (p);
            api.query (engine, all.joinIntoString ("\n").toRawUTF8());
            stage = 2;
        }
        else if (stage == 2)
        {
            std::vector<char> text (1 << 20);
            if (api.result (engine, text.data(), (int) text.size()) == 0) return;
            std::map<juce::String, int> now;
            for (const auto& line : juce::StringArray::fromLines (juce::String::fromUTF8 (text.data())))
                if (line.isNotEmpty())
                    now[line.upToFirstOccurrenceOf (" ", false, false)] = line.fromFirstOccurrenceOf (" ", false, false).getIntValue();
            for (size_t i = 0; i < params.size(); ++i)
            {
                const auto it = now.find (specs[i].path);
                if (it == now.end()) continue;
                *params[i] = it->second;
                sent[i] = params[i]->get();   // the engine has it already
            }
            {
                const juce::ScopedLock sl (lock);
                for (const auto& s : extra)
                    if (isSeqArp (s.first)) now[s.first] = s.second;
                extra = now;
            }
            stage = 0;
            rebuild = true;   // fresh screens showing the loaded sound
        }
    }

    juce::MemoryBlock blob;
    juce::TemporaryFile stateFile { ".xmz" };
    std::atomic<int> stage { 0 };
    juce::uint32 waitUntil = 0;
    void fromScreen (const char* path, int value)
    {
        juce::String target (path);
        if (target.startsWithChar ('!'))
            target = target.substring (1);                     // the kit page names its layer itself
        else if (kit != 0 && target.startsWith ("/part0/kit0/"))
            target = "/part0/kit" + juce::String (kit) + "/" + target.substring (12);
        path = target.toRawUTF8();
        if (value == -100000)   // the screen asks us to forget an old saved setting
        {
            const juce::ScopedLock sl (lock);
            extra.erase (path);
            return;
        }
        {
            std::lock_guard<std::mutex> l (lfos.lock);
            lfos.knobMoved (path, value);
        }
        for (size_t i = 0; i < params.size(); ++i)
            if (std::strcmp (specs[i].path, path) == 0) { *params[i] = value; return; }   // automatable
        const juce::ScopedLock sl (lock);
        extra[path] = value;
        if (engine) api.set (engine, path, value);
    }
    juce::AudioProcessorEditor* makeEditor();

    friend class ZynEditor;
    juce::CriticalSection lock;
    int kit = 0;                       // layer shown on the screens
    std::atomic<bool> rebuild { false };
    std::atomic<bool> reload { false };
    std::map<juce::String, int> extra;
    zyn::LfoBank lfos;
    double lastBpm = 120.0;
    juce::MidiKeyboardState keyState;
    std::unique_ptr<ZynScreen> screen;   // kept while the window is closed

    Engine api;
    void* engine = nullptr;
    int currentRate = 0;
    std::vector<juce::AudioParameterInt*> params;
    std::vector<int> sent;
};
