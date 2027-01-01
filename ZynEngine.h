// ZynEngine.h - a tiny wrapper around the ZynAddSubFX sound engine.
// It includes NO engine headers, so JUCE code can use it without name clashes.
#pragma once

// Tiny diary file, so we can see how far start-up got (and why it died).
void zynLogInit (const char* path);
void zynLog (const char* message);

class ZynEngine
{
public:
    ZynEngine (int sampleRate, int bufferSize);
    ~ZynEngine();

    // Make n samples of stereo sound.
    void render (float* left, float* right, int numSamples);

    // Change one engine setting, e.g. "/part0/Pvolume", "Pseq_enabled", "Parp_enabled".
    // Safe to call from the screen.
    void setParam (const char* path, int value);
    // Update host tempo (BPM) for ZynArp and ZynSeq. Safe to call from the audio thread.
    void setBpm (double bpm);
    // Current sequencer step (0..31) and arpeggiator index (-1 when idle). Safe from UI thread.
    int  seqStep() const;
    int  arpIndex() const;
    // Picture of an oscillator (slot 0-7 voice, 8-15 modulator), 256 points. Never waits.
    bool wave (int slot, float* out);
    // Presets. The engine's own thread does the work; only save() waits, briefly.
    void load (const char* file);                   // .xiz or .xmz
    bool save (const char* file);                   // .xmz
    void query (const char* paths);                 // one address per line
    int  result (char* out, int size);              // "address value" lines, 0 = not ready
    // Send one raw MIDI message (status byte + data bytes).
    void midi (const unsigned char* data, int numBytes);

private:
    struct Impl;
    Impl* impl;

    ZynEngine (const ZynEngine&) = delete;
    ZynEngine& operator= (const ZynEngine&) = delete;
};
