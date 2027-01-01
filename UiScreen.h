#pragma once


class ZynScreen : public juce::Component
{
public:
    ZynScreen (juce::MidiKeyboardState& ks, std::function<void (const char*, int)> send) : keyState (ks), keyboard (keyState)
    {
        engine = std::make_unique<ZynEngine>();
        engine->send = std::move (send);
        zynLog ("MainComponent: constructor start");
        addAndMakeVisible (status);
        addAndMakeVisible (keyboard);
        setLookAndFeel (&look);
        for (const auto& s : specs)
        {
            knobs.push_back (std::make_unique<Knob> (s, engine));
            addAndMakeVisible (*knobs.back());
        }
        filterType.addItemList ({ "LP1", "HP1", "LP2", "HP2", "BP", "Notch", "Peak", "L.Shelf", "H.Shelf" }, 1);
        filterType.setSelectedId (3, juce::dontSendNotification);
        filterType.setWantsKeyboardFocus (false);
        filterType.setMouseClickGrabsKeyboardFocus (false);
        filterType.onChange = [this]
        {
            if (engine) engine->setParam (ADG "GlobalFilter/Ptype", filterType.getSelectedId() - 1);
        };
        addAndMakeVisible (filterType);
        for (int i = 7; i <= 10; ++i)   // Attack, Decay, Sustain, Release
            knobs[(size_t) i]->changed = [this]
            {
                graph.a = knobs[7]->value();  graph.d = knobs[8]->value();
                graph.s = knobs[9]->value();  graph.r = knobs[10]->value();
                graph.repaint();
            };
        addAndMakeVisible (graph);

        const juce::StringArray shapes { "Sine", "Triangle", "Square", "Ramp up", "Ramp down", "Exp 1", "Exp 2" };
        juce::StringArray octaves;
        for (int o = -8; o <= 7; ++o) octaves.add (juce::String (o));
        addMenu (0, "Octave",     ADG "octave",              octaves, -8, 0);
        addMenu (1, "Detune type", ADG "PDetuneType",        { "L35 cents", "L10 cents", "E100 cents", "E1200 cents" }, 1, 1);
        addMenu (2, "Amp LFO",    ADG "AmpLfo/PLFOtype",     shapes, 0, 0);
        addMenu (3, "Freq LFO",   ADG "FreqLfo/PLFOtype",    shapes, 0, 0);
        addMenu (4, "Filter LFO", ADG "FilterLfo/PLFOtype",  shapes, 0, 0);
        addMenu (5, "Filter stages", ADG "GlobalFilter/Pstages", { "1x", "2x", "3x", "4x", "5x" }, 0, 0);

        coarse.setSliderStyle (juce::Slider::IncDecButtons);
        coarse.setTextBoxStyle (juce::Slider::TextBoxLeft, true, 40, 24);
        coarse.setRange (-64.0, 63.0, 1.0);
        coarse.setValue (0.0, juce::dontSendNotification);
        coarse.setWantsKeyboardFocus (false);
        coarse.onValueChange = [this] { if (engine) engine->setParam (ADG "coarsedetune", (int) coarse.getValue()); };
        addAndMakeVisible (coarse);
        coarseName.setText ("Coarse detune", juce::dontSendNotification);
        addAndMakeVisible (coarseName);

        const char* toggleText[] = { "Stereo", "Random group" };
        const char* togglePath[] = { ADG "PStereo", ADG "Hrandgrouping" };
        for (int i = 0; i < 2; ++i)
        {
            toggle[i].setButtonText (toggleText[i]);
            toggle[i].setToggleState (i == 0, juce::dontSendNotification);
            toggle[i].setWantsKeyboardFocus (false);
            toggle[i].setMouseClickGrabsKeyboardFocus (false);
            const char* path = togglePath[i];
            toggle[i].onClick = [this, i, path] { if (engine) engine->setParam (path, toggle[i].getToggleState() ? 1 : 0); };
            addAndMakeVisible (toggle[i]);
        }
        addChildComponent (voices);
        for (auto* b : { &globalTab, &voiceTab })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        addChildComponent (oscil);
        addChildComponent (subPage);
        addChildComponent (padPage);
        addChildComponent (fxPage);
        addChildComponent (masterPage);
        addChildComponent (modPage);
        addChildComponent (morePage);
        addChildComponent (shapePage);
        addChildComponent (resonPage);
        addChildComponent (kitPage);
        addChildComponent (ctrlPage);
        addChildComponent (envPage);
        addChildComponent (presetPage);
        addChildComponent (seqPage);
        addChildComponent (lfoPage);
        lfoTab.setWantsKeyboardFocus (false);
        addAndMakeVisible (lfoTab);
        lfoTab.onClick = [this] { showOnly (lfoPage); };
        presetTab.setWantsKeyboardFocus (false);
        addAndMakeVisible (presetTab);
        presetTab.onClick = [this] { showOnly (presetPage); };
        seqTab.setWantsKeyboardFocus (false);
        addAndMakeVisible (seqTab);
        seqTab.onClick = [this] { showOnly (seqPage); };
        envTab.setWantsKeyboardFocus (false);
        addAndMakeVisible (envTab);
        envTab.onClick = [this] { if (refresh) refresh(); showOnly (envPage); };
        for (auto* b : { &kitTab, &ctrlTab })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        kitTab.onClick  = [this] { showOnly (kitPage); };
        ctrlTab.onClick = [this] { showOnly (ctrlPage); };
        for (auto* b : { &resonTab })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        oscil.openShaping = [this] (int v, int p) { shapePage.choose (v, p); showOnly (shapePage); };
        shapePage.goBack = [this] { showOnly (oscil); };
        resonTab.onClick = [this] { showOnly (resonPage); };
        moreTab.setWantsKeyboardFocus (false);
        moreTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (moreTab);
        moreTab.onClick = [this]
        { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false);
            for (auto* p : { (juce::Component*) &voices, (juce::Component*) &oscil, (juce::Component*) &subPage, (juce::Component*) &padPage,
                             (juce::Component*) &fxPage, (juce::Component*) &masterPage, (juce::Component*) &modPage })
                p->setVisible (false);
            morePage.setVisible (true);
            morePage.toFront (false);
        };
        modTab.setWantsKeyboardFocus (false);
        modTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (modTab);
        modTab.onClick = [this]
        { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false);
            for (auto* p : { (juce::Component*) &voices, (juce::Component*) &oscil, (juce::Component*) &subPage,
                             (juce::Component*) &padPage, (juce::Component*) &fxPage, (juce::Component*) &masterPage })
                p->setVisible (false);
            modPage.setVisible (true);
            modPage.toFront (false);
        };
        masterTab.setWantsKeyboardFocus (false);
        masterTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (masterTab);
        masterTab.onClick = [this]
        { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false);
            for (auto* p : { (juce::Component*) &voices, (juce::Component*) &oscil, (juce::Component*) &subPage,
                             (juce::Component*) &padPage, (juce::Component*) &fxPage })
                p->setVisible (false);
            masterPage.setVisible (true);
            masterPage.toFront (false);
        };
        fxTab.setWantsKeyboardFocus (false);
        fxTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (fxTab);
        fxTab.onClick = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); voices.setVisible (false); oscil.setVisible (false); subPage.setVisible (false); padPage.setVisible (false); fxPage.setVisible (true); fxPage.toFront (false); };
        padTab.setWantsKeyboardFocus (false);
        padTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (padTab);
        padTab.onClick = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); fxPage.setVisible (false); voices.setVisible (false); oscil.setVisible (false); subPage.setVisible (false); padPage.setVisible (true); padPage.toFront (false); };
        subTab.setWantsKeyboardFocus (false);
        subTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (subTab);
        subTab.onClick = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); fxPage.setVisible (false); padPage.setVisible (false); voices.setVisible (false); oscil.setVisible (false); subPage.setVisible (true); subPage.toFront (false); };
        oscilTab.setWantsKeyboardFocus (false);
        oscilTab.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (oscilTab);
        globalTab.onClick = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); fxPage.setVisible (false); padPage.setVisible (false); subPage.setVisible (false); voices.setVisible (false); oscil.setVisible (false); };
        voiceTab.onClick  = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); fxPage.setVisible (false); padPage.setVisible (false); subPage.setVisible (false); oscil.setVisible (false); voices.setVisible (true); voices.toFront (false); };
        oscilTab.onClick  = [this] { seqPage.setVisible (false); lfoPage.setVisible (false); presetPage.setVisible (false); if (envPage.isVisible() && refresh) refresh(); envPage.setVisible (false); kitPage.setVisible (false); ctrlPage.setVisible (false); shapePage.setVisible (false); resonPage.setVisible (false); morePage.setVisible (false); modPage.setVisible (false); masterPage.setVisible (false); fxPage.setVisible (false); padPage.setVisible (false); subPage.setVisible (false); voices.setVisible (false); oscil.setVisible (true); oscil.toFront (false); };
        const char* titles[] = { "AMPLITUDE", "FREQUENCY  (and Part)", "FILTER" };
        for (int i = 0; i < 3; ++i)
        {
            title[i].setText (titles[i], juce::dontSendNotification);
            title[i].setColour (juce::Label::textColourId, juce::Colour (0xff1fd18a));
            addAndMakeVisible (title[i]);
        }
        status.setJustificationType (juce::Justification::centred);
        status.setColour (juce::Label::textColourId, juce::Colour (0xff1fd18a));
        setSize (980, 580);

        status.setText ("ZYNNM XT J24", juce::dontSendNotification);
        setSize (980, 580);
    }

    ~ZynScreen() override { setLookAndFeel (nullptr); }

    void restore (const std::map<juce::String, int>& saved)
    {
        voices.load (saved);
        oscil.load (saved);
        subPage.load (saved);
        padPage.load (saved);
        fxPage.load (saved);
        masterPage.load (saved);
        modPage.load (saved);
        morePage.load (saved);
        shapePage.load (saved);
        resonPage.load (saved);
        ctrlPage.load (saved);
        envPage.load (saved);
        seqPage.load (saved);
        for (size_t i = 0; i < knobs.size(); ++i)   // used by layers 2 to 16
        {
            int v = -100000;
            fetch (saved, specs[i].path, v);
            if (v != -100000) knobs[i]->show (v);
        }
        int v = filterType.getSelectedId() - 1;
        fetch (saved, ADG "GlobalFilter/Ptype", v);
        filterType.setSelectedId (v + 1, juce::dontSendNotification);
        for (int i = 0; i < 6; ++i)
        {
            int m = menu[i].getSelectedId() - 1 + menuBase[i];
            fetch (saved, menuPath[i], m);
            menu[i].setSelectedId (m - menuBase[i] + 1, juce::dontSendNotification);
        }
        int c = (int) coarse.getValue();
        fetch (saved, ADG "coarsedetune", c);
        coarse.setValue (c, juce::dontSendNotification);
        const char* switches[] = { ADG "PStereo", ADG "Hrandgrouping" };
        for (int i = 0; i < 2; ++i)
        {
            bool b = toggle[i].getToggleState();
            fetch (saved, switches[i], b);
            toggle[i].setToggleState (b, juce::dontSendNotification);
        }
    }

    void showOnly (juce::Component& page)
    {
        if (envPage.isVisible() && refresh) refresh();
        for (auto* p : { (juce::Component*) &voices, (juce::Component*) &oscil, (juce::Component*) &subPage, (juce::Component*) &padPage,
                         (juce::Component*) &fxPage, (juce::Component*) &masterPage, (juce::Component*) &modPage,
                         (juce::Component*) &morePage, (juce::Component*) &shapePage, (juce::Component*) &resonPage,
                     (juce::Component*) &kitPage, (juce::Component*) &ctrlPage,
                     (juce::Component*) &envPage, (juce::Component*) &presetPage, (juce::Component*) &seqPage, (juce::Component*) &lfoPage })
            p->setVisible (false);
        page.setVisible (true);
        page.toFront (false);
    }
    void setWaveSource (std::function<bool (int, float*)> f) { shapePage.source = std::move (f); }
    void showKit (std::function<void (int)> edit, int current, const std::map<juce::String, int>& all)
    {
        kitPage.edit = std::move (edit);
        kitPage.setCurrent (current);
        kitPage.load (all);
    }
    std::function<void()> refresh;
    void setPresetActions (std::function<void (const juce::File&)> o, std::function<void (const juce::File&)> s)
    {
        presetPage.openFile = std::move (o);
        presetPage.saveFile = std::move (s);
    }
    std::set<juce::String> addresses (const std::vector<const char*>& knobPaths)   // everything the screens show
    {
        std::set<juce::String> all;
        probe = &all;
        restore ({});
        kitPage.load ({});
        probe = nullptr;
        for (auto* p : knobPaths) all.insert (p);
        return all;
    }
    void showKnob (size_t i, int v) { knobs[i]->show (v); }
    void setLfoBank (zyn::LfoBank* b) { lfoPage.setBank (b); }
    void setSeqStep (int s) { seqPage.setPlayheadStep (s); }   // follow FL automation

    void resized() override
    {
        auto r = getLocalBounds();
        status.setBounds (r.removeFromTop (60));
        for (int row = 0; row < 3; ++row)
        {
            title[row].setBounds (r.removeFromTop (18));
            auto area = r.removeFromTop (94).reduced (8, 0);
            for (auto& k : knobs)
                if (k->row == row) k->setBounds (area.removeFromLeft (68));
            if (row == 2) filterType.setBounds (area.removeFromLeft (90).withSizeKeepingCentre (84, 24));
            if (row == 1) graph.setBounds (area.removeFromRight (200).reduced (0, 6));
        }
        auto bar = r.removeFromTop (58).reduced (8, 4);
        auto names = bar.removeFromTop (18);
        for (int i = 0; i < 6; ++i)
        {
            menuName[i].setBounds (names.removeFromLeft (110));
            menu[i].setBounds (bar.removeFromLeft (110).reduced (3, 4));
        }
        coarseName.setBounds (names.removeFromLeft (110));
        coarse.setBounds (bar.removeFromLeft (110).reduced (3, 4));
        toggle[0].setBounds (bar.removeFromLeft (80));
        toggle[1].setBounds (bar);
        keyboard.setBounds (r.reduced (8));
        voices.setBounds (0, title[0].getY(), getWidth(), keyboard.getY() - title[0].getY());
        oscil.setBounds (voices.getBounds());
        subPage.setBounds (voices.getBounds());
        padPage.setBounds (voices.getBounds());
        fxPage.setBounds (voices.getBounds());
        masterPage.setBounds (voices.getBounds());
        modPage.setBounds (voices.getBounds());
        morePage.setBounds (voices.getBounds());
        shapePage.setBounds (voices.getBounds());
        resonPage.setBounds (voices.getBounds());
        status.setVisible (false);
        kitPage.setBounds (voices.getBounds());
        ctrlPage.setBounds (voices.getBounds());
        envPage.setBounds (voices.getBounds());
        presetPage.setBounds (voices.getBounds());
        seqPage.setBounds (voices.getBounds());
        lfoPage.setBounds (voices.getBounds());
        {
            juce::Button* tabs[] = { &globalTab, &voiceTab, &oscilTab, &subTab, &padTab, &fxTab, &masterTab,
                                     &modTab, &moreTab, &resonTab, &kitTab, &ctrlTab, &envTab, &presetTab, &seqTab, &lfoTab };
            for (int i = 0; i < 16; ++i) tabs[i]->setBounds (3 + i * 61, 8, 59, 24);
        }
        status.setBounds (772, 0, getWidth() - 780, status.getBottom());
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff0b1020)); }

    // ---- audio ----
private:
    juce::MidiKeyboardState&    keyState;
    juce::Label                  status;
    MiniKeyboard                 keyboard;
    std::unique_ptr<ZynEngine>   engine;
    ZynLook look;
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox filterType;
    juce::Label title[3];
    EnvGraph graph;
    VoicePage voices { engine };
    OscilPage oscil { engine };
    SubPage subPage { engine };
    PadPage padPage { engine };
    FxPage fxPage { engine };
    GlobalPage masterPage { engine };
    ModPage modPage { engine };
    MorePage morePage { engine };
    ShapePage shapePage { engine };
    ResonPage resonPage { engine };
    KitPage kitPage { engine };
    CtrlPage ctrlPage { engine };
    EnvPage envPage { engine };
    PresetPage presetPage;
    SeqArpPage seqPage { engine };
    LfoPage lfoPage { engine };
    juce::TextButton lfoTab { "LFO" };
    juce::TextButton presetTab { "PRESET" };
    juce::TextButton seqTab { "SEQ" };
    juce::TextButton envTab { "ENV" };
    juce::TextButton kitTab { "KIT" }, ctrlTab { "CTRL" };
    juce::TextButton resonTab { "RESON" };
    juce::TextButton moreTab { "MORE" };
    juce::TextButton modTab { "MOD" };
    juce::TextButton masterTab { "GLOBAL" };
    juce::TextButton fxTab { "FX" };
    juce::TextButton padTab { "PAD" };
    juce::TextButton subTab { "SUB" };
    juce::TextButton oscilTab { "OSCIL" };
    juce::TextButton globalTab { "ADD" }, voiceTab { "VOICES" };
    juce::ComboBox menu[6];
    juce::Label menuName[6], coarseName;
    juce::Slider coarse;
    juce::ToggleButton toggle[2];
    int menuBase[6] = {};
    const char* menuPath[6] = {};

    void addMenu (int i, const char* text, const char* path, const juce::StringArray& items, int base, int start)
    {
        menuBase[i] = base;
        menuPath[i] = path;
        menuName[i].setText (text, juce::dontSendNotification);
        addAndMakeVisible (menuName[i]);
        menu[i].addItemList (items, 1);
        menu[i].setSelectedId (start - base + 1, juce::dontSendNotification);
        menu[i].setWantsKeyboardFocus (false);
        menu[i].setMouseClickGrabsKeyboardFocus (false);
        menu[i].onChange = [this, i, path]
        {
            if (engine) engine->setParam (path, menu[i].getSelectedId() - 1 + menuBase[i]);
        };
        addAndMakeVisible (menu[i]);
    }
    std::vector<float>           scratch;
    bool                         loggedFirstCallback = false;
};
