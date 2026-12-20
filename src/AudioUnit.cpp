#include "Editor.h"
#include <algorithm>
#include <cmath>

namespace bppiano {
namespace {
juce::String parameterText(const char16_t *value) {
    return juce::String(
        juce::CharPointer_UTF16(reinterpret_cast<const juce::CharPointer_UTF16::CharType *>(value)));
}

class Parameter final : public juce::AudioProcessorParameterWithID {
    Parameters &params;
    const int id;
    const Spec &spec;

    float normalized(float value) const {
        return std::clamp((value - spec.low) / (spec.high - spec.low), 0.f, 1.f);
    }

  public:
    Parameter(Parameters &p, int i)
        : AudioProcessorParameterWithID(
              {"bp" + juce::String(i), 1}, parameterText(controls[i].name),
              juce::AudioProcessorParameterWithIDAttributes().withLabel(parameterText(controls[i].unit))),
          params(p), id(i), spec(controls[i]) {
        params.values[id] = getDefaultValue();
    }
    float getValue() const override { return params.values[id].load(); }
    float getDefaultValue() const override { return normalized(spec.initial); }
    void setValue(float v) override {
        if (!std::isfinite(v))
            return;
        v = std::clamp(v, 0.f, 1.f);
        if (choices(id))
            v = std::round(v * spec.high) / spec.high;
        params.update(id, v);
        params.pending[id / 64].fetch_or(bit(id));
    }
    bool isDiscrete() const override { return choices(id) != nullptr; }
    int getNumSteps() const override {
        return isDiscrete() ? int(spec.high) + 1 : AudioProcessorParameter::getNumSteps();
    }
    juce::String getText(float value, int) const override {
        if (auto names = choices(id))
            return parameterText(names[juce::roundToInt(std::clamp(value, 0.f, 1.f) * spec.high)]);
        return juce::String(spec.low + value * (spec.high - spec.low), 2);
    }
    float getValueForText(const juce::String &text) const override {
        if (auto names = choices(id)) {
            for (int i = 0; i <= spec.high; ++i)
                if (text.equalsIgnoreCase(parameterText(names[i])))
                    return normalized(float(i));
            return getValue();
        }
        return normalized(text.getFloatValue());
    }
};

class InstrumentUnit final : public juce::AudioProcessor {
    Piano piano;
    Parameters params;

    void midiEvent(const juce::uint8 *data) {
        const int channel = data[0] & 15, key = data[1] & 127, value = data[2] & 127;
        const float velocity = value / 127.f;
        switch (data[0] & 0xf0) {
        case 0x90:
            if (value) {
                piano.noteOn(key, velocity, -1, channel);
                break;
            }
            [[fallthrough]];
        case 0x80:
            piano.noteOff(key, velocity, -1, channel);
            break;
        case 0xb0:
            if (key == 120 || key == 123) {
                piano.reset();
            } else if (key == 64 || key == 66 || key == 67) {
                int id = key == 64 ? Sustain : key == 66 ? Sostenuto : Soft;
                params.update(id, velocity);
                piano.set(id, velocity * controls[id].high);
            }
            break;
        }
    }

  public:
    InstrumentUnit()
        : AudioProcessor(BusesProperties().withOutput("Stereo", juce::AudioChannelSet::stereo(), true)) {
        for (int i = 0; i < Count; ++i)
            addParameter(new Parameter(params, i));
    }
    const juce::String getName() const override { return "BP Piano"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor *createEditor() override { return bppiano::createEditor(*this, params); }
    bool isBusesLayoutSupported(const BusesLayout &layout) const override {
        return layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void prepareToPlay(double rate, int) override {
        params.apply(piano);
        piano.setup(rate);
    }
    // AudioUnitReset clears voices and tails while retaining the host's parameter values.
    void reset() override { piano.reset(); }
    void releaseResources() override { reset(); }
    void processBlock(juce::AudioBuffer<float> &audio, juce::MidiBuffer &midi) override {
        juce::ScopedNoDenormals noDenormals;
        params.apply(piano);
        juce::AudioPlayHead::PositionInfo pos;
        if (auto *head = getPlayHead())
            if (auto current = head->getPosition())
                pos = *current;
        auto signature = pos.getTimeSignature();
        double bar =
            signature && signature->denominator > 0 ? 4. * signature->numerator / signature->denominator : 0;
        bool playing = pos.getIsPlaying() && pos.getPpqPosition().hasValue();
        piano.setTransport(pos.getBpm().orFallback(0), bar, playing ? *pos.getPpqPosition() : 0,
                           pos.getPpqPositionOfLastBarStart().orFallback(0), playing);

        int offset = 0;
        auto renderTo = [&](int end) {
            if (end > offset) {
                piano.render(audio.getWritePointer(0, offset), audio.getWritePointer(1, offset),
                             end - offset);
                offset = end;
            }
        };
        for (auto event : midi) {
            if (event.numBytes != 3)
                continue;
            renderTo(std::min(audio.getNumSamples(), event.samplePosition));
            midiEvent(event.data);
        }
        renderTo(audio.getNumSamples());
        midi.clear();
    }
    void getStateInformation(juce::MemoryBlock &out) override {
        State state(params);
        out.replaceAll(&state, sizeof state);
    }
    void setStateInformation(const void *data, int size) override {
        State state;
        if (!data || size < int(sizeof state.version))
            return;
        std::memcpy(&state.version, data, sizeof state.version);
        if (state.version >= 10 && state.version <= 12) {
            // The page follows the last parameter present in the saved version.
            const int end = state.version == 10 ? WideTuning : state.version == 11 ? CloseAction : Follow;
            const auto prefix = offsetof(State, additional) + (end - Wow) * sizeof(float);
            if (size != prefix + sizeof state.page)
                return;
            std::memcpy(&state, data, prefix);
            std::memcpy(&state.page, static_cast<const char *>(data) + prefix, sizeof state.page);
        } else if (state.version == State::currentVersion && size == sizeof state) {
            std::memcpy(&state, data, sizeof state);
        } else {
            return;
        }
        state.restoreNoiseFollow();
        if (state.page >= std::size(pages) || !state.valid())
            return;
        for (int i = 0; i < Sustain; ++i)
            getParameters()[i]->setValueNotifyingHost(state.values[i]);
        for (int i = Wow; i < Count; ++i)
            getParameters()[i]->setValueNotifyingHost(state.additional[i - Wow]);
        params.selectedPage.store(state.page);
        params.restored.fetch_add(1);
    }
};
} // namespace
} // namespace bppiano

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new bppiano::InstrumentUnit; }
