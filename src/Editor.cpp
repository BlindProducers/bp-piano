#include "Browser.h"
#include "Editor.h"
#if !BP_AU
#include "pluginterfaces/base/keycodes.h"
#endif

namespace bppiano::ui {
#if BP_AU
struct Controller {
    AudioProcessor &host;
    Parameters &params;
    void beginEdit(int i) { host.getParameters()[i]->beginChangeGesture(); }
    void setParamNormalized(int i, float value) { params.update(i, value); }
    void performEdit(int i, float value) {
        host.getParameters()[i]->sendValueChangedMessageToListeners(value);
    }
    void endEdit(int i) { host.getParameters()[i]->endChangeGesture(); }
    void setDirty(bool) {
        host.updateHostDisplay(AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    }
};
#else
using Controller = Steinberg::Vst::SingleComponentEffect;
#endif
constexpr int W = 1032, H = 648, numPages = std::size(pages);
struct Layout {
    int x, y, w, h, columns;
};
constexpr Layout layout[] = {
    {0, 0, 268, 300, 1},     {280, 0, 260, 282, 1},   {552, 0, 214, 282, 1},   {778, 0, 214, 282, 1},
    {0, 312, 268, 162, 1},   {280, 294, 712, 180, 3}, {0, 0, 992, 126, 2},     {0, 138, 992, 336, 2},
    {0, 0, 390, 474, 1},     {402, 0, 590, 184, 1},   {402, 196, 289, 133, 1}, {703, 196, 289, 133, 1},
    {402, 341, 590, 133, 2}, {0, 0, 323, 474, 1},     {335, 0, 322, 474, 1},   {669, 0, 323, 474, 1},
    {0, 0, 323, 254, 1},     {335, 0, 322, 254, 1},   {669, 0, 323, 254, 1},   {0, 266, 239, 208, 1},
    {251, 266, 239, 208, 1}, {502, 266, 490, 208, 2}};
static_assert(std::size(layout) == std::size(sections));

struct Group : Component {
    void init(String title, int order) {
        setTitle(title);
        setExplicitFocusOrder(order);
        setFocusContainerType(FocusContainerType::focusContainer);
    }
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<AccessibilityHandler>(*this, AccessibilityRole::group);
    }
};
struct Panel final : Group {
    void paint(Graphics &g) override {
        auto r = getLocalBounds().toFloat().reduced(.5f);
        g.setColour(card);
        g.fillRoundedRectangle(r, 9);
        g.setColour(line);
        g.drawRoundedRectangle(r, 9, 1);
        g.setColour(accent);
        g.setFont(FontOptions(16, Font::bold));
        g.drawText(getTitle(), 14, 4, getWidth() - 28, 26, Justification::centredLeft);
        g.setColour(white);
        g.setFont(15.f);
        for (auto *child : getChildren())
            if (child->isVisible() && dynamic_cast<ComboBox *>(child))
                g.drawFittedText(child->getTitle(), 14, child->getY(), child->getX() - 20, child->getHeight(),
                                 Justification::centredLeft, 1);
    }
};
struct Tab final : TextButton {
    std::function<void(int)> select;
    int index = 0;
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key))
            return false;
        int k = key.getKeyCode();
        if (k == juce::KeyPress::leftKey)
            select(index - 1);
        else if (k == juce::KeyPress::rightKey)
            select(index + 1);
        else if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey)
            select(index);
        else
            return false;
        return true;
    }
    void paintButton(Graphics &g, bool over, bool) override {
        const auto r = getLocalBounds().toFloat().reduced(3);
        if (getToggleState() || over) {
            g.setColour(getToggleState() ? accent : line);
            g.fillRoundedRectangle(r, 6);
        }
        g.setColour(getToggleState() ? ink : white);
        g.setFont(FontOptions(16, Font::bold));
        g.drawText(getTitle(), getLocalBounds(), Justification::centred);
        if (hasKeyboardFocus(false)) {
            g.setColour(focusRing);
            g.drawRoundedRectangle(r.expanded(2), 8, 1.5f);
        }
    }
    struct Handler final : AccessibilityHandler {
        Tab &tab;
        explicit Handler(Tab &t)
            : AccessibilityHandler(t, AccessibilityRole::radioButton,
                                   AccessibilityActions().addAction(AccessibilityActionType::press,
                                                                    [&t] { t.select(t.index); })),
              tab(t) {}
        AccessibleState getCurrentState() const override {
            auto state = AccessibilityHandler::getCurrentState().withCheckable().withSelectable();
            return tab.getToggleState() ? state.withChecked().withSelected() : state;
        }
    };
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        return std::make_unique<Handler>(*this);
    }
};
class Editor final : public Group, private Timer {
    Controller &controller;
    Parameters &params;
    Theme theme;
    Announcer announce;
    Browser browser{announce};
    unsigned restored = 0;
    Group strip, page[numPages];
    Tab tabs[numPages];
    Panel panels[std::size(sections)];
    std::unique_ptr<Component> rows[Count];
    int current = -1;
    unsigned revision = 0;
    std::vector<int> order;
    Component *item(int id) {
        if (id > Count)
            return browser.getChildComponent(id - Count - 1);
        return id == Count ? static_cast<Component *>(&tabs[current]) : rows[id].get();
    }
    void edit(int i, double value, bool discrete) {
        auto &s = controls[i];
        double v = (value - s.low) / (s.high - s.low);
        if (discrete)
            controller.beginEdit(i);
        controller.setParamNormalized(i, v);
        params.pending[i / 64].fetch_or(bit(i));
        controller.performEdit(i, v);
        if (discrete)
            controller.endEdit(i);
        sync();
    }
    void addRow(Panel &panel, int i, int position, Rectangle<int> r) {
        auto &row = rows[i];
        if (popup(i)) {
            auto *box = new AccessibleComboBox;
            row.reset(box);
            for (int j = 0; j <= int(controls[i].high); ++j)
                box->addItem(text(choices(i)[j]), j + 1);
            box->onChange = [this, i, box] { edit(i, box->getSelectedItemIndex(), true); };
            r = r.removeFromRight(std::min(224, r.getWidth() - 88)).reduced(14, 7);
        } else if (toggle(i)) {
            auto *button = new Switch;
            row.reset(button);
            button->setButtonText(text(controls[i].name));
            button->onClick = [this, i, button] { edit(i, button->getToggleState(), true); };
            r.reduce(8, 5);
        } else {
            auto *f = new Fader(i, announce);
            row.reset(f);
            f->write = [this, i](double value) { edit(i, value, false); };
            f->gesture = [this, i](bool begin) {
                if (begin)
                    controller.beginEdit(i);
                else
                    controller.endEdit(i);
            };
            f->setMove([this](bool back) { move(back); });
        }
        row->setTitle(text(controls[i].name));
        row->setExplicitFocusOrder(position + 1);
        row->setWantsKeyboardFocus(true);
        panel.addAndMakeVisible(*row);
        row->setBounds(r);
    }
    void navigate() {
        bool synced = params.values[DelaySync].load() >= .5f;
        auto &show = *rows[synced ? Division : DelayTime];
        auto &hide = *rows[synced ? DelayTime : Division];
        bool transfer = hide.hasKeyboardFocus(true);
        show.setVisible(true);
        if (auto *f = dynamic_cast<Fader *>(&hide)) {
            f->endDrag();
            f->finish(false, false);
        }
        if (transfer)
            show.grabKeyboardFocus();
        hide.setVisible(false);
        order.clear();
        for (int i = 0; i < browser.getNumChildComponents(); ++i)
            if (browser.getChildComponent(i)->isVisible())
                order.push_back(Count + 1 + i);
        order.push_back(Count);
        for (auto &s : sections)
            if (int(s.page) == current)
                for (int j = 0; j < s.count; ++j) {
                    auto *row = rows[s.members[j]].get();
                    if (row->isVisible())
                        order.push_back(s.members[j]);
                }
        if (auto *h = getAccessibilityHandler())
            h->notifyAccessibilityEvent(AccessibilityEvent::structureChanged);
    }
    void select(int i, bool focus) {
        i = (i + numPages) % numPages;
        if (current != i) {
            for (int id : order)
                if (auto *f = dynamic_cast<Fader *>(item(id))) {
                    f->endDrag();
                    f->finish(focus, false);
                }
            if (current >= 0)
                page[current].setVisible(false);
            current = i;
            for (auto &t : tabs) {
                t.setToggleState(t.index == i, dontSendNotification);
                t.setWantsKeyboardFocus(t.index == i);
            }
            page[i].setVisible(true);
            if (params.selectedPage.exchange(i) != unsigned(i))
                controller.setDirty(true);
            navigate();
            sync();
        }
        if (focus)
            tabs[i].grabKeyboardFocus();
    }
    void sync() {
        revision = params.revision.load();
        if (rows[Division]->isVisible() != (params.values[DelaySync].load() >= .5f))
            navigate();
        for (int id : order) {
            if (id >= Count)
                continue;
            auto *row = rows[id].get();
            auto &s = controls[id];
            double v = s.low + params.values[id].load() * (s.high - s.low);
            if (auto *box = dynamic_cast<AccessibleComboBox *>(row))
                box->setSelectedItemIndex(roundToInt(v), dontSendNotification);
            else if (auto *button = dynamic_cast<Switch *>(row))
                button->setToggleState(v >= .5, dontSendNotification);
            else
                static_cast<Fader *>(row)->update(choices(id) ? std::round(v) : v);
        }
    }
    void timerCallback() override {
        auto generation = params.restored.load();
        if (restored != generation) {
            restored = generation;
            browser.reset();
        }
        int next = int(params.selectedPage.load());
        if (next != current)
            select(next, hasKeyboardFocus(true));
        else if (params.revision.load() != revision)
            sync();
    }
    void move(bool back) {
        int n = int(order.size());
        for (int i = 0; i < n; ++i) {
            if (!item(order[i])->hasKeyboardFocus(true))
                continue;
            if (auto *f = dynamic_cast<Fader *>(item(order[i])); f && !f->finish(true, true))
                return;
            item(order[(i + (back ? -1 : 1) + n) % n])->grabKeyboardFocus();
            return;
        }
        item(back ? order.back() : order.front())->grabKeyboardFocus();
    }

  public:
    Editor(Controller &c, Parameters &p) : controller(c), params(p) {
        init("BP Piano", 1);
        setLookAndFeel(&theme);
        setOpaque(true);
        setSize(W, H);
        strip.init("Tabs", 2);
        addAndMakeVisible(strip);
        strip.setBounds(W - 560, 94, 540, 44);
        for (int i = 0; i < numPages; ++i) {
            auto &t = tabs[i];
            t.index = i;
            t.setTitle(text(pages[i]));
            t.setButtonText(t.getTitle());
            t.setExplicitFocusOrder(i + 1);
            t.select = [this](int n) { select(n, true); };
            t.onClick = [this, i] { select(i, true); };
            strip.addAndMakeVisible(t);
            t.setBounds(108 * i, 0, 108, 44);
            page[i].init(text(pages[i]), 3);
            addChildComponent(page[i]);
            page[i].setBounds(20, 154, W - 40, 474);
        }
        for (int i = 0; i < int(std::size(sections)); ++i) {
            auto &s = sections[i];
            auto [x, y, w, h, columns] = layout[i];
            auto &panel = panels[i];
            panel.init(text(s.title), i + 1);
            page[int(s.page)].addAndMakeVisible(panel);
            panel.setBounds(x, y, w, h);
            bool delay = s.members[0] == DelayMix;
            int per = (s.count - int(delay)) / columns;
            double rowHeight = (h - 34.) / per;
            for (int j = 0; j < s.count; ++j) {
                int slot = j - int(delay && j >= 3), id = s.members[j];
                int height = std::min(46, int(rowHeight));
                int top = 34 + roundToInt(((slot % per) + .5) * rowHeight - .5 * height);
                addRow(panel, id, j, {(slot / per) * w / columns, top, w / columns, height});
            }
        }
        restored = params.restored.load();
        browser.capture = [this] {
            presets::Sound sound{};
            for (int i = 0; i < Count; ++i)
                if (presets::saved(i))
                    sound[i] = params.values[i].load();
            return sound;
        };
        browser.apply = [this](const presets::Sound &sound) {
            Mask changed[2]{};
            for (int i = 0; i < Count; ++i) {
                if (!presets::saved(i) || params.values[i].load() == sound[i])
                    continue;
                controller.setParamNormalized(i, sound[i]);
                changed[i / 64] |= bit(i);
            }
            if (!(changed[0] | changed[1]))
                return;
            // Publish both words before host callbacks can delay the rest of the gesture.
            for (int i = 0; i < 2; ++i)
                params.pending[i].fetch_or(changed[i]);
#if !BP_AU
            auto grouped = controller.startGroupEdit() == Steinberg::kResultOk;
#endif
            for (int i = 0; i < Count; ++i) {
                if (!(changed[i / 64] & bit(i)))
                    continue;
                controller.beginEdit(i);
                controller.performEdit(i, sound[i]);
                controller.endEdit(i);
            }
#if !BP_AU
            if (grouped)
                controller.finishGroupEdit();
#endif
            sync();
        };
        browser.changed = [this] { navigate(); };
        browser.init([this](bool back) { move(back); }, restored == params.presetGeneration
                                                            ? String::fromUTF8(params.lastPreset.c_str())
                                                            : String{});
        addAndMakeVisible(browser);
        browser.setInterceptsMouseClicks(false, true);
        browser.setBounds(20, 0, W - 40, 138);
        select(int(params.selectedPage.load()), false);
        startTimerHz(30);
    }
    ~Editor() override {
        stopTimer();
        params.lastPreset = browser.selection().toStdString();
        params.presetGeneration = restored;
        setLookAndFeel(nullptr);
        for (int id : order)
            if (auto *f = dynamic_cast<Fader *>(item(id))) {
                f->endDrag();
                f->finish(false, false);
            }
    }
    void paint(Graphics &g) override {
        g.fillAll(ink);
        g.setColour(surface);
        g.fillRect(0, 0, W, 80);
        g.setColour(line);
        g.fillRect(0, 79, W, 1);
        g.setColour(card);
        g.fillRoundedRectangle(strip.getBounds().toFloat().expanded(2), 9);
        g.setColour(accent);
        for (int i = 0; i < 4; ++i)
            g.fillRoundedRectangle(20.f + 9 * i, 101.f, 8.f, 30.f, 1.5f);
        g.setColour(ink);
        for (int i : {1, 2})
            g.fillRoundedRectangle(17.f + 9 * i, 100.f, 6.f, 19.f, 1.f);
        g.setColour(white);
        g.setFont(FontOptions(28, Font::bold));
        g.drawText("BP Piano", 67, 94, 135, 44, Justification::centredLeft);
    }
    bool keyPressed(const juce::KeyPress &key) override {
        if (!plain(key) || key.getKeyCode() != juce::KeyPress::tabKey ||
            isCurrentlyBlockedByAnotherModalComponent())
            return false;
        move(key.getModifiers().isShiftDown());
        return true;
    }
    bool dispatch(const juce::KeyPress &key) {
        timerCallback();
        if (isCurrentlyBlockedByAnotherModalComponent())
            return false;
        auto *focus = Component::getCurrentlyFocusedComponent();
        if (focus && isParentOf(focus) && focus->keyPressed(key))
            return true;
        if (browser.hasKeyboardFocus(true) && browser.keyPressed(key))
            return true;
        return keyPressed(key);
    }
};
#if BP_AU
class UnitView final : public AudioProcessorEditor {
    Controller controller;
    Editor editor;

  public:
    UnitView(AudioProcessor &host, Parameters &params)
        : AudioProcessorEditor(host), controller{host, params}, editor(controller, params) {
        setSize(W, H);
        addAndMakeVisible(editor);
    }
};
} // namespace bppiano::ui
juce::AudioProcessorEditor *bppiano::createEditor(juce::AudioProcessor &host, Parameters &params) {
    return new ui::UnitView(host, params);
}
#else
using namespace Steinberg;
class PianoView final : public Vst::EditorView {
    Parameters &params;
    std::unique_ptr<ScopedJuceInitialiser_GUI> gui;
    std::unique_ptr<Editor> editor;

  public:
    PianoView(Controller &ctrl, Parameters &p) : EditorView(&ctrl), params(p) { setRect({0, 0, W, H}); }
    ~PianoView() override {
        if (editor)
            removed();
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
#if JUCE_MAC
        auto platform = kPlatformTypeNSView;
#else
        auto platform = kPlatformTypeHWND;
#endif
        return type && !std::strcmp(type, platform) ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void *parent, FIDString type) override {
        if (!parent || editor || isPlatformTypeSupported(type) != kResultTrue)
            return kResultFalse;
        gui = std::make_unique<ScopedJuceInitialiser_GUI>();
        editor = std::make_unique<Editor>(*static_cast<Controller *>(getController()), params);
        editor->addToDesktop(0, parent);
        editor->setVisible(true);
        return EditorView::attached(parent, type);
    }
    tresult PLUGIN_API removed() override {
        editor.reset();
        gui.reset();
        return EditorView::removed();
    }
    tresult PLUGIN_API onKeyDown(Steinberg::char16 c, Steinberg::int16 key, Steinberg::int16 mods) override {
        if (!editor || (mods & ~kShiftKey))
            return kResultFalse;
        int code = c;
        switch (key) {
        case KEY_SPACE:
            code = juce::KeyPress::spaceKey;
            break;
        case KEY_TAB:
            code = juce::KeyPress::tabKey;
            break;
        case KEY_RETURN:
            code = juce::KeyPress::returnKey;
            break;
        case KEY_ENTER:
            code = juce::KeyPress::returnKey;
            break;
        case KEY_DELETE:
            code = juce::KeyPress::deleteKey;
            break;
        case KEY_BACK:
            code = juce::KeyPress::backspaceKey;
            break;
        case KEY_HOME:
            code = juce::KeyPress::homeKey;
            break;
        case KEY_END:
            code = juce::KeyPress::endKey;
            break;
        case KEY_PAGEUP:
            code = juce::KeyPress::pageUpKey;
            break;
        case KEY_PAGEDOWN:
            code = juce::KeyPress::pageDownKey;
            break;
        case KEY_RIGHT:
            code = juce::KeyPress::rightKey;
            break;
        case KEY_UP:
            code = juce::KeyPress::upKey;
            break;
        case KEY_LEFT:
            code = juce::KeyPress::leftKey;
            break;
        case KEY_DOWN:
            code = juce::KeyPress::downKey;
            break;
        case KEY_ESCAPE:
            code = juce::KeyPress::escapeKey;
            break;
        case KEY_F10:
            code = juce::KeyPress::F10Key;
            break;
        default:
            break;
        }
        return editor->dispatch(juce::KeyPress(code, mods & kShiftKey ? ModifierKeys::shiftModifier : 0, c))
                   ? kResultTrue
                   : kResultFalse;
    }
};
} // namespace bppiano::ui
Steinberg::IPlugView *bppiano::createEditor(Steinberg::Vst::SingleComponentEffect &ctrl, Parameters &p) {
    return new ui::PianoView(ctrl, p);
}
#endif
