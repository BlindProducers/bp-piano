#!/bin/bash
set -euo pipefail

[[ "$GITHUB_REF" = refs/heads/main && "$(git rev-parse HEAD)" = "$GITHUB_SHA" ]] || { echo "Unexpected branch or commit" >&2; exit 1; }
tag="v$VERSION"
mac="dist/BP-Piano-$VERSION-macOS-arm64.pkg"
win="dist/BP-Piano-$VERSION-Windows-x64.exe"
[[ -s "$mac" && -s "$win" ]] || { echo "Missing installer" >&2; exit 1; }

# Never reuse a tag for a different build, even after a history rewrite.
if git show-ref --verify --quiet "refs/tags/$tag"; then
    [[ "$(git rev-parse "$tag^{commit}")" = "$GITHUB_SHA" ]] || {
        echo "Tag $tag already refers to another commit." >&2
        exit 1
    }
    if [[ "$(gh release view "$tag" --json isDraft --jq .isDraft)" = false ]]; then
        echo "$tag is already published."
        exit 0
    fi
fi

if ! git merge-base --is-ancestor "$BEFORE" HEAD 2>/dev/null; then
    BEFORE=$(git rev-parse HEAD^)
fi
notes="$RUNNER_TEMP/notes.md"
{
    echo '## Changes'
    echo
    git log --reverse --no-merges --format='- %s' "$BEFORE..HEAD"
    if [[ $(git rev-list --no-merges --count "$BEFORE..HEAD") = 0 ]]; then
        git log -1 --format='- %s'
    fi
    echo
    echo '## Install'
    echo
    echo '- **Mac** (Apple silicon, macOS 13 or later) — Choose VST3, Audio Unit and factory presets in the PKG.'
    echo '- **Windows** (x64, Windows 10 or later) — Choose VST3 and factory presets in the EXE.'
    echo
    echo 'Both installers are unsigned. The Mac plug-ins are locally signed and have not been notarized.'
    echo
    echo "[All changes](https://github.com/$GITHUB_REPOSITORY/compare/$BEFORE...$GITHUB_SHA)"
} >"$notes"

# A slow build or a rerun of an older push must not replace the latest download.
latest=$(gh release view --json tagName --jq .tagName)
make_latest=true
if [[ "$(printf '%s\n' "$latest" "$tag" | sort -V | tail -1)" != "$tag" ]]; then
    make_latest=false
fi

# A failed upload leaves a draft. Resume only a draft for this exact commit.
if existing=$(gh release view "$tag" --json isDraft,targetCommitish --jq '[.isDraft,.targetCommitish] | @tsv'); then
    [[ "$existing" = $'true\t'"$GITHUB_SHA" ]] || { echo "Release already exists or belongs to a different commit" >&2; exit 1; }
else
    gh release create "$tag" --draft --target "$GITHUB_SHA" --title "BP Piano $VERSION" --notes-file "$notes"
fi
gh release upload "$tag" "$mac" "$win" --clobber
gh release edit "$tag" --draft=false --latest="$make_latest"
