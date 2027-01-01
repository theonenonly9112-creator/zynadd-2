#pragma once

// Oscillator picture and shaping, for a voice or its modulator.
class ShapePage : public juce::Component, private juce::Timer
{
    struct P { const char* name; const char* path; const char* items; int def, lo, hi; };
    static constexpr int num = 14;
    static const P* list()
    {
        static const P p[num] = {
            {"Wave shaper","Pwaveshapingfunction","Off,Arctangent,Asymmetric,Pow,Sine,Quantize,Zigzag,Limiter,Upper limit,Lower limit,Inverse limit,Clip,Asym 2,Pow 2,Sigmoid",0,0,0},
            {"Osc filter","Pfiltertype","Off,Low-pass,High-pass A,High-pass B,Band-pass,Band-stop,Low-pass 2,High-pass 2,Band-pass 2,Band-stop 2,Cos,Sin,Low shelf,S",0,0,0},
            {"Base mod.","Pmodulation","Off,Rev,Sine,Power",0,0,0},
            {"Spectrum adj.","Psatype","Off,Power,Threshold",0,0,0},
            {"Shape amt","Pwaveshaping",nullptr,64,0,127}, {"Filter 1","Pfilterpar1",nullptr,64,0,127}, {"Filter 2","Pfilterpar2",nullptr,64,0,127},
            {"Mod 1","Pmodulationpar1",nullptr,64,0,127}, {"Mod 2","Pmodulationpar2",nullptr,64,0,127}, {"Mod 3","Pmodulationpar3",nullptr,32,0,127},
            {"Spec. amt","Psapar",nullptr,64,0,127}, {"Harm.shift","Pharmonicshift",nullptr,0,-64,64},
            {"Phase rnd","Prand",nullptr,64,0,127}, {"Amp rnd","Pamprandpower",nullptr,64,0,127} };
        return p;
    }

public:
    std::function<bool (int, float*)> source;

    std::function<void()> goBack;
    void choose (int v, int p)
    {
        voice.setSelectedId (v, juce::dontSendNotification);
        part.setSelectedId (p, juce::dontSendNotification);
        have = false;
        show();
    }

    ShapePage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int v = 0; v < 8; ++v) voice.addItem ("Voice " + juce::String (v + 1), v + 1);
        part.addItemList ({ "Voice wave", "Modulator wave" }, 1);
        for (auto* c : { &voice, &part })
        {
            c->setSelectedId (1, juce::dontSendNotification);
            c->setWantsKeyboardFocus (false);
            c->onChange = [this] { show(); };
            addAndMakeVisible (c);
        }
        for (int i = 0; i < num; ++i)
        {
            const P& p = list()[i];
            for (int s = 0; s < 16; ++s) val[s][i] = p.def;
            name[i].setText (p.name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            name[i].setFont (juce::Font (12.0f));
            addAndMakeVisible (name[i]);
            if (p.items != nullptr)
            {
                menu[i].addItemList (juce::StringArray::fromTokens (p.items, ",", ""), 1);
                menu[i].setWantsKeyboardFocus (false);
                menu[i].onChange = [this, i] { val[slot()][i] = menu[i].getSelectedId() - 1; send (i); };
                addAndMakeVisible (menu[i]);
            }
            else
            {
                auto& s = knob[i];
                s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 44, 14);
                s.setRange (p.lo, p.hi, 1.0);
                s.setDoubleClickReturnValue (true, p.def);
                s.setWantsKeyboardFocus (false);
                s.setMouseClickGrabsKeyboardFocus (false);
                s.onValueChange = [this, i] { val[slot()][i] = (int) knob[i].getValue(); send (i); };
                addAndMakeVisible (s);
            }
        }
        back.setWantsKeyboardFocus (false);
        back.onClick = [this] { if (goBack) goBack(); };
        addAndMakeVisible (back);
        show();
        startTimerHz (5);
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int s = 0; s < 16; ++s)
            for (int i = 0; i < num; ++i) fetch (saved, root (s) + list()[i].path, val[s][i]);
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        const juce::Rectangle<float> box (12.0f, 40.0f, getWidth() - 24.0f, 150.0f);
        g.setColour (juce::Colour (0xff070d28));
        g.fillRect (box);
        g.setColour (juce::Colour (0xff2a3c70));
        g.drawHorizontalLine ((int) box.getCentreY(), box.getX(), box.getRight());
        if (! have) return;
        float peak = 0.001f;
        for (float x : pic) peak = juce::jmax (peak, std::abs (x));
        juce::Path p;
        for (int i = 0; i < 256; ++i)
        {
            const float x = box.getX() + box.getWidth() * i / 255.0f;
            const float y = box.getCentreY() - pic[i] / peak * box.getHeight() * 0.45f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xff1fd18a));
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    void resized() override
    {
        voice.setBounds (12, 8, 130, 24);
        part.setBounds (156, 8, 170, 24);
        back.setBounds (842, 8, 126, 24);
        for (int i = 0; i < 4; ++i)
        {
            name[i].setBounds (12 + i * 240, 196, 220, 18);
            menu[i].setBounds (12 + i * 240, 214, 220, 24);
        }
        for (int i = 4; i < num; ++i)
        {
            const int x = 8 + (i - 4) * 97;
            name[i].setBounds (x, 252, 92, 16);
            knob[i].setBounds (x + 8, 270, 76, 90);
        }
    }

private:
    int slot() const { return juce::jmax (0, voice.getSelectedId() - 1) + (part.getSelectedId() == 2 ? 8 : 0); }
    static juce::String root (int s)
    {
        return "/part0/kit0/adpars/VoicePar" + juce::String (s % 8) + (s < 8 ? "/OscilSmp/" : "/FMSmp/");
    }
    void send (int i)
    {
        if (! engine) return;
        engine->setParam ((root (slot()) + list()[i].path).toRawUTF8(), val[slot()][i]);
        engine->setParam ((root (slot()) + "prepare").toRawUTF8(), 0);
    }
    void timerCallback() override
    {
        if (! isShowing() || ! source) return;
        float fresh[256];
        const bool ok = source (slot(), fresh);
        if (ok) std::copy (fresh, fresh + 256, pic);
        have = ok;
        repaint();
    }
    void show()
    {
        for (int i = 0; i < num; ++i)
            if (list()[i].items != nullptr) menu[i].setSelectedId (val[slot()][i] + 1, juce::dontSendNotification);
            else                            knob[i].setValue (val[slot()][i], juce::dontSendNotification);
        repaint();
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[16][num] = {};
    float pic[256] = {};
    bool have = false;
    juce::ComboBox voice, part, menu[num];
    juce::TextButton back { "< OSCIL" };
    juce::Slider knob[num];
    juce::Label name[num];
};

// Resonance editor, following the original window: left drag draws, right drag erases.
class ResonPage : public juce::Component
{
    static constexpr int num = 256, numK = 3, numB = 7;

public:
    ResonPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int t = 0; t < 2; ++t)
        {
            for (int i = 0; i < num; ++i) point[t][i] = 64;
            val[t][0] = 20;  val[t][1] = val[t][2] = 64;
            on[t][0] = on[t][1] = false;
        }
        box.addItemList ({ "ADsynth resonance", "PADsynth resonance" }, 1);
        box.setSelectedId (1, juce::dontSendNotification);
        box.onChange = [this] { show(); };
        box.setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
        static const char* label[numK] = { "Max. dB", "C.f.", "Octaves" };
        for (int i = 0; i < numK; ++i)
        {
            auto& s = slider[i];
            s.setRange (i == 0 ? 1 : 0, i == 0 ? 90 : 127, 1.0);
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, true, 36, 20);
            s.setWantsKeyboardFocus (false);
            s.onValueChange = [this, i] { val[cur()][i] = (int) slider[i].getValue(); send (leaf (i), val[cur()][i]); repaint(); };
            name[i].setText (label[i], juce::dontSendNotification);
            addAndMakeVisible (s);
            addAndMakeVisible (name[i]);
        }
        sw[0].setButtonText ("Enable");
        sw[1].setButtonText ("P.1st (keep fundamental)");
        for (int i = 0; i < 2; ++i)
        {
            sw[i].setWantsKeyboardFocus (false);
            sw[i].onClick = [this, i] { on[cur()][i] = sw[i].getToggleState(); send (i == 0 ? "Penabled" : "Pprotectthefundamental", on[cur()][i] ? 1 : 0); repaint(); };
            addAndMakeVisible (sw[i]);
        }
        static const char* bt[numB] = { "Zero", "Smooth", "Interp. curve", "Interp. line", "RND1", "RND2", "RND3" };
        for (int i = 0; i < numB; ++i)
        {
            button[i].setButtonText (bt[i]);
            button[i].setWantsKeyboardFocus (false);
            button[i].onClick = [this, i] { action (i); };
            addAndMakeVisible (button[i]);
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int t = 0; t < 2; ++t)
        {
            const juce::String r (root (t));
            fetch (saved, r + "Penabled", on[t][0]);
            fetch (saved, r + "Pprotectthefundamental", on[t][1]);
            for (int i = 0; i < numK; ++i) fetch (saved, r + leaf (i), val[t][i]);
            for (int i = 0; i < num; ++i)  fetch (saved, r + "Prespoints" + juce::String (i), point[t][i]);
        }
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        const auto a = graph().toFloat();
        g.setColour (juce::Colours::black);
        g.fillRect (a);
        const float centre = 10000.0f * std::pow (10.0f, -(1.0f - val[cur()][1] / 127.0f) * 2.0f);
        const float octaves = 0.25f + 10.0f * val[cur()][2] / 127.0f;
        const float low = centre / std::sqrt (std::pow (2.0f, octaves));
        g.setFont (11.0f);
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            const float pos = std::log (hz / low) / std::log (2.0f) / octaves;
            if (pos < 0.0f || pos > 1.0f) continue;
            const float x = a.getX() + a.getWidth() * pos;
            g.setColour (juce::Colour (0xff303848));
            g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
            g.setColour (juce::Colours::grey);
            g.drawText (hz < 1000.0f ? juce::String ((int) hz) : juce::String ((int) hz / 1000) + "k",
                        (int) x + 2, (int) a.getBottom() - 13, 34, 12, juce::Justification::left);
        }
        for (int i = 1; i < 8; ++i)
        {
            g.setColour (juce::Colour (i == 4 ? 0xff607090 : 0xff242c3c));
            g.drawHorizontalLine ((int) (a.getY() + a.getHeight() * i / 8.0f), a.getX(), a.getRight());
        }
        juce::Path p;
        for (int i = 0; i < num; ++i)
        {
            const float x = a.getX() + a.getWidth() * i / (num - 1);
            const float y = a.getBottom() - a.getHeight() * point[cur()][i] / 127.0f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (on[cur()][0] ? juce::Colours::red : juce::Colours::grey);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    void mouseDown (const juce::MouseEvent& e) override { last = -1; draw (e); }
    void mouseDrag (const juce::MouseEvent& e) override { draw (e); }

    void resized() override
    {
        box.setBounds (12, 6, 200, 24);
        sw[0].setBounds (224, 6, 90, 24);
        sw[1].setBounds (320, 6, 200, 24);
        for (int i = 0; i < numK; ++i)
        {
            name[i].setBounds (12 + i * 250, 34, 56, 24);
            slider[i].setBounds (68 + i * 250, 34, 186, 24);
        }
        for (int i = 0; i < numB; ++i) button[i].setBounds (12 + i * 110, getHeight() - 30, 102, 24);
    }

private:
    static const char* root (int t) { return t == 0 ? "/part0/kit0/adpars/GlobalPar/Reson/" : "/part0/kit0/padpars/resonance/"; }
    static const char* leaf (int i) { return i == 0 ? "PmaxdB" : i == 1 ? "Pcenterfreq" : "Poctavesfreq"; }
    int cur() const { return box.getSelectedId() == 2 ? 1 : 0; }
    juce::Rectangle<int> graph() const { return { 12, 62, 956, getHeight() - 98 }; }

    void send (const juce::String& what, int value)
    {
        if (engine) engine->setParam ((juce::String (root (cur())) + what).toRawUTF8(), value);
    }
    void set (int i, int v)
    {
        point[cur()][i] = juce::jlimit (0, 127, v);
        send ("Prespoints" + juce::String (i), point[cur()][i]);
    }
    void draw (const juce::MouseEvent& e)
    {
        const auto a = graph();
        if (! a.expanded (6).contains (e.x, e.y)) { last = -1; return; }
        const int i = juce::jlimit (0, num - 1, (e.x - a.getX()) * num / a.getWidth());
        const int v = e.mods.isRightButtonDown() ? 64 : (a.getBottom() - e.y) * 127 / juce::jmax (1, a.getHeight());
        if (last < 0) set (i, v);
        else
        {
            const int steps = std::abs (i - last);
            for (int k = 0; k <= steps; ++k)   // fill the gap a fast drag leaves
                set (last + (i >= last ? k : -k), steps == 0 ? v : lastValue + (v - lastValue) * k / steps);
        }
        last = i;
        lastValue = v;
        repaint();
    }
    void action (int what)   // the same sums as the engine's own buttons
    {
        int p[num];
        std::copy (point[cur()], point[cur()] + num, p);
        auto& rnd = juce::Random::getSystemRandom();
        if (what == 0)
            for (int& x : p) x = 64;
        if (what == 2 || what == 3)
        {
            int x1 = 0, y1 = p[0];
            for (int i = 1; i < num; ++i)
                if (p[i] != 64 || i + 1 == num)
                {
                    const int y2 = p[i];
                    for (int k = 0; k < i - x1; ++k)
                    {
                        float x = (float) k / (i - x1);
                        if (what == 2) x = (1.0f - std::cos (x * juce::MathConstants<float>::pi)) * 0.5f;
                        p[x1 + k] = (int) (y1 * (1.0f - x) + y2 * x);
                    }
                    x1 = i;
                    y1 = y2;
                }
        }
        if (what >= 4)
        {
            const float chance = what == 4 ? 0.1f : what == 5 ? 0.3f : 1.0f;
            int r = rnd.nextInt (127);
            for (int& x : p)
            {
                x = r;
                if (rnd.nextFloat() < chance) r = rnd.nextInt (127);
            }
        }
        if (what == 1 || what >= 4)
        {
            float old = (float) p[0];
            for (int i = 0; i < num; ++i) { old = old * 0.4f + p[i] * 0.6f; p[i] = (int) old; }
            old = (float) p[num - 1];
            for (int i = num - 1; i > 0; --i) { old = old * 0.4f + p[i] * 0.6f; p[i] = juce::jmin (127, (int) old + 1); }
        }
        for (int i = 0; i < num; ++i) set (i, p[i]);
        repaint();
    }
    void show()
    {
        for (int i = 0; i < numK; ++i) slider[i].setValue (val[cur()][i], juce::dontSendNotification);
        for (int i = 0; i < 2; ++i) sw[i].setToggleState (on[cur()][i], juce::dontSendNotification);
        repaint();
    }

    std::unique_ptr<ZynEngine>& engine;
    int val[2][numK] = {}, point[2][num] = {}, last = -1, lastValue = 64;
    bool on[2][2] = {};
    juce::ComboBox box;
    juce::Slider slider[numK];
    juce::Label name[numK];
    juce::ToggleButton sw[2];
    juce::TextButton button[numB];
};

// Kit editor: up to 16 layers. A leading "!" means "use this address exactly".
class KitPage : public juce::Component
{
    static constexpr int rows = 16, sw = 5, keys = 2;

public:
    std::function<void (int)> edit;

    KitPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        static const char* label[sw] = { "On", "Mute", "ADD", "SUB", "PAD" };
        static const char* path[sw] = { "Penabled", "Pmuted", "Padenabled", "Psubenabled", "Ppadenabled" };
        mode.addItemList ({ "Kit mode off", "Multi (layers)", "Single (first match)" }, 1);
        mode.setSelectedId (1, juce::dontSendNotification);
        mode.onChange = [this] { if (engine) engine->setParam ("!/part0/Pkitmode", mode.getSelectedId() - 1); };
        addAndMakeVisible (mode);
        for (int r = 0; r < rows; ++r)
        {
            for (int i = 0; i < sw; ++i)
            {
                auto& b = button[r][i];
                b.setButtonText (label[i]);
                b.setToggleState (r == 0 && (i == 0 || i == 2), juce::dontSendNotification);
                const char* leaf = path[i];
                b.onClick = [this, r, i, leaf] { send (r, leaf, button[r][i].getToggleState() ? 1 : 0); };
                b.setEnabled (! (r == 0 && i == 0));
                addAndMakeVisible (b);
            }
            for (int k = 0; k < keys; ++k)
            {
                auto& s = key[r][k];
                s.setSliderStyle (juce::Slider::LinearBar);
                s.setRange (0.0, 127.0, 1.0);
                s.setValue (k == 0 ? 0 : 127, juce::dontSendNotification);
                s.onValueChange = [this, r, k] { send (r, k == 0 ? "Pminkey" : "Pmaxkey", (int) key[r][k].getValue()); };
                addAndMakeVisible (s);
            }
            go[r].setButtonText ("Edit layer " + juce::String (r + 1));
            go[r].onClick = [this, r] { if (edit) edit (r); };
            addAndMakeVisible (go[r]);
        }
    }

    void load (const std::map<juce::String, int>& saved)
    {
        static const char* path[sw] = { "Penabled", "Pmuted", "Padenabled", "Psubenabled", "Ppadenabled" };
        int m = mode.getSelectedId() - 1;
        fetch (saved, "/part0/Pkitmode", m);
        mode.setSelectedId (m + 1, juce::dontSendNotification);
        for (int r = 0; r < rows; ++r)
        {
            const auto root = "/part0/kit" + juce::String (r) + "/";
            for (int i = 0; i < sw; ++i)
            {
                bool on = button[r][i].getToggleState();
                fetch (saved, root + path[i], on);
                button[r][i].setToggleState (on, juce::dontSendNotification);
            }
            for (int k = 0; k < keys; ++k)
            {
                int v = (int) key[r][k].getValue();
                fetch (saved, root + (k == 0 ? "Pminkey" : "Pmaxkey"), v);
                key[r][k].setValue (v, juce::dontSendNotification);
            }
        }
    }

    void setCurrent (int r)
    {
        for (int i = 0; i < rows; ++i)
            go[i].setColour (juce::TextButton::buttonColourId, juce::Colour (i == r ? 0xff1fa86f : 0xff1c3a70));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (12.0f);
        g.drawText ("Choose Multi, tick On and ADD for a layer, then press its Edit button. Key range: lowest, highest.",
                    230, 4, 700, 22, juce::Justification::left);
    }

    void resized() override
    {
        mode.setBounds (12, 4, 200, 22);
        const int h = juce::jmax (16, (getHeight() - 32) / rows);
        for (int r = 0; r < rows; ++r)
        {
            const int y = 30 + r * h;
            go[r].setBounds (12, y, 130, h - 2);
            for (int i = 0; i < sw; ++i) button[r][i].setBounds (160 + i * 80, y, 76, h);
            for (int k = 0; k < keys; ++k) key[r][k].setBounds (580 + k * 190, y + 1, 180, h - 2);
        }
    }

private:
    void send (int r, const char* leaf, int value)
    {
        if (engine) engine->setParam (("!/part0/kit" + juce::String (r) + "/" + leaf).toRawUTF8(), value);
    }

    std::unique_ptr<ZynEngine>& engine;
    juce::ComboBox mode;
    juce::ToggleButton button[rows][sw];
    juce::Slider key[rows][keys];
    juce::TextButton go[rows];
};

// MIDI controller response, playing mode and microtonal basics.
class CtrlPage : public juce::Component
{
    struct C { const char* name; const char* path; int def, lo, hi; };
    static constexpr int num = 20;
    static const C* list()
    {
        static const C c[num] = {
            {"Bend range","/part0/ctl/pitchwheel.bendrange",200,-6400,6400}, {"Mod depth","/part0/ctl/modwheel.depth",80,0,127},
            {"Cutoff dep.","/part0/ctl/filtercutoff.depth",64,0,127}, {"Reso dep.","/part0/ctl/filterq.depth",64,0,127},
            {"BW depth","/part0/ctl/bandwidth.depth",64,0,127}, {"Pan depth","/part0/ctl/panning.depth",64,0,64},
            {"Porta time","/part0/ctl/portamento.time",64,0,127}, {"Porta stretch","/part0/ctl/portamento.updowntimestretch",64,0,127},
            {"A note","/microtonal/PAnote",69,0,127}, {"Scale shift","/microtonal/Pscaleshift",64,0,127},
            {"Middle note","/microtonal/Pmiddlenote",60,0,127},
            {"Poly","/part0/Ppolymode",1,0,1}, {"Legato","/part0/Plegatomode",0,0,1}, {"Portamento","/part0/ctl/portamento.portamento",0,0,1},
            {"Sustain pedal","/part0/ctl/sustain.receive",1,0,1}, {"Volume CC","/part0/ctl/volume.receive",1,0,1},
            {"Expression","/part0/ctl/expression.receive",1,0,1}, {"Porta CC","/part0/ctl/portamento.receive",1,0,1},
            {"FM amp CC","/part0/ctl/fmamp.receive",1,0,1}, {"Microtonal","/microtonal/Penabled",0,0,1} };
        return c;
    }

public:
    CtrlPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int i = 0; i < num; ++i)
        {
            const C& c = list()[i];
            val[i] = c.def;
            auto& s = slider[i];
            s.setSliderStyle (c.hi == 1 ? juce::Slider::IncDecButtons : juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 56, 16);
            s.setRange (c.lo, c.hi, 1.0);
            s.setValue (c.def, juce::dontSendNotification);
            s.setWantsKeyboardFocus (false);
            s.onValueChange = [this, i] { val[i] = (int) slider[i].getValue(); if (engine) engine->setParam (list()[i].path, val[i]); };
            name[i].setText (c.name, juce::dontSendNotification);
            name[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (s);
            addAndMakeVisible (name[i]);
        }
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (int i = 0; i < num; ++i)
        {
            fetch (saved, list()[i].path, val[i]);
            slider[i].setValue (val[i], juce::dontSendNotification);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.drawText ("Switches: 1 = on, 0 = off. To link a MIDI knob, use FL Studio's own controller linking.", 12, 372, 700, 18, juce::Justification::left);
    }

    void resized() override
    {
        for (int i = 0; i < num; ++i)
        {
            const int x = 12 + (i % 11) * 86, y = 10 + (i < 11 ? 0 : 170);
            name[i].setBounds (x, y, 84, 18);
            slider[i].setBounds (x + 4, y + 20, 76, i < 11 ? 100 : 60);
        }
    }

private:
    std::unique_ptr<ZynEngine>& engine;
    int val[num] = {};
    juce::Slider slider[num];
    juce::Label name[num];
};
// Every envelope of the synth, with its graph.
class EnvPage : public juce::Component
{
    struct E { juce::String title, root; int kind; };   // kind: 0 amplitude, 1 pitch/bandwidth, 2 filter

public:
    EnvPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        const juce::String kit ("/part0/kit0/"), add (kit + "adpars/GlobalPar/");
        const auto put = [this] (juce::String title, juce::String root, int kind) { envs.push_back ({ title, root, kind }); };
        put ("ADD amplitude", add + "AmpEnvelope/", 0);
        put ("ADD frequency", add + "FreqEnvelope/", 1);
        put ("ADD filter", add + "FilterEnvelope/", 2);
        for (int v = 0; v < 8; ++v)
        {
            const auto r = kit + "adpars/VoicePar" + juce::String (v) + "/";
            const auto n = "Voice " + juce::String (v + 1) + " ";
            put (n + "amplitude", r + "AmpEnvelope/", 0);
            put (n + "frequency", r + "FreqEnvelope/", 1);
            put (n + "filter", r + "FilterEnvelope/", 2);
            put (n + "modulator", r + "FMAmpEnvelope/", 0);
        }
        put ("SUB amplitude", kit + "subpars/AmpEnvelope/", 0);
        put ("SUB frequency", kit + "subpars/FreqEnvelope/", 1);
        put ("SUB bandwidth", kit + "subpars/BandWidthEnvelope/", 1);
        put ("SUB filter", kit + "subpars/GlobalFilterEnvelope/", 2);
        put ("PAD amplitude", kit + "padpars/AmpEnvelope/", 0);
        put ("PAD frequency", kit + "padpars/FreqEnvelope/", 1);
        put ("PAD filter", kit + "padpars/FilterEnvelope/", 2);
        for (size_t i = 0; i < envs.size(); ++i)
        {
            box.addItem (envs[i].title, (int) i + 1);
            std::array<int, 6> d;
            if (envs[i].kind == 0)      d = { 0, 40, 127, 25, 0, 0 };
            else if (envs[i].kind == 1) d = { 64, 50, 60, 64, 0, 0 };
            else                        d = { 64, 40, 64, 70, 60, 64 };
            values.push_back (d);
        }
        box.setSelectedId (1, juce::dontSendNotification);
        box.onChange = [this] { show(); };
        box.setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
        for (int k = 0; k < 6; ++k)
        {
            auto& s = knob[k];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 46, 14);
            s.setRange (0.0, 127.0, 1.0);
            s.setWantsKeyboardFocus (false);
            s.onValueChange = [this, k]
            {
                values[(size_t) cur()][(size_t) k] = (int) knob[k].getValue();
                if (engine) engine->setParam ((envs[(size_t) cur()].root + leaf (cur(), k)).toRawUTF8(), (int) knob[k].getValue());
                repaint();
            };
            name[k].setJustificationType (juce::Justification::centred);
            addChildComponent (s);
            addChildComponent (name[k]);
        }
        show();
    }

    void load (const std::map<juce::String, int>& saved)
    {
        for (size_t i = 0; i < envs.size(); ++i)
            for (int k = 0; k < count (envs[i].kind); ++k)
                fetch (saved, envs[i].root + leaf ((int) i, k), values[i][(size_t) k]);
        show();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        const juce::Rectangle<float> a (12.0f, 40.0f, getWidth() - 24.0f, 220.0f);
        g.setColour (juce::Colour (0xff070d28));
        g.fillRect (a);
        const int kind = envs[(size_t) cur()].kind;
        const auto& v = values[(size_t) cur()];
        const float seg = a.getWidth() / 4.0f, top = a.getY() + 10.0f, bot = a.getBottom() - 10.0f, mid = a.getCentreY();
        const auto w = [seg] (int n) { return seg * n / 127.0f; };
        const auto y = [bot, top] (int n) { return bot - (bot - top) * n / 127.0f; };
        juce::Path p;
        float x = a.getX();
        const auto to = [&] (float dx, float py) { x += dx; p.lineTo (x, py); };
        if (kind == 0)
        {
            p.startNewSubPath (x, bot);
            to (w (v[0]), top);
            to (w (v[1]), y (v[2]));
            to (seg, y (v[2]));
            to (w (v[3]), bot);
        }
        else if (kind == 1)
        {
            p.startNewSubPath (x, y (v[0]));
            to (w (v[1]), mid);
            to (seg, mid);
            to (w (v[2]), y (v[3]));
        }
        else
        {
            p.startNewSubPath (x, y (v[0]));
            to (w (v[1]), y (v[2]));
            to (w (v[3]), mid);
            to (seg, mid);
            to (w (v[4]), y (v[5]));
        }
        g.setColour (juce::Colour (0xff2a3c70));
        g.drawHorizontalLine ((int) mid, a.getX(), a.getRight());
        g.setColour (juce::Colour (0xff1fd18a));
        g.strokePath (p, juce::PathStrokeType (2.0f));
        g.setColour (juce::Colours::white);
        g.setFont (12.0f);
        g.drawText ("Shape sketch. A knob you have not touched may differ from the engine's value.", 260, 8, 640, 22, juce::Justification::left);
    }

    void resized() override
    {
        box.setBounds (12, 8, 230, 24);
        for (int k = 0; k < 6; ++k)
        {
            name[k].setBounds (40 + k * 150, 272, 90, 16);
            knob[k].setBounds (40 + k * 150, 290, 90, 90);
        }
    }

private:
    int cur() const { return juce::jlimit (0, (int) envs.size() - 1, box.getSelectedId() - 1); }
    static int count (int kind) { return kind == 2 ? 6 : 4; }
    juce::String leaf (int i, int k) const
    {
        static const char* n[3][6] = { { "PA_dt", "PD_dt", "PS_val", "PR_dt", "", "" },
                                       { "PA_val", "PA_dt", "PR_dt", "PR_val", "", "" },
                                       { "PA_val", "PA_dt", "PD_val", "PD_dt", "PR_dt", "PR_val" } };
        return n[envs[(size_t) i].kind][k];
    }
    void show()
    {
        static const char* n[3][6] = { { "Attack", "Decay", "Sustain", "Release", "", "" },
                                       { "A.Value", "Attack", "Release", "R.Value", "", "" },
                                       { "A.Value", "Attack", "D.Value", "Decay", "Release", "R.Value" } };
        const int kind = envs[(size_t) cur()].kind;
        for (int k = 0; k < 6; ++k)
        {
            const bool used = k < count (kind);
            knob[k].setVisible (used);
            name[k].setVisible (used);
            name[k].setText (n[kind][k], juce::dontSendNotification);
            if (used) knob[k].setValue (values[(size_t) cur()][(size_t) k], juce::dontSendNotification);
        }
        repaint();
    }

    std::unique_ptr<ZynEngine>& engine;
    std::vector<E> envs;
    std::vector<std::array<int, 6>> values;
    juce::ComboBox box;
    juce::Slider knob[6];
    juce::Label name[6];
};
