#pragma once
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "Piano.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace bppiano {
// Group and navigation order are independent of the persistent parameter IDs.
enum class Page { Piano, Mix, FX, Reverb, Tape };
inline constexpr const char16_t *pages[] = {u"Piano", u"Mix", u"FX", u"Reverb", u"Tape"};
struct Section {
    Page page;
    int unit;
    const char16_t *title;
    int count;
    Control members[9];
};
inline constexpr Section sections[] = {
    {Page::Piano, 2, u"Tone", 6, {Model, Touch, Felt, Duration, Damping, Coupling}},
    {Page::Piano, 10, u"Voicing", 5, {Unison, Lid, FeltLayer, Wear, Soundboard}},
    {Page::Piano, 4, u"Tuning", 3, {Tune, Stretch, Stiffness}},
    {Page::Piano, 5, u"Pedals", 3, {Sustain, Sostenuto, Soft}},
    {Page::Piano, 13, u"Strike", 2, {Impact, Repeat}},
    {Page::Piano,
     11,
     u"Action",
     9,
     {Action, ActionTone, Cabinet, KeyPress, KeyReturn, HammerNoise, DamperNoise, PedalDown, PedalUp}},
    {Page::Mix, 14, u"Master", 2, {Output, Width}},
    {Page::Mix, 12, u"Microphones", 6, {CloseMic, PlayerMic, BodyMic, RoomMic, Distance, Orientation}},
    {Page::FX,
     21,
     u"Delay",
     9,
     {DelayMix, DelaySync, Division, DelayTime, Feedback, PingPong, PingWidth, DelayLow, DelayHigh}},
    {Page::FX, 22, u"Chorus", 3, {ChorusMix, ChorusDepth, ChorusRate}},
    {Page::FX, 23, u"Tremolo", 2, {Tremolo, TremRate}},
    {Page::FX, 24, u"Auto-pan", 2, {AutoPan, PanRate}},
    {Page::FX, 27, u"Reverse", 4, {ReverseMix, ReverseLength, ReverseLow, ReverseHigh}},
    {Page::Reverb, 15, u"Space", 4, {Room, VerbType, VerbDecay, PreDelay}},
    {Page::Reverb, 25, u"Shape", 4, {VerbSize, Diffusion, Early, VerbMod}},
    {Page::Reverb, 26, u"Return", 4, {VerbLow, VerbHigh, VerbWidth, ShimmerLevel}},
    {Page::Tape, 17, u"Machine", 5, {TapeSpeed, Saturation, Compression, Bias, HeadBump}},
    {Page::Tape, 7, u"Motion", 5, {Wow, WowRate, Flutter, FlutterRate, Irregularity}},
    {Page::Tape, 18, u"Condition", 4, {Cassette, TapeAge, DropoutDepth, DropoutDensity}},
    {Page::Tape, 19, u"Playback", 3, {TapeNoise, TapeTone, TapeMix}},
    {Page::Tape, 8, u"Noise", 3, {Hiss, HissTone, NoiseCut}},
    {Page::Tape, 9, u"Crackle", 4, {Crackle, Density, CrackleTone, PopSize}}};
constexpr int sectionFor(int control) {
    for (int i = 0; i < int(std::size(sections)); ++i)
        for (int j = 0; j < sections[i].count; ++j)
            if (sections[i].members[j] == control)
                return i;
    return -1;
}
static_assert([] {
    for (int i = 0; i < Count; ++i)
        if (sectionFor(i) < 0)
            return false;
    return true;
}());
using Mask = std::uint64_t;
static_assert(Count < 128 && std::atomic<Mask>::is_always_lock_free);
constexpr Mask bit(int i) { return Mask{1} << (i % 64); }
constexpr Mask savedMask[] = {(bit(Sustain) - 1) | ~(bit(Wow) - 1), bit(Count) - 1};
struct Parameters {
    std::atomic<unsigned> selectedPage{0};
    std::atomic<float> values[Count]{};
    std::atomic<Mask> pending[2]{savedMask[0], savedMask[1]};
    std::atomic<unsigned> restored{0};
    std::atomic<unsigned> revision{0};

    // Editor thread only. A host restore invalidates the remembered selection.
    std::string lastPreset;
    unsigned presetGeneration = 0;

    void update(unsigned i, float v) {
        if (values[i].exchange(v, std::memory_order_relaxed) != v)
            revision.fetch_add(1, std::memory_order_release);
    }
};
Steinberg::IPlugView *createEditor(Steinberg::Vst::SingleComponentEffect &, Parameters &);
} // namespace bppiano
