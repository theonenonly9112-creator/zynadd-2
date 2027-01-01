#pragma once

//==============================================================================
// The eight ADSynth voices. The screen remembers each voice's values.
class VoicePage : public juce::Component
{
    struct V { const char* name; const char* path; int def, min, max; };
    static constexpr int numKnobs = 14, numSwitches = 3;

public:
    VoicePage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        static const V k[numKnobs] = {
            {"Volume","PVolume",100,0,127}, {"Pan","PPanning",64,0,127}, {"Vel.Sns","PAmpVelocityScaleFunction",127,0,127},
            {"Delay","PDelay",0,0,127}, {"Phase","Poscilphase",64,0,127},
            {"Octave","octave",0,-8,7}, {"Coarse","coarsedetune",0,-64,63}, {"Detune","PDetune",8192,0,16383},
            {"Unison","Unison_size",1,1,50}, {"Spread","Unison_frequency_spread",60,0,127},
            {"Attack","AmpEnvelope/PA_dt",0,0,127}, {"Decay","AmpEnvelope/PD_dt",100,0,127},
            {"Sustain","AmpEnvelope/PS_val",127,0,127}, {"Release","AmpEnvelope/PR_dt",100,0,127} };
        static const char* swName[numSwitches] = { "Voice on", "Own amp envelope", "Resonance" };
        static const char* swPath[numSwitches] = { "Enabled", "PAmpEnvelopeEnabled", "Presonance" };
        for (int i = 0; i < numKnobs; ++i)    knobLeaf[i] = k[i].path;
        for (int i = 0; i < numSwitches; ++i) switchLeaf[i] = swPath[i];

        for (int v = 0; v < 8; ++v)
        {
            for (int i = 0; i < numKnobs; ++i) val[v][i] = k[i].def;
            on[v][0] = (v == 0);  on[v][1] = false;  on[v][2] = true;
            type[v] = 0;
            voice.addItem ("Voice " + juce::String (v + 1), v + 1);
        }
        for (int i = 0; i < numKnobs; ++i)
        {
            auto& s = knob[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 50, 16);
            s.setRange (k[i].min, k[i].max, 1.0);
            s.setDoubleClickReturnValue (true, k[i].def);
            s.setWantsKeyboardFocus (false);
            s.setMouseClickGrabsKeyboardFocus (false);
            const char* leaf = k[i].path;
            s.onValueChange = [this, i, leaf] { val[current()][i] = (int) knob[i].getValue(); send (leaf, val[current()][i]); };
            s.onDragEnd = [this, i, leaf]
            {
                zynLog (("UI: voice " + juce::String (current() + 1) + " " + leaf + " = " + juce::String (val[current()][i])).toRawUTF8());
            };
            name[i].setText (k[i].name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (name[i]);
            addAndMakeVisible (s);
        }
        for (int i = 0; i < numSwitches; ++i)
        {
            sw[i].setButtonText (swName[i]);
            sw[i].setWantsKeyboardFocus (false);
            sw[i].setMouseClickGrabsKeyboardFocus (false);
            const char* leaf = swPath[i];
            sw[i].onClick = [this, i, leaf] { on[current()][i] = sw[i].getToggleState(); send (leaf, on[current()][i] ? 1 : 0); };
            addAndMakeVisible (sw[i]);
        }
        wave.addItemList ({ "Sound", "White noise", "Pink noise", "DC" }, 1);
        wave.onChange = [this] { type[current()] = wave.getSelectedId() - 1; send ("Type", type[current()]); };
        voice.setSelectedId (1, juce::dontSendNotification);
        voice.onChange = [this] { show(); };
        for (auto* c : { &voice, &wave })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int v = 0; v < 8; ++v)
        {
            const auto root = "/part0/kit0/adpars/VoicePar" + juce::String (v) + "/";
            for (int i = 0; i < numKnobs; ++i)    fetch (saved, root + knobLeaf[i], val[v][i]);
            for (int i = 0; i < numSwitches; ++i) fetch (saved, root + switchLeaf[i], on[v][i]);
            fetch (saved, root + "Type", type[v]);
        }
        show();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101c48)); }

    void resized() override
    {
        voice.setBounds (12, 10, 120, 26);
        sw[0].setBounds (146, 10, 100, 26);
        wave.setBounds (260, 10, 130, 26);
        sw[1].setBounds (410, 10, 170, 26);
        sw[2].setBounds (590, 10, 120, 26);
        for (int i = 0; i < numKnobs; ++i)
        {
            const int x = 12 + (i % 10) * 90, yy = 60 + (i / 10) * 130;
            name[i].setBounds (x, yy, 80, 16);
            knob[i].setBounds (x, yy + 18, 80, 90);
        }
    }

private:
    int current() const { return juce::jmax (0, voice.getSelectedId() - 1); }

    void send (const char* leaf, int value)
    {
        const auto path = "/part0/kit0/adpars/VoicePar" + juce::String (current()) + "/" + leaf;
        if (engine) engine->setParam (path.toRawUTF8(), value);
    }

    void show()   // put the chosen voice's values on screen without sending them
    {
        const int v = current();
        for (int i = 0; i < numKnobs; ++i)   knob[i].setValue (val[v][i], juce::dontSendNotification);
        for (int i = 0; i < numSwitches; ++i) sw[i].setToggleState (on[v][i], juce::dontSendNotification);
        wave.setSelectedId (type[v] + 1, juce::dontSendNotification);
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[8][numKnobs] = {}, type[8] = {};
    const char* knobLeaf[numKnobs] = {};
    const char* switchLeaf[numSwitches] = {};
    bool on[8][numSwitches] = {};
    juce::ComboBox voice, wave;
    juce::ToggleButton sw[numSwitches];
    juce::Slider knob[numKnobs];
    juce::Label name[numKnobs];
};

//==============================================================================
// Oscillator editor: base shape plus 32 harmonics, one set per voice.
class OscilPage : public juce::Component
{
    static constexpr int num = 32;

public:
    std::function<void (int, int)> openShaping;

    OscilPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int v = 0; v < 16; ++v)
        {
            if (v < 8) voice.addItem ("Voice " + juce::String (v + 1), v + 1);
            base[v] = 0;  par[v] = 64;
            for (int h = 0; h < num; ++h) { mag[v][h] = (h == 0 ? 127 : 64); phase[v][h] = 64; }
        }
        shape.addItemList ({ "Sine", "Triangle", "Pulse", "Saw", "Power", "Gauss", "Diode", "Abs sine",
                             "Pulse sine", "Stretch sine", "Chirp", "Abs stretch sine", "Chebyshev",
                             "Square", "Spike", "Circle" }, 1);
        voice.setSelectedId (1, juce::dontSendNotification);
        part.addItemList ({ "Voice wave", "Modulator wave" }, 1);
        part.setSelectedId (1, juce::dontSendNotification);
        part.onChange = [this] { show(); };
        part.setWantsKeyboardFocus (false);
        addAndMakeVisible (part);
        voice.onChange = [this] { show(); };
        shape.onChange = [this] { base[current()] = shape.getSelectedId() - 1; send ("Pcurrentbasefunc", base[current()]); };

        setup (shapePar, juce::Slider::LinearHorizontal, 64);
        shapePar.setTextBoxStyle (juce::Slider::TextBoxRight, true, 40, 22);
        shapePar.onValueChange = [this] { par[current()] = (int) shapePar.getValue(); send ("Pbasefuncpar", par[current()]); };

        for (int h = 0; h < num; ++h)
        {
            setup (magS[h], juce::Slider::LinearVertical, h == 0 ? 127 : 64);
            setup (phaseS[h], juce::Slider::LinearVertical, 64);
            magS[h].onValueChange = [this, h]
            {
                mag[current()][h] = (int) magS[h].getValue();
                send (("magnitude" + juce::String (h)).toRawUTF8(), mag[current()][h]);
            };
            phaseS[h].onValueChange = [this, h]
            {
                phase[current()][h] = (int) phaseS[h].getValue();
                send (("phase" + juce::String (h)).toRawUTF8(), phase[current()][h]);
            };
        }
        for (auto* c : { &voice, &shape })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        shaping.setWantsKeyboardFocus (false);
        shaping.onClick = [this] { if (openShaping) openShaping (voice.getSelectedId(), part.getSelectedId()); };
        addAndMakeVisible (shaping);
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int v = 0; v < 16; ++v)
        {
            const auto root = rootOf (v);
            fetch (saved, root + "Pcurrentbasefunc", base[v]);
            fetch (saved, root + "Pbasefuncpar", par[v]);
            for (int h = 0; h < num; ++h)
            {
                fetch (saved, root + "magnitude" + juce::String (h), mag[v][h]);
                fetch (saved, root + "phase" + juce::String (h), phase[v][h]);
            }
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawText ("Shape setting", 290, 10, 100, 26, juce::Justification::left);
        g.drawText ("HARMONICS  (1 to 32, middle = off, double-click = reset)", 12, 48, 500, 18, juce::Justification::left);
        g.drawText ("PHASE", 12, 270, 200, 18, juce::Justification::left);
    }

    void resized() override
    {
        voice.setBounds (12, 10, 120, 26);
        part.setBounds (660, 10, 170, 26);
        shaping.setBounds (842, 10, 126, 26);
        shape.setBounds (146, 10, 134, 26);
        shapePar.setBounds (390, 10, 240, 26);
        for (int h = 0; h < num; ++h)
        {
            magS[h].setBounds (12 + h * 30, 68, 26, 196);
            phaseS[h].setBounds (12 + h * 30, 290, 26, juce::jmax (60, getHeight() - 296));
        }
    }

private:
    void setup (juce::Slider& s, juce::Slider::SliderStyle style, int def)
    {
        s.setSliderStyle (style);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (0.0, 127.0, 1.0);
        s.setDoubleClickReturnValue (true, def);
        s.setWantsKeyboardFocus (false);
        s.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (s);
    }

    int current() const { return juce::jmax (0, voice.getSelectedId() - 1) + (part.getSelectedId() == 2 ? 8 : 0); }
    static juce::String rootOf (int n)
    {
        return "/part0/kit0/adpars/VoicePar" + juce::String (n % 8) + (n < 8 ? "/OscilSmp/" : "/FMSmp/");
    }

    void send (const char* leaf, int value)
    {
        const auto root = rootOf (current());
        if (engine)
        {
            engine->setParam ((root + leaf).toRawUTF8(), value);
            engine->setParam ((root + "prepare").toRawUTF8(), 0);
        }
    }

    void show()
    {
        const int v = current();
        shape.setSelectedId (base[v] + 1, juce::dontSendNotification);
        shapePar.setValue (par[v], juce::dontSendNotification);
        for (int h = 0; h < num; ++h)
        {
            magS[h].setValue (mag[v][h], juce::dontSendNotification);
            phaseS[h].setValue (phase[v][h], juce::dontSendNotification);
        }
    }

    std::unique_ptr<ZynEngine>& engine;
    int base[16] = {}, par[16] = {}, mag[16][num] = {}, phase[16][num] = {};
    juce::ComboBox voice, shape, part;
    juce::TextButton shaping { "SHAPING >" };
    juce::Slider shapePar, magS[num], phaseS[num];
};
