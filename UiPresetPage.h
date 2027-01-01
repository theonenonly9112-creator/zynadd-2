#pragma once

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
