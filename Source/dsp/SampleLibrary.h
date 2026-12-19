#pragma once

#include "SampleManifest.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <thread>
#include <vector>

namespace fp
{
/** One recorded note, decoded to 16-bit in memory. */
struct SampleData
{
    std::vector<int16_t> pcm;      // padded with a few zeros at the end for interpolation
    int    length = 0;             // usable frames
    double sampleRate = 48000.0;
    float  rootHz = 440.0f;        // the true pitch of the recording (tuning error included)
    int    midi = 60, string = 0, layer = 1, roundRobin = 1;
};

/**
    The recorded guitar notes that ship inside the plugin (FreePats "Electric Guitar FSBS",
    CC0). Decoding takes about a second, so it happens on a background thread; until it is
    finished, isReady() is false and the engine falls back to the physical model.
    One copy is shared by every FretPainter instance in the DAW (juce::SharedResourcePointer).
*/
class SampleLibrary
{
public:
    static constexpr int kLowestMidi = 24, kHighestMidi = 108;

    SampleLibrary();
    ~SampleLibrary();

    bool isReady() const noexcept { return ready.load (std::memory_order_acquire); }
    /** For offline tools: blocks until the samples are decoded. */
    void waitUntilReady() const;

    /** The group (one played note, all takes) to use for this string and pitch. */
    struct Group { std::vector<const SampleData*> takes[2]; int midi = 60, string = 0; };
    const Group* groupFor (int string, int midi) const noexcept;

    /** Picks a take: the right dynamic layer, and never the same take twice in a row. */
    const SampleData* choose (const Group&, bool soft, juce::Random&) const noexcept;

    size_t memoryBytes() const noexcept;

private:
    void load();

    std::vector<SampleData> all;
    std::vector<Group> groups;
    std::array<std::array<int, kHighestMidi - kLowestMidi + 1>, 6> table {};
    mutable std::vector<const SampleData*> lastTake;    // per group, for round robin
    std::atomic<bool> ready { false };
    std::thread loader;
};
} // namespace fp
