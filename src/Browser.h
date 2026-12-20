#pragma once
#include "Fader.h"
#include "Presets.h"

namespace bppiano::ui {
struct Switch : ToggleButton {
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key))
            return false;
        int k = key.getKeyCode();
        if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey)
            setToggleState(!getToggleState(), sendNotificationSync);
        else if (k == juce::KeyPress::upKey || k == juce::KeyPress::rightKey || k == juce::KeyPress::endKey)
            setToggleState(true, sendNotificationSync);
        else if (k == juce::KeyPress::downKey || k == juce::KeyPress::leftKey ||
                 k == juce::KeyPress::homeKey || k == juce::KeyPress::deleteKey ||
                 k == juce::KeyPress::backspaceKey)
            setToggleState(false, sendNotificationSync);
        else
            return false;
        return true;
    }
};
class Browser final : public Component {
    using Sound = presets::Sound;
    struct ActionButton final : TextButton {
        int direction = 0;
        bool keyPressed(const juce::KeyPress &key) override {
            if (!plain(key) || (key.getKeyCode() != juce::KeyPress::returnKey &&
                                key.getKeyCode() != juce::KeyPress::spaceKey))
                return false;
            onClick();
            return true;
        }
        void paintButton(Graphics &g, bool over, bool down) override {
            frame(g, getLocalBounds().toFloat(), hasKeyboardFocus(false), over || down);
            g.setColour(direction ? accent : white);
            if (direction)
                arrow(g, getWidth() * .5f, getHeight() * .5f, -direction * MathConstants<float>::halfPi);
            else {
                g.setFont(FontOptions(15.f, Font::bold));
                g.drawText(getTitle(), getLocalBounds(), Justification::centred);
            }
        }
    };
    struct FavoriteButton final : Switch {
        void paintButton(Graphics &g, bool over, bool down) override {
            frame(g, getLocalBounds().toFloat(), hasKeyboardFocus(false), over || down);
            Path star;
            star.addStar({getWidth() * .5f, getHeight() * .5f + 1}, 5, 5.5f, 11.5f);
            g.setColour(getToggleState() ? accent : muted);
            if (getToggleState())
                g.fillPath(star);
            else
                g.strokePath(star, PathStrokeType(1.7f, PathStrokeType::curved));
        }
    };
    struct Current final : Label {
        void paint(Graphics &g) override {
            auto r = getLocalBounds().toFloat();
            if (hasKeyboardFocus(false)) {
                g.setColour(focusRing);
                g.drawRoundedRectangle(r.reduced(1), 5, 1.5f);
            }
            g.setColour(white);
            g.setFont(FontOptions(18.f, Font::bold));
            g.drawText(getText(), getLocalBounds().reduced(6, 0), Justification::centred, true);
        }
        void focusGained(FocusChangeType) override { repaint(); }
        void focusLost(FocusChangeType) override { repaint(); }
    };
    presets::Library library;
    AccessibleComboBox source, preset;
    Current current;
    Entry search, name;
    ActionButton menu, previous, next, save, cancel;
    FavoriteButton favorite;
    std::unique_ptr<FileChooser> chooser;
    std::vector<int> matches;
    File selected;
    String error;

    static void announce(const String &message) {
        AccessibilityHandler::postAnnouncement(message, AccessibilityHandler::AnnouncementPriority::high);
    }
    void report(String message = {}) {
        error = message;
        repaint();
        if (error.isNotEmpty())
            announce(error);
    }
    void paint(Graphics &g) override {
        g.setColour(muted);
        g.setFont(FontOptions(14.f, Font::bold));
        if (name.isVisible())
            g.drawText("Preset name", 0, 6, 180, 22, Justification::centredLeft);
        else {
            g.drawText("Current preset", 135, 6, 284, 22, Justification::centred);
            for (Component *field : std::initializer_list<Component *>{&search, &source, &preset})
                g.drawText(field->getTitle(), field->getX() + 1, 6, field->getWidth(), 22,
                           Justification::centredLeft);
        }
        g.setColour(Colour(0xffffb1a3));
        g.drawFittedText(error, 173, 88, 249, 36, Justification::centredLeft, 1);
    }
    void saving(bool active) {
        name.setText({}, false);
        for (auto *c : getChildren())
            c->setVisible(active == (c == &name || c == &save || c == &cancel));
        changed();
        if (active)
            name.grabKeyboardFocus();
        else
            menu.grabKeyboardFocus();
        repaint();
    }
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<AccessibilityHandler>(*this, AccessibilityRole::group);
    }
    int index() const {
        for (int i = 0; i < int(matches.size()); ++i)
            if (library.items[matches[i]].file == selected)
                return i;
        return -1;
    }
    void showSelection() {
        int i = index();
        preset.setSelectedItemIndex(i, dontSendNotification);
        if (i < 0)
            preset.setTextWhenNothingSelected(matches.empty() ? "No presets" : "None");
        const auto *item = i >= 0 ? &library.items[matches[i]] : loaded();
        favorite.setToggleState(item && item->favourite, dontSendNotification);
        auto title = selected == File() ? String("Custom") : selected.getFileNameWithoutExtension();
        if (title != current.getText()) {
            current.setText(title, dontSendNotification);
            if (auto *h = current.getAccessibilityHandler())
                h->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
        }
        if (auto *h = preset.getAccessibilityHandler())
            h->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
    }
    void filter() {
        matches.clear();
        preset.clear(dontSendNotification);
        auto term = search.getText().trim();
        auto id = source.getSelectedId();
        for (int i = 0; i < int(library.items.size()); ++i) {
            auto &item = library.items[i];
            if ((id == 2 && !item.factory) || (id == 3 && item.factory) || (id == 4 && !item.favourite) ||
                (term.isNotEmpty() && !item.name.containsIgnoreCase(term)))
                continue;
            matches.push_back(i);
            preset.addItem(item.name, int(matches.size()));
        }
        showSelection();
    }
    void choose(int i, bool speak) {
        if (i < 0 || i >= int(matches.size())) {
            announce("No presets");
            return;
        }
        auto item = library.items[matches[i]];
        Sound sound;
        auto result = presets::read(item.file, sound);
        if (result.failed()) {
            library.scan();
            filter();
            report(result.getErrorMessage());
            return;
        }
        report();
        selected = item.file;
        apply(sound);
        showSelection();
        if (speak)
            announce(item.name);
    }
    void step(int direction) {
        int size = int(matches.size()), i = index();
        choose(size == 0 ? -1 : i < 0 ? (direction > 0 ? 0 : size - 1) : (i + direction + size) % size, true);
    }
    void store(String title, const Sound &sound, bool importing) {
        File file;
        auto result = library.store(title, sound, file);
        if (result.failed()) {
            filter();
            report(result.getErrorMessage());
            return;
        }
        report();
        selected = file;
        if (importing)
            apply(sound);
        library.scan();
        search.setText({}, false);
        source.setSelectedId(1, dontSendNotification);
        filter();
        if (!importing)
            saving(false);
        preset.grabKeyboardFocus();
    }
    void browse(bool importing) {
        if (chooser)
            return;
        report();
        auto snapshot = capture();
        auto initial = File::getSpecialLocation(File::userDocumentsDirectory);
        if (!importing)
            initial = initial.getChildFile(selected == File() ? "Piano.bppreset" : selected.getFileName());
        chooser = std::make_unique<FileChooser>(importing ? "Import preset" : "Export preset", initial,
                                                "*.bppreset");
        int mode = importing ? FileBrowserComponent::openMode : FileBrowserComponent::saveMode;
        chooser->launchAsync(
            mode | FileBrowserComponent::canSelectFiles,
            [safe = SafePointer<Browser>(this), importing, snapshot](const FileChooser &dialog) {
                if (!safe)
                    return;
                auto file = dialog.getResult();
                safe->chooser.reset();
                safe->menu.grabKeyboardFocus();
                if (file == File())
                    return;
                if (importing) {
                    Sound sound;
                    auto result = presets::read(file, sound);
                    if (result.failed())
                        safe->report(result.getErrorMessage());
                    else
                        safe->store(file.getFileNameWithoutExtension(), sound, true);
                } else {
                    if (!file.hasFileExtension("bppreset"))
                        file = file.getSiblingFile(file.getFileName() + ".bppreset");
                    auto result = presets::create(file, presets::encode(snapshot));
                    if (result.failed())
                        safe->report(result.getErrorMessage());
                    else
                        announce("Preset exported");
                }
            });
    }

    enum Command { Save = 1, Import, Export };
    const presets::Item *loaded() const {
        for (auto &item : library.items)
            if (item.file == selected)
                return &item;
        return nullptr;
    }
    void showActions() {
        if (menu.isCurrentlyBlockedByAnotherModalComponent())
            return;
        PopupMenu m;
        m.addItem(Save, "Save");
        m.addItem(Import, "Import");
        m.addItem(Export, "Export");
        m.setLookAndFeel(&getLookAndFeel());
        auto options = PopupMenu::Options().withTargetComponent(&menu).withInitiallySelectedItem(Save);
        m.showMenuAsync(options, [safe = SafePointer<Browser>(this)](int result) {
            if (!safe)
                return;
            if (result != 0)
                safe->perform(result);
            if (safe && safe->menu.hasKeyboardFocus(false))
                if (auto *handler = safe->menu.getAccessibilityHandler())
                    handler->grabFocus();
        });
    }
    void perform(int command) {
        report();
        switch (command) {
        case Save:
            saving(true);
            break;
        case Import:
            browse(true);
            break;
        case Export:
            browse(false);
            break;
        }
    }
    void changeFavorite() {
        auto *item = loaded();
        if (!item) {
            favorite.setToggleState(false, dontSendNotification);
            report("No preset selected");
            return;
        }
        auto result = library.toggleFavourite(*item);
        if (result.failed())
            report(result.getErrorMessage());
        else
            report();
        library.scan();
        filter();
    }

  public:
    std::function<void()> changed;
    std::function<Sound()> capture;
    std::function<void(const Sound &)> apply;
    bool keyPressed(const juce::KeyPress &key) override {
        if (menu.hasKeyboardFocus(false) && plain(key) && key.getModifiers().isShiftDown() &&
            (key.getKeyCode() == juce::KeyPress::F10Key || key.getKeyCode() == 'M')) {
            showActions();
            return true;
        }
        if (name.isVisible() && plain(key) && key.getKeyCode() == juce::KeyPress::escapeKey) {
            cancel.onClick();
            return true;
        }
        return false;
    }
    void reset() {
        auto sound = capture();
        selected = File();

        for (auto &item : library.items) {
            Sound candidate;
            if (presets::read(item.file, candidate).wasOk() && candidate == sound) {
                selected = item.file;
                break;
            }
        }
        showSelection();
    }
    String selection() const { return selected.getFullPathName(); }
    void init(std::function<void(bool)> move, const String &remembered) {
        setTitle("Preset browser");
        setExplicitFocusOrder(1);
        setFocusContainerType(FocusContainerType::focusContainer);
        auto add = [this](Component &c, String title, int x, int w, bool visible = true) {
            c.setTitle(title);
            c.setExplicitFocusOrder(getNumChildComponents() + 1);
            c.setWantsKeyboardFocus(true);
            addChildComponent(c);
            c.setVisible(visible);
            c.setBounds(x, 30, w, 36);
            if (auto *button = dynamic_cast<Button *>(&c))
                button->setButtonText(title);
            if (auto *field = dynamic_cast<Entry *>(&c)) {
                field->setInputRestrictions(100);
                field->setFont(Font(FontOptions(15.f)));
                field->setIndents(10, 8);
            }
        };
        add(menu, "Preset menu", 0, 123);
        add(previous, "Previous", 135, 36);
        add(current, "Current preset", 175, 204);
        add(next, "Next", 383, 36);
        add(favorite, "Favorite", 427, 36);
        add(search, "Search", 479, 151);
        add(source, "Library", 644, 122);
        add(preset, "Presets", 780, 212);
        add(name, "Preset name", 0, 419, false);
        add(save, "Save", 439, 100, false);
        add(cancel, "Cancel", 549, 100, false);
        menu.onClick = [this] { showActions(); };
        favorite.onClick = [this] { changeFavorite(); };
        previous.direction = -1;
        next.direction = 1;
        source.addItemList({"All", "Factory", "User", "Favorites"}, 1);
        source.setSelectedId(1, dontSendNotification);
        source.onChange = [this] {
            report();
            library.scan();
            filter();
        };
        search.move = name.move = move;
        search.onTextChange = [this] {
            report();
            filter();
        };
        search.onReturnKey = [this] {
            filter();
            preset.grabKeyboardFocus();
        };
        search.onEscapeKey = [this] {
            search.setText({}, false);
            filter();
        };
        preset.setTextWhenNoChoicesAvailable("No presets");
        preset.onChange = [this] { choose(preset.getSelectedItemIndex(), false); };
        previous.onClick = [this] { step(-1); };
        next.onClick = [this] { step(1); };
        save.onClick = name.onReturnKey = [this] { store(name.getText(), capture(), false); };
        cancel.onClick = name.onEscapeKey = [this] {
            report();
            saving(false);
        };
        auto result = library.install();
        library.scan();
        filter();
        if (remembered.isNotEmpty()) {
            selected = File(remembered);
            showSelection();
        } else
            reset();
        if (result.failed())
            report(result.getErrorMessage());
    }
};
} // namespace bppiano::ui
