#pragma once
#include <juce_core/juce_core.h>
#if !JUCE_WINDOWS
#include <juce_gui_basics/juce_gui_basics.h>
#endif

namespace bppiano::ui {
class Announcer {
#if JUCE_WINDOWS
    struct Reader;
    std::unique_ptr<Reader> reader;

  public:
    Announcer();
    ~Announcer();
    void operator()(const juce::String &message);
#else
  public:
    void operator()(const juce::String &message) const {
        using Handler = juce::AccessibilityHandler;
        Handler::postAnnouncement(message, Handler::AnnouncementPriority::high);
    }
#endif
};
} // namespace bppiano::ui
