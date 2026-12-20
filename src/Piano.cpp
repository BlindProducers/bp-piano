#include "Piano.h"
#include "Vector.h"
#include "Effects.h"
#include "Ambience.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "BinaryData.h"
namespace bppiano {
namespace {
using std::clamp;
constexpr double tau = 6.283185307179586;
constexpr int block = 64;
float sum(Vec v) { return (v[0] + v[1]) + (v[2] + v[3]); }
float lerp(float a, float b, float x) { return a + (b - a) * x; }
float square(float x) { return x * x; }
float bassAmount(int k) { return clamp((59 - k) / 30.f, 0.f, 1.f); }
float shortScale(int k, Instrument model) {
    if (model == Instrument::Grand)
        return 1;
    return 1 + (model == Instrument::Felt ? .44f : .76f) * square(bassAmount(k)) + .065f;
}
// Keep the host ranges and the 100% reference point fixed. In wide mode
// both maxima reach the equivalent of 350% on both controls.
float tuningAmount(const float *p, Control id) {
    float v = p[id];
    return p[WideTuning] && v > 100.f ? 100.f + (v - 100.f) * (id == Stretch ? 5.f : 2.5f) : v;
}
float stretch(int k, Instrument model) {
    constexpr float cents[] = {-21, -18, -15, -11, -9,  -7, -5, -4, -3,   -2.5, -2, -1.7, -1.3, -1, -.7,
                               -.4, 0,   1.3, 2.7, 4.2, 6,  8,  10, 12.5, 15,   18, 22,   28,   35, 43};
    int i = (k - 21) / 3;
    float base = lerp(cents[i], cents[std::min(i + 1, 29)], (k - 21) % 3 / 3.f);
    if (model == Instrument::Grand)
        return base;
    float pin = std::sin(k * 1.723f) + .47f * std::sin(k * .43f) - .31f * std::sin(k * 3.13f);
    float amount = model == Instrument::Felt ? .58f : 2.45f;
    return base - 5.2f * square(bassAmount(k)) + (k == 69 ? 0.f : pin * amount);
}
// 16 velocity knots for the two complex microphone gains of one resonator.
struct Mode {
    float hz, loss, h, reL[16], imL[16], reR[16], imR[16];
};
struct AttackMode {
    float hz, loss, delay, scale;
    int16_t reL[16], imL[16], reR[16], imR[16];
};
static_assert(sizeof(Mode) == 268 && sizeof(AttackMode) == 144);
constexpr int attackRate = 44100, attackLength = 6144, maxAttackModes = 448;
static_assert(attackLength % block == 0);
struct Arrival {
    Vec x, y, a, b;
    float start, rise;
    int first, full, end;
    void prepare(const AttackMode *m) {
        double onset = double(m->delay) * attackRate;
        start = onset;
        first = int(std::ceil(onset));
        double lag = (first - onset) / attackRate;
        double decay = std::exp(-double(m->loss) / attackRate);
        rise = 1 / std::min(.004 * attackRate, .62 * attackRate / m->loss);
        full = int(std::ceil(start + 1 / rise));
        end = first + int(std::ceil(11. * attackRate / m->loss));
        for (int i = 0; i < 4; ++i) {
            double omega = tau * m[i].hz, level = m[i].scale * std::exp(-m->loss * lag);
            x[i] = level * std::cos(omega * lag);
            y[i] = level * std::sin(omega * lag);
            a[i] = decay * std::cos(omega / attackRate);
            b[i] = decay * std::sin(omega / attackRate);
        }
    }
};
struct Key {
    int32_t count, attackCount;
    float pitch, b, corr[15], rms[16];
    Mode modes[160];
    float spread[160]{};
    // Group slow poles around each partial. Ignore short impact modes and
    // unrelated resonances so that tuning stays centred on the struck key.
    void prepareUnisons() {
        double energy[160]{};
        for (int i = 0; i < count; ++i) {
            const Mode &m = modes[i];
            if (m.h < 1 || m.loss > 6.)
                continue;
            double nominal = pitch * m.h * std::sqrt((1 + b * m.h * m.h) / (1 + b));
            if (std::abs(m.hz - nominal) > .007 * nominal)
                continue;
            for (int j = 0; j < 16; ++j)
                energy[i] += square(m.reL[j]) + square(m.imL[j]) + square(m.reR[j]) + square(m.imR[j]);
            energy[i] /= m.loss;
        }
        for (int i = 0; i < count; ++i) {
            if (energy[i] == 0)
                continue;
            double weight = 0, total = 0;
            for (int j = 0; j < count; ++j) {
                if (modes[j].h != modes[i].h)
                    continue;
                total += energy[j] * modes[j].hz;
                weight += energy[j];
            }
            float limit = std::min(3.f, .002f * modes[i].hz);
            spread[i] = clamp(float(modes[i].hz - total / weight), -limit, limit);
        }
    }
    AttackMode attacks[maxAttackModes];
    Arrival arrivals[maxAttackModes / 4];
};
struct Bank {
    float velocity[16];
    Key key[30];
    float tail[attackLength];
    Bank() {
        constexpr int start = attackRate / 20;
        for (int i = 0; i < attackLength; ++i)
            tail[i] = square(std::cos((tau / 4) * std::max(0, i - start) / (attackLength - 1 - start)));
        auto p = BinaryData::Modes_bin;
        auto get = [&](void *d, size_t n) {
            std::memcpy(d, p, n);
            p += n;
        };
        get(velocity, sizeof velocity);
        for (auto &k : key) {
            get(&k.count, 4);
            get(&k.attackCount, 4);
            get(&k.pitch, 4);
            get(&k.b, 4);
            get(k.corr, sizeof k.corr);
            get(k.rms, sizeof k.rms);
            get(k.modes, k.count * sizeof(Mode));
            k.prepareUnisons();
            get(k.attacks, k.attackCount * sizeof(AttackMode));
            for (int i = 0; i < k.attackCount; i += 4)
                k.arrivals[i / 4].prepare(k.attacks + i);
        }
    }
};
const Bank &bank() {
    static const Bank b;
    return b;
}

// Unit mass impacting nonlinear felt, F = max(x,0)^2.5. Scaling the time axis
// by (K v^1.5)^(-1/3.5) gives the contact pulse at other speeds/stiffnesses.
struct Hammer {
    float spectrum[257];
    Hammer() {
        double x = 0, v = 1, force[512] = {};
        int n = 0;
        do {
            double f = std::pow(x, 2.5);
            force[n++] = f;
            v -= f * .01;
            x += v * .01;
        } while (x > 0 && n < 512);
        for (int i = 0; i <= 256; ++i) {
            double r = 0, q = 0;
            for (int j = 0; j < n; ++j) {
                double phase = tau * j * i / (64 * n);
                r += std::cos(phase) * force[j];
                q += std::sin(phase) * force[j];
            }
            // Finite floor accounts for dispersion of contact times across the felt.
            spectrum[i] = std::sqrt(.008 + .000025 * (r * r + q * q));
        }
    }
    float gain(float cycles) const {
        float a = std::min(255.99f, 64 * cycles);
        return lerp(spectrum[int(a)], spectrum[int(a) + 1], a - int(a));
    }
};
// Interpolate the measured stiffness in log space between recorded keys.
float stiffnessAt(int k) {
    int i = (k - 21) / 3;
    float a = bank().key[i].b, b = bank().key[std::min(i + 1, 29)].b;
    return a * std::pow(b / a, (k - 21) % 3 / 3.f);
}
struct Group {
    Vec x, y, a, b, l, m, r, s;
    float expiry;
};
// Match the single-group rounding on Apple silicon even when the compiler
// schedules two rotations together.
inline Vec rotateY(Vec a, Vec b, Vec x, Vec y) {
#if defined(__clang__) && defined(__aarch64__) && !defined(BP_PORTABLE_VECTOR)
    return __builtin_elementwise_fma(a, y, b * x);
#else
    return b * x + a * y;
#endif
}
// Interleave two independent recurrences so the next multiply need not wait
// for the previous one. Preserve the order of addition within each channel.
template <class State, class Poles>
inline void pairModes(State &g, State &h, const Poles &p, const Poles &q, int n, Vec *left, Vec *right) {
    Vec x = g.x, y = g.y, u = h.x, v = h.y;
    for (int i = 0; i < n; ++i) {
        Vec l = left[i] + (g.l * x - g.m * y);
        Vec r = right[i] + (g.r * x - g.s * y);
        left[i] = l + (h.l * u - h.m * v);
        right[i] = r + (h.r * u - h.s * v);
        Vec next = p.a * x - p.b * y;
        y = rotateY(p.a, p.b, x, y);
        x = next;
        next = q.a * u - q.b * v;
        v = rotateY(q.a, q.b, u, v);
        u = next;
    }
    g.x = x;
    g.y = y;
    h.x = u;
    h.y = v;
}
struct Attack {
    struct State {
        Vec x, y, l, m, r, s;
    };
    State states[maxAttackModes / 4];
    const Key *source;
    Stereo frames[block + 1];
    int generated, knot;
    float blend;
    void strike(const Key &key, int j, float t) {
        source = &key;
        generated = 0;
        knot = j;
        blend = t;
    }
    // Prepare each group on its first audible block. Many voices in a dense
    // run are stolen before their later hammer resonances arrive.
    void start(State &g, const Arrival &p, const AttackMode *m) const {
        g.x = p.x;
        g.y = p.y;
        for (int u = 0; u < 4; ++u) {
            g.l[u] = lerp(m[u].reL[knot], m[u].reL[knot + 1], blend);
            g.m[u] = lerp(m[u].imL[knot], m[u].imL[knot + 1], blend);
            g.r[u] = lerp(m[u].reR[knot], m[u].reR[knot + 1], blend);
            g.s[u] = lerp(m[u].imR[knot], m[u].imR[knot + 1], blend);
        }
    }
    // Advance only the resonances sounding in this slice of the strike.
    void advance() {
        Vec left[block] = {}, right[block] = {};
        for (int j = 0; j < source->attackCount / 4; ++j) {
            auto &p = source->arrivals[j];
            if (p.first >= generated + block || p.end <= generated)
                continue;
            auto &g = states[j];
            if (p.first >= generated)
                start(g, p, source->attacks + 4 * j);
            if (p.full <= generated && p.end >= generated + block && j + 1 < source->attackCount / 4) {
                const auto &q = source->arrivals[j + 1];
                if (q.first < generated && q.full <= generated && q.end >= generated + block) {
                    pairModes(g, states[j + 1], p, q, block, left, right);
                    ++j;
                    continue;
                }
            }
            Vec x = g.x, y = g.y;
            int first = std::max(p.first - generated, 0), end = std::min(p.end - generated, block);
            auto add = [&](int i, float envelope) {
                left[i] += envelope * (g.l * x - g.m * y);
                right[i] += envelope * (g.r * x - g.s * y);
                Vec next = p.a * x - p.b * y;
                y = rotateY(p.a, p.b, x, y);
                x = next;
            };
            int i = first;
            for (int limit = std::min(end, p.full - generated); i < limit; ++i) {
                float t = (generated + i - p.start) * p.rise;
                add(i, t * t * (3 - 2 * t));
            }
            for (; i < end; ++i)
                add(i, 1.f);
            g.x = x;
            g.y = y;
        }
        if (generated)
            frames[0] = frames[block];
        const float *window = bank().tail + generated;
        for (int i = 0; i < block; ++i) {
            float fade = window[i];
            frames[i + 1] = {sum(left[i]) * fade, sum(right[i]) * fade};
        }
        generated += block;
    }
    Stereo at(float position) {
        int i = int(position);
        if (i + 1 >= attackLength)
            return {};
        while (i + 1 >= generated)
            advance();
        // Keep the last frame of the previous block for interpolation.
        int j = i - generated + block + 1;
        float t = position - i;
        return {lerp(frames[j].l, frames[j + 1].l, t), lerp(frames[j].r, frames[j + 1].r, t)};
    }
};
// Each of the 30 groups of fitted modes has its own stereo bias. Measure
// right/left RMS over the first 80 ms at velocity 25 and average the dB
// ratios at 55, 80, 95 and 115 for the second anchor. Correct 95% of the
// difference from a linear -3.8 to +3.8 dB keyboard position, capped at
// 10 dB, with equal combined channel power before and after correction.
struct StrikeBalance {
    Stereo soft, normal;
};
constexpr StrikeBalance strikeBalance[][30] = {
    // Grand
    {{{0.99271f, 1.01821f}, {1.02869f, 0.94043f}}, {{0.96782f, 1.08757f}, {0.96516f, 1.09646f}},
     {{0.96162f, 1.10135f}, {0.99030f, 1.02168f}}, {{0.96936f, 1.07204f}, {0.99526f, 1.00970f}},
     {{0.98317f, 1.03440f}, {0.99086f, 1.01799f}}, {{0.98467f, 1.02920f}, {0.99387f, 1.01117f}},
     {{1.00665f, 0.98920f}, {1.00060f, 0.99900f}}, {{0.94833f, 1.10354f}, {0.95270f, 1.09260f}},
     {{1.01826f, 0.97479f}, {1.01323f, 0.98139f}}, {{0.88381f, 1.29818f}, {0.88067f, 1.31371f}},
     {{1.30692f, 0.81183f}, {1.27997f, 0.81985f}}, {{0.93821f, 1.09821f}, {0.94649f, 1.08189f}},
     {{1.09945f, 0.91402f}, {1.18646f, 0.86845f}}, {{1.53226f, 0.79394f}, {1.34002f, 0.82730f}},
     {{1.33593f, 0.83585f}, {1.35165f, 0.83238f}}, {{1.21807f, 0.87521f}, {1.23136f, 0.87087f}},
     {{1.83759f, 0.79341f}, {1.62677f, 0.80898f}}, {{1.23163f, 0.88286f}, {1.20254f, 0.89191f}},
     {{2.28779f, 0.79408f}, {2.13006f, 0.79829f}}, {{1.16961f, 0.91297f}, {1.17197f, 0.91216f}},
     {{1.74456f, 0.83170f}, {1.63912f, 0.83923f}}, {{0.84245f, 1.18376f}, {0.79705f, 1.30003f}},
     {{1.44833f, 0.87188f}, {1.73259f, 0.84717f}}, {{0.83614f, 1.16793f}, {0.80322f, 1.23519f}},
     {{0.75423f, 1.35374f}, {0.75174f, 1.36314f}}, {{0.76140f, 1.29852f}, {0.74219f, 1.36244f}},
     {{0.83601f, 1.13390f}, {0.76454f, 1.26433f}}, {{0.80487f, 1.16714f}, {0.77330f, 1.22338f}},
     {{0.78749f, 1.18102f}, {0.75341f, 1.24575f}}, {{0.82284f, 1.12185f}, {0.92761f, 1.03606f}}},
    // Vintage Upright
    {{{1.03230f, 0.93405f}, {1.04750f, 0.90928f}}, {{0.98639f, 1.03310f}, {0.98743f, 1.03039f}},
     {{0.98081f, 1.04518f}, {1.00126f, 0.99734f}}, {{0.99746f, 1.00515f}, {1.00743f, 0.98564f}},
     {{0.96454f, 1.08009f}, {0.96579f, 1.07672f}}, {{0.94555f, 1.12805f}, {0.94620f, 1.12603f}},
     {{0.99907f, 1.00156f}, {1.00102f, 0.99830f}}, {{0.94255f, 1.11883f}, {0.93994f, 1.12604f}},
     {{1.06019f, 0.92806f}, {1.04268f, 0.94597f}}, {{0.86842f, 1.38291f}, {0.86874f, 1.38089f}},
     {{1.12852f, 0.88571f}, {1.13463f, 0.88209f}}, {{0.91330f, 1.15609f}, {0.91257f, 1.15802f}},
     {{1.37524f, 0.81153f}, {1.34353f, 0.81861f}}, {{1.11857f, 0.90722f}, {1.09901f, 0.91869f}},
     {{1.30683f, 0.84279f}, {1.29861f, 0.84487f}}, {{1.04088f, 0.96488f}, {1.04749f, 0.95994f}},
     {{1.45651f, 0.82901f}, {1.36830f, 0.84381f}}, {{1.34545f, 0.85530f}, {1.30745f, 0.86334f}},
     {{2.28632f, 0.79411f}, {2.14074f, 0.79796f}}, {{1.17918f, 0.90974f}, {1.17894f, 0.90982f}},
     {{1.35835f, 0.87247f}, {1.25165f, 0.89425f}}, {{0.89537f, 1.09813f}, {0.84910f, 1.17076f}},
     {{1.37915f, 0.88123f}, {1.33135f, 0.88888f}}, {{0.91548f, 1.06450f}, {0.89457f, 1.08627f}},
     {{0.70805f, 1.60345f}, {0.70020f, 1.67193f}}, {{0.70672f, 1.53788f}, {0.70454f, 1.55252f}},
     {{0.88106f, 1.08284f}, {0.81405f, 1.16571f}}, {{0.79362f, 1.18541f}, {0.75878f, 1.25534f}},
     {{0.75344f, 1.24568f}, {0.74648f, 1.26171f}}, {{0.78065f, 1.17769f}, {0.86834f, 1.07778f}}},
    // Intimate Felt
    {{{0.99004f, 1.02527f}, {1.00037f, 0.99911f}}, {{0.96288f, 1.10434f}, {0.96309f, 1.10361f}},
     {{0.95325f, 1.13049f}, {0.95389f, 1.12814f}}, {{0.96504f, 1.08432f}, {0.98372f, 1.03536f}},
     {{0.96587f, 1.07650f}, {0.97705f, 1.04842f}}, {{0.95267f, 1.10669f}, {0.96962f, 1.06239f}},
     {{0.97150f, 1.05426f}, {0.96363f, 1.07205f}}, {{0.95432f, 1.08869f}, {0.95379f, 1.08996f}},
     {{0.96631f, 1.05765f}, {0.98722f, 1.01994f}}, {{0.88091f, 1.31250f}, {0.87822f, 1.32640f}},
     {{1.23416f, 0.83551f}, {1.20054f, 0.84901f}}, {{0.92821f, 1.11971f}, {0.94013f, 1.09430f}},
     {{1.06581f, 0.93770f}, {1.20520f, 0.86077f}}, {{1.91222f, 0.76206f}, {1.53425f, 0.79368f}},
     {{1.23599f, 0.86297f}, {1.32287f, 0.83888f}}, {{1.12594f, 0.91270f}, {1.14193f, 0.90508f}},
     {{1.75778f, 0.79845f}, {1.77683f, 0.79717f}}, {{1.32306f, 0.85992f}, {1.30771f, 0.86328f}},
     {{2.64843f, 0.83751f}, {2.63410f, 0.83297f}}, {{1.20235f, 0.90242f}, {1.21420f, 0.89891f}},
     {{1.39169f, 0.86704f}, {1.63900f, 0.83924f}}, {{0.86669f, 1.13987f}, {0.83104f, 1.20804f}},
     {{1.12062f, 0.94189f}, {1.52913f, 0.86299f}}, {{0.85137f, 1.14292f}, {0.85021f, 1.14472f}},
     {{0.74107f, 1.40725f}, {0.72361f, 1.49674f}}, {{0.77237f, 1.26807f}, {0.72596f, 1.43082f}},
     {{0.87422f, 1.08961f}, {0.81068f, 1.17111f}}, {{0.81178f, 1.15673f}, {0.77639f, 1.21713f}},
     {{0.82206f, 1.13207f}, {0.74566f, 1.26368f}}, {{0.80426f, 1.14424f}, {0.77892f, 1.18040f}}}};

struct Voice {
    Group modes[41]; // 160 fitted modes plus four companion partials.
    Attack attack;
    int groups, key, id, channel;
    bool active = false, held, latched;
    float age, amp, velocity, timeScale, impact, damper, estimate, stop, release;
    double position;
    Stereo balance, lp, last, contactLow, contactSoft;
    float felt, wear, contactPole, releaseRate, actionGain;
    void voiceHammer(float layer, float worn, float extraWear, float speed, float fundamental, float rate,
                     Instrument model) {
        felt = layer;
        wear = (.55f + .45f * speed) * (worn * (1 - .8f * layer) + extraWear);
        if (felt == 0 && wear == 0)
            return;
        // The extra felt spreads the force pulse. Faster strikes compress
        // the felt further, retaining more of the upper register.
        float cutoff = std::max(.82f * fundamental, 520.f + 900.f * speed + fundamental * .26f);
        if (model == Instrument::Felt)
            cutoff = std::max(1.1f * fundamental, 360.f + 680.f * speed + fundamental * .46f);
        else if (model != Instrument::Grand)
            cutoff = 2600 + 1000 * speed + fundamental * .19f;
        contactPole = 1 - std::exp(-float(tau) * cutoff / rate);
        contactLow = contactSoft = {};
    }
    void shapeContact(float &value, float &low, float &soft) const {
        low += contactPole * (value - low);
        soft += contactPole * (low - soft);
        value += wear * .55f * (value - low);
        value += felt * (.9f * (.36f * low + .64f * soft) - .96f * value);
    }
    // Give each companion string the phase and stereo radiation of its
    // main string. The offset is fixed per key and shared by its partials.
    void companion(const int (&lead)[4], float pitch, float cents, float level, float rate) {
        Group &extra = modes[groups++];
        extra = {};
        double angle = tau * pitch * (std::exp2(cents / 1200.f) - 1) / rate;
        double decay = std::exp(-.30 / rate);
        for (int h = 0; h < 4; ++h) {
            if (lead[h] < 0)
                continue;
            const auto &g = modes[lead[h] / 4];
            int u = lead[h] % 4;
            double c = std::cos(angle * (h + 1)) * decay, s = std::sin(angle * (h + 1)) * decay;
            extra.a[h] = c * g.a[u] - s * g.b[u];
            extra.b[h] = s * g.a[u] + c * g.b[u];
            extra.l[h] = g.l[u];
            extra.m[h] = g.m[u];
            extra.r[h] = g.r[u];
            extra.s[h] = g.s[u];
            extra.x[h] = level * g.x[u];
            extra.expiry = std::max(extra.expiry, g.expiry);
        }
    }
    void addUnisons(const int (&lead)[4], float pitch, Instrument model, float amount, float rate) {
        if (key < 34 || key >= 94 || amount == 0)
            return;
        bool feltModel = model == Instrument::Felt;
        float range = clamp((key - 33) / 7.f, 0.f, 1.f) * clamp((94 - key) / 13.f, 0.f, 1.f);
        range *= std::min(1.f, amount * 4);
        float spacing = feltModel ? 1.65f : 5.85f;
        float cents = spacing * (.98f + .27f * std::sin(key * .77f));
        cents *= std::sin(key * 2.71f) > 0 ? amount : -amount;
        float level = range * (feltModel ? .15f : .345f);
        companion(lead, pitch, cents, level, rate);
        for (int i : lead)
            if (i >= 0)
                modes[i / 4].x[i % 4] *= 1.f - .64f * level;
    }
    void integrate(int n, Vec *left, Vec *right) {
        for (int j = 0; j < groups; ++j) {
            auto &g = modes[j];
            if (age > g.expiry)
                continue;
            if (j + 1 < groups && age <= modes[j + 1].expiry) {
                auto &h = modes[++j];
                pairModes(g, h, g, h, n, left, right);
                continue;
            }
            Vec x = g.x, y = g.y;
            for (int i = 0; i < n; ++i) {
                left[i] += g.l * x - g.m * y;
                right[i] += g.r * x - g.s * y;
                Vec next = g.a * x - g.b * y;
                y = rotateY(g.a, g.b, x, y);
                x = next;
            }
            g.x = x;
            g.y = y;
        }
    }
    // Keeping voice synthesis out of the mixer loop saves CPU on Apple silicon.
    [[clang::noinline]] void play(Stereo *dest, int n, float rate, const float *p, float contact,
                                  float filter, float estimateDecay) {
        Vec left[block] = {}, right[block] = {};
        integrate(n, left, right);
        float rateLoss = releaseRate * release * 100 / p[Damping];
        contact *= std::min(1.f, releaseRate / 10.f);
        float decay = contact > 0 ? std::exp(-rateLoss * contact / rate) : 1.f;
        float peak = 0;
        float dt = timeScale / rate;
        for (int i = 0; i < n; ++i) {
            float l = sum(left[i]), r = sum(right[i]);
            if (position < attackLength) {
                float a = position;
                if (a < 617.4f) {
                    float ramp = .5f - .5f * std::cos(float(tau * .5 / 617.4) * a);
                    l *= ramp;
                    r *= ramp;
                }
                if (impact > 0) {
                    auto z = attack.at(a);
                    l += impact * z.l;
                    r += impact * z.r;
                }
                position += attackRate * dt;
            }
            if (felt > 0 || wear > 0) {
                shapeContact(l, contactLow.l, contactSoft.l);
                shapeContact(r, contactLow.r, contactSoft.r);
            }
            damper += (contact - damper) * (300 / rate);
            lp.l += filter * (l - lp.l);
            lp.r += filter * (r - lp.r);
            l = balance.l * amp * lerp(l, lp.l, .65f * damper);
            r = balance.r * amp * lerp(r, lp.r, .65f * damper);
            dest[i].l += l;
            dest[i].r += r;
            last = {l, r};
            peak = std::max(peak, std::abs(l) + std::abs(r));
            amp *= decay;
        }
        age += n / rate;
        estimate = std::max(peak, estimate * estimateDecay);
        if (amp < .0000006f || age > stop || (age > .6f && estimate < .0000009f))
            active = false;
    }
};
// Each action drives four damped modes with two brief friction bursts.
// Timing, damping and spectral balance depend on the surface being struck.
enum class Motion { Press, KeyReturn, Hammer, Damper, PedalDown, PedalUp, Case };
struct ImpactProfile {
    Control control;
    Vec hz, loss, weight;
    float delay, length, burst, second, friction;
};
constexpr ImpactProfile profiles[] = {
    {KeyPress,
     {132, 304, 786, 1770},
     {38, 63, 105, 174},
     {.66f, .74f, .43f, .16f},
     .016f,
     .21f,
     .48f,
     1,
     .005f},
    {KeyReturn, {94, 153, 254, 542}, {25, 36, 43, 73}, {.67f, .84f, .47f, .18f}, .072f, .29f, .38f, 1, .012f},
    {HammerNoise,
     {363, 917, 1954, 3410},
     {96, 155, 275, 440},
     {.52f, .83f, .51f, .21f},
     .004f,
     .09f,
     1,
     .24f,
     .0028f},
    {DamperNoise,
     {116, 278, 605, 1240},
     {30, 52, 94, 142},
     {.66f, .65f, .34f, .13f},
     .025f,
     .24f,
     .76f,
     .37f,
     .013f},
    {PedalDown, {68, 113, 216, 471}, {14, 22, 32, 55}, {1, .44f, .17f, .08f}, .096f, .56f, 1, .68f, .032f},
    {PedalUp,
     {68, 113, 216, 471},
     {14, 22, 32, 55},
     {.72f, .60f, .35f, .2f},
     .063f,
     .56f,
     .85f,
     1.12f,
     .032f},
    {Cabinet,
     {62, 109, 188, 333},
     {14, 21, 28, 44},
     {.88f, .72f, .38f, .19f},
     .029f,
     .55f,
     .94f,
     .31f,
     .009f}};
const ImpactProfile &impactProfile(Motion kind, Instrument model, bool close) {
    if (close) {
        // The key bed gives a low knock. The key returning to the rail has a
        // much shorter contact and excites higher, more heavily damped modes.
        static constexpr ImpactProfile bed{
            KeyPress, {145, 327, 790, 1630}, {48, 115, 380, 920}, {.54f, .43f, .26f, .12f},
            .009f, .18f, .12f, .72f, .0028f};
        static constexpr ImpactProfile rail{
            KeyReturn, {257, 707, 1730, 4230}, {149, 515, 970, 1770}, {.59f, .45f, .32f, .18f},
            .037f, .13f, .05f, .88f, .0026f};
        static constexpr ImpactProfile stop{
            DamperNoise, {126, 287, 641, 1210}, {38, 99, 240, 460}, {.51f, .37f, .19f, .08f},
            .018f, .23f, .53f, .12f, .006f};
        if (kind == Motion::Press)
            return bed;
        if (kind == Motion::KeyReturn)
            return rail;
        if (kind == Motion::Damper)
            return stop;
    }
    static constexpr ImpactProfile press{
        KeyPress, {152, 262, 628, 1491}, {38, 63, 105, 174}, {.66f, .74f, .43f, .16f}, .011f, .21f, .48f, 1,
        .005f};
    static constexpr ImpactProfile tap{HammerNoise,
                                       {328, 778, 1520, 2650},
                                       {96, 155, 275, 440},
                                       {.52f, .83f, .51f, .21f},
                                       .004f,
                                       .09f,
                                       1,
                                       .24f,
                                       .0034f};
    static constexpr ImpactProfile brush{HammerNoise,
                                         {213, 514, 1285, 3280},
                                         {148, 230, 590, 1500},
                                         {.46f, .58f, .39f, .41f},
                                         .004f,
                                         .09f,
                                         1,
                                         .24f,
                                         .009f};
    static constexpr ImpactProfile cabinet{
        Cabinet, {94, 146, 233, 352}, {14, 21, 28, 44}, {.88f, .72f, .38f, .19f}, .029f, .55f, .94f, .31f,
        .009f};
    if (model != Instrument::Grand) {
        if (kind == Motion::Press)
            return press;
        if (kind == Motion::Hammer)
            return model == Instrument::Felt ? brush : tap;
        if (kind == Motion::Case)
            return cabinet;
    }
    return profiles[int(kind)];
}
struct Mechanism {
    Vec x{}, y{}, a{}, b{}, drive{}, left{}, right{};
    float gain = 0, burst = 0, fall = 0, second = 0;
    int elapsed = 0, delay = 0, stop = 0;
    uint32_t seed = 0;
    void start(const ImpactProfile &hit, int key, float level, float variation, float tone, float rate,
               uint32_t state, float contactScale) {
        seed = state;
        x = y = Vec{};
        gain = level;
        elapsed = 0;
        delay = int(rate * hit.delay * (1 + .17f * variation));
        stop = int(rate * hit.length);
        burst = hit.burst;
        second = hit.second;
        fall = std::exp(-1.f / (rate * hit.friction * contactScale));
        float pan = (key - 64) * .0065f;
        const float pitch = 1 + .026f * variation + (key - 64) * .0018f;
        for (int i = 0; i < 4; i++) {
            double angle = tau * hit.hz[i] * pitch / rate;
            double radius = std::exp(-hit.loss[i] / rate);
            a[i] = radius * std::cos(angle);
            b[i] = radius * std::sin(angle);
            float weight = hit.weight[i] * (1 + tone * (.5f * i - .55f));
            drive[i] = hit.hz[i] * pitch < .475f * rate ? weight * std::sqrt(6 * (1 - radius * radius)) : 0;
            left[i] = (1 - pan) * (i % 2 ? .88f : 1.04f);
            right[i] = (1 + pan) * (i % 2 ? 1.04f : .88f);
        }
    }
    void play(Stereo *dest, int n) {
        if (!gain)
            return;
        for (int i = 0; i < n; ++i) {
            if (elapsed == delay)
                burst += second;
            seed = 1664525u * seed + 1013904223u;
            float force = ((seed >> 8) / 8388608.f - 1) * burst;
            burst *= fall;
            Vec z = a * x - b * y + drive * force;
            y = b * x + a * y;
            x = z;
            dest[i].l += gain * sum(left * y);
            dest[i].r += gain * sum(right * y);
            if (++elapsed >= stop) {
                gain = 0;
                break;
            }
        }
    }
};
// All models share the host controls. Apply edits relative to the
// acoustic response of each instrument without overwriting automation.
float voiced(Instrument model, int id, float v) {
    // Extend the upper range without shifting each model's starting sound.
    if (id == Soundboard) {
        float base = model == Instrument::Grand ? 0.f : model == Instrument::Felt ? 39.f : 75.f;
        return lerp(base, 100.f, .01f * v) + 70.f * square(.01f * v);
    }
    if (id == Coupling)
        v += 90.f * square(std::max(0.f, v * .01f - 1.f));
    if (model == Instrument::Grand)
        return v;
    bool felt = model == Instrument::Felt;
    auto extra = [v, id](float base) { return lerp(base, controls[id].high, v / controls[id].high); };
    switch (id) {
    case FeltLayer:
        return extra(felt ? 87 : 12);
    case Wear:
        return extra(felt ? 2 : 60);
    case Felt:
        return clamp(v + (felt ? -18.f : 14.f), -100.f, 100.f);
    case Duration:
        return v * (felt ? 1.14f : .92f);
    case KeyPress:
        return extra(felt ? 64 : 48);
    case KeyReturn:
        return v * (felt ? .90f : .81f);
    case HammerNoise:
        return extra(felt ? 64 : 48);
    case DamperNoise:
        return extra(felt ? 35 : 42);
    case Cabinet:
        return extra(felt ? 28 : 64);
    case Action:
        return v * (felt ? 93.f : 76.f) / 65.f;
    case ActionTone:
        return clamp(v - (felt ? 16.f : 7.f), 0.f, 100.f);
    case PedalDown:
    case PedalUp:
        return v * .6f;
    case Width:
        return v * (felt ? .80f : .59f);
    case Lid:
        return v * (felt ? .82f : .48f);
    case Coupling:
        return v * (felt ? .72f : .80f);
    case Output:
        return v + (felt ? 1.5f : 1.35f);
    default:
        return v;
    }
}
// Four additional passive string resonators per key driven by the bridge.
struct Strings {
    Vec x{}, y{}, a{}, b{}, drive{};
    float pan;
    void tune(int k, float rate, const float *p, Instrument model) {
        float offset = stretch(k, model) * tuningAmount(p, Stretch) * .0001f;
        float freq = p[Tune] * std::exp2((k - 69 + offset) / 12);
        float B = stiffnessAt(k) * p[Stiffness] * .01f * shortScale(k, model);
        pan = (k - 64) / 120.f;
        for (int i = 0; i < 4; ++i) {
            int h = i + 1;
            double f = h * freq * std::sqrt((1 + B * h * h) / (1 + B));
            double theta = tau * f / rate;
            double loss = 2.3 + .0021 * f;
            double pole = std::exp(-loss / rate);
            a[i] = pole * std::cos(theta);
            b[i] = pole * std::sin(theta);
            drive[i] = f < .45 * rate ? float((1 - pole) * .55 / std::sqrt(h)) : 0;
        }
    }
    void run(Stereo *dest, const Stereo *src, int n, float open, float rate) {
        float damp = 1 - square(1 - open) * 55 / rate;
        Vec u = x, v = y, ma = a * damp, mb = b * damp;
        for (int i = 0; i < n; ++i) {
            float f = (src[i].l + src[i].r) * .5f;
            Vec t = ma * u - mb * v + drive * (open * f);
            v = mb * u + ma * v;
            u = t;
            float w = sum(v);
            dest[i].l += (1 - pan) * w;
            dest[i].r += (1 + pan) * w;
        }
        x = u;
        y = v;
    }
};
// Broad, overlapping bridge resonances radiate into the two channels
// with different weights. Each filter has unity gain at its centre.
struct Body {
    struct Bank4 {
        Vec a, b, drive, left, right, z1, z2;
    } filters[4]{};
    float mix = 0, step = 0;
    bool running = false;
    void prepare(float rate, bool upright) {
        constexpr float grandHz[] = {71,  96,  124, 159,  204,  253,  317,  398,
                                     489, 614, 782, 1017, 1310, 1694, 2197, 2860};
        constexpr float grandLevel[] = {.44f, .56f, .48f, .47f, .36f, .25f, .31f, .29f,
                                        .30f, .24f, .20f, .22f, .19f, .17f, .12f, .09f};
        constexpr float uprightHz[] = {99,  138, 187, 242,  309,  368,  457,  553,
                                       648, 796, 940, 1133, 1447, 1810, 2342, 2970};
        constexpr float uprightLevel[] = {.32f, .56f, .31f, .49f, .26f, .41f, .21f, .29f,
                                          .17f, .28f, .17f, .15f, .13f, .11f, .06f, .05f};
        auto hz = upright ? uprightHz : grandHz;
        auto level = upright ? uprightLevel : grandLevel;
        step = 1 - std::exp(-52.f / rate);
        for (int i = 0; i < 16; ++i) {
            auto &g = filters[i / 4];
            int u = i % 4;
            double angle = tau * std::min(double(hz[i]), .44 * rate) / rate;
            double q = upright ? 4.1 - .11 * i : 5.8 - .22 * i;
            double alpha = std::sin(angle) / (2 * q);
            g.a[u] = 2 * std::cos(angle) / (1 + alpha);
            g.b[u] = (alpha - 1) / (1 + alpha);
            g.drive[u] = hz[i] < rate * .44 ? alpha / (1 + alpha) : 0;
            float pan = i % 2 == 0 ? .32f : -.32f;
            g.left[u] = level[i] * (1 - pan);
            g.right[u] = level[i] * (1 + pan);
        }
    }
    void reset(float amount) {
        mix = amount;
        running = false;
        for (auto &g : filters)
            g.z1 = g.z2 = Vec{};
    }
    Stereo process(float &l, float &r, float amount, bool pickup) {
        if (!pickup && !amount && mix < .00001f) {
            if (running || mix)
                reset(0);
            return {};
        }
        running = true;
        mix += step * (amount - mix);
        float bridge = .5f * (l + r);
        Vec a{}, b{};
        for (auto &g : filters) {
            Vec input = g.drive * bridge;
            Vec y = input + g.z1;
            g.z1 = g.a * y + g.z2;
            g.z2 = g.b * y - input;
            a += g.left * y;
            b += g.right * y;
        }
        l += mix * (sum(a) - .19f * l);
        r += mix * (sum(b) - .19f * r);
        return {sum(a), sum(b)};
    }
};

// Closing the lid attenuates the direct treble and changes the balance
// between the direct sound and short, filtered reflections from the case.
struct LidResponse {
    std::vector<Stereo> path;
    int index = 0, valid = 0, rightDelay = 0;
    Stereo low{}, warm{};
    float mix = 0, step = 0, pole = 0;
    void prepare(float rate, bool upright) {
        path.resize(std::max(1, int(rate * (upright ? .00213f : .00147f))));
        rightDelay = std::max(1, int(rate * (upright ? .00171f : .00113f)));
        pole = 1 - std::exp(-float(tau) * (upright ? 1760 : 1280) / rate);
        step = 1 - std::exp(-43.f / rate);
    }
    void reset(float amount) {
        mix = amount;
        low = warm = {};
        index = valid = 0;
    }
    void process(float &l, float &r, float amount) {
        if (!amount && mix < .00001f) {
            if (mix)
                reset(0);
            return;
        }
        mix += step * (amount - mix);
        int size = int(path.size()), j = index - rightDelay;
        float echoL = valid >= size ? path[index].l : 0;
        float echoR = valid >= rightDelay ? path[j < 0 ? j + size : j].r : 0;
        low.l += pole * (l - low.l);
        low.r += pole * (r - low.r);
        warm.l += pole * (low.l - warm.l);
        warm.r += pole * (low.r - warm.r);
        path[index] = low;
        if (++index == size)
            index = 0;
        valid = std::min(size, valid + 1);
        l += mix * (.44f * low.l + .25f * warm.l + .10f * echoL - .82f * l);
        r += mix * (.44f * low.r + .25f * warm.r + .10f * echoR - .82f * r);
    }
};
// All four pickups share one string bank. Keep their direct arrivals
// aligned so that blending perspectives cannot cancel a fundamental.
struct Microphones {
    struct Mix {
        Vec level{1, 0, 0, 0};
        float distance = 0, side = 1;
    } now, target;
    std::vector<Stereo> history;
    int index = 0, valid = 0, delays[8]{}, ramp = 0, length = 0;
    float warmth = 0, absorption = 0;
    Stereo low{}, air{};
    bool on = false;
    void prepare(float rate) {
        constexpr float paths[] = {2.3f, 3.1f, 8.7f, 11.9f, 15.3f, 18.4f, 25.7f, 30.1f};
        for (int i = 0; i < 8; ++i)
            delays[i] = std::max(1, int(std::round(rate * .001f * paths[i])));
        history.resize(delays[7]);
        length = std::max(1, int(rate * .018f));
        warmth = 1 - std::exp(-float(tau) * 840 / rate);
        absorption = 1 - std::exp(-float(tau) * 3650 / rate);
    }
    void update(const float *p, bool immediate, Instrument model) {
        Vec f = {p[CloseMic], p[PlayerMic], p[BodyMic], p[RoomMic]};
        // The upright close pickup includes some action and cabinet radiation.
        if (model != Instrument::Grand) {
            f[1] += f[0] * (model == Instrument::Felt ? .35f : .21f);
            f[2] += f[0] * (model == Instrument::Felt ? .11f : .29f);
        }
        f *= .01f;
        // Allow a solo fader to fade to silence. Compensate for correlated
        // signals when several perspectives share the same direct sound.
        float total = sum(f);
        target.level = f / std::max(1.f, std::sqrt(.66f * total * total + .34f * sum(f * f)));
        target.distance = p[Distance] * .01f;
        target.side = p[Orientation] == 90 ? 0.f : std::cos(float(tau / 360) * p[Orientation]);
        on = p[CloseMic] != 100 || total != f[0] || p[Distance] != 0 || p[Orientation] != 0;
        ramp = immediate ? 0 : length;
        if (immediate) {
            now = target;
            clear();
        }
    }
    void clear() {
        low = air = {};
        index = valid = 0;
    }
    bool active() const { return on || ramp > 0; }
    Stereo tap(int i) const {
        if (valid < delays[i])
            return {};
        int slot = index - delays[i];
        return history[slot < 0 ? slot + int(history.size()) : slot];
    }
    void process(float &l, float &r, Stereo action, Stereo board) {
        if (ramp) {
            float t = 1.f / ramp;
            now.level += t * (target.level - now.level);
            now.distance += t * (target.distance - now.distance);
            now.side += t * (target.side - now.side);
            if (--ramp == 0) {
                now = target;
                if (!on) {
                    clear();
                    return;
                }
            }
        }
        low.l += warmth * (l - low.l);
        low.r += warmth * (r - low.r);
        air.l += absorption * (l - air.l);
        air.r += absorption * (r - air.r);
        // Early returns from the rim and nearby walls. Cross-feed later
        // paths and roll off the treble on every reflected arrival.
        Stereo rim{tap(0).l, tap(1).r};
        Stereo early{.31f * tap(2).l + .22f * tap(5).r - .16f * tap(6).l,
                     .30f * tap(3).r + .23f * tap(4).l - .17f * tap(7).r};
        history[index] = air;
        if (++index == int(history.size()))
            index = 0;
        valid = std::min(int(history.size()), valid + 1);
        auto pick = [&](float direct, float noise, float bass, float warm, float filtered, float edge,
                        float reflections) {
            float player = .44f * direct + .48f * filtered + 1.85f * noise + .19f * edge;
            float body = .16f * direct + .52f * warm + .85f * bass - .37f * noise;
            float room = .16f * direct + .61f * filtered + reflections;
            Vec signals{direct, player, body, room};
            float near = sum(now.level * signals);
            float far = .54f * near + sum(now.level) * (.21f * filtered + .76f * reflections);
            return lerp(near, far, now.distance);
        };
        float a = pick(l, action.l, board.l, low.l, air.l, rim.l, early.l);
        float b = pick(r, action.r, board.r, low.r, air.r, rim.r, early.r);
        float mid = .5f * (a + b);
        float side = .5f * (a - b) * now.side;
        l = mid + side;
        r = mid - side;
    }
};
} // namespace
struct Piano::Engine {
    const Bank &data = bank();
    const Hammer &hammer = []() -> const Hammer & {
        static Hammer h;
        return h;
    }();
    float p[Count], rate = 48000, gain = 1, targetGain = 1, width = 1, wet = .2f, coupling = 1;
    Voice voices[96]{};
    float releaseFilter, estimateDecay[block + 1];
    Strings strings[88]{};
    Mechanism noises[128]{};
    float pendingDamper[68]{};
    bool haveDampers = false;
    bool idle = true;
    int pedalElapsed = 0, actionSamples = 0;
    uint32_t noiseSeed = 417;
    // Keep the mechanics independent of string tuning and of transport resets.
    uint32_t movementSeed = 2039;
    uint64_t samples = 0, lastPress = 0, lastReturn = 0, lastDamper = 0;
    Instrument model = Instrument::Grand;
    float raw[Count]{};
    struct CabinetResponse {
        Body body;
        LidResponse lid;
        void reset(const float *p) {
            body.reset(p[Soundboard] * .01f);
            lid.reset((100 - p[Lid]) * .01f);
        }
        Stereo process(float &l, float &r, const float *p, bool pickup) {
            auto board = body.process(l, r, p[Soundboard] * .01f, pickup);
            lid.process(l, r, (100 - p[Lid]) * .01f);
            return board;
        }
    } grand, uprightCase;
    float cabinetMix = 0, cabinetStep = 0;
    void updateGain() {
        targetGain = .34f * std::pow(10.f, p[Output] * .05f);
        if (tail <= 0 && !noise.audible())
            gain = targetGain;
    }
    void select(Instrument next) {
        bool upright = next != Instrument::Grand;
        model = next;
        for (int i = 0; i < Count; ++i)
            p[i] = voiced(model, i, raw[i]);
        updateGain();
        dirty = true;
        mics.update(p, tail <= 0, model);
        if (tail <= 0) {
            cabinetMix = upright ? 1.f : 0.f;
            if (!noise.audible())
                width = p[Width] * .01f;
            coupling = p[Coupling] * .01f;
        }
        if (tail <= 0 || cabinetMix == 0)
            uprightCase.reset(p);
        if (tail <= 0 || cabinetMix == 1)
            grand.reset(p);
    }
    Stereo cabinet(float &l, float &r, bool pickup) {
        if (model == Instrument::Grand) {
            if (cabinetMix > 0)
                cabinetMix = std::max(0.f, cabinetMix - cabinetStep);
        } else if (cabinetMix < 1)
            cabinetMix = std::min(1.f, cabinetMix + cabinetStep);
        if (cabinetMix == 0)
            return grand.process(l, r, p, pickup);
        if (cabinetMix == 1)
            return uprightCase.process(l, r, p, pickup);
        float ul = l, ur = r;
        auto a = grand.process(l, r, p, pickup);
        auto b = uprightCase.process(ul, ur, p, pickup);
        l = lerp(l, ul, cabinetMix);
        r = lerp(r, ur, cabinetMix);
        return ambience::mix(a, b, cabinetMix);
    }
    ambience::Motion effects;
    ambience::Reverse reverse;
    ambience::Reverb room;
    Microphones mics;
    TapeDeck deck;
    Tape tape;
    SurfaceNoise noise;
    int tail = 0;
    unsigned slot = 0, extraSlot = 0;
    Stereo stolen{};
    bool dirty = true;
    uint32_t seed = 719;
    float random() {
        seed = 1664525u * seed + 1013904223u;
        return (seed >> 8) / 8388608.f - 1;
    }
    float movement() {
        movementSeed = 1664525u * movementSeed + 1013904223u;
        return (movementSeed >> 8) / 16777216.f;
    }
    bool contactHeard(uint64_t &last, float chance) {
        // Count a chord as one gesture. Rapid passages seldom expose the action.
        if (chance <= 0)
            return false;
        const auto gap = samples - last;
        last = samples;
        float space = clamp((float(gap) / rate - .075f) * 5.f, 0.f, 1.f);
        return space > 0 && movement() < space * chance;
    }
    void action(Motion kind, int key, float level, float speed = 0, float held = 0) {
        const auto &hit = impactProfile(kind, model, p[CloseAction] != 0);
        // Preserve the existing strike sequence even when individual sounds are muted.
        bool original = kind == Motion::KeyReturn || kind == Motion::PedalDown || kind == Motion::PedalUp;
        if (original)
            random();
        if (p[Action] == 0 || p[hit.control] == 0)
            return;
        uint32_t state = original ? seed : (noiseSeed = 1664525u * noiseSeed + 1013904223u);
        float variation = (state >> 8) / 8388608.f - 1;
        float tone = (p[ActionTone] - 50) * .02f;
        float contactScale = 1.f;
        if (p[CloseAction]) {
            if (kind == Motion::Press) {
                if (!contactHeard(lastPress, .68f * clamp((speed - .46f) * 1.85f, 0.f, 1.f)))
                    return;
            } else if (kind == Motion::KeyReturn) {
                // A slow lift follows the finger. A freely rising key is more
                // exposed after a held note, especially with the pedal down.
                float lift = clamp((speed - .23f) * 1.6f, 0.f, 1.f);
                float dwell = clamp((held - .09f) * 1.8f, 0.f, 1.f);
                float exposed = .18f + .40f * dwell + .24f * p[Sustain] * .01f;
                if (!contactHeard(lastReturn, lift * exposed))
                    return;
                level *= .42f + .64f * lift;
            } else if (kind == Motion::Damper) {
                if (!contactHeard(lastDamper, clamp((level - .010f) * 24.f, 0.f, .47f)))
                    return;
            }
            if (kind == Motion::Press || kind == Motion::KeyReturn || kind == Motion::Damper) {
                variation = 3.f * movement() - 1.5f;
                tone = clamp(tone + .9f * movement() - .56f, -1.f, 1.f);
                level *= .43f + .47f * movement();
                contactScale = .68f + .86f * movement();
                state = movementSeed;
            }
        }
        // Keep the original 32 slots in their previous summing order.
        auto &m = noises[original ? slot++ % 32 : 32 + extraSlot++ % 96];
        level *= p[hit.control] * .01f;
        m.start(hit, key, level * p[Action] * .01f, variation, tone, rate, state ^ 0xcf896f31u,
                contactScale);
        actionSamples = std::max(actionSamples, m.stop);
        tail = std::max(tail, int(rate * 4));
    }
    // Project the older fundamental onto the incoming hammer's impulse axis.
    // Vary only the new strike. Earlier voices continue to ring independently.
    float strikeSpeed(int k, float speed) const {
        if (!p[Repeat])
            return speed;
        float motion = 0;
        const auto &key = data.key[(k - 20) / 3];
        for (const auto &w : voices) {
            if (!w.active || w.key != k)
                continue;
            float force = 0, weight = 0;
            for (int i = 0; i < key.count; ++i) {
                if (key.modes[i].h != 1)
                    continue;
                auto &g = w.modes[i / 4];
                int lane = i % 4;
                if (w.age > g.expiry)
                    continue;
                float energy = square(g.l[lane]) + square(g.m[lane]) + square(g.r[lane]) + square(g.s[lane]);
                force += energy * g.x[lane];
                weight += energy;
            }
            if (weight > 0)
                motion += w.velocity * force / weight * (1 - w.damper);
        }
        return speed * (1 - .0015f * p[Repeat] * clamp(motion, -1.f, 1.f));
    }
    void strike(int k, float v, int id, int ch, float cents) {
        v = std::min(1.f, strikeSpeed(k, v));
        if (k < 89)
            pendingDamper[k - 21] = 0;
        Voice *next = nullptr;
        for (auto &w : voices)
            if (!w.active) {
                next = &w;
                break;
            }
        if (!next) {
            next = voices;
            auto score = [](const Voice &w) {
                return w.estimate + (w.held ? .08f : 0) + (w.age < .03f ? .15f : 0);
            };
            for (auto &w : voices)
                if (score(w) < score(*next))
                    next = &w;
        }
        auto &w = *next;
        if (w.active) {
            stolen.l += w.last.l;
            stolen.r += w.last.r;
        }
        w.last = {};
        idle = false;
        w.active = w.held = true;
        w.latched = false;
        w.key = k;
        w.id = id;
        w.channel = ch;
        w.age = w.position = w.damper = 0;
        bool upright = model != Instrument::Grand, intimate = model == Instrument::Felt;
        w.releaseRate = upright ? 13.f + .34f * (k - 21) : 17.f + .32f * (k - 21);
        w.release = 1;
        // Ease the last dampers into the open treble without a step at F6.
        const float h = clamp((k - 78.f) / 11.f, 0.f, 1.f);
        w.releaseRate *= (.57f + .16f * clamp((k - 34.f) / 38.f, 0.f, 1.f)) * (1.f - h * h * (3 - 2 * h));
        w.lp = {};
        int index = (k - 20) / 3;
        const Key &key = data.key[index];
        float speed = std::pow(std::max(.004f, v), p[Touch] * .01f) * (1 - .0024f * p[Soft]);
        w.velocity = speed;
        const auto &balance = strikeBalance[int(model)][index];
        float strength = clamp((speed * 127 - 25) / 40, 0.f, 1.f);
        w.balance = {lerp(balance.soft.l, balance.normal.l, strength),
                     lerp(balance.soft.r, balance.normal.r, strength)};
        float layer = p[FeltLayer] * .01f, wear = p[Wear] * .01f;
        float vel = clamp(speed * 127 + .52f * random(), 1.f, 127.f);
        int j = 0;
        auto interpolate = [&](float velocity) {
            while (j < 14 && data.velocity[j + 1] < velocity)
                ++j;
            return clamp((velocity - data.velocity[j]) / (data.velocity[j + 1] - data.velocity[j]), 0.f, 1.f);
        };
        float t = interpolate(vel);
        float level = lerp(key.rms[j], key.rms[j + 1], t);
        if (layer > 0) {
            // The overlay softens the excitation more than it reduces the
            // force. Preserve the player's dynamic range across the layers.
            j = 0;
            if (intimate)
                t = interpolate(vel * (.69f + .16f * speed));
            else if (upright) {
                float softened = (layer - .12f) / .88f;
                float bright = vel + 19.f * (1 - speed * .65f);
                t = interpolate(std::min(lerp(bright, vel * .74f, softened), 127.f));
            } else
                t = interpolate(vel * (1 - layer * (.32f - .12f * speed)));
        }
        // The felt absorbs light taps. Keep the same gain for this key's release.
        w.actionGain = intimate ? speed * std::sqrt(speed) : 1.f;
        action(Motion::Press, k, w.actionGain * (.005f + .019f * speed), speed);
        if (!intimate)
            action(Motion::Hammer, k, (.0045f + .057f * speed * speed) * (1 - layer * .72f));
        action(Motion::Case, k, w.actionGain * (.002f + .011f * speed));
        w.impact = p[Impact] * .01f;
        if (intimate) {
            w.impact *= .77f + speed * .15f;
            action(Motion::Hammer, k, w.actionGain * (.006f + .015f * speed));
        } else if (upright)
            w.impact *= .97f;
        float energy = 1 / std::sqrt(std::max(.33f, 1 - 2 * t * (1 - t) * (1 - key.corr[j])));
        w.amp =
            level * std::pow(speed, .62f) * energy * std::min(1.f, speed * 127 / 16) * (1 + .009f * random());
        if (intimate)
            w.amp *= 1.24f - .28f * speed + .22f * clamp((k - 69) * .04f, 0.f, 1.f);
        w.estimate = w.amp;
        float tune = stretch(k, model) * tuningAmount(p, Stretch) * .01f + cents + .075f * random();
        float fundamental = p[Tune] * std::exp2((k - 69 + tune * .01f) / 12);
        float ratio = fundamental / key.pitch;
        w.timeScale = ratio;
        float hardness = .01f * p[Felt] - .003f * p[Soft];
        float contact = .00104f * std::exp2((60 - k) / 34.f) * std::pow(.18f + speed, -1.5f / 3.5f);
        float length = contact * std::exp2(-.83f * hardness);
        w.voiceHammer(layer, wear, .9f * square(raw[Wear] * .01f), speed, fundamental, rate, model);
        // At 100% retain the fitted spacing. Open up the slow, closely
        // spaced bass modes more than the fast treble modes.
        float unison = .01f * tuningAmount(p, Unison);
        float extra = square(std::max(0.f, unison - 1.f));
        float spread = unison - 1.f + extra * (1.f + bassAmount(k));
        // Short treble strings are particularly sensitive to phase changes.
        spread *= clamp((98 - k) / 20.f, .35f, 1.f);
        float localB = stiffnessAt(k);
        float B = key.b, B2 = B * p[Stiffness] * .01f * shortScale(k, model);
        float bass = bassAmount(k);
        unison += .55f * extra;
        float beats = upright ? clamp((k - 32) / 9.f, 0.f, 1.f) * unison *
                                    ((intimate ? .18f : .86f) + .28f * std::sin(k * 1.4f))
                              : 0.f;
        float strongest[4]{};
        int lead[4] = {-1, -1, -1, -1};
        w.groups = (key.count + 3) / 4;
        w.stop = .2f;
        // The first open strings have long fitted tails. Taper the extra loss
        // away before the shorter natural decay of the highest keys.
        const float trebleLoss =
            2.45f * clamp((k - 83.f) / 6.f, 0.f, 1.f) * clamp((102.f - k) / 10.f, 0.f, 1.f);
        const double decayScale = 100. / p[Duration];
        // The lowest wound strings have a bright cluster around partials 19–22.
        // Taper the correction up to D1 and leave the felt model alone.
        const float wound = intimate ? 0.f : clamp((26 - k) * .25f, 0.f, 1.f);
        if (w.impact > 0)
            w.attack.strike(key, j, t);
        for (int i = 0; i < w.groups; ++i)
            w.modes[i] = {};
        for (int i = 0; i < key.count; ++i) {
            const auto &m = key.modes[i];
            auto &g = w.modes[i / 4];
            int u = i % 4;
            auto dispersion = [&](float b) { return std::sqrt((1 + b * m.h * m.h) / (1 + b)); };
            double f = m.hz * ratio;
            if (m.h > 0) {
                // Bound the inter-key correction to keep the attack modes in phase
                // with the initial response. All unison poles move together.
                double offset = ratio * key.pitch * m.h * (dispersion(localB) - dispersion(B));
                f = f * dispersion(B2) / dispersion(B) + clamp(offset, -1.7, 1.7);
            }
            if (spread != 0)
                f += ratio * key.spread[i] * spread;
            if (beats && m.h >= 1 && m.loss < 6)
                f += beats * clamp(key.spread[i] * ratio, -1.6f, 1.6f);
            if (f >= rate * .475)
                continue;
            double loss = m.loss * ratio * decayScale;
            // The overlay damps the upper partials more strongly.
            float high = layer > 0 || w.wear > 0 ? float(f / (f + 1400.)) : 0.f;
            if (layer > 0)
                loss += layer * high * high * 3.2;
            float brightness = upright ? f / (f + 1150.) : 0;
            float strike = std::min(1.f, m.loss / 12);
            if (upright) {
                loss *= 1 + .21f * bass + .10f * (1 - strike);
                loss += (.075f + 1.28f * bass * brightness + .32f * brightness) * (1 - strike);
            }
            float attenuation = 1.f;
            if (wound > 0 && m.h > 0 && strike < 1.f) {
                float amount = wound * (1.f - strike);
                float upper = amount * clamp((m.h - 6.f) / 12.f, 0.f, 1.f);
                attenuation -= .40f * upper;
                loss += .58f * upper * decayScale;
                if (m.h == 3)
                    attenuation -= (upright ? .20f : .10f) * amount;
            }
            loss += trebleLoss * decayScale;
            double rad = std::exp(-loss / rate);
            g.a[u] = rad * std::cos(tau * f / rate);
            g.b[u] = rad * std::sin(tau * f / rate);
            float scale = 1;
            if (hardness != 0)
                scale = clamp(hammer.gain(f * length) / hammer.gain(f * contact), .25f, 3.2f);
            if (w.wear > 0) {
                float groove = clamp(float(f * contact) * .9f, 0.f, 1.f);
                scale *= 1 + w.wear * .34f * groove * high;
            }
            if (upright && m.h > 0) {
                // Short bass scale and smaller bridge. Rebalance the first few partials.
                float body = 1.f + .18f * std::sin(.035f * f) + .095f * std::sin(.017f * f + .7f);
                float rail = 1.f - bass * .61f * brightness;
                float harmonic = m.h == 1  ? (intimate ? 1.14f : .77f - .17f * bass)
                                 : m.h < 4 ? (intimate ? .94f : 1.37f)
                                           : 1.f;
                if (intimate) {
                    float fold = std::max(0.f, float(f) - fundamental) / (530 + 790 * speed);
                    rail *= .25f + .75f / (1 + fold * fold);
                }
                scale *= lerp(rail * harmonic * lerp(body, 1.f, brightness), 1.f, .65f * strike);
            }
            g.x[u] = scale * attenuation;
            g.l[u] = lerp(m.reL[j], m.reL[j + 1], t);
            g.m[u] = lerp(m.imL[j], m.imL[j + 1], t);
            g.r[u] = lerp(m.reR[j], m.reR[j + 1], t);
            g.s[u] = lerp(m.imR[j], m.imR[j + 1], t);
            if (upright && m.h >= 1 && m.h <= 4 && loss < 8.) {
                int h = int(m.h) - 1;
                float energy = square(g.l[u]) + square(g.m[u]) + square(g.r[u]) + square(g.s[u]);
                if (energy > strongest[h]) {
                    strongest[h] = energy;
                    lead[h] = i;
                }
            }
            g.expiry = std::max(g.expiry, float(12 / loss));
            w.stop = std::max(w.stop, g.expiry);
        }
        if (upright)
            w.addUnisons(lead, fundamental, model, unison, rate);
    }
    Stereo output(float l, float r, bool noiseOn, float smooth) {
        gain += smooth * (targetGain - gain);
        width += smooth * (p[Width] * .01f - width);
        if (noiseOn)
            noise.process(l, r, p, deck.mix());
        float mid = (l + r) * .5f, side = (l - r) * .5f * width;
        auto protect = [](float x) {
            return std::abs(x) < .84f
                       ? x
                       : std::copysign(.84f + .15f * std::tanh((std::abs(x) - .84f) / .15f), x);
        };
        return {protect(gain * (mid + side)), protect(gain * (mid - side))};
    }
    // With no piano or effects tail, only the surface noise and master are live.
    void background(float *l, float *r, int n) {
        if (reverse.enabled())
            reverse.skip(n);
        if (!noise.enabled(p, deck.mix() > 0 || p[TapeMix] > 0) || (p[Follow] == 100 && !noise.audible())) {
            std::fill_n(l, n, 0.f);
            std::fill_n(r, n, 0.f);
            return;
        }
        const float smooth = std::min(.2f, 150 / rate);
        for (int i = 0; i < n; ++i) {
            deck.advance();
            auto sample = output(0, 0, true, smooth);
            l[i] = sample.l;
            r[i] = sample.r;
        }
    }
    bool process(Stereo *out, int n) {
        if (dirty) {
            for (int i = 0; i < 88; ++i)
                strings[i].tune(i + 21, rate, p, model);
            dirty = false;
        }
        bool active = false;
        Stereo src[block]{}, ring[block]{};
        // A key has one damper, shared by every strike still ringing on it.
        bool lifted[88]{};
        for (const auto &w : voices)
            if (w.active) {
                active = true;
                if (w.held || w.latched)
                    lifted[w.key - 21] = true;
            }
        float contact = square(std::max(0.f, 1.f - 1.6f * (p[Sustain] * .01f)));
        if (contact > 0 && haveDampers) {
            haveDampers = false;
            for (int i = 0; i < 68; ++i)
                if (pendingDamper[i]) {
                    if (lifted[i]) {
                        haveDampers = true;
                        continue;
                    }
                    action(Motion::Damper, i + 21, pendingDamper[i] * (.36f + .64f * contact));
                    pendingDamper[i] = 0;
                }
        }
        if (active) {
            for (auto &w : voices)
                if (w.active)
                    w.play(src, n, rate, p, lifted[w.key - 21] || w.key >= 89 ? 0.f : contact,
                           releaseFilter, estimateDecay[n]);
            tail = int(5 * rate);
        }
        if (tail <= 0) {
            idle = true;
            return false;
        }
        tail -= n;
        Stereo actions[block]{};
        if (actionSamples > 0) {
            actionSamples -= n;
            bool separate = mics.active();
            for (auto &m : noises)
                m.play(separate ? actions : src, n);
            if (separate)
                for (int i = 0; i < n; ++i) {
                    src[i].l += actions[i].l;
                    src[i].r += actions[i].r;
                }
        }
        if (std::abs(stolen.l) + std::abs(stolen.r) > 1e-10f) {
            for (int i = 0; i < n; ++i) {
                src[i].l += stolen.l;
                src[i].r += stolen.r;
                stolen.l *= 1 - 1400 / rate;
                stolen.r *= 1 - 1400 / rate;
            }
        }
        for (int i = 0; i < 88; ++i) {
            float open = i >= 68 || lifted[i] ? 1.f : std::min(1.f, p[Sustain] * .015625f);
            strings[i].run(ring, src, n, open, rate);
        }
        const bool modulation = effects.enabled(p);
        const bool reversing = reverse.enabled();
        float residual = 0, reverseInput = 0;
        const bool deckOn = deck.enabled();
        const bool wetTape = deckOn || deck.mix() > 0;
        const bool tapeOn = tape.enabled(p, wetTape), noiseOn = noise.enabled(p, wetTape);
        float smooth = std::min(.2f, 150 / rate);
        for (int i = 0; i < n; ++i) {
            wet += smooth * (p[Room] * .01f - wet);
            coupling += smooth * (p[Coupling] * .01f - coupling);
            float l = src[i].l + coupling * ring[i].l, r = src[i].r + coupling * ring[i].r;
            Stereo board = cabinet(l, r, mics.now.level[2] != 0 || mics.target.level[2] != 0);
            if (mics.active())
                mics.process(l, r, actions[i], board);
            if (modulation)
                effects.process(l, r, p);
            if (reversing) {
                if (!active)
                    reverseInput = std::max(reverseInput, std::abs(l) + std::abs(r));
                reverse.process(l, r);
            }
            auto reverb = room.process(l, r, p, wet);
            l += wet * reverb.l;
            r += wet * reverb.r;
            if (!active)
                residual = std::max(residual, std::abs(l) + std::abs(r));
            if (deckOn || tapeOn) {
                float dryL = l, dryR = r;
                if (deckOn)
                    deck.process(l, r);
                if (tapeOn)
                    tape.process(l, r, p);
                if (deck.mix() < 1) {
                    l = lerp(dryL, l, deck.mix());
                    r = lerp(dryR, r, deck.mix());
                }
            }
            out[i] = output(l, r, noiseOn, smooth);
        }
        // A sparse echo may follow several seconds of silence. Keep going
        // while the actual return is audible, independent of surface noise.
        if (reversing && (active || reverseInput > 1.e-6f))
            tail = std::max(tail, reverse.tailSamples());
        if (!active && std::max(residual, reverseInput) > 1.e-6f)
            tail = std::max(tail, int(rate * (p[DelayMix] > 0 ? 4.1f : .65f)));
        if (tail <= 0) {
            effects.reset(p);
            reverse.reset(p);
            room.reset(p);
        }
        return true;
    }
};
Piano::Piano() : e(std::make_unique<Engine>()) {
    for (int i = 0; i < Count; ++i)
        e->raw[i] = e->p[i] = controls[i].initial;
    setup(48000);
}
Piano::~Piano() = default;
void Piano::setup(double rate) {
    e->rate = rate;
    e->releaseFilter = 1 - std::exp(-float(tau) * 1250 / e->rate);
    for (int n = 1; n <= block; ++n)
        e->estimateDecay[n] = std::exp(-12 * n / e->rate);
    e->grand.body.prepare(rate, false);
    e->grand.lid.prepare(rate, false);
    e->uprightCase.body.prepare(rate, true);
    e->uprightCase.lid.prepare(rate, true);
    e->cabinetStep = 1.f / (.025f * rate);
    e->room.prepare(rate);
    e->effects.prepare(rate);
    e->reverse.prepare(rate);
    e->mics.prepare(rate);
    e->deck.prepare(rate);
    e->tape.prepare(rate);
    e->noise.prepare(rate);
    reset();
}
void Piano::reset() {
    for (auto &w : e->voices)
        w.active = false;
    for (auto &s : e->strings)
        s.x = s.y = Vec{};
    for (auto &m : e->noises)
        m.gain = 0;
    e->stolen = {};
    e->tail = 0;
    e->idle = true;
    e->seed = 719;
    e->slot = e->extraSlot = 0;
    e->noiseSeed = 417;
    e->samples = uint64_t(e->rate);
    e->lastPress = e->lastReturn = e->lastDamper = 0;
    e->pedalElapsed = e->actionSamples = 0;
    e->haveDampers = false;
    std::fill_n(e->pendingDamper, 68, 0.f);
    e->grand.reset(e->p);
    e->uprightCase.reset(e->p);
    e->cabinetMix = e->model == Instrument::Grand ? 0.f : 1.f;
    e->room.reset(e->p);
    e->effects.reset(e->p);
    e->reverse.reset(e->p);
    e->mics.update(e->p, true, e->model);
    e->deck.reset(e->p);
    e->tape.reset(e->p);
    e->noise.reset(e->p);
    e->dirty = true;
    e->updateGain();
    e->wet = e->p[Room] * .01f;
    e->coupling = e->p[Coupling] * .01f;
    e->width = e->p[Width] * .01f;
}
void Piano::setTransport(double bpm, double bar, double position, double barStart, bool playing) {
    e->effects.setTempo(bpm, e->p, e->tail <= 0);
    e->reverse.transport(bpm, bar, position, barStart, playing);
}
void Piano::set(int c, float value) {
    if (c < 0 || c >= Count || !std::isfinite(value))
        return;
    value = clamp(value, controls[c].low, controls[c].high);
    if (choices(c))
        value = std::round(value);
    if (c >= VerbType && std::abs(value - controls[c].initial) < .00001f)
        value = controls[c].initial;
    if (value == e->raw[c])
        return;
    e->raw[c] = value;
    if (c == Model) {
        e->select(Instrument(int(value)));
        return;
    }
    value = voiced(e->model, c, value);
    if (c == Sostenuto && (value >= 50) != (e->p[c] >= 50)) {
        for (auto &w : e->voices)
            if (w.active)
                w.latched = value >= 50 && w.held;
    }
    if (c == Sustain) {
        float previous = e->p[c];
        if ((value >= 50) != (previous >= 50)) {
            bool up = value < 50;
            // A switch pedal gives a full stroke. Continuous controls also
            // report intermediate positions, so estimate speed at the crossing.
            float travel = std::abs(value - previous);
            float speed = 1;
            if (travel < 50)
                speed = std::min(1.f, travel * .0012f * e->rate / std::max(1, e->pedalElapsed));
            e->action(up ? Motion::PedalUp : Motion::PedalDown, 64,
                      (up ? .0065f : .0050f) * (.28f + .72f * speed));
            e->action(Motion::Case, 64, .004f * speed);
        }
        e->pedalElapsed = 0;
    }
    if (c == Tune || c == Stretch || c == Stiffness || c == WideTuning)
        e->dirty = true;
    e->p[c] = value;
    if (c == Output)
        e->updateGain();
    if ((c >= DelayMix && c <= PanRate) || c == DelaySync || c == PingWidth || c == DelayLow)
        e->effects.update(e->p, e->tail <= 0, c);
    if (c >= ReverseMix && c <= ReverseHigh)
        e->reverse.update(e->p, e->tail <= 0, c);
    if ((c >= VerbType && c <= VerbWidth) || c == ShimmerLevel)
        e->room.update(e->p, e->tail <= 0);
    if (c >= TapeSpeed && c <= TapeMix)
        e->deck.update(e->p, e->tail <= 0 && !e->noise.audible());
    if (c >= CloseMic && c <= Orientation)
        e->mics.update(e->p, e->tail <= 0, e->model);
    if (e->tail <= 0 && c == Room)
        e->wet = value * .01f;
    if (e->tail <= 0 && (c == Soundboard || c == Lid))
        (e->model == Instrument::Grand ? e->grand : e->uprightCase).reset(e->p);
    // Moving a stopped tape head needs no pitch glide on the next attack.
    if (c == Wow || c == Flutter || c == WowRate || c == FlutterRate || c == Irregularity)
        e->tape.update(e->p, e->tail <= 0, c);
    if (c >= TapeTone && c <= PopSize)
        e->noise.update(e->p, e->tail <= 0 && !e->noise.audible(), c);
}
void Piano::noteOn(int k, float v, int id, int ch, float cents) {
    if (k < 21 || k > 108 || !std::isfinite(v))
        return;
    if (v <= 0) {
        noteOff(k, .5f, id, ch);
        return;
    }
    e->strike(k, std::min(1.f, v), id, ch, std::isfinite(cents) ? clamp(cents, -120.f, 120.f) : 0.f);
}
void Piano::noteOff(int k, float v, int id, int ch) {
    v = std::isfinite(v) ? clamp(v, 0.f, 1.f) : .5f;
    Voice *found = nullptr;
    for (auto &w : e->voices)
        if (w.active && w.held && w.channel == ch &&
            (id >= 0 ? (w.id == id && (k < 0 || w.key == k)) : w.key == k) && (!found || w.age > found->age))
            found = &w;
    if (!found)
        return;
    found->held = false;
    found->release = .85f + .3f * v;
    if (found->key < 89) {
        e->haveDampers = true;
        e->pendingDamper[found->key - 21] =
            found->actionGain * (.0075f + .0175f * found->velocity) * (.55f + .9f * v);
    }
    e->action(Motion::KeyReturn, found->key,
              found->actionGain * (.0018f + .0066f * found->velocity) * (.72f + .56f * v), v, found->age);
}
void Piano::render(float *l, float *r, int n) {
    while (n > 0) {
        // A pedal can start action noise even with all strings at rest.
        const bool atRest = e->idle && e->tail <= 0 && !e->haveDampers && !e->dirty;
        const int count = atRest ? n : std::min(block, n);
        e->pedalElapsed += std::min(count, int(e->rate) - e->pedalElapsed);
        Stereo y[block]{};
        if (atRest || !e->process(y, count)) {
            e->background(l, r, count);
        } else {
            for (int i = 0; i < count; ++i) {
                l[i] = y[i].l;
                r[i] = y[i].r;
            }
        }
        e->samples += count;
        l += count;
        r += count;
        n -= count;
    }
}
} // namespace bppiano
