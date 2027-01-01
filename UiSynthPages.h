#pragma once

//==============================================================================
// SUBsynth: noise filtered into harmonics.
class SubPage : public juce::Component
{
    struct K { const char* name; const char* path; int def, min, max; };
    static constexpr int numKnobs = 13, numSw = 4, num = 32;

public:
    SubPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        static const K k[numKnobs] = {
            {"Volume","PVolume",96,0,127}, {"Pan","PPanning",64,0,127}, {"Vel.Sns","PAmpVelocityScaleFunction",90,0,127},
            {"Octave","octave",0,-8,7}, {"Coarse","coarsedetune",0,-64,63}, {"Detune","PDetune",8192,0,16383},
            {"Bandwidth","Pbandwidth",40,0,127}, {"BW Scale","Pbwscale",64,0,127},
            {"Attack","AmpEnvelope/PA_dt",0,0,127}, {"Decay","AmpEnvelope/PD_dt",40,0,127},
            {"Sustain","AmpEnvelope/PS_val",127,0,127}, {"Release","AmpEnvelope/PR_dt",25,0,127},
            {"Stages","Pnumstages",2,1,5} };
        static const char* swName[numSw] = { "SUBsynth on", "ADsynth on", "Stereo", "Filter on" };
        static const char* swPath[numSw] = { "Psubenabled", "Padenabled", "subpars/Pstereo", "subpars/PGlobalFilterEnabled" };

        for (int i = 0; i < numKnobs; ++i)
        {
            leaf[i] = k[i].path;
            val[i] = k[i].def;
            setup (knob[i], juce::Slider::RotaryHorizontalVerticalDrag, k[i].min, k[i].max, k[i].def);
            knob[i].setTextBoxStyle (juce::Slider::TextBoxBelow, true, 50, 16);
            knob[i].onValueChange = [this, i] { val[i] = (int) knob[i].getValue(); send (leaf[i], val[i]); };
            name[i].setText (k[i].name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (name[i]);
        }
        const char* extraLeaf[2] = { "GlobalFilter/Pfreq", "GlobalFilter/Pq" };
        const char* extraName[2] = { "Cutoff", "Reson." };
        for (int i = 0; i < 2; ++i)
        {
            fpath[i] = extraLeaf[i];
            fval[i] = i == 0 ? 80 : 40;
            setup (fknob[i], juce::Slider::LinearHorizontal, 0, 127, fval[i]);
            fknob[i].setTextBoxStyle (juce::Slider::TextBoxRight, true, 36, 20);
            fknob[i].onValueChange = [this, i] { fval[i] = (int) fknob[i].getValue(); send (fpath[i], fval[i]); };
            fname[i].setText (extraName[i], juce::dontSendNotification);
            addAndMakeVisible (fname[i]);
        }
        for (int i = 0; i < numSw; ++i)
        {
            swFull[i] = swPath[i];
            on[i] = (i == 1 || i == 2);
            sw[i].setButtonText (swName[i]);
            sw[i].setWantsKeyboardFocus (false);
            sw[i].setMouseClickGrabsKeyboardFocus (false);
            sw[i].onClick = [this, i]
            {
                on[i] = sw[i].getToggleState();
                if (engine) engine->setParam ((juce::String ("/part0/kit0/") + swFull[i]).toRawUTF8(), on[i] ? 1 : 0);
                if (i == 0 && on[0]) sendAll();   // the engine creates SUBsynth only now
            };
            addAndMakeVisible (sw[i]);
        }
        for (int h = 0; h < num; ++h)
        {
            mag[h] = h == 0 ? 127 : 0;
            bw[h] = 64;
            setup (magS[h], juce::Slider::LinearVertical, 0, 127, mag[h]);
            setup (bwS[h], juce::Slider::LinearVertical, 0, 127, 64);
            magS[h].onValueChange = [this, h] { mag[h] = (int) magS[h].getValue(); send (("Phmag" + juce::String (h)).toRawUTF8(), mag[h]); };
            bwS[h].onValueChange  = [this, h] { bw[h]  = (int) bwS[h].getValue();  send (("Phrelbw" + juce::String (h)).toRawUTF8(), bw[h]); };
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        const juce::String kit ("/part0/kit0/"), root (kit + "subpars/");
        for (int i = 0; i < numKnobs; ++i) fetch (saved, root + leaf[i], val[i]);
        for (int i = 0; i < 2; ++i)        fetch (saved, root + fpath[i], fval[i]);
        for (int i = 0; i < numSw; ++i)    fetch (saved, kit + swFull[i], on[i]);
        for (int h = 0; h < num; ++h)
        {
            fetch (saved, root + "Phmag" + juce::String (h), mag[h]);
            fetch (saved, root + "Phrelbw" + juce::String (h), bw[h]);
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawText ("HARMONICS (1 to 32)", 12, 144, 300, 16, juce::Justification::left);
        g.drawText ("BANDWIDTH of each harmonic (middle = normal)", 12, 268, 400, 16, juce::Justification::left);
    }

    void resized() override
    {
        for (int i = 0; i < numSw; ++i) sw[i].setBounds (12 + i * 130, 6, 124, 26);
        for (int i = 0; i < 2; ++i)
        {
            fname[i].setBounds (540 + i * 215, 6, 55, 26);
            fknob[i].setBounds (595 + i * 215, 8, 155, 22);
        }
        for (int i = 0; i < numKnobs; ++i)
        {
            name[i].setBounds (8 + i * 74, 40, 72, 16);
            knob[i].setBounds (8 + i * 74, 56, 72, 84);
        }
        for (int h = 0; h < num; ++h)
        {
            magS[h].setBounds (12 + h * 30, 162, 26, 102);
            bwS[h].setBounds (12 + h * 30, 286, 26, juce::jmax (60, getHeight() - 290));
        }
    }

private:
    void setup (juce::Slider& s, juce::Slider::SliderStyle style, int lo, int hi, int def)
    {
        s.setSliderStyle (style);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (lo, hi, 1.0);
        s.setDoubleClickReturnValue (true, def);
        s.setWantsKeyboardFocus (false);
        s.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (s);
    }

    void send (const char* what, int value)
    {
        if (engine) engine->setParam ((juce::String ("/part0/kit0/subpars/") + what).toRawUTF8(), value);
    }

    void sendAll()
    {
        for (int i = 0; i < numKnobs; ++i) send (leaf[i], val[i]);
        for (int i = 2; i < numSw; ++i)
            if (engine) engine->setParam ((juce::String ("/part0/kit0/") + swFull[i]).toRawUTF8(), on[i] ? 1 : 0);
        for (int i = 0; i < 2; ++i) send (fpath[i], fval[i]);
        for (int h = 0; h < num; ++h)
        {
            send (("Phmag" + juce::String (h)).toRawUTF8(), mag[h]);
            send (("Phrelbw" + juce::String (h)).toRawUTF8(), bw[h]);
        }
    }

    void show()
    {
        for (int i = 0; i < numKnobs; ++i) knob[i].setValue (val[i], juce::dontSendNotification);
        for (int i = 0; i < 2; ++i)        fknob[i].setValue (fval[i], juce::dontSendNotification);
        for (int i = 0; i < numSw; ++i)    sw[i].setToggleState (on[i], juce::dontSendNotification);
        for (int h = 0; h < num; ++h)
        {
            magS[h].setValue (mag[h], juce::dontSendNotification);
            bwS[h].setValue (bw[h], juce::dontSendNotification);
        }
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[numKnobs] = {}, fval[2] = {}, mag[num] = {}, bw[num] = {};
    bool on[numSw] = {};
    const char* leaf[numKnobs] = {};
    const char* fpath[2] = {};
    const char* swFull[numSw] = {};
    juce::Slider knob[numKnobs], fknob[2], magS[num], bwS[num];
    juce::Label name[numKnobs], fname[2];
    juce::ToggleButton sw[numSw];
};

// PADsynth: the sound is computed into wavetables, so changes need APPLY.
class PadPage : public juce::Component
{
    struct K { const char* name; const char* path; int def, max, min; };
    struct C { const char* name; const char* path; const char* items; int def; };
    static constexpr int numKnobs = 18, numMenus = 5, num = 32;

public:
    PadPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        static const K k[numKnobs] = {
            {"Volume","PVolume",90,127,0}, {"Pan","PPanning",64,127,0}, {"Vel.Sns","PAmpVelocityScaleFunction",64,127,0},
            {"Octave","octave",0,7,-8}, {"Coarse","coarsedetune",0,63,-64}, {"Detune","PDetune",8192,16383,0},
            {"Attack","AmpEnvelope/PA_dt",0,127,0}, {"Decay","AmpEnvelope/PD_dt",40,127,0},
            {"Sustain","AmpEnvelope/PS_val",127,127,0}, {"Release","AmpEnvelope/PR_dt",25,127,0},
            {"Cutoff","GlobalFilter/Pfreq",94,127,0}, {"Reson.","GlobalFilter/Pq",40,127,0},
            {"Bandwidth","Pbandwidth",500,1000,0}, {"Width","Php.width",127,127,0}, {"Peak","Php.base.par1",80,127,0},
            {"Multiply","Php.freqmult",0,127,0}, {"Modulate","Php.modulator.par1",0,127,0}, {"Spread","Phrpos.par1",0,255,0} };
        static const C c[numMenus] = {
            {"Mode","Pmode","Bandwidth,Discrete,Continuous",0},
            {"Profile","Php.base.type","Gaussian,Rectangle,Double exp",0},
            {"Overtones","Phrpos.type","Harmonic,Shift up,Shift low,Power up,Power low,Sine,Power,Shift",0},
            {"Quality","Pquality.samplesize","16k,32k,64k,128k,256k,512k,1M",3},
            {"Base shape","oscilgen/Pcurrentbasefunc","Sine,Triangle,Pulse,Saw,Power,Gauss,Diode,Abs sine,Pulse sine,Stretch sine,Chirp,Abs stretch sine,Chebyshev,Square,Spike,Circle",0} };

        for (int i = 0; i < numKnobs; ++i)
        {
            leaf[i] = k[i].path;
            val[i] = kdef[i] = k[i].def;
            setup (knob[i], juce::Slider::RotaryHorizontalVerticalDrag, k[i].min, k[i].max, k[i].def);
            knob[i].setTextBoxStyle (juce::Slider::TextBoxBelow, true, 50, 16);
            knob[i].onValueChange = [this, i] { val[i] = (int) knob[i].getValue(); send (leaf[i], val[i]); };
            name[i].setText (k[i].name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (name[i]);
        }
        for (int i = 0; i < numMenus; ++i)
        {
            mleaf[i] = c[i].path;
            mval[i] = mdef[i] = c[i].def;
            menu[i].addItemList (juce::StringArray::fromTokens (c[i].items, ",", ""), 1);
            menu[i].setWantsKeyboardFocus (false);
            menu[i].setMouseClickGrabsKeyboardFocus (false);
            menu[i].onChange = [this, i] { mval[i] = menu[i].getSelectedId() - 1; send (mleaf[i], mval[i]); };
            mname[i].setText (c[i].name, juce::dontSendNotification);
            addAndMakeVisible (menu[i]);
            addAndMakeVisible (mname[i]);
        }
        for (int h = 0; h < num; ++h)
        {
            mag[h] = h == 0 ? 127 : 64;
            setup (magS[h], juce::Slider::LinearVertical, 0, 127, mag[h]);
            magS[h].onValueChange = [this, h]
            {
                mag[h] = (int) magS[h].getValue();
                send (("oscilgen/magnitude" + juce::String (h)).toRawUTF8(), mag[h]);
            };
        }
        enable.setButtonText ("PADsynth on");
        apply.setButtonText ("APPLY CHANGES");
        for (auto* b : { static_cast<juce::Button*> (&enable), static_cast<juce::Button*> (&apply) })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        enable.onClick = [this]
        {
            on = enable.getToggleState();
            if (engine) engine->setParam ("/part0/kit0/Ppadenabled", on ? 1 : 0);
            if (on) { sendChanged(); rebuild(); }
        };
        apply.onClick = [this] { rebuild(); };
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        const juce::String root ("/part0/kit0/padpars/");
        fetch (saved, "/part0/kit0/Ppadenabled", on);
        for (int i = 0; i < numKnobs; ++i) fetch (saved, root + leaf[i], val[i]);
        for (int i = 0; i < numMenus; ++i) fetch (saved, root + mleaf[i], mval[i]);
        for (int h = 0; h < num; ++h)      fetch (saved, root + "oscilgen/magnitude" + juce::String (h), mag[h]);
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawText ("Bandwidth, shape and overtone changes are heard after APPLY CHANGES", 320, 6, 640, 26, juce::Justification::left);
        g.drawText ("BASE HARMONICS (1 to 32, middle = off)", 12, 250, 400, 16, juce::Justification::left);
    }

    void resized() override
    {
        enable.setBounds (12, 6, 130, 26);
        apply.setBounds (150, 6, 150, 26);
        for (int i = 0; i < numKnobs; ++i)
        {
            const int x = 8 + (i % 12) * 80, y = i < 12 ? 38 : 142;
            name[i].setBounds (x, y, 76, 16);
            knob[i].setBounds (x, y + 16, 76, 84);
        }
        for (int i = 0; i < numMenus; ++i)
        {
            const int x = 496 + (i % 3) * 158, y = i < 3 ? 144 : 196;
            mname[i].setBounds (x, y, 150, 18);
            menu[i].setBounds (x, y + 19, 150, 24);
        }
        for (int h = 0; h < num; ++h)
            magS[h].setBounds (12 + h * 30, 268, 26, juce::jmax (60, getHeight() - 272));
    }

private:
    void setup (juce::Slider& s, juce::Slider::SliderStyle style, int lo, int hi, int def)
    {
        s.setSliderStyle (style);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (lo, hi, 1.0);
        s.setDoubleClickReturnValue (true, def);
        s.setWantsKeyboardFocus (false);
        s.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (s);
    }

    void send (const char* what, int value)   // nothing exists in the engine until PADsynth is on
    {
        if (on && engine) engine->setParam ((juce::String ("/part0/kit0/padpars/") + what).toRawUTF8(), value);
    }

    void sendChanged()
    {
        for (int i = 0; i < numKnobs; ++i) if (val[i] != kdef[i])  send (leaf[i], val[i]);
        for (int i = 0; i < numMenus; ++i) if (mval[i] != mdef[i]) send (mleaf[i], mval[i]);
        for (int h = 0; h < num; ++h)
            if (mag[h] != (h == 0 ? 127 : 64)) send (("oscilgen/magnitude" + juce::String (h)).toRawUTF8(), mag[h]);
    }

    void rebuild()
    {
        send ("oscilgen/prepare", 0);
        send ("prepare", 0);
    }

    void show()
    {
        enable.setToggleState (on, juce::dontSendNotification);
        for (int i = 0; i < numKnobs; ++i) knob[i].setValue (val[i], juce::dontSendNotification);
        for (int i = 0; i < numMenus; ++i) menu[i].setSelectedId (mval[i] + 1, juce::dontSendNotification);
        for (int h = 0; h < num; ++h)      magS[h].setValue (mag[h], juce::dontSendNotification);
    }

    std::unique_ptr<ZynEngine>& engine;
    bool on = false;
    int val[numKnobs] = {}, kdef[numKnobs] = {}, mval[numMenus] = {}, mdef[numMenus] = {}, mag[num] = {};
    const char* leaf[numKnobs] = {};
    const char* mleaf[numMenus] = {};
    juce::ToggleButton enable;
    juce::TextButton apply;
    juce::ComboBox menu[numMenus];
    juce::Slider knob[numKnobs], magS[num];
    juce::Label name[numKnobs], mname[numMenus];
};
