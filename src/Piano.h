#pragma once
#include <memory>
#include <array>

namespace bppiano {
enum Control {
    Output,
    Touch,
    Felt,
    Duration,
    Damping,
    Coupling,
    Impact,
    Action,
    Room,
    Width,
    Tune,
    Stretch,
    Stiffness,
    Sustain,
    Sostenuto,
    Soft,
    Wow,
    Flutter,
    Hiss,
    Crackle,
    WowRate,
    FlutterRate,
    Irregularity,
    TapeNoise,
    TapeTone,
    HissTone,
    NoiseCut,
    Density,
    CrackleTone,
    PopSize,
    Unison,
    Lid,
    FeltLayer,
    Wear,
    Soundboard,
    KeyPress,
    KeyReturn,
    HammerNoise,
    DamperNoise,
    PedalDown,
    PedalUp,
    Cabinet,
    ActionTone,
    CloseMic,
    PlayerMic,
    BodyMic,
    RoomMic,
    Distance,
    Orientation,
    Repeat,
    TapeSpeed,
    Saturation,
    Compression,
    Bias,
    HeadBump,
    TapeAge,
    DropoutDepth,
    DropoutDensity,
    Cassette,
    TapeMix,
    VerbType,
    VerbDecay,
    PreDelay,
    VerbSize,
    Diffusion,
    Early,
    VerbMod,
    VerbLow,
    VerbHigh,
    VerbWidth,
    DelayMix,
    Division,
    DelayTime,
    Feedback,
    DelayHigh,
    PingPong,
    ChorusMix,
    ChorusDepth,
    ChorusRate,
    Tremolo,
    TremRate,
    AutoPan,
    PanRate,
    ShimmerLevel,
    Model,
    DelaySync,
    PingWidth,
    DelayLow,
    ReverseMix,
    ReverseLength,
    ReverseLow,
    ReverseHigh,
    WideTuning,
    CloseAction,
    Follow,
    Count
};
struct Spec {
    const char16_t *name, *unit;
    float low, high, initial;
    double step = 1.;
};
inline constexpr Spec controls[] = {{u"Output", u"dB", -36, 12, 2},
                                    {u"Velocity curve", u"%", 50, 180, 100},
                                    {u"Hammer hardness", u"%", -100, 100, 0},
                                    {u"String decay", u"%", 50, 180, 100},
                                    {u"Damper release", u"%", 40, 220, 100},
                                    {u"Sympathetic resonance", u"%", 0, 200, 100},
                                    {u"Attack detail", u"%", 0, 100, 100},
                                    {u"Mechanical noise", u"%", 0, 200, 65},
                                    {u"Reverb", u"%", 0, 100, 20},
                                    {u"Stereo width", u"%", 0, 150, 100},
                                    {u"Concert A", u"Hz", 415, 466, 440},
                                    {u"Tuning stretch", u"%", 0, 150, 100},
                                    {u"String stiffness", u"%", 65, 135, 100},
                                    {u"Sustain pedal", u"%", 0, 100, 0},
                                    {u"Sostenuto pedal", u"%", 0, 100, 0},
                                    {u"Soft pedal", u"%", 0, 100, 0},
                                    {u"Tape wow", u"%", 0, 100, 0},
                                    {u"Tape flutter", u"%", 0, 100, 0},
                                    {u"Vinyl hiss", u"%", 0, 100, 0},
                                    {u"Vinyl crackle", u"%", 0, 100, 0},
                                    {u"Wow rate", u"Hz", .1f, 2.5f, .57f, .1},
                                    {u"Flutter rate", u"Hz", 3, 16, 5.43f, .1},
                                    {u"Irregularity", u"%", 0, 100, 50},
                                    {u"Tape noise", u"%", 0, 100, 0},
                                    {u"Tape tone", u"%", 0, 100, 45},
                                    {u"Hiss tone", u"%", 0, 100, 40},
                                    {u"Noise low cut", u"Hz", 20, 800, 110, 10},
                                    {u"Crackle density", u"%", 0, 100, 45},
                                    {u"Crackle tone", u"%", 0, 100, 40},
                                    {u"Pop size", u"%", 0, 100, 35},
                                    {u"Unison detuning", u"%", 0, 200, 100},
                                    {u"Lid position", u"%", 0, 100, 100},
                                    {u"Felt layer", u"%", 0, 100, 0},
                                    {u"Hammer wear", u"%", 0, 100, 0},
                                    {u"Soundboard resonance", u"%", 0, 100, 0},
                                    {u"Key press", u"%", 0, 200, 0},
                                    {u"Key return", u"%", 0, 200, 100},
                                    {u"Hammer noise", u"%", 0, 200, 0},
                                    {u"Damper noise", u"%", 0, 200, 0},
                                    {u"Pedal down", u"%", 0, 200, 100},
                                    {u"Pedal up", u"%", 0, 200, 100},
                                    {u"Cabinet", u"%", 0, 200, 0},
                                    {u"Action tone", u"%", 0, 100, 50},
                                    {u"Close mic", u"%", 0, 100, 100},
                                    {u"Player mic", u"%", 0, 100, 0},
                                    {u"Body mic", u"%", 0, 100, 0},
                                    {u"Room mic", u"%", 0, 100, 0},
                                    {u"Mic distance", u"%", 0, 100, 0},
                                    {u"Mic orientation", u"degrees", 0, 180, 0},
                                    {u"Strike coupling", u"%", 0, 100, 0},
                                    {u"Tape speed", u"ips", 0, 3, 2},
                                    {u"Saturation", u"%", 0, 100, 0},
                                    {u"Compression", u"%", 0, 100, 0},
                                    {u"Bias", u"%", -100, 100, 0},
                                    {u"Head bump", u"%", 0, 100, 0},
                                    {u"Tape age", u"%", 0, 100, 0},
                                    {u"Dropout depth", u"%", 0, 100, 0},
                                    {u"Dropout density", u"%", 0, 100, 25},
                                    {u"Cassette", u"%", 0, 100, 0},
                                    {u"Tape mix", u"%", 0, 100, 100},
                                    {u"Reverb type", u"", 0, 8, 0},
                                    {u"Decay", u"%", 20, 200, 100},
                                    {u"Pre-delay", u"ms", 0, 250, 0},
                                    {u"Size", u"%", 50, 180, 100},
                                    {u"Diffusion", u"%", 0, 100, 60},
                                    {u"Early reflections", u"%", 0, 100, 35},
                                    {u"Modulation", u"%", 0, 100, 0},
                                    {u"Reverb low cut", u"Hz", 0, 1000, 0, 10},
                                    {u"Reverb high cut", u"Hz", 1000, 20000, 20000, 100},
                                    {u"Reverb width", u"%", 0, 200, 100},
                                    {u"Delay mix", u"%", 0, 100, 0},
                                    {u"Delay division", u"", 0, 7, 3},
                                    {u"Delay time", u"ms", 10, 2000, 375, 5},
                                    {u"Feedback", u"%", 0, 85, 32},
                                    {u"Delay high cut", u"Hz", 500, 20000, 4224, 100},
                                    {u"Ping-pong", u"", 0, 1, 0},
                                    {u"Chorus mix", u"%", 0, 100, 0},
                                    {u"Chorus depth", u"%", 0, 100, 45},
                                    {u"Chorus rate", u"Hz", .05f, 5, .45f, .1},
                                    {u"Tremolo depth", u"%", 0, 100, 0},
                                    {u"Tremolo rate", u"Hz", .1f, 16, 4, .1},
                                    {u"Pan depth", u"%", 0, 100, 0},
                                    {u"Pan rate", u"Hz", .05f, 10, .5f, .1},
                                    {u"Shimmer level", u"%", 0, 100, 55},
                                    {u"Model", u"", 0, 2, 0},
                                    {u"Delay sync", u"", 0, 1, 1},
                                    {u"Ping-pong width", u"%", -100, 100, 100},
                                    {u"Delay low cut", u"Hz", 0, 2000, 0, 10},
                                    {u"Reverse mix", u"%", 0, 100, 0},
                                    {u"Reverse length", u"", 0, 4, 2},
                                    {u"Reverse low cut", u"Hz", 0, 2000, 0, 10},
                                    {u"Reverse high cut", u"Hz", 500, 20000, 20000, 100},
                                    {u"Wide tuning", u"", 0, 1, 0},
                                    {u"Close action", u"", 0, 1, 0},
                                    {u"Follow", u"%", 0, 100, 0}};
enum class Instrument { Grand, Vintage, Felt };
inline constexpr const char16_t *modelNames[] = {u"Grand", u"Vintage Upright", u"Intimate Felt"};
constexpr bool toggle(int i) { return i == PingPong || i == WideTuning || i == CloseAction; }
constexpr bool popup(int i) { return i == Model || i == VerbType || i == Division || i == DelaySync; }
inline constexpr const char16_t *syncNames[] = {u"Free", u"Sync"};
inline constexpr const char16_t *switchNames[] = {u"Off", u"On"};
inline constexpr double tapeSpeeds[] = {3.75, 7.5, 15, 30};

inline constexpr const char16_t *reverbNames[] = {u"Original",     u"Studio",  u"Wooden room",
                                                  u"Concert hall", u"Plate",   u"Chamber",
                                                  u"Church",       u"Ambient", u"Shimmer"};
inline constexpr const char16_t *divisionNames[] = {
    u"1/16", u"1/8 triplet", u"1/8", u"1/8 dotted", u"1/4 triplet", u"1/4", u"1/4 dotted", u"1/2"};
inline constexpr const char16_t *speedNames[] = {u"3.75 ips", u"7.5 ips", u"15 ips", u"30 ips"};
inline constexpr const char16_t *reverseNames[] = {u"1 bar", u"2 beats", u"1 beat", u"1/8", u"1/16"};
constexpr auto choices(int i) {
    return toggle(i)            ? switchNames
           : i == DelaySync     ? syncNames
           : i == Model         ? modelNames
           : i == VerbType      ? reverbNames
           : i == Division      ? divisionNames
           : i == ReverseLength ? reverseNames
           : i == TapeSpeed     ? speedNames
                                : nullptr;
}
static_assert(std::size(controls) == Count);
class Piano {
    struct Engine;
    std::unique_ptr<Engine> e;

  public:
    Piano();
    ~Piano();
    void setup(double rate);
    void setTransport(double bpm, double bar, double position, double barStart, bool playing);
    void reset();
    void set(int control, float plain);
    void noteOn(int midi, float velocity, int id = -1, int channel = 0, float cents = 0);
    void noteOff(int midi, float velocity = .5f, int id = -1, int channel = 0);
    void render(float *left, float *right, int n);
};
} // namespace bppiano
