#import <AppKit/AppKit.h>
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/keycodes.h"
#include "Piano.h"
#include "public.sdk/source/common/memorystream.h"
#include <iostream>

using namespace Steinberg;
using namespace Steinberg::Vst;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << "Check failed at line " << __LINE__ << ": " << #x << "\n";                          \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

int main(int argc, char **argv) {
    @autoreleasepool {
        CHECK(argc >= 2);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        std::string err;
        auto module = VST3::Hosting::Module::create(argv[1], err);
        CHECK(module);
        auto factory = module->getFactory();
        PlugProvider provider(factory, factory.classInfos().front());
        CHECK(provider.initialize());
        auto controller = provider.getControllerPtr();
        auto view = owned(controller->createView(ViewType::kEditor));
        CHECK(view);
        ViewRect rect;
        CHECK(view->getSize(&rect) == kResultOk);
        NSWindow *window =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, rect.getWidth(), rect.getHeight())
                                        styleMask:NSWindowStyleMaskBorderless
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        auto *parent = window.contentView;
        auto *focus = window.firstResponder;
        CHECK(view->attached((__bridge void *)parent, kPlatformTypeNSView) == kResultOk);
        CHECK(window.firstResponder == focus);
        id peer = parent.subviews.firstObject;
        id root = [[peer accessibilityChildren] firstObject];
        auto key = [&](int k, int m = 0) { return view->onKeyDown(0, k, m) == kResultTrue; };
        auto focused = [&]() -> id { return [root accessibilityFocusedUIElement]; };
        auto children = [](id n) -> NSArray * { return [n accessibilityChildrenInNavigationOrder]; };
        auto value = [&]() -> NSString * { return [focused() accessibilityValue]; };
        CHECK([[root accessibilityTitle] isEqual:@"BP Piano"]);
        CHECK([[root accessibilityRole] isEqual:NSAccessibilityGroupRole]);
        NSArray *tabs = children(children(root)[1]);
        NSArray *names = @[ @"Piano", @"Mix", @"FX", @"Reverb", @"Tape" ];
        CHECK([[tabs valueForKey:@"accessibilityTitle"] isEqual:names]);
        NSArray *expected = @[
            @[ @"Tone", @"Voicing", @"Tuning", @"Pedals", @"Strike", @"Action" ],
            @[ @"Master", @"Microphones" ], @[ @"Delay", @"Chorus", @"Tremolo", @"Auto-pan", @"Reverse" ],
            @[ @"Space", @"Shape", @"Return" ],
            @[ @"Machine", @"Motion", @"Condition", @"Playback", @"Noise", @"Crackle" ]
        ];
        CHECK([[children(root).firstObject accessibilityTitle] isEqual:@"Preset browser"]);
        auto browser = children(children(root).firstObject);
        CHECK(([[browser valueForKey:@"accessibilityTitle"] isEqual:@[
            @"Preset menu", @"Previous", @"", @"Next", @"Favorite", @"Search", @"Library", @"Presets"
        ]]));
        CHECK([[browser[0] accessibilityRole] isEqual:NSAccessibilityButtonRole]);
        CHECK([[browser[4] accessibilityRole] isEqual:NSAccessibilityCheckBoxRole]);
        for (int i : {6, 7})
            CHECK([[browser[i] accessibilityRole] isEqual:NSAccessibilityPopUpButtonRole]);
        CHECK([[browser[2] accessibilityRole] isEqual:NSAccessibilityStaticTextRole]);
        CHECK([[browser[7] accessibilityValue] isEqual:@"Concert Grand"]);
        for (id row in browser)
            CHECK(key(KEY_TAB) && focused() == row);
        CHECK(key(KEY_TAB));
        int count = 0;
        for (int i = 0; i < 5; ++i) {
            id tab = tabs[i];
            CHECK(focused() == tab && [[tab accessibilityValue] boolValue]);
            CHECK([[tab accessibilityRole] isEqual:NSAccessibilityRadioButtonRole]);
            CHECK(children(root).count == 3);
            id page = children(root)[2];
            CHECK([[page accessibilityTitle] isEqual:names[i]]);
            CHECK([[children(page) valueForKey:@"accessibilityTitle"] isEqual:expected[i]]);
            NSMutableArray *rows = [NSMutableArray array];
            for (id panel in children(page)) {
                CHECK([[panel accessibilityRole] isEqual:NSAccessibilityGroupRole]);
                CHECK(children(panel).count);
                [rows addObjectsFromArray:children(panel)];
            }
            if (argc > 2) {
                NSView *v = peer;
                auto *bitmap = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
                [v cacheDisplayInRect:v.bounds toBitmapImageRep:bitmap];
                auto *png = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                CHECK(([png writeToFile:[NSString stringWithFormat:@"%s/%@.png", argv[2], names[i]]
                             atomically:YES]));
            }
            for (id row in rows) {
                CHECK(key(KEY_TAB) && focused() == row);
                ParameterInfo info;
                CHECK(controller->getParameterInfo(count++, info) == kResultOk);
                if (info.id == bppiano::DelayTime)
                    CHECK(controller->getParameterInfo(count++, info) == kResultOk);
                CHECK([[row accessibilityTitle]
                    isEqual:[NSString stringWithCharacters:(const unichar *)info.title
                                                    length:std::char_traits<char16_t>::length(info.title)]]);
                auto role = bppiano::popup(info.id)    ? NSAccessibilityPopUpButtonRole
                            : bppiano::toggle(info.id) ? NSAccessibilityCheckBoxRole
                                                       : NSAccessibilitySliderRole;
                CHECK([[row accessibilityRole] isEqual:role]);
                CHECK([row accessibilityValue] != nil);
                CHECK(!key(KEY_LEFT, kCommandKey) && !key(KEY_RIGHT, kControlKey) &&
                      !key(KEY_DOWN, kAlternateKey));
            }
            for (id row in browser) {
                CHECK(key(KEY_TAB) && focused() == row);
                CHECK(!key(KEY_DOWN, kCommandKey) && !key(KEY_TAB, kControlKey) &&
                      !key(KEY_LEFT, kAlternateKey));
            }
            CHECK(key(KEY_TAB) && focused() == tab);
            for (id row in browser.reverseObjectEnumerator)
                CHECK(key(KEY_TAB, kShiftKey) && focused() == row);
            for (id row in rows.reverseObjectEnumerator)
                CHECK(key(KEY_TAB, kShiftKey) && focused() == row);
            CHECK(key(KEY_TAB, kShiftKey) && focused() == tab);
            std::cout << [names[i] UTF8String] << " " << rows.count << " controls" << std::endl;
            CHECK(key(KEY_RIGHT));
        }
        CHECK(count == bppiano::Count && focused() == tabs[0]);
        CHECK(key(KEY_TAB) && [value() isEqual:@"Grand"]);
        CHECK(key(KEY_DOWN) && [value() isEqual:@"Vintage Upright"]);
        CHECK(!key(KEY_SPACE));
        auto waitFor = [](auto ready) {
            for (int i = 0; i < 100 && !ready(); ++i)
                [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
        };
        id model = focused();
        CHECK(key(KEY_RETURN));
        CHECK([model isAccessibilityExpanded]);
        CHECK([[focused() accessibilityRole] isEqual:NSAccessibilityMenuItemRole]);
        CHECK([[focused() accessibilityTitle] isEqual:@"Vintage Upright"]);
        NSArray *items = children([focused() accessibilityParent]);
        CHECK(([[items valueForKey:@"accessibilityTitle"]
            isEqual:@[ @"Grand", @"Vintage Upright", @"Intimate Felt" ]]));
        CHECK([items.lastObject accessibilityPerformPress]);
        waitFor([&] { return focused() == model && ![model isAccessibilityExpanded]; });
        CHECK(![model isAccessibilityExpanded] && focused() == model && [value() isEqual:@"Intimate Felt"]);
        CHECK(key(KEY_TAB));
        CHECK(key(KEY_RIGHT, kShiftKey) && std::abs(value().doubleValue - 100.1) < .001);
        CHECK([focused() accessibilityPerformIncrement] && std::abs(value().doubleValue - 101.1) < .001);
        CHECK([focused() accessibilityPerformDecrement] && key(KEY_PAGEUP) &&
              std::abs(value().doubleValue - 110.1) < .001);
        CHECK(key(KEY_PAGEDOWN) && key(KEY_HOME) && value().intValue == 50);
        CHECK(key(KEY_END) && value().intValue == 180 && key(KEY_DELETE) && value().intValue == 100);
        id slider = focused();
        CHECK(key(KEY_RETURN) && [[focused() accessibilityRole] isEqual:NSAccessibilityTextAreaRole]);
        [focused() setAccessibilityValue:@"93,5"];
        CHECK(key(KEY_RETURN) && focused() == slider && std::abs(value().doubleValue - 93.5) < .001);
        CHECK(key(KEY_RETURN));
        [focused() setAccessibilityValue:@"114"];
        CHECK(key(KEY_ESCAPE) && std::abs(value().doubleValue - 93.5) < .001);
        CHECK(key(KEY_RETURN));
        [focused() setAccessibilityValue:@"113"];
        CHECK(key(KEY_TAB) && [[focused() accessibilityTitle] isEqual:@"Hammer hardness"]);
        CHECK(std::abs(controller->getParamNormalized(bppiano::Touch) - 63. / 130) < .00001);
        CHECK([tabs[2] accessibilityPerformPress]);
        CHECK(key(KEY_TAB) && key(KEY_TAB) && [value() isEqual:@"Sync"]);
        id mode = focused();
        auto delayRows = [&]() { return children(children(children(root)[2]).firstObject); };
        CHECK([mode accessibilityPerformShowMenu]);
        CHECK(([[children([focused() accessibilityParent]) valueForKey:@"accessibilityTitle"]
            isEqual:@[ @"Free", @"Sync" ]]));
        CHECK([children([focused() accessibilityParent]).firstObject accessibilityPerformPress]);
        waitFor([&] { return focused() == mode && ![mode isAccessibilityExpanded]; });
        CHECK(focused() == mode && [value() isEqual:@"Free"]);
        CHECK(delayRows().count == 8 && [[delayRows()[2] accessibilityTitle] isEqual:@"Delay time"]);
        CHECK(key(KEY_TAB) && focused() == delayRows()[2] && [value() isEqual:@"375 ms"]);
        CHECK(key(KEY_RIGHT) && [value() isEqual:@"380 ms"]);
        controller->setParamNormalized(bppiano::DelaySync, 1);
        waitFor([&] { return [[focused() accessibilityTitle] isEqual:@"Delay division"]; });
        CHECK(delayRows().count == 8 && [[delayRows()[2] accessibilityTitle] isEqual:@"Delay division"]);
        CHECK(focused() == delayRows()[2] && [value() isEqual:@"1/8 dotted"]);
        CHECK(key(KEY_DOWN) && [value() isEqual:@"1/4 triplet"]);
        CHECK(key(KEY_TAB, kShiftKey) && key(KEY_UP) && key(KEY_TAB) && [value() isEqual:@"380 ms"]);
        CHECK(key(KEY_TAB, kShiftKey) && key(KEY_DOWN) && key(KEY_TAB) && [value() isEqual:@"1/4 triplet"]);
        CHECK(key(KEY_TAB) && key(KEY_TAB) && key(KEY_SPACE) && [value() boolValue]);
        CHECK(key(KEY_TAB) && key(KEY_HOME) && value().intValue == -100);
        CHECK([tabs[2] accessibilityPerformPress]);
        for (int i = 0; i < 3 + browser.count; ++i)
            CHECK(key(KEY_TAB, kShiftKey));
        CHECK([value() isEqual:@"1 beat"] && key(KEY_HOME) && [value() isEqual:@"1 bar"]);
        CHECK(key(KEY_UP, kShiftKey) && [value() isEqual:@"2 beats"]);
        CHECK(key(KEY_END) && [value() isEqual:@"1/16"]);
        CHECK(key(KEY_RETURN));
        [focused() setAccessibilityValue:@"1/8"];
        CHECK(key(KEY_RETURN) && [value() isEqual:@"1/8"]);
        CHECK(key(KEY_BACK) && [value() isEqual:@"1 beat"]);
        CHECK([tabs[3] accessibilityPerformPress] && key(KEY_TAB) && key(KEY_TAB));
        CHECK([value() isEqual:@"Original"] && key(KEY_RETURN));
        items = children([focused() accessibilityParent]);
        CHECK(items.count == 9 && [[items.lastObject accessibilityTitle] isEqual:@"Shimmer"]);
        CHECK([items.lastObject accessibilityPerformPress]);
        waitFor([&] { return [value() isEqual:@"Shimmer"]; });
        CHECK([value() isEqual:@"Shimmer"]);
        CHECK([tabs[4] accessibilityPerformPress] && key(KEY_TAB) && key(KEY_RETURN));
        [focused() setAccessibilityValue:@"3.75"];
        CHECK(key(KEY_RETURN) && [value() hasPrefix:@"3.75"]);
        MemoryStream saved;
        auto component = provider.getComponentPtr();
        CHECK(component->getState(&saved) == kResultOk);
        CHECK([tabs[0] accessibilityPerformPress]);
        saved.seek(0, IBStream::kIBSeekSet, nullptr);
        CHECK(component->setState(&saved) == kResultOk);
        waitFor([&] { return focused() == tabs[4]; });
        CHECK(focused() == tabs[4]);
        PlugProvider second(factory, factory.classInfos().front());
        CHECK(second.initialize());
        auto other = owned(second.getControllerPtr()->createView(ViewType::kEditor));
        NSWindow *secondWindow = [[NSWindow alloc] initWithContentRect:parent.bounds
                                                             styleMask:NSWindowStyleMaskBorderless
                                                               backing:NSBackingStoreBuffered
                                                                 defer:NO];
        auto *secondParent = secondWindow.contentView;
        CHECK(other && other->attached((__bridge void *)secondParent, kPlatformTypeNSView) == kResultOk);
        id otherRoot = [secondParent.subviews.firstObject accessibilityChildren].firstObject;
        CHECK([[children(otherRoot)[2] accessibilityTitle] isEqual:@"Piano"]);
        CHECK([[children(root)[2] accessibilityTitle] isEqual:@"Tape"]);
        CHECK(focused() == tabs[4]);
        CHECK(other->removed() == kResultOk);
        CHECK(view->removed() == kResultOk);
        focus = window.firstResponder;
        CHECK(view->attached((__bridge void *)parent, kPlatformTypeNSView) == kResultOk);
        CHECK(window.firstResponder == focus);
        root = [parent.subviews.firstObject accessibilityChildren].firstObject;
        CHECK([[children(root)[2] accessibilityTitle] isEqual:@"Tape"]);
        browser = children(children(root).firstObject);
        for (id row in browser)
            CHECK(key(KEY_TAB) && focused() == row);
        CHECK(key(KEY_TAB) && key(KEY_LEFT) && [[focused() accessibilityTitle] isEqual:@"Reverb"]);
        using namespace bppiano;
        auto go = [&](id target) {
            for (int i = 0; i < 60 && focused() != target; ++i)
                if (!key(KEY_TAB))
                    return false;
            return focused() == target;
        };
        auto command = [&](NSString *title, int trigger = KEY_RETURN) {
            if (!go(browser[0]) || !(trigger ? key(trigger) : [browser[0] accessibilityPerformPress]))
                return false;
            auto inMenu = [&] { return [[focused() accessibilityRole] isEqual:NSAccessibilityMenuItemRole]; };
            waitFor(inMenu);
            if (!inMenu() || ![[focused() accessibilityTitle] isEqual:@"Save"])
                return false;
            auto entries = children([focused() accessibilityParent]);
            NSArray *titles = [entries valueForKey:@"accessibilityTitle"];
            if (![titles isEqual:@[ @"Save", @"Import", @"Export" ]])
                return false;
            auto idx = [titles indexOfObject:title];
            if (idx == NSNotFound || ![entries[idx] accessibilityPerformPress])
                return false;
            waitFor([&] { return focused() != nil && !inMenu(); });
            return focused() != nil && !inMenu();
        };
        CHECK(go(browser[6]) && key(KEY_RETURN));
        items = children([focused() accessibilityParent]);
        CHECK(([[items valueForKey:@"accessibilityTitle"]
            isEqual:@[ @"All", @"Factory", @"User", @"Favorites" ]]));
        CHECK([items[1] accessibilityPerformPress]);
        waitFor([&] { return focused() == browser[6]; });
        CHECK([value() isEqual:@"Factory"]);
        CHECK(go(browser[7]) && key(KEY_HOME) && key(KEY_DOWN) && key(KEY_DOWN) && key(KEY_RETURN));
        CHECK([[focused() accessibilityTitle] isEqual:@"Concert Grand"]);
        items = children([focused() accessibilityParent]);
        CHECK(items.count == 13 && [items.firstObject accessibilityPerformPress]);
        waitFor([&] { return focused() == browser[7]; });
        CHECK([value() isEqual:@"Amber Studio"]);
        controller->setParamNormalized(Sustain, .75);
        for (int i = 0; i < items.count; ++i) {
            if (i)
                CHECK(key(KEY_DOWN));
            CHECK(controller->getParamNormalized(Sustain) == .75);
            CHECK(controller->getParamNormalized(CloseAction) == ([value() isEqual:@"Salotto"] ? 1 : 0));
            if (argc > 2) {
                MemoryStream state;
                CHECK(component->getState(&state) == kResultOk);
                auto data = [NSData dataWithBytes:state.getData() length:state.getSize()];
                CHECK(([data writeToFile:[NSString stringWithFormat:@"%s/%d.state", argv[2], i]
                              atomically:YES]));
            }
        }
        CHECK([value() isEqual:@"Worn Cassette"]);
        CHECK(go(browser[3]) && key(KEY_RETURN) && [[browser[2] accessibilityValue] isEqual:@"Amber Studio"]);
        CHECK(go(browser[1]) && key(KEY_SPACE) && [[browser[2] accessibilityValue] isEqual:@"Worn Cassette"]);
        CHECK(go(browser[6]) && key(KEY_END) && [value() isEqual:@"Favorites"]);
        CHECK([[browser[2] accessibilityValue] isEqual:@"Worn Cassette"]);
        CHECK(key(KEY_HOME) && key(KEY_TAB, kShiftKey));
        [focused() setAccessibilityValue:@"pAPer"];
        CHECK(key(KEY_RETURN) && focused() == browser[7] && key(KEY_DOWN) &&
              [value() isEqual:@"Paper Lanterns"]);
        CHECK(controller->getParamNormalized(Model) == 1 && controller->getParamNormalized(DelaySync) == 0);
        controller->setParamNormalized(DelayTime, .25);
        controller->setParamNormalized(Division, 1);
        controller->setParamNormalized(WideTuning, 1);
        controller->setParamNormalized(Follow, .375);
        CHECK(command(@"Save", 0) && [[focused() accessibilityTitle] isEqual:@"Preset name"]);
        CHECK(key(KEY_TAB) && [[focused() accessibilityTitle] isEqual:@"Save"]);
        CHECK(key(KEY_TAB) && [[focused() accessibilityTitle] isEqual:@"Cancel"]);
        CHECK(key(KEY_ESCAPE) && focused() == browser[0]);
        CHECK(command(@"Save", KEY_SPACE) && [[focused() accessibilityTitle] isEqual:@"Preset name"]);
        NSString *title = NSUUID.UUID.UUIDString;
        [focused() setAccessibilityValue:title];
        CHECK(key(KEY_RETURN) && focused() == browser[7] && [value() isEqual:title]);
        auto file = [NSHomeDirectory()
            stringByAppendingPathComponent:[@"Documents/BLIND PRODUCERS PLUGINS/BP Piano/User/"
                                               stringByAppendingFormat:@"%@.bppreset", title]];
        auto bytes = [NSData dataWithContentsOfFile:file];
        CHECK(bytes.length);
        CHECK(go(browser[4]) && ![value() boolValue] && key(KEY_SPACE) && [value() boolValue]);
        CHECK(focused() == browser[4]);
        CHECK(go(browser[6]) && key(KEY_END) && [value() isEqual:@"Favorites"]);
        CHECK(go(browser[7]) && [value() isEqual:title]);
        CHECK(go(browser[4]) && [value() boolValue] && key(KEY_RETURN) && ![value() boolValue]);
        CHECK(focused() == browser[4] && [[browser[2] accessibilityValue] isEqual:title]);
        CHECK(go(browser[6]) && key(KEY_HOME));
        CHECK(go(browser[5]));
        [focused() setAccessibilityValue:title];
        CHECK(key(KEY_RETURN));
        auto reload = [&] {
            if (!key(KEY_RETURN) || ![focused() accessibilityPerformPress])
                return false;
            waitFor([&] { return focused() == browser[7]; });
            return focused() == browser[7];
        };
        controller->setParamNormalized(DelayTime, .5);
        controller->setParamNormalized(WideTuning, 0);
        controller->setParamNormalized(Follow, 0);
        CHECK(reload() && controller->getParamNormalized(Follow) == .375 &&
              controller->getParamNormalized(WideTuning) == 1 && [value() isEqual:title] &&
              controller->getParamNormalized(DelayTime) == .25);
        MemoryStream project;
        CHECK(component->getState(&project) == kResultOk);
        controller->setParamNormalized(DelayTime, .5);
        CHECK(command(@"Save"));
        [focused() setAccessibilityValue:title];
        CHECK(key(KEY_RETURN) && [bytes isEqual:[NSData dataWithContentsOfFile:file]]);
        CHECK(key(KEY_ESCAPE) && go(browser[7]));
        auto original = [[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
        for (NSString *bad in @[
                 [original stringByReplacingOccurrencesOfString:@"BP Piano 4" withString:@"BP Piano 5"],
                 [original stringByAppendingString:@"0 1\n"], [original substringToIndex:40]
             ]) {
            CHECK([bad writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:nil]);
            CHECK(reload() && controller->getParamNormalized(DelayTime) == .5);
        }
        CHECK([[NSFileManager defaultManager] removeItemAtPath:file error:nil]);
        CHECK(reload() && controller->getParamNormalized(DelayTime) == .5);
        project.seek(0, IBStream::kIBSeekSet, nullptr);
        CHECK(component->setState(&project) == kResultOk);
        MemoryStream recalled;
        CHECK(component->getState(&recalled) == kResultOk && recalled.getSize() == project.getSize() &&
              !memcmp(project.getData(), recalled.getData(), project.getSize()));
        CHECK(controller->getParamNormalized(DelayTime) == .25 &&
              controller->getParamNormalized(Division) == 1);
        CHECK(go(browser[5]));
        [focused() setAccessibilityValue:@"Amber Studio"];
        CHECK(key(KEY_RETURN) && key(KEY_HOME) && [value() isEqual:@"Amber Studio"]);
        CHECK(controller->getParamNormalized(WideTuning) == 0);
        controller->setParamNormalized(DelayTime, .1234);
        CHECK(view->removed() == kResultOk);
        CHECK(view->attached((__bridge void *)parent, kPlatformTypeNSView) == kResultOk);
        root = [parent.subviews.firstObject accessibilityChildren].firstObject;
        CHECK([[children(children(root).firstObject)[2] accessibilityValue] isEqual:@"Amber Studio"]);
        std::cout << "Factory browser, library, search, favorite toggle, save, invalid files and "
                     "recall passed\n";
        CHECK(view->removed() == kResultOk);
        std::cout << "Menus, keyboard, accessibility, delay modes, value entry, instance isolation and "
                     "recall passed\n";
    }
}
