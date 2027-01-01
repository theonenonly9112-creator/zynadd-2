#pragma once

class MiniKeyboard : public juce::Component
{
public:
    explicit MiniKeyboard (juce::MidiKeyboardState& s) : state (s)
    {
        setWantsKeyboardFocus (true);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff10141c));
        const float ww = whiteWidth();
        const float h  = (float) getHeight();

        for (int i = 0; i < numWhite; ++i)
        {
            const int note = whiteNote (i);
            g.setColour (state.isNoteOn (1, note) ? juce::Colour (0xff1fd18a) : juce::Colours::white);
            g.fillRect (i * ww + 1.0f, 0.0f, ww - 2.0f, h);
        }

        for (int i = 0; i < numWhite; ++i)
        {
            const int pc = whiteNote (i) % 12;
            if (pc == 0 || pc == 2 || pc == 5 || pc == 7 || pc == 9)   // C D F G A have a black key after them
            {
                const int note = whiteNote (i) + 1;
                g.setColour (state.isNoteOn (1, note) ? juce::Colour (0xff1fd18a) : juce::Colours::black);
                g.fillRect ((i + 1) * ww - ww * 0.3f, 0.0f, ww * 0.6f, h * 0.62f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        pressed = noteAt (e.position);
        if (pressed >= 0) state.noteOn (1, pressed, 0.8f);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (pressed >= 0) state.noteOff (1, pressed, 0.0f);
        pressed = -1;
        repaint();
    }

    bool keyStateChanged (bool) override
    {
        static const char keys[] = "awsedftgyhujk";
        bool changed = false;

        for (int i = 0; i < 13; ++i)
        {
            const bool down = juce::KeyPress::isKeyCurrentlyDown ((int) keys[i]);

            if (down && ! held[i])       { held[i] = true;  state.noteOn  (1, 60 + i, 0.8f); changed = true; }
            else if (! down && held[i])  { held[i] = false; state.noteOff (1, 60 + i, 0.0f); changed = true; }
        }

        if (changed) repaint();
        return changed;
    }

    bool keyPressed (const juce::KeyPress&) override { return false; }
    void focusLost (juce::Component::FocusChangeType) override
    {
        for (int i = 0; i < 13; ++i)
            if (held[i]) { held[i] = false; state.noteOff (1, 60 + i, 0.0f); }
        repaint();
    }

private:
    static constexpr int numWhite = 28;                    // C3 .. B6
    juce::MidiKeyboardState& state;
    int  pressed = -1;
    bool held[13] = {};

    float whiteWidth() const { return (float) getWidth() / (float) numWhite; }

    static int whiteNote (int index)
    {
        static const int offsets[7] = { 0, 2, 4, 5, 7, 9, 11 };
        return 48 + (index / 7) * 12 + offsets[index % 7];
    }

    int noteAt (juce::Point<float> p) const
    {
        const float ww = whiteWidth();
        const int   wi = juce::jlimit (0, numWhite - 1, (int) (p.x / ww));

        // black keys sit on top of the upper 62% of the keyboard
        if (p.y < (float) getHeight() * 0.62f)
        {
            for (int i = 0; i < numWhite; ++i)
            {
                const int pc = whiteNote (i) % 12;
                if (pc == 0 || pc == 2 || pc == 5 || pc == 7 || pc == 9)
                {
                    const float x0 = (i + 1) * ww - ww * 0.3f;
                    if (p.x >= x0 && p.x < x0 + ww * 0.6f)
                        return whiteNote (i) + 1;
                }
            }
        }
        return whiteNote (wi);
    }
};
