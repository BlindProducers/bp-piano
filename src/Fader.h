#pragma once
#include "Piano.h"
#include "Popup.h"
#include "Theme.h"
#include <sstream>

namespace bppiano::ui {
inline String text(const char16_t *s) {
    return String(CharPointer_UTF16(reinterpret_cast<const CharPointer_UTF16::CharType *>(s)));
}
inline String number(double value) {
    return String(value, 2).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
}
class Entry final : public TextEditor {
  public:
    std::function<void(bool)> move;
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key))
            return false;
        int k = key.getKeyCode();
        if (k == juce::KeyPress::tabKey)
            move(key.getModifiers().isShiftDown());
        else if (k == juce::KeyPress::returnKey)
            onReturnKey();
        else if (k == juce::KeyPress::escapeKey)
            onEscapeKey();
        else
            return TextEditor::keyPressed(key);
        return true;
    }
};

class Fader final : public Component {
    int id;
    const Spec &spec;
    double value;
    bool dragging = false;
    Entry entry;

    String editable() const {
        if (id == ReverseLength)
            return text(reverseNames[int(value)]);
        return number(id == TapeSpeed ? tapeSpeeds[int(value)] : value);
    }
    String display() const {
        if (id == ReverseLength)
            return editable();
        return editable() + (id == Orientation ? String::charToString(0xb0) : " " + text(spec.unit));
    }
    bool parse(String s) {
        s = s.trim().replaceCharacter(',', '.');
        if (id == ReverseLength) {
            for (int i = 0; i < int(std::size(reverseNames)); ++i)
                if (s.equalsIgnoreCase(text(reverseNames[i]))) {
                    change(i);
                    return true;
                }
            return false;
        }
        double x = 0;
        std::istringstream input(s.toStdString());
        input.imbue(std::locale::classic());
        if (!(input >> x) || !input.eof() || !std::isfinite(x))
            return false;
        if (id == TapeSpeed) {
            auto it = std::find(std::begin(tapeSpeeds), std::end(tapeSpeeds), x);
            if (it == std::end(tapeSpeeds))
                return false;
            x = it - std::begin(tapeSpeeds);
        }
        change(x);
        return true;
    }
    void change(double x) {
        if (!std::isfinite(x))
            return;
        auto q = choices(id) ? 1.0 : spec.step * .1;
        x = std::clamp(std::round(x / q) * q, double(spec.low), double(spec.high));
        if (std::abs(x - value) < 0.00001)
            return;
        if (!dragging)
            gesture(true);
        write(x);
        if (!dragging)
            gesture(false);
    }
    void typeValue() {
        entry.setText(editable(), false);
        entry.setVisible(true);
        setFocusContainerType(FocusContainerType::focusContainer);
        entry.grabKeyboardFocus();
        entry.selectAll();
    }
    struct Value final : AccessibilityValueInterface {
        Fader &owner;
        explicit Value(Fader &o) : owner(o) {}
        bool isReadOnly() const override { return false; }
        double getCurrentValue() const override { return owner.value; }
        void setValue(double v) override { owner.change(v); }
        String getCurrentValueAsString() const override {
            return owner.id == TapeSpeed ? owner.editable() + " inches per second" : owner.display();
        }
        void setValueAsString(const String &s) override { owner.parse(s); }
        AccessibleValueRange getRange() const override {
            auto &s = owner.spec;
            return {{s.low, s.high}, s.step};
        }
    };
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<AccessibilityHandler>(
            *this, AccessibilityRole::slider,
            AccessibilityActions().addAction(AccessibilityActionType::press, [this] { typeValue(); }),
            AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
    }
    Rectangle<int> valueBox() const { return {getWidth() - 88, 1, 76, 24}; }
    void paint(Graphics &g) override {
        auto r = getLocalBounds().toFloat().reduced(3, 1);
        bool focused = hasKeyboardFocus(true);
        if (focused || isMouseOver(true)) {
            g.setColour(white.withAlpha(.045f));
            g.fillRoundedRectangle(r, 5);
            if (focused) {
                g.setColour(focusRing);
                g.drawRoundedRectangle(r, 5, 1.5f);
            }
        }
        auto box = valueBox();
        g.setColour(white);
        g.setFont(15.f);
        g.drawFittedText(getTitle(), 14, 1, box.getX() - 12, 24, Justification::centredLeft, 1);
        g.setColour(accent);
        g.setFont(FontOptions(14.f, Font::bold));
        g.drawFittedText(display(), box.reduced(2, 0), Justification::centredRight, 1);
        float w = getWidth() - 32.f, x = w * float((value - spec.low) / (spec.high - spec.low));
        g.setColour(Colour(0xff505762));
        g.fillRoundedRectangle(16, 31, w, 3, 1.5f);
        g.setColour(accent);
        g.fillRoundedRectangle(16, 31, x, 3, 1.5f);
        g.setColour(ink);
        g.fillEllipse(9 + x, 25.5f, 14, 14);
        g.setColour(focused ? focusRing : white);
        g.fillEllipse(10.5f + x, 27, 11, 11);
    }
    void mouseEnter(const MouseEvent &) override { repaint(); }
    void mouseExit(const MouseEvent &) override { repaint(); }
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    void resized() override { entry.setBounds(valueBox()); }
    void mouseDown(const MouseEvent &e) override {
        grabKeyboardFocus();
        if (valueBox().contains(e.getPosition()))
            typeValue();
        else if (e.getNumberOfClicks() > 1)
            change(spec.initial);
        else if (e.y >= 24) {
            dragging = true;
            gesture(true);
            mouseDrag(e);
        }
    }
    void mouseDrag(const MouseEvent &e) override {
        if (dragging)
            change(spec.low + (spec.high - spec.low) * (e.x - 16.) / (getWidth() - 32));
    }
    void mouseUp(const MouseEvent &) override { endDrag(); }

  public:
    std::function<void(double)> write;
    std::function<void(bool)> gesture;
    explicit Fader(int control) : id(control), spec(controls[id]), value(spec.initial) {
        setWantsKeyboardFocus(true);
        entry.setTitle(text(spec.name));
        entry.setFont(Font(FontOptions(14.f)));
        entry.setInputRestrictions(24);
        entry.onReturnKey = [this] { finish(true, true); };
        entry.onEscapeKey = [this] { finish(false, true); };
        entry.onFocusLost = [this] { finish(true, false); };
        addChildComponent(entry);
    }
    void endDrag() {
        if (std::exchange(dragging, false))
            gesture(false);
    }
    void setMove(std::function<void(bool)> fn) { entry.move = std::move(fn); }
    bool finish(bool accept, bool focus) {
        if (!entry.isVisible())
            return true;
        if (accept && !parse(entry.getText()) && focus) {
            entry.selectAll();
            AccessibilityHandler::postAnnouncement(id == ReverseLength ? "Invalid length"
                                                   : id == TapeSpeed   ? "Invalid tape speed"
                                                                       : "Invalid number",
                                                   AccessibilityHandler::AnnouncementPriority::high);
            return false;
        }
        entry.setVisible(false);
        setFocusContainerType(FocusContainerType::none);
        if (focus)
            grabKeyboardFocus();
        repaint();
        return true;
    }
    void update(double v) {
        if (std::abs(value - v) < .00001)
            return;
        value = v;
        repaint();
        if (auto *h = getAccessibilityHandler())
            h->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
    }
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key))
            return false;
        int k = key.getKeyCode();
        double step = spec.step * (key.getModifiers().isShiftDown() && !choices(id) ? .1 : 1.);
        if (k == juce::KeyPress::upKey || k == juce::KeyPress::rightKey)
            change(value + step);
        else if (k == juce::KeyPress::downKey || k == juce::KeyPress::leftKey)
            change(value - step);
        else if (k == juce::KeyPress::pageUpKey)
            change(value + 10 * spec.step);
        else if (k == juce::KeyPress::pageDownKey)
            change(value - 10 * spec.step);
        else if (k == juce::KeyPress::homeKey)
            change(spec.low);
        else if (k == juce::KeyPress::endKey)
            change(spec.high);
        else if (k == juce::KeyPress::backspaceKey || k == juce::KeyPress::deleteKey)
            change(spec.initial);
        else if (k == juce::KeyPress::returnKey)
            typeValue();
        else
            return false;
        return true;
    }
};
} // namespace bppiano::ui
