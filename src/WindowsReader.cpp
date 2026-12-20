#include "Announcer.h"
#include <prism.h>

namespace bppiano::ui {
// Resolve the private copy beside this VST3, even if another plug-in uses Prism.
// Keep the reader alive for the editor lifetime so UIA can deliver posted messages.
struct Announcer::Reader {
    juce::DynamicLibrary library{juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                                     .getSiblingFile("BP-Piano-Prism.dll")
                                     .getFullPathName()};
    decltype(&prism_shutdown) shutdown = library.getFunction<decltype(prism_shutdown)>("prism_shutdown");
    decltype(&prism_registry_id) id = library.getFunction<decltype(prism_registry_id)>("prism_registry_id");
    decltype(&prism_registry_create) create =
        library.getFunction<decltype(prism_registry_create)>("prism_registry_create");
    decltype(&prism_backend_initialize) initialize =
        library.getFunction<decltype(prism_backend_initialize)>("prism_backend_initialize");
    decltype(&prism_backend_speak) speak =
        library.getFunction<decltype(prism_backend_speak)>("prism_backend_speak");
    decltype(&prism_backend_free) release =
        library.getFunction<decltype(prism_backend_free)>("prism_backend_free");
    PrismContext *context = nullptr;
    PrismBackend *backend = nullptr;

    Reader() {
        auto init = library.getFunction<decltype(prism_init)>("prism_init");
        if (init && shutdown && id && create && initialize && speak && release)
            context = init(nullptr);
    }
    ~Reader() {
        if (backend)
            release(backend);
        if (context)
            shutdown(context);
    }
    void announce(const char *text) {
        if (!context)
            return;
        if (backend) {
            if (speak(backend, text, true) == PRISM_OK)
                return;
            release(backend);
            backend = nullptr;
        }
        // Automatic selection can fall back to a system voice.
        for (auto name : {"NVDA", "JAWS", "UIA"}) {
            auto *candidate = create(context, id(context, name));
            if (!candidate)
                continue;
            if (initialize(candidate) == PRISM_OK && speak(candidate, text, true) == PRISM_OK) {
                backend = candidate;
                return;
            }
            release(candidate);
        }
    }
};

Announcer::Announcer() = default;
Announcer::~Announcer() = default;
void Announcer::operator()(const juce::String &message) {
    if (!reader)
        reader = std::make_unique<Reader>();
    reader->announce(message.toRawUTF8());
}
} // namespace bppiano::ui
