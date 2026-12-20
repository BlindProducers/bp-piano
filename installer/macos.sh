#!/bin/bash
set -euo pipefail

build=${1:-build-bp}
out=${2:-dist}
vst="$build/VST3/Release/BP Piano.vst3"
au="$build/BPPianoAU_artefacts/Release/AU/BP Piano.component"
version=$(plutil -extract CFBundleVersion raw "$vst/Contents/Info.plist")
[[ "$version" = "$(plutil -extract CFBundleVersion raw "$au/Contents/Info.plist")" ]] || { echo "Bundle versions differ" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out" "$work/packages" "$work/factory"

component() {
    local id=$1 destination=$2
    pkgbuild --root "$work/$id" --identifier "com.blindproducers.bppiano.$id" \
        --version "$version" --install-location "$destination" --ownership preserve \
        --component-plist "$work/$id.plist" "$work/packages/$id.pkg"
}

plugin() {
    local id=$1 bundle=$2 folder=$3
    local copy="$work/$id/$(basename "$bundle")"
    ditto --noextattr --noqtn "$bundle" "$copy"
    codesign --verify --deep --strict "$copy"
    [[ "$(lipo -archs "$copy/Contents/MacOS/BP Piano")" = arm64 ]] || { echo "Expected an Apple silicon plug-in" >&2; exit 1; }
    # Never relocate the update into a DAW's cache or a developer's build folder.
    pkgbuild --analyze --root "$work/$id" "$work/$id.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$work/$id.plist"
    component "$id" "/Library/Audio/Plug-Ins/$folder"
}

plugin vst3 "$vst" VST3
plugin au "$au" Components
cp -X presets/*.bppreset "$work/factory/"
pkgbuild --analyze --root "$work/factory" "$work/factory.plist"
component factory "/Documents/BLIND PRODUCERS PLUGINS/BP Piano/Factory"

sed "s/@VERSION@/$version/g" installer/distribution.xml >"$work/distribution.xml"
productbuild --distribution "$work/distribution.xml" --package-path "$work/packages" \
    "$out/BP-Piano-$version-macOS-arm64.pkg"
