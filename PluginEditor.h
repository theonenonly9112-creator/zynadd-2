#pragma once


class ZynEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    ZynEditor (ZynPlugin& p) : juce::AudioProcessorEditor (p), plugin (p)
    {
        makeScreen();
        setSize (980, 580);
        restoreScreen();
        timerCallback();
        startTimerHz (10);
    }
    ~ZynEditor() override { removeChildComponent (plugin.screen.get()); }

private:
    void makeScreen()
    {
        if (! plugin.screen)
            plugin.screen = std::make_unique<ZynScreen> (plugin.keyState,
                [p = &plugin] (const char* path, int v) { p->fromScreen (path, v); });
        addAndMakeVisible (*plugin.screen);
        plugin.screen->setLfoBank (&plugin.lfos);
        plugin.screen->setWaveSource ([p = &plugin] (int s, float* o) { return p->wave (s, o); });
        plugin.screen->setPresetActions ([p = &plugin] (const juce::File& f) { p->openPreset (f); },
                                         [p = &plugin] (const juce::File& f) { p->savePreset (f); });
        plugin.screen->refresh = [p = &plugin] { p->reload = true; };
    }
    void restoreScreen()
    {
        std::map<juce::String, int> copy;
        {
            const juce::ScopedLock sl (plugin.lock);
            copy = plugin.extra;
        }
        std::map<juce::String, int> view;   // show the chosen layer as if it were the first
        for (const auto& s : copy)
        {
            if (! s.first.startsWith ("/part0/kit"))  { view[s.first] = s.second; continue; }
            if (s.first.substring (10).getIntValue() != plugin.kit) continue;
            view["/part0/kit0/" + s.first.substring (10).fromFirstOccurrenceOf ("/", false, false)] = s.second;
        }
        if (plugin.kit == 0)
            for (size_t i = 0; i < plugin.params.size(); ++i) view[specs[i].path] = plugin.params[i]->get();
        plugin.screen->restore (view);
        plugin.screen->showKit ([p = &plugin] (int r) { p->kit = r; p->rebuild = true; }, plugin.kit, copy);
    }

    void timerCallback() override
    {
        plugin.readStep();
        if (plugin.rebuild.exchange (false))   // another layer was chosen: start with fresh screens
        {
            removeChildComponent (plugin.screen.get());
            plugin.screen.reset();
            makeScreen();
            plugin.screen->setSize (980, 580);
            restoreScreen();
        }
        if (plugin.reload.exchange (false)) restoreScreen();
        if (plugin.engine && plugin.api.seqStep && plugin.screen)
            plugin.screen->setSeqStep (plugin.api.seqStep (plugin.engine));
        for (size_t i = 0; i < plugin.params.size(); ++i)
            if (plugin.kit == 0 || ! juce::String (specs[i].path).startsWith ("/part0/kit0/"))
                plugin.screen->showKnob (i, plugin.params[i]->get());
    }
    ZynPlugin& plugin;
};

juce::AudioProcessorEditor* ZynPlugin::makeEditor() { return new ZynEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ZynPlugin(); }
