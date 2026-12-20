#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bppiano::ui {
using namespace juce;
inline const Colour ink(0xff111419), card(0xff20242b), surface(0xff181b21), line(0xff393e47),
    accent(0xffefc383), white(0xfff6f4f0), muted(0xffbac1cb), focusRing(0xffffdc9c);

inline void frame(Graphics &g, Rectangle<float> r, bool focused, bool hover = false) {
    g.setColour(hover ? line : ink);
    g.fillRoundedRectangle(r, 6);
    g.setColour(focused ? focusRing : Colour(0xff505661));
    g.drawRoundedRectangle(r.reduced(focused ? 1.f : .5f), 6, focused ? 2.f : 1.f);
}
inline void arrow(Graphics &g, float x, float y, float angle) {
    Path p;
    p.startNewSubPath(-4, -2);
    p.lineTo(0, 2);
    p.lineTo(4, -2);
    g.strokePath(p, PathStrokeType(1.7f, PathStrokeType::curved, PathStrokeType::rounded),
                 AffineTransform::rotation(angle).translated(x, y));
}

struct Theme final : LookAndFeel_V4 {
    Theme() {
        setColour(ComboBox::textColourId, white);
        setColour(TextEditor::textColourId, white);
        setColour(TextEditor::highlightColourId, accent);
        setColour(TextEditor::highlightedTextColourId, ink);
        setColour(CaretComponent::caretColourId, accent);
        setColour(PopupMenu::backgroundColourId, card);
        setColour(PopupMenu::textColourId, white);
        setColour(PopupMenu::highlightedBackgroundColourId, accent);
        setColour(PopupMenu::highlightedTextColourId, ink);
    }
    void drawComboBox(Graphics &g, int w, int h, bool down, int, int, int, int, ComboBox &c) override {
        frame(g, c.getLocalBounds().toFloat(), c.hasKeyboardFocus(true), down || c.isMouseOver(true));
        g.setColour(accent);
        arrow(g, w - 15, h * .5f, 0);
    }
    Font getComboBoxFont(ComboBox &) override { return Font(FontOptions(15.f)); }
    void positionComboBoxText(ComboBox &c, Label &label) override {
        label.setFont(getComboBoxFont(c));
        label.setBorderSize(BorderSize<int>(0));
        label.setBounds(11, 0, c.getWidth() - 37, c.getHeight());
    }
    void fillTextEditorBackground(Graphics &g, int, int, TextEditor &field) override {
        frame(g, field.getLocalBounds().toFloat(), field.hasKeyboardFocus(true));
    }
    void drawTextEditorOutline(Graphics &, int, int, TextEditor &) override {}
    void drawToggleButton(Graphics &g, ToggleButton &button, bool over, bool) override {
        auto r = button.getLocalBounds().toFloat();
        bool on = button.getToggleState();
        if (button.hasKeyboardFocus(false)) {
            g.setColour(focusRing);
            g.drawRoundedRectangle(r.reduced(1), 5, 1.5f);
        }
        g.setFont(15.f);
        g.setColour(white);
        g.drawText(button.getButtonText(), r.reduced(6, 0), Justification::centredLeft);
        float x = r.getRight() - 43, y = r.getCentreY() - 10;
        g.setColour((on ? accent : Colour(0xff515965)).brighter(over ? .15f : 0.f));
        g.fillRoundedRectangle(x, y, 36, 20, 10);
        g.setColour(on ? ink : white);
        g.fillEllipse(x + (on ? 19 : 3), y + 3, 14, 14);
    }
};
} // namespace bppiano::ui
