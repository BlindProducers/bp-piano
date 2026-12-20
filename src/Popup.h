#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bppiano::ui {
using namespace juce;
inline bool plain(const juce::KeyPress &key) {
    auto m = key.getModifiers();
    return !(m.isCommandDown() || m.isCtrlDown() || m.isAltDown());
}

// Adapted from Analog Pedal's preset browser.
class AccessibleComboBox final : public ComboBox {
    bool open = false;
    bool listOpen() const { return open || isPopupActive(); }

    struct TextValue final : AccessibilityTextValueInterface {
        ComboBox &box;
        explicit TextValue(ComboBox &b) : box(b) {}
        bool isReadOnly() const override { return true; }
        String getCurrentValueAsString() const override {
            return box.getText().isEmpty() ? box.getTextWhenNothingSelected() : box.getText();
        }
        void setValueAsString(const String &) override {}
    };
    struct ComboHandler final : AccessibilityHandler {
        AccessibleComboBox &box;
        explicit ComboHandler(AccessibleComboBox &b)
            : AccessibilityHandler(b, AccessibilityRole::comboBox,
                                   AccessibilityActions()
                                       .addAction(AccessibilityActionType::press, [&b] { b.showPopup(); })
                                       .addAction(AccessibilityActionType::showMenu, [&b] { b.showPopup(); }),
                                   Interfaces{std::make_unique<TextValue>(b)}),
              box(b) {}
        AccessibleState getCurrentState() const override {
            auto state = AccessibilityHandler::getCurrentState().withAccessibleOffscreen().withExpandable();
            return box.listOpen() ? state.withExpanded() : state.withCollapsed();
        }
        String getDescription() const override { return {}; }
        String getHelp() const override { return {}; }
    };

  public:
    AccessibleComboBox() { setWantsKeyboardFocus(true); }
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<ComboHandler>(*this);
    }
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key) || listOpen() || isCurrentlyBlockedByAnotherModalComponent())
            return false;
        int k = key.getKeyCode();
        if (k == juce::KeyPress::returnKey ||
            (key.getModifiers().isShiftDown() && (k == juce::KeyPress::F10Key || k == 'M'))) {
            showPopup();
            return true;
        }
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
            return true;
        int previous = getSelectedItemIndex(), next = previous;
        if (k == juce::KeyPress::homeKey)
            next = 0;
        else if (k == juce::KeyPress::endKey)
            next = getNumItems() - 1;
        else if (k == juce::KeyPress::upKey || k == juce::KeyPress::leftKey)
            --next;
        else if (k == juce::KeyPress::downKey || k == juce::KeyPress::rightKey)
            ++next;
        else if (k == juce::KeyPress::pageDownKey)
            next += 10;
        else if (k == juce::KeyPress::pageUpKey)
            next -= 10;
        else
            return false;
        if (previous < 0 && k != juce::KeyPress::homeKey && k != juce::KeyPress::endKey)
            next = next < previous ? getNumItems() - 1 : 0;
        if (getNumItems() > 0)
            setSelectedItemIndex(jlimit(0, getNumItems() - 1, next), sendNotificationSync);
        if (getSelectedItemIndex() == previous)
            if (auto *handler = getAccessibilityHandler())
                handler->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
        return true;
    }
    void showPopup() override {
        if (open)
            return;
        auto menu = *getRootMenu();
        int id = getSelectedId();
        if (getNumItems() == 0)
            menu.addItem(1, getTextWhenNoChoicesAvailable(), false, false);
        for (PopupMenu::MenuItemIterator it(menu, true); it.next();)
            it.getItem().isTicked = it.getItem().itemID == id;
        open = true;
        menu.setLookAndFeel(&getLookAndFeel());
        auto options = PopupMenu::Options()
                           .withTargetComponent(this)
                           .withMinimumWidth(getWidth())
                           .withInitiallySelectedItem(id)
                           .withItemThatMustBeVisible(id);
        menu.showMenuAsync(options, [safe = SafePointer<AccessibleComboBox>(this)](int result) {
            if (!safe)
                return;
            safe->open = false;
            if (safe->isPopupActive())
                safe->hidePopup();
            if (result != 0) {
                if (result == safe->getSelectedId()) {
                    if (safe->onChange)
                        safe->onChange();
                } else
                    safe->setSelectedId(result, sendNotificationSync);
            }
            MessageManager::callAsync([safe] {
                if (safe && safe->hasKeyboardFocus(false))
                    if (auto *handler = safe->getAccessibilityHandler())
                        handler->grabFocus();
            });
        });
    }
};
} // namespace bppiano::ui
