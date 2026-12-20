#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "Piano.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include <iostream>
#include <fstream>
#include <time.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace Steinberg;
using namespace Steinberg::Vst;
int main(int argc, char **argv) {
    if (argc < 3)
        return 1;
    std::string err;
    auto module = VST3::Hosting::Module::create(argv[1], err);
    if (!module) {
        std::cerr << err;
        return 2;
    }
    auto factory = module->getFactory();
    PlugProvider provider(factory, factory.classInfos().front());
    if (!provider.initialize())
        return 3;
    auto c = provider.getComponentPtr();
    FUnknownPtr<IAudioProcessor> fx(c);
    FUnknownPtr<IMidiMapping> midi(c);
    for (auto cc : {64, 66, 67}) {
        ParamID id;
        if (!midi || midi->getMidiControllerAssignment(0, 0, cc, id) != kResultOk ||
            id != ParamID(cc == 64   ? bppiano::Sustain
                          : cc == 66 ? bppiano::Sostenuto
                                     : bppiano::Soft))
            return 4;
    }
    const int block = argc > 3 ? std::stoi(argv[3]) : 128;
    bool dbl = argc > 4 && !std::strcmp(argv[4], "double");
    ProcessSetup s{kOffline, dbl ? kSample64 : kSample32, block, std::stod(argv[2])};
    if (fx->setupProcessing(s) != kResultOk)
        return 5;
    if (argc == 6 && std::strcmp(argv[5], "bench") && std::strcmp(argv[5], "legacy")) {
        std::ifstream input(argv[5], std::ios::binary);
        std::vector<char> bytes{std::istreambuf_iterator<char>(input), {}};
        MemoryStream state(bytes.data(), bytes.size());
        if (bytes.empty() || c->setState(&state) != kResultOk)
            return 17;
    }
    c->activateBus(kAudio, kOutput, 0, true);
    c->activateBus(kEvent, kInput, 0, true);
    c->setActive(true);
    fx->setProcessing(true);
    struct Msg {
        int at, kind, key;
        float v;
    } a;
    std::vector<Msg> msgs;
    while (std::cin >> a.at >> a.kind >> a.key >> a.v)
        msgs.push_back(a);
    if (msgs.empty() || msgs.back().at <= 0 || block <= 0)
        return 16;
    bool benchmark = !std::strcmp(argv[argc - 1], "bench");
    uint64_t elapsed = 0;
    EventList events(1024);
    ParameterChanges params(bppiano::Count + 2);
    ProcessData d;
    ProcessContext context{};
    d.processMode = kOffline;
    d.symbolicSampleSize = s.symbolicSampleSize;
    AudioBusBuffers out;
    out.numChannels = 2;
    std::vector<float> f(2 * block), y(2 * block);
    std::vector<double> g(2 * block);
    float *fbuf[] = {f.data(), f.data() + block};
    double *dbuf[] = {g.data(), g.data() + block};
    if (dbl)
        out.channelBuffers64 = dbuf;
    else
        out.channelBuffers32 = fbuf;
    d.numOutputs = 1;
    d.outputs = &out;
    d.inputEvents = &events;
    d.inputParameterChanges = &params;
    int index = 0;
    for (int t = 0; t < msgs.back().at; t += block) {
        d.numSamples = std::min(block, msgs.back().at - t);
        params.clearQueue();
        events.clear();
        while (msgs[index].at < t + d.numSamples) {
            auto &m = msgs[index++];
            if (m.kind == 4) {
                context.state |= ProcessContext::kTempoValid;
                context.tempo = m.v;
                d.processContext = &context;
                continue;
            }
            if (m.kind == 5) {
                context.state |= ProcessContext::kTimeSigValid | ProcessContext::kProjectTimeMusicValid |
                                 ProcessContext::kPlaying;
                context.timeSigNumerator = m.key;
                context.timeSigDenominator = int(m.v);
                d.processContext = &context;
                continue;
            }
            if (m.kind == 3) {
                int32 i;
                if (m.key == 100 || m.key == 101) {
                    params.addParameterData(m.key, i)->addPoint(m.at - t, 0, i);
                    continue;
                }
                if (m.key < 0 || m.key >= bppiano::Count)
                    return 11;
                auto &spec = bppiano::controls[m.key];
                params.addParameterData(m.key, i)->addPoint(m.at - t,
                                                            (m.v - spec.low) / (spec.high - spec.low), i);
                continue;
            }
            Event ev{};
            ev.sampleOffset = m.at - t;
            if (m.kind == 1) {
                ev.type = Event::kNoteOnEvent;
                ev.noteOn.noteId = -1;
                ev.noteOn.velocity = m.v / 127;
                ev.noteOn.pitch = m.key;
            } else {
                ev.type = Event::kNoteOffEvent;
                ev.noteOff.noteId = -1;
                ev.noteOff.velocity = m.v / 127;
                ev.noteOff.pitch = m.key;
            }
            events.addEvent(ev);
        }
        if (context.state & ProcessContext::kPlaying)
            context.projectTimeMusic = t * context.tempo / (60 * s.sampleRate);
        auto start = benchmark ? clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) : 0;
        if (fx->process(d) != kResultOk)
            return 6;
        if (benchmark)
            elapsed += clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) - start;
        for (int i = 0; i < d.numSamples; ++i)
            for (int ch = 0; ch < 2; ++ch) {
                float v = dbl ? dbuf[ch][i] : fbuf[ch][i];
                if (!std::isfinite(v))
                    return 7;
                y[2 * i + ch] = v;
            }
        if (!benchmark)
            std::fwrite(y.data(), 8, d.numSamples, stdout);
    }
    if (benchmark)
        std::cout << elapsed * 1.e-7 * s.sampleRate / msgs.back().at << "\n";
    fx->setProcessing(false);
    c->setActive(false);
    // Session restoration must round-trip without losing any continuous setting.
    MemoryStream before, after, truncated;
    if (c->getState(&before) != kResultOk || before.getSize() < 8)
        return 8;
    before.seek(0, IBStream::kIBSeekSet, nullptr);
    if (c->setState(&truncated) == kResultOk || c->setState(&before) != kResultOk)
        return 9;
    if (c->getState(&after) != kResultOk || before.getSize() != after.getSize() ||
        std::memcmp(before.getData(), after.getData(), before.getSize()))
        return 10;
    // Older projects retain their levels and noise behavior.
    if (argc > 4 && !std::strcmp(argv[argc - 1], "legacy")) {
        using namespace bppiano;
        auto controller = provider.getControllerPtr();
        for (uint32 version : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u}) {
            MemoryStream legacy;
            float values[Sustain]{};
            values[Room] = .625f;
            float fxValues[Follow - Wow] = {.125f, .25f, .375f, .5f};
            legacy.write(&version, sizeof version, nullptr);
            legacy.write(values, sizeof values, nullptr);
            int end = version == 1   ? Wow
                      : version == 2 ? WowRate
                      : version == 3 ? Unison
                      : version == 4 ? KeyPress
                      : version == 5 ? TapeSpeed
                      : version == 6 ? VerbType
                      : version == 7 ? Model
                      : version == 8 ? DelaySync
                      : version == 9 ? ReverseMix
                      : version == 10 ? WideTuning
                      : version == 11 ? CloseAction
                                      : Follow;
            fxValues[PopSize - Wow] = .75f;
            fxValues[Model - Wow] = 1.f;
            fxValues[PingPong - Wow] = version >= 9 ? 1.f : .60f;
            fxValues[Division - Wow] = version == 7 ? 0.f : version >= 9 ? 3.f / 7 : .75f;
            if (end > Wow)
                legacy.write(fxValues, (end - Wow) * sizeof(float), nullptr);
            if (version >= 6) {
                uint32 page = 3;
                legacy.write(&page, sizeof page, nullptr);
            }
            legacy.seek(0, IBStream::kIBSeekSet, nullptr);
            if (c->setState(&legacy) != kResultOk || controller->getParamNormalized(Room) != .625)
                return 12;
            for (int i = Wow; i < Count; ++i) {
                auto &spec = controls[i];
                float expected =
                    (i < end) ? fxValues[i - Wow] : (spec.initial - spec.low) / (spec.high - spec.low);
                if (i == Follow)
                    expected = 1.f;
                if (version >= 7 && version <= 8) {
                    if (i == Division)
                        expected = (version == 7 ? 3.f : 5.f) / 7.f;
                    if (i == DelaySync)
                        expected = version == 7 ? 0 : 1;
                    if (i == DelayHigh)
                        expected = 150.f / 19500;
                    if (i == PingPong)
                        expected = 1;
                    if (i == PingWidth)
                        expected = .8f;
                    if (i == Model && version == 8)
                        expected = .5f;
                }
                if (std::abs(controller->getParamNormalized(i) - expected) > 1.e-6)
                    return 13;
            }
        }
        before.seek(0, IBStream::kIBSeekSet, nullptr);
        if (c->setState(&before) != kResultOk)
            return 14;
        for (int i = Wow; i < VerbType; ++i)
            if (std::abs(controller->getParamNormalized(i) - (i == TapeSpeed ? 1. / 3 : .5)) > 1.e-6)
                return 15;
    }
}
