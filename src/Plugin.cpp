#include <juce_audio_basics/juce_audio_basics.h>
#include "Editor.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/futils.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "Piano.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <bit>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace bppiano;
namespace {
const FUID uid(0x2BBBD1A9, 0xF5D44C49, 0x9D3A71BE, 0x156A8E56);
constexpr ParamID panicId = 100, notesOffId = 101;
// Use the SDK's discrete automation boundaries for stepped parameters.
double normalizedValue(int id, double value) {
    value = std::clamp(value, 0., 1.);
    if (choices(id)) {
        int steps = int(controls[id].high);
        return FromNormalized(value, steps) / double(steps);
    }
    return value;
}
struct State {
    uint32 version = 10;
    float values[Sustain];
    float additional[Count - Wow]{};
    uint32 page = 0;
};
class Grand final : public SingleComponentEffect, public IMidiMapping {
    Piano piano;
    Parameters params;
    void assign(int i, double value) {
        if (!std::isfinite(value))
            return;
        float v = normalizedValue(i, value);
        if (i == panicId || i == notesOffId) {
            piano.reset();
            return;
        }
        if (i < 0 || i >= Count)
            return;
        params.update(i, v);
        auto &spec = controls[i];
        piano.set(i, spec.low + v * (spec.high - spec.low));
    }
    void applyState() {
        for (int word = 0; word < 2; ++word) {
            auto &pending = params.pending[word];
            if (!pending.load(std::memory_order_relaxed))
                continue;
            auto mask = pending.exchange(0);
            while (mask) {
                int i = 64 * word + std::countr_zero(mask);
                mask &= mask - 1;
                const auto &s = controls[i];
                piano.set(i, s.low + params.values[i].load() * (s.high - s.low));
            }
        }
    }

  public:
    static FUnknown *make(void *) { return static_cast<IComponent *>(new Grand); }
    DELEGATE_REFCOUNT(SingleComponentEffect)
    tresult PLUGIN_API queryInterface(const TUID id, void **obj) override {
        QUERY_INTERFACE(id, obj, IMidiMapping::iid, IMidiMapping)
        return SingleComponentEffect::queryInterface(id, obj);
    }
    tresult PLUGIN_API getMidiControllerAssignment(int32 bus, int16 channel, CtrlNumber cc,
                                                   ParamID &id) override {
        if (bus || channel < 0 || channel >= 16)
            return kResultFalse;
        switch (cc) {
        case 64:
            id = Sustain;
            break;
        case 66:
            id = Sostenuto;
            break;
        case 67:
            id = Soft;
            break;
        case 120:
            id = panicId;
            break;
        case 123:
            id = notesOffId;
            break;
        default:
            return kResultFalse;
        }
        return kResultTrue;
    }
    tresult PLUGIN_API initialize(FUnknown *context) override {
        auto res = SingleComponentEffect::initialize(context);
        if (res != kResultOk)
            return res;
        addUnit(new Unit(STR16("BP Piano"), kRootUnitId, kNoParentUnitId));
        processContextRequirements.needTempo()
            .needTimeSignature()
            .needProjectTimeMusic()
            .needBarPositionMusic()
            .needTransportState();
        constexpr UnitID pageUnits[] = {1, 3, 6, 20, 16};
        static_assert(std::size(pageUnits) == std::size(pages));
        addEventInput(STR16("Piano"), 16);
        addAudioOutput(STR16("Stereo"), SpeakerArr::kStereo);
        for (int page = 0; page < int(std::size(pages)); ++page) {
            addUnit(new Unit(pages[page], pageUnits[page]));
            for (const auto &section : sections) {
                if (int(section.page) != page)
                    continue;
                addUnit(new Unit(section.title, section.unit, pageUnits[page]));
                for (int j = 0; j < section.count; ++j) {
                    int i = section.members[j];
                    auto &s = controls[i];
                    if (auto labels = choices(i)) {
                        auto *list = new StringListParameter(
                            s.name, i, nullptr,
                            ParameterInfo::kCanAutomate |
                                ((toggle(i) || i == ReverseLength) ? 0 : ParameterInfo::kIsList),
                            section.unit);
                        for (int n = 0; n <= int(s.high); ++n)
                            list->appendString(labels[n]);
                        list->getInfo().defaultNormalizedValue = list->toNormalized(s.initial);
                        list->setNormalized(list->getInfo().defaultNormalizedValue);
                        parameters.addParameter(list);
                        params.values[i] = list->getNormalized();
                        continue;
                    }
                    auto *p = new RangeParameter(s.name, i, s.unit, s.low, s.high, s.initial, 0,
                                                 ParameterInfo::kCanAutomate, section.unit);
                    p->setPrecision(s.step < 1 ? 2 : 1);
                    parameters.addParameter(p);
                    params.values[i] = p->getNormalized();
                }
            }
        }
        parameters.addParameter(STR16("All sound off"), nullptr, 0, 0, ParameterInfo::kIsHidden, panicId);
        parameters.addParameter(STR16("All notes off"), nullptr, 0, 0, ParameterInfo::kIsHidden, notesOffId);
        return kResultOk;
    }
    IPlugView *PLUGIN_API createView(FIDString name) override {
        return name && std::strcmp(name, ViewType::kEditor) == 0 ? createEditor(*this, params) : nullptr;
    }
    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue v) override {
        if (!std::isfinite(v))
            return kInvalidArgument;
        v = normalizedValue(id, v);
        const auto result = SingleComponentEffect::setParamNormalized(id, v);
        if (id < Count && result == kResultOk)
            params.update(id, float(v));
        return result;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement *, int32 ni, SpeakerArrangement *out,
                                          int32 no) override {
        return ni == 0 && no == 1 && out && out[0] == SpeakerArr::kStereo ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 || size == kSample64 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup &s) override {
        if (!std::isfinite(s.sampleRate) || s.sampleRate < 1000 || s.sampleRate > 1500000)
            return kResultFalse;
        auto res = SingleComponentEffect::setupProcessing(s);
        if (res == kResultOk) {
            applyState();
            piano.setup(s.sampleRate);
        }
        return res;
    }
    tresult PLUGIN_API setActive(TBool) override {
        applyState();
        piano.reset();
        return kResultOk;
    }
    tresult PLUGIN_API setProcessing(TBool on) override {
        if (!on) {
            for (int i = Sustain; i <= Soft; ++i)
                assign(i, 0);
            piano.reset();
        }
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }
    tresult PLUGIN_API getState(IBStream *stream) override {
        State s;
        s.page = params.selectedPage.load();
        for (int i = 0; i < Sustain; ++i)
            s.values[i] = params.values[i];
        for (int i = Wow; i < Count; ++i)
            s.additional[i - Wow] = params.values[i];
        int32 n = 0;
        return stream && stream->write(&s, sizeof s, &n) == kResultOk && n == sizeof s ? kResultOk
                                                                                       : kResultFalse;
    }
    tresult PLUGIN_API setComponentState(IBStream *stream) override { return setState(stream); }
    tresult PLUGIN_API setState(IBStream *stream) override {
        State s;
        auto read = [&](void *data, int32 size) {
            int32 n = 0;
            return stream && stream->read(data, size, &n) == kResultOk && n == size;
        };
        // Older projects only store the controls that existed at the time.
        if (!read(&s.version, sizeof s.version) || s.version < 1 || s.version > 10 ||
            !read(s.values, sizeof s.values))
            return kResultFalse;
        int end = s.version == 1   ? Wow
                  : s.version == 2 ? WowRate
                  : s.version == 3 ? Unison
                  : s.version == 4 ? KeyPress
                  : s.version == 5 ? TapeSpeed
                  : s.version == 6 ? VerbType
                  : s.version == 7 ? Model
                  : s.version == 8 ? DelaySync
                  : s.version == 9 ? ReverseMix
                                   : Count;
        if (end > Wow && !read(s.additional, (end - Wow) * sizeof(float)))
            return kResultFalse;
        for (int i = end; i < Count; ++i) {
            auto &spec = controls[i];
            s.additional[i - Wow] = (spec.initial - spec.low) / (spec.high - spec.low);
        }
        if (s.version >= 6 && (!read(&s.page, sizeof s.page) || s.page >= std::size(pages)))
            return kResultFalse;
        auto invalid = [](float v) { return !std::isfinite(v) || v < 0 || v > 1; };
        if (std::any_of(std::begin(s.values), std::end(s.values), invalid) ||
            std::any_of(std::begin(s.additional), std::end(s.additional), invalid))
            return kResultFalse;
        if (s.version == 8) {
            // The fourth 1.8 model was Classic Upright.
            int model = FromNormalized(s.additional[Model - Wow], 3);
            s.additional[Model - Wow] = model == 3 ? .5f : model * .5f;
        }
        if (s.version == 7 || s.version == 8) {
            int division = FromNormalized(s.additional[Division - Wow], 8);
            s.additional[DelaySync - Wow] = division ? 1.f : 0.f;
            s.additional[Division - Wow] = (division ? division - 1 : 3) / 7.f;
            float hz = 650.f * std::exp2(4.5f * s.additional[DelayHigh - Wow]);
            s.additional[DelayHigh - Wow] = (hz - 500) / 19500;
            float ping = s.additional[PingPong - Wow];
            s.additional[PingPong - Wow] = ping > 0 ? 1.f : 0.f;
            if (ping > 0)
                s.additional[PingWidth - Wow] = .5f + .5f * ping;
        }
        for (int i = 0; i < Sustain; ++i)
            setParamNormalized(i, s.values[i]);
        for (int i = Wow; i < Count; ++i)
            setParamNormalized(i, s.additional[i - Wow]);
        if (s.version < 10) {
            constexpr Page oldTabs[] = {Page::Piano, Page::Mix, Page::Tape, Page::FX, Page::Reverb};
            s.page = uint32(oldTabs[s.page]);
        }
        params.selectedPage.store(s.page);
        for (int i = 0; i < 2; ++i)
            params.pending[i].fetch_or(savedMask[i]);
        params.restored.fetch_add(1);
        return kResultOk;
    }
    tresult PLUGIN_API process(ProcessData &d) override {
        juce::ScopedNoDenormals noDenormals;
        applyState();

        // Merge timestamped pedal/parameter queues and note events without allocating.
        struct Curve {
            IParamValueQueue *q = nullptr;
            int index = 0, at = 0;
            double v = 0;
            void advance() {
                if (index >= q->getPointCount() || q->getPoint(index++, at, v) != kResultOk)
                    q = nullptr;
            }
        } curves[Count + 2];
        int count = 0;
        if (auto *changes = d.inputParameterChanges) {
            for (int i = 0; i < changes->getParameterCount() && count < Count + 2; ++i) {
                auto *q = changes->getParameterData(i);
                if (!q)
                    continue;
                auto &c = curves[count++];
                c.q = q;
                c.advance();
            }
        }
        int index = 0, total = d.inputEvents ? d.inputEvents->getEventCount() : 0;
        Event ev{};
        auto next = [&]() { return index < total && d.inputEvents->getEvent(index++, ev) == kResultOk; };
        bool have = next();
        bool valid = d.numOutputs > 0 && d.outputs && d.outputs[0].numChannels >= 2 &&
                     d.outputs[0].channelBuffers32 && d.outputs[0].channelBuffers32[0] &&
                     d.outputs[0].channelBuffers32[1];
        if (valid)
            d.outputs[0].silenceFlags = 0;
        int pos = 0;
        for (;;) {
            int end = d.numSamples;
            for (int i = 0; i < count; ++i) {
                auto &c = curves[i];
                while (c.q && (c.at <= pos || !d.numSamples)) {
                    assign(c.q->getParameterId(), c.v);
                    c.advance();
                }
                if (c.q)
                    end = std::min(end, c.at);
            }
            while (have && ev.sampleOffset <= pos) {
                if (ev.type == Event::kNoteOnEvent) {
                    auto &a = ev.noteOn;
                    piano.noteOn(a.pitch, a.velocity, a.noteId, a.channel, a.tuning);
                } else if (ev.type == Event::kNoteOffEvent) {
                    auto &a = ev.noteOff;
                    piano.noteOff(a.pitch, a.velocity, a.noteId, a.channel);
                }
                have = next();
            }
            if (pos >= d.numSamples)
                break;
            if (have)
                end = std::min(end, ev.sampleOffset);
            if (auto *ctx = d.processContext; ctx && pos == 0) {
                auto flags = ctx->state;
                bool playing =
                    (flags & ProcessContext::kPlaying) && (flags & ProcessContext::kProjectTimeMusicValid);
                double meter = (flags & ProcessContext::kTimeSigValid) && ctx->timeSigDenominator > 0
                                   ? 4. * ctx->timeSigNumerator / ctx->timeSigDenominator
                                   : 0;
                piano.setTransport(flags & ProcessContext::kTempoValid ? ctx->tempo : 0, meter,
                                   playing ? ctx->projectTimeMusic : 0,
                                   flags & ProcessContext::kBarPositionValid ? ctx->barPositionMusic : 0,
                                   playing);
            }
            if (valid && d.symbolicSampleSize == kSample32) {
                auto **out = d.outputs[0].channelBuffers32;
                piano.render(out[0] + pos, out[1] + pos, end - pos);
            } else {
                float l[128], r[128];
                while (pos < end) {
                    int n = std::min(end - pos, 128);
                    piano.render(l, r, n);
                    if (valid) {
                        auto **out = d.outputs[0].channelBuffers64;
                        std::copy_n(l, n, out[0] + pos);
                        std::copy_n(r, n, out[1] + pos);
                    }
                    pos += n;
                }
            }
            pos = end;
        }
        return kResultOk;
    }
};
} // namespace
BEGIN_FACTORY_DEF("Blind Producers", "", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(uid), PClassInfo::kManyInstances, kVstAudioEffectClass, "BP Piano", 0,
           "Instrument|Piano", "1.0.0", kVstVersionString, Grand::make)
END_FACTORY
