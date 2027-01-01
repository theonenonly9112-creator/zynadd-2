#pragma once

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
