// J20 VST3: the standalone screens inside the plugin. Sound engine = ZynEngine.dll.
#include <JuceHeader.h>
#include "ZynLfo.h"
#include <map>
#include <set>
#include <array>
#include <vector>
#include <cstring>

static int fxTypes = 8;   // how many effect types the engine DLL has

// What the screens talk to (the real engine is in the DLL).
struct ZynEngine
{
    std::function<void (const char*, int)> send;
    void setParam (const char* path, int value) { send (path, value); }
};
static inline void zynLog (const char*) {}

static std::set<juce::String>* probe = nullptr;
// Read one saved setting; leaves the value alone if it was never saved.
template <typename T>
static void fetch (const std::map<juce::String, int>& saved, const juce::String& path, T& value)
{
    if (probe != nullptr) probe->insert (path);
    const auto it = saved.find (path);
    if (it != saved.end()) value = static_cast<T> (it->second);
}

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

//==============================================================================
// Dark round knob with a green ring and a white pointer.
struct ZynLook : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider&) override
    {
        const float r = juce::jmin (w, h) * 0.5f - 3.0f, cx = x + w * 0.5f, cy = y + h * 0.5f;
        const float a = a0 + pos * (a1 - a0);
        g.setColour (juce::Colour (0xff1c3a70));
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        juce::Path ring;
        ring.addCentredArc (cx, cy, r, r, 0.0f, a0, a, true);
        g.setColour (juce::Colour (0xff1fd18a));
        g.strokePath (ring, juce::PathStrokeType (3.0f));
        g.setColour (juce::Colours::white);
        g.drawLine (cx + std::sin (a) * r * 0.35f, cy - std::cos (a) * r * 0.35f,
                    cx + std::sin (a) * r * 0.85f, cy - std::cos (a) * r * 0.85f, 2.5f);
    }
};

struct Spec { int row; const char* name; const char* path; int def; int max; };

#define ADG "/part0/kit0/adpars/GlobalPar/"
static const Spec specs[] = {
    {0,"Volume",ADG "PVolume",90,127}, {0,"Pan",ADG "PPanning",64,127}, {0,"Vel.Sns",ADG "PAmpVelocityScaleFunction",64,127},
    {0,"P.Str",ADG "PPunchStrength",0,127}, {0,"P.Time",ADG "PPunchTime",60,127}, {0,"P.Strch",ADG "PPunchStretch",64,127}, {0,"P.Vel",ADG "PPunchVelocitySensing",72,127},
    {0,"Attack",ADG "AmpEnvelope/PA_dt",0,127}, {0,"Decay",ADG "AmpEnvelope/PD_dt",40,127}, {0,"Sustain",ADG "AmpEnvelope/PS_val",127,127}, {0,"Release",ADG "AmpEnvelope/PR_dt",25,127},
    {0,"LFO Spd",ADG "AmpLfo/Pfreq",80,127}, {0,"LFO Dep",ADG "AmpLfo/Pintensity",0,127}, {0,"LFO Dly",ADG "AmpLfo/Pdelay",0,127},

    {1,"Detune",ADG "PDetune",8192,16383}, {1,"RelBW",ADG "PBandwidth",64,127},
    {1,"A.Value",ADG "FreqEnvelope/PA_val",64,127}, {1,"Attack",ADG "FreqEnvelope/PA_dt",50,127}, {1,"Release",ADG "FreqEnvelope/PR_dt",60,127}, {1,"R.Value",ADG "FreqEnvelope/PR_val",64,127},
    {1,"LFO Spd",ADG "FreqLfo/Pfreq",70,127}, {1,"LFO Dep",ADG "FreqLfo/Pintensity",0,127}, {1,"LFO Dly",ADG "FreqLfo/Pdelay",0,127},
    {1,"Part Vol","/part0/Pvolume",96,127}, {1,"Part Pan","/part0/Ppanning",64,127},

    {2,"Cutoff",ADG "GlobalFilter/Pfreq",94,127}, {2,"Reson.",ADG "GlobalFilter/Pq",40,127},
    {2,"V.Amount",ADG "PFilterVelocityScale",64,127}, {2,"V.Sense",ADG "PFilterVelocityScaleFunction",64,127},
    {2,"A.Value",ADG "FilterEnvelope/PA_val",64,127}, {2,"Attack",ADG "FilterEnvelope/PA_dt",40,127}, {2,"D.Value",ADG "FilterEnvelope/PD_val",64,127},
    {2,"Decay",ADG "FilterEnvelope/PD_dt",70,127}, {2,"Release",ADG "FilterEnvelope/PR_dt",60,127}, {2,"R.Value",ADG "FilterEnvelope/PR_val",64,127},
    {2,"LFO Spd",ADG "FilterLfo/Pfreq",80,127}, {2,"LFO Dep",ADG "FilterLfo/Pintensity",0,127}, {2,"LFO Dly",ADG "FilterLfo/Pdelay",0,127},
};

class Knob : public juce::Component
{
public:
    Knob (const Spec& s, std::unique_ptr<ZynEngine>& e) : row (s.row)
    {
        name.setText (s.name, juce::dontSendNotification);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (juce::Font (13.0f));
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 50, 16);
        knob.setRange (0.0, s.max, 1.0);
        knob.setValue (s.def, juce::dontSendNotification);
        knob.setDoubleClickReturnValue (true, s.def);
        knob.setWantsKeyboardFocus (false);
        knob.setMouseClickGrabsKeyboardFocus (false);
        const char* path = s.path;
        knob.onValueChange = [this, path, &e] { if (e) e->setParam (path, (int) knob.getValue()); if (changed) changed(); };
        knob.onDragEnd = [this, path]
        {
            zynLog ((juce::String ("UI: ") + path + " = " + juce::String ((int) knob.getValue())).toRawUTF8());
        };
        addAndMakeVisible (name);
        addAndMakeVisible (knob);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r.removeFromTop (16));
        knob.setBounds (r);
    }

    const int row;
    std::function<void()> changed;
    float value() const { return (float) knob.getValue() / 127.0f; }
    void show (int v)
    {
        if (knob.isMouseButtonDown() || (int) knob.getValue() == v) return;
        knob.setValue (v, juce::dontSendNotification);
        if (changed) changed();
    }

private:
    juce::Label  name;
    juce::Slider knob;
};

//==============================================================================

// A sketch of the amplitude envelope shape (not to exact time scale).
struct EnvGraph : public juce::Component
{
    float a = 0.0f, d = 40 / 127.0f, s = 1.0f, r = 25 / 127.0f;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0d1840));
        const float w = (float) getWidth() - 8.0f, h = (float) getHeight() - 20.0f;
        const float x0 = 4.0f, top = 16.0f, bottom = top + h, seg = w / 4.0f;
        const float x1 = x0 + seg * a, x2 = x1 + seg * d, x3 = x2 + seg, x4 = x3 + seg * r;
        const float ys = bottom - h * s;
        juce::Path p;
        p.startNewSubPath (x0, bottom);
        p.lineTo (x1, top);
        p.lineTo (x2, ys);
        p.lineTo (x3, ys);
        p.lineTo (x4, bottom);
        g.setColour (juce::Colour (0xff1fd18a));
        g.strokePath (p, juce::PathStrokeType (2.0f));
        g.setFont (11.0f);
        g.drawText ("AMP ENVELOPE", 4, 1, 120, 13, juce::Justification::left);
    }
};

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

// Preset browser: banks (folders) on the left, instruments on the right.
class PresetPage : public juce::Component
{
    struct Files : public juce::ListBoxModel
    {
        juce::Array<juce::File> items;
        std::function<void (int)> picked;
        int getNumRows() override { return items.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (selected) g.fillAll (juce::Colour (0xff1fa86f));
            g.setColour (juce::Colours::white);
            g.setFont (14.0f);
            if (row < items.size())
                g.drawText (items[row].isDirectory() ? items[row].getFileName() : items[row].getFileNameWithoutExtension(),
                            6, 0, w - 8, h, juce::Justification::centredLeft);
        }
        void selectedRowsChanged (int row) override { if (picked && row >= 0) picked (row); }
    };

public:
    std::function<void (const juce::File&)> openFile, saveFile;

    PresetPage()
    {
        setOpaque (true);
        banks.picked = [this] (int r) { bank = banks.items[r]; scan(); };
        presets.picked = [this] (int r) { open (presets.items[r]); };
        for (auto* l : { &bankList, &presetList })
        {
            l->setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff070d28));
            l->setRowHeight (22);
            addAndMakeVisible (l);
        }
        bankList.setModel (&banks);
        presetList.setModel (&presets);
        static const char* text[3] = { "Banks folder...", "Open file...", "Save as..." };
        for (int i = 0; i < 3; ++i)
        {
            button[i].setButtonText (text[i]);
            button[i].setWantsKeyboardFocus (false);
            button[i].onClick = [this, i] { browse (i); };
            addAndMakeVisible (button[i]);
        }
        search.setTextToShowWhenEmpty ("search", juce::Colours::grey);
        search.onTextChange = [this] { scan(); };
        addAndMakeVisible (search);
        addAndMakeVisible (note);
        root = juce::File (settings().loadFileAsString().trim());
        fill();
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff101c48)); }

    void resized() override
    {
        for (int i = 0; i < 3; ++i) button[i].setBounds (12 + i * 140, 8, 132, 26);
        search.setBounds (440, 8, 200, 26);
        note.setBounds (650, 8, 320, 26);
        bankList.setBounds (12, 42, 300, getHeight() - 50);
        presetList.setBounds (322, 42, getWidth() - 334, getHeight() - 50);
    }

private:
    static juce::File settings()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ZYNNM-banks.txt");
    }
    void fill()
    {
        banks.items.clear();
        if (root.isDirectory())
        {
            root.findChildFiles (banks.items, juce::File::findDirectories, false);
            banks.items.sort();
            banks.items.insert (0, root);
            bank = root;
        }
        else note.setText ("Choose your banks folder first.", juce::dontSendNotification);
        bankList.updateContent();
        scan();
    }
    void scan()
    {
        presets.items.clear();
        if (bank.isDirectory())
            for (const auto& f : bank.findChildFiles (juce::File::findFiles, false, "*.xiz;*.xmz"))
                if (search.isEmpty() || f.getFileName().containsIgnoreCase (search.getText()))
                    presets.items.add (f);
        presets.items.sort();
        presetList.deselectAllRows();
        presetList.updateContent();
        repaint();
    }
    void open (const juce::File& f)
    {
        note.setText ("Loading " + f.getFileNameWithoutExtension(), juce::dontSendNotification);
        if (openFile) openFile (f);
    }
    void browse (int what)
    {
        chooser = std::make_unique<juce::FileChooser> (what == 0 ? "Banks folder" : what == 1 ? "Open preset" : "Save preset",
                                                       bank, what == 0 ? "*" : what == 1 ? "*.xiz;*.xmz" : "*.xmz");
        const int flags = what == 0 ? (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories)
                        : what == 1 ? (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles)
                                    : (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting);
        chooser->launchAsync (flags, [this, what] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (f == juce::File()) return;
            if (what == 0) { root = f; settings().replaceWithText (f.getFullPathName()); fill(); }
            else if (what == 1) open (f);
            else if (saveFile) { saveFile (f.withFileExtension ("xmz")); note.setText ("Saved.", juce::dontSendNotification); scan(); }
        });
    }

    juce::File root, bank;
    Files banks, presets;
    juce::ListBox bankList, presetList;
    juce::TextButton button[3];
    juce::TextEditor search;
    juce::Label note;
    std::unique_ptr<juce::FileChooser> chooser;
};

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

// Drawing area for one LFO. Drag a dot to move it, double-click to add or remove a dot,
// drag a line up or down to bend it.
class LfoGraph : public juce::Component
{
public:
    zyn::LfoBank* bank = nullptr;
    int index = 0;
    std::function<void()> onEdit;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0a141c));
        g.setColour (juce::Colour (0xff1c3a48));
        for (int i = 1; i < 8; ++i) g.fillRect (i * getWidth() / 8, 0, 1, getHeight());
        for (int i = 1; i < 4; ++i) g.fillRect (0, i * getHeight() / 4, getWidth(), 1);
        if (! bank) return;
        std::lock_guard<std::mutex> l (bank->lock);
        const auto& lfo = bank->lfo[index];
        if (lfo.shape == 5)
        {
            g.setColour (juce::Colours::white);
            g.drawText ("Random steps", 0, 0, getWidth(), getHeight(), juce::Justification::centred);
            return;
        }
        juce::Path path;
        path.startNewSubPath (px (0), py (zyn::LfoBank::level (lfo, 0)));
        for (size_t i = 0; i + 1 < lfo.points.size(); ++i)
            for (int k = 0; k <= 12; ++k)
            {
                const auto& a = lfo.points[i];
                const auto& b = lfo.points[i + 1];
                const float t = std::pow (k / 12.0f, std::exp (a.curve * 2.5f));
                path.lineTo (px (a.x + (b.x - a.x) * k / 12.0f), py (a.y + (b.y - a.y) * t));
            }
        g.setColour (juce::Colour (0xff00d7a0));
        g.strokePath (path, juce::PathStrokeType (2.0f));
        g.setColour (juce::Colours::white);
        for (const auto& p : lfo.points) g.fillEllipse (px (p.x) - 4, py (p.y) - 4, 8.0f, 8.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragPoint = bendLine = -1;
        if (! bank) return;
        std::lock_guard<std::mutex> l (bank->lock);
        const auto& p = bank->lfo[index].points;
        dragPoint = dotAt (p, e.x, e.y);
        if (dragPoint < 0)
            for (size_t i = 0; i + 1 < p.size(); ++i)
                if (vx (e.x) >= p[i].x && vx (e.x) <= p[i + 1].x) { bendLine = (int) i; break; }
        lastY = e.y;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! bank) return;
        {
            std::lock_guard<std::mutex> l (bank->lock);
            auto& lfo = bank->lfo[index];
            auto& p = lfo.points;
            const int n = (int) p.size();
            if (lfo.shape == 5) return;
            if (dragPoint >= 0 && dragPoint < n)
            {
                p[(size_t) dragPoint].y = vy (e.y);
                if (dragPoint > 0 && dragPoint < n - 1)   // the two end dots only move up and down
                    p[(size_t) dragPoint].x = juce::jlimit (p[(size_t) dragPoint - 1].x, p[(size_t) dragPoint + 1].x, vx (e.x));
            }
            else if (bendLine >= 0 && bendLine + 1 < n)
            {
                const bool rising = p[(size_t) bendLine + 1].y >= p[(size_t) bendLine].y;
                const float move = (e.y - lastY) * 0.01f * (rising ? 1.0f : -1.0f);
                p[(size_t) bendLine].curve = juce::jlimit (-1.0f, 1.0f, p[(size_t) bendLine].curve + move);
            }
        }
        lastY = e.y;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! bank) return;
        {
            std::lock_guard<std::mutex> l (bank->lock);
            auto& lfo = bank->lfo[index];
            auto& p = lfo.points;
            if (lfo.shape == 5) return;
            const int hit = dotAt (p, e.x, e.y);
            if (hit > 0 && hit < (int) p.size() - 1) p.erase (p.begin() + hit);
            else if (hit < 0 && (int) p.size() < zyn::LfoBank::kMaxPoints)
            {
                size_t at = 1;
                while (at + 1 < p.size() && p[at].x < vx (e.x)) ++at;
                p.insert (p.begin() + (std::ptrdiff_t) at, zyn::LfoBank::Point { vx (e.x), vy (e.y), 0.0f });
            }
        }
        dragPoint = bendLine = -1;
        repaint();
    }

private:
    float px (float x) const { return 6.0f + x * (getWidth() - 12); }
    float py (float y) const { return 6.0f + (1.0f - y) * (getHeight() - 12); }
    float vx (int x) const   { return juce::jlimit (0.0f, 1.0f, (x - 6.0f) / juce::jmax (1, getWidth() - 12)); }
    float vy (int y) const   { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - 6.0f) / juce::jmax (1, getHeight() - 12)); }
    int dotAt (const std::vector<zyn::LfoBank::Point>& p, int x, int y) const
    {
        for (size_t i = 0; i < p.size(); ++i)
            if (std::fabs (px (p[i].x) - x) < 8 && std::fabs (py (p[i].y) - y) < 8) return (int) i;
        return -1;
    }
    int dragPoint = -1, bendLine = -1, lastY = 0;
};

// LFO tab: screen only. The modulation itself is in ZynLfo.h.
class LfoPage : public juce::Component, private juce::Timer
{
    static constexpr int cards = zyn::LfoBank::kMaxRoutes;

public:
    LfoPage (std::unique_ptr<ZynEngine>& e) : engine (e)
    {
        setOpaque (true);
        for (int i = 0; i < zyn::LfoBank::kLfos; ++i)
        {
            tab[i].setButtonText ("LFO " + juce::String (i + 1));
            tab[i].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff12995f));
            tab[i].onClick = [this, i] { select (i); };
            addAndMakeVisible (tab[i]);
        }
        shape.addItemList ({ "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" }, 1);
        shape.onChange = [this]
        {
            if (! bank) return;
            { std::lock_guard<std::mutex> l (bank->lock); zyn::LfoBank::setShape (bank->lfo[current], shape.getSelectedId() - 1); }
            graph.repaint();
        };
        rate.addItemList ({ "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "0.5 Hz", "1 Hz", "2 Hz", "4 Hz", "8 Hz" }, 1);
        rate.onChange = [this] { if (bank) { std::lock_guard<std::mutex> l (bank->lock); bank->lfo[current].rate = rate.getSelectedId() - 1; } };
        assign.onClick = [this]
        {
            if (! bank) return;
            { std::lock_guard<std::mutex> l (bank->lock); bank->assigning = bank->assigning == current ? -1 : current; }
            refresh();
        };
        addAndMakeVisible (shape);
        addAndMakeVisible (rate);
        addAndMakeVisible (assign);
        addAndMakeVisible (graph);

        for (int i = 0; i < cards; ++i)
        {
            depth[i].setSliderStyle (juce::Slider::LinearBar);
            depth[i].setRange (-100, 100, 1);
            depth[i].setTextValueSuffix (" % amount");
            depth[i].onValueChange = [this, i] { change (i, [this, i] (zyn::LfoBank::Route& r) { r.depth = (int) depth[i].getValue(); }); };
            way[i].addItemList ({ "Both ways", "One way" }, 1);
            way[i].onChange = [this, i] { change (i, [this, i] (zyn::LfoBank::Route& r) { r.oneWay = way[i].getSelectedId() - 1; }); };
            remove[i].setButtonText ("X");
            remove[i].onClick = [this, i] { removeRoute (i); };
            addChildComponent (depth[i]);
            addChildComponent (way[i]);
            addChildComponent (remove[i]);
        }
        startTimerHz (5);
    }

    void setBank (zyn::LfoBank* b) { bank = b; graph.bank = b; select (0); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff101c48));
        g.setFont (12.0f);
        if (shown == 0)
        {
            g.setColour (juce::Colours::white);
            g.drawText ("Press Assign, then go to any tab and turn a knob.", 12, cardArea (0).getY(), 600, 20, juce::Justification::left);
        }
        for (int i = 0; i < shown; ++i)
        {
            const auto c = cardArea (i);
            g.setColour (juce::Colour (0xff1c2c60));
            g.fillRect (c);
            g.setColour (juce::Colours::white);
            g.drawText (title[i], c.getX() + 6, c.getY() + 2, c.getWidth() - 40, 18, juce::Justification::left);
            g.setColour (juce::Colour (0xff00d7a0));
            g.drawText (range[i], c.getX() + 298, c.getY() + 22, c.getWidth() - 302, 20, juce::Justification::left);
        }
    }

    void resized() override
    {
        for (int i = 0; i < zyn::LfoBank::kLfos; ++i) tab[i].setBounds (6 + i * 74, 6, 70, 24);
        shape.setBounds (240, 6, 120, 24);
        rate.setBounds (366, 6, 100, 24);
        assign.setBounds (472, 6, 140, 24);
        graph.setBounds (6, 36, getWidth() - 12, juce::jmax (100, getHeight() - 36 - 200));
        for (int i = 0; i < cards; ++i)
        {
            const auto c = cardArea (i);
            remove[i].setBounds (c.getX() + c.getWidth() - 30, c.getY() + 2, 26, 18);
            depth[i].setBounds (c.getX() + 6, c.getY() + 22, 180, 20);
            way[i].setBounds (c.getX() + 192, c.getY() + 22, 100, 20);
        }
    }

private:
    juce::Rectangle<int> cardArea (int i) const   // two columns of four, under the graph
    {
        const int w = (getWidth() - 18) / 2;
        return { 6 + (i % 2) * (w + 6), getHeight() - 196 + (i / 2) * 49, w, 45 };
    }

    static juce::String niceName (const std::string& path)
    {
        static const char* swap[][2] = { { "/part0/", "" }, { "kit0/", "" }, { "adpars/GlobalPar/", "ADD " }, { "adpars/VoicePar", "ADD voice " },
            { "subpars/", "SUB " }, { "padpars/", "PAD " }, { "GlobalFilter/", "filter " }, { "FilterLfo/", "filter LFO " },
            { "partefx", "effect " }, { "/parameter", " knob " }, { "Pfreq", "cutoff" }, { "Pq", "resonance" },
            { "Pvolume", "volume" }, { "PPanning", "panning" }, { "Ppanning", "panning" }, { "/", " " } };
        juce::String s (path);
        for (const auto& w : swap) s = s.replace (w[0], w[1]);
        return s;
    }

    void select (int i)
    {
        current = graph.index = i;
        for (int k = 0; k < zyn::LfoBank::kLfos; ++k) tab[k].setToggleState (k == i, juce::dontSendNotification);
        if (bank)
        {
            std::lock_guard<std::mutex> l (bank->lock);
            shape.setSelectedId (bank->lfo[i].shape + 1, juce::dontSendNotification);
            rate.setSelectedId (bank->lfo[i].rate + 1, juce::dontSendNotification);
        }
        graph.repaint();
        refresh();
    }

    void refresh()   // one panel for each knob linked to the selected LFO
    {
        if (! bank) return;
        std::lock_guard<std::mutex> l (bank->lock);
        assign.setButtonText (bank->assigning == current ? "Turn a knob..." : "Assign");
        const int before = shown;
        bool changed = false;
        shown = 0;
        for (size_t k = 0; k < bank->routes.size() && shown < cards; ++k)
        {
            const auto& r = bank->routes[k];
            if (r.lfo != current) continue;
            route[shown] = (int) k;
            const int a = r.base + zyn::LfoBank::offset (r, -1.0f), b = r.base + zyn::LfoBank::offset (r, 1.0f);
            const auto name = niceName (r.path);
            const auto text = "moves " + juce::String (juce::jlimit (0, 127, a)) + " > " + juce::String (juce::jlimit (0, 127, b));
            changed = changed || name != title[shown] || text != range[shown];
            title[shown] = name;
            range[shown] = text;
            depth[shown].setValue (r.depth, juce::dontSendNotification);
            way[shown].setSelectedId (r.oneWay + 1, juce::dontSendNotification);
            ++shown;
        }
        for (int i = 0; i < cards; ++i)
        {
            depth[i].setVisible (i < shown);
            way[i].setVisible (i < shown);
            remove[i].setVisible (i < shown);
        }
        if (changed || before != shown) repaint();
    }
    void timerCallback() override { if (isVisible()) refresh(); }

    void change (int card, const std::function<void (zyn::LfoBank::Route&)>& edit)
    {
        if (! bank) return;
        {
            std::lock_guard<std::mutex> l (bank->lock);
            if (card >= shown || route[card] >= (int) bank->routes.size()) return;
            edit (bank->routes[(size_t) route[card]]);
        }
        refresh();
    }

    void removeRoute (int card)
    {
        std::string path;
        int base = 0;
        {
            if (! bank) return;
            std::lock_guard<std::mutex> l (bank->lock);
            if (card >= shown || route[card] >= (int) bank->routes.size()) return;
            path = bank->routes[(size_t) route[card]].path;
            base = bank->routes[(size_t) route[card]].base;
            bank->routes.erase (bank->routes.begin() + route[card]);
        }
        // "!" tells the plugin not to move the address to another kit layer
        if (engine) engine->setParam (("!" + path).c_str(), base);
        refresh();
    }

    std::unique_ptr<ZynEngine>& engine;
    zyn::LfoBank* bank = nullptr;
    int current = 0, shown = 0, route[cards] = {};
    juce::String title[cards], range[cards];
    LfoGraph graph;
    juce::ComboBox shape, rate, way[cards];
    juce::TextButton tab[zyn::LfoBank::kLfos], assign, remove[cards];
    juce::Slider depth[cards];
};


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
        }
        api.load (engine, file.getFullPathName().toRawUTF8());
        waitUntil = juce::Time::getMillisecondCounter() + 1200;
        stage = 1;
    }
    void savePreset (const juce::File& file)
    {
        if (engine) api.save (engine, file.getFullPathName().toRawUTF8());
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
