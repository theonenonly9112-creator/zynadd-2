#pragma once

// Filter editor with the formant graph, for the three engines and the Dynamic Filter effect.
class FilterPage : public juce::Component
{
    static constexpr int targets = 14, vowels = 6, forms = 12, numG = 5;

    struct Data
    {
        int cat = 0, g[numG] = { 3, 64, 64, 64, 64 };   // count, centre, range, slowness, clearness
        int v[vowels][forms][3];                        // freq, amp, q
    };

public:
    FilterPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (auto& d : data)
            for (int w = 0; w < vowels; ++w)
                for (int f = 0; f < forms; ++f)
                {
                    d.v[w][f][0] = (20 + f * 23 + w * 13) % 128;
                    d.v[w][f][1] = 127;
                    d.v[w][f][2] = 64;
                }
        targetBox.addItemList ({ "ADsynth filter", "SUBsynth filter", "PADsynth filter" }, 1);
        for (int s = 1; s <= 11; ++s) targetBox.addItem ("Dynamic filter in FX slot " + juce::String (s), s + 3);
        categoryBox.addItemList ({ "Analog", "Formant", "State variable" }, 1);
        for (int w = 0; w < vowels; ++w) vowelBox.addItem ("Vowel " + juce::String (w + 1), w + 1);
        targetBox.setSelectedId (1, juce::dontSendNotification);
        vowelBox.setSelectedId (1, juce::dontSendNotification);
        targetBox.onChange = [this] { show(); };
        vowelBox.onChange = [this] { show(); };
        categoryBox.onChange = [this]
        {
            d().cat = categoryBox.getSelectedId() - 1;
            send ("Pcategory", d().cat);
            if (d().cat == 1) sendFormants();   // make the engine match what the graph shows
        };
        for (auto* c : { &targetBox, &categoryBox, &vowelBox })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        back.setWantsKeyboardFocus (false);
        back.onClick = [this] { setVisible (false); };
        addAndMakeVisible (back);

        static const char* gName[numG] = { "Formants", "Centre", "Range", "Slowness", "Clearness" };
        for (int i = 0; i < numG; ++i)
        {
            setup (gs[i], juce::Slider::LinearHorizontal, i == 0 ? 1 : 0, i == 0 ? 12 : 127);
            gs[i].setTextBoxStyle (juce::Slider::TextBoxRight, true, 36, 20);
            gs[i].onValueChange = [this, i]
            {
                d().g[i] = (int) gs[i].getValue();
                send (globalLeaf (i), d().g[i]);
                show();
            };
            gl[i].setText (gName[i], juce::dontSendNotification);
            addAndMakeVisible (gl[i]);
        }
        for (int f = 0; f < forms; ++f)
            for (int k = 0; k < 3; ++k)
            {
                auto& s = fs[f][k];
                setup (s, juce::Slider::RotaryHorizontalVerticalDrag, 0, 127);
                s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
                s.setPopupDisplayEnabled (true, false, this);
                s.onValueChange = [this, f, k]
                {
                    d().v[vowel()][f][k] = (int) fs[f][k].getValue();
                    send (formantLeaf (vowel(), f, k), d().v[vowel()][f][k]);
                    repaint();
                };
            }
        show();
    }

    void choose (int target) { targetBox.setSelectedId (target + 1, juce::dontSendNotification); show(); }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int t = 0; t < targets; ++t)
        {
            auto& x = data[t];
            fetch (saved, root (t) + "Pcategory", x.cat);
            for (int i = 0; i < numG; ++i) fetch (saved, root (t) + globalLeaf (i), x.g[i]);
            for (int w = 0; w < vowels; ++w)
                for (int f = 0; f < forms; ++f)
                    for (int k = 0; k < 3; ++k) fetch (saved, root (t) + formantLeaf (w, f, k), x.v[w][f][k]);
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        const juce::Rectangle<float> box (12.0f, 40.0f, getWidth() - 24.0f, 128.0f);
        g.setColour (juce::Colour (0xff070d28));
        g.fillRect (box);
        g.setFont (11.0f);
        for (int hz : { 100, 1000, 10000 })
        {
            const float x = box.getX() + box.getWidth() * std::log10 (hz / 20.0f) / 3.0f;
            g.setColour (juce::Colour (0xff2a3c70));
            g.drawVerticalLine ((int) x, box.getY(), box.getBottom());
            g.setColour (juce::Colours::grey);
            g.drawText (juce::String (hz) + " Hz", (int) x + 3, (int) box.getBottom() - 14, 70, 12, juce::Justification::left);
        }
        const auto& x = data[target()];
        juce::Path curve;
        for (int px = 0; px < (int) box.getWidth(); px += 2)
        {
            const float hz = 20.0f * std::pow (1000.0f, px / box.getWidth());
            float sum = 0.0f;
            for (int f = 0; f < x.g[0]; ++f)
            {
                const int* p = x.v[vowel()][f];
                const float centre = 10000.0f * std::pow (10.0f, -(1.0f - x.g[1] / 127.0f) * 2.0f);
                const float octaves = 0.25f + 10.0f * x.g[2] / 127.0f;
                const float f0 = centre / std::sqrt (std::pow (2.0f, octaves)) * std::pow (2.0f, octaves * p[0] / 127.0f);
                const float amp = std::pow (0.1f, (1.0f - p[1] / 127.0f) * 4.0f);
                const float q = std::pow (25.0f, (p[2] - 32.0f) / 64.0f);
                const float off = q * (hz / f0 - f0 / hz);
                sum += amp / std::sqrt (1.0f + off * off);
            }
            const float db = juce::jlimit (-48.0f, 12.0f, 20.0f * std::log10 (sum + 1.0e-6f));
            const float y = box.getY() + (12.0f - db) / 60.0f * box.getHeight();
            if (px == 0) curve.startNewSubPath (box.getX(), y);
            else         curve.lineTo (box.getX() + px, y);
        }
        g.setColour (juce::Colour (x.cat == 1 ? 0xff1fd18a : 0xff55608a));
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        g.setColour (juce::Colours::white);
        g.drawText (x.cat == 1 ? "FORMANT CURVE (approximate)" : "Choose Formant to use this curve",
                    (int) box.getX() + 6, (int) box.getY() + 2, 300, 14, juce::Justification::left);
        g.setFont (13.0f);
        static const char* row[3] = { "Freq", "Level", "Sharp" };
        for (int k = 0; k < 3; ++k) g.drawText (row[k], 8, 228 + k * 50, 50, 46, juce::Justification::left);
    }

    void resized() override
    {
        back.setBounds (12, 8, 130, 26);
        targetBox.setBounds (156, 8, 260, 26);
        categoryBox.setBounds (430, 8, 160, 26);
        vowelBox.setBounds (604, 8, 140, 26);
        for (int i = 0; i < numG; ++i)
        {
            gl[i].setBounds (8 + i * 194, 172, 190, 18);
            gs[i].setBounds (8 + i * 194, 190, 190, 24);
        }
        for (int f = 0; f < forms; ++f)
            for (int k = 0; k < 3; ++k) fs[f][k].setBounds (64 + f * 75, 228 + k * 50, 48, 46);
    }

private:
    static juce::String root (int t)
    {
        if (t == 0) return "/part0/kit0/adpars/GlobalPar/GlobalFilter/";
        if (t == 1) return "/part0/kit0/subpars/GlobalFilter/";
        if (t == 2) return "/part0/kit0/padpars/GlobalFilter/";
        const int s = t - 3;
        return (s < 3 ? "/part0/partefx" + juce::String (s) : "/insefx" + juce::String (s - 3)) + "/filterpars/";
    }
    static juce::String globalLeaf (int i)
    {
        static const char* n[numG] = { "Pnumformants", "Pcenterfreq", "Poctavesfreq", "Pformantslowness", "Pvowelclearness" };
        return n[i];
    }
    static juce::String formantLeaf (int w, int f, int k)
    {
        return "Pvowels" + juce::String (w) + "/Pformants" + juce::String (f) + "/" + (k == 0 ? "freq" : k == 1 ? "amp" : "q");
    }
    int target() const { return juce::jmax (0, targetBox.getSelectedId() - 1); }
    int vowel() const  { return juce::jmax (0, vowelBox.getSelectedId() - 1); }
    Data& d()          { return data[target()]; }

    void send (const juce::String& leaf, int value)
    {
        if (engine) engine->setParam ((root (target()) + leaf).toRawUTF8(), value);
    }
    void sendFormants()
    {
        for (int i = 0; i < numG; ++i) send (globalLeaf (i), d().g[i]);
        for (int w = 0; w < vowels; ++w)
            for (int f = 0; f < forms; ++f)
                for (int k = 0; k < 3; ++k) send (formantLeaf (w, f, k), d().v[w][f][k]);
    }
    void setup (juce::Slider& s, juce::Slider::SliderStyle style, int lo, int hi)
    {
        s.setSliderStyle (style);
        s.setRange (lo, hi, 1.0);
        s.setWantsKeyboardFocus (false);
        s.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (s);
    }
    void show()
    {
        categoryBox.setSelectedId (d().cat + 1, juce::dontSendNotification);
        for (int i = 0; i < numG; ++i) gs[i].setValue (d().g[i], juce::dontSendNotification);
        for (int f = 0; f < forms; ++f)
            for (int k = 0; k < 3; ++k)
            {
                fs[f][k].setValue (d().v[vowel()][f][k], juce::dontSendNotification);
                fs[f][k].setVisible (f < d().g[0]);
            }
        repaint();
    }

    std::unique_ptr<ZynEngine>& engine;
    Data data[targets];
    juce::TextButton back { "< BACK TO RACK" };
    juce::ComboBox targetBox, categoryBox, vowelBox;
    juce::Slider gs[numG], fs[forms][3];
    juce::Label gl[numG];
};

// The effects rack: slots 1-3 are the instrument effects, 4-11 are insertion
// effects pointed at Part 1. The sound runs through them in that order.
class FxPage : public juce::Component
{
    static constexpr int slots = 11, maxPar = 15, forget = -100000;

public:
    FxPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        typeBox.addItemList ({ "None", "Reverb", "Echo", "Chorus", "Phaser", "Alienwah", "Distortion", "EQ", "Dynamic filter" }, 1);
        if (fxTypes > 8) typeBox.addItemList ({ "Satana saturation", "ZynComp", "Stereo widener", "Multiband comp" }, 9 + 1);
        if (fxTypes > 12) typeBox.addItemList ({ "Sympathetic res." }, 13 + 1);
        for (int s = 0; s < slots; ++s)
        {
            slotButton[s].setWantsKeyboardFocus (false);
            slotButton[s].setMouseClickGrabsKeyboardFocus (false);
            slotButton[s].onClick = [this, s] { cur = s; show(); };
            addAndMakeVisible (slotButton[s]);
        }
        for (auto* c : { &typeBox, &presetBox })
        {
            c->setWantsKeyboardFocus (false);
            c->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        typeBox.onChange = [this]
        {
            type[cur] = typeBox.getSelectedId() - 1;
            preset[cur] = 0;
            forgetStored (true);
            defaults (cur);
            send ("efftype", type[cur]);
            if (cur >= 3 && engine)   // connect the insertion slot to Part 1, or disconnect it
                engine->setParam (("/Pinsparts" + juce::String (cur - 3)).toRawUTF8(), type[cur] != 0 ? 0 : -1);
            show();
        };
        presetBox.onChange = [this]
        {
            preset[cur] = presetBox.getSelectedId() - 1;
            forgetStored (false);
            defaults (cur);
            send ("preset", preset[cur]);
            show();
        };
        for (int b = 1; b <= 8; ++b) bandBox.addItem ("EQ band " + juce::String (b), b);
        bandBox.setSelectedId (1, juce::dontSendNotification);
        bandBox.setWantsKeyboardFocus (false);
        bandBox.onChange = [this] { show(); };
        addChildComponent (bandBox);
        for (int k = 0; k < maxPar; ++k)
        {
            auto& s = knob[k];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 50, 16);
            s.setWantsKeyboardFocus (false);
            s.setMouseClickGrabsKeyboardFocus (false);
            s.onValueChange = [this, k]
            {
                const int p = index[k];
                val[cur][p] = (int) knob[k].getValue();
                send (("parameter" + juce::String (p)).toRawUTF8(), val[cur][p]);
            };
            name[k].setJustificationType (juce::Justification::centred);
            addChildComponent (s);
            addChildComponent (name[k]);
        }
        for (int s = 0; s < slots; ++s) { type[s] = 0; preset[s] = 0; defaults (s); }
        filterButton.setWantsKeyboardFocus (false);
        filterButton.onClick = [this]
        {
            if (type[cur] == 8) filterPage.choose (cur + 3);   // start on this slot's dynamic filter
            filterPage.setVisible (true);
            filterPage.toFront (false);
        };
        addAndMakeVisible (filterButton);
        addChildComponent (filterPage);
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        filterPage.load (saved);
        for (int s = 0; s < slots; ++s)
        {
            type[s] = 0; preset[s] = 0;
            fetch (saved, root (s) + "efftype", type[s]);
            fetch (saved, root (s) + "preset", preset[s]);
            defaults (s);
            for (int p = 0; p < 64; ++p) fetch (saved, root (s) + "parameter" + juce::String (p), val[s][p]);
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (13.0f);
        g.drawText ("The sound goes through slot 1 to slot 11, left to right.", 420, 62, 500, 24, juce::Justification::left);
    }

    void resized() override
    {
        for (int s = 0; s < slots; ++s) slotButton[s].setBounds (8 + s * 88, 8, 84, 42);
        typeBox.setBounds (12, 62, 180, 24);
        presetBox.setBounds (206, 62, 180, 24);
        bandBox.setBounds (206, 62, 180, 24);
        filterButton.setBounds (838, 62, 130, 24);
        filterPage.setBounds (getLocalBounds());
        for (int k = 0; k < maxPar; ++k)
        {
            const int x = 12 + (k % 8) * 116, y = 104 + (k / 8) * 130;
            name[k].setBounds (x, y, 100, 16);
            knob[k].setBounds (x, y + 18, 100, 92);
        }
    }

private:
    static juce::String root (int s)
    {
        return s < 3 ? "/part0/partefx" + juce::String (s) + "/" : "/insefx" + juce::String (s - 3) + "/";
    }

    static juce::String presetName (int t, int i)
    {
        static const char* names[14] = {
            "",
            "Cathedral 1,Cathedral 2,Cathedral 3,Hall 1,Hall 2,Room 1,Room 2,Basement,Tunnel,Echoed 1,Echoed 2,Very Long 1,Very Long 2",
            "Echo 1,Echo 2,Echo 3,Simple Echo,Canyon,Panning Echo 1,Panning Echo 2,Panning Echo 3,Feedback Echo",
            "Chorus 1,Chorus 2,Chorus 3,Celeste 1,Celeste 2,Flange 1,Flange 2,Flange 3,Flange 4,Flange 5",
            "Phaser 1,Phaser 2,Phaser 3,Phaser 4,Phaser 5,Phaser 6,APhaser 1,APhaser 2,APhaser 3,APhaser 4,APhaser 5,APhaser 6",
            "Alienwah 1,Alienwah 2,Alienwah 3,Alienwah 4",
            "Overdrive 1,Overdrive 2,A. Exciter 1,A. Exciter 2,Guitar Amp,Quantisize",
            "",
            "WahWah,AutoWah,Sweep,VocalMorph1,VocalMorph2",
            "Warm,Crunch,Fire,Subtle",
            "Gentle,Punchy,Limiter,Squash",
            "Subtle,Wide,Huge,Extreme",
            "Gentle,Punchy,Heavy,Slow",
            "Generic,Piano 12-Str,Piano 60-Str,Guitar 6-Str,Guitar 12-Str" };
        const auto l = juce::StringArray::fromTokens (names[juce::jlimit (0, 13, t)], ",", "");
        return i < l.size() ? l[i] : "Preset " + juce::String (i + 1);
    }

    static juce::StringArray presetsOf (int t)
    {
        static const char* table[14] = {
"",
            "80,64,63,24,0,0,0,85,5,83,1,64,20|80,64,69,35,0,0,0,127,0,71,0,64,20|80,64,69,24,0,0,0,127,75,78,1,85,20|90,64,51,10,0,0,0,127,21,78,1,64,20|90,64,53,20,0,0,0,127,75,71,1,64,20|100,64,33,0,0,0,0,127,0,106,0,30,20|100,64,21,26,0,0,0,62,0,77,1,45,20|110,64,14,0,0,0,0,127,5,71,0,25,20|85,80,84,20,42,0,0,51,0,78,1,105,20|95,64,26,60,71,0,0,114,0,64,1,64,20|90,64,40,88,71,0,0,114,0,88,1,64,20|90,64,93,15,0,0,0,114,0,77,0,95,20|90,64,111,30,0,0,0,114,90,74,1,80,20",
            "67,64,35,64,30,59,0|67,64,21,64,30,59,0|67,75,60,64,30,59,10|67,60,44,64,30,0,0|67,60,102,50,30,82,48|67,64,44,17,0,82,24|81,60,46,118,100,68,18|81,60,26,100,127,67,36|62,64,28,64,100,90,55",
            "64,64,50,0,0,90,40,85,64,119,0,0|64,64,45,0,0,98,56,90,64,19,0,0|64,64,29,0,1,42,97,95,90,127,0,0|64,64,26,0,0,42,115,18,90,127,0,0|64,64,29,117,0,50,115,9,31,127,0,1|64,64,57,0,0,60,23,3,62,0,0,0|64,64,33,34,1,40,35,3,109,0,0,0|64,64,53,34,1,94,35,3,54,0,0,1|64,64,40,0,1,62,12,19,97,0,0,0|64,64,55,105,0,24,39,19,17,0,0,1",
            "64,64,36,0,0,64,110,64,1,0,0,20,0,0,0|64,64,35,0,0,88,40,64,3,0,0,20,0,0,0|64,64,31,0,0,66,68,107,2,0,0,20,0,0,0|39,64,22,0,0,66,67,10,5,0,1,20,0,0,0|64,64,20,0,1,110,67,78,10,0,0,20,0,0,0|64,64,53,100,0,58,37,78,3,0,0,20,0,0,0|64,64,14,0,1,64,64,40,4,10,0,110,1,20,1|64,64,14,5,1,64,70,40,6,10,0,110,1,20,1|64,64,9,0,0,64,60,40,8,10,0,40,0,20,1|64,64,14,10,0,64,45,80,7,10,1,110,1,20,1|25,64,127,10,0,64,25,16,8,100,0,25,0,20,1|64,64,1,10,1,64,70,40,12,10,0,110,1,20,1",
            "127,64,70,0,0,62,60,105,25,0,64|127,64,73,106,0,101,60,105,17,0,64|127,64,63,0,1,100,112,105,31,0,42|93,64,25,0,1,66,101,11,47,0,86",
            "127,64,35,56,70,0,0,96,0,0,0|127,64,35,29,75,1,0,127,0,0,0|64,64,35,75,80,5,0,127,105,1,0|64,64,35,85,62,1,0,127,118,1,0|127,64,35,63,75,2,0,55,0,0,0|127,64,35,88,75,4,0,127,0,1,0",
            "",
            "110,64,80,0,0,64,0,90,0,60|110,64,70,0,0,80,70,0,0,60|100,64,30,0,0,50,80,0,0,60|110,64,80,0,0,64,0,64,0,60|127,64,50,0,0,96,64,0,0,60",
            "127,64,13,64,64,110|127,64,38,51,76,100|127,64,89,38,102,90|64,64,6,64,38,127",
            "127,89,10,61,87,21|127,76,33,33,67,42|127,114,127,0,64,11|127,64,60,22,59,64",
            "127,25|127,50|127,85|127,127",
            "127,64,74,38,79|127,70,80,64,60|127,80,88,110,50|127,64,76,64,105",
            "127,64,125,5,80,10,0,127,0,3,12,57|100,64,125,5,80,10,0,127,0,3,12,57|80,64,125,5,90,5,0,127,0,1,60,33|100,64,110,20,65,0,0,127,0,1,6,52|90,64,110,20,77,10,0,127,0,2,6,52" };
        return juce::StringArray::fromTokens (table[juce::jlimit (0, 13, t)], "|", "");
    }

    // Knob list of each effect as index:name:maximum
    static juce::StringArray knobsOf (int t)
    {
        static const char* list[14] = {
            "",
            "0:Volume,1:Pan,2:Time,3:Init.delay,4:Init.fb,7:Low-pass,8:High-pass,9:Damp,10:Type:2,11:Room size,12:Bandwidth",
            "0:Volume,1:Pan,2:Delay,3:L/R delay,4:L/R cross,5:Feedback,6:Damp",
            "0:Volume,1:Pan,2:Speed,3:Randomness,4:LFO type:1,5:Stereo,6:Depth,7:Delay,8:Feedback,9:L/R cross,11:Subtract:1",
            "0:Volume,1:Pan,2:Speed,3:Randomness,4:LFO type:1,5:Stereo,6:Depth,7:Feedback,8:Stages:12,9:L/R cross,10:Subtract:1,11:Phase,12:Hyper:1,13:Distortion,14:Analog:1",
            "0:Volume,1:Pan,2:Speed,3:Randomness,4:LFO type:1,5:Stereo,6:Depth,7:Feedback,8:Delay:100,9:L/R cross,10:Phase",
            "0:Volume,1:Pan,2:L/R cross,3:Drive,4:Level,5:Type:13,6:Negate:1,7:Low-pass,8:High-pass,9:Stereo:1,10:Pre-filter:1",
            "0:Gain,10:Band1 type:9,11:Band1 freq,12:Band1 gain,13:Band1 Q,15:Band2 type:9,16:Band2 freq,17:Band2 gain,18:Band2 Q,20:Band3 type:9,21:Band3 freq,22:Band3 gain,23:Band3 Q",
            "0:Volume,1:Pan,2:Speed,3:Randomness,4:LFO type:1,5:Stereo,6:Depth,7:Amp sense,8:Sense inv.:1,9:Smooth",
            "0:Volume,1:Pan,2:Compress,3:Select,4:Efficiency,5:Level",
            "0:Volume,1:Threshold,2:Ratio,3:Attack,4:Release,5:Makeup",
            "0:Volume,1:Width",
            "0:Volume,1:Input,2:Output,3:Depth,4:Time",
            "0:Volume,1:Pan,2:Resonance,3:Drive,4:Level,5:Detune,6:Negate:1,7:Low-pass,8:High-pass,9:Unison:3,10:Strings:76,11:Base note" };
        return juce::StringArray::fromTokens (list[juce::jlimit (0, 13, t)], ",", "");
    }

    void defaults (int s)   // the values the engine has right after choosing a type or preset
    {
        const int t = type[s];
        for (int p = 0; p < 64; ++p) val[s][p] = 64;
        if (t == 7) { val[s][0] = 64; for (int b = 0; b < 8; ++b) val[s][10 + 5 * b] = val[s][14 + 5 * b] = 0; return; }
        const auto rows = presetsOf (t);
        if (rows.isEmpty()) return;
        const auto v = juce::StringArray::fromTokens (rows[juce::jlimit (0, rows.size() - 1, preset[s])], ",", "");
        for (int p = 0; p < v.size(); ++p) val[s][p] = v[p].getIntValue();
        if (t == 1 || t == 2 || t == 5) val[s][0] /= 2;   // the engine halves these here
    }

    void send (const char* leaf, int value)
    {
        if (engine) engine->setParam ((root (cur) + leaf).toRawUTF8(), value);
    }

    void forgetStored (bool presetToo)
    {
        if (presetToo) send ("preset", forget);
        for (int p = 0; p < 64; ++p) send (("parameter" + juce::String (p)).toRawUTF8(), forget);
    }

    void show()
    {
        static const char* shortName[14] = { "-", "Reverb", "Echo", "Chorus", "Phaser", "Alienwah", "Distort", "EQ", "DynFilter", "Satana", "Comp", "Widener", "MultiComp", "Sympath" };
        for (int s = 0; s < slots; ++s)
        {
            slotButton[s].setButtonText (juce::String (s + 1) + "  " + shortName[juce::jlimit (0, 13, type[s])]);
            slotButton[s].setColour (juce::TextButton::buttonColourId, juce::Colour (s == cur ? 0xff1fa86f : 0xff1c3a70));
        }
        typeBox.setSelectedId (type[cur] + 1, juce::dontSendNotification);
        presetBox.clear (juce::dontSendNotification);
        const auto rows = presetsOf (type[cur]);
        for (int i = 0; i < rows.size(); ++i) presetBox.addItem (presetName (type[cur], i), i + 1);
        presetBox.setSelectedId (preset[cur] + 1, juce::dontSendNotification);
        presetBox.setVisible (! rows.isEmpty());
        const int b = 10 + 5 * juce::jmax (0, bandBox.getSelectedId() - 1);
        bandBox.setVisible (type[cur] == 7);
        auto list = knobsOf (type[cur]);
        if (type[cur] == 7)
            list = juce::StringArray::fromTokens ("0:Gain," + juce::String (b) + ":Type:9," + juce::String (b + 1) + ":Freq,"
                                                  + juce::String (b + 2) + ":Band gain," + juce::String (b + 3) + ":Q,"
                                                  + juce::String (b + 4) + ":Stages:4", ",", "");
        for (int k = 0; k < maxPar; ++k)
        {
            const bool used = k < list.size();
            knob[k].setVisible (used);
            name[k].setVisible (used);
            if (! used) continue;
            const auto f = juce::StringArray::fromTokens (list[k], ":", "");
            index[k] = f[0].getIntValue();
            name[k].setText (f[1], juce::dontSendNotification);
            knob[k].setRange (0.0, f.size() > 2 ? f[2].getIntValue() : 127, 1.0);
            knob[k].setValue (val[cur][index[k]], juce::dontSendNotification);
        }
    }

    std::unique_ptr<ZynEngine>& engine;
    int cur = 0, type[slots] = {}, preset[slots] = {}, val[slots][64] = {}, index[maxPar] = {};
    juce::TextButton filterButton { "FILTER >" };
    FilterPage filterPage { engine };
    juce::TextButton slotButton[slots];
    juce::ComboBox typeBox, presetBox, bandBox;
    juce::Slider knob[maxPar];
    juce::Label name[maxPar];
};
