#pragma once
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
