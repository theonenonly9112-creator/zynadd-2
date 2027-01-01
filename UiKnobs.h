#pragma once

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
