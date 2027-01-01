#pragma once

// Settings that act on the whole synth, as in the original master window.
class GlobalPage : public juce::Component
{
    static constexpr int num = 3;

public:
    GlobalPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        static const char* label[num] = { "Master volume", "Key shift", "Fine detune" };
        for (int i = 0; i < num; ++i)
        {
            auto& s = knob[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 60, 20);
            s.setWantsKeyboardFocus (false);
            s.setMouseClickGrabsKeyboardFocus (false);
            if (i == 1) s.setRange (-64.0, 63.0, 1.0);   // shown as semitones
            else        s.setRange (0.0, 127.0, 1.0);
            s.setDoubleClickReturnValue (true, i == 0 ? 80 : i == 1 ? 0 : 64);
            val[i] = i == 0 ? 80 : 64;
            s.onValueChange = [this, i]
            {
                val[i] = (int) knob[i].getValue() + (i == 1 ? 64 : 0);
                if (engine) engine->setParam (path (i), val[i]);
            };
            name[i].setText (label[i], juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (s);
            addAndMakeVisible (name[i]);
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int i = 0; i < num; ++i) fetch (saved, path (i), val[i]);
        show();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101c48)); }

    void resized() override
    {
        for (int i = 0; i < num; ++i)
        {
            name[i].setBounds (60 + i * 200, 60, 140, 20);
            knob[i].setBounds (60 + i * 200, 84, 140, 140);
        }
    }

private:
    static const char* path (int i)
    {
        return i == 0 ? "/Pvolume" : i == 1 ? "/Pkeyshift" : "/microtonal/Pglobalfinedetune";
    }
    void show()
    {
        for (int i = 0; i < num; ++i) knob[i].setValue (val[i] - (i == 1 ? 64 : 0), juce::dontSendNotification);
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[num] = {};
    juce::Slider knob[num];
    juce::Label name[num];
};

// Voice filter, LFOs, frequency envelope and modulator, for each of the 8 voices.
class ModPage : public juce::Component
{
    struct G { const char* name; const char* enable; int row, x; };
    struct K { int group; const char* name; const char* path; int def, lo, hi; };
    static constexpr int numG = 8, numK = 27;

    static const G* groups()
    {
        static const G g[numG] = {
            {"Amp LFO","PAmpLfoEnabled",0,0}, {"Freq LFO","PFreqLfoEnabled",0,330}, {"Filter LFO","PFilterLfoEnabled",0,660},
            {"Freq env","PFreqEnvelopeEnabled",1,0}, {"Voice filter","PFilterEnabled",2,0}, {"Filter env","PFilterEnvelopeEnabled",2,400},
            {"Modulator",nullptr,3,0}, {"Mod env","PFMAmpEnvelopeEnabled",3,590} };
        return g;
    }
    static const K* knobs()
    {
        static const K k[numK] = {
            {0,"Speed","AmpLfo/Pfreq",90,0,127}, {0,"Depth","AmpLfo/Pintensity",32,0,127}, {0,"Delay","AmpLfo/Pdelay",30,0,127},
            {1,"Speed","FreqLfo/Pfreq",50,0,127}, {1,"Depth","FreqLfo/Pintensity",40,0,127}, {1,"Delay","FreqLfo/Pdelay",0,0,127},
            {2,"Speed","FilterLfo/Pfreq",50,0,127}, {2,"Depth","FilterLfo/Pintensity",20,0,127}, {2,"Delay","FilterLfo/Pdelay",0,0,127},
            {3,"A.Value","FreqEnvelope/PA_val",30,0,127}, {3,"Attack","FreqEnvelope/PA_dt",40,0,127},
            {3,"Release","FreqEnvelope/PR_dt",60,0,127}, {3,"R.Value","FreqEnvelope/PR_val",64,0,127},
            {4,"Cutoff","VoiceFilter/Pfreq",50,0,127}, {4,"Reson.","VoiceFilter/Pq",60,0,127},
            {5,"Attack","FilterEnvelope/PA_dt",70,0,127}, {5,"Decay","FilterEnvelope/PD_dt",70,0,127}, {5,"Release","FilterEnvelope/PR_dt",10,0,127},
            {6,"Amount","PFMVolume",90,0,127}, {6,"Vel.Sns","PFMVelocityScaleFunction",64,0,127}, {6,"Octave","FMoctave",0,-8,7},
            {6,"Coarse","FMcoarsedetune",0,-64,63}, {6,"Detune","PFMDetune",8192,0,16383},
            {7,"Attack","FMAmpEnvelope/PA_dt",80,0,127}, {7,"Decay","FMAmpEnvelope/PD_dt",90,0,127},
            {7,"Sustain","FMAmpEnvelope/PS_val",127,0,127}, {7,"Release","FMAmpEnvelope/PR_dt",100,0,127} };
        return k;
    }

public:
    ModPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int v = 0; v < 8; ++v)
        {
            voice.addItem ("Voice " + juce::String (v + 1), v + 1);
            for (int i = 0; i < numK; ++i) val[v][i] = knobs()[i].def;
        }
        voice.setSelectedId (1, juce::dontSendNotification);
        voice.onChange = [this] { show(); };
        type.addItemList ({ "Off", "Morph", "Ring", "Phase", "Frequency", "Pulse width" }, 1);
        type.onChange = [this] { fm[current()] = type.getSelectedId() - 1; send ("PFMEnabled", fm[current()]); };
        for (auto* c : { &voice, &type })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        for (int i = 0; i < numG; ++i)
        {
            const char* leaf = groups()[i].enable;
            if (leaf == nullptr) continue;
            sw[i].setButtonText (groups()[i].name);
            sw[i].setWantsKeyboardFocus (false);
            sw[i].setMouseClickGrabsKeyboardFocus (false);
            sw[i].onClick = [this, i, leaf] { on[current()][i] = sw[i].getToggleState(); send (leaf, on[current()][i] ? 1 : 0); };
            addAndMakeVisible (sw[i]);
        }
        for (int i = 0; i < numK; ++i)
        {
            const K& k = knobs()[i];
            auto& s = knob[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 46, 14);
            s.setRange (k.lo, k.hi, 1.0);
            s.setDoubleClickReturnValue (true, k.def);
            s.setWantsKeyboardFocus (false);
            s.setMouseClickGrabsKeyboardFocus (false);
            const char* leaf = k.path;
            s.onValueChange = [this, i, leaf] { val[current()][i] = (int) knob[i].getValue(); send (leaf, val[current()][i]); };
            name[i].setText (k.name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            name[i].setFont (juce::Font (12.0f));
            addAndMakeVisible (s);
            addAndMakeVisible (name[i]);
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int v = 0; v < 8; ++v)
        {
            const auto root = "/part0/kit0/adpars/VoicePar" + juce::String (v) + "/";
            fetch (saved, root + "PFMEnabled", fm[v]);
            for (int i = 0; i < numG; ++i)
                if (groups()[i].enable != nullptr) fetch (saved, root + groups()[i].enable, on[v][i]);
            for (int i = 0; i < numK; ++i) fetch (saved, root + knobs()[i].path, val[v][i]);
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawText ("Modulator waveform: OSCIL tab, then choose Modulator wave.", 150, 6, 500, 24, juce::Justification::left);
        g.drawText ("Modulator type", 8, 280, 120, 16, juce::Justification::left);
    }

    void resized() override
    {
        voice.setBounds (8, 6, 130, 24);
        type.setBounds (8, 298, 110, 24);
        int used[numG] = {};
        for (int i = 0; i < numG; ++i)
            sw[i].setBounds (8 + groups()[i].x, 38 + groups()[i].row * 88 + 22, 112, 24);
        for (int i = 0; i < numK; ++i)
        {
            const G& g = groups()[knobs()[i].group];
            const int x = 8 + g.x + 120 + used[knobs()[i].group]++ * 66, y = 34 + g.row * 88;
            name[i].setBounds (x, y, 64, 14);
            knob[i].setBounds (x, y + 14, 64, 72);
        }
    }

private:
    int current() const { return juce::jmax (0, voice.getSelectedId() - 1); }
    void send (const char* leaf, int value)
    {
        const auto path = "/part0/kit0/adpars/VoicePar" + juce::String (current()) + "/" + leaf;
        if (engine) engine->setParam (path.toRawUTF8(), value);
    }
    void show()
    {
        const int v = current();
        type.setSelectedId (fm[v] + 1, juce::dontSendNotification);
        for (int i = 0; i < numG; ++i) sw[i].setToggleState (on[v][i], juce::dontSendNotification);
        for (int i = 0; i < numK; ++i) knob[i].setValue (val[v][i], juce::dontSendNotification);
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[8][numK] = {}, fm[8] = {};
    bool on[8][numG] = {};
    juce::ComboBox voice, type;
    juce::ToggleButton sw[numG];
    juce::Slider knob[numK];
    juce::Label name[numK];
};

// The remaining envelope, LFO and switch settings of the three engines.
class MorePage : public juce::Component
{
    struct C { int target; const char* name; const char* path; int def, hi, isSwitch; };
    static constexpr int num = 66;

    static const C* list()
    {
        static const C c[num] = {
            {0,"Amp phase","AmpLfo/Pstartphase",64,127,0},
            {0,"Amp rnd","AmpLfo/Prandomness",0,127,0},
            {0,"Amp spd.rnd","AmpLfo/Pfreqrand",0,127,0},
            {0,"Amp stretch","AmpLfo/Pstretch",64,127,0},
            {0,"Amp cont.","AmpLfo/Pcontinous",0,1,1},
            {0,"Frq phase","FreqLfo/Pstartphase",64,127,0},
            {0,"Frq rnd","FreqLfo/Prandomness",0,127,0},
            {0,"Frq spd.rnd","FreqLfo/Pfreqrand",0,127,0},
            {0,"Frq stretch","FreqLfo/Pstretch",64,127,0},
            {0,"Frq cont.","FreqLfo/Pcontinous",0,1,1},
            {0,"Flt phase","FilterLfo/Pstartphase",64,127,0},
            {0,"Flt rnd","FilterLfo/Prandomness",0,127,0},
            {0,"Flt spd.rnd","FilterLfo/Pfreqrand",0,127,0},
            {0,"Flt stretch","FilterLfo/Pstretch",64,127,0},
            {0,"Flt cont.","FilterLfo/Pcontinous",0,1,1},
            {0,"Amp env str","AmpEnvelope/Penvstretch",64,127,0},
            {0,"Forced rel","AmpEnvelope/Pforcedrelease",1,1,1},
            {0,"Linear env","AmpEnvelope/Plinearenvelope",0,1,1},
            {0,"Frq env str","FreqEnvelope/Penvstretch",64,127,0},
            {0,"Flt env str","FilterEnvelope/Penvstretch",64,127,0},
            {1,"Freq env","PFreqEnvelopeEnabled",0,1,1},
            {1,"Frq A.val","FreqEnvelope/PA_val",64,127,0},
            {1,"Frq att","FreqEnvelope/PA_dt",40,127,0},
            {1,"Frq rel","FreqEnvelope/PR_dt",60,127,0},
            {1,"Frq R.val","FreqEnvelope/PR_val",64,127,0},
            {1,"BW env","PBandWidthEnvelopeEnabled",0,1,1},
            {1,"BW A.val","BandWidthEnvelope/PA_val",64,127,0},
            {1,"BW att","BandWidthEnvelope/PA_dt",40,127,0},
            {1,"BW rel","BandWidthEnvelope/PR_dt",60,127,0},
            {1,"BW R.val","BandWidthEnvelope/PR_val",64,127,0},
            {1,"Flt A.val","GlobalFilterEnvelope/PA_val",64,127,0},
            {1,"Flt att","GlobalFilterEnvelope/PA_dt",40,127,0},
            {1,"Flt D.val","GlobalFilterEnvelope/PD_val",64,127,0},
            {1,"Flt dec","GlobalFilterEnvelope/PD_dt",70,127,0},
            {1,"Flt rel","GlobalFilterEnvelope/PR_dt",60,127,0},
            {1,"Flt R.val","GlobalFilterEnvelope/PR_val",64,127,0},
            {1,"Overtones","POvertoneSpread.type",0,7,0},
            {1,"Spread 1","POvertoneSpread.par1",0,255,0},
            {1,"Spread 2","POvertoneSpread.par2",0,255,0},
            {1,"Spread 3","POvertoneSpread.par3",0,255,0},
            {1,"Start","Pstart",1,2,0},
            {1,"Mag type","Phmagtype",0,4,0},
            {2,"Amp speed","AmpLfo/Pfreq",70,127,0},
            {2,"Amp depth","AmpLfo/Pintensity",0,127,0},
            {2,"Amp delay","AmpLfo/Pdelay",0,127,0},
            {2,"Frq speed","FreqLfo/Pfreq",70,127,0},
            {2,"Frq depth","FreqLfo/Pintensity",0,127,0},
            {2,"Frq delay","FreqLfo/Pdelay",0,127,0},
            {2,"Flt speed","FilterLfo/Pfreq",70,127,0},
            {2,"Flt depth","FilterLfo/Pintensity",0,127,0},
            {2,"Flt delay","FilterLfo/Pdelay",0,127,0},
            {2,"Frq A.val","FreqEnvelope/PA_val",64,127,0},
            {2,"Frq att","FreqEnvelope/PA_dt",40,127,0},
            {2,"Frq rel","FreqEnvelope/PR_dt",60,127,0},
            {2,"Frq R.val","FreqEnvelope/PR_val",64,127,0},
            {2,"Flt A.val","FilterEnvelope/PA_val",64,127,0},
            {2,"Flt att","FilterEnvelope/PA_dt",40,127,0},
            {2,"Flt D.val","FilterEnvelope/PD_val",64,127,0},
            {2,"Flt dec","FilterEnvelope/PD_dt",70,127,0},
            {2,"Flt rel","FilterEnvelope/PR_dt",60,127,0},
            {2,"Flt R.val","FilterEnvelope/PR_val",64,127,0},
            {2,"Punch","PPunchStrength",0,127,0},
            {2,"P.time","PPunchTime",60,127,0},
            {2,"P.stretch","PPunchStretch",64,127,0},
            {2,"P.vel","PPunchVelocitySensing",72,127,0},
            {2,"Stereo","PStereo",1,1,1}, };
        return c;
    }
    static juce::String full (int i)
    {
        static const char* root[3] = { "/part0/kit0/adpars/GlobalPar/", "/part0/kit0/subpars/", "/part0/kit0/padpars/" };
        return juce::String (root[list()[i].target]) + list()[i].path;
    }

public:
    MorePage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        box.addItemList ({ "ADsynth", "SUBsynth (turn it on first)", "PADsynth (turn it on first)" }, 1);
        box.setSelectedId (1, juce::dontSendNotification);
        box.onChange = [this] { show(); };
        box.setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
        for (int i = 0; i < num; ++i)
        {
            const C& c = list()[i];
            val[i] = c.def;
            name[i].setText (c.name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            name[i].setFont (juce::Font (11.5f));
            addChildComponent (name[i]);
            if (c.isSwitch != 0)
            {
                sw[i].setWantsKeyboardFocus (false);
                sw[i].setMouseClickGrabsKeyboardFocus (false);
                sw[i].onClick = [this, i] { val[i] = sw[i].getToggleState() ? 1 : 0; send (i); };
                addChildComponent (sw[i]);
            }
            else
            {
                auto& s = knob[i];
                s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 46, 14);
                s.setRange (0.0, c.hi, 1.0);
                s.setDoubleClickReturnValue (true, c.def);
                s.setWantsKeyboardFocus (false);
                s.setMouseClickGrabsKeyboardFocus (false);
                s.onValueChange = [this, i] { val[i] = (int) knob[i].getValue(); send (i); };
                addChildComponent (s);
            }
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int i = 0; i < num; ++i) fetch (saved, full (i), val[i]);
        show();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101c48)); }

    void resized() override
    {
        box.setBounds (8, 6, 240, 24);
        int count[3] = {};
        for (int i = 0; i < num; ++i)
        {
            const int n = count[list()[i].target]++;
            const int x = 10 + (n % 10) * 96, y = 38 + (n / 10) * 112;
            name[i].setBounds (x, y, 92, 16);
            knob[i].setBounds (x + 10, y + 18, 72, 84);
            sw[i].setBounds (x + 32, y + 38, 30, 28);
        }
    }

private:
    void send (int i) { if (engine) engine->setParam (full (i).toRawUTF8(), val[i]); }
    void show()
    {
        for (int i = 0; i < num; ++i)
        {
            const bool here = list()[i].target == box.getSelectedId() - 1;
            const bool isSwitch = list()[i].isSwitch != 0;
            name[i].setVisible (here);
            knob[i].setVisible (here && ! isSwitch);
            sw[i].setVisible (here && isSwitch);
            knob[i].setValue (val[i], juce::dontSendNotification);
            sw[i].setToggleState (val[i] != 0, juce::dontSendNotification);
        }
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[num] = {};
    juce::ComboBox box;
    juce::Slider knob[num];
    juce::ToggleButton sw[num];
    juce::Label name[num];
};
