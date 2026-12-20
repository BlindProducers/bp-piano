#pragma once
#include "Piano.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bppiano {
// Record and playback colour. The transport below handles pitch variation
// independently, so changing speed never transposes a sustained note.
class TapeDeck {
    struct Settings {
        float drive = 0, makeup = 1, compression = 0, tilt = 0, loss = 0, bandwidth = 1;
        float bump = 0, frequency = 0, depth = 0, events = 0, wear = 0, mix = 1;
        void approach(const Settings &to, float t) {
            auto step = [t](float &v, float target) { v += t * (target - v); };
            step(drive, to.drive);
            step(makeup, to.makeup);
            step(compression, to.compression);
            step(tilt, to.tilt);
            step(loss, to.loss);
            step(bandwidth, to.bandwidth);
            step(bump, to.bump);
            step(frequency, to.frequency);
            step(depth, to.depth);
            step(events, to.events);
            step(wear, to.wear);
            step(mix, to.mix);
        }
    } now, target;
    // Two 2x polyphase half-band stages. The first pair has a narrower
    // transition band because it borders the audible range. Each branch
    // uses first-order all-pass sections with complementary phase.
    struct AllPass {
        float z = 0;
        float run(float x, float a) {
            float y = a * x + z;
            z = x - a * y;
            if (std::abs(z) < 1.e-20f)
                z = 0;
            return y;
        }
    };
    struct Outer {
        AllPass a, b, c, d, e, f;
        float even(float x) { return e.run(c.run(a.run(x, .04504882f), .33805092f), .71297927f); }
        float odd(float x) { return f.run(d.run(b.run(x, .16763898f), .52594032f), .90001313f); }
    };
    struct Saturator {
        Outer up, down;
        AllPass evenUp, oddUp, evenDown, oddDown;
        static float shape(float x, float drive) {
            float a = x * drive;
            return x / std::sqrt(1 + a * a);
        }
        float inner(float x, float drive) {
            constexpr float a = .13386547f, b = .57838f;
            float even = shape(evenUp.run(x, a), drive);
            float odd = shape(oddUp.run(x, b), drive);
            return .5f * (evenDown.run(odd, a) + oddDown.run(even, b));
        }
        float process(float x, float drive) {
            float even = inner(up.even(x), drive);
            float odd = inner(up.odd(x), drive);
            return .5f * (down.even(odd) + down.odd(even));
        }
    };
    struct Channel {
        Saturator saturation;
        bool driven = false;
        float dc = 0, colour = 0, low = 0, soft = 0;
        float band = 0, bass = 0, dark = 0;
        static float filter(float &state, float x, float pole) {
            state += pole * (x - state);
            if (std::abs(state) < 1.e-20f)
                state = 0;
            return state;
        }
        float record(float x, const Settings &s, float tonePole, float dcPole) {
            x += s.tilt * (x - filter(colour, x, tonePole));
            if (s.drive > 0) {
                driven = true;
                float wet = saturation.process(x, s.drive);
                wet -= filter(dc, wet, dcPole);
                x += std::min(1.f, s.drive) * (wet - x);
            } else if (driven) {
                saturation = {};
                dc = 0;
                driven = false;
            }
            return x * s.makeup;
        }
        float playback(float x, const Settings &s, float drop, float dropPole) {
            // A broad band-pass follows head speed. Integrator states
            // remain continuous while the resonant frequency changes.
            float g = s.frequency;
            float b = (band + g * (x - bass)) / (1 + g * (g + .8f));
            float a = bass + g * b;
            band = 2 * b - band;
            bass = 2 * a - bass;
            if (std::abs(band) + std::abs(bass) < 1.e-20f)
                band = bass = 0;
            x += .8f * s.bump * b;
            float filtered = filter(soft, filter(low, x, s.bandwidth), s.bandwidth);
            x += s.loss * (filtered - x);
            // Loss of tape contact attenuates the treble first.
            float muffled = filter(dark, x, dropPole);
            return x + drop * (.52f * (1 - drop) * muffled - x);
        }
    } left, right;
    float rate = 48000, attack = 0, release = 0, tonePole = 0, dcPole = 0, dropPole = 0;
    float envelope = 0, dropPosition = 0, dropStep = 0, dropStrength = 0;
    uint32_t seed = 0;
    int ramp = 0, length = 0;
    bool colour = false;
    float pole(float hz) const { return 1 - std::exp(-6.2831853f * hz / rate); }
    float random() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) * (1.f / 16777216);
    }
    float dropout() {
        if (dropPosition >= 1) {
            if (now.events <= 0 || !now.depth || random() >= now.events)
                return 0;
            dropPosition = 0;
            dropStep = 1 / (rate * (.009f + (.029f + .065f * now.wear) * random()));
            dropStrength = .55f + .45f * random();
        }
        float t = 4 * dropPosition * (1 - dropPosition);
        dropPosition += dropStep;
        return t * t * now.depth * dropStrength;
    }
    void clear() {
        left = right = {};
        envelope = 0;
        dropPosition = 1;
    }

  public:
    void prepare(float sr) {
        rate = sr;
        length = std::max(1, int(.018f * rate));
        attack = 1 - std::exp(-1.f / (.004f * rate));
        release = 1 - std::exp(-1.f / (.105f * rate));
        tonePole = pole(1850);
        dropPole = pole(680);
        dcPole = pole(8);
    }
    void update(const float *p, bool idle) {
        int speed = int(p[TapeSpeed]);
        float slow = std::max(0.f, (2 - speed) * .5f);
        float age = .01f * p[TapeAge], cassette = .01f * p[Cassette];
        float bias = p[Bias] * .01f, hot = p[Saturation] * .01f;
        float density = p[DropoutDensity] * .01f;
        target.wear = std::min(1.f, age + .5f * cassette);
        target.drive = (4.6f * hot * hot + 1.4f * cassette + .42f * age) * (1 - .25f * bias);
        target.compression = std::min(1.f, .01f * p[Compression] + .23f * cassette);
        target.makeup = 1 + .055f * target.drive + .16f * target.compression;
        target.tilt = -.54f * bias + (speed == 3 ? .14f : 0);
        target.loss = std::min(.99f, .86f * slow + .86f * cassette + .96f * age);
        float cutoff = 14000 / (1 + slow * 1.7f + 2.5f * cassette + 3.8f * age);
        target.bandwidth = pole(cutoff);
        target.frequency = std::tan(3.14159265f * (36 + 2.6f * tapeSpeeds[speed]) / rate);
        target.bump = .009f * p[HeadBump];
        target.depth = .01f * p[DropoutDepth];
        target.events = 10 * density * density / rate;
        target.mix = p[TapeMix] * .01f;
        colour = target.drive || target.compression || target.tilt || target.loss || target.bump ||
                 (target.depth && target.events);
        if (idle) {
            now = target;
            ramp = 0;
            clear();
        } else
            ramp = length;
    }
    void reset(const float *p) {
        seed = 0xab738921u;
        update(p, true);
    }
    bool enabled() const { return ramp || (colour && now.mix); }
    float mix() const { return now.mix; }
    void advance() {
        if (ramp) {
            now.approach(target, 1.f / ramp);
            if (--ramp == 0) {
                now = target;
                if (!enabled())
                    clear();
            }
        }
    }
    void process(float &l, float &r) {
        advance();
        if (!enabled())
            return;
        float peak = std::max(std::abs(l), std::abs(r));
        envelope += (peak - envelope) * (peak > envelope ? attack : release);
        if (envelope < 1.e-20f)
            envelope = 0;
        float gain = 1 / (1 + now.compression * 1.65f * std::max(0.f, envelope - .095f));
        float drop = dropout();
        l = left.playback(left.record(l * gain, now, tonePole, dcPole), now, drop, dropPole);
        r = right.playback(right.record(r * gain, now, tonePole, dcPole), now, drop, dropPole);
    }
};

class Tape {
    // Both channels follow the same moving read head.
    struct Oscillator {
        double x, y, a, b;
        void start(double phase) {
            x = std::cos(phase);
            y = std::sin(phase);
        }
        void tune(double rate, double hz) {
            double angle = 6.283185307179586 * hz / rate;
            a = std::cos(angle);
            b = std::sin(angle);
        }
        float advance() {
            double next = a * x - b * y;
            y = b * x + a * y;
            x = next;
            return float(y);
        }
    };
    Oscillator slow[2], fast[3];
    struct Frame {
        float l, r;
    };
    std::vector<Frame> history;
    int write = 0, filled = 0;
    float rate = 48000, wow = 0, flutter = 0, smooth = 0;
    float wowTarget = 0, flutterTarget = 0, variation = 0;
    Frame read(int delay) const {
        if (delay >= filled)
            return {};
        int i = write - delay;
        return history[i < 0 ? i + int(history.size()) : i];
    }
    static float cubic(float a, float b, float c, float d, float t) {
        return b + .5f * t * ((c - a) + t * ((2 * a - 5 * b + 4 * c - d) + t * (3 * (b - c) + d - a)));
    }

  public:
    void prepare(float sr) {
        rate = sr;
        history.resize(int(.014f * sr) + 6);
        smooth = 1 - std::exp(-8.f / sr);
    }
    void update(const float *p, bool idle, int changed = Count) {
        // Keep the modulation phase when changing speed. Shorten the
        // excursion at higher rates to limit the pitch swing.
        if (changed == Count || changed == WowRate) {
            double w = p[WowRate];
            slow[0].tune(rate, w);
            slow[1].tune(rate, w * 1.03 / .57);
        }
        if (changed == Count || changed == FlutterRate) {
            double f = p[FlutterRate];
            fast[0].tune(rate, f);
            fast[1].tune(rate, f * 8.87 / 5.43);
            fast[2].tune(rate, f * 13.31 / 5.43);
        }
        wowTarget = p[Wow] * .01f * std::min(2.5f, .57f / p[WowRate]);
        flutterTarget = p[Flutter] * .01f * (5.43f / p[FlutterRate]);
        if (idle) {
            wow = wowTarget;
            flutter = flutterTarget;
            variation = p[Irregularity] * .02f;
        }
    }
    void reset(const float *p) {
        write = filled = 0;
        slow[0].start(0);
        slow[1].start(1.3);
        fast[0].start(.2);
        fast[1].start(2.1);
        fast[2].start(4.);
        update(p, true);
    }
    bool enabled(const float *p, bool wet) {
        if (!wet) {
            filled = 0;
            return false;
        }
        if (!p[Wow] && wow < 1.e-6f)
            wow = 0;
        if (!p[Flutter] && flutter < 1.e-6f)
            flutter = 0;
        if (p[Wow] || p[Flutter] || wow || flutter)
            return true;
        filled = 0;
        return false;
    }
    void process(float &l, float &r, const float *p) {
        wow += smooth * (wowTarget - wow);
        flutter += smooth * (flutterTarget - flutter);
        variation += smooth * (p[Irregularity] * .02f - variation);
        float drift = slow[0].advance();
        drift += variation * .29f * (slow[1].advance() - drift);
        float ripple = fast[0].advance();
        ripple += variation * (.30f * (fast[1].advance() - ripple) + .15f * (fast[2].advance() - ripple));
        float delay = rate * (.0024f * wow * (1 + drift) + .000185f * flutter * (1 + ripple));
        int n = int(delay);
        float t = delay - n;
        history[write] = {l, r};
        filled = std::min(filled + 1, int(history.size()));
        Frame b = read(n), c = read(n + 1);
        if (n == 0) {
            l += t * (c.l - l);
            r += t * (c.r - r);
        } else {
            Frame a = read(n - 1), d = read(n + 2);
            l = cubic(a.l, b.l, c.l, d.l, t);
            r = cubic(a.r, b.r, c.r, d.r, t);
        }
        if (++write == int(history.size()))
            write = 0;
    }
};

class SurfaceNoise {
    struct Filter {
        float z = 0;
        float low(float in, float pole) {
            z += pole * (in - z);
            if (std::abs(z) < 1.e-20f)
                z = 0;
            return z;
        }
        float high(float in, float pole) { return in - low(in, pole); }
    };
    struct Band {
        float pole = 0, gain = 0;
        void approach(Band target, float step) {
            pole += step * (target.pole - pole);
            gain += step * (target.gain - gain);
        }
    };
    struct Channel {
        Filter tape1, tape2, tapeBass, hiss1, hiss2, groove, tick, tip, body, cut;
        float tape(float white, Band b, float emphasis) {
            float soft = tape2.low(tape1.low(white, b.pole), b.pole);
            return b.gain * (soft - .82f * tapeBass.low(soft, emphasis));
        }
        float hiss(float white, Band b, float mid) {
            float soft = hiss2.low(hiss1.low(white, b.pole), b.pole);
            return b.gain * (soft + .85f * groove.low(soft, mid));
        }
        float impulse(float in, Band b, float low, float size) {
            float edge = tip.low(tick.low(in, b.pole), b.pole);
            return b.gain * (edge + size * body.low(edge, low));
        }
    };
    Channel left, right;
    float tape = 0, hiss = 0, crackle = 0, envelope = 0, gate = 0, burst = 0;
    double sweep = 0;
    float drift = 0, driftTarget = 0, pan = 0;
    int untilDrift = 0;
    float dt, smooth, release, cluster, emphasis, mid, body, driftSpeed;
    float cut = 0, cutTarget = 0, density = 0, size = 0;
    Band tapeBand, hissBand, tickBand, tapeTarget, hissTarget, tickTarget;
    uint32_t airSeed, dustSeed, tapeSeed;
    static float random(uint32_t &seed) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return float(seed >> 8) / 16777216.f;
    }
    float pole(float hz) const { return 1 - std::exp(-6.2831853f * hz * dt); }
    // Correct for the energy bandwidth of two cascaded one-pole filters.
    Band band(float hz, float gain) const {
        float a = pole(hz), b = 1 - a;
        float power = a * (1 + b * b) / ((1 + b) * (1 + b) * (1 + b));
        return {a, gain / std::sqrt(power)};
    }
    void silence() {
        left = right = {};
        tape = hiss = crackle = envelope = gate = burst = 0;
    }

  public:
    void prepare(float rate) {
        dt = 1 / rate;
        smooth = pole(11);
        release = std::exp(-5 * dt);
        cluster = std::exp(-42 * dt);
        emphasis = pole(1100);
        mid = pole(490);
        body = pole(710);
        driftSpeed = pole(2);
    }
    void update(const float *p, bool idle, int changed = Count) {
        if (changed == Count || changed == TapeTone)
            tapeTarget = band(1900 * std::exp2(.028f * p[TapeTone]), .039f);
        if (changed == Count || changed == HissTone)
            hissTarget = band(850 * std::exp2(.038f * p[HissTone]), .024f);
        if (changed == Count || changed == CrackleTone) {
            float a = pole(1200 * std::exp2(.036f * p[CrackleTone]));
            tickTarget = {a, .19f / a};
        }
        if (changed == Count || changed == NoiseCut)
            cutTarget = pole(p[NoiseCut]);
        if (idle) {
            tapeBand = tapeTarget;
            hissBand = hissTarget;
            tickBand = tickTarget;
            cut = cutTarget;
            density = p[Density] * .01f;
            size = p[PopSize] * .01f;
        }
    }
    void reset(const float *p) {
        silence();
        airSeed = 0x5ba4ce21u;
        dustSeed = 0x9a63bf01u;
        tapeSeed = 0xecc21f8bu;
        sweep = drift = driftTarget = pan = 0;
        untilDrift = 0;
        update(p, true);
    }
    bool audible() const { return gate > 1.e-6f; }
    bool enabled(const float *p, bool tapeOn) {
        if (!p[Hiss] && !p[Crackle] && (!tapeOn || !p[TapeNoise]) &&
            (!audible() || (hiss < 1.e-6f && crackle < 1.e-6f && tape < 1.e-6f))) {
            if (hiss || crackle || tape)
                silence();
            return false;
        }
        if ((!tapeOn || !p[TapeNoise]) && tape < 1.e-6f)
            tape = 0;
        if (!p[Hiss] && hiss < 1.e-6f)
            hiss = 0;
        if (!p[Crackle] && crackle < 1.e-6f)
            crackle = burst = 0;
        return true;
    }
    void process(float &l, float &r, const float *p, float mix) {
        tape += smooth * ((mix ? p[TapeNoise] * .01f : 0.f) - tape);
        hiss += smooth * (p[Hiss] * .01f - hiss);
        crackle += smooth * (p[Crackle] * .01f - crackle);
        cut += smooth * (cutTarget - cut);
        envelope = std::max(envelope * release, std::max(std::abs(l), std::abs(r)));
        if (envelope < 1.e-20f)
            envelope = 0;
        const float follow = p[Follow] * .01f;
        const float target = (1.f - follow) + follow * std::min(1.f, 55 * envelope);
        gate += smooth * (target - gate);
        if (gate < 1.e-20f)
            gate = 0;
        float a = 0, b = 0;
        if (tape > 1.e-6f) {
            tapeBand.approach(tapeTarget, smooth);
            if (untilDrift-- <= 0) {
                driftTarget = random(tapeSeed) - .5f;
                untilDrift = int((.06f + .14f * random(tapeSeed)) / dt);
            }
            drift += driftSpeed * (driftTarget - drift);
            float amount = mix * tape * tape * (1 + .36f * drift);
            float common = .6f * (random(tapeSeed) - .5f);
            a = amount * left.tape(common + random(tapeSeed) - .5f, tapeBand, emphasis);
            b = amount * right.tape(common + random(tapeSeed) - .5f, tapeBand, emphasis);
        }
        // A worn patch passes the stylus once per revolution at 33 1/3 RPM.
        sweep += dt / 1.8;
        if (sweep >= 1)
            sweep -= 1;
        float patch = std::max(0.f, 1 - std::abs(float(sweep) - .5f) * 9);
        patch *= patch;
        if (hiss > 1.e-6f) {
            hissBand.approach(hissTarget, smooth);
            float common = random(airSeed) - .5f;
            float amount = hiss * hiss * (1 + .23f * patch);
            a += amount * left.hiss(common + random(airSeed) - .5f, hissBand, mid);
            b += amount * right.hiss(common + random(airSeed) - .5f, hissBand, mid);
        }
        if (crackle > 1.e-6f) {
            tickBand.approach(tickTarget, smooth);
            size += smooth * (p[PopSize] * .01f - size);
            density += smooth * (p[Density] * .01f - density);
            burst *= cluster;
            if (burst < 1.e-8f)
                burst = 0;
            float impulse = 0;
            float events = (1.5f + 105 * density * density) * (1 + 1.6f * patch) + burst * 115;
            if (random(dustSeed) < dt * events) {
                float strength = random(dustSeed);
                float peak = strength * strength * strength;
                impulse = (.045f + peak * (.35f + size)) * (random(dustSeed) < .5f ? -1.f : 1.f);
                pan = .75f * (2 * random(dustSeed) - 1);
                if (strength > .84f)
                    burst = 1;
            }
            float level = crackle * (.5f + .5f * crackle);
            a += level * left.impulse(impulse * (1 - pan), tickBand, body, 1.9f * size);
            b += level * right.impulse(impulse * (1 + pan), tickBand, body, 1.9f * size);
        }
        l += gate * left.cut.high(a, cut);
        r += gate * right.cut.high(b, cut);
    }
};
} // namespace bppiano
