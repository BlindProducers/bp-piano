#pragma once
#include "Piano.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <type_traits>

namespace bppiano {
struct Stereo {
    float l, r;
};
namespace ambience {
constexpr float twoPi = 6.28318530718f;
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline Stereo mix(Stereo a, Stereo b, float t) { return {mix(a.l, b.l, t), mix(a.r, b.r, t)}; }
inline float clean(float x) { return std::abs(x) < 1.e-20f ? 0.f : x; }
inline float low(float &z, float x, float pole) { return z = clean(z + pole * (x - z)); }

// Reset by invalidating frames. No buffer clears or allocations during playback.
template <typename T> struct History {
    static_assert(std::is_trivially_default_constructible_v<T>);
    std::unique_ptr<T[]> frames;
    int capacity = 0, index = 0, valid = 0;
    void prepare(int maxDelay) {
        // Only written frames are readable. Leave unused delay pages untouched.
        if (capacity != maxDelay + 3) {
            frames = std::make_unique_for_overwrite<T[]>(maxDelay + 3);
            capacity = maxDelay + 3;
        }
        clear();
    }
    void clear() { index = valid = 0; }
    void push(T x) {
        frames[index] = x;
        if (++index == capacity)
            index = 0;
        valid = std::min(capacity, valid + 1);
    }
    T read(int delay) const {
        if (delay > valid || delay < 1)
            return {};
        int i = index - delay;
        return frames[i < 0 ? i + capacity : i];
    }
    T tap(float delay) const {
        int n = int(delay);
        if (delay == n)
            return read(n);
        return mix(read(n), read(n + 1), delay - n);
    }
};

struct Oscillator {
    double x = 1, y = 0, c = 1, s = 0;
    void tune(float hz, float rate) {
        double angle = 6.283185307179586 * hz / rate;
        c = std::cos(angle);
        s = std::sin(angle);
    }
    float advance() {
        double next = x * c - y * s;
        y = x * s + y * c;
        x = next;
        return float(y);
    }
};

// Fade between fixed taps. If automation changes again during a fade,
// finish that transition before moving to the most recent request.
struct Tap {
    float from = 1, to = 1, requested = 1, fade = 1, step = 0;
    void prepare(float rate) { step = 1.f / (.032f * rate); }
    void set(float delay, bool idle) {
        requested = delay;
        if (idle) {
            from = to = delay;
            fade = 1;
        }
    }
    template <typename T> T get(const History<T> &buffer, float offset = 0) {
        if (fade >= 1 && requested == to)
            return buffer.tap(to + offset);
        if (fade >= 1) {
            from = to;
            to = requested;
            fade = 0;
        }
        auto next = buffer.tap(to + offset);
        fade = std::min(1.f, fade + step);
        return mix(buffer.tap(from + offset), next, fade);
    }
};

class Reverse {
    History<Stereo> history;
    static constexpr double maxSeconds = 16, overlap = .003;
    double rate = 48000, tempo = 120, bar = 4;
    double period = 24000, until = 24000;
    int length = 2, age = 0, outgoing = 0;
    float fade = 1, fadeStep = 0, smoothing = 0;
    Stereo bass{}, treble{};
    struct Settings {
        float amount, lowPole, lowMix, highPole;
    } now{}, target{};

    void timing() {
        const double beats[] = {bar, 2, 1, .5, .25};
        double next = rate * std::clamp(beats[length] * 60 / tempo, .01, maxSeconds);
        until *= next / period;
        period = next;
    }
    void clear() {
        history.clear();
        age = outgoing = 0;
        fade = 1;
        bass = treble = {};
    }

  public:
    void prepare(double sr) {
        rate = sr;
        history.prepare(int(rate * 2 * (maxSeconds + overlap)));
        smoothing = 1 - std::exp(-130.f / rate);
        fadeStep = 1.f / (overlap * rate);
        timing();
    }
    void transport(double bpm, double meter, double position, double barStart, bool playing) {
        if (bpm > 0 && std::isfinite(bpm))
            bpm = std::clamp(bpm, 30., 500.);
        else
            bpm = tempo;
        if (!(meter > 0))
            meter = bar;
        if (tempo != bpm || bar != meter) {
            tempo = bpm;
            bar = meter;
            timing();
        }
        if (enabled() && playing) {
            double beats = length == 0 ? position - barStart : position;
            double cycles = beats * (60 * rate / tempo / period);
            if (!std::isfinite(cycles))
                return;
            double phase = (cycles - std::floor(cycles)) * period;
            // A boundary rounded to the previous sample has already fired.
            until = phase < .5 ? -phase : period - phase;
        }
    }
    void update(const float *p, bool idle, int changed = Count) {
        if (changed == Count || changed == ReverseLength) {
            length = int(p[ReverseLength]);
            timing();
        }
        if (changed == Count || changed == ReverseLow) {
            target.lowPole = 1 - std::exp(-twoPi * std::max(1.f, p[ReverseLow]) / rate);
            target.lowMix = p[ReverseLow] > 0 ? 1.f : 0.f;
        }
        if (changed == Count || changed == ReverseHigh)
            target.highPole = p[ReverseHigh] >= 20000 ? 1.f : 1 - std::exp(-twoPi * p[ReverseHigh] / rate);
        target.amount = .01f * p[ReverseMix];
        if (idle)
            now = target;
        if (!enabled()) {
            clear();
            until = period;
        }
    }
    void reset(const float *p) {
        clear();
        update(p, true);
        until = period;
    }
    bool enabled() const { return target.amount || now.amount; }
    void skip(int n) {
        until -= n;
        while (until < -.5)
            until += period;
    }
    int tailSamples() const { return int(2 * period + .01 * rate); }

    void process(float &l, float &r) {
        if (!enabled())
            return;
        auto follow = [&](float &v, float dest) {
            if (v == dest)
                return;
            float next = mix(v, dest, smoothing);
            v = next == v || std::abs(next - dest) < 1.e-6f ? dest : next;
        };
        follow(now.amount, target.amount);
        if (!now.amount) {
            clear();
            until = period;
            return;
        }
        if (until < .5 || age >= history.capacity / 2) {
            outgoing = age;
            age = 0;
            fade = 0;
            until += period;
        }
        --until;
        // The write head moves forward as the playback head moves backward.
        // Overlap the two reads briefly at the start of each slice.
        Stereo wet = history.read(2 * age++ + 1);
        if (fade < 1) {
            float t = fade * fade * (3 - 2 * fade);
            wet = mix(history.read(2 * outgoing++ + 1), wet, t);
            fade = std::min(1.f, fade + fadeStep);
        }
        history.push({l, r});
        follow(now.lowPole, target.lowPole);
        follow(now.lowMix, target.lowMix);
        follow(now.highPole, target.highPole);
        auto channel = [&](float dry, float x, float &b, float &t) {
            if (now.lowMix)
                x -= now.lowMix * low(b, x, now.lowPole);
            else
                b = 0;
            t = now.highPole == 1 ? x : low(t, x, now.highPole);
            return now.amount == 1 ? t : mix(dry, t, now.amount);
        };
        l = channel(l, wet.l, bass.l, treble.l);
        r = channel(r, wet.r, bass.r, treble.r);
    }
};

class Motion {
    History<Stereo> delay, chorus;
    Tap time;
    Oscillator sweep, pulse, pan;
    Stereo tone{}, bass{};
    float lowPole = 0, lowTarget = 0, lowMix = 0, width = 1;
    float rate = 48000, tempo = 120, smooth = 0, cutoff = 0;
    float values[AutoPan - DelayMix + 1]{};
    bool echoing = false, widening = false;
    void timing(const float *p, bool idle) {
        constexpr float beats[] = {.25f, 1.f / 3, .5f, .75f, 2.f / 3, 1, 1.5f, 2};
        int i = int(p[Division]);
        float seconds = p[DelaySync] ? 60 * beats[i] / tempo : p[DelayTime] * .001f;
        time.set(seconds * rate, idle || !echoing);
    }

  public:
    void prepare(float sr) {
        rate = sr;
        smooth = 1 - std::exp(-110.f / rate);
        delay.prepare(int(rate * 4));
        chorus.prepare(int(rate * .035f));
        time.prepare(rate);
    }
    void setTempo(double bpm, const float *p, bool idle) {
        if (!std::isfinite(bpm) || bpm <= 0)
            return;
        float next = std::clamp(float(bpm), 30.f, 500.f);
        if (tempo == next)
            return;
        tempo = next;
        timing(p, idle);
    }
    void update(const float *p, bool idle, int changed = Count) {
        if (changed == Count || changed == DelayTime || changed == Division || changed == DelaySync)
            timing(p, idle);
        if (changed == Count || changed == ChorusRate)
            sweep.tune(p[ChorusRate], rate);
        if (changed == Count || changed == TremRate)
            pulse.tune(p[TremRate], rate);
        if (changed == Count || changed == PanRate)
            pan.tune(p[PanRate], rate);
        if (changed == Count || changed == DelayHigh)
            cutoff = p[DelayHigh] >= 20000 ? 1.f : 1 - std::exp(-twoPi * p[DelayHigh] / rate);
        if (changed == Count || changed == DelayLow)
            lowTarget = 1 - std::exp(-twoPi * std::max(1.f, p[DelayLow]) / rate);
        if (idle) {
            for (int i = DelayMix; i <= AutoPan; ++i)
                values[i - DelayMix] = .01f * p[i];
        }
        // While bypassed there is no return to smooth. Start the next
        // echo with the requested routing, even under a held chord.
        if (idle || !echoing) {
            values[Feedback - DelayMix] = p[Feedback] * .01f;
            values[DelayHigh - DelayMix] = cutoff;
            values[PingPong - DelayMix] = p[PingPong];
            width = p[PingWidth] * .01f;
            lowPole = lowTarget;
            lowMix = p[DelayLow] > 0 ? 1.f : 0.f;
        }
    }
    void reset(const float *p) {
        delay.clear();
        chorus.clear();
        tone = bass = {};
        sweep = pulse = pan = {};
        echoing = widening = false;
        update(p, true);
    }
    bool enabled(const float *p) const {
        for (int i : {DelayMix, ChorusMix, Tremolo, AutoPan})
            if (p[i] || values[i - DelayMix])
                return true;
        return false;
    }
    void process(float &l, float &r, const float *p) {
        auto follow = [&](float &v, float target) {
            float next = mix(v, target, smooth);
            v = next == v || std::abs(next - target) < 1.e-6f ? target : next;
            return v;
        };
        auto amount = [&](int i) { return follow(values[i - DelayMix], .01f * p[i]); };
        if (float depth = amount(ChorusMix)) {
            widening = true;
            float offset = rate * .005f * amount(ChorusDepth) * sweep.advance();
            float centre = .014f * rate;
            auto a = chorus.tap(centre + offset), b = chorus.tap(centre - offset);
            chorus.push({l, r});
            l = mix(l, a.l, .5f * depth);
            r = mix(r, b.r, .5f * depth);
        } else if (widening) {
            chorus.clear();
            widening = false;
        }
        if (float depth = amount(Tremolo)) {
            float gain = 1 - .5f * depth * (1 - pulse.advance());
            l *= gain;
            r *= gain;
        }
        if (float depth = amount(AutoPan)) {
            float pos = depth * pan.advance();
            l *= std::sqrt(1 - pos);
            r *= std::sqrt(1 + pos);
        }
        if (float wet = amount(DelayMix)) {
            echoing = true;
            Stereo repeat = time.get(delay);
            float pole = follow(values[DelayHigh - DelayMix], cutoff);
            float feedback = amount(Feedback);
            float ping = follow(values[PingPong - DelayMix], p[PingPong]);
            low(tone.l, repeat.l, pole);
            low(tone.r, repeat.r, pole);
            Stereo echo = tone;
            if (follow(lowMix, p[DelayLow] > 0 ? 1.f : 0.f)) {
                follow(lowPole, lowTarget);
                echo.l -= lowMix * low(bass.l, echo.l, lowPole);
                echo.r -= lowMix * low(bass.r, echo.r, lowPole);
            } else {
                bass = {};
                lowPole = lowTarget;
            }
            Stereo input{l + feedback * echo.l, r + feedback * echo.r};
            if (ping) {
                // In ping-pong the second lane always gets the first echo.
                // Feedback recirculates complete pairs. Width only pans the return.
                Stereo pair{.5f * (l + r) + feedback * echo.r, echo.l};
                input = mix(input, pair, ping);
                float mid = .5f * (echo.l + echo.r);
                float side = .5f * (echo.l - echo.r) * follow(width, p[PingWidth] * .01f);
                echo = mix(echo, {mid + side, mid - side}, ping);
            } else
                width = p[PingWidth] * .01f;
            delay.push(input);
            l += wet * echo.l;
            r += wet * echo.r;
        } else if (echoing) {
            delay.clear();
            tone = bass = {};
            echoing = false;
        }
    }
};

// Two overlapping grains read at twice the input rate. The delay decreases
// by one sample per frame, and the head wraps at zero window weight.
struct Octave {
    struct Channel {
        History<float> buffer;
        float phase = 0, span = 0, step = 0, lp = 0, filtered = 0;
        void prepare(float length) {
            span = length;
            step = 1 / span;
            buffer.prepare(int(span) + 4);
        }
        void clear() {
            buffer.clear();
            phase = lp = filtered = 0;
        }
        float process(float x, float pole) {
            buffer.push(low(filtered, low(lp, x, pole), pole));
            float other = phase < .5f ? phase + .5f : phase - .5f;
            float a = buffer.tap(2 + span * (1 - phase)), b = buffer.tap(2 + span * (1 - other));
            float w = 1 - std::abs(phase * 2 - 1);
            phase += step;
            if (phase >= 1)
                phase -= 1;
            return mix(b, a, w * w * (3 - 2 * w));
        }
    } left, right;
    float pole = 0;
    void prepare(float rate) {
        // Different window lengths keep the grain repeats out of sync.
        left.prepare(rate * .109f);
        right.prepare(rate * .137f);
        pole = 1 - std::exp(-twoPi * std::min(2600.f, .10f * rate) / rate);
    }
    void clear() {
        left.clear();
        right.clear();
    }
    Stereo process(float l, float r) { return {left.process(l, pole), right.process(r, pole)}; }
};

class Reverb {
    // Delay lengths at 48 kHz, decay time in seconds, damping frequency,
    // reflected level, diffusion, modulation excursion in ms and input trim.
    struct Profile {
        int lengths[8];
        float decay, hz, early, diffuse, motion, trim;
    };
    static constexpr Profile spaces[] = {
        {{1327, 1553, 1747, 2017, 2237, 2539, 2797, 3163}, 1.35f, 4700, 0, 0, 0, 1},
        {{359, 433, 557, 619, 743, 877, 983, 1123}, .55f, 6300, .54f, .36f, .04f, 1.04f},
        {{547, 673, 797, 1013, 1193, 1319, 1483, 1637}, .94f, 3550, .72f, .41f, .09f, .95f},
        {{1559, 1867, 2251, 2647, 3167, 3511, 4001, 4493}, 2.75f, 4950, .36f, .62f, .34f, .82f},
        {{683, 787, 947, 1069, 1217, 1399, 1523, 1637}, 1.95f, 9700, .08f, .70f, .19f, .82f},
        {{823, 1021, 1289, 1511, 1777, 1913, 2179, 2381}, 1.68f, 6800, .57f, .54f, .12f, .81f},
        {{2111, 2531, 3011, 3517, 3989, 4523, 5171, 6011}, 5.1f, 3050, .52f, .67f, .23f, .69f},
        {{1789, 2221, 2677, 3169, 3659, 4027, 4657, 5101}, 7.4f, 3000, .13f, .65f, .76f, .55f},
        {{1321, 1657, 2081, 2477, 2969, 3517, 3833, 4159}, 5.7f, 3650, .13f, .65f, .73f, .52f}};
    static_assert(std::size(spaces) == std::size(reverbNames));
    struct Line {
        History<float> history, scatter;
        int distance = 0;
        float diffuse(float x) {
            float y = scatter.read(distance) - .56f * x;
            scatter.push(clean(x + .56f * y));
            return y;
        }
        Oscillator lfo;
        Tap length;
        float lp = 0, feedback = 0, target = 0;
    } lines[8];
    struct Diffuser {
        History<Stereo> history;
        int length = 0;
        Stereo process(Stereo x, float g) {
            Stereo z = history.read(length);
            Stereo y{z.l - g * x.l, z.r - g * x.r};
            history.push({clean(x.l + g * y.l), clean(x.r + g * y.r)});
            return y;
        }
    } spread[4];
    // An orthogonal Hadamard matrix sends equal energy to all eight lines.
    static void hadamard(float (&a)[8]) {
        for (int step = 1; step < 8; step *= 2)
            for (int base = 0; base < 8; base += 2 * step)
                for (int i = base; i < base + step; ++i) {
                    float x = a[i], y = a[i + step];
                    a[i] = x + y;
                    a[i + step] = x - y;
                }
    }
    struct Settings {
        float denseMix = 0;
        float cutAmount = 0, scatter = 1, front = 1, alpha = 0, trim = 0, early = 0, diffuse = 0, motion = 0,
              lowCut = 0, highCut = 1, width = 1, shimmer = 0;
        void approach(const Settings &t, float step) {
            denseMix = mix(denseMix, t.denseMix, step);
            cutAmount = mix(cutAmount, t.cutAmount, step);
            scatter = mix(scatter, t.scatter, step);
            front = mix(front, t.front, step);
            alpha = mix(alpha, t.alpha, step);
            trim = mix(trim, t.trim, step);
            early = mix(early, t.early, step);
            diffuse = mix(diffuse, t.diffuse, step);
            motion = mix(motion, t.motion, step);
            lowCut = mix(lowCut, t.lowCut, step);
            highCut = mix(highCut, t.highCut, step);
            width = mix(width, t.width, step);
            shimmer = mix(shimmer, t.shimmer, step);
        }
    } now, target;
    History<Stereo> input, reflections;
    Tap walls[4];
    Tap pre;
    Octave octave;
    Stereo bass{}, treble{};
    float rate = 48000;
    int ramp = 0, fade = 0, retuning = 0;
    bool running = false;
    void clear() {
        for (auto &d : lines) {
            d.history.clear();
            d.scatter.clear();
            d.lp = 0;
        }
        for (auto &stage : spread)
            stage.history.clear();
        input.clear();
        reflections.clear();
        octave.clear();
        bass = treble = {};
        running = false;
    }

  public:
    void prepare(float sr) {
        rate = sr;
        fade = std::max(1, int(rate * .035f));
        input.prepare(int(.251f * rate));
        pre.prepare(rate);
        octave.prepare(rate);
        reflections.prepare(int(.15f * rate));
        for (auto &wall : walls)
            wall.prepare(rate);
        for (int i = 0; i < 8; ++i) {
            auto &d = lines[i];
            d.history.prepare(int(.24f * rate) + 4);
            constexpr int samples[] = {173, 337, 211, 457, 283, 149, 389, 239};
            d.distance = int(std::round(samples[i] * rate / 48000)) | 1;
            d.scatter.prepare(d.distance);
            d.length.prepare(rate);
            d.lfo.tune(.19f + .087f * i, rate);
        }
        constexpr float paths[] = {.00317f, .00493f, .00737f, .01121f};
        for (int i = 0; i < 4; ++i) {
            spread[i].length = std::max(1, int(rate * paths[i]));
            spread[i].history.prepare(spread[i].length);
        }
    }
    void update(const float *p, bool idle) {
        int mode = int(p[VerbType]);
        const Profile &v = spaces[mode];
        idle = idle || !running;
        float decay = v.decay * (p[VerbDecay] * .01f);
        float size = p[VerbSize] * .01f;
        pre.set(1 + .001f * rate * p[PreDelay], idle);
        for (int i = 0; i < 8; ++i) {
            auto &d = lines[i];
            int length = int(std::round(v.lengths[i] * rate * size / 48000)) | 1;
            d.length.set(float(length), idle);
            d.target = std::exp(-6.908f * length / (rate * decay));
            if (idle)
                d.feedback = d.target;
        }
        constexpr float paths[] = {.42f, .61f, .85f, 1.14f};
        for (int i = 0; i < 4; ++i)
            walls[i].set(std::max(1.f, paths[i] * v.lengths[0] * rate * size / 48000), idle);
        target.denseMix = mode == 7 || mode == 8 ? 1.f : 0.f;
        target.alpha = 1 - std::exp(-twoPi * v.hz / rate);
        target.trim = v.trim;
        target.diffuse = mode ? v.diffuse * p[Diffusion] / (24 + .6f * p[Diffusion])
                              : std::max(0.f, (p[Diffusion] - 60) * .02f);
        target.scatter = mode ? 1.f : std::min(1.f, p[Diffusion] / 60);
        target.early = mode ? v.early * p[Early] / 35 : std::max(0.f, (p[Early] - 35) * .014f);
        target.front = mode ? 1.f : std::min(1.f, p[Early] / 35);
        // Slight drift breaks up static resonances in long tails.
        float excursion = p[VerbMod] * .032f + .78f * target.denseMix;
        target.motion = rate * .001f * (mode ? v.motion : .36f) * excursion;
        target.lowCut = 1 - std::exp(-twoPi * std::max(1.f, p[VerbLow]) / rate);
        target.cutAmount = p[VerbLow] > 0 ? 1.f : 0.f;
        target.highCut = p[VerbHigh] >= 20000 ? 1 : 1 - std::exp(-twoPi * p[VerbHigh] / rate);
        target.width = .01f * p[VerbWidth];
        target.shimmer = mode == 8 ? .018f * p[ShimmerLevel] : 0;
        ramp = idle ? 0 : fade;
        retuning = idle ? 0 : 2 * fade;
        if (idle)
            now = target;
    }
    void reset(const float *p) {
        clear();
        for (auto &d : lines) {
            d.lfo.x = 1;
            d.lfo.y = 0;
        }
        update(p, true);
    }
    Stereo process(float l, float r, const float *p, float wet) {
        if (wet < 1.e-6f && !p[Room]) {
            if (running)
                reset(p);
            return {};
        }
        running = true;
        if (ramp) {
            float step = 1.f / ramp;
            now.approach(target, step);
            for (auto &d : lines)
                d.feedback = mix(d.feedback, d.target, step);
            if (--ramp == 0) {
                if (!target.denseMix && now.denseMix)
                    for (auto &d : lines)
                        d.scatter.clear();
                if (!target.shimmer)
                    octave.clear();
                if (!target.diffuse)
                    for (auto &stage : spread)
                        stage.history.clear();
                now = target;
            }
        }
        input.push({l, r});
        Stereo x = pre.get(input);
        Stereo direct = x;
        // A parallel dry path keeps the attack present as diffusion rises.
        if (now.diffuse > 0) {
            for (auto &stage : spread)
                x = stage.process(x, now.diffuse);
            x = mix(direct, x, std::min(1.f, now.diffuse * 1.55f));
        }
        reflections.push(now.denseMix ? mix(direct, x, now.denseMix) : direct);
        if (now.shimmer) {
            Stereo up = octave.process(x.l, x.r);
            x.l += now.shimmer * up.l;
            x.r += now.shimmer * up.r;
        }
        float t[8], s = 0;
        // Stationary delay lines only need an integer read. Two tap fades
        // cover an in-flight transition and its most recent queued size.
        bool moving = retuning || now.motion;
        if (retuning)
            --retuning;
        for (int i = 0; i < 8; ++i) {
            auto &d = lines[i];
            float sample = moving ? d.length.get(d.history, now.motion * d.lfo.advance())
                                  : d.history.read(int(d.length.to));
            d.lp = clean(d.lp + now.alpha * (sample - d.lp));
            t[i] = now.denseMix ? mix(d.lp, d.diffuse(d.lp), now.denseMix) : d.lp;
            s += t[i];
        }
        // Orthogonal feedback preserves energy before damping. Per-line
        // attenuation accounts for the different round-trip times.
        float dense[8];
        if (now.denseMix) {
            std::copy_n(t, 8, dense);
            // Break the symmetry between the stereo input signs and the matrix rows.
            dense[1] = -dense[1];
            dense[3] = -dense[3];
            dense[4] = -dense[4];
            hadamard(dense);
            dense[0] = -dense[0];
            dense[5] = -dense[5];
            dense[6] = -dense[6];
        }
        s *= now.scatter;
        for (int i = 0; i < 8; ++i) {
            auto &d = lines[i];
            float back = t[i] - .25f * s;
            if (now.denseMix)
                back = mix(back, dense[i] * .35355339f, now.denseMix);
            d.history.push(d.feedback * back + (i & 1 ? x.r : x.l) * (i & 2 ? -.4f : .4f));
        }
        Stereo y{.5f * (now.front * (t[0] - t[1]) + t[5] - t[6]),
                 .5f * (now.front * (t[2] + t[3]) - t[4] - t[7])};
        if (now.early) {
            auto a = walls[0].get(reflections), b = walls[1].get(reflections);
            auto c = walls[2].get(reflections), d = walls[3].get(reflections);
            y.l += now.early * (.44f * a.l + .24f * b.r - .18f * c.l + .12f * d.r);
            y.r += now.early * (.45f * b.r + .22f * a.l + .16f * c.l - .14f * d.r);
        }
        if (now.cutAmount > 0) {
            y.l -= now.cutAmount * low(bass.l, y.l, now.lowCut);
            y.r -= now.cutAmount * low(bass.r, y.r, now.lowCut);
        } else
            bass = {};
        if (now.highCut < 1) {
            y.l = low(treble.l, y.l, now.highCut);
            y.r = low(treble.r, y.r, now.highCut);
        } else
            treble = y;
        if (now.width != 1) {
            float m = .5f * (y.l + y.r), d = .5f * (y.l - y.r) * now.width;
            y = {m + d, m - d};
        }
        return {y.l * now.trim, y.r * now.trim};
    }
};
} // namespace ambience
} // namespace bppiano
