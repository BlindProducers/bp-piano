#pragma once
#include "Piano.h"
#include "FactoryData.h"
#include <juce_core/juce_core.h>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace bppiano::presets {
using namespace juce;
using Sound = std::array<float, Count>;
constexpr bool saved(int id) { return id < Sustain || id > Soft; }

// Version 1 stores normalized VST3 values. The IDs are independent of editor order.
static_assert(Count == 92 && Sustain == 13 && Soft == 15 && ReverseHigh == 91);
inline std::string encode(const Sound &sound) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "BP Piano 1\n" << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (int i = 0; i < Count; ++i)
        if (saved(i))
            out << i << ' ' << sound[i] << '\n';
    return out.str();
}

inline Result decode(const std::string &bytes, Sound &sound) {
    std::istringstream input(bytes);
    input.imbue(std::locale::classic());
    std::string header;
    std::getline(input, header);
    if (header.ends_with('\r'))
        header.pop_back();
    auto invalid = Result::fail("Invalid preset");
    if (header != "BP Piano 1")
        return header.starts_with("BP Piano ") ? Result::fail("Unsupported preset version") : invalid;
    Sound next{};
    std::bitset<Count> seen;
    while ((input >> std::ws) && !input.eof()) {
        int id;
        double v;
        if (!(input >> id) || !std::isspace(input.peek()) || !(input >> v) ||
            (!input.eof() && !std::isspace(input.peek())) || id < 0 || id >= Count || !saved(id) ||
            seen.test(id) || !std::isfinite(v) || v < 0 || v > 1)
            return invalid;
        if (choices(id)) {
            const auto steps = controls[id].high;
            if (float(v) != std::round(float(v) * steps) / steps)
                return invalid;
        }
        next[id] = float(v);
        seen.set(id);
    }
    if (seen.count() != Count - 3)
        return invalid;
    sound = next;
    return Result::ok();
}

inline Result read(const File &file, Sound &sound) {
    if (!file.existsAsFile() || file.getSize() <= 0)
        return Result::fail("Cannot open preset");
    FileInputStream stream(file);
    if (!stream.openedOk())
        return Result::fail("Cannot open preset");
    constexpr int limit = 16384;
    auto size = stream.getTotalLength();
    if (size <= 0 || size > limit)
        return Result::fail("Invalid preset");
    std::string data(size, '\0');
    if (stream.read(data.data(), int(size)) != size)
        return Result::fail("Cannot read preset");
    return decode(data, sound);
}

// Exclusive creation protects existing files, including concurrent saves from other hosts.
inline Result create(const File &file, const std::string &data) {
    if (file.getParentDirectory().createDirectory().failed())
        return Result::fail("Cannot create folder");
#if JUCE_WINDOWS
    auto *out = _wfopen(file.getFullPathName().toWideCharPointer(), L"wbx");
#else
    auto *out = std::fopen(file.getFullPathName().toRawUTF8(), "wbx");
#endif
    if (!out)
        return Result::fail(file.exists() ? "File already exists" : "Cannot create file");
    auto written = std::fwrite(data.data(), 1, data.size(), out);
    if (std::fclose(out) != 0 || written != data.size()) {
        file.deleteFile();
        return Result::fail("Cannot write file");
    }
    return Result::ok();
}

struct Item {
    File file, marker;
    String name;
    bool factory, favourite;
};

struct Library {
    File root = File::getSpecialLocation(File::userDocumentsDirectory)
                    .getChildFile("BLIND PRODUCERS PLUGINS")
                    .getChildFile("BP Piano");
    File factory = root.getChildFile("Factory");
    File user = root.getChildFile("User");
    File favourites = File::getSpecialLocation(File::userApplicationDataDirectory)
#if JUCE_MAC
                          .getChildFile("Application Support")
#endif
                          .getChildFile("Blind Producers/BP Piano/Favorites");
    std::vector<Item> items;

    Result install() const {
        if (user.createDirectory().failed() || factory.createDirectory().failed())
            return Result::fail("Cannot create preset library");
        for (int i = 0; i < FactoryData::namedResourceListSize; ++i) {
            auto file = factory.getChildFile(FactoryData::originalFilenames[i]);
            if (file.existsAsFile())
                continue;
            int size = 0;
            auto *data = FactoryData::getNamedResource(FactoryData::namedResourceList[i], size);
            if (!data || (create(file, {data, size_t(size)}).failed() && !file.existsAsFile()))
                return Result::fail("Cannot install factory presets");
        }
        return Result::ok();
    }
    void scan() {
        items.clear();
        for (bool isFactory : {true, false}) {
            const auto &base = isFactory ? factory : user;
            auto flags = File::findFiles | File::ignoreHiddenFiles;
            for (const auto &file : base.findChildFiles(flags, false, "*.bppreset")) {
                auto marker = favourites.getChildFile(file.getRelativePathFrom(root) + ".fav");
                items.push_back(
                    {file, marker, file.getFileNameWithoutExtension(), isFactory, marker.existsAsFile()});
            }
        }
        std::sort(items.begin(), items.end(), [](auto &a, auto &b) {
            return a.file.getFullPathName().compareNatural(b.file.getFullPathName()) < 0;
        });
    }
    Result store(String name, const Sound &sound, File &dest) {
        name = name.trim();
        if (name.isEmpty() || name.startsWithChar('~') || name.startsWithChar('.') ||
            name.endsWithChar('.') || name != File::createLegalFileName(name) ||
            name.containsAnyOf("\r\n\t") || name.getNumBytesAsUTF8() > 180)
            return Result::fail("Invalid preset name");
        scan();
        for (auto &item : items)
            if (item.name.equalsIgnoreCase(name))
                return Result::fail("Preset already exists");
        dest = user.getChildFile(name + ".bppreset");
        return create(dest, encode(sound));
    }
    Result toggleFavourite(const Item &item) const {
        if (!item.file.existsAsFile())
            return Result::fail("Preset missing");
        if (item.favourite) {
            if (item.marker.exists() && (item.marker.getSize() != 0 || !item.marker.deleteFile()))
                return Result::fail("Cannot remove favorite");
        } else if (!item.marker.existsAsFile()) {
            auto result = create(item.marker, {});
            if (result.failed())
                return result;
        }
        return Result::ok();
    }
};
} // namespace bppiano::presets
