#!/bin/bash
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" = true ]] || { echo "Requires a disposable runner" >&2; exit 1; }

pkg="$PWD/dist/BP-Piano-$VERSION-macOS-arm64.pkg"
vst="$HOME/Library/Audio/Plug-Ins/VST3/BP Piano.vst3"
au="$HOME/Library/Audio/Plug-Ins/Components/BP Piano.component"
factory="$HOME/Documents/BLIND PRODUCERS PLUGINS/BP Piano/Factory"
choices="$RUNNER_TEMP/choices.plist"
python3 - "$choices" <<'PY'
import plistlib, sys
with open(sys.argv[1], 'wb') as out:
    plistlib.dump([dict(choiceIdentifier=key, choiceAttribute="selected", attributeSetting=0)
                   for key in ("vst3", "factory")], out)
PY
/usr/sbin/installer -pkg "$pkg" -target CurrentUserHomeDirectory -applyChoiceChangesXML "$choices"
[[ -d "$au" && ! -e "$vst" && ! -e "$factory" ]] || { echo "Unexpected files after Audio Unit only install" >&2; exit 1; }
/usr/sbin/installer -pkg "$pkg" -target CurrentUserHomeDirectory
for plugin in "$vst" "$au"; do
    codesign --verify --deep --strict "$plugin"
    [[ "$(plutil -extract CFBundleVersion raw "$plugin/Contents/Info.plist")" = "$VERSION" ]] || { echo "Installed version differs from release" >&2; exit 1; }
done
for file in presets/*.bppreset; do cmp "$file" "$factory/${file##*/}"; done
build-bp/bin/Release/validator "$vst"
build-bp/unit_test "$au"
if auval -l | grep 'aumu.*BpPn.*BlPr'; then
    auval -v aumu BpPn BlPr
else
    echo "::warning::The runner did not list BP Piano in auval. The direct Audio Unit test passed."
fi
mkdir -p build-bp/screens
build-bp/editor_test "$vst" build-bp/screens
python3 tests/bank.py "$vst" build-bp/screens
