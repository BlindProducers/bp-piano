#import <AudioToolbox/AudioToolbox.h>
#import <Foundation/Foundation.h>
#include "Piano.h"
#include <cmath>
#include <dlfcn.h>
#include <iostream>

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::cerr << "Audio Unit check failed at line " << __LINE__ << ": " << #condition << "\n";       \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)

// Load the installed AU in this process even when a headless Mac has no plug-in registry.
int main(int argc, char **argv) {
    @autoreleasepool {
        CHECK(argc == 2);
        auto bundle = [NSBundle bundleWithPath:[NSString stringWithUTF8String:argv[1]]];
        NSDictionary *info = [bundle.infoDictionary[@"AudioComponents"] firstObject];
        CHECK([info[@"type"] isEqual:@"aumu"] && [info[@"subtype"] isEqual:@"BpPn"] &&
              [info[@"manufacturer"] isEqual:@"BlPr"] && [info[@"factoryFunction"] length]);
        auto library = dlopen(bundle.executablePath.fileSystemRepresentation, RTLD_NOW | RTLD_LOCAL);
        CHECK(library);
        auto factory = reinterpret_cast<AudioComponentFactoryFunction>(
            dlsym(library, [info[@"factoryFunction"] UTF8String]));
        CHECK(factory);
        AudioComponentDescription desc = {'aumu', 'BpPn', 'BlPr', 0, 0};
        auto component = AudioComponentRegister(&desc, CFSTR("Blind Producers: BP Piano"),
                                                [info[@"version"] unsignedIntValue], factory);
        CHECK(component);
        AudioUnit unit = nullptr;
        CHECK(AudioComponentInstanceNew(component, &unit) == noErr);
        AudioStreamBasicDescription fmt = {48000,
                                           kAudioFormatLinearPCM,
                                           UInt32(kAudioFormatFlagsNativeFloatPacked) |
                                               kAudioFormatFlagIsNonInterleaved,
                                           4,
                                           1,
                                           4,
                                           2,
                                           32,
                                           0};
        CHECK(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt,
                                   sizeof fmt) == noErr);
        CHECK(AudioUnitInitialize(unit) == noErr);
        constexpr auto scope = kAudioUnitScope_Global;
        AudioUnitParameterID ids[bppiano::Count];
        UInt32 size = sizeof ids;
        CHECK(AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterList, scope, 0, ids, &size) == noErr &&
              size == sizeof ids);
        float value;
        CHECK(AudioUnitGetParameter(unit, ids[0], scope, 0, &value) == noErr);
        CFPropertyListRef state = nullptr;
        size = sizeof state;
        CHECK(AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, scope, 0, &state, &size) == noErr &&
              state);
        CHECK(AudioUnitSetParameter(unit, ids[0], scope, 0, .7f, 0) == noErr);
        float changed;
        CHECK(AudioUnitGetParameter(unit, ids[0], scope, 0, &changed) == noErr && changed != value);
        CHECK(AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, scope, 0, &state, size) == noErr);
        float after;
        CHECK(AudioUnitGetParameter(unit, ids[0], scope, 0, &after) == noErr && after == value);
        CFRelease(state);
        CHECK(AudioUnitReset(unit, scope, 0) == noErr);

        struct {
            UInt32 num;
            AudioBuffer b[2];
        } buffers;
        float left[128], right[128];
        buffers.num = 2;
        AudioTimeStamp time = {};
        time.mFlags = kAudioTimeStampSampleTimeValid;
        float peak = 0;
        int first = -1;
        for (int i = 0; i < 256; i++) {
            if (i == 0)
                CHECK(MusicDeviceMIDIEvent(unit, 0x90, 60, 90, 81) == noErr);
            if (i == 40)
                CHECK(MusicDeviceMIDIEvent(unit, 0xb0, 64, 127, 7) == noErr);
            if (i == 60)
                CHECK(MusicDeviceMIDIEvent(unit, 0x80, 60, 64, 49) == noErr);
            if (i == 180)
                CHECK(MusicDeviceMIDIEvent(unit, 0xb0, 64, 0, 7) == noErr);
            time.mSampleTime = 128 * i;
            buffers.b[0] = {1, sizeof left, left};
            buffers.b[1] = {1, sizeof right, right};
            AudioUnitRenderActionFlags flags = 0;
            CHECK(AudioUnitRender(unit, &flags, &time, 0, 128,
                                  reinterpret_cast<AudioBufferList *>(&buffers)) == noErr);
            for (int f = 0; f < 128; f++) {
                CHECK(std::isfinite(left[f]) && std::isfinite(right[f]));
                float v = std::max(std::abs(left[f]), std::abs(right[f]));
                if (v > peak)
                    peak = v;
                if (first < 0 && v > 0.000001)
                    first = 128 * i + f;
            }
        }
        std::cout << "Audio Unit first audible sample " << first << ", peak " << peak << "\n";
        float beforeReset[bppiano::Count];
        for (int i = 0; i < bppiano::Count; ++i) {
            CHECK(AudioUnitSetParameter(unit, ids[i], scope, 0, 1, 0) == noErr);
            CHECK(AudioUnitGetParameter(unit, ids[i], scope, 0, &beforeReset[i]) == noErr);
        }
        CHECK(AudioUnitReset(unit, scope, 0) == noErr);
        for (int i = 0; i < bppiano::Count; ++i)
            CHECK(AudioUnitGetParameter(unit, ids[i], scope, 0, &after) == noErr && after == beforeReset[i]);
        CHECK(AudioUnitUninitialize(unit) == noErr);
        CHECK(AudioComponentInstanceDispose(unit) == noErr);
        CHECK(peak >= 0.0001 && peak <= 1 && first >= 81 && first <= 128);
    }
}
