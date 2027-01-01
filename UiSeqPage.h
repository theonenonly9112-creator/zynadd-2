#pragma once

// Arp and sequencer settings live only in the plugin, not inside the engine's .xmz.
static bool isSeqArp (const juce::String& path) { return path.startsWith ("Parp_") || path.startsWith ("Pseq_"); }

// Arpeggiator (ZynArp) and 32-step Sequencer (ZynSeq) editor - pure JUCE, host-tempo synced.
// Sequencer layout follows the FLTK SeqPanel.h: drawn note / octave / gate lanes + side panel.
class SeqArpPage : public juce::Component
{
    static constexpr int maxSteps = 32, sideW = 250, footerH = 18;

public:
    SeqArpPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int i = 0; i < maxSteps; ++i) gate[i] = (i % 2 == 0) ? 100 : 80;

        toggle (arpOn, "Arp On", "Parp_enabled");
        combo (arpMode, { "Up", "Down", "PingPong" }, 1, "Parp_mode");
        combo (arpRate, { "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64" }, 7, "Parp_rate");
        counter (arpOct, 1, 4, 1, [this] { send ("Parp_octaves", (int) arpOct.getValue()); });

        toggle (seqOn, "Sequencer On", "Pseq_enabled");
        combo (seqSync, { "Tempo", "Free Hz" }, 1, "Pseq_sync");
        combo (seqRate, { "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64" }, 7, "Pseq_rate");
        combo (seqRetrig, { "Off", "Note On", "Loop" }, 2, "Pseq_retrigger");
        combo (seqScale, { "Default (Piano)", "C Major", "C Minor", "C Dorian", "C Arabic", "C Kumoi" }, 1, "Pseq_scale");
        seqScale.onChange = [this] { scaleIdx = seqScale.getSelectedId() - 1; send ("Pseq_scale", scaleIdx); repaint(); };
        counter (seqSteps, 1, 32, 16, [this] { numSteps = (int) seqSteps.getValue(); send ("Pseq_steps", numSteps); repaint(); });
        bar (seqFreq, 1, 200, 40, "Pseq_freq");
        bar (slide, 0, 127, 0, "Pseq_slide");

        button (randSemi, "Random",  [this] { randomSemis(); });
        button (semiL,    "<",       [this] { rotate (semi, "Pseq_semi", 1); });
        button (semiR,    ">",       [this] { rotate (semi, "Pseq_semi", -1); });
        button (semiZero, "Reset 0", [this] { for (int i = 0; i < maxSteps; ++i) setSemi (i, 0); });
        button (octL,     "<",       [this] { rotate (oct, "Pseq_oct", 1); });
        button (octR,     ">",       [this] { rotate (oct, "Pseq_oct", -1); });
        button (octZero,  "Reset 0", [this] { for (int i = 0; i < maxSteps; ++i) setOct (i, 0); });
        button (randGate, "Rand Gate", [this] { for (int i = 0; i < maxSteps; ++i) setGate (i, juce::Random::getSystemRandom().nextInt (5) * 25); });
        button (fullGate, "All 100%",  [this] { for (int i = 0; i < maxSteps; ++i) setGate (i, 100); });
    }

    void setPlayheadStep (int s)
    {
        if (s != playStep) { playStep = s; repaint (grid); }
    }

    void load (const std::map<juce::String, int>& saved)
    {
        auto box = [&saved] (juce::ComboBox& c, const char* key)
        { int v = c.getSelectedId() - 1; fetch (saved, key, v); c.setSelectedId (v + 1, juce::dontSendNotification); };
        auto num = [&saved] (juce::Slider& s, const char* key)
        { int v = (int) s.getValue(); fetch (saved, key, v); s.setValue (v, juce::dontSendNotification); };
        auto tick = [&saved] (juce::ToggleButton& t, const char* key)
        { int v = t.getToggleState() ? 1 : 0; fetch (saved, key, v); t.setToggleState (v != 0, juce::dontSendNotification); };

        tick (arpOn, "Parp_enabled");  box (arpMode, "Parp_mode");  box (arpRate, "Parp_rate");  num (arpOct, "Parp_octaves");
        tick (seqOn, "Pseq_enabled");  box (seqSync, "Pseq_sync");  box (seqRate, "Pseq_rate");  box (seqRetrig, "Pseq_retrigger");
        box (seqScale, "Pseq_scale");  num (seqSteps, "Pseq_steps"); num (seqFreq, "Pseq_freq"); num (slide, "Pseq_slide");
        scaleIdx = seqScale.getSelectedId() - 1;
        numSteps = (int) seqSteps.getValue();
        for (int i = 0; i < maxSteps; ++i)
        {
            fetch (saved, "Pseq_semi" + juce::String (i), semi[i]);
            fetch (saved, "Pseq_oct"  + juce::String (i), oct[i]);
            fetch (saved, "Pseq_gate" + juce::String (i), gate[i]);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setColour (juce::Colours::white);
        g.setFont (12.0f);
        g.drawText ("Octaves", 292, 4, 56, 24, juce::Justification::left);

        g.setColour (juce::Colour (0xff0a141c));
        g.fillRect (grid);
        for (int s = 0; s < maxSteps; ++s) paintStep (g, s);

        const int x = getWidth() - sideW - 6;
        g.setColour (juce::Colour (0xff00d778));
        g.setFont (12.0f);
        g.drawText ("GLOBAL SETUP",    x,  34, sideW, 16, juce::Justification::left);
        g.drawText ("SEMITONE",        x, 130, sideW, 16, juce::Justification::left);
        g.drawText ("OCTAVE",          x, 200, sideW, 16, juce::Justification::left);
        g.drawText ("GATE / DYNAMICS", x, 244, sideW, 16, juce::Justification::left);
        g.setColour (juce::Colours::white);
        g.drawText ("Rate",   x,       78, 44, 22, juce::Justification::left);
        g.drawText ("Steps",  x + 136, 78, 40, 22, juce::Justification::left);
        g.drawText ("Retrig", x,      104, 44, 22, juce::Justification::left);
        g.drawText ("Hz",     x + 136,104, 26, 22, juce::Justification::left);
        g.drawText ("Scale",  x,      148, 44, 22, juce::Justification::left);
        g.drawText ("Slide",  x,      312, 60, 16, juce::Justification::left);
    }

    void resized() override
    {
        grid = { 6, 34, juce::jmax (320, getWidth() - sideW - 18), juce::jmax (200, getHeight() - 40) };

        arpOn.setBounds (6, 4, 90, 24);
        arpMode.setBounds (100, 4, 100, 24);
        arpRate.setBounds (206, 4, 72, 24);
        arpOct.setBounds (350, 4, 100, 24);

        const int x = getWidth() - sideW - 6;
        seqOn.setBounds (x, 52, 120, 22);          seqSync.setBounds (x + 124, 52, sideW - 124, 22);
        seqRate.setBounds (x + 46, 78, 84, 22);    seqSteps.setBounds (x + 176, 78, sideW - 176, 22);
        seqRetrig.setBounds (x + 46, 104, 84, 22); seqFreq.setBounds (x + 162, 104, sideW - 162, 22);
        seqScale.setBounds (x + 46, 148, sideW - 46, 22);
        randSemi.setBounds (x, 174, 82, 22);       semiL.setBounds (x + 86, 174, 34, 22);
        semiR.setBounds (x + 124, 174, 34, 22);    semiZero.setBounds (x + 162, 174, sideW - 162, 22);
        octL.setBounds (x, 218, 52, 22);           octR.setBounds (x + 56, 218, 52, 22);
        octZero.setBounds (x + 112, 218, sideW - 112, 22);
        randGate.setBounds (x, 262, 122, 22);      fullGate.setBounds (x + 126, 262, sideW - 126, 22);
        slide.setBounds (x, 290, sideW, 20);
    }

    // Draw with the mouse: drag across the note or gate lane; click the octave lane (right-click = down).
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragZone = -1;
        if (! grid.contains (e.x, e.y) || e.y >= gateBottom()) return;
        dragZone = e.y < octTop() ? 0 : (e.y < gateTop() ? 1 : 2);
        lastX = e.x;
        lastY = e.y;
        const int s = stepAt (e.x);
        if (dragZone == 1)
        {
            int next = oct[s] + (e.mods.isRightButtonDown() ? -1 : 1);
            setOct (s, next > 2 ? -2 : (next < -2 ? 2 : next));
        }
        else edit (s, e.y);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragZone != 0 && dragZone != 2) return;
        const int from = stepAt (lastX), to = stepAt (e.x);
        const int dir = to >= from ? 1 : -1, span = (to - from) * dir;
        for (int i = 0; i <= span; ++i)   // fill steps skipped by a fast drag
            edit (from + i * dir, span > 0 ? lastY + (e.y - lastY) * i / span : e.y);
        lastX = e.x;
        lastY = e.y;
    }

private:
    int octTop() const     { return grid.getY() + (grid.getHeight() - footerH) * 55 / 100; }
    int gateTop() const    { return octTop() + (grid.getHeight() - footerH) * 14 / 100; }
    int gateBottom() const { return grid.getBottom() - footerH; }
    int stepX (int s) const { return grid.getX() + s * grid.getWidth() / maxSteps; }
    int stepAt (int x) const { return juce::jlimit (0, maxSteps - 1, (x - grid.getX()) * maxSteps / juce::jmax (1, grid.getWidth())); }

    void edit (int s, int y)
    {
        if (dragZone == 0)
        {
            const int h = juce::jmax (1, octTop() - grid.getY());
            const int row = juce::jlimit (0, 24, (y - grid.getY()) * 25 / h);
            setSemi (s, 12 - row);
        }
        else
        {
            const int h = juce::jmax (1, gateBottom() - gateTop());
            setGate (s, juce::jlimit (0, 100, (gateBottom() - y) * 100 / h));
        }
    }

    void paintStep (juce::Graphics& g, int s)
    {
        const int x = stepX (s), w = stepX (s + 1) - x - 1;
        const int top = grid.getY(), semiH = octTop() - top;
        const bool on = s < numSteps, playing = s == playStep;

        g.setColour (juce::Colour (playing ? 0xff18545c : (on ? 0xff10343e : 0xff0c1822)));
        g.fillRect (x, top, w, gateBottom() - top);

        static const int masks[6] = { 0, 0x0AB5, 0x05AD, 0x06AD, 0x09B3, 0x028D };
        for (int row = 0; row < 25; ++row)   // +12 at the top, -12 at the bottom
        {
            const int pc = (24 - row) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const bool inScale = ((masks[juce::jlimit (0, 5, scaleIdx)] >> pc) & 1) != 0;
            if (! inScale && ! black) continue;
            const int y0 = top + row * semiH / 25, y1 = top + (row + 1) * semiH / 25;
            g.setColour (juce::Colour (inScale ? (on ? 0xff1a6c76 : 0xff123842) : (on ? 0xff0a202c : 0xff08121c)));
            g.fillRect (x, y0, w, y1 - y0);
        }

        g.setColour (juce::Colour (0xff2c606c));
        g.fillRect (x, top + 12 * semiH / 25, w, 1);
        g.fillRect (x, octTop(), w, 1);
        g.fillRect (x, gateTop(), w, 1);

        const int noteH = juce::jmax (12, semiH / 25);
        const int noteY = top + (12 - semi[s]) * semiH / 25;
        g.setColour (juce::Colour (on ? 0xff00b9a5 : 0xff183c44));
        g.fillRect (x + 1, noteY, w - 2, noteH);
        g.setColour (on ? juce::Colours::white : juce::Colours::grey);
        g.setFont (10.0f);
        g.drawText (juce::String (semi[s]), x, noteY, w, noteH, juce::Justification::centred);
        g.drawText (juce::String (oct[s]), x, octTop(), w, gateTop() - octTop(), juce::Justification::centred);

        const int barH = gate[s] * juce::jmax (0, gateBottom() - gateTop() - 14) / 100;
        g.setColour (juce::Colour (on ? 0xff00d773 : 0xff144b37));
        g.fillRect (x + 2, gateBottom() - barH, w - 4, barH);
        g.setColour (on ? juce::Colours::white : juce::Colours::grey);
        g.drawText (juce::String (gate[s]), x, gateTop() + 1, w, 12, juce::Justification::centred);
        g.setColour (playing ? juce::Colour (0xff00ff8c) : (on ? juce::Colours::white : juce::Colours::grey));
        g.drawText (juce::String (s + 1), x, gateBottom(), w, footerH, juce::Justification::centred);
    }

    void store (int* lane, const char* key, int s, int v)
    {
        lane[s] = v;
        send ((key + juce::String (s)).toRawUTF8(), v);
        repaint (grid);
    }
    void setSemi (int s, int v) { if (semi[s] != v) store (semi, "Pseq_semi", s, juce::jlimit (-12, 12, v)); }
    void setOct  (int s, int v) { if (oct[s]  != v) store (oct,  "Pseq_oct",  s, juce::jlimit (-2, 2, v)); }
    void setGate (int s, int v) { if (gate[s] != v) store (gate, "Pseq_gate", s, juce::jlimit (0, 100, v)); }

    void rotate (int* lane, const char* key, int from)   // from = 1: move left, -1: move right
    {
        int old[maxSteps];
        for (int i = 0; i < maxSteps; ++i) old[i] = lane[i];
        for (int i = 0; i < numSteps; ++i) store (lane, key, i, old[(i + from + numSteps) % numSteps]);
    }

    void randomSemis()
    {
        static const int notes[5][7] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 },
                                         { 0, 1, 4, 5, 7, 8, 11 }, { 0, 2, 3, 7, 9, 0, 2 } };
        auto& rng = juce::Random::getSystemRandom();
        const int row = (scaleIdx >= 1 && scaleIdx <= 4) ? scaleIdx - 1 : 4;
        for (int i = 0; i < maxSteps; ++i)
            setSemi (i, juce::jlimit (-12, 12, notes[row][rng.nextInt (row == 4 ? 5 : 7)] + (rng.nextInt (2) - rng.nextInt (2)) * 12));
    }

    void button (juce::TextButton& b, const char* text, std::function<void()> action)
    {
        b.setButtonText (text);
        b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff12995f));
        b.setWantsKeyboardFocus (false);
        b.onClick = action;
        addAndMakeVisible (b);
    }
    void toggle (juce::ToggleButton& t, const char* text, const char* key)
    {
        t.setButtonText (text);
        t.setWantsKeyboardFocus (false);
        t.onClick = [this, &t, key] { send (key, t.getToggleState() ? 1 : 0); };
        addAndMakeVisible (t);
    }
    void combo (juce::ComboBox& c, const juce::StringArray& items, int selected, const char* key)
    {
        c.addItemList (items, 1);
        c.setSelectedId (selected, juce::dontSendNotification);
        c.setWantsKeyboardFocus (false);
        c.onChange = [this, &c, key] { send (key, c.getSelectedId() - 1); };
        addAndMakeVisible (c);
    }
    void counter (juce::Slider& s, int lo, int hi, int value, std::function<void()> action)
    {
        s.setSliderStyle (juce::Slider::IncDecButtons);
        s.setTextBoxStyle (juce::Slider::TextBoxLeft, true, 28, 22);
        s.setRange (lo, hi, 1);
        s.setValue (value, juce::dontSendNotification);
        s.setWantsKeyboardFocus (false);
        s.onValueChange = action;
        addAndMakeVisible (s);
    }
    void bar (juce::Slider& s, int lo, int hi, int value, const char* key)
    {
        s.setSliderStyle (juce::Slider::LinearBar);
        s.setRange (lo, hi, 1);
        s.setValue (value, juce::dontSendNotification);
        s.setWantsKeyboardFocus (false);
        s.onValueChange = [this, &s, key] { send (key, (int) s.getValue()); };
        addAndMakeVisible (s);
    }
    void send (const char* path, int val) { if (engine) engine->setParam (path, val); }

    std::unique_ptr<ZynEngine>& engine;
    juce::Rectangle<int> grid;
    int numSteps = 16, scaleIdx = 0, playStep = -1, dragZone = -1, lastX = 0, lastY = 0;
    int semi[maxSteps] = {}, oct[maxSteps] = {}, gate[maxSteps] = {};
    juce::TextButton randSemi, semiL, semiR, semiZero, octL, octR, octZero, randGate, fullGate;
    juce::ToggleButton arpOn, seqOn;
    juce::ComboBox arpMode, arpRate, seqSync, seqRate, seqRetrig, seqScale;
    juce::Slider arpOct, seqSteps, seqFreq, slide;
};
